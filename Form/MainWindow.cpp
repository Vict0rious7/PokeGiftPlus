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
#include <AppVersion.hpp>
#include <PokePlusUi/PokePlusUi.hpp>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMimeData>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

const char *const MainWindow::guideUrl = "https://vict0rious7.github.io/pokegiftplus/";

MainWindow::MainWindow(AppContext *app, QWidget *parent) : QMainWindow(parent), app_(app), refreshTimer_(new QTimer(this))
{
    setWindowTitle(QStringLiteral("PokeGiftPlus %1").arg(QStringLiteral(POKEGIFTPLUS_VERSION)));
    setAcceptDrops(true);
    resize(1040, 760);
    const QString guide = QString::fromLatin1(guideUrl);

    root_ = new QStackedWidget;

    // First launch: the certificate, alone, in a frame with one page (no tabs).
    welcome_ = new PokePlus::Frame;
    welcome_->setIcon(windowIcon());
    certificate_ = new CertificatePage(app_, nullptr, false);
    auto *first = new QWidget;
    auto *fl = new QVBoxLayout(first);
    fl->setContentsMargins(16, 14, 16, 12);
    certificate_->layout()->setContentsMargins(0, 0, 0, 0);
    fl->addWidget(certificate_);
    welcome_->addPage(first, tr("Certificate"), tr("Your Wii certificate"), tr("Welcome to PokeGiftPlus. One thing to set up first, once."),
                      guide);
    root_->addWidget(welcome_);

    // Then: the tabs.
    frame_ = new PokePlus::Frame;
    frame_->setIcon(windowIcon());
    gifts_ = new ChoosePage(app_);
    setup_ = new ConnectPage(app_);
    live_ = new LivePage(app_);
    frame_->addPage(withStepCard(gifts_), tr("Gifts"), tr("Gifts"),
                    tr("Pick your game, its language and an event, then press Activate event."), guide);
    frame_->addPage(withStepCard(setup_), tr("DS setup"), tr("DS setup"),
                    tr("The address your DS uses as DNS, the server it reaches, and how to set up the DS."), guide);
    frame_->addPage(withStepCard(live_), tr("Live"), tr("Live"), tr("Each DS that connects, step by step."), guide);
    root_->addWidget(frame_);
    setCentralWidget(root_);

    // Settings: the status bar button of either frame, and ⌘, (Ctrl+,) on the window, also in the macOS app menu.
    QAction *settings = frame_->settingsAction();
    frame_->removeAction(settings);
    welcome_->removeAction(welcome_->settingsAction());
    addAction(settings);
    if (QGuiApplication::platformName() == QLatin1String("cocoa"))
        menuBar()->addMenu(tr("File"))->addAction(settings); // moves to the app menu; the empty File menu stays hidden
    connect(frame_, &PokePlus::Frame::settingsRequested, this, &MainWindow::openSettings);
    connect(welcome_, &PokePlus::Frame::settingsRequested, this, &MainWindow::openSettings);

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
    // Colours computed from the palette (states, session cards), also when the system switches theme (Automatic).
    connect(PokePlus::themeNotifier(), &PokePlus::ThemeNotifier::changed, this, &MainWindow::refresh);
    // "x min ago" texts and stalled sessions.
    auto *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, &MainWindow::scheduleRefresh);
    clock->start(15000);

    refresh();
    // Start where there is something to do: choosing, then the server, else watching.
    if (app_->library.armed().isEmpty())
        showTab(Gifts);
    else if (stepTarget_ == Setup)
        showTab(Setup);
    else
        showTab(Live);
}

QWidget *MainWindow::withStepCard(QWidget *page)
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(16, 14, 16, 12);
    v->setSpacing(12);
    if (page->layout())
        page->layout()->setContentsMargins(0, 0, 0, 0);

    auto *card = new PokePlus::Card;
    auto *row = new QHBoxLayout;
    auto *text = PokePlus::paragraph({});
    row->addWidget(text, 1);
    auto *go = new QPushButton;
    connect(go, &QPushButton::clicked, this, [this] {
        if (stepTarget_ >= 0)
            showTab(stepTarget_);
    });
    row->addWidget(go, 0, Qt::AlignVCenter);
    card->body()->addLayout(row);
    card->hide();
    v->addWidget(card);
    v->addWidget(page, 1);
    stepCards_ << card;
    stepTexts_ << text;
    stepActions_ << go;
    return w;
}

void MainWindow::showTab(int tab)
{
    frame_->setCurrentIndex(tab);
}

int MainWindow::currentTab() const
{
    return frame_->currentIndex();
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

    // Next step: the most blocking problem first. Its tab says it itself; the other tabs show it as a card.
    QString title, body, action;
    int target = -1;
    const auto states = app_->server->states();
    QString serviceProblem;
    for (const auto &s : states)
        if (app_->server->isRunning() && s.kind != Net::ServiceState::Kind::Running)
            serviceProblem = serviceProblem.isEmpty() ? s.service : serviceProblem;
    if (app_->library.events().isEmpty())
    {
        title = tr("Import an event.");
        body = tr("Add the event files you want to offer on the Gifts tab.");
        action = tr("Gifts");
        target = Gifts;
    }
    else if (app_->library.armed().isEmpty())
    {
        title = tr("No event is active.");
        body = tr("On the Gifts tab, pick your game, its language and an event, then press Activate event.");
        action = tr("Gifts");
        target = Gifts;
    }
    else if (!app_->server->isRunning())
    {
        title = tr("The server is stopped.");
        body = tr("The DS needs this computer's DNS, HTTP and HTTPS services: start them on the DS setup tab.");
        action = tr("DS setup");
        target = Setup;
    }
    else if (!serviceProblem.isEmpty())
    {
        title = tr("The %1 service isn't running.").arg(serviceProblem);
        body = tr("The DS can't go through without it.");
        action = tr("See why");
        target = Setup;
    }
    stepTarget_ = target;
    for (int i = 0; i < stepCards_.size(); i++)
    {
        const bool show = target >= 0 && i != target;
        stepTexts_[i]->setText(QStringLiteral("<b>%1</b> %2").arg(title.toHtmlEscaped(), body.toHtmlEscaped()));
        stepActions_[i]->setText(action);
        stepCards_[i]->setVisible(show);
    }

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
    frame_->setStatus(parts);
    welcome_->setStatus(parts);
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
        PokePlus::applyTheme(theme); // restyles every window and refreshes this one
        auto save = [&](const QString &name) {
            QApplication::processEvents();
            grab().save(QDir(folder).filePath(QStringLiteral("%1-%2.png").arg(name, theme)));
        };
        // The first-launch screen, shown for a moment even when a certificate is installed.
        root_->setCurrentIndex(0);
        save(QStringLiteral("0-welcome"));
        refresh();
        const QStringList files = { "1-gifts", "2-setup", "3-live" };
        for (int i = 0; i < files.size(); i++)
        {
            showTab(i);
            save(files[i]);
            if (i == Setup)
            {
                setup_->showFriendCodes();
                save(QStringLiteral("2b-friend-codes"));
                setup_->showFriendCodes(false);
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
    PokePlus::applyTheme(saved);
}
