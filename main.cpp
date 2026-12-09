/*
 * This file is part of PokeGiftPlus
 * Send a chosen Gen 4 or Gen 5 Mystery Gift event to your own DS over Wi-Fi.
 */

#include "Headless.hpp"
#include <AppVersion.hpp>
#include <Form/AppContext.hpp>
#include <Form/MainWindow.hpp>
#include <Form/Widgets.hpp>
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLocale>
#include <QStandardPaths>
#include <QTimer>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <cstdio>
#include <windows.h>
#endif

namespace
{
    // The Windows build is a GUI program (no console window): in headless mode, write to the terminal it was started
    // from, unless stdout/stderr are already redirected (to a file or a pipe).
    void attachConsole()
    {
#ifdef Q_OS_WIN
        if (AttachConsole(ATTACH_PARENT_PROCESS))
        {
            if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN)
                freopen("CONOUT$", "w", stdout);
            if (GetFileType(GetStdHandle(STD_ERROR_HANDLE)) == FILE_TYPE_UNKNOWN)
                freopen("CONOUT$", "w", stderr);
        }
#endif
    }

    void setupApplication()
    {
        QCoreApplication::setApplicationName(QStringLiteral("PokeGiftPlus"));
        QCoreApplication::setOrganizationName(QStringLiteral("PokeGiftPlus"));
        QCoreApplication::setApplicationVersion(QStringLiteral(POKEGIFTPLUS_VERSION));
        // Decimals with a dot whatever the system region, no thousands separator.
        QLocale numbers = QLocale::c();
        numbers.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
        QLocale::setDefault(numbers);
    }

    // Development aid: sessions for the Live step's screenshots.
    void demoSessions(Net::SessionTracker *t)
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        auto add = [&](const QString &ip, int at, const QString &name, bool ok, const QString &code, const QString &detail, int count = -1,
                       const QString &title = {}) {
            Net::SessionStep s;
            s.name = name;
            s.ok = ok;
            s.gamecd = code;
            s.detail = detail;
            s.time = now.addSecs(at);
            s.count = count;
            s.eventTitle = title;
            t->record(ip, s);
        };
        add("192.168.1.31", -400, "dns", true, {}, "conntest.nintendowifi.net → this computer");
        add("192.168.1.31", -399, "conntest", true, {}, "GET /");
        add("192.168.1.31", -398, "login", false, {}, "secure connection failed: the DS closed the secure connection during the handshake");
        t->tick(now.addSecs(-300));
        add("192.168.1.32", -200, "dns", true, {}, "conntest.nintendowifi.net → this computer");
        add("192.168.1.32", -199, "conntest", true, {}, "GET /");
        add("192.168.1.32", -198, "login", true, "IRBF", "action=login");
        add("192.168.1.32", -197, "svcloc", true, "IRBF", "svc=9000");
        add("192.168.1.32", -199, "gs-avail", true, {}, "syachi2ds: available");
        add("192.168.1.32", -198, "gs-login", true, "IRBF", "profile 501234567 (remembered)");
        add("192.168.1.32", -196, "list", false, "IRBF", "no event armed for IRBF", 0);
        add("192.168.1.33", -100, "dns", true, {}, "conntest.nintendowifi.net → this computer");
        add("192.168.1.33", -99, "conntest", true, {}, "GET /");
        add("192.168.1.33", -98, "gs-avail", true, {}, "syachi2ds: available");
        add("192.168.1.33", -97, "login", true, "IREF", "action=login");
        add("192.168.1.33", -96, "gs-login", true, "IREF", "profile 880804480 (new), Friend Code 2371-0400-5760");
        add("192.168.1.34", -150, "dns", true, {}, "conntest.nintendowifi.net → this computer"); // WFC settings' connection test
        add("192.168.1.34", -149, "conntest", true, {}, "GET /");
        t->tick(now.addSecs(-30));
        add("192.168.1.30", -20, "dns", true, {}, "conntest.nintendowifi.net → this computer");
        add("192.168.1.30", -19, "conntest", true, {}, "GET /");
        add("192.168.1.30", -18, "login", true, "IPGF", "action=login");
        add("192.168.1.30", -17, "svcloc", true, "IPGF", "svc=9000");
        add("192.168.1.30", -16, "count", true, "IPGF", "count=1", 1);
        add("192.168.1.30", -15, "list", true, "IPGF", "offering");
        add("192.168.1.30", -14, "download", true, "IPGF", "served (936 bytes)", -1, "Lock Capsule");
    }
}

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; i++)
    {
        if (QByteArray(argv[i]) == "--headless")
        {
            attachConsole();
            QCoreApplication app(argc, argv);
            setupApplication();
            return runHeadless(app.arguments());
        }
    }

    QApplication app(argc, argv);
    setupApplication();
    app.setStyle(QStringLiteral("fusion")); // PokeFinderPlus look

    // Window / taskbar icon (the .app and .exe icons are set in CMakeLists.txt).
    QIcon icon;
    for (int size : { 16, 24, 32, 48, 256 })
        icon.addFile(QStringLiteral(":/icons/pokegiftplus_%1x%1.png").arg(size));
    app.setWindowIcon(icon);

    // Development aid: POKEGIFTPLUS_DATA=<dir> uses another data folder.
    QString dataDir = qEnvironmentVariable("POKEGIFTPLUS_DATA");
    if (dataDir.isEmpty())
        dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    AppContext context(dataDir);
    // Development aid: POKEGIFTPLUS_PORTS=dns,http,https[,gs-avail,gpcm] (e.g. 5353,8080,8443,27901,29901) instead of
    // 53, 80, 443, 27900, 29900.
    const QStringList ports = qEnvironmentVariable("POKEGIFTPLUS_PORTS").split(',', Qt::SkipEmptyParts);
    if (ports.size() == 3 || ports.size() == 5)
    {
        Net::Ports p;
        p.dns = static_cast<quint16>(ports[0].toUInt());
        p.http = static_cast<quint16>(ports[1].toUInt());
        p.https = static_cast<quint16>(ports[2].toUInt());
        if (ports.size() == 5)
        {
            p.gsAvailable = static_cast<quint16>(ports[3].toUInt());
            p.gpcm = static_cast<quint16>(ports[4].toUInt());
        }
        context.setPorts(p);
    }
    Ui::applyTheme(context.theme());

    const QString screenshots = qEnvironmentVariable("POKEGIFTPLUS_SCREENSHOTS");
    const QString shot = qEnvironmentVariable("POKEGIFTPLUS_SCREENSHOT");
    const bool devShots = !screenshots.isEmpty() || !shot.isEmpty();
    if (context.startOnLaunch() || qEnvironmentVariableIsSet("POKEGIFTPLUS_DEMO_SESSIONS"))
        context.startServer();
    if (qEnvironmentVariableIsSet("POKEGIFTPLUS_DEMO_SESSIONS"))
        demoSessions(context.server->sessions());

    MainWindow window(&context);
    window.show();

    // Development aids: POKEGIFTPLUS_SCREENSHOT=<png> saves the window after start-up and quits (CI smoke test);
    // POKEGIFTPLUS_SCREENSHOTS=<folder> saves every step in light and dark, and Settings, then quits.
    if (devShots)
    {
        QTimer::singleShot(1200, &window, [&window, shot, screenshots] {
            if (!shot.isEmpty())
                window.grab().save(shot);
            if (!screenshots.isEmpty())
                window.saveScreenshots(screenshots);
            window.close();
        });
    }
    return app.exec();
}
