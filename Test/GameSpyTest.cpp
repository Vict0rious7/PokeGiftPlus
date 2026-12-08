/*
 * This file is part of PokeGiftPlus.
 * Golden values computed with the harness server's own Python formulas (server/gamespy.py, hashlib, zlib).
 */

#include "GameSpyTest.hpp"
#include "Helpers.hpp"
#include <Core/Net/Profiles.hpp>
#include <Form/Diagnosis.hpp>
#include <Core/Net/Server.hpp>
#include <Core/Util/Md5.hpp>
#include <Core/Wfc/GameSpy.hpp>
#include <Core/Wfc/Nintendo.hpp>
#include <QElapsedTimer>
#include <QNetworkDatagram>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUdpSocket>

namespace
{
    quint16 freePort()
    {
        QTcpServer s;
        s.listen(QHostAddress::LocalHost, 0);
        return s.serverPort();
    }

    // Deterministic "random": the same character repeated.
    std::string fixedRandom(const std::string &alphabet, int n)
    {
        return std::string(static_cast<std::size_t>(n), alphabet[1]);
    }

    // Reads GPCM messages until one ends with \final\.
    QByteArray readMessage(QTcpSocket &s)
    {
        QByteArray out;
        QElapsedTimer t;
        t.start();
        while (!out.endsWith("\\final\\") && t.elapsed() < 3000)
        {
            QTest::qWait(10);
            out += s.readAll();
        }
        return out;
    }
}

namespace
{
    // NAS login over the app's handler, then a GPCM login on the socket; returns the connected GPCM socket.
    void gameSpyLogin(Net::Server &server, const Net::Ports &ports, QTcpSocket &gpcm, const QString &peer)
    {
        const QByteArray body = "action=" + QByteArray::fromStdString(Wfc::b64encode("login")) + "&gsbrcd="
            + QByteArray::fromStdString(Wfc::b64encode("IRAJ2a5qhqt")) + "&userid=" + QByteArray::fromStdString(Wfc::b64encode("6295690606888"))
            + "&gamecd=" + QByteArray::fromStdString(Wfc::b64encode("IRDF"));
        const QByteArray wire = server.respond("POST", "/ac", body, peer, true, "SSLv3 RC4-MD5");
        const auto nas = Wfc::parseBody(wire.mid(wire.indexOf("\r\n\r\n") + 4).toStdString());
        gpcm.connectToHost(QHostAddress::LocalHost, ports.gpcm);
        QVERIFY(gpcm.waitForConnected(3000));
        const auto lc1 = GameSpy::parse(readMessage(gpcm).toStdString());
        const std::string client(32, 'c');
        gpcm.write(QByteArray::fromStdString("\\login\\\\challenge\\" + client + "\\authtoken\\" + nas.at("token") + "\\response\\"
                                             + GameSpy::loginHash(nas.at("challenge"), nas.at("token"), client, lc1.fields.at("challenge"))
                                             + "\\id\\1\\final\\"));
        QVERIFY(readMessage(gpcm).startsWith("\\lc\\2\\"));
    }
}

void GameSpyTest::md5()
{
    QCOMPARE(QString::fromStdString(Util::md5Hex("abc")), QStringLiteral("900150983cd24fb0d6963f7d28e17f72"));
    QCOMPARE(QString::fromStdString(Util::md5Hex("")), QStringLiteral("d41d8cd98f00b204e9800998ecf8427e"));
    QCOMPARE(QString::fromStdString(Util::md5Hex(std::string(1000, 'a'))), QStringLiteral("cabe45dcc9ae5b66ba86600cca6b8ba8"));
}

