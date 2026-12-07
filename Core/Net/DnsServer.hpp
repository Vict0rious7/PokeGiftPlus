/*
 * This file is part of PokeGiftPlus.
 * DNS on UDP and TCP, bound to the chosen interface's IP (not 0.0.0.0: avoids systemd-resolved and others).
 */

#ifndef NET_DNSSERVER_HPP
#define NET_DNSSERVER_HPP

#include <Core/Net/BindError.hpp>
#include <Core/Net/Dns.hpp>
#include <QHash>
#include <QHostAddress>
#include <QObject>

class QTcpServer;
class QTcpSocket;
class QUdpSocket;

namespace Net
{
    class DnsServer : public QObject
    {
        Q_OBJECT
    public:
        explicit DnsServer(QObject *parent = nullptr);
        ~DnsServer() override;

        // Opens UDP and TCP; the state says Running only if both are open (UDP is what the DS uses).
        ServiceState start(const QHostAddress &ip, quint16 port);
        void stop();

    signals:
        void answered(const QString &peerIp, const Net::DnsAnswer &answer);

    private:
        void readUdp();
        void readTcp(QTcpSocket *socket);
        std::optional<DnsAnswer> answer(const QByteArray &query, const QHostAddress &peer);

        QUdpSocket *udp_ = nullptr;
        QTcpServer *tcp_ = nullptr;
        QHash<QTcpSocket *, QByteArray> buffers_;
        std::array<std::uint8_t, 4> ip_ {};
    };
}

#endif
