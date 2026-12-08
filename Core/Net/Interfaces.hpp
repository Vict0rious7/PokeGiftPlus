/*
 * This file is part of PokeGiftPlus.
 * The machine's IPv4 addresses, and which one the default route uses (that is the DS's DNS by default).
 */

#ifndef NET_INTERFACES_HPP
#define NET_INTERFACES_HPP

#include <QList>
#include <QString>

namespace Net
{
    struct Interface
    {
        QString name; // "en0"
        QString label; // "Wi-Fi (en0)"
        QString ip; // "192.168.1.20"
    };

    // Up, non-loopback IPv4 addresses, default-route one first.
    QList<Interface> interfaces();
    // The address the default route uses (no packet is sent), else the first private address, else empty.
    QString defaultIp();
    // "192.168.001.020": how the DS wants it typed.
    QString dsForm(const QString &ip);
}

#endif
