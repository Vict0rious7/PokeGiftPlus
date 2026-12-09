/*
 * This file is part of PokeGiftPlus.
 */

#include "MainWindow.hpp"
#include "AppContext.hpp"
#include "CertificatePage.hpp"
#include "ChoosePage.hpp"
#include "ConnectPage.hpp"
#include "EventsPage.hpp"
#include "LivePage.hpp"
#include "SettingsDialog.hpp"
#include "Widgets.hpp"
#include <AppVersion.hpp>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(AppContext *app, QWidget *parent) : QMainWindow(parent), app_(app), refreshTimer_(new QTimer(this))
{
    setWindowTitle(QStringLiteral("PokeGiftPlus %1").arg(QStringLiteral(POKEGIFTPLUS_VERSION)));
    setAcceptDrops(true);
    resize(1040, 760);

    root_ = new QStackedWidget;

    // First launch: the certificate, alone.
    auto *first = new QWidget;
    auto *fl = new QVBoxLayout(first);
    auto *welcome = new QLabel(tr("<b>Welcome to PokeGiftPlus.</b> One thing to set up first, once: your Wii certificate."));
    welcome->setWordWrap(true);
    fl->addWidget(welcome);
    certificate_ = new CertificatePage(app_);
    fl->addWidget(certificate_, 1);
    root_->addWidget(first);

    // Then: banner + tabs.
    auto *main = new QWidget;
    auto *right = new QVBoxLayout(main);
    auto *banner = new QFrame;
    banner->setObjectName(QStringLiteral("banner"));
    banner->setStyleSheet(QStringLiteral("QFrame#banner { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 8px; }"));
    auto *bl = new QHBoxLayout(banner);
    auto *bt = new QVBoxLayout;
    bannerTitle_ = new QLabel;
    QFont bf = bannerTitle_->font();
    bf.setBold(true);
    bannerTitle_->setFont(bf);
    bannerBody_ = Ui::paragraph({});
    bt->addWidget(bannerTitle_);
    bt->addWidget(bannerBody_);
    bl->addLayout(bt, 1);
    bannerAction_ = new QPushButton;
    connect(bannerAction_, &QPushButton::clicked, this, [this] {
        if (bannerTarget_ >= 0)
            showTab(bannerTarget_);
    });
    bl->addWidget(bannerAction_);
    right->addWidget(banner);

    tabs_ = new QTabWidget;
    tabs_->setDocumentMode(true);
    gifts_ = new ChoosePage(app_);
    setup_ = new ConnectPage(app_);
    live_ = new LivePage(app_);
    tabs_->addTab(gifts_, tr("Gifts"));
    tabs_->addTab(setup_, tr("DS setup"));
    tabs_->addTab(live_, tr("Live"));
    right->addWidget(tabs_, 1);
    root_->addWidget(main);
    setCentralWidget(root_);
    status_ = new QLabel;
    statusBar()->addWidget(status_, 1);
    auto *settings = new QPushButton(tr("Settings…"));
    connect(settings, &QPushButton::clicked, this, &MainWindow::openSettings);
    statusBar()->addPermanentWidget(settings);

    connect(tabs_, &QTabWidget::currentChanged, this, [this] { bannerAction_->setVisible(bannerTarget_ >= 0 && bannerTarget_ != currentTab()); });
    connect(gifts_, &ChoosePage::openLibrary, this, &MainWindow::openLibrary);
    connect(setup_, &ConnectPage::openSettings, this, &MainWindow::openSettings);
    connect(live_, &LivePage::action, this, [this](Diagnosis::Action a, const QString &code) {
        if (a == Diagnosis::Action::Certificate)
            openCertificateDialog(app_, this);
        else if (a == Diagnosis::Action::Network)
            showTab(Setup);
        else if (a == Diagnosis::Action::FriendCode)
        {
            showTab(Setup);
            setup_->showFriendCodes();
        }
        else if (a == Diagnosis::Action::Choose)
        {
            gifts_->selectCode(code);
            showTab(Gifts);
        }
    });
    // A DS that starts a new session brings the Live tab forward.
    for (const auto &s : app_->server->sessions()->sessions())
        lastSessionId_ = std::max(lastSessionId_, s.id);
    connect(app_->server->sessions(), &Net::SessionTracker::sessionChanged, this, [this](int id) {
        if (id > lastSessionId_)
        {
            lastSessionId_ = id;
            showTab(Live);
        }
    });
    refreshTimer_->setSingleShot(true);
    refreshTimer_->setInterval(0);
    connect(refreshTimer_, &QTimer::timeout, this, &MainWindow::refresh);
    connect(app_, &AppContext::changed, this, &MainWindow::scheduleRefresh);
    // "x min ago" texts and stalled sessions.
    auto *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, &MainWindow::scheduleRefresh);
    clock->start(15000);

    refresh();
    // Start where there is something to do: choosing, then the server, else watching.
    if (app_->library.armed().isEmpty())
        showTab(Gifts);
    else if (bannerTarget_ == Setup)
        showTab(Setup);
    else
        showTab(Live);
}

void MainWindow::showTab(int tab)
{
    tabs_->setCurrentIndex(tab);
}

int MainWindow::currentTab() const
{
    return tabs_->currentIndex();
}

bool MainWindow::certificateScreen() const
{
    return root_->currentIndex() == 0;
}

void MainWindow::openSettings()
{
    SettingsDialog dialog(app_, this);
    dialog.exec();
}

