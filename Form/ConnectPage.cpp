/*
 * This file is part of PokeGiftPlus.
 * Texts from the UX notes (NDS-mystery-gift docs/UX-NOTES.md, section 3).
 */

#include "ConnectPage.hpp"
#include "AppContext.hpp"
#include "Widgets.hpp"
#include <Core/Net/Interfaces.hpp>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace
{
    QWidget *scrollText(const QString &html)
    {
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        auto *label = Ui::paragraph(html);
        label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        label->setContentsMargins(6, 6, 6, 6);
        area->setWidget(label);
        return area;
    }

    QString wifiText()
    {
        return QObject::tr(
            "<b>Wi-Fi your DS can use</b><ul>"
            "<li><b>2.4 GHz</b> only.</li>"
            "<li><b>Open (no password) or WEP</b> for all Gen 4 games and for Black/White: the original DS and DS Lite only know these.</li>"
            "<li>Black 2 / White 2 on a DSi or 3DS may also accept WPA2 (untested).</li>"
            "<li><b>The network needs no internet.</b> It can be completely isolated; that's safer with an open or WEP network.</li>"
            "<li>This computer and the DS must be on the same network.</li></ul>"
            "<b>Ways to get such a network</b><ul>"
            "<li><i>Known to work:</i> an old router set to access-point mode, with open or WEP security.</li>"
            "<li><i>Untested:</i> a Linux computer as access point (<code>hostapd</code>); its Wi-Fi chip must support AP mode.</li>"
            "<li><i>Untested:</i> an Android hotspot with security set to “None” (some phones no longer offer it).</li>"
            "<li><i>Reported failing:</i> macOS Internet Sharing.</li>"
            "<li><i>Untested, probably WPA2 only:</i> Windows Mobile Hotspot.</li></ul>");
    }

    QString dsText(const QString &ip)
    {
        return QObject::tr(
                   "<b>Point the DS at this computer</b> (once per access point)<ol>"
                   "<li>Start the game. On the main menu (before loading your save), choose <b>Nintendo WFC Settings</b>, then "
                   "<b>Nintendo Wi-Fi Connection Settings</b>.</li>"
                   "<li>Pick an empty connection (1, 2 or 3), then <b>Manual Setup</b>, and enter your network name and its security "
                   "(None or the WEP key).</li>"
                   "<li>Set <b>Auto-obtain DNS</b> to <b>No</b>. Enter <b>%1</b> as <b>Primary DNS</b> and as <b>Secondary DNS</b>, "
                   "each group with 3 digits.</li>"
                   "<li>Save, then run the connection test. The Live tab shows a green <i>Connection test OK</i> card.</li></ol>"
                   "Gen 4 games, even on a DSi or 3DS, only use connections 1–3 (open/WEP). Black 2 / White 2 on DSi or 3DS run in "
                   "DSi mode and use the console's own settings (DSi: System Settings → Internet, connections 4–6 under Advanced "
                   "Setup, which allow WPA/WPA2): unconfirmed.")
            .arg(Net::dsForm(ip));
    }

    QString gen4Text()
    {
        return QObject::tr(
            "<b>Unlock Mystery Gift</b><ul>"
            "<li><i>Diamond, Pearl, Platinum:</i> in Jubilife City, go into the Jubilife TV building and find the man who asks you "
            "for words (an upper floor: check in game). Enter <b>EVERYONE HAPPY</b>, then <b>WI-FI CONNECTION</b>. Save and "
            "restart: <b>Mystery Gift</b> now appears on the main menu.</li>"
            "<li><i>HeartGold, SoulSilver:</i> Mystery Gift is on the main menu from the start.</li></ul>"
            "<b>Receive the gift</b>: main menu → <b>Mystery Gift</b> → the Wi-Fi option (“Get via Nintendo Wi-Fi Connection” in "
            "Diamond/Pearl; “Get from Wi-Fi Connection” in Platinum and HeartGold/SoulSilver). The DS asks to connect and save; the Live "
            "tab opens by itself to show each step. Then load your save and collect the gift from the delivery person.");
    }

    QString gen5Text()
    {
        return QObject::tr(
            "<b>Unlock Mystery Gift</b>: on the main menu of Black, White, Black 2 and White 2 (you may need the Pokédex first).<br><br>"
            "<b>Receive the gift</b>: main menu → <b>Mystery Gift</b> → <b>Get from Wi-Fi Connection</b>. The DS asks to connect and "
            "save; the Live tab opens by itself. Then load your save and collect the gift from the delivery person.<br><br>"
            "Menu names come from the English games and vary a little between games and languages.");
    }
}

