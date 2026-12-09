/*
 * This file is part of PokeGiftPlus.
 */

#include "NetTest.hpp"
#include "Helpers.hpp"
#include <Core/Net/HttpServer.hpp>
#include <Core/Net/Server.hpp>
#include <Core/Wfc/Nintendo.hpp>
#include <QElapsedTimer>
#include <QJsonArray>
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

    QByteArray vectorFile(const QString &ref)
    {
        for (const QJsonValue &v : vectors("formats.json")["files"].toArray())
            if (v["ref"].toString() == ref)
                return toQ(hexBytes(v["input_hex"]));
        return {};
    }

    // Sends raw bytes, reads until the server closes (HTTP/1.0).
    QByteArray exchange(quint16 port, const QByteArray &request, bool *closed = nullptr)
    {
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, port);
        if (!s.waitForConnected(3000))
            return {};
        s.write(request);
        QByteArray out;
        QElapsedTimer t;
        t.start();
        while (s.state() == QAbstractSocket::ConnectedState && t.elapsed() < 5000)
        {
            s.waitForReadyRead(200);
            out += s.readAll();
            QCoreApplication::processEvents();
        }
        out += s.readAll();
        if (closed)
            *closed = s.state() != QAbstractSocket::ConnectedState;
        return out;
    }

    QByteArray post(const QString &path, const QList<QPair<QString, QString>> &fields)
    {
        QStringList parts;
        for (const auto &f : fields)
            parts << f.first + "=" + QString::fromStdString(Wfc::b64encode(f.second.toStdString()));
        const QByteArray body = parts.join('&').toLatin1();
        return "POST " + path.toLatin1() + " HTTP/1.0\r\nHost: dls1.nintendowifi.net\r\nContent-Type: application/x-www-form-urlencoded\r\n"
            + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
    }

    QByteArray bodyOf(const QByteArray &wire)
    {
        return wire.mid(wire.indexOf("\r\n\r\n") + 4);
    }
}

void NetTest::httpFraming()
{
    auto r = Net::parseHttp("GET / HTTP/1.0\r\nHost: conntest.nintendowifi.net\r\n\r\n");
    QVERIFY(r.complete);
    QCOMPARE(r.method, QStringLiteral("GET"));
    QCOMPARE(r.path, QStringLiteral("/"));
    r = Net::parseHttp("POST /ac HTTP/1.0\r\nContent-Length: 10\r\n\r\nabc");
    QVERIFY(!r.complete);
    QVERIFY(!r.bad);
    r = Net::parseHttp("POST /ac HTTP/1.0\r\ncontent-length: 3\r\n\r\nabcdef");
    QVERIFY(r.complete);
    QCOMPARE(r.body, QByteArray("abc"));
    r = Net::parseHttp("POST /ac HTTP/1.0\r\nHost: x"); // headers not finished
    QVERIFY(!r.complete);
    QVERIFY(Net::parseHttp("\x16\x03garbage\r\n\r\n").bad);

    // On a socket: the request arrives in pieces; the answer is HTTP/1.0 and the server closes the connection.
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    lib.load();
    Net::Certificates certs(dir.path());
    Net::Profiles profiles(dir.path());
    Net::Server server(&lib, &certs, &profiles);
    const quint16 http = freePort();
    QVERIFY(server.start("127.0.0.1", { freePort(), http, freePort(), freePort(), freePort() }));
    QTcpSocket s;
    s.connectToHost(QHostAddress::LocalHost, http);
    QVERIFY(s.waitForConnected(3000));
    s.write("GET / HTTP/1.0\r\nHo");
    s.flush();
    QTest::qWait(100);
    s.write("st: conntest.nintendowifi.net\r\n\r\n");
    QByteArray out;
    QElapsedTimer t;
    t.start();
    while (s.state() == QAbstractSocket::ConnectedState && t.elapsed() < 5000)
    {
        QTest::qWait(20); // the server runs in this thread
        out += s.readAll();
    }
    out += s.readAll();
    QVERIFY(out.startsWith("HTTP/1.0 200 OK\r\nDate: "));
    QVERIFY(out.contains("\r\nContent-Type: text/html\r\nX-Organization: Nintendo\r\nContent-Length: 2\r\n\r\nok"));
    QVERIFY(out.endsWith("\r\n\r\nok"));
    QCOMPARE(s.state(), QAbstractSocket::UnconnectedState);
}

