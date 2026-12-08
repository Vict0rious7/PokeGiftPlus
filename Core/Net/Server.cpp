/*
 * This file is part of PokeGiftPlus.
 */

#include "Server.hpp"
#include "DnsServer.hpp"
#include "GameSpyServer.hpp"
#include "HttpServer.hpp"
#include <QDateTime>
#include <QDir>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTimer>

namespace Net
{
    Server::Server(Event::Library *library, Certificates *certificates, Profiles *profiles, QObject *parent) :
        QObject(parent), library_(library), certificates_(certificates), profiles_(profiles), dns_(new DnsServer(this)), ticker_(new QTimer(this))
    {
        GameSpy::Gpcm::Hooks hooks;
        hooks.findLogin = [this](const std::string &token) -> std::optional<GameSpy::NasLogin> {
            auto it = logins_.find(QString::fromStdString(token));
            if (it == logins_.end())
                return std::nullopt;
            return it.value();
        };
        hooks.chooseProfile = [this](const GameSpy::NasLogin &login) { return profiles_->choose(login); };
        hooks.loadProfile = [this](std::uint32_t pid) { return profiles_->fields(pid); };
        hooks.saveProfile = [this](std::uint32_t pid, const std::map<std::string, std::string> &f) { profiles_->setFields(pid, f); };
        gamespy_ = new GameSpyServer(hooks, this);
        connect(gamespy_, &GameSpyServer::droppedAfterLogin, this, [this](const QString &peer, const QString &code, quint32 pid) {
            if (stoppedAfterGameSpyLogin(peer))
                profileRefused(peer, code, pid, QStringLiteral("the DS closed the GameSpy connection right after the login"));
        });
        connect(gamespy_, &GameSpyServer::step, this, [this](const QString &peer, const QString &name, bool ok, const QString &detail, const QString &code) {
            SessionStep step;
            step.name = name;
            step.ok = ok;
            step.detail = detail;
            step.gamecd = code;
            tracker_.record(peer, step);
        });
        auto handler = [this](const HttpRequest &r, const QString &peer, bool secure, const QString &cipher) {
            return respond(r.method, r.path, r.body, peer, secure, cipher);
        };
        http_ = new HttpServer(QStringLiteral("HTTP"), handler, this);
        https_ = new HttpServer(QStringLiteral("HTTPS"), handler, this);
        tracker_.setLogPath(QDir(library_->dataDir()).filePath("sessions.jsonl"));

        connect(&tracker_, &SessionTracker::stepRecorded, this, [this](int id, const SessionStep &step) {
            const Session *s = tracker_.session(id);
            emit stepRecorded(id, step, s ? s->ip : QString());
        });
        connect(dns_, &DnsServer::answered, this, [this](const QString &peer, const DnsAnswer &a) {
            SessionStep step;
            step.name = QStringLiteral("dns");
            if (a.kind == DnsAnswer::Kind::Redirect)
            {
                step.ok = true;
                step.detail = QStringLiteral("%1 → %2").arg(QString::fromStdString(a.qname), ip_);
            }
            else if (a.kind == DnsAnswer::Kind::Root)
            {
                step.ok = true;
                step.detail = QStringLiteral("root query (type %1, class %2) answered").arg(a.qtype).arg(a.qclass);
            }
            else
            {
                return; // other names: not the DS's business
            }
            tracker_.record(peer, step);
        });
        connect(https_, &HttpServer::secureFailed, this, [this](const QString &peer, const QString &reason) {
            SessionStep step;
            step.name = QStringLiteral("login");
            step.ok = false;
            step.detail = QStringLiteral("secure connection failed: %1").arg(reason);
            tracker_.record(peer, step);
        });
        ticker_->setInterval(5000);
        connect(ticker_, &QTimer::timeout, this, [this] { tracker_.tick(); });
    }

    Server::~Server()
    {
        stop();
    }

    bool Server::stoppedAfterGameSpyLogin(const QString &peerIp) const
    {
        const Session *s = tracker_.openSession(peerIp);
        if (!s)
            return false;
        for (auto it = s->steps.rbegin(); it != s->steps.rend(); ++it)
        {
            if (it->name == "gs-login")
                return it->ok;
            if (it->name == "svcloc" || it->name == "list" || it->name == "count" || it->name == "download" || it->name == "profile")
                return false;
        }
        return false;
    }

    void Server::profileRefused(const QString &peerIp, QString gamecd, quint32 profileId, const QString &how)
    {
        const Session *s = tracker_.openSession(peerIp);
        const SessionStep *login = s ? s->lastStep("gs-login") : nullptr;
        if (gamecd.isEmpty() && login)
            gamecd = login->gamecd;
        if (!profileId && login)
        {
            const auto m = QRegularExpression(QStringLiteral("profile (\\d+)")).match(login->detail);
            profileId = m.hasMatch() ? m.captured(1).toUInt() : 0;
        }
        SessionStep step;
        step.name = QStringLiteral("gs-login");
        step.ok = false;
        step.gamecd = gamecd;
        step.detail = QStringLiteral("the DS refused profile %1 (error 60000 on the DS): %2. Its save holds another GameSpy "
                                     "profile: type the Friend Code it shows (Pal Pad) under Friend Codes, then try again")
                          .arg(profileId)
                          .arg(how);
        tracker_.record(peerIp, step);
    }