void GameSpyTest::messagesAndHash()
{
    const auto m = GameSpy::parse("\\login\\\\challenge\\abc\\authtoken\\NDSx\\id\\1");
    QCOMPARE(QString::fromStdString(m.command), QStringLiteral("login"));
    QCOMPARE(QString::fromStdString(m.fields.at("challenge")), QStringLiteral("abc"));
    QCOMPARE(QString::fromStdString(m.fields.at("authtoken")), QStringLiteral("NDSx"));
    QCOMPARE(QString::fromStdString(GameSpy::format({ { "lc", "1" }, { "challenge", "X" }, { "id", "1" } })),
             QStringLiteral("\\lc\\1\\challenge\\X\\id\\1\\final\\"));

    // UDP 27900 availability check, as White 2 sends it.
    Bytes q { 0x09, 0, 0, 0, 0 };
    for (char c : std::string("syachi2ds"))
        q.push_back(static_cast<std::uint8_t>(c));
    q.push_back(0);
    auto a = GameSpy::availability(q);
    QVERIFY(a);
    QCOMPARE(QString::fromStdString(a->gamename), QStringLiteral("syachi2ds"));
    QCOMPARE(hex(a->reply), QStringLiteral("fefd0900000000"));
    QVERIFY(!GameSpy::availability(Bytes { 0x03, 0, 0, 0, 0 }));

    QCOMPARE(QString::fromStdString(GameSpy::loginHash("01HAQF0U", "NDStoken123", "CLIENTCHALLENGE0123456789abcdef0", "SERVERCHAL")),
             QStringLiteral("00f6929c09e46a1a16eff1538d09040d"));
    QCOMPARE(GameSpy::mintProfileId("6295690606888", "IRAJ2a5qhqt"), 880804480u);
}

void GameSpyTest::friendCodes()
{
    QCOMPARE(GameSpy::friendCode(123456789, "IRAJ"), 352310775061ull);
    QCOMPARE(GameSpy::friendCode(483934113, "IRAJ"), 374146088865ull);
    QCOMPARE(GameSpy::friendCode(1, "ADAJ"), 498216206337ull);
    QCOMPARE(QString::fromStdString(GameSpy::formatFriendCode(352310775061ull)), QStringLiteral("3523-1077-5061"));

    auto c = GameSpy::decodeFriendCode("3523 1077 5061", { "IRAJ" });
    QVERIFY(c.ok);
    QCOMPARE(c.profileId, 123456789u);
    c = GameSpy::decodeFriendCode("3523-1077-5062", { "IRAJ" }); // one digit wrong
    QVERIFY(!c.ok);
    QVERIFY(QString::fromStdString(c.error).contains("digit is probably wrong"));
    QVERIFY(!GameSpy::decodeFriendCode("3523-1077-506", { "IRAJ" }).ok);
    QVERIFY(!GameSpy::decodeFriendCode("abcd-1077-5061", { "IRAJ" }).ok);
}