ConnectPage::ConnectPage(AppContext *app, QWidget *parent) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    Ui::addHeader(layout, tr("DS setup"));

    auto *dnsBox = new QGroupBox(tr("Primary and Secondary DNS on the DS"));
    auto *dl = new QVBoxLayout(dnsBox);
    ip_ = new QLabel;
    QFont big = ip_->font();
    big.setPointSizeF(big.pointSizeF() * 2.6);
    big.setBold(true);
    ip_->setFont(big);
    dl->addWidget(Ui::copyRow(ip_));
    dsForm_ = new QLabel;
    dl->addWidget(dsForm_);
    auto *srcRow = new QHBoxLayout;
    ipSource_ = Ui::note({});
    srcRow->addWidget(ipSource_, 1);
    auto *change = new QPushButton(tr("Change network…"));
    connect(change, &QPushButton::clicked, this, &ConnectPage::openSettings);
    srcRow->addWidget(change);
    dl->addLayout(srcRow);
    layout->addWidget(dnsBox);

    // The server, on one line; each service's state only when asked, or when one isn't running.
    dl->addWidget(Ui::line());
    auto *top = new QHBoxLayout;
    serverLine_ = new QLabel;
    serverLine_->setTextFormat(Qt::RichText);
    top->addWidget(serverLine_, 1);
    servicesToggle_ = new QPushButton(tr("Details"));
    servicesToggle_->setCheckable(true);
    top->addWidget(servicesToggle_);
    toggle_ = new QPushButton;
    connect(toggle_, &QPushButton::clicked, this, [this] {
        if (app_->server->isRunning())
            app_->stopServer();
        else
            app_->startServer();
    });
    top->addWidget(toggle_);
    dl->addLayout(top);
    servicesBox_ = new QWidget;
    services_ = new QVBoxLayout(servicesBox_);
    services_->setContentsMargins(0, 0, 0, 0);
    servicesBox_->setVisible(false);
    connect(servicesToggle_, &QPushButton::toggled, servicesBox_, &QWidget::setVisible);
    dl->addWidget(servicesBox_);
    layout->addWidget(dnsBox);

    // Gen 5: the GameSpy profile of a save that went online before (error 60000).
    auto *fcBox = new QGroupBox(tr("Friend Codes (Black, White, Black 2, White 2)"));
    friendCodes_ = fcBox;
    auto *fl = new QVBoxLayout(fcBox);
    fl->addWidget(Ui::note(tr("Only for a save that has been online before (Nintendo, Wiimmfi…): type the Friend Code the game shows in its "
                               "Pal Pad, or it stops with error 60000. A save that never went online needs nothing here.")));
    auto *grid = new QFormLayout;
    const QStringList names = { tr("Black"), tr("White"), tr("Black 2"), tr("White 2") };
    const QStringList prefixes = Net::Profiles::friendCodeGames();
    for (int i = 0; i < prefixes.size(); i++)
    {
        auto *row = new QHBoxLayout;
        auto *edit = new QLineEdit(app_->profiles.friendCode(prefixes[i]));
        edit->setPlaceholderText(QStringLiteral("0000-0000-0000"));
        edit->setMaxLength(16);
        edit->setFixedWidth(150);
        auto *state = new QLabel;
        row->addWidget(edit);
        row->addWidget(state, 1);
        grid->addRow(names[i], row);
        codeEdits_ << edit;
        codeStates_ << state;
        connect(edit, &QLineEdit::editingFinished, this, [this, i, prefixes] {
            QLineEdit *e = codeEdits_[i];
            const QString err = app_->profiles.setFriendCode(prefixes[i], e->text());
            if (err.isEmpty())
            {
                e->setText(app_->profiles.friendCode(prefixes[i]));
                codeStates_[i]->setText(e->text().isEmpty() ? QString() : tr("saved"));
                codeStates_[i]->setStyleSheet(QStringLiteral("color: %1;").arg(Ui::okColor().name()));
            }
            else
            {
                codeStates_[i]->setText(err);
                codeStates_[i]->setStyleSheet(QStringLiteral("color: %1;").arg(Ui::failColor().name()));
            }
        });
    }
    fl->addLayout(grid);
    fcBox->setVisible(false);
    auto *fcToggle = new QPushButton(tr("Friend Codes (Gen 5)…"));
    fcToggle->setCheckable(true);
    connect(fcToggle, &QPushButton::toggled, fcBox, &QWidget::setVisible);
    fcToggle->setObjectName(QStringLiteral("friendCodesToggle"));
    auto *fcRow = new QHBoxLayout;
    fcRow->addWidget(fcToggle);
    fcRow->addWidget(Ui::note(tr("Black, White, Black 2, White 2: only if the game stops with error 60000.")), 1);
    layout->addLayout(fcRow);
    layout->addWidget(fcBox);

    auto *tabs = new QTabWidget;
    tabs->addTab(scrollText(wifiText()), tr("Wi-Fi"));
    tabs->addTab(scrollText({}), tr("DS settings"));
    tabs->addTab(scrollText(gen4Text()), tr("Gen 4 games"));
    tabs->addTab(scrollText(gen5Text()), tr("Gen 5 games"));
    tabs->setObjectName(QStringLiteral("instructions"));
    layout->addWidget(tabs, 1);
    refresh();
}

void ConnectPage::showFriendCodes()
{
    if (auto *toggle = findChild<QPushButton *>(QStringLiteral("friendCodesToggle")))
        toggle->setChecked(true);
    if (!codeEdits_.isEmpty())
        codeEdits_.first()->setFocus();
}