void MainWindow::openLibrary()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Event library"));
    dialog.resize(1000, 640);
    auto *layout = new QVBoxLayout(&dialog);
    auto *page = new EventsPage(app_);
    layout->addWidget(page, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::scheduleRefresh()
{
    refreshTimer_->start();
}

void MainWindow::refresh()
{
    root_->setCurrentIndex(app_->certificates.hasServerCreds() ? 1 : 0);
    certificate_->refresh();
    gifts_->refresh();
    setup_->refresh();
    live_->refresh();

    // Next-step banner: the most blocking problem first.
    QString title, body, action;
    int target = -1;
    const auto states = app_->server->states();
    QString serviceProblem;
    for (const auto &s : states)
        if (app_->server->isRunning() && s.kind != Net::ServiceState::Kind::Running)
            serviceProblem = serviceProblem.isEmpty() ? s.service : serviceProblem;
    if (app_->library.events().isEmpty())
    {
        title = tr("Import an event");
        body = tr("Add the event files you want to offer (.myg, .pcd, .pgf…), then choose one for your game.");
        action = tr("Gifts");
        target = Gifts;
    }
    else if (app_->library.armed().isEmpty())
    {
        title = tr("Activate an event");
        body = tr("On the Gifts tab, pick your game, its language and an event, then press Activate event.");
        action = tr("Gifts");
        target = Gifts;
    }
    else if (!app_->server->isRunning())
    {
        title = tr("Start the server");
        body = tr("The DS needs this computer's DNS, HTTP and HTTPS services running.");
        action = tr("DS setup");
        target = Setup;
    }
    else if (!serviceProblem.isEmpty())
    {
        title = tr("The %1 service isn't running").arg(serviceProblem);
        body = tr("The DS can't go through without it. See why on the DS setup tab.");
        action = tr("See why");
        target = Setup;
    }
    else
    {
        title = tr("Ready for your DS");
        body = tr("Set your DS's DNS to %1, then open Mystery Gift and receive via Wi-Fi. The Live tab opens when it connects.")
                   .arg(app_->server->ip());
        action = tr("Watch live");
        target = Live;
    }
    bannerTitle_->setText(title);
    bannerBody_->setText(body);
    bannerAction_->setText(action);
    bannerTarget_ = target;
    bannerAction_->setVisible(target >= 0 && target != currentTab());

    // Status bar: where each part stands.
    QStringList parts;
    parts << (app_->certificates.hasServerCreds() ? tr("Certificate ✓") : tr("Certificate ✗"));
    const auto events = app_->library.events().size();
    parts << (events == 1 ? tr("1 event") : tr("%1 events").arg(events));
    const auto armed = app_->library.armed();
    parts << (armed.isEmpty() ? tr("No event active") : tr("Active for %1").arg(QStringList(armed.keys()).join(", ")));
    if (app_->server->isRunning())
    {
        QStringList services;
        for (const auto &s : states)
            services << s.service + (s.kind == Net::ServiceState::Kind::Running ? QStringLiteral(" ✓") : QStringLiteral(" ✗"));
        parts << tr("Server on %1: %2").arg(app_->server->ip(), services.join(QStringLiteral("  ")));
    }
    else
    {
        parts << tr("Server stopped");
    }
    status_->setText(parts.join(QStringLiteral("  ·  ")));
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && !restyling_)
    {
        restyling_ = true;
        Ui::fixLinkColors(); // also when the system switches theme (Automatic)
        Ui::refreshStyles(this);
        refresh(); // colours computed from the palette (states, cards)
        restyling_ = false;
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    // Anywhere in the window: certificates go to the certificate, everything else to the event library.
    QStringList certs, others;
    for (const QUrl &u : event->mimeData()->urls())
    {
        if (!u.isLocalFile())
            continue;
        const QString ext = QFileInfo(u.toLocalFile()).suffix().toLower();
        (QStringList { "p12", "pfx", "crt", "key", "pem" }.contains(ext) ? certs : others) << u.toLocalFile();
    }
    event->acceptProposedAction();
    if (!others.isEmpty())
    {
        showTab(Gifts);
        gifts_->importPaths(others);
    }
    if (!certs.isEmpty())
    {
        if (certificateScreen())
            certificate_->importFiles(certs);
        else
            openCertificateDialog(app_, this, certs);
    }
}

void MainWindow::saveScreenshots(const QString &folder)
{
    QDir().mkpath(folder);
    const QString saved = app_->theme();
    for (const QString &theme : { QStringLiteral("light"), QStringLiteral("dark") })
    {
        Ui::applyTheme(theme);
        QApplication::processEvents();
        Ui::refreshStyles(this);
        refresh();
        auto save = [&](const QString &name) {
            QApplication::processEvents();
            grab().save(QDir(folder).filePath(QStringLiteral("%1-%2.png").arg(name, theme)));
        };
        if (certificateScreen())
            save(QStringLiteral("0-certificate"));
        const QStringList files = { "1-gifts", "2-setup", "3-live" };
        for (int i = 0; i < files.size(); i++)
        {
            showTab(i);
            refresh(); // colours computed from the palette
            save(files[i]);
            if (i == Setup)
            {
                setup_->showFriendCodes();
                save(QStringLiteral("2b-friend-codes"));
                if (auto *toggle = setup_->findChild<QPushButton *>(QStringLiteral("friendCodesToggle")))
                    toggle->setChecked(false);
            }
        }
        EventsPage library(app_);
        library.resize(1000, 600);
        library.grab().save(QDir(folder).filePath(QStringLiteral("4-library-%1.png").arg(theme)));
        CertificatePage cert(app_);
        cert.resize(720, 480);
        cert.grab().save(QDir(folder).filePath(QStringLiteral("5-certificate-dialog-%1.png").arg(theme)));
        SettingsDialog dialog(app_, this);
        dialog.adjustSize();
        dialog.grab().save(QDir(folder).filePath(QStringLiteral("6-settings-%1.png").arg(theme)));
    }
    Ui::applyTheme(saved);
}
