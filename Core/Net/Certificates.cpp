/*
 * This file is part of PokeGiftPlus.
 */

#include "Certificates.hpp"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace Net
{
    namespace
    {
        bool writePrivate(const QString &path, const QJsonObject &o)
        {
            QSaveFile f(path);
            if (!f.open(QIODevice::WriteOnly))
            {
                return false;
            }
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            f.write(QJsonDocument(o).toJson());
            if (!f.commit())
            {
                return false;
            }
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            return true;
        }

        QJsonObject read(const QString &path)
        {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
            {
                return {};
            }
            return QJsonDocument::fromJson(f.readAll()).object();
        }

        std::string str(const QJsonObject &o, const char *key)
        {
            return o.value(QLatin1String(key)).toString().toStdString();
        }
    }

    Certificates::Certificates(const QString &dataDir) : dir_(QDir(dataDir).filePath("certs"))
    {
    }

    bool Certificates::tlsAvailable()
    {
#ifdef POKEGIFTPLUS_TLS_STUB
        return false;
#else
        return true;
#endif
    }

    void Certificates::load()
    {
        wii_.reset();
        server_.reset();
        serverProblem_.clear();
        const QJsonObject w = read(QDir(dir_).filePath("wii.json"));
        if (!w.value("cert_pem").toString().isEmpty())
        {
            wii_ = Tls::WiiCert { str(w, "cert_pem"), str(w, "key_pem"), str(w, "subject"), str(w, "not_after") };
        }
        const QJsonObject s = read(QDir(dir_).filePath("server.json"));
        if (!s.value("chain_pem").toString().isEmpty())
        {
            server_ = Tls::ServerCreds { str(s, "chain_pem"), str(s, "key_pem") };
        }
        else if (wii_)
        {
            serverProblem_ = makeServer();
        }
    }

    QString Certificates::subject() const
    {
        return wii_ ? QString::fromStdString(wii_->subject) : QString();
    }

    QString Certificates::notAfter() const
    {
        return wii_ ? QString::fromStdString(wii_->notAfter) : QString();
    }

    QString Certificates::importP12(const QByteArray &p12, const QString &password)
    {
        std::string error;
        const Tls::Bytes bytes(p12.begin(), p12.end());
        auto cert = Tls::importPkcs12(bytes, password.isEmpty() ? std::string("alpine") : password.toStdString(), error);
        if (!cert)
        {
            return QString::fromStdString(error);
        }
        return install(*cert);
    }

    QString Certificates::importPem(const QByteArray &certPem, const QByteArray &keyPem)
    {
        std::string error;
        auto cert = Tls::importPem(certPem.toStdString(), keyPem.toStdString(), error);
        if (!cert)
        {
            return QString::fromStdString(error);
        }
        return install(*cert);
    }

    QString Certificates::install(const Tls::WiiCert &cert)
    {
        QDir().mkpath(dir_);
        QFile::setPermissions(dir_, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QJsonObject o { { "cert_pem", QString::fromStdString(cert.certPem) },
                              { "key_pem", QString::fromStdString(cert.keyPem) },
                              { "subject", QString::fromStdString(cert.subject) },
                              { "not_after", QString::fromStdString(cert.notAfter) } };
        if (!writePrivate(QDir(dir_).filePath("wii.json"), o))
        {
            return QStringLiteral("the certificate can't be saved in the data folder");
        }
        wii_ = cert;
        server_.reset();
        QFile::remove(QDir(dir_).filePath("server.json"));
        serverProblem_ = makeServer();
        return serverProblem_;
    }

    QString Certificates::makeServer()
    {
        std::string error;
        auto creds = Tls::makeServerCreds(*wii_, error);
        if (!creds)
        {
            return QStringLiteral("the server certificate couldn't be made: %1").arg(QString::fromStdString(error));
        }
        const QJsonObject o { { "chain_pem", QString::fromStdString(creds->chainPem) }, { "key_pem", QString::fromStdString(creds->keyPem) } };
        if (!writePrivate(QDir(dir_).filePath("server.json"), o))
        {
            return QStringLiteral("the server certificate can't be saved in the data folder");
        }
        server_ = *creds;
        return {};
    }

    void Certificates::remove()
    {
        QFile::remove(QDir(dir_).filePath("wii.json"));
        QFile::remove(QDir(dir_).filePath("server.json"));
        wii_.reset();
        server_.reset();
        serverProblem_.clear();
    }

    std::shared_ptr<const Tls::ServerContext> Certificates::context(QString *error) const
    {
        if (!server_)
        {
            if (error)
                *error = wii_ ? serverProblem_ : QStringLiteral("no Wii certificate is installed");
            return nullptr;
        }
        std::string e;
        auto ctx = Tls::ServerContext::create(*server_, e);
        if (!ctx)
        {
            if (error)
                *error = QString::fromStdString(e);
            return nullptr;
        }
        return std::shared_ptr<const Tls::ServerContext>(std::move(ctx));
    }
}