void GameSpyTest::gpcmDance()
{
    // What a save with no GameSpy profile does (harness notes): login, getprofile, updatepro lastname, getprofile,
    // logout; then a second login, status, updatepro.
    std::map<std::uint32_t, std::map<std::string, std::string>> store;
    const GameSpy::NasLogin nas { "NDStoken", "01HAQF0U", "6295690606888", "IRAJ2a5qhqt", "IRDF" };
    GameSpy::Gpcm::Hooks hooks;
    hooks.findLogin = [&](const std::string &t) -> std::optional<GameSpy::NasLogin> {
        if (t == nas.token)
            return nas;
        return std::nullopt;
    };
    hooks.chooseProfile = [](const GameSpy::NasLogin &l) { return GameSpy::ProfileChoice { GameSpy::mintProfileId(l.userId, l.gsbrcd), "new" }; };
    hooks.loadProfile = [&](std::uint32_t pid) { return store[pid]; };
    hooks.saveProfile = [&](std::uint32_t pid, const std::map<std::string, std::string> &f) { store[pid] = f; };
    hooks.random = fixedRandom;

    GameSpy::Gpcm g(hooks);
    const std::string greeting = g.greeting();
    QCOMPARE(QString::fromStdString(greeting), QStringLiteral("\\lc\\1\\challenge\\BBBBBBBBBB\\id\\1\\final\\"));
    const std::string client = "c0ffeec0ffeec0ffeec0ffeec0ffee00";
    const std::string response = GameSpy::loginHash(nas.challenge, nas.token, client, "BBBBBBBBBB");
    const std::string login = "\\login\\\\challenge\\" + client + "\\authtoken\\" + nas.token + "\\partnerid\\11\\response\\" + response
        + "\\firewall\\1\\port\\0\\productid\\12230\\gamename\\syachi2ds\\namespaceid\\16\\sdkrevision\\59\\quiet\\0\\id\\1\\final\\";
    // Split across two reads.
    QCOMPARE(QString::fromStdString(g.feed(login.substr(0, 40))), QString());
    const auto lc2 = GameSpy::parse(g.feed(login.substr(40)));
    QCOMPARE(QString::fromStdString(lc2.command), QStringLiteral("lc"));
    QCOMPARE(QString::fromStdString(lc2.fields.at("lc")), QStringLiteral("2"));
    QCOMPARE(QString::fromStdString(lc2.fields.at("proof")), QString::fromStdString(GameSpy::loginHash(nas.challenge, nas.token, "BBBBBBBBBB", client)));
    QCOMPARE(QString::fromStdString(lc2.fields.at("profileid")), QStringLiteral("880804480"));
    QCOMPARE(QString::fromStdString(lc2.fields.at("userid")), QStringLiteral("6295690606888"));
    QCOMPARE(QString::fromStdString(lc2.fields.at("uniquenick")), QStringLiteral("IRAJ880804480"));
    auto events = g.takeEvents();
    QCOMPARE(events.size(), std::size_t(1));
    QVERIFY(events[0].ok);
    QVERIFY(QString::fromStdString(events[0].detail).contains("880804480 (new)"));
    QVERIFY(!QString::fromStdString(events[0].detail).contains("didn't match"));

    auto pi = GameSpy::parse(g.feed("\\getprofile\\\\sesskey\\1\\profileid\\880804480\\id\\2\\final\\"));
    QCOMPARE(QString::fromStdString(pi.command), QStringLiteral("pi"));
    QVERIFY(!pi.fields.count("lastname"));
    QCOMPARE(QString::fromStdString(g.feed("\\updatepro\\\\sesskey\\1\\partnerid\\0\\lastname\\abcdefgh\\final\\")), QString());
    pi = GameSpy::parse(g.feed("\\getprofile\\\\sesskey\\1\\profileid\\880804480\\id\\3\\final\\"));
    QCOMPARE(QString::fromStdString(pi.fields.at("lastname")), QStringLiteral("abcdefgh"));
    QCOMPARE(QString::fromStdString(pi.fields.at("id")), QStringLiteral("3"));
    QCOMPARE(QString::fromStdString(g.feed("\\ka\\\\final\\")), QStringLiteral("\\ka\\\\final\\"));
    g.feed("\\logout\\\\sesskey\\1\\final\\");
    QVERIFY(g.loggedOut());
    QCOMPARE(QString::fromStdString(store[880804480].at("lastname")), QStringLiteral("abcdefgh"));

    // An authtoken no NAS login gave out: error 266, failed step.
    GameSpy::Gpcm bad(hooks);
    bad.greeting();
    const auto err = GameSpy::parse(bad.feed("\\login\\\\challenge\\x\\authtoken\\NDSnope\\response\\y\\id\\1\\final\\"));
    QCOMPARE(QString::fromStdString(err.fields.at("err")), QStringLiteral("266"));
    QVERIFY(!bad.takeEvents()[0].ok);
}

