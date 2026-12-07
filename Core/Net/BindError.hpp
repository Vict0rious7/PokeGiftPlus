/*
 * This file is part of PokeGiftPlus.
 * Plain words for a port that can't be opened, per OS (docs/DESIGN.md, "Network and permissions").
 */

#ifndef NET_BINDERROR_HPP
#define NET_BINDERROR_HPP

#include <QAbstractSocket>
#include <QString>

namespace Net
{
    struct ServiceState
    {
        enum class Kind
        {
            Stopped,
            Running,
            InUse, // port in use
            NoPermission, // needs rights for ports < 1024
            NoAddress, // the IP isn't on this computer (any more)
            Error
        };
        QString service; // "DNS", "HTTP", "HTTPS"
        Kind kind = Kind::Stopped;
        QString address; // "192.168.1.20:53"
        QString message; // plain sentence, empty when running fine
        QString fixCommand; // Linux: the one command to run (with a Copy button)
        QString note; // running, but with a caveat ("no certificate yet")
    };

    // Fills kind, message and fixCommand from a failed bind.
    void describeBindError(ServiceState &state, QAbstractSocket::SocketError error, const QString &errorString, quint16 port,
                           const QString &ip, const QString &protocol);
    QString kindKey(ServiceState::Kind kind); // stopped, running, in-use, no-permission, no-address, error
}

#endif
