/*
 * This file is part of PokeGiftPlus.
 *
 * For each recorded request, in order, the app must answer:
 * - conntest: 200;
 * - NAS: the same fields in the same order with the same returncd / locator / svchost / echoed userid (token,
 *   challenge and datetime are per run);
 * - DLS1 count: the same body; list: the same columns after the file name (attr1, version mask, attr3, size);
 * - DLS1 contents (asked with the name we listed): the recorded file, byte for byte (sha1), when the event the
 *   harness served is found under POKEGIFTPLUS_TEST_EVENTS (a folder, searched recursively; events are never in the
 *   repo); else a synthetic event of the same generation, and then only the size is compared.
 * The session must end as "delivered".
 */

#include "ReplayTest.hpp"
#include "Helpers.hpp"
#include <Core/Event/Library.hpp>
#include <Core/Net/Server.hpp>
#include <Core/Util/Sha1.hpp>
#include <Core/Wfc/Nintendo.hpp>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

namespace
{
    QString fixturesDir()
    {
        return QStringLiteral(VECTORS_DIR "/../Fixtures/sessions");
    }

    QByteArray b64(const QJsonValue &v)
    {
        return QByteArray::fromBase64(v.toString().toLatin1());
    }

    // Nintendo form body -> ordered (key, decoded value)
    QList<QPair<QString, QString>> fields(const QByteArray &body)
    {
        QList<QPair<QString, QString>> out;
        for (const QByteArray &part : body.split('&'))
        {
            const qsizetype eq = part.indexOf('=');
            if (eq < 0)
                continue;
            const auto one = Wfc::parseBody(part.toStdString());
            const std::string key = one.begin()->first;
            out.append({ QString::fromStdString(key), QString::fromLatin1(one.begin()->second.c_str()) });
        }
        return out;
    }

    QByteArray synthetic(int gen, QString &name)
    {
        const char *ref = gen == 4 ? "g4_pcd_mew_all" : "g5_pgf_victini";
        name = gen == 4 ? "mew.pcd" : "victini.pgf";
        for (const QJsonValue &v : vectors("formats.json")["files"].toArray())
            if (v["ref"].toString() == QLatin1String(ref))
                return toQ(hexBytes(v["input_hex"]));
        return {};
    }

    // The event the harness served, if POKEGIFTPLUS_TEST_EVENTS holds it.
    QString findEvent(const QString &sha1)
    {
        const QString root = qEnvironmentVariable("POKEGIFTPLUS_TEST_EVENTS");
        if (root.isEmpty())
            return {};
        QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            const QString p = it.next();
            QFile f(p);
            if (f.size() > 4096 || !f.open(QIODevice::ReadOnly))
                continue;
            const QByteArray data = f.readAll();
            if (QString::fromStdString(Util::sha1Hex(Bytes(data.begin(), data.end()))) == sha1)
                return p;
        }
        return {};
    }
}

void ReplayTest::sessions_data()
{
    QTest::addColumn<QString>("file");
    const QStringList files = QDir(fixturesDir()).entryList({ "*.json" }, QDir::Files, QDir::Name);
    QVERIFY(files.size() >= 10);
    for (const QString &f : files)
        QTest::newRow(qPrintable(f.section('-', 0, 0))) << QDir(fixturesDir()).filePath(f);
}

