/*
 * This file is part of PokeGiftPlus.
 */

#include "DnsServer.hpp"
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

namespace Net
{
    DnsServer::DnsServer(QObject *parent) : QObject(parent)
    {
    }

    DnsServer::~DnsServer()
    {
        stop();
    }

    ServiceState DnsServer::start(const QHostAddress &ip, quint16 port)
    {
        stop();
        ServiceState state;
        state.service = QStringLiteral("DNS");
        state.address = QStringLiteral("%1:%2").arg(ip.toString()).arg(port);
        const quint32 v4 = ip.toIPv4Address();
        ip_ = { static_cast<std::uint8_t>(v4 >> 24), static_cast<std::uint8_t>(v4 >> 16), static_cast<std::uint8_t>(v4 >> 8),
                static_cast<std::uint8_t>(v4) };

        udp_ = new QUdpSocket(this);
        const BindOutcome u = bindWithPolicy(
            ip, [this, port](const QHostAddress &a) { return udp_->bind(a, port); },
            [this] { return qMakePair(udp_->error(), udp_->errorString()); });
        if (!u.ok)
        {
            describeBindError(state, u.error, u.errorString, port, ip.toString(), QStringLiteral("UDP"));
            stop();
            return state;
        }
        describeListen(state, u, port);
        connect(udp_, &QUdpSocket::readyRead, this, &DnsServer::readUdp);

        tcp_ = new QTcpServer(this);
        const BindOutcome t = bindWithPolicy(
            ip, [this, port](const QHostAddress &a) { return tcp_->listen(a, port); },
            [this] { return qMakePair(tcp_->serverError(), tcp_->errorString()); });
        if (!t.ok)
        {
            describeBindError(state, t.error, t.errorString, port, ip.toString(), QStringLiteral("TCP"));
            stop();
            return state;
        }
        connect(tcp_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = tcp_->nextPendingConnection())
            {
                s->setParent(this); // not the QTcpServer's: stop() deletes that one
                buffers_.insert(s, {});
                connect(s, &QTcpSocket::readyRead, this, [this, s] { readTcp(s); });
                connect(s, &QTcpSocket::disconnected, this, [this, s] {
                    if (buffers_.remove(s))
                        s->deleteLater();
                });
                QTimer::singleShot(10000, s, [s] { s->disconnectFromHost(); });
            }
        });
        state.kind = ServiceState::Kind::Running;
        return state;
    }

    void DnsServer::stop()
    {
        if (udp_)
        {
            udp_->close();
            udp_->deleteLater();
            udp_ = nullptr;
        }
        if (tcp_)
        {
            tcp_->close();
            tcp_->deleteLater();
            tcp_ = nullptr;
        }
        const auto sockets = buffers_.keys();
        buffers_.clear();
        for (QTcpSocket *s : sockets)
        {
            s->disconnect(this);
            s->abort();
            s->deleteLater();
        }
    }

    std::optional<DnsAnswer> DnsServer::answer(const QByteArray &query, const QHostAddress &peer)
    {
        auto a = answerDns(Bytes(query.begin(), query.end()), ip_);
        if (a)
        {
            const QHostAddress v4(peer.toIPv4Address());
            emit answered(v4.toString(), *a);
        }
        return a;
    }

    void DnsServer::readUdp()
    {
        while (udp_ && udp_->hasPendingDatagrams())
        {
            const QNetworkDatagram d = udp_->receiveDatagram(4096);
            if (auto a = answer(d.data(), d.senderAddress()))
            {
                udp_->writeDatagram(reinterpret_cast<const char *>(a->reply.data()), static_cast<qint64>(a->reply.size()), d.senderAddress(),
                                    static_cast<quint16>(d.senderPort()));
            }
        }
    }

    void DnsServer::readTcp(QTcpSocket *s)
    {
        QByteArray &buf = buffers_[s];
        buf += s->readAll();
        while (buf.size() >= 2)
        {
            const int len = (static_cast<quint8>(buf[0]) << 8) | static_cast<quint8>(buf[1]);
            if (buf.size() < 2 + len)
            {
                return;
            }
            const QByteArray query = buf.mid(2, len);
            buf.remove(0, 2 + len);
            if (auto a = answer(query, s->peerAddress()))
            {
                QByteArray out;
                out.append(static_cast<char>(a->reply.size() >> 8));
                out.append(static_cast<char>(a->reply.size() & 0xFF));
                out.append(reinterpret_cast<const char *>(a->reply.data()), static_cast<qsizetype>(a->reply.size()));
                s->write(out);
            }
        }
    }
}