void NetTest::wholeSession()
{
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    const QString mew = lib.importData("mew.pcd", vectorFile("g4_pcd_mew_all")).added[0].sha1;
    const QString victini = lib.importData("victini.pgf", vectorFile("g5_pgf_victini")).added[0].sha1;
    QCOMPARE(lib.arm("IPGF", mew), QString());
    QCOMPARE(lib.arm("IREF", victini), QString());
    Net::Certificates certs(dir.path());
    certs.load();
    Net::Profiles profiles(dir.path());
    Net::Server server(&lib, &certs, &profiles);
    const Net::Ports ports { freePort(), freePort(), freePort(), freePort(), freePort() };
    QVERIFY(server.start("127.0.0.1", ports));
    for (const auto &st : server.states())
        QCOMPARE(int(st.kind), int(Net::ServiceState::Kind::Running));

    // DNS over UDP: a Nintendo name, then the DS's root query.
    QUdpSocket udp;
    udp.bind(QHostAddress::LocalHost, 0);
    const QByteArray aQuery = toQ(Util::fromHex("beef0100000100000000000004646c73310c6e696e74656e646f77696669036e65740000010001"));
    udp.writeDatagram(aQuery, QHostAddress::LocalHost, ports.dns);
    QTRY_VERIFY_WITH_TIMEOUT(udp.hasPendingDatagrams(), 3000);
    QByteArray reply = udp.receiveDatagram().data();
    QCOMPARE(reply.left(4), QByteArray::fromHex("beef8180"));
    QCOMPARE(reply.right(4), QByteArray::fromHex("7f000001"));
    udp.writeDatagram(QByteArray::fromHex("1234010000010000000000000000000100"), QHostAddress::LocalHost, ports.dns);
    QTRY_VERIFY_WITH_TIMEOUT(udp.hasPendingDatagrams(), 3000);
    reply = udp.receiveDatagram().data();
    QCOMPARE(reply.left(4), QByteArray::fromHex("12348180"));
    // DNS over TCP: same answer with a 2-byte length.
    QTcpSocket tcp;
    tcp.connectToHost(QHostAddress::LocalHost, ports.dns);
    QVERIFY(tcp.waitForConnected(3000));
    tcp.write(QByteArray::fromHex("0027") + aQuery);
    QTRY_VERIFY_WITH_TIMEOUT(tcp.bytesAvailable() >= 2 || tcp.waitForReadyRead(50), 3000);
    QByteArray tcpReply = tcp.readAll();
    QCOMPARE(tcpReply.mid(2, 4), QByteArray::fromHex("beef8180"));

    // Gen 4: SoulSilver FR.
    QVERIFY(exchange(ports.http, "GET / HTTP/1.0\r\n\r\n").endsWith("ok"));
    QVERIFY(bodyOf(exchange(ports.http, post("/ac", { { "action", "login" }, { "gamecd", "IPGF" } }))).startsWith("challenge="));
    QVERIFY(bodyOf(exchange(ports.http, post("/ac", { { "action", "SVCLOC" }, { "svc", "9000" }, { "gamecd", "IPGF" } }))).startsWith("retry="));
    QCOMPARE(bodyOf(exchange(ports.http, post("/download", { { "action", "count" }, { "gamecd", "IPGF" } }))), QByteArray("1"));
    const QByteArray list = bodyOf(exchange(ports.http, post("/download", { { "action", "list" }, { "gamecd", "IPGF" } })));
    QCOMPARE(list, (mew.left(12) + ".myg\t\t\t\t\t936\r\n").toLatin1());
    const QByteArray name = list.left(list.indexOf('\t'));
    const QByteArray contents = exchange(ports.http, post("/download", { { "action", "contents" }, { "gamecd", "IPGF" }, { "contents", name } }));
    QVERIFY(contents.contains("Content-Type: application/x-dsdl\r\n"));
    QCOMPARE(bodyOf(contents), toQ(Event::pcdToMyg(Util::fromHex(vectorFile("g4_pcd_mew_all").toHex().toStdString()))));

    // Nothing armed for Platinum FR: count 0, empty list is CRLF.
    QCOMPARE(bodyOf(exchange(ports.http, post("/download", { { "action", "count" }, { "gamecd", "CPUF" } }))), QByteArray("0"));
    QCOMPARE(bodyOf(exchange(ports.http, post("/download", { { "action", "list" }, { "gamecd", "CPUF" } }))), QByteArray("\r\n"));

    // Gen 5: Black 2 FR, sent the AltWFC way (gamecd of White, rhgamecd of the game, attr1 MYSTERY_F).
    const QList<QPair<QString, QString>> g5 { { "gamecd", "IRAO" }, { "rhgamecd", "IREF" }, { "attr1", "MYSTERY_F" } };
    QCOMPARE(bodyOf(exchange(ports.http, post("/download", QList<QPair<QString, QString>> { { "action", "count" } } + g5))), QByteArray("1"));
    const QByteArray list5 = bodyOf(exchange(ports.http, post("/download", QList<QPair<QString, QString>> { { "action", "list" } } + g5)));
    QCOMPARE(list5, (victini.left(12) + ".bin\t\tMYSTERY_F\t800000\t\t720\r\n").toLatin1());
    const QByteArray bin = bodyOf(exchange(
        ports.http, post("/download", QList<QPair<QString, QString>> { { "action", "contents" }, { "contents", victini.left(12) + ".bin" } } + g5)));
    QCOMPARE(bin.size(), 720);
    QCOMPARE(bin, toQ(Event::buildWc5full(Util::fromHex(vectorFile("g5_pgf_victini").toHex().toStdString()), { "Black", "White", "Black 2", "White 2" }, "fr")));

    // A request over TLS shows the cipher in its step.
    server.respond("POST", "/ac", post("/ac", { { "action", "login" }, { "gamecd", "IPGF" } }).split('\n').last(), "127.0.0.1", true, "SSLv3 RC4-MD5");
    QVERIFY(server.sessions()->sessions().last().steps.last().detail.endsWith(" · SSLv3 RC4-MD5"));

    // HTTPS without a certificate: the connection is refused with a reason recorded as a failed login.
    QSignalSpy spy(&server, &Net::Server::stepRecorded);
    exchange(ports.https, QByteArray::fromHex("16030000410100003d0300"));
    QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(), 3000);
    const auto step = spy.last().at(1).value<Net::SessionStep>();
    QCOMPARE(step.name, QStringLiteral("login"));
    QVERIFY(!step.ok);

    // The session from 127.0.0.1 holds every step in order, the last download delivered.
    const auto &sessions = server.sessions()->sessions();
    QCOMPARE(sessions.size(), 1);
    QStringList names;
    for (const auto &s : sessions[0].steps)
        names << s.name;
    QCOMPARE(names.mid(0, 7), QStringList({ "dns", "dns", "conntest", "login", "svcloc", "count", "list" }));
    QCOMPARE(sessions[0].lastStep("download")->ok, true);
    server.stop();
    QVERIFY(QFile::exists(dir.filePath("sessions.jsonl")));
}

