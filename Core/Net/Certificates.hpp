/*
 * This file is part of PokeGiftPlus.
 * The user's Wii certificate and the server certificate made from it, kept in the data folder:
 *   certs/wii.json     imported WiiCert (PEM inside; file mode 600)
 *   certs/server.json  generated ServerCreds (mode 600)
 */

#ifndef NET_CERTIFICATES_HPP
#define NET_CERTIFICATES_HPP

#include <Core/Tls/Tls.hpp>
#include <QByteArray>
#include <QString>
#include <memory>
#include <optional>

namespace Net
{
    class Certificates
    {
    public:
        explicit Certificates(const QString &dataDir);

        void load();
        bool hasWiiCert() const
        {
            return wii_.has_value();
        }
        bool hasServerCreds() const
        {
            return server_.has_value();
        }
        QString subject() const;
        QString notAfter() const;
        // Why the server certificate is missing although the Wii one is there (empty otherwise).
        QString serverProblem() const
        {
            return serverProblem_;
        }

        // Both return the plain reason on failure, empty on success. Default password "alpine".
        QString importP12(const QByteArray &p12, const QString &password);
        QString importPem(const QByteArray &certPem, const QByteArray &keyPem);
        void remove();

        // A TLS context for the HTTPS server, or nullptr with error.
        std::shared_ptr<const Tls::ServerContext> context(QString *error) const;
        // True when this build has no TLS library (Core/TlsStub).
        static bool tlsAvailable();

    private:
        QString install(const Tls::WiiCert &cert);
        QString makeServer();

        QString dir_;
        std::optional<Tls::WiiCert> wii_;
        std::optional<Tls::ServerCreds> server_;
        QString serverProblem_;
    };
}

#endif
