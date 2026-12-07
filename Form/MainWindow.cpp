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
#include <QDir>
#include <QDragEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(AppContext *app, QWidget *parent) : QMainWindow(parent), app_(app), refreshTimer_(new QTimer(this))
{
    setWindowTitle(QStringLiteral("PokeGiftPlus %1").arg(QStringLiteral(POKEGIFTPLUS_VERSION)));
    setAcceptDrops(true);
    resize(1040, 720);

    auto *central = new QWidget;
    auto *h = new QHBoxLayout(central);

    // Steps
    auto *left = new QVBoxLayout;
    steps_ = new QListWidget;
    steps_->setFixedWidth(210);
    steps_->setSpacing(3);
    QFont f = steps_->font();
    f.setPointSizeF(f.pointSizeF() * 1.1);
    steps_->setFont(f);
    for (const QString &name : { tr("Certificate"), tr("Events"), tr("Choose"), tr("Connect your DS"), tr("Live") })
        steps_->addItem(name);
    left->addWidget(steps_, 1);
    auto *settings = new QPushButton(tr("Settings…"));
    connect(settings, &QPushButton::clicked, this, &MainWindow::openSettings);
    left->addWidget(settings);
    h->addLayout(left);

    // Banner + pages
    auto *right = new QVBoxLayout;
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
            showStep(bannerTarget_);
    });
    bl->addWidget(bannerAction_);
    right->addWidget(banner);

    pages_ = new QStackedWidget;
    certificate_ = new CertificatePage(app_);
    events_ = new EventsPage(app_);
    choose_ = new ChoosePage(app_);
    connect_ = new ConnectPage(app_);
    live_ = new LivePage(app_);
    for (QWidget *w : std::initializer_list<QWidget *> { certificate_, events_, choose_, connect_, live_ })
        pages_->addWidget(w);
    right->addWidget(pages_, 1);
    h->addLayout(right, 1);
    setCentralWidget(central);
    status_ = new QLabel;
    statusBar()->addWidget(status_, 1);

    connect(steps_, &QListWidget::currentRowChanged, pages_, &QStackedWidget::setCurrentIndex);
    connect(connect_, &ConnectPage::openSettings, this, &MainWindow::openSettings);
    connect(live_, &LivePage::action, this, [this](Diagnosis::Action a, const QString &code) {
        if (a == Diagnosis::Action::Certificate)
            showStep(Certificate);
        else if (a == Diagnosis::Action::Network)
            showStep(Connect);
        else if (a == Diagnosis::Action::FriendCode)
        {
            showStep(Connect);
            connect_->showFriendCodes();
        }
        else if (a == Diagnosis::Action::Choose)
        {
            choose_->selectCode(code);
            showStep(Choose);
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

    // Start on the first step not done.
    int first = Live;
    for (int s = Certificate; s <= Connect; s++)
    {
        if (!stepDone(s))
        {
            first = s;
            break;
        }
    }
    refresh();
    showStep(first);
}

void MainWindow::showStep(int step)
{
    steps_->setCurrentRow(step);
}

int MainWindow::currentStep() const
{
    return steps_->currentRow();
}

void MainWindow::openSettings()
{
    SettingsDialog dialog(app_, this);
    dialog.exec();
}

void MainWindow::scheduleRefresh()
{
    refreshTimer_->start();
}

bool MainWindow::stepDone(int step) const
{
    switch (step)
    {
    case Certificate:
        return app_->certificates.hasServerCreds();
    case Events:
        return !app_->library.events().isEmpty();
    case Choose:
        return !app_->library.armed().isEmpty();
    case Connect:
    {
        if (!app_->server->isRunning())
            return false;
        for (const auto &s : app_->server->states())
            if (s.kind != Net::ServiceState::Kind::Running)
                return false;
        return true;
    }
    case Live:
        for (const auto &s : app_->server->sessions()->sessions())
            if (s.result() == Net::Session::Result::Delivered)
                return true;
        return false;
    }
    return false;
}

void MainWindow::refresh()
{
    const QStringList names = { tr("Certificate"), tr("Events"), tr("Choose"), tr("Connect your DS"), tr("Live") };
    for (int i = 0; i < names.size(); i++)
    {
        steps_->item(i)->setText(QStringLiteral("%1. %2%3").arg(i + 1).arg(names[i], stepDone(i) ? QStringLiteral("  ✓") : QString()));
    }
    certificate_->refresh();
    events_->refresh();
    choose_->refresh();
    connect_->refresh();
    live_->refresh();

    // Next-step banner: the most blocking problem first.
    QString title, body, action;
    int target = -1;
    const auto states = app_->server->states();
    QString serviceProblem;
    for (const auto &s : states)
        if (app_->server->isRunning() && s.kind != Net::ServiceState::Kind::Running)
            serviceProblem = serviceProblem.isEmpty() ? s.service : serviceProblem;
    if (!app_->certificates.hasWiiCert())
    {
        title = tr("Add your Wii certificate");
        body = tr("The DS only talks to a server signed with a Nintendo certificate. You provide your own; this app never ships one.");
        action = tr("Add certificate");
        target = Certificate;
    }
    else if (!app_->certificates.hasServerCreds())
    {
        title = tr("The server certificate couldn't be made");
        body = tr("Your .p12 was saved but the server certificate wasn't generated. Install it again or check the password.");
        action = tr("Certificate");
        target = Certificate;
    }
    else if (app_->library.events().isEmpty())
    {
        title = tr("Import an event");
        body = tr("Add the event files you want to offer (.myg, .pcd, .pgf…).");
        action = tr("Open events");
        target = Events;
    }
    else if (app_->library.armed().isEmpty())
    {
        title = tr("Choose which event each game gets");
        body = tr("A game with no event chosen receives nothing.");
        action = tr("Choose events");
        target = Choose;
    }
    else if (!app_->server->isRunning())
    {
        title = tr("Start the server");
        body = tr("The DS needs this computer's DNS, HTTP and HTTPS services running.");
        action = tr("Connect your DS");
        target = Connect;
    }
    else if (!serviceProblem.isEmpty())
    {
        title = tr("The %1 service isn't running").arg(serviceProblem);
        body = tr("The DS can't go through without it. See why on the Connect your DS step.");
        action = tr("See why");
        target = Connect;
    }
    else
    {
        title = tr("Ready for your DS");
        body = tr("Set your DS's DNS to %1, then open Mystery Gift and receive via Wi-Fi.").arg(app_->server->ip());
        action = tr("Watch live");
        target = Live;
    }
    bannerTitle_->setText(title);
    bannerBody_->setText(body);
    bannerAction_->setText(action);
    bannerTarget_ = target;
    bannerAction_->setVisible(target >= 0 && target != currentStep());

    if (app_->server->isRunning())
    {
        QStringList parts;
        for (const auto &s : states)
            parts << s.service + (s.kind == Net::ServiceState::Kind::Running ? QStringLiteral(" ✓") : QStringLiteral(" ✗"));
        status_->setText(tr("Server on %1 — %2").arg(app_->server->ip(), parts.join(QStringLiteral("  "))));
    }
    else
    {
        status_->setText(tr("Server stopped"));
    }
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
    // Anywhere in the window: certificates go to step 1, everything else to the library.
    QStringList certs, others;
    for (const QUrl &u : event->mimeData()->urls())
    {
        if (!u.isLocalFile())
            continue;
        const QString ext = QFileInfo(u.toLocalFile()).suffix().toLower();
        (QStringList { "p12", "pfx", "crt", "key", "pem" }.contains(ext) ? certs : others) << u.toLocalFile();
    }
    if (!certs.isEmpty())
    {
        showStep(Certificate);
        certificate_->importFiles(certs);
    }
    if (!others.isEmpty())
    {
        showStep(Events);
        events_->importPaths(others);
    }
    event->acceptProposedAction();
}

void MainWindow::saveScreenshots(const QString &folder)
{
    QDir().mkpath(folder);
    const QStringList files = { "1-certificate", "2-events", "3-choose", "4-connect", "5-live" };
    const QString saved = app_->theme();
    for (const QString &theme : { QStringLiteral("light"), QStringLiteral("dark") })
    {
        Ui::applyTheme(theme);
        QApplication::processEvents();
        Ui::refreshStyles(this);
        refresh();
        for (int i = 0; i < files.size(); i++)
        {
            showStep(i);
            refresh(); // colours computed from the palette
            QApplication::processEvents();
            grab().save(QDir(folder).filePath(QStringLiteral("%1-%2.png").arg(files[i], theme)));
            if (i == Connect)
            {
                connect_->showFriendCodes();
                QApplication::processEvents();
                grab().save(QDir(folder).filePath(QStringLiteral("4b-friend-codes-%1.png").arg(theme)));
                if (auto *toggle = connect_->findChild<QPushButton *>(QStringLiteral("friendCodesToggle")))
                    toggle->setChecked(false);
            }
        }
        SettingsDialog dialog(app_, this);
        dialog.adjustSize();
        dialog.grab().save(QDir(folder).filePath(QStringLiteral("6-settings-%1.png").arg(theme)));
    }
    Ui::applyTheme(saved);
}