void NetTest::bindPolicy()
{
    using Net::BindOutcome;
    const QHostAddress chosen("192.168.1.20"), any(QHostAddress::AnyIPv4);
    QList<QHostAddress> tried;
    QAbstractSocket::SocketError next = QAbstractSocket::SocketAccessError;
    auto open = [&](const QHostAddress &a) {
        tried << a;
        return a == any && next == QAbstractSocket::UnknownSocketError; // only the any-address can succeed
    };
    auto lastError = [&] { return qMakePair(next, QStringLiteral("Permission denied")); };

    // Chosen IP first; permission denied there -> the any-address.
    Net::setBindPolicyForTests(0, false);
    next = QAbstractSocket::UnknownSocketError;
    auto realOpen = [&](const QHostAddress &a) {
        tried << a;
        return a == any;
    };
    auto accessError = [&] { return qMakePair(QAbstractSocket::SocketAccessError, QStringLiteral("Permission denied")); };
    BindOutcome o = Net::bindWithPolicy(chosen, realOpen, accessError);
    QVERIFY(o.ok);
    QVERIFY(o.fellBack);
    QCOMPARE(o.address, any);
    QCOMPARE(tried, QList<QHostAddress>({ chosen, any }));

    // Address in use on the chosen IP: no retry elsewhere, the error is reported.
    tried.clear();
    auto inUse = [&] { return qMakePair(QAbstractSocket::AddressInUseError, QStringLiteral("in use")); };
    o = Net::bindWithPolicy(chosen, [&](const QHostAddress &a) { tried << a; return false; }, inUse);
    QVERIFY(!o.ok);
    QCOMPARE(o.error, QAbstractSocket::AddressInUseError);
    QCOMPARE(tried.size(), 1);

    // Both refused: the first error (permission denied on the chosen IP) is the one reported.
    tried.clear();
    next = QAbstractSocket::SocketAccessError;
    o = Net::bindWithPolicy(chosen, open, lastError);
    QVERIFY(!o.ok);
    QCOMPARE(o.error, QAbstractSocket::SocketAccessError);
    QCOMPARE(tried.size(), 2);

    // Any-address first (the macOS default): one attempt, on 0.0.0.0.
    Net::setBindPolicyForTests(1, false);
    tried.clear();
    o = Net::bindWithPolicy(chosen, realOpen, accessError);
    QVERIFY(o.ok);
    QVERIFY(!o.fellBack);
    QCOMPARE(tried, QList<QHostAddress>({ any }));

    // The whole server, with the system refusing every specific address (as macOS does below 1024):
    // all five services start on 0.0.0.0, and DNS still tells the DS the chosen address.
    Net::setBindPolicyForTests(0, true);
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    lib.load();
    Net::Certificates certs(dir.path());
    Net::Profiles profiles(dir.path());
    Net::Server server(&lib, &certs, &profiles);
    const Net::Ports ports { freePort(), freePort(), freePort(), freePort(), freePort() };
    const bool started = server.start("127.0.0.1", ports);
    const auto states = server.states();
    QUdpSocket udp;
    udp.bind(QHostAddress::LocalHost, 0);
    udp.writeDatagram(toQ(Util::fromHex("beef0100000100000000000004646c73310c6e696e74656e646f77696669036e65740000010001")), QHostAddress::LocalHost,
                      ports.dns);
    QTRY_VERIFY_WITH_TIMEOUT(udp.hasPendingDatagrams(), 3000);
    const QByteArray reply = udp.receiveDatagram().data();
    server.stop();
    Net::setBindPolicyForTests(-1, false);
    QVERIFY(started);
    QCOMPARE(states.size(), 5);
    for (const auto &s : states)
    {
        QCOMPARE(int(s.kind), int(Net::ServiceState::Kind::Running));
        QVERIFY(s.anyAddress);
        QVERIFY(s.address.startsWith("0.0.0.0:"));
        QVERIFY(s.listenNote.contains("refused the chosen address"));
    }
    QCOMPARE(reply.right(4), QByteArray::fromHex("7f000001"));
}

