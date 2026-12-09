/*
 * This file is part of PokeGiftPlus.
 */

#include "LibraryTest.hpp"
#include "Helpers.hpp"
#include <Core/Event/Library.hpp>
#include <Core/Net/Session.hpp>
#include <QDir>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

namespace
{
    QByteArray vectorFile(const QString &ref)
    {
        for (const QJsonValue &v : vectors("formats.json")["files"].toArray())
        {
            if (v["ref"].toString() == ref)
                return toQ(hexBytes(v["input_hex"]));
        }
        qFatal("no vector %s", qPrintable(ref));
    }
}

void LibraryTest::importAndReject()
{
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    QVERIFY(lib.events().isEmpty());

    auto r = lib.importData("mew.pcd", vectorFile("g4_pcd_mew_all"));
    QCOMPARE(r.added.size(), 1);
    QCOMPARE(r.added[0].title(), QStringLiteral("Test Mew!"));
    QVERIFY(QFile::exists(dir.filePath("events/" + r.added[0].sha1 + ".pcd")));

    // Same file again, then the .myg made from it (same gift): both skipped with a reason.
    r = lib.importData("copy of mew.pcd", vectorFile("g4_pcd_mew_all"));
    QCOMPARE(r.added.size(), 0);
    QVERIFY(r.skipped[0].second.startsWith("already in your library"));
    r = lib.importData("mew.myg", vectorFile("g4_myg_from_pcd"));
    QCOMPARE(r.added.size(), 0);
    QVERIFY(r.skipped[0].second.contains("same gift"));

    r = lib.importData("gift.pgt", vectorFile("g4_pgt"));
    QCOMPARE(r.skipped.size(), 1);
    QVERIFY(r.skipped[0].second.contains(".pgt holds only the gift"));
    r = lib.importData("notes.txt", "hello");
    QVERIFY(r.skipped[0].second.startsWith("not an event file (.txt)"));
    QCOMPARE(lib.events().size(), 1);
}

void LibraryTest::languageFromFolder()
{
    QCOMPARE(Event::langHintFromPath("/x/DLS1-Files-master/ADAD/10dp.myg"), QStringLiteral("de"));
    QCOMPARE(Event::langHintFromPath("pack.zip/CPUF/180dpp.myg"), QStringLiteral("fr"));
    QCOMPARE(Event::langHintFromPath("C:\\events\\IRAO\\meloetta.bin"), QStringLiteral("en"));
    QCOMPARE(Event::langHintFromPath("ADAD.myg"), QString()); // a file name isn't a folder
    QCOMPARE(Event::langHintFromPath("/x/A3FJ/a.myg"), QString()); // not a Pokémon game code

    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    // A file dropped on its own: language unknown.
    auto r = lib.importData("mew.pcd", vectorFile("g4_pcd_mew_all"));
    QCOMPARE(int(r.added[0].fitsLanguage("de")), int(Event::LibraryEvent::LangFit::Unknown));
    // The same file from two game-code folders: both languages are learnt, nothing is added twice.
    r = lib.importData("ADAD/mew.pcd", vectorFile("g4_pcd_mew_all"));
    QCOMPARE(r.added.size(), 0);
    QCOMPARE(r.hinted, 1);
    QVERIFY(r.skipped.isEmpty());
    r = lib.importData("ADAE/mew.myg", vectorFile("g4_myg_from_pcd")); // the same gift as a .myg
    QCOMPARE(r.hinted, 1);
    r = lib.importData("ADAE/mew.pcd", vectorFile("g4_pcd_mew_all")); // nothing new to learn
    QCOMPARE(r.hinted, 0);
    QCOMPARE(r.skipped.size(), 1);
    QCOMPARE(lib.events()[0].langHints, QStringList({ "de", "en" }));
    QCOMPARE(int(lib.events()[0].fitsLanguage("en")), int(Event::LibraryEvent::LangFit::Yes));
    QCOMPARE(int(lib.events()[0].fitsLanguage("fr")), int(Event::LibraryEvent::LangFit::No));

    // Kept across restarts.
    Event::Library again(dir.path());
    QVERIFY(again.load());
    QCOMPARE(again.events()[0].langHints, QStringList({ "de", "en" }));
}