void GameSpyTest::profilesStore()
{
    QTemporaryDir dir;
    const GameSpy::NasLogin nas { "t", "c", "6295690606888", "IRAJ2a5qhqt", "IRDF" };
    {
        Net::Profiles p(dir.path());
        p.load();
        auto c = p.choose(nas);
        QCOMPARE(c.profileId, 880804480u);
        QCOMPARE(QString::fromStdString(c.source), QStringLiteral("new"));
        QVERIFY(p.setFriendCode("IRE", "3523-1077-5062").contains("digit"));
        QCOMPARE(p.setFriendCode("IREF", "352310775061"), QString());
        QCOMPARE(p.friendCode("IRE"), QStringLiteral("3523-1077-5061"));
        QVERIFY(!p.setFriendCode("CPU", "352310775061").isEmpty()); // Gen 4: no GameSpy for Mystery Gift
        p.setFields(880804480u, { { "lastname", "abc" } });
    }
    Net::Profiles p(dir.path());
    p.load();
    auto c = p.choose(nas); // remembered, survives a restart
    QCOMPARE(c.profileId, 880804480u);
    QCOMPARE(QString::fromStdString(c.source), QStringLiteral("remembered"));
    QCOMPARE(QString::fromStdString(p.fields(880804480u).at("lastname")), QStringLiteral("abc"));
    c = p.choose({ "t", "c", "6295690606888", "IRAJ2a5qhqt", "IREF" }); // Black 2 has a Friend Code
    QCOMPARE(c.profileId, 123456789u);
    QCOMPARE(QString::fromStdString(c.source), QStringLiteral("friend code"));
    QCOMPARE(p.setFriendCode("IRE", ""), QString());
    QCOMPARE(p.friendCode("IRE"), QString());
}

void GameSpyTest::onSockets()
{
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    lib.load();
    Net::Certificates certs(dir.path());
    Net::Profiles profiles(dir.path());
    profiles.load();
    Net::Server server(&lib, &certs, &profiles);
    const Net::Ports ports { freePort(), freePort(), freePort(), freePort(), freePort() };
    QVERIFY(server.start("127.0.0.1", ports));
    QCOMPARE(server.states().size(), 5);

    // 1. UDP 27900
    QUdpSocket udp;
    udp.bind(QHostAddress::LocalHost, 0);
    udp.writeDatagram(QByteArray("\x09\0\0\0\0syachi2ds\0", 15), QHostAddress::LocalHost, ports.gsAvailable);
    QTRY_VERIFY_WITH_TIMEOUT(udp.hasPendingDatagrams(), 3000);
    QCOMPARE(udp.receiveDatagram().data(), QByteArray::fromHex("fefd0900000000"));

    // 2. NAS login (plain HTTP here): challenge + token
    const QByteArray body = "action=" + QByteArray::fromStdString(Wfc::b64encode("login")) + "&gsbrcd=" + QByteArray::fromStdString(Wfc::b64encode("IRAJ2a5qhqt"))
        + "&userid=" + QByteArray::fromStdString(Wfc::b64encode("6295690606888")) + "&gamecd=" + QByteArray::fromStdString(Wfc::b64encode("IRDF"));
    const QByteArray wire = server.respond("POST", "/ac", body, "127.0.0.1", true);
    const auto nas = Wfc::parseBody(wire.mid(wire.indexOf("\r\n\r\n") + 4).toStdString());
    const std::string token = nas.at("token"), challenge = nas.at("challenge");
    QCOMPARE(challenge.size(), std::size_t(8));
    QVERIFY(token.rfind("NDS", 0) == 0);

    // 3. TCP 29900
    QTcpSocket gpcm;
    gpcm.connectToHost(QHostAddress::LocalHost, ports.gpcm);
    QVERIFY(gpcm.waitForConnected(3000));
    const auto lc1 = GameSpy::parse(readMessage(gpcm).toStdString());
    const std::string serverChallenge = lc1.fields.at("challenge");
    const std::string client(32, 'c');
    gpcm.write(QByteArray::fromStdString("\\login\\\\challenge\\" + client + "\\authtoken\\" + token + "\\partnerid\\11\\response\\"
                                         + GameSpy::loginHash(challenge, token, client, serverChallenge) + "\\gamename\\syachi2ds\\id\\1\\final\\"));
    const auto lc2 = GameSpy::parse(readMessage(gpcm).toStdString());
    QCOMPARE(QString::fromStdString(lc2.fields.at("profileid")), QStringLiteral("880804480"));
    QCOMPARE(QString::fromStdString(lc2.fields.at("proof")), QString::fromStdString(GameSpy::loginHash(challenge, token, serverChallenge, client)));

    // Session: gs-avail, login, gs-login in one Gen 5 session.
    QTRY_VERIFY_WITH_TIMEOUT(server.sessions()->sessions().size() == 1 && server.sessions()->sessions()[0].lastStep("gs-login"), 3000);
    const auto &s = server.sessions()->sessions()[0];
    QVERIFY(s.lastStep("gs-avail")->ok);
    QVERIFY(s.lastStep("gs-login")->ok);
    QVERIFY(s.isGen5());
    QCOMPARE(s.order().indexOf("gs-login"), 4);
    gpcm.write("\\logout\\\\final\\");
    QTRY_COMPARE_WITH_TIMEOUT(gpcm.state(), QAbstractSocket::UnconnectedState, 3000);
    server.stop();
}

