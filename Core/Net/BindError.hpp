/*
 * This file is part of PokeGiftPlus.
 * Plain words for a port that can't be opened, per OS (docs/DESIGN.md, "Network and permissions").
 */

#ifndef NET_BINDERROR_HPP
#define NET_BINDERROR_HPP

#include <QAbstractSocket>
#include <QHostAddress>
#include <functional>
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
        QString service; // "DNS", "HTTP", "HTTPS", "GameSpy check", "GameSpy login"
        Kind kind = Kind::Stopped;
        QString address; // where it listens: "192.168.1.20:53", or "0.0.0.0:53" (every network of this computer)
        bool anyAddress = false; // listens on 0.0.0.0
        QString listenNote; // why it listens on 0.0.0.0, if it does
        QString message; // plain sentence, empty when running fine
        QString fixCommand; // Linux: the one command to run (with a Copy button)
        QString note; // running, but with a caveat ("no certificate yet")
    };

    // Fills kind, message and fixCommand from a failed bind.
    void describeBindError(ServiceState &state, QAbstractSocket::SocketError error, const QString &errorString, quint16 port,
                           const QString &ip, const QString &protocol);
    QString kindKey(ServiceState::Kind kind); // stopped, running, in-use, no-permission, no-address, error

    // Where services listen. The DS is told the chosen IP either way (DNS answers, the IP shown).
    // - macOS: on the any-address (0.0.0.0): macOS lets a normal user open ports below 1024 only there.
    // - Windows, Linux: on the chosen IP (on Linux this avoids systemd-resolved and others on 127.0.0.53:53); if the
    //   system refuses it with "permission denied", once more on the any-address before reporting the first error.
    struct BindOutcome
    {
        bool ok = false;
        QHostAddress address; // where it listens
        bool fellBack = false; // the chosen IP was refused, the any-address was used
        QAbstractSocket::SocketError error = QAbstractSocket::UnknownSocketError; // the first failure
        QString errorString;
    };
    // open(address) binds or listens and returns true on success; lastError() describes its last failure.
    BindOutcome bindWithPolicy(const QHostAddress &chosen, const std::function<bool(const QHostAddress &)> &open,
                               const std::function<QPair<QAbstractSocket::SocketError, QString>()> &lastError);
    // Fills address / anyAddress / listenNote of a state from an outcome.
    void describeListen(ServiceState &state, const BindOutcome &outcome, quint16 port);

    // For tests: anyFirst = -1 platform default, 0 chosen IP first, 1 any-address first; refuseSpecific: act as if the
    // system refused every specific address with "permission denied" (as macOS does for ports below 1024).
    void setBindPolicyForTests(int anyFirst, bool refuseSpecific);
    bool listensOnAnyFirst();
}

#endif
