/*
 * This file is part of PokeGiftPlus.
 */

#include "LivePage.hpp"
#include "AppContext.hpp"
#include <AppVersion.hpp>
#include <PokePlusUi/PokePlusUi.hpp>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace
{
    QString timeText(const QDateTime &t)
    {
        return t.toLocalTime().toString(QStringLiteral("HH:mm:ss"));
    }

    // The result as a pill: ok / warn / fail; in progress in the accent.
    QLabel *badge(Net::Session::Result r, const QString &text)
    {
        switch (r)
        {
        case Net::Session::Result::Delivered:
        case Net::Session::Result::ConnectionTest:
            return new PokePlus::Pill(PokePlus::State::Ok, text);
        case Net::Session::Result::Failed:
        case Net::Session::Result::Stalled:
            return new PokePlus::Pill(PokePlus::State::Fail, text);
        case Net::Session::Result::NoGift:
            return new PokePlus::Pill(PokePlus::State::Warn, text);
        default:
            break;
        }
        // In progress: a pill's shape in the accent (the card is rebuilt on every refresh, theme changes included).
        const auto &p = PokePlus::Palette::current();
        auto *l = new QLabel(text);
        QFont f = l->font();
        f.setPointSizeF(f.pointSizeF() * 0.92);
        f.setBold(true);
        l->setFont(f);
        l->setStyleSheet(QStringLiteral("QLabel { background: %1; color: %2; border-radius: %3px; padding: 2px 10px; }")
                             .arg(p.accent.name(), p.onAccent.name())
                             .arg((l->fontMetrics().height() + 4) / 2));
        return l;
    }
}

SessionCard::SessionCard(const Net::Session &s, QWidget *parent) : PokePlus::Card(parent)
{
    const auto &palette = PokePlus::Palette::current();
    const QString muted = palette.muted.name();
    const Diagnosis d = diagnose(s, QDateTime::currentDateTimeUtc());
    const auto result = s.result();
    auto *layout = body();

    auto *head = new QHBoxLayout;
    const QString name = result == Net::Session::Result::ConnectionTest ? tr("DS connection test") : AppContext::codeName(s.gamecd);
    auto *title = new QLabel(
        QStringLiteral("<b>%1</b>  <span style=\"color: %4\">%2 · %3</span>").arg(name.toHtmlEscaped(), s.ip, timeText(s.start), muted));
    title->setToolTip(s.start.toLocalTime().toString(Qt::ISODate));
    head->addWidget(title, 1);
    head->addWidget(badge(result, resultLabel(result)), 0, Qt::AlignTop);
    layout->addLayout(head);

    // Timeline
    auto *line = new QHBoxLayout;
    line->setSpacing(2);
    bool pendingShown = false;
    // A connection test only goes as far as conntest: don't show the game's later steps as missing.
    QStringList order = s.order();
    if (result == Net::Session::Result::ConnectionTest)
        order = order.mid(0, order.indexOf("conntest") + 1);
    for (const QString &name : order)
    {
        const auto *st = s.lastStep(name);
        QString mark = QStringLiteral("·");
        QString color = muted;
        QString border = QStringLiteral("1px solid transparent");
        if (st)
        {
            mark = st->ok ? QStringLiteral("✓") : QStringLiteral("✗");
            color = st->ok ? PokePlus::okColor().name() : PokePlus::failColor().name();
        }
        else if (d.highlight == name && d.expectedButMissing)
        {
            mark = QStringLiteral("✗");
            color = PokePlus::failColor().name();
            border = QStringLiteral("1px dashed %1").arg(PokePlus::failColor().name());
        }
        else if (result == Net::Session::Result::InProgress && !pendingShown)
        {
            mark = QStringLiteral("…");
            color = palette.accent.name();
            pendingShown = true;
        }
        if (st)
            pendingShown = false;
        QString background = QStringLiteral("transparent");
        if (d.highlight == name)
        {
            border = d.expectedButMissing ? border : QStringLiteral("2px solid %1").arg(PokePlus::failColor().name());
            background = palette.alt.name();
        }
        auto *step
            = new QLabel(QStringLiteral("<span style=\"color:%1; font-weight:bold\">%2</span> %3").arg(color, mark, stepLabel(name)));
        step->setStyleSheet(
            QStringLiteral("QLabel { border: %1; border-radius: 6px; padding: 3px 4px; background: %2; }").arg(border, background));
        if (st)
            step->setToolTip(st->detail);
        line->addWidget(step);
    }
    line->addStretch();
    layout->addLayout(line);

    if (!d.hint.isEmpty())
    {
        auto *hint = PokePlus::paragraph(d.hint.toHtmlEscaped());
        if (result != Net::Session::Result::Delivered && result != Net::Session::Result::ConnectionTest)
            hint->setStyleSheet(
                QStringLiteral("color: %1;")
                    .arg(result == Net::Session::Result::NoGift ? PokePlus::warnColor().name() : PokePlus::failColor().name()));
        layout->addWidget(hint);
    }

    // Step details, newest last.
    QStringList details;
    for (const auto &st : s.steps)
    {
        details << QStringLiteral("%1  %2 %3  %4")
                       .arg(timeText(st.time), stepLabel(st.name), st.ok ? QStringLiteral("✓") : QStringLiteral("✗"),
                            st.detail.toHtmlEscaped());
    }
    auto *log = PokePlus::note(details.mid(std::max<qsizetype>(0, details.size() - 12)).join(QStringLiteral("<br>")));
    log->setVisible(false);

    auto *buttons = new QHBoxLayout;
    auto *more = new QPushButton(tr("Details"));
    more->setCheckable(true);
    connect(more, &QPushButton::toggled, log, &QWidget::setVisible);
    buttons->addWidget(more);
    const QString line1 = copyLine(s, QStringLiteral(POKEGIFTPLUS_VERSION));
    auto *copy = new QPushButton(tr("Copy summary"));
    copy->setToolTip(line1);
    connect(copy, &QPushButton::clicked, this, [line1, copy] {
        PokePlus::copyToClipboard(line1);
        copy->setText(QObject::tr("Copied"));
    });
    buttons->addWidget(copy);
    QString actionText;
    switch (d.action)
    {
    case Diagnosis::Action::Network:
        actionText = tr("DS settings");
        break;
    case Diagnosis::Action::Certificate:
        actionText = tr("Certificate");
        break;
    case Diagnosis::Action::Choose:
        actionText = tr("Activate an event for %1").arg(s.gamecd);
        break;
    case Diagnosis::Action::FriendCode:
        actionText = tr("Friend Codes");
        break;
    default:
        break;
    }
    if (!actionText.isEmpty())
    {
        auto *act = new QPushButton(actionText);
        const auto kind = d.action;
        const QString code = s.gamecd;
        connect(act, &QPushButton::clicked, this, [this, kind, code] { emit action(kind, code); });
        buttons->addWidget(act);
    }
    buttons->addStretch();
    layout->addLayout(buttons);
    layout->addWidget(log);
}

