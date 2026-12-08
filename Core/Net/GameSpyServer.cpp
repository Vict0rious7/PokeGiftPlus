/*
 * This file is part of PokeGiftPlus.
 */

#include "GameSpyServer.hpp"
#include <QNetworkDatagram>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

namespace Net
{
    namespace
    {
        // One GPCM connection; owns its socket, deletes itself when the DS leaves.
        class GpcmConnection : public QObject
        {
        public:
            GpcmConnection(QTcpSocket *socket, GameSpyServer *server, const GameSpy::Gpcm::Hooks &hooks) :
                QObject(server), socket_(socket), server_(server), gpcm_(hooks)
            {
                socket->setParent(this);
                peer_ = QHostAddress(socket->peerAddress().toIPv4Address()).toString();
                connect(socket, &QTcpSocket::readyRead, this, [this] { read(); });
                connect(socket, &QTcpSocket::disconnected, this, [this] {
                    if (gpcm_.droppedAfterLogin())
                        emit server_->droppedAfterLogin(peer_, QString::fromStdString(gpcm_.gamecd()), gpcm_.profileId());
                    deleteLater();
                });
                QTimer::singleShot(10 * 60 * 1000, this, [this] { socket_->abort(); }); // the DS sends ka while it stays
                socket->write(QByteArray::fromStdString(gpcm_.greeting()));
            }

        private:
            void read()
            {
                const QByteArray in = socket_->readAll();
                const std::string out = gpcm_.feed(in.toStdString());
                for (const auto &e : gpcm_.takeEvents())
                {
                    emit server_->step(peer_, QString::fromStdString(e.step), e.ok, QString::fromStdString(e.detail),
                                       QString::fromStdString(e.gamecd));
                }
                if (!out.empty())
                    socket_->write(QByteArray::fromStdString(out));
                if (gpcm_.loggedOut())
                    socket_->disconnectFromHost();
            }

            QTcpSocket *socket_;
            GameSpyServer *server_;
            GameSpy::Gpcm gpcm_;
            QString peer_;
        };
    }

    GameSpyServer::GameSpyServer(GameSpy::Gpcm::Hooks hooks, QObject *parent) : QObject(parent), hooks_(std::move(hooks))
    {
    }

    GameSpyServer::~GameSpyServer()
    {
        stop();
    }

    QList<ServiceState> GameSpyServer::start(const QHostAddress &ip, quint16 availablePort, quint16 gpcmPort)
    {
        stop();
        ServiceState avail;
        avail.service = QStringLiteral("GameSpy check");
        avail.address = QStringLiteral("%1:%2").arg(ip.toString()).arg(availablePort);
        udp_ = new QUdpSocket(this);
        const BindOutcome u = bindWithPolicy(
            ip, [this, availablePort](const QHostAddress &a) { return udp_->bind(a, availablePort); },
            [this] { return qMakePair(udp_->error(), udp_->errorString()); });
        if (u.ok)
        {
            describeListen(avail, u, availablePort);
            avail.kind = ServiceState::Kind::Running;
            connect(udp_, &QUdpSocket::readyRead, this, [this] {
                while (udp_ && udp_->hasPendingDatagrams())
                {
                    const QNetworkDatagram d = udp_->receiveDatagram(4096);
                    const QByteArray data = d.data();
                    const QString peer = QHostAddress(d.senderAddress().toIPv4Address()).toString();
                    if (auto a = GameSpy::availability(Bytes(data.begin(), data.end())))
                    {
                        udp_->writeDatagram(reinterpret_cast<const char *>(a->reply.data()), qint64(a->reply.size()), d.senderAddress(),
                                            quint16(d.senderPort()));
                        emit step(peer, QStringLiteral("gs-avail"), true, QStringLiteral("%1: available").arg(QString::fromStdString(a->gamename)), {});
                    }
                }
            });
        }
        else
        {
            describeBindError(avail, u.error, u.errorString, availablePort, ip.toString(), QStringLiteral("UDP"));
            udp_->deleteLater();
            udp_ = nullptr;
        }

        ServiceState login;
        login.service = QStringLiteral("GameSpy login");
        login.address = QStringLiteral("%1:%2").arg(ip.toString()).arg(gpcmPort);
        tcp_ = new QTcpServer(this);
        const BindOutcome t = bindWithPolicy(
            ip, [this, gpcmPort](const QHostAddress &a) { return tcp_->listen(a, gpcmPort); },
            [this] { return qMakePair(tcp_->serverError(), tcp_->errorString()); });
        if (t.ok)
        {
            describeListen(login, t, gpcmPort);
            login.kind = ServiceState::Kind::Running;
            connect(tcp_, &QTcpServer::newConnection, this, [this] {
                while (QTcpSocket *s = tcp_->nextPendingConnection())
                    new GpcmConnection(s, this, hooks_);
            });
        }
        else
        {
            describeBindError(login, t.error, t.errorString, gpcmPort, ip.toString(), QStringLiteral("TCP"));
            tcp_->deleteLater();
            tcp_ = nullptr;
        }
        return { avail, login };
    }

    void GameSpyServer::stop()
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
    }
}