void GameSpyTest::profileRefused()
{
    // GameSpy runs on 127.0.0.1, so every DS here is 127.0.0.1: one Server per case.
    auto run = [](int variant, bool &ok, QString &detail) {
        QTemporaryDir dir;
        Event::Library lib(dir.path());
        lib.load();
        Net::Certificates certs(dir.path());
        Net::Profiles profiles(dir.path());
        Net::Server server(&lib, &certs, &profiles);
        const Net::Ports ports { freePort(), freePort(), freePort(), freePort(), freePort() };
        server.start("127.0.0.1", ports);
        QTcpSocket gpcm;
        gameSpyLogin(server, ports, gpcm, "127.0.0.1");
        QTRY_VERIFY_WITH_TIMEOUT(server.sessions()->openSession("127.0.0.1") && server.sessions()->openSession("127.0.0.1")->lastStep("gs-login"), 3000);
        if (variant == 0)
        {
            // 60000: the DS drops the connection without a word after our login answer.
            gpcm.abort();
        }
        else if (variant == 1)
        {
            // 60000, seen from HTTP: the DS starts over with a conntest (GPCM still open).
            server.respond("GET", "/", {}, "127.0.0.1", false);
        }
        else
        {
            // A save that accepts the profile: GPCM messages, then the gift exchange. No failure.
            gpcm.write("\\getprofile\\\\profileid\\880804480\\id\\2\\final\\");
            readMessage(gpcm);
            server.respond("POST", "/ac", "action=" + QByteArray::fromStdString(Wfc::b64encode("SVCLOC")), "127.0.0.1", true, "SSLv3 RC4-MD5");
            gpcm.abort();
            server.respond("GET", "/", {}, "127.0.0.1", false);
        }
        QTest::qWait(200);
        const Net::Session *s = server.sessions()->openSession("127.0.0.1");
        const Net::SessionStep *login = s->lastStep("gs-login");
        detail = login->detail;
        ok = login->ok;
        if (!ok)
        {
            // The earlier "gs-login ok" stays in the step log, but the summary and the Live timeline show the failure.
            QVERIFY(s->summary().contains(QStringLiteral("gs-login ✗")));
            QVERIFY(!s->summary().contains(QStringLiteral("gs-login ✓")));
            const Diagnosis d = diagnose(*s, QDateTime::currentDateTimeUtc());
            QCOMPARE(d.highlight, QStringLiteral("gs-login"));
            QCOMPARE(int(d.action), int(Diagnosis::Action::FriendCode));
        }
        server.stop();
    };
    bool ok0 = true, ok1 = true, ok2 = false;
    QString detail0, detail1, detail2;
    run(0, ok0, detail0);
    QVERIFY(!ok0);
    QVERIFY(detail0.contains("60000"));
    QVERIFY(detail0.contains("880804480"));
    QVERIFY(detail0.contains("closed the GameSpy connection"));
    run(1, ok1, detail1);
    QVERIFY(!ok1);
    QVERIFY(detail1.contains("started over with a connection test"));
    run(2, ok2, detail2);
    QVERIFY(ok2);
    QVERIFY(detail2.contains("(new)"));
}
