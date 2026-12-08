/*
 * This file is part of PokeGiftPlus.
 * The DS's HTTP: HTTP/1.0, one request per connection, connection closed after the response.
 * Plain on port 80 (conntest; it also answers NAS and DLS1, like v1, which is handy for tests), and through
 * Tls::ServerSession on port 443 (NAS + DLS1 over SSLv3). The DS never sends close_notify: nothing waits for it.
 */

#ifndef NET_HTTPSERVER_HPP
#define NET_HTTPSERVER_HPP

#include <Core/Net/BindError.hpp>
#include <Core/Wfc/Handler.hpp>
#include <QHostAddress>
#include <QObject>
#include <functional>
#include <memory>

class QTcpServer;

namespace Tls
{
    class ServerContext;
}

namespace Net
{
    struct HttpRequest
    {
        QString method;
        QString path;
        QByteArray body;
        bool complete = false;
        bool bad = false; // not HTTP, or too large
    };
    // Parses what has arrived so far.
    HttpRequest parseHttp(const QByteArray &data);

    class HttpServer : public QObject
    {
        Q_OBJECT
    public:
        // Returns the full wire response for a request from a DS. cipher: what TLS negotiated ("SSLv3 RC4-MD5"), empty
        // on plain HTTP.
        using Handler = std::function<QByteArray(const HttpRequest &request, const QString &peerIp, bool secure, const QString &cipher)>;

        HttpServer(const QString &service, Handler handler, QObject *parent = nullptr);
        ~HttpServer() override;

        // tls == nullptr: plain HTTP. With secure = true and no context, connections are accepted and refused
        // with a reason (so the live view can say "no certificate" instead of nothing).
        ServiceState start(const QHostAddress &ip, quint16 port, bool secure, std::shared_ptr<const Tls::ServerContext> tls,
                           const QString &noTlsReason = {});
        void stop();

    signals:
        // TLS handshake failed or the DS left during it (peer IP, plain reason).
        void secureFailed(const QString &peerIp, const QString &reason);

    private:
        QString service_;
        Handler handler_;
        QTcpServer *server_ = nullptr;
        bool secure_ = false;
        std::shared_ptr<const Tls::ServerContext> tls_;
        QString noTlsReason_;
    };
}

#endif
