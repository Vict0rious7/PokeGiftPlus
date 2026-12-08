/*
 * This file is part of PokeGiftPlus.
 * The servers on real sockets (127.0.0.1, high ports): HTTP/1.0 framing, DNS over UDP and TCP, a whole Gen 4 and
 * Gen 5 session over plain HTTP, the HTTPS port without a certificate, bind errors.
 */

#ifndef NETTEST_HPP
#define NETTEST_HPP

#include <QObject>

class NetTest : public QObject
{
    Q_OBJECT
private slots:
    void httpFraming();
    void wholeSession();
    void portInUse();
    void bindPolicy();
};

#endif
