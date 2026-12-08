/*
 * This file is part of PokeGiftPlus.
 *
 * PokeGiftPlus --headless --data <dir> --ip <x.x.x.x> [--p12 <file> [--password <pw>]] [--import <file>...]
 *              [--arm <gamecd>=<file or sha1>...] [--friend-code <game>=<12 digits>...]
 *              [--dns-port N] [--http-port N] [--https-port N] [--gs-avail-port N] [--gpcm-port N]
 *
 * stdout, one line each (fields separated by one space, detail last):
 *   import added <sha1> <title> | import present <sha1> <title> (already in the data folder) | import skipped <file>: <reason>
 *   armed <gamecd> <id> <title>
 *   friend-code <IRB|IRA|IRE|IRD> <code>
 *   service <DNS|HTTP|HTTPS|GameSpy check|GameSpy login> <state> <listen ip:port> [message]   (names may hold a space;
 *           0.0.0.0 = every network of this computer, the macOS default; the DS is still told --ip)
 *   ready <ip>
 *   step <time> <ds ip> <gamecd or -> <step> ok|fail <detail>
 *   session <id> <ds ip> <gamecd or -> <result> <summary>
 * Exit codes: 0 stopped by a signal, 1 bad arguments or setup, 2 a service couldn't start.
 */

#include "Headless.hpp"
#include <Core/Event/Library.hpp>
#include <Core/Net/Certificates.hpp>
#include <Core/Net/Server.hpp>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <atomic>
#include <csignal>
#include <cstdio>

namespace
{
    std::atomic<bool> stopRequested { false };

    void onSignal(int)
    {
        stopRequested = true;
    }

    void out(const QString &line)
    {
        const QByteArray b = line.toUtf8() + '\n';
        std::fwrite(b.constData(), 1, static_cast<std::size_t>(b.size()), stdout);
        std::fflush(stdout);
    }

    void err(const QString &line)
    {
        const QByteArray b = line.toUtf8() + '\n';
        std::fwrite(b.constData(), 1, static_cast<std::size_t>(b.size()), stderr);
        std::fflush(stderr);
    }

    QString oneLine(QString s)
    {
        return s.replace('\n', ' ').replace('\r', ' ');
    }

    QString fileSha1(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1).toHex());
    }
}

