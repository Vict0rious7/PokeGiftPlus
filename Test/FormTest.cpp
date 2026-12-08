/*
 * This file is part of PokeGiftPlus.
 */

#include "FormTest.hpp"
#include <Form/AppContext.hpp>
#include <Form/Diagnosis.hpp>
#include <Form/MainWindow.hpp>
#include <QLabel>
#include <QTemporaryDir>
#include <QTest>

void FormTest::freshInstall()
{
    // An empty data folder: the window opens on the Certificate step and says what is missing.
    QTemporaryDir dir;
    AppContext app(dir.path());
    MainWindow w(&app);
    w.show();
    QCOMPARE(w.currentStep(), int(MainWindow::Certificate));
    bool banner = false;
    for (auto *l : w.findChildren<QLabel *>())
        banner = banner || l->text() == QStringLiteral("Add your Wii certificate");
    QVERIFY(banner);
    for (int s = MainWindow::Certificate; s <= MainWindow::Live; s++)
    {
        w.showStep(s);
        QCoreApplication::processEvents();
    }
    QVERIFY(!w.grab().isNull());
}

void FormTest::diagnosis()
{
    const QDateTime t0 = QDateTime::currentDateTimeUtc().addSecs(-30);
    auto session = [&](std::initializer_list<std::tuple<const char *, bool, int>> steps, const QString &code = {}, bool closed = false) {
        Net::Session s;
        s.ip = "192.168.1.30";
        s.gamecd = code;
        s.start = t0;
        s.closed = closed;
        int i = 0;
        for (auto [name, ok, count] : steps)
        {
            Net::SessionStep st;
            st.name = name;
            st.ok = ok;
            st.count = count;
            st.time = t0.addSecs(i++);
            s.steps << st;
        }
        s.last = s.steps.isEmpty() ? t0 : s.steps.last().time;
        return s;
    };
    const QDateTime now = QDateTime::currentDateTimeUtc();

    // Stopped after conntest: the login never came, a certificate problem (dashed ✗ on login).
    auto d = diagnose(session({ { "dns", true, -1 }, { "conntest", true, -1 } }, {}, true), now);
    QCOMPARE(d.highlight, QStringLiteral("login"));
    QVERIFY(d.expectedButMissing);
    QCOMPARE(int(d.action), int(Diagnosis::Action::Certificate));

    // A failed TLS handshake is a failed login.
    d = diagnose(session({ { "dns", true, -1 }, { "conntest", true, -1 }, { "login", false, -1 } }), now);
    QCOMPARE(d.highlight, QStringLiteral("login"));
    QVERIFY(!d.expectedButMissing);

    // Nothing chosen for a known code.
    auto noGift = session({ { "conntest", true, -1 }, { "login", true, -1 }, { "count", true, 0 } }, "CPUF");
    d = diagnose(noGift, now);
    QCOMPARE(d.highlight, QStringLiteral("count"));
    QVERIFY(d.hint.contains("Nothing is chosen for Platinum (French)"));
    QCOMPARE(int(d.action), int(Diagnosis::Action::Choose));

    // Gen 5 has no count: an empty list is the "no gift".
    d = diagnose(session({ { "gs-avail", true, -1 }, { "login", true, -1 }, { "gs-login", true, -1 }, { "list", false, 0 } }, "IREF"), now);
    QCOMPARE(d.highlight, QStringLiteral("list"));
    QCOMPARE(int(d.action), int(Diagnosis::Action::Choose));

    // Gen 5 stopped right after the GameSpy login: the save's profile id differs (error 60000).
    d = diagnose(session({ { "conntest", true, -1 }, { "gs-avail", true, -1 }, { "login", true, -1 }, { "gs-login", true, -1 } }, "IREF", true), now);
    QCOMPARE(d.highlight, QStringLiteral("gs-login"));
    QCOMPARE(int(d.action), int(Diagnosis::Action::FriendCode));
    QVERIFY(d.hint.contains("60000"));

    // Gen 5 refused the profile (the app recorded gs-login as failed, error 60000).
    auto refused = session({ { "gs-avail", true, -1 }, { "login", true, -1 }, { "gs-login", true, -1 }, { "gs-login", false, -1 } }, "IRDF");
    refused.steps.last().detail = "the DS refused profile 170546303 (error 60000 on the DS): ...";
    d = diagnose(refused, now);
    QCOMPARE(d.highlight, QStringLiteral("gs-login"));
    QCOMPARE(int(d.action), int(Diagnosis::Action::FriendCode));
    QVERIFY(d.hint.startsWith("Error 60000"));

    // Gen 5 stopped before the online check: GameSpy unreachable (61002).
    d = diagnose(session({ { "dns", true, -1 }, { "conntest", true, -1 } }, "IRDF", true), now);
    QCOMPARE(d.highlight, QStringLiteral("gs-avail"));
    QVERIFY(d.hint.contains("61002"));

    // Unknown code.
    d = diagnose(session({ { "count", false, 0 } }, "ABCD"), now);
    QVERIFY(d.hint.contains("ABCD"));
    QCOMPARE(int(d.action), int(Diagnosis::Action::Copy));

    // Delivered.
    auto ok = session({ { "dns", true, -1 }, { "conntest", true, -1 }, { "login", true, -1 }, { "svcloc", true, -1 }, { "count", true, 1 },
                        { "list", true, -1 }, { "download", true, -1 } },
                      "CPUF");
    d = diagnose(ok, now);
    QVERIFY(d.highlight.isEmpty());
    QVERIFY(d.hint.startsWith("Gift sent"));
    QCOMPARE(copyLine(ok, "0.1.0"),
             QStringLiteral("CPUF · dns ✓ · conntest ✓ · login ✓ · svcloc ✓ · count ✓ · list ✓ · download ✓ · delivered · app 0.1.0"));

    // In progress, recent: nothing to say yet.
    d = diagnose(session({ { "dns", true, -1 } }), now);
    QVERIFY(d.highlight.isEmpty());
}
