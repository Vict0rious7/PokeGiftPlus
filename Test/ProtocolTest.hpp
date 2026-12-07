/*
 * This file is part of PokeGiftPlus.
 * Plain C++ protocol parts against the vectors: Nintendo base64, game codes, Gen 4 text, PK4 crypto, CRC,
 * formats + payloads, compatibility, DS responses, DNS, v1 byte-exactness, zips.
 */

#ifndef PROTOCOLTEST_HPP
#define PROTOCOLTEST_HPP

#include <QObject>

class ProtocolTest : public QObject
{
    Q_OBJECT
private slots:
    void sha1AndBase64();
    void nintendoBase64();
    void gameCodes();
    void g4Text();
    void g4LineBreaks();
    void g4Charmap();
    void crypto();
    void formats();
    void compat();
    void dsResponses();
    void v1Gen4ByteExact();
    void dns();
    void zip();
};

#endif
