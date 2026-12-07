/*
 * This file is part of PokeGiftPlus.
 */

#include "Interfaces.hpp"
#include <QNetworkInterface>
#include <QUdpSocket>

namespace Net
{
    namespace
    {
        QString routeIp()
        {
            // Connecting a UDP socket only picks the route: nothing goes out on the network.
            QUdpSocket s;
            s.connectToHost(QHostAddress(QStringLiteral("192.0.2.1")), 9); // TEST-NET-1, never routed anywhere real
            if (!s.waitForConnected(200))
            {
                return {};
            }
            const QHostAddress a = s.localAddress();
            if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isNull())
            {
                return {};
            }
            return a.toString();
        }

        bool isPrivate(const QHostAddress &a)
        {
            return a.isInSubnet(QHostAddress("10.0.0.0"), 8) || a.isInSubnet(QHostAddress("172.16.0.0"), 12)
                || a.isInSubnet(QHostAddress("192.168.0.0"), 16);
        }
    }

    QList<Interface> interfaces()
    {
        QList<Interface> list;
        const QString route = routeIp();
        for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces())
        {
            const auto flags = iface.flags();
            if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) || (flags & QNetworkInterface::IsLoopBack))
            {
                continue;
            }
            for (const QNetworkAddressEntry &e : iface.addressEntries())
            {
                const QHostAddress a = e.ip();
                if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isInSubnet(QHostAddress("169.254.0.0"), 16))
                {
                    continue;
                }
                QString label = iface.humanReadableName();
                if (label != iface.name())
                {
                    label += QStringLiteral(" (%1)").arg(iface.name());
                }
                Interface i { iface.name(), label, a.toString() };
                if (i.ip == route)
                {
                    list.prepend(i);
                }
                else
                {
                    list.append(i);
                }
            }
        }
        return list;
    }

    QString defaultIp()
    {
        const QString route = routeIp();
        if (!route.isEmpty())
        {
            return route;
        }
        const auto list = interfaces();
        for (const auto &i : list)
        {
            if (isPrivate(QHostAddress(i.ip)))
            {
                return i.ip;
            }
        }
        return list.isEmpty() ? QString() : list.first().ip;
    }

    QString dsForm(const QString &ip)
    {
        const QStringList parts = ip.split('.');
        if (parts.size() != 4)
        {
            return ip;
        }
        QStringList out;
        for (const auto &p : parts)
        {
            out << p.rightJustified(3, '0');
        }
        return out.join('.');
    }
}
