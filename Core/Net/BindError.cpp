/*
 * This file is part of PokeGiftPlus.
 */

#include "BindError.hpp"
#include <QCoreApplication>

namespace Net
{
    namespace
    {
        // Which program usually holds a port, per OS.
        QString usualHolder(quint16 port)
        {
#if defined(Q_OS_WIN)
            if (port == 53)
                return QStringLiteral("On Windows this is usually Internet Connection Sharing (Mobile Hotspot) or a DNS server.");
            if (port == 80)
                return QStringLiteral("On Windows this is usually IIS, Skype or another program using http.sys (World Wide Web Publishing Service).");
            if (port == 443)
                return QStringLiteral("On Windows this is usually IIS, VMware or another web server.");
#elif defined(Q_OS_MACOS)
            if (port == 53)
                return QStringLiteral("On a Mac this is usually Internet Sharing, Docker or a DNS tool (dnsmasq).");
            if (port == 80 || port == 443)
                return QStringLiteral("On a Mac this is usually Docker or a local web server (Apache, nginx).");
#else
            if (port == 53)
                return QStringLiteral("On Linux this is usually dnsmasq, systemd-resolved or libvirt, or Docker.");
            if (port == 80 || port == 443)
                return QStringLiteral("On Linux this is usually a web server (Apache, nginx) or Docker.");
#endif
            return {};
        }
    }

    namespace
    {
        int anyFirstOverride = -1;
        bool refuseSpecificForTests = false;
    }

    void setBindPolicyForTests(int anyFirst, bool refuseSpecific)
    {
        anyFirstOverride = anyFirst;
        refuseSpecificForTests = refuseSpecific;
    }

    bool listensOnAnyFirst()
    {
        if (anyFirstOverride >= 0)
            return anyFirstOverride == 1;
#if defined(Q_OS_MACOS)
        return true;
#else
        return false;
#endif
    }

    BindOutcome bindWithPolicy(const QHostAddress &chosen, const std::function<bool(const QHostAddress &)> &open,
                               const std::function<QPair<QAbstractSocket::SocketError, QString>()> &lastError)
    {
        const QHostAddress any(QHostAddress::AnyIPv4);
        auto attempt = [&](const QHostAddress &a, QAbstractSocket::SocketError &error, QString &text) {
            if (refuseSpecificForTests && a != any)
            {
                error = QAbstractSocket::SocketAccessError;
                text = QStringLiteral("Permission denied (simulated)");
                return false;
            }
            if (open(a))
                return true;
            const auto e = lastError();
            error = e.first;
            text = e.second;
            return false;
        };
        BindOutcome out;
        if (listensOnAnyFirst())
        {
            out.address = any;
            out.ok = attempt(any, out.error, out.errorString);
            return out;
        }
        out.address = chosen;
        if (attempt(chosen, out.error, out.errorString))
        {
            out.ok = true;
            return out;
        }
        if (out.error == QAbstractSocket::SocketAccessError)
        {
            QAbstractSocket::SocketError e2;
            QString t2;
            if (attempt(any, e2, t2))
            {
                out.ok = true;
                out.address = any;
                out.fellBack = true;
            }
            // else: report the first error (permission denied on the chosen IP), with its remedy
        }
        return out;
    }

    void describeListen(ServiceState &state, const BindOutcome &outcome, quint16 port)
    {
        state.address = QStringLiteral("%1:%2").arg(outcome.address.toString()).arg(port);
        state.anyAddress = outcome.address == QHostAddress(QHostAddress::AnyIPv4);
        if (!outcome.ok || !state.anyAddress)
            state.listenNote.clear();
        else if (outcome.fellBack)
            state.listenNote = QStringLiteral("the system refused the chosen address, so it listens on every network of this computer");
        else
            state.listenNote = QStringLiteral("listens on every network of this computer (the Mac default: macOS lets apps open ports "
                                              "below 1024 only there)");
    }

    QString kindKey(ServiceState::Kind kind)
    {
        switch (kind)
        {
        case ServiceState::Kind::Stopped:
            return "stopped";
        case ServiceState::Kind::Running:
            return "running";
        case ServiceState::Kind::InUse:
            return "in-use";
        case ServiceState::Kind::NoPermission:
            return "no-permission";
        case ServiceState::Kind::NoAddress:
            return "no-address";
        case ServiceState::Kind::Error:
            return "error";
        }
        return {};
    }

    void describeBindError(ServiceState &state, QAbstractSocket::SocketError error, const QString &errorString, quint16 port,
                           const QString &ip, const QString &protocol)
    {
        const QString where = QStringLiteral("%1 port %2").arg(protocol).arg(port);
        state.fixCommand.clear();
        switch (error)
        {
        case QAbstractSocket::AddressInUseError:
        {
            state.kind = ServiceState::Kind::InUse;
            state.message = QStringLiteral("%1 is already used by another program, so %2 can't start. Quit that program and start again.")
                                .arg(where, state.service);
            const QString holder = usualHolder(port);
            if (!holder.isEmpty())
            {
                state.message += ' ' + holder;
            }
            break;
        }
        case QAbstractSocket::SocketAccessError:
            state.kind = ServiceState::Kind::NoPermission;
#if defined(Q_OS_LINUX)
            state.message = QStringLiteral("Linux only lets programs with a special permission use ports below 1024 (%1). "
                                           "Run this command in a terminal, then start the server again.")
                                .arg(where);
            if (qEnvironmentVariableIsSet("APPIMAGE"))
            {
                // An AppImage is mounted read-only at each start: setcap can't stick, the sysctl can (until reboot).
                state.fixCommand = QStringLiteral("sudo sysctl -w net.ipv4.ip_unprivileged_port_start=53");
            }
            else
            {
                state.fixCommand = QStringLiteral("sudo setcap 'cap_net_bind_service=+ep' \"%1\"").arg(QCoreApplication::applicationFilePath());
            }
#elif defined(Q_OS_WIN)
            state.message = QStringLiteral("Windows refused %1 to this app. Windows may have reserved it (Hyper-V, WSL and Docker "
                                           "reserve port ranges; this command lists them), or a security program blocks it.")
                                .arg(where);
            state.fixCommand = QStringLiteral("netsh interface ipv4 show excludedportrange protocol=%1").arg(protocol.toLower());
#else
            state.message = QStringLiteral("This system refused %1 to this app (permission denied).").arg(where);
#endif
            break;
        case QAbstractSocket::SocketAddressNotAvailableError:
            state.kind = ServiceState::Kind::NoAddress;
            state.message = QStringLiteral("The address %1 isn't on this computer any more (Wi-Fi changed?). Pick the network "
                                           "again in Settings.")
                                .arg(ip);
            break;
        default:
            state.kind = ServiceState::Kind::Error;
            state.message = QStringLiteral("%1 can't open %2: %3").arg(state.service, where, errorString);
            break;
        }
    }
}