void ConnectPage::refresh()
{
    const QString ip = app_->server->isRunning() ? app_->server->ip() : app_->serverIp();
    ip_->setText(ip.isEmpty() ? tr("no network") : ip);
    dsForm_->setText(ip.isEmpty() ? tr("Connect this computer to the DS's Wi-Fi network first.")
                                  : tr("On the DS, type it with 3 digits per group: <b>%1</b>").arg(Net::dsForm(ip)));
    ipSource_->setText(app_->ipIsAutomatic() ? tr("Detected automatically (the network this computer uses). Change it only if this "
                                                  "computer is on several networks and the wrong one was picked.")
                                             : tr("Set by you in Settings."));
    if (auto *tabs = findChild<QTabWidget *>(QStringLiteral("instructions")))
    {
        if (auto *area = qobject_cast<QScrollArea *>(tabs->widget(1)))
            static_cast<QLabel *>(area->widget())->setText(dsText(ip.isEmpty() ? QStringLiteral("x.x.x.x") : ip));
    }

    const bool running = app_->server->isRunning();
    toggle_->setText(running ? tr("Stop server") : tr("Start server"));
    int up = 0;
    const auto now = app_->server->states();
    for (const auto &s : now)
        up += s.kind == Net::ServiceState::Kind::Running ? 1 : 0;
    const bool allUp = running && !now.isEmpty() && up == now.size();
    if (!running)
        serverLine_->setText(tr("<b>Server</b> <span style=\"color:%1\">● stopped</span>").arg(palette().color(QPalette::PlaceholderText).name()));
    else if (allUp)
        serverLine_->setText(tr("<b>Server</b> <span style=\"color:%1\">● running</span> — all %2 services")
                                 .arg(Ui::okColor().name())
                                 .arg(now.size()));
    else
        serverLine_->setText(tr("<b>Server</b> <span style=\"color:%1\">● %2 of %3 services running</span> — see why below")
                                 .arg(Ui::failColor().name())
                                 .arg(up)
                                 .arg(now.size()));
    if (running && !allUp && !servicesToggle_->isChecked())
        servicesToggle_->setChecked(true); // a problem: show which service and why
    while (QLayoutItem *item = services_->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    const QStringList purpose = { tr("tells the DS that this computer is Nintendo's server"), tr("connection test, port 80"),
                                  tr("login and gift download over the DS's old encryption (SSLv3), port 443"),
                                  tr("Gen 5 only: “is the server up?”, UDP port 27900"), tr("Gen 5 only: GameSpy login, TCP port 29900") };
    auto states = app_->server->states();
    if (states.isEmpty())
    {
        for (const char *name : { "DNS", "HTTP", "HTTPS", "GameSpy check", "GameSpy login" })
        {
            Net::ServiceState s;
            s.service = QString::fromLatin1(name);
            states << s;
        }
    }
    for (int i = 0; i < states.size(); i++)
    {
        const auto &s = states[i];
        QString state;
        QColor color = palette().color(QPalette::PlaceholderText);
        switch (s.kind)
        {
        case Net::ServiceState::Kind::Stopped:
            state = tr("stopped");
            break;
        case Net::ServiceState::Kind::Running:
            state = s.note.isEmpty() ? tr("running") : tr("running — %1").arg(s.note);
            color = s.note.isEmpty() ? Ui::okColor() : Ui::warnColor();
            break;
        case Net::ServiceState::Kind::InUse:
            state = tr("port in use");
            color = Ui::failColor();
            break;
        case Net::ServiceState::Kind::NoPermission:
            state = tr("no permission");
            color = Ui::failColor();
            break;
        case Net::ServiceState::Kind::NoAddress:
            state = tr("address not available");
            color = Ui::failColor();
            break;
        case Net::ServiceState::Kind::Error:
            state = tr("error");
            color = Ui::failColor();
            break;
        }
        QString where;
        if (s.kind == Net::ServiceState::Kind::Running)
            where = s.anyAddress ? tr(" · listens on %1 (every network)").arg(s.address) : tr(" · listens on %1").arg(s.address);
        auto *row = Ui::paragraph(QStringLiteral("<b>%1</b> <span style=\"color:%2\">● %3</span> — %4<span style=\"color: palette(placeholder-text)\">%5</span>")
                                      .arg(s.service, color.name(), state.toHtmlEscaped(), purpose.value(i), where.toHtmlEscaped()));
        if (!s.listenNote.isEmpty())
            row->setToolTip(s.listenNote);
        services_->addWidget(row);
        if (!s.message.isEmpty())
        {
            auto *msg = Ui::paragraph(s.message.toHtmlEscaped());
            msg->setContentsMargins(18, 0, 0, 0);
            services_->addWidget(msg);
        }
        if (!s.fixCommand.isEmpty())
        {
            auto *cmd = new QLabel(s.fixCommand);
            cmd->setFont(QFont(QStringLiteral("monospace")));
            auto *w = Ui::copyRow(cmd);
            w->setContentsMargins(18, 0, 0, 0);
            services_->addWidget(w);
        }
    }
}
