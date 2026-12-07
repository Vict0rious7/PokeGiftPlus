/*
 * This file is part of PokeGiftPlus.
 */

#include "ProtocolTest.hpp"
#include "Helpers.hpp"
#include <Core/Event/Formats.hpp>
#include <Core/Event/G4Text.hpp>
#include <Core/Event/GameCodes.hpp>
#include <Core/Event/Zip.hpp>
#include <Core/Net/Dns.hpp>
#include <Core/Util/Base64.hpp>
#include <Core/Util/Sha1.hpp>
#include <Core/Wfc/Handler.hpp>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTest>

namespace
{
    QJsonValue opt(const std::optional<int> &v)
    {
        return v ? QJsonValue(*v) : QJsonValue();
    }

    QJsonArray arr(const std::vector<std::string> &v)
    {
        QJsonArray a;
        for (const auto &s : v)
            a.append(QString::fromStdString(s));
        return a;
    }

    QJsonObject parsedJson(const Event::Parsed &p)
    {
        return QJsonObject { { "format", QString::fromStdString(p.format) },
                             { "gen", p.gen },
                             { "title", QString::fromStdString(p.title) },
                             { "card_id", opt(p.cardId) },
                             { "content",
                               QJsonObject { { "kind", QString::fromStdString(p.content.kind) },
                                             { "species", opt(p.content.species) },
                                             { "item", opt(p.content.item) },
                                             { "label", QString::fromStdString(p.content.label) } } },
                             { "games", arr(p.games) },
                             { "langs", p.langs ? QJsonValue(arr(*p.langs)) : QJsonValue() },
                             { "payload_sha1", QString::fromStdString(p.payloadSha1) } };
    }

    QMap<QString, QJsonObject> fileVectors()
    {
        QMap<QString, QJsonObject> files;
        for (const QJsonValue &v : vectors("formats.json")["files"].toArray())
        {
            files[v.toObject()["ref"].toString()] = v.toObject();
        }
        return files;
    }

    Event::Parsed parseRef(const QJsonObject &f)
    {
        auto r = Event::parse(f["filename"].toString().toStdString(), hexBytes(f["input_hex"]));
        if (!r.parsed)
            qFatal("vector %s should parse", qPrintable(f["ref"].toString()));
        return *r.parsed;
    }
}