LivePage::LivePage(AppContext *app, QWidget *parent) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    // Waiting for a DS, or the server is stopped: a state, so a card.
    waitingCard_ = new PokePlus::Card;
    waiting_ = PokePlus::paragraph({});
    waitingCard_->body()->addWidget(waiting_);
    layout->addWidget(waitingCard_);
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto *inner = new QWidget;
    cards_ = new QVBoxLayout(inner);
    cards_->setContentsMargins(0, 0, 0, 0);
    cards_->addStretch();
    area->setWidget(inner);
    layout->addWidget(area, 1);
    refresh();
}

void LivePage::refresh()
{
    while (cards_->count() > 1)
    {
        QLayoutItem *item = cards_->takeAt(0);
        delete item->widget();
        delete item;
    }
    const auto &sessions = app_->server->sessions()->sessions();
    bool recent = false;
    int shown = 0;
    for (auto it = sessions.rbegin(); it != sessions.rend() && shown < 30; ++it, ++shown)
    {
        auto *card = new SessionCard(*it);
        connect(card, &SessionCard::action, this, &LivePage::action);
        cards_->insertWidget(cards_->count() - 1, card);
        recent = recent || it->last.secsTo(QDateTime::currentDateTimeUtc()) < 300;
    }
    QString text;
    if (!app_->server->isRunning())
    {
        text = tr("The server is stopped: start it on the DS setup tab.");
    }
    else if (!recent)
    {
        text = tr("<b>Waiting for a DS…</b> On your DS, open Mystery Gift and choose to receive via Wi-Fi. If nothing appears here within "
                  "a minute, the DS isn't using this computer as its DNS: check the DNS values (%1) on the DS.")
                   .arg(app_->server->ip());
    }
    waiting_->setText(text);
    waitingCard_->setVisible(!text.isEmpty());
}