void LibraryTest::importZipAndFolder()
{
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    const QJsonObject z = vectors("zip.json");
    const QJsonObject deflated = z["cases"][0].toObject();
    auto r = lib.importData("pack.zip", toQ(hexBytes(deflated["zip_hex"])));
    QStringList added;
    for (const auto &e : r.added)
        added << e.originalName;
    QStringList want;
    for (const QJsonValue &n : deflated["added"].toArray())
        want << n.toString();
    QCOMPARE(added, want);
    QStringList skipped;
    for (const auto &s : r.skipped)
        skipped << QFileInfo(s.first).fileName();
    want.clear();
    for (const QJsonValue &n : deflated["skipped"].toArray())
        want << n.toString();
    QCOMPARE(skipped, want);

    // A folder with a zip and a loose file inside.
    QTemporaryDir src;
    QDir(src.path()).mkpath("sub");
    QFile f(src.filePath("sub/pack.zip"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(toQ(hexBytes(z["cases"][1]["zip_hex"])));
    f.close();
    QFile g(src.filePath("karrablast.wc5full"));
    QVERIFY(g.open(QIODevice::WriteOnly));
    g.write(vectorFile("g5_wc5full_bw_fr"));
    g.close();
    QTemporaryDir dir2;
    Event::Library fresh(dir2.path());
    QVERIFY(fresh.load());
    r = fresh.importPaths({ src.path() });
    QCOMPARE(r.added.size(), 3);
    QCOMPARE(fresh.events().size(), 3);
}

void LibraryTest::armAndPersist()
{
    QTemporaryDir dir;
    QString mew, darkrai, victini;
    {
        Event::Library lib(dir.path());
        QVERIFY(lib.load());
        mew = lib.importData("mew.pcd", vectorFile("g4_pcd_mew_all")).added[0].sha1;
        darkrai = lib.importData("darkrai.wc4", vectorFile("g4_wc4_dp_only")).added[0].sha1;
        victini = lib.importData("victini.pgf", vectorFile("g5_pgf_victini")).added[0].sha1;

        QCOMPARE(lib.arm("CPUF", mew), QString());
        QCOMPARE(lib.arm("ipgf", mew), QString());
        QCOMPARE(lib.arm("CPUF", darkrai), QStringLiteral("the card can only be received by Diamond, Pearl, not Platinum"));
        QCOMPARE(lib.arm("IRBF", mew), QStringLiteral("this is a Gen 4 event; IRBF is a Gen 5 game (Black)"));
        QCOMPARE(lib.arm("XXXX", mew), QStringLiteral("XXXX isn't a game code this app knows"));
        QCOMPARE(lib.arm("IREF", victini.left(12)), QString());
        QJsonObject settings { { "theme", "dark" } };
        lib.setSettings(settings);
    }
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    QCOMPARE(lib.events().size(), 3);
    QCOMPARE(lib.armedSha1("CPUF"), mew);
    QCOMPARE(lib.armedSha1("IPGF"), mew);
    QCOMPARE(lib.armedSha1("IREF"), victini);
    QCOMPARE(lib.settings()["theme"].toString(), QStringLiteral("dark"));
    QCOMPARE(lib.codesArmedWith(mew), QStringList({ "CPUF", "IPGF" }));

    auto armed = lib.armedFor("CPUF");
    QVERIFY(armed);
    QCOMPARE(QString::fromStdString(armed->id), mew.left(12));
    QCOMPARE(toQ(armed->data), vectorFile("g4_pcd_mew_all"));
    QVERIFY(!lib.armedFor("CPUE"));

    // library.json lost: the files are found again.
    QFile::remove(dir.filePath("library.json"));
    Event::Library again(dir.path());
    QVERIFY(again.load());
    QCOMPARE(again.events().size(), 3);
    QCOMPARE(again.armedSha1("CPUF"), mew);
}

void LibraryTest::removeDisarms()
{
    QTemporaryDir dir;
    Event::Library lib(dir.path());
    QVERIFY(lib.load());
    const QString mew = lib.importData("mew.pcd", vectorFile("g4_pcd_mew_all")).added[0].sha1;
    lib.arm("CPUF", mew);
    lib.arm("ADAF", mew);
    QCOMPARE(lib.remove(mew), QStringList({ "ADAF", "CPUF" }));
    QVERIFY(lib.armed().isEmpty());
    QVERIFY(lib.events().isEmpty());
    QVERIFY(QDir(dir.filePath("events")).isEmpty());
}

void LibraryTest::sessionsGroupAndClose()
{
    QTemporaryDir dir;
    Net::SessionTracker t;
    t.setLogPath(dir.filePath("sessions.jsonl"));
    const QDateTime t0 = QDateTime::fromString("2026-12-07T18:30:00Z", Qt::ISODate);
    auto step = [&](const QString &name, bool ok, int at, const QString &code = {}, int count = -1) {
        Net::SessionStep s;
        s.name = name;
        s.ok = ok;
        s.time = t0.addSecs(at);
        s.gamecd = code;
        s.count = count;
        s.detail = name;
        return s;
    };
    t.record("192.168.1.30", step("dns", true, 0));
    t.record("192.168.1.30", step("dns", true, 1)); // same name: not repeated
    t.record("192.168.1.30", step("conntest", true, 2));
    t.record("192.168.1.31", step("conntest", true, 3)); // another DS
    t.record("192.168.1.30", step("login", true, 5, "CPUF"));
    t.record("192.168.1.30", step("count", true, 8, "CPUF", 1));
    t.record("192.168.1.30", step("list", true, 9, "CPUF"));
    t.record("192.168.1.30", step("download", true, 10, "CPUF"));
    QCOMPARE(t.sessions().size(), 2);
    const Net::Session &a = t.sessions()[0];
    QCOMPARE(a.steps.size(), 6);
    QCOMPARE(a.gamecd, QStringLiteral("CPUF"));
    QCOMPARE(int(a.result()), int(Net::Session::Result::Delivered));
    QCOMPARE(a.summary(), QStringLiteral("dns ✓ · conntest ✓ · login ✓ · count ✓ · list ✓ · download ✓"));
    QCOMPARE(t.lastSeen("CPUF"), t0.addSecs(10));

    // 60 s of silence: the next step starts a new session; the old one is written to sessions.jsonl.
    t.record("192.168.1.30", step("conntest", true, 71));
    QCOMPARE(t.sessions().size(), 3);
    QVERIFY(t.sessions()[0].closed);
    t.record("192.168.1.30", step("count", true, 75, "IRBF", 0));
    QCOMPARE(int(t.sessions()[2].result()), int(Net::Session::Result::NoGift));

    // The other DS stopped after conntest: stalled once closed.
    t.tick(t0.addSecs(70));
    QCOMPARE(int(t.sessions()[1].result()), int(Net::Session::Result::Stalled));
    t.closeAll();
    QFile log(dir.filePath("sessions.jsonl"));
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QList<QByteArray> lines = log.readAll().trimmed().split('\n');
    QCOMPARE(lines.size(), 3);
    const QJsonObject first = QJsonDocument::fromJson(lines[0]).object();
    QCOMPARE(first["result"].toString(), QStringLiteral("delivered"));
    QCOMPARE(first["ip"].toString(), QStringLiteral("192.168.1.30"));
    QCOMPARE(first["steps"].toArray().size(), 6);
}