void ReplayTest::sessions()
{
    QFETCH(QString, file);
    QFile f(file);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonArray exchanges = QJsonDocument::fromJson(f.readAll()).array();
    const QString cartridge = QFileInfo(file).fileName().left(4);
    const int gen = cartridge.startsWith("IR") ? 5 : 4;

    // The event: the one the harness served if available, else synthetic.
    QString servedSha1;
    int servedSize = 0;
    for (const QJsonValue &x : exchanges)
        if (x["response"].isObject() && x["response"].toObject().contains("body_sha1"))
        {
            servedSha1 = x["response"]["body_sha1"].toString();
            servedSize = x["response"]["body_size"].toInt();
        }
    QVERIFY(!servedSha1.isEmpty());
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    const QString real = findEvent(servedSha1);
    Event::ImportResult imported;
    if (!real.isEmpty())
    {
        imported = lib.importPaths({ real });
    }
    else
    {
        QString name;
        const QByteArray data = synthetic(gen, name);
        imported = lib.importData(name, data);
    }
    QCOMPARE(imported.added.size(), 1);
    QCOMPARE(lib.arm(cartridge, imported.added[0].sha1), QString());
    if (real.isEmpty())
        qInfo("%s: synthetic event (set POKEGIFTPLUS_TEST_EVENTS to compare the served file byte for byte)", qPrintable(cartridge));

    Net::Certificates certs(dir.path());
    Net::Profiles profiles(dir.path());
    Net::Server server(&lib, &certs, &profiles);
    const QString ds = QStringLiteral("10.0.0.2");
    QByteArray listedName;
    for (const QJsonValue &x : exchanges)
    {
        const QJsonObject rq = x["request"].toObject();
        const QJsonObject want = x["response"].toObject();
        const QString path = rq["path"].toString();
        QByteArray body = b64(rq["body_b64"]);
        const auto sent = fields(body);
        QString action;
        for (const auto &kv : sent)
            if (kv.first == "action")
                action = kv.second.toLower();
        if (path == "/download" && action == "contents")
        {
            // The DS asks for the name it was listed: ours.
            QList<QByteArray> parts = body.split('&');
            for (QByteArray &p : parts)
                if (p.startsWith("contents="))
                    p = "contents=" + QByteArray::fromStdString(Wfc::b64encode(listedName.toStdString()));
            body = parts.join('&');
        }
        const QByteArray wire = server.respond(rq["method"].toString(), path, body, ds, true);
        const QByteArray got = wire.mid(wire.indexOf("\r\n\r\n") + 4);
        const int status = wire.mid(9, 3).toInt();
        const QString where = cartridge + " " + rq["method"].toString() + " " + path + " " + action;
        QVERIFY2(status == want["status"].toInt(), qPrintable(where));

        if (path == "/ac" || path == "/pr")
        {
            const auto mine = fields(got);
            const auto theirs = fields(b64(want["body_b64"]));
            QStringList mk, tk;
            for (const auto &kv : mine)
                mk << kv.first;
            for (const auto &kv : theirs)
                tk << kv.first;
            QVERIFY2(mk == tk, qPrintable(where + ": " + mk.join(',') + " vs " + tk.join(',')));
            for (int i = 0; i < mine.size(); i++)
            {
                const QString k = mine[i].first;
                if (k == "token" || k == "challenge" || k == "datetime")
                    continue;
                QVERIFY2(mine[i].second == theirs[i].second, qPrintable(where + " field " + k));
            }
        }
        else if (path == "/download" && action == "count")
        {
            QCOMPARE(got, b64(want["body_b64"]));
        }
        else if (path == "/download" && action == "list")
        {
            const QList<QByteArray> mine = got.split('\t'), theirs = b64(want["body_b64"]).split('\t');
            QCOMPARE(mine.size(), 6);
            if (!real.isEmpty())
                QVERIFY2(mine.mid(1) == theirs.mid(1), qPrintable(where + ": " + got + " vs " + b64(want["body_b64"])));
            else
                QCOMPARE(mine.mid(1, 3), theirs.mid(1, 3)); // attr1, mask, attr3 (the size depends on the event)
            listedName = mine[0];
        }
        else if (path == "/download" && action == "contents")
        {
            if (!real.isEmpty())
                QCOMPARE(QString::fromStdString(Util::sha1Hex(Bytes(got.begin(), got.end()))), servedSha1);
            QCOMPARE(int(got.size()), servedSize);
        }
    }
    const auto &sessions = server.sessions()->sessions();
    QCOMPARE(sessions.size(), 1);
    QCOMPARE(Net::Session::resultKey(sessions[0].result()), QStringLiteral("delivered"));
    QCOMPARE(sessions[0].gamecd, cartridge);
}