    QByteArray Server::respond(const QString &method, const QString &path, const QByteArray &body, const QString &peerIp, bool secure,
                               const QString &cipher)
    {
        Wfc::Request req { method.toStdString(), path.toStdString(), body.toStdString() };
        const auto lookup = [this](const std::string &code) { return library_->armedFor(QString::fromStdString(code)); };
        // NAS login: a token and challenge the GameSpy login (Gen 5) will prove itself with.
        const auto issuer = [this](const Wfc::Params &params) {
            auto get = [&](const char *k) {
                auto it = params.find(k);
                return it == params.end() ? std::string() : it->second;
            };
            GameSpy::NasLogin login;
            login.token = "NDS" + GameSpy::randomString("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789", 96);
            login.challenge = GameSpy::randomString("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", 8);
            login.userId = get("userid");
            login.gsbrcd = get("gsbrcd");
            login.gamecd = get("gamecd");
            const QString key = QString::fromStdString(login.token);
            logins_.insert(key, login);
            loginOrder_ << key;
            while (loginOrder_.size() > 500)
                logins_.remove(loginOrder_.takeFirst());
            return Wfc::IssuedLogin { login.token, login.challenge };
        };
        const Wfc::Response r = Wfc::handle(req, lookup, QDateTime::currentSecsSinceEpoch(), issuer);
        SessionStep step;
        step.name = QString::fromStdString(r.step.name);
        step.ok = r.step.ok;
        step.detail = QString::fromLatin1(r.step.detail.c_str());
        if (step.name == "count" || step.name == "list" || step.name == "download")
        {
            step.detail = QString::fromUtf8(r.step.detail.c_str()); // event titles are UTF-8
        }
        if (secure && !cipher.isEmpty())
        {
            step.detail += QStringLiteral(" · ") + cipher;
        }
        else if (!secure && step.name != "conntest" && step.name != "unknown")
        {
            step.detail += QStringLiteral(" (plain HTTP)");
        }
        step.gamecd = QString::fromLatin1(r.step.gamecd.c_str());
        step.count = r.step.count;
        step.eventTitle = QString::fromStdString(r.step.eventTitle);
        // A Gen 5 DS that starts over with a conntest right after our GameSpy login refused the profile (60000).
        if (step.name == "conntest" && stoppedAfterGameSpyLogin(peerIp))
            profileRefused(peerIp, {}, 0, QStringLiteral("it started over with a connection test right after the GameSpy login"));
        tracker_.record(peerIp, step);
        const Bytes wire = r.wire();
        return QByteArray(reinterpret_cast<const char *>(wire.data()), static_cast<qsizetype>(wire.size()));
    }

    bool Server::start(const QString &ip, const Ports &ports)
    {
        stop();
        ip_ = ip;
        const QHostAddress address(ip);
        states_.clear();
        if (address.isNull() || address.protocol() != QAbstractSocket::IPv4Protocol)
        {
            for (const char *name : { "DNS", "HTTP", "HTTPS", "GameSpy check", "GameSpy login" })
            {
                ServiceState s;
                s.service = QString::fromLatin1(name);
                s.kind = ServiceState::Kind::NoAddress;
                s.message = ip.isEmpty() ? QStringLiteral("This computer has no network address: connect it to the DS's Wi-Fi network.")
                                         : QStringLiteral("%1 isn't a valid IPv4 address.").arg(ip);
                states_ << s;
            }
            emit statesChanged();
            return false;
        }
        // Services may listen on 0.0.0.0 (macOS), so check here that the DS will be told an address of this computer.
        if (!address.isLoopback() && !QNetworkInterface::allAddresses().contains(address))
        {
            for (const char *name : { "DNS", "HTTP", "HTTPS", "GameSpy check", "GameSpy login" })
            {
                ServiceState s;
                s.service = QString::fromLatin1(name);
                s.kind = ServiceState::Kind::NoAddress;
                s.message = QStringLiteral("The address %1 isn't on this computer any more (Wi-Fi changed?). Pick the network again in Settings.").arg(ip);
                states_ << s;
            }
            emit statesChanged();
            return false;
        }
        QString tlsError;
        auto tls = certificates_->context(&tlsError);
        states_ << dns_->start(address, ports.dns);
        states_ << http_->start(address, ports.http, false, nullptr);
        states_ << https_->start(address, ports.https, true, tls, tlsError);
        states_ << gamespy_->start(address, ports.gsAvailable, ports.gpcm);
        running_ = true;
        ticker_->start();
        emit statesChanged();
        for (const auto &s : states_)
        {
            if (s.kind != ServiceState::Kind::Running)
            {
                return false;
            }
        }
        return true;
    }

    void Server::stop()
    {
        if (!running_)
        {
            return;
        }
        dns_->stop();
        http_->stop();
        https_->stop();
        gamespy_->stop();
        ticker_->stop();
        tracker_.closeAll();
        running_ = false;
        for (auto &s : states_)
        {
            s.kind = ServiceState::Kind::Stopped;
            s.message.clear();
            s.fixCommand.clear();
            s.note.clear();
        }
        emit statesChanged();
    }
}