void NetTest::portInUse()
{
    // A port another program holds. Linux and macOS: held on 0.0.0.0, it conflicts with a listener on 127.0.0.1
    // (Linux) and on 0.0.0.0 (macOS). Windows lets a program take a specific address on a port someone else holds on
    // 0.0.0.0 (the more specific listener gets that address's traffic: no conflict, the app really receives the DS),
    // so there the other program holds the address the app asks for (first Windows CI run, 2026-12-09).
    QTcpServer holder;
#ifdef Q_OS_WIN
    QVERIFY(holder.listen(QHostAddress::LocalHost, 0));
#else
    QVERIFY(holder.listen(QHostAddress::AnyIPv4, 0));
#endif
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    lib.load();
    Net::Certificates certs(dir.path());
    Net::Profiles profiles(dir.path());
    Net::Server server(&lib, &certs, &profiles);
    QVERIFY(!server.start("127.0.0.1", { freePort(), holder.serverPort(), freePort(), freePort(), freePort() }));
    const auto states = server.states();
    QCOMPARE(int(states[0].kind), int(Net::ServiceState::Kind::Running));
    QCOMPARE(int(states[1].kind), int(Net::ServiceState::Kind::InUse));
    QVERIFY(states[1].message.contains("already used by another program"));
    QVERIFY(!server.start("10.254.254.254", { freePort(), freePort(), freePort(), freePort(), freePort() }));
    QCOMPARE(int(server.states()[0].kind), int(Net::ServiceState::Kind::NoAddress));
}
