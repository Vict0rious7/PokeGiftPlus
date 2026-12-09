/*
 * This file is part of PokeGiftPlus.
 */

#include "FormTest.hpp"
#include "Helpers.hpp"
#include <Form/AppContext.hpp>
#include <Form/ChoosePage.hpp>
#include <QJsonArray>
#include <QPushButton>
#include <Form/Diagnosis.hpp>
#include <Form/MainWindow.hpp>
#include <QLabel>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

void FormTest::freshInstall()
{
    // An empty data folder: the window opens on the certificate screen, alone; the tabs still build and draw.
    QTemporaryDir dir;
    AppContext app(dir.path());
    MainWindow w(&app);
    w.show();
    QVERIFY(QRegularExpression(QStringLiteral(R"(^PokeGiftPlus \d+\.\d+\.\d+$)")).match(w.windowTitle()).hasMatch());
    QVERIFY(w.certificateScreen());
    bool welcome = false;
    for (auto *l : w.findChildren<QLabel *>())
        welcome = welcome || l->text().contains(QStringLiteral("Your Wii certificate"));
    QVERIFY(welcome);
    for (int t = MainWindow::Gifts; t <= MainWindow::Live; t++)
    {
        w.showTab(t);
        QCoreApplication::processEvents();
        QCOMPARE(w.currentTab(), t);
    }
    QVERIFY(!w.grab().isNull());

    // A DS that connects brings the Live tab forward, once per new session.
    w.showTab(MainWindow::Gifts);
    Net::SessionStep step;
    step.name = "dns";
    step.ok = true;
    step.detail = "conntest.nintendowifi.net → 192.168.1.31";
    app.server->sessions()->record("192.168.1.40", step);
    QCOMPARE(w.currentTab(), int(MainWindow::Live));
    w.showTab(MainWindow::Setup);
    step.name = "conntest";
    app.server->sessions()->record("192.168.1.40", step); // same session: stays where the user went
    QCOMPARE(w.currentTab(), int(MainWindow::Setup));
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
    QVERIFY(d.hint.contains("No event is active for Platinum (French)"));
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

    // The WFC settings' connection test: conntest's DNS lookup and GET, then nothing (no game code, no nas lookup).
    auto wfcTest = session({ { "dns", true, -1 }, { "conntest", true, -1 } }, {}, true);
    wfcTest.steps[0].detail = "conntest.nintendowifi.net → 192.168.1.31";
    QCOMPARE(int(wfcTest.result()), int(Net::Session::Result::ConnectionTest));
    d = diagnose(wfcTest, now);
    QVERIFY(d.highlight.isEmpty());
    QCOMPARE(int(d.action), int(Diagnosis::Action::None));
    QVERIFY(d.hint.contains("connection test"));
    QVERIFY(copyLine(wfcTest, "0.1.0").contains("connection-test"));
    // Still open: in progress, not a pass yet.
    wfcTest.closed = false;
    QCOMPARE(int(wfcTest.result()), int(Net::Session::Result::InProgress));
    // A game that looked up nas and then stopped is a real attempt: the login is missing.
    auto game = session({ { "dns", true, -1 }, { "conntest", true, -1 }, { "dns", true, -1 } }, {}, true);
    game.steps[0].detail = "conntest.nintendowifi.net → 192.168.1.31";
    game.steps[2].detail = "nas.nintendowifi.net → 192.168.1.31";
    QCOMPARE(int(game.result()), int(Net::Session::Result::Stalled));
    QCOMPARE(diagnose(game, now).highlight, QStringLiteral("login"));

    // In progress, recent: nothing to say yet.
    d = diagnose(session({ { "dns", true, -1 } }), now);
    QVERIFY(d.highlight.isEmpty());
}

void FormTest::chooseByClick()
{
    QByteArray mew;
    for (const QJsonValue &v : vectors("formats.json")["files"].toArray())
        if (v["ref"].toString() == "g4_pcd_mew_all")
            mew = toQ(hexBytes(v["input_hex"]));
    QTemporaryDir dir;
    AppContext app(dir.path());
    QVERIFY(app.library.load());
    const QString sha1 = app.library.importData("CPUF/mew.pcd", mew).added.value(0).sha1;
    QVERIFY(!sha1.isEmpty());
    ChoosePage page(&app);
    page.show();
    page.selectCode("CPUF");
    // Listed for Platinum (French): it came from the CPUF folder. Picking it activates nothing yet.
    QCOMPARE(page.currentEvent(), sha1);
    QVERIFY(app.library.armed().isEmpty());

    QPushButton *activate = nullptr;
    for (auto *b : page.findChildren<QPushButton *>())
        if (b->isCheckable())
            activate = b;
    QVERIFY(activate && activate->isEnabled() && !activate->isChecked());
    activate->click();
    QCOMPARE(app.library.armed(), (QMap<QString, QString> { { "CPUF", sha1 } }));
    page.refresh();
    QVERIFY(activate->isChecked());

    // Another language of Platinum: the French file isn't offered, the button can't activate anything there.
    page.selectCode("CPUD");
    QVERIFY(page.currentEvent().isEmpty());
    QVERIFY(!activate->isEnabled());
    // The active event is unchanged until another one is activated.
    QCOMPARE(app.library.armedSha1("CPUF"), sha1);

    // Back on it: the button shows it is active; clicking it stops it.
    page.selectCode("CPUF");
    QVERIFY(activate->isChecked());
    activate->click();
    QVERIFY(app.library.armed().isEmpty());
}
