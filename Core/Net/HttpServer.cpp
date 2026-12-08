/*
 * This file is part of PokeGiftPlus.
 */

#include "HttpServer.hpp"
#include <Core/Tls/Tls.hpp>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace Net
{
    namespace
    {
        constexpr int maxRequest = 64 * 1024;
        constexpr int idleMs = 30000;
    }

    HttpRequest parseHttp(const QByteArray &data)
    {
        HttpRequest r;
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0)
        {
            r.bad = data.size() > maxRequest;
            return r;
        }
        const QList<QByteArray> lines = data.left(end).split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        if (first.size() < 2 || !first.value(2, "HTTP/").startsWith("HTTP/"))
        {
            r.bad = true;
            return r;
        }
        r.method = QString::fromLatin1(first[0]).toUpper();
        r.path = QString::fromLatin1(first[1]);
        qsizetype length = 0;
        for (qsizetype i = 1; i < lines.size(); i++)
        {
            const QByteArray line = lines[i].trimmed();
            const qsizetype colon = line.indexOf(':');
            if (colon > 0 && line.left(colon).trimmed().toLower() == "content-length")
            {
                bool ok = false;
                length = line.mid(colon + 1).trimmed().toLongLong(&ok);
                if (!ok || length < 0 || length > maxRequest)
                {
                    r.bad = true;
                    return r;
                }
            }
        }
        if (data.size() < end + 4 + length)
        {
            return r;
        }
        r.body = data.mid(end + 4, length);
        r.complete = true;
        return r;
    }

    namespace
    {
        // One DS connection. Deletes itself when the socket is gone.
        class Connection : public QObject
        {
        public:
            Connection(QTcpSocket *socket, HttpServer *server, const HttpServer::Handler &handler, bool secure,
                       std::shared_ptr<const Tls::ServerContext> tls, const QString &noTlsReason) :
                QObject(server), socket_(socket), server_(server), handler_(handler), secure_(secure), tls_(std::move(tls))
            {
                // The socket belongs to this connection (not to the QTcpServer, which stop() deletes).
                socket->setParent(this);
                peer_ = QHostAddress(socket->peerAddress().toIPv4Address()).toString();
                connect(socket, &QTcpSocket::readyRead, this, [this] { read(); });
                connect(socket, &QTcpSocket::disconnected, this, [this] { gone(); });
                QTimer::singleShot(idleMs, this, [this] {
                    if (socket_)
                        socket_->abort();
                });
                if (secure_ && !tls_)
                {
                    // No certificate: say so in the live view, then close.
                    failed(noTlsReason.isEmpty() ? QStringLiteral("no Wii certificate is installed") : noTlsReason);
                    return;
                }
                if (secure_)
                {
                    session_ = std::make_unique<Tls::ServerSession>(*tls_);
                }
            }

        private:
            void read()
            {
                if (!socket_)
                {
                    return;
                }
                if (done_)
                {
                    socket_->readAll();
                    return;
                }
                const QByteArray in = socket_->readAll();
                if (in.isEmpty())
                    return;
                received_ = true;
                if (!session_)
                {
                    buffer_ += in;
                }
                else
                {
                    const bool ok = session_->feed(reinterpret_cast<const std::uint8_t *>(in.constData()), static_cast<std::size_t>(in.size()));
                    flushTls();
                    if (!ok || session_->failed())
                    {
                        failed(QString::fromStdString(session_->error()));
                        return;
                    }
                    const Tls::Bytes plain = session_->takePlaintext();
                    buffer_.append(reinterpret_cast<const char *>(plain.data()), static_cast<qsizetype>(plain.size()));
                }
                const HttpRequest req = parseHttp(buffer_);
                if (req.bad)
                {
                    done_ = true;
                    socket_->disconnectFromHost();
                    return;
                }
                if (!req.complete)
                {
                    return;
                }
                done_ = true;
                const QString cipher = session_ ? QString::fromStdString(session_->cipherName()) : QString();
                const QByteArray wire = handler_(req, peer_, secure_, cipher);
                if (session_)
                {
                    session_->send(reinterpret_cast<const std::uint8_t *>(wire.constData()), static_cast<std::size_t>(wire.size()));
                    session_->close();
                    flushTls();
                }
                else
                {
                    socket_->write(wire);
                }
                socket_->disconnectFromHost(); // HTTP/1.0: close after the response (pending bytes are sent first)
            }

            void flushTls()
            {
                const Tls::Bytes out = session_->takeOutgoing();
                if (!out.empty())
                {
                    socket_->write(reinterpret_cast<const char *>(out.data()), static_cast<qint64>(out.size()));
                }
            }

            void failed(const QString &reason)
            {
                done_ = true;
                emit server_->secureFailed(peer_, reason);
                socket_->disconnectFromHost();
            }

            void gone()
            {
                // The DS left during the handshake without an alert: it refused the certificate, most often.
                if (session_ && received_ && !done_ && !session_->handshakeDone())
                {
                    done_ = true;
                    emit server_->secureFailed(peer_, QStringLiteral("the DS closed the secure connection during the handshake "
                                                                     "(it didn't accept the server certificate)"));
                }
                deleteLater(); // deletes the socket with it
            }

            QPointer<QTcpSocket> socket_;
            HttpServer *server_;
            HttpServer::Handler handler_;
            bool secure_;
            std::shared_ptr<const Tls::ServerContext> tls_;
            std::unique_ptr<Tls::ServerSession> session_;
            QString peer_;
            QByteArray buffer_;
            bool received_ = false;
            bool done_ = false;
        };
    }

    HttpServer::HttpServer(const QString &service, Handler handler, QObject *parent) :
        QObject(parent), service_(service), handler_(std::move(handler))
    {
    }

    HttpServer::~HttpServer()
    {
        stop();
    }

    ServiceState HttpServer::start(const QHostAddress &ip, quint16 port, bool secure, std::shared_ptr<const Tls::ServerContext> tls,
                                   const QString &noTlsReason)
    {
        stop();
        secure_ = secure;
        tls_ = std::move(tls);
        noTlsReason_ = noTlsReason;
        ServiceState state;
        state.service = service_;
        state.address = QStringLiteral("%1:%2").arg(ip.toString()).arg(port);
        server_ = new QTcpServer(this);
        const BindOutcome b = bindWithPolicy(
            ip, [this, port](const QHostAddress &a) { return server_->listen(a, port); },
            [this] { return qMakePair(server_->serverError(), server_->errorString()); });
        if (!b.ok)
        {
            describeBindError(state, b.error, b.errorString, port, ip.toString(), QStringLiteral("TCP"));
            stop();
            return state;
        }
        describeListen(state, b, port);
        connect(server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = server_->nextPendingConnection())
            {
                new Connection(s, this, handler_, secure_, tls_, noTlsReason_);
            }
        });
        state.kind = ServiceState::Kind::Running;
        if (secure && !tls_)
        {
            state.note = noTlsReason.isEmpty() ? QStringLiteral("no certificate yet: the DS can't log in") : noTlsReason;
        }
        return state;
    }

    void HttpServer::stop()
    {
        if (server_)
        {
            server_->close();
            server_->deleteLater();
            server_ = nullptr;
        }
    }
}