int runHeadless(const QStringList &arguments)
{
    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("PokeGiftPlus headless: DNS, HTTP and HTTPS for a DS, no window."));
    p.addHelpOption();
    p.addVersionOption();
    p.addOption({ "headless", "Run without a window." });
    p.addOption({ "data", "Data folder.", "dir" });
    p.addOption({ "ip", "IPv4 address to bind and give the DS as DNS.", "x.x.x.x" });
    p.addOption({ "p12", "Wii certificate to install (WII_NWC_1_CERT.p12).", "file" });
    p.addOption({ "password", "Password of the .p12 (default alpine).", "pw", "alpine" });
    p.addOption({ "import", "Event file, folder or .zip to import (repeatable).", "file" });
    p.addOption({ "arm", "Offer an event to a game code: CODE=<file or sha1> (repeatable).", "code=event" });
    p.addOption({ "dns-port", "DNS port (default 53).", "port", "53" });
    p.addOption({ "http-port", "HTTP port (default 80).", "port", "80" });
    p.addOption({ "https-port", "HTTPS port (default 443).", "port", "443" });
    p.addOption({ "gs-avail-port", "GameSpy availability check, UDP (default 27900).", "port", "27900" });
    p.addOption({ "gpcm-port", "GameSpy login, TCP (default 29900).", "port", "29900" });
    p.addOption({ "friend-code", "Friend Code a Gen 5 save shows, for its GameSpy profile: GAME=code, GAME = IRB IRA IRE IRD or a full code "
                                 "(repeatable).",
                  "game=code" });
    p.addPositionalArgument("files", "More files for --import.", "[files...]");
    p.process(arguments);

    if (!p.isSet("data") || !p.isSet("ip"))
    {
        err(QStringLiteral("--headless needs --data <dir> and --ip <x.x.x.x> (see --help)"));
        return 1;
    }
    bool ok1, ok2, ok3, ok4, ok5;
    const Net::Ports ports { static_cast<quint16>(p.value("dns-port").toUInt(&ok1)), static_cast<quint16>(p.value("http-port").toUInt(&ok2)),
                             static_cast<quint16>(p.value("https-port").toUInt(&ok3)), static_cast<quint16>(p.value("gs-avail-port").toUInt(&ok4)),
                             static_cast<quint16>(p.value("gpcm-port").toUInt(&ok5)) };
    if (!ok1 || !ok2 || !ok3 || !ok4 || !ok5)
    {
        err(QStringLiteral("ports must be numbers"));
        return 1;
    }

    Event::Library library(p.value("data"));
    QString error;
    if (!library.load(&error))
    {
        err(error);
        return 1;
    }
    Net::Certificates certificates(p.value("data"));
    certificates.load();
    if (p.isSet("p12"))
    {
        QFile f(p.value("p12"));
        if (!f.open(QIODevice::ReadOnly))
        {
            err(QStringLiteral("can't read %1").arg(p.value("p12")));
            return 1;
        }
        const QString e = certificates.importP12(f.readAll(), p.value("password"));
        if (!certificates.hasWiiCert())
        {
            err(QStringLiteral("certificate: %1").arg(e));
            return 1;
        }
        out(QStringLiteral("certificate %1 until %2%3").arg(oneLine(certificates.subject()), certificates.notAfter(), e.isEmpty() ? QString() : " (" + e + ")"));
    }

    // --import files, then the --arm files not already among them; each file once.
    QStringList toImport;
    QStringList seen;
    for (const QString &f : p.values("import") + p.positionalArguments())
    {
        const QString canonical = QFileInfo(f).canonicalFilePath();
        if (!seen.contains(canonical.isEmpty() ? f : canonical))
        {
            seen << (canonical.isEmpty() ? f : canonical);
            toImport << f;
        }
    }
    for (const QString &a : p.values("arm"))
    {
        const QString target = a.section('=', 1).trimmed();
        const QString canonical = QFileInfo(target).canonicalFilePath();
        if (!canonical.isEmpty() && !seen.contains(canonical))
        {
            seen << canonical;
            toImport << target;
        }
    }
    QStringList fresh, present;
    for (const QString &f : toImport)
    {
        // A file already in the data folder (a script run again) is not news: "present", not "skipped".
        const QString sha1 = QFileInfo(f).isFile() ? fileSha1(f) : QString();
        if (const auto *e = sha1.isEmpty() ? nullptr : library.find(sha1))
            out(QStringLiteral("import present %1 %2").arg(e->sha1, oneLine(e->title())));
        else
            fresh << f;
    }
    const Event::ImportResult r = library.importPaths(fresh);
    for (const auto &e : r.added)
        out(QStringLiteral("import added %1 %2").arg(e.sha1, oneLine(e.title())));
    for (const auto &s : r.skipped)
        out(QStringLiteral("import skipped %1: %2").arg(s.first, s.second));

    for (const QString &a : p.values("arm"))
    {
        const QString code = a.section('=', 0, 0).trimmed().toUpper();
        QString target = a.section('=', 1).trimmed();
        if (QFileInfo::exists(target))
        {
            target = fileSha1(target);
            if (!library.find(target))
            {
                // A .myg identical to an imported .pcd is skipped on import: arm that one instead.
                err(QStringLiteral("--arm %1: the file is not in the library (see the import lines)").arg(a));
                return 1;
            }
        }
        const QString e = library.arm(code, target);
        if (!e.isEmpty())
        {
            err(QStringLiteral("--arm %1: %2").arg(a, e));
            return 1;
        }
        const auto *ev = library.find(library.armedSha1(code));
        out(QStringLiteral("armed %1 %2 %3").arg(code, ev->id(), oneLine(ev->title())));
    }

    Net::Profiles profiles(p.value("data"));
    profiles.load();
    for (const QString &a : p.values("friend-code"))
    {
        const QString game = a.section('=', 0, 0).trimmed().toUpper();
        const QString e = profiles.setFriendCode(game, a.section('=', 1));
        if (!e.isEmpty())
        {
            err(QStringLiteral("--friend-code %1: %2").arg(a, e));
            return 1;
        }
        out(QStringLiteral("friend-code %1 %2").arg(game.left(3), profiles.friendCode(game)));
    }

    Net::Server server(&library, &certificates, &profiles);
    QObject::connect(&server, &Net::Server::stepRecorded, [](int, const Net::SessionStep &s, const QString &ip) {
        out(QStringLiteral("step %1 %2 %3 %4 %5 %6")
                .arg(s.time.toString(Qt::ISODateWithMs), ip, s.gamecd.isEmpty() ? QStringLiteral("-") : s.gamecd, s.name,
                     s.ok ? QStringLiteral("ok") : QStringLiteral("fail"), oneLine(s.detail)));
    });
    QObject::connect(server.sessions(), &Net::SessionTracker::sessionChanged, [&server](int id) {
        const Net::Session *s = server.sessions()->session(id);
        if (s && s->closed)
            out(QStringLiteral("session %1 %2 %3 %4 %5")
                    .arg(s->id)
                    .arg(s->ip, s->gamecd.isEmpty() ? QStringLiteral("-") : s->gamecd, Net::Session::resultKey(s->result()), s->summary()));
    });
    const bool all = server.start(p.value("ip"), ports);
    for (const auto &s : server.states())
    {
        QStringList parts;
        for (const QString &t : { s.message, s.note, s.listenNote })
            if (!t.isEmpty())
                parts << t;
        QString extra = parts.join(QStringLiteral("; "));
        if (!s.fixCommand.isEmpty())
            extra += " " + s.fixCommand;
        out(QStringLiteral("service %1 %2 %3%4").arg(s.service, Net::kindKey(s.kind), s.address, extra.isEmpty() ? QString() : " " + oneLine(extra)));
    }
    if (!all)
    {
        server.stop();
        return 2;
    }
    out(QStringLiteral("ready %1").arg(p.value("ip")));

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&server] {
        if (stopRequested)
        {
            server.stop(); // closes the sessions: sessions.jsonl and "session" lines
            QCoreApplication::quit();
        }
    });
    poll.start(200);
    return QCoreApplication::exec();
}