void ProtocolTest::sha1AndBase64()
{
    QCOMPARE(QString::fromStdString(Util::sha1Hex(Util::toBytes("abc"))), QStringLiteral("a9993e364706816aba3e25717850c26c9cd0d89d"));
    QCOMPARE(QString::fromStdString(Util::sha1Hex({})), QStringLiteral("da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    Bytes million(1000000, 'a');
    QCOMPARE(QString::fromStdString(Util::sha1Hex(million)), QStringLiteral("34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
    QCOMPARE(QString::fromStdString(Util::base64Encode(Util::toBytes("login"))), QStringLiteral("bG9naW4="));
    QVERIFY(!Util::base64Decode("bG9n=W4="));
    QVERIFY(!Util::base64Decode("bG9"));
}

void ProtocolTest::nintendoBase64()
{
    const QJsonObject v = vectors("nintendo_b64.json");
    for (const QJsonValue &c : v["encode"].toArray())
    {
        const Bytes plain = hexBytes(c["plain_hex"]);
        QCOMPARE(QString::fromStdString(Wfc::b64encode(Util::toString(plain))), c["encoded"].toString());
        auto dec = Wfc::b64decode(c["encoded"].toString().toStdString());
        QVERIFY(dec);
        QCOMPARE(hex(Util::toBytes(*dec)), hex(plain));
    }
    for (const QJsonValue &c : v["parse_body"].toArray())
    {
        const Wfc::Params p = Wfc::parseBody(c["body"].toString().toStdString());
        const QJsonObject want = c["params"].toObject();
        QCOMPARE(static_cast<qsizetype>(p.size()), want.size());
        for (auto it = want.begin(); it != want.end(); ++it)
        {
            QCOMPARE(QString::fromLatin1(p.at(it.key().toStdString()).c_str()), it.value().toString());
        }
    }
    for (const QJsonValue &c : v["format_body"].toArray())
    {
        std::vector<std::pair<std::string, std::string>> pairs;
        for (const QJsonValue &p : c["pairs"].toArray())
        {
            pairs.emplace_back(p[0].toString().toStdString(), p[1].toString().toStdString());
        }
        QCOMPARE(QString::fromStdString(Wfc::formatBody(pairs)), c["body"].toString());
    }
}

void ProtocolTest::gameCodes()
{
    const QJsonObject v = vectors("game_codes.json");
    QStringList known;
    for (const auto &c : Event::knownCodes())
        known << QString::fromStdString(c);
    QStringList want;
    for (const QJsonValue &c : v["known_codes"].toArray())
        want << c.toString();
    QCOMPARE(known, want);
    for (const QJsonValue &c : v["parse"].toArray())
    {
        auto g = Event::parseCode(c["code"].toString().toStdString());
        if (c["game"].isNull())
        {
            QVERIFY2(!g, qPrintable(c["code"].toString()));
            continue;
        }
        QVERIFY2(g, qPrintable(c["code"].toString()));
        const QJsonObject w = c["game"].toObject();
        QCOMPARE(QString::fromStdString(g->code), w["code"].toString());
        QCOMPARE(QString::fromStdString(g->game), w["game"].toString());
        QCOMPARE(g->gen, w["gen"].toInt());
        QCOMPARE(QString::fromStdString(g->lang), w["lang"].toString());
    }
    const QJsonObject attr = v["attr_lang"].toObject();
    for (auto it = attr.begin(); it != attr.end(); ++it)
        QCOMPARE(QString(QChar::fromLatin1(Event::attrLetter(it.key().toStdString()))), it.value().toString());
    const QJsonObject ids = v["lang_id"].toObject();
    for (auto it = ids.begin(); it != ids.end(); ++it)
    {
        QCOMPARE(Event::languageId(it.key().toStdString()), it.value().toInt());
        QCOMPARE(QString::fromStdString(Event::languageFromId(it.value().toInt())), it.key());
    }
}

void ProtocolTest::g4Text()
{
    for (const QJsonValue &c : vectors("g4text.json")["cases"].toArray())
    {
        QCOMPARE(QString::fromStdString(Event::decodeG4(hexBytes(c["hex"]))), c["text"].toString());
    }
}

void ProtocolTest::g4LineBreaks()
{
    // "Lock Capsule" + 0xE000 + "Unofficial" (layout of a real HGSS card): 0xE000 is the games' line break.
    Bytes b;
    for (std::uint16_t v : { 0x136, 0x153, 0x147, 0xE000, 0x13F, 0xFFFE, 0x140, 0xFFFF, 0x141 })
        Util::put16(b, v);
    QCOMPARE(QString::fromStdString(Event::decodeG4(b)), QStringLiteral("Loc\nU\nV"));
}

void ProtocolTest::g4Charmap()
{
    // The whole character table, glyph by glyph, against the reference's (with its gender-sign normalisation).
    const QJsonObject v = vectors("g4_charmap.json");
    const QJsonObject normalize = v["normalize"].toObject();
    int checked = 0;
    auto check = [&](const QJsonArray &table, int start) {
        for (int i = 0; i < table.size(); i++)
        {
            QString want = table[i].toString();
            if (want.trimmed().isEmpty())
            {
                continue; // unmapped, or whitespace (stripped when alone)
            }
            want = normalize.value(want).toString(want);
            Bytes b;
            Util::put16(b, static_cast<std::uint16_t>(start + i));
            Util::put16(b, 0xFFFF);
            QCOMPARE(QString::fromStdString(Event::decodeG4(b)), want);
            checked++;
        }
    };
    check(v["int"].toArray(), v["int_start"].toInt());
    check(v["kor"].toArray(), v["kor_start"].toInt());
    QVERIFY(checked > 2500);
}

void ProtocolTest::crypto()
{
    const QJsonObject v = vectors("crypto.json");
    for (const QJsonValue &c : v["pk4"].toArray())
    {
        auto dec = Event::decryptPk4(hexBytes(c["encrypted_hex"]));
        QVERIFY(dec);
        QCOMPARE(hex(*dec), c["decrypted_hex"].toString());
        QCOMPARE(int(Util::u16(*dec, 8)), c["species"].toInt());
    }
    for (const QJsonValue &c : v["crc16_ccitt_false"].toArray())
    {
        QCOMPARE(int(Event::crc16Ccitt(hexBytes(c["hex"]))), c["crc16"].toInt());
    }
    QCOMPARE(int(Event::crc16Ccitt(Util::toBytes("123456789"))), 0x29B1);
}

void ProtocolTest::formats()
{
    for (const QJsonValue &value : vectors("formats.json")["files"].toArray())
    {
        const QJsonObject c = value.toObject();
        const Bytes data = hexBytes(c["input_hex"]);
        auto r = Event::parse(c["filename"].toString().toStdString(), data);
        if (c["rejected"].toBool())
        {
            QVERIFY2(!r.parsed, qPrintable(c["ref"].toString()));
            if (c.contains("reason"))
                QCOMPARE(QString::fromStdString(r.reason), c["reason"].toString());
            continue;
        }
        QVERIFY2(r.parsed, qPrintable(c["ref"].toString() + ": " + QString::fromStdString(r.reason)));
        const QJsonObject got = parsedJson(*r.parsed);
        const QJsonObject want = c["parsed"].toObject();
        for (auto it = want.begin(); it != want.end(); ++it)
        {
            QVERIFY2(got[it.key()] == it.value(), qPrintable(c["ref"].toString() + " field " + it.key()));
        }
        for (const QJsonValue &pay : c["payloads"].toArray())
        {
            const Bytes out = Event::payload(r.parsed->format, data, r.parsed->games, pay["lang"].toString().toStdString());
            QCOMPARE(QString::fromStdString(Util::sha1Hex(out)), pay["sha1"].toString());
            QCOMPARE(hex(out), pay["hex"].toString());
        }
    }
}

void ProtocolTest::compat()
{
    const auto files = fileVectors();
    for (const QJsonValue &value : vectors("compat.json")["cases"].toArray())
    {
        const QJsonObject c = value.toObject();
        const Event::Parsed p = parseRef(files[c["ref"].toString()]);
        auto game = Event::parseCode(c["code"].toString().toStdString());
        QVERIFY(game);
        const QString why = QString::fromStdString(Event::whyNotCompatible(p, *game));
        QCOMPARE(why.isEmpty(), c["ok"].toBool());
        QCOMPARE(why, c["why_not"].isNull() ? QString() : c["why_not"].toString());
    }
}

void ProtocolTest::dsResponses()
{
    const auto files = fileVectors();
    int checked = 0;
    for (const QJsonValue &value : vectors("ds_responses.json")["scenarios"].toArray())
    {
        const QJsonObject s = value.toObject();
        std::map<std::string, Wfc::ArmedEvent> table;
        const QJsonObject armed = s["armed"].toObject();
        for (auto it = armed.begin(); it != armed.end(); ++it)
        {
            const QJsonObject f = files[QJsonValue(it.value())["ref"].toString()];
            const Event::Parsed p = parseRef(f);
            table[it.key().toStdString()] = Wfc::ArmedEvent { QJsonValue(it.value())["id"].toString().toStdString(), p.format, hexBytes(f["input_hex"]), p };
        }
        const QJsonObject rq = s["request"].toObject();
        const Wfc::Request req { rq["method"].toString().toStdString(), rq["path"].toString().toStdString(),
                                 Util::toString(hexBytes(rq["body_hex"])) };
        const auto now = QDateTime::fromString(s["now"].toString(), Qt::ISODate).toSecsSinceEpoch();
        const Wfc::Response r = Wfc::handle(
            req,
            [&](const std::string &code) -> std::optional<Wfc::ArmedEvent> {
                auto it = table.find(code);
                if (it == table.end())
                    return std::nullopt;
                return it->second;
            },
            now);
        const QString name = s["name"].toString();
        const QJsonObject step = s["step"].toObject();
        // One deliberate difference: a Gen 5 list line carries the requesting cartridge's version bit (what the
        // emulator harness proved on all four games), the reference the file's whole mask.
        QString wantWire = s["response"]["wire_hex"].toString();
        QString wantDetail = step["detail"].toString();
        if (auto [game, code] = Wfc::resolveGame(Wfc::parseBody(req.body)); game && game->gen == 5)
        {
            const QString bit = QString::number(Event::g5Mask({ game->game }), 16).toUpper();
            QString text = QString::fromLatin1(QByteArray::fromHex(wantWire.toLatin1()));
            text.replace(QRegularExpression("\\t(MYSTERY_.)\\t[0-9A-F]+\\t"), QStringLiteral("\t\\1\t") + bit + "\t");
            wantWire = QString::fromLatin1(text.toLatin1().toHex());
            wantDetail.replace(QRegularExpression("the listed '[0-9A-F]+'"), "the listed '" + bit + "'");
        }
        QCOMPARE(QString::fromStdString(r.step.name), step["name"].toString());
        QCOMPARE(r.step.ok, step["ok"].toBool());
        QCOMPARE(QString::fromUtf8(r.step.detail.c_str()), wantDetail);
        QCOMPARE(QString::fromStdString(r.step.gamecd), step["gamecd"].isNull() ? QString() : step["gamecd"].toString());
        const QString got = hex(r.wire());
        const QString want = wantWire;
        QVERIFY2(got == want, qPrintable(name));
        checked++;
    }
    QVERIFY(checked >= 30);
}

void ProtocolTest::v1Gen4ByteExact()
{
    // What v1 itself answered (recorded by Tools/v1_golden.py), minus its meaningless "Server:" line.
    // The list line names the file by our 12-char id instead of v1's file name; everything else is identical.
    const QJsonObject v = vectors("v1_gen4.json");
    const auto files = fileVectors();
    const QJsonObject f = files[v["event_ref"].toString()];
    const Event::Parsed p = parseRef(f);
    const Bytes data = hexBytes(f["input_hex"]);
    const std::string id = Util::sha1Hex(data).substr(0, 12);
    const std::string v1Name = v["v1_event_name"].toString().toStdString();
    const Wfc::ArmedLookup lookup = [&](const std::string &code) -> std::optional<Wfc::ArmedEvent> {
        if (code != "CPUF")
            return std::nullopt;
        return Wfc::ArmedEvent { id, p.format, data, p };
    };
    for (const QJsonValue &value : v["cases"].toArray())
    {
        const QJsonObject c = value.toObject();
        std::string body = c["body"].toString().toStdString();
        if (c["name"].toString() == QLatin1String("dls1 contents"))
        {
            body = body.substr(0, body.rfind("contents=")) + "contents=" + Wfc::b64encode(id + ".myg");
        }
        const Wfc::Response r = Wfc::handle({ c["method"].toString().toStdString(), c["path"].toString().toStdString(), body }, lookup,
                                            v["now"].toInteger());
        std::string want = Util::toString(hexBytes(c["v1_wire_hex"]));
        const auto server = want.find("Server: ");
        QVERIFY(server != std::string::npos);
        want.erase(server, want.find("\r\n", server) + 2 - server);
        if (c["name"].toString() == QLatin1String("dls1 list"))
        {
            want.replace(want.find(v1Name), v1Name.size(), id + ".myg");
            // Content-Length follows the name's length.
            const auto cl = want.find("Content-Length: ");
            const auto eol = want.find("\r\n", cl);
            want.replace(cl, eol - cl, "Content-Length: " + std::to_string(want.size() - want.find("\r\n\r\n") - 4));
        }
        QVERIFY2(Util::toString(r.wire()) == want, qPrintable(c["name"].toString()));
    }
}

void ProtocolTest::dns()
{
    for (const QJsonValue &value : vectors("dns.json")["cases"].toArray())
    {
        const QJsonObject c = value.toObject();
        const QStringList parts = c["server_ip"].toString().split('.');
        const std::array<std::uint8_t, 4> ip { static_cast<std::uint8_t>(parts[0].toInt()), static_cast<std::uint8_t>(parts[1].toInt()),
                                               static_cast<std::uint8_t>(parts[2].toInt()), static_cast<std::uint8_t>(parts[3].toInt()) };
        auto a = Net::answerDns(hexBytes(c["query_hex"]), ip);
        const QString name = c["name"].toString();
        if (c["response_hex"].isNull())
        {
            QVERIFY2(!a, qPrintable(name));
            continue;
        }
        QVERIFY2(a, qPrintable(name));
        QVERIFY2(hex(a->reply) == c["response_hex"].toString(), qPrintable(name));
    }
    // The DS's root query: type 0, class 256, answered NOERROR with the SOA.
    Bytes root = Util::fromHex("abcd0100000100000000000000000000000100");
    root.resize(17);
    root = Util::fromHex("abcd010000010000000000000000000100");
    auto a = Net::answerDns(root, { 10, 0, 0, 1 });
    QVERIFY(a);
    QCOMPARE(int(a->kind), int(Net::DnsAnswer::Kind::Root));
    QCOMPARE(a->qtype, 0);
    QCOMPARE(a->qclass, 256);
    QCOMPARE(int(a->reply[3] & 0x0F), 0); // NOERROR
    QCOMPARE(int(a->reply[9]), 1); // one authority record
}

void ProtocolTest::zip()
{
    const QJsonObject v = vectors("zip.json");
    for (const QJsonValue &value : v["cases"].toArray())
    {
        std::string error;
        auto entries = Event::readZip(hexBytes(value["zip_hex"]), error);
        QVERIFY2(entries, error.c_str());
        QMap<QString, Bytes> byName;
        for (const auto &e : *entries)
        {
            QVERIFY2(e.error.empty(), e.error.c_str());
            byName[QString::fromStdString(e.name)] = e.data;
        }
        QVERIFY(!byName.contains("Gen 4/")); // folders are skipped
        const QJsonObject want = v["entries"].toObject();
        for (auto it = want.begin(); it != want.end(); ++it)
        {
            QCOMPARE(hex(byName.value(it.key())), it.value().toString());
        }
    }
    std::string error;
    QVERIFY(!Event::readZip(Util::toBytes("not a zip at all, just text"), error));
    QVERIFY(!error.empty());
}
