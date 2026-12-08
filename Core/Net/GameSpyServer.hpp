/*
 * This file is part of PokeGiftPlus.
 * GameSpy for Gen 5: the availability check on UDP 27900 and the presence login (GPCM) on TCP 29900, bound to the
 * chosen interface's IP like the other services. Protocol in Core/Wfc/GameSpy.
 */

#ifndef NET_GAMESPYSERVER_HPP
#define NET_GAMESPYSERVER_HPP

#include <Core/Net/BindError.hpp>
#include <Core/Wfc/GameSpy.hpp>
#include <QHostAddress>
#include <QObject>

class QTcpServer;
class QUdpSocket;

namespace Net
{
    class GameSpyServer : public QObject
    {
        Q_OBJECT
    public:
        GameSpyServer(GameSpy::Gpcm::Hooks hooks, QObject *parent = nullptr);
        ~GameSpyServer() override;

        // Two services: "GameSpy check" (UDP) and "GameSpy login" (TCP).
        QList<ServiceState> start(const QHostAddress &ip, quint16 availablePort, quint16 gpcmPort);
        void stop();

    signals:
        // A session step: gs-avail or gs-login.
        void step(const QString &peerIp, const QString &name, bool ok, const QString &detail, const QString &gamecd);
        // The DS left right after our GameSpy login answer (error 60000 when its save holds another profile).
        void droppedAfterLogin(const QString &peerIp, const QString &gamecd, quint32 profileId);

    private:
        GameSpy::Gpcm::Hooks hooks_;
        QUdpSocket *udp_ = nullptr;
        QTcpServer *tcp_ = nullptr;
    };
}

#endif
