/*
 * This file is part of PokeGiftPlus.
 */

#include "ChoosePage.hpp"
#include "AppContext.hpp"
#include "Widgets.hpp"
#include <Core/Event/GameCodes.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    QString ago(const QDateTime &t)
    {
        if (!t.isValid())
            return {};
        const qint64 s = t.secsTo(QDateTime::currentDateTimeUtc());
        if (s < 60)
            return QObject::tr("seen just now");
        if (s < 3600)
            return QObject::tr("seen %n min ago", nullptr, int(s / 60));
        return QObject::tr("seen %1").arg(t.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    }

    char systemLanguageLetter()
    {
        switch (QLocale::system().language())
        {
        case QLocale::French:
            return 'F';
        case QLocale::German:
            return 'D';
        case QLocale::Italian:
            return 'I';
        case QLocale::Spanish:
            return 'S';
        case QLocale::Japanese:
            return 'J';
        case QLocale::Korean:
            return 'K';
        default:
            return 'E';
        }
    }
}

ChoosePage::ChoosePage(AppContext *app, QWidget *parent) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    Ui::addHeader(layout, tr("Choose"),
                  tr("Pick your game and its language, then the event it should receive. A DS only receives the event chosen for its "
                     "exact game and language."));

    auto *form = new QFormLayout;
    game_ = new QComboBox;
    for (const auto &g : Event::games())
        game_->addItem(QStringLiteral("%1 (Gen %2)").arg(QString::fromStdString(g.name)).arg(g.gen), QString::fromStdString(g.prefix));
    language_ = new QComboBox;
    auto *gl = new QHBoxLayout;
    gl->addWidget(game_);
    gl->addWidget(language_);
    gl->addStretch();
    form->addRow(tr("Game"), gl);
    code_ = new QLabel;
    form->addRow(tr("Game code"), code_);
    layout->addLayout(form);

    events_ = new QListWidget;
    events_->setAlternatingRowColors(true);
    events_->setWordWrap(true);
    layout->addWidget(events_, 2);
    preview_ = Ui::paragraph({});
    layout->addWidget(preview_);

    auto *row = new QHBoxLayout;
    allLanguages_ = new QCheckBox;
    apply_ = new QPushButton(tr("Use this event"));
    apply_->setDefault(true);
    row->addWidget(allLanguages_);
    row->addStretch();
    row->addWidget(apply_);
    layout->addLayout(row);
    message_ = Ui::paragraph({});
    message_->hide();
    layout->addWidget(message_);

    layout->addWidget(Ui::line());
    layout->addWidget(new QLabel(tr("<b>Chosen so far</b>")));
    chosen_ = new QTreeWidget;
    chosen_->setRootIsDecorated(false);
    chosen_->setHeaderLabels({ tr("Code"), tr("Game"), tr("Event"), tr("Last seen") });
    chosen_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    chosen_->setMaximumHeight(160);
    layout->addWidget(chosen_, 1);
    auto *clearRow = new QHBoxLayout;
    auto *clear = new QPushButton(tr("Offer nothing"));
    clear->setToolTip(tr("The selected game versions get no gift"));
    clearRow->addStretch();
    clearRow->addWidget(clear);
    layout->addLayout(clearRow);

    connect(game_, &QComboBox::currentIndexChanged, this, [this] {
        fillLanguages();
        fillEvents();
    });
    connect(language_, &QComboBox::currentIndexChanged, this, &ChoosePage::fillEvents);
    connect(events_, &QListWidget::currentRowChanged, this, &ChoosePage::updatePreview);
    connect(apply_, &QPushButton::clicked, this, &ChoosePage::apply);
    connect(allLanguages_, &QCheckBox::toggled, this, &ChoosePage::updatePreview);
    connect(chosen_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) { selectCode(item->text(0)); });
    connect(clear, &QPushButton::clicked, this, [this] {
        for (auto *item : chosen_->selectedItems())
            app_->library.arm(item->text(0), {});
        emit app_->changed();
    });

    // Start on the game last seen, else the system language.
    QString start;
    QDateTime latest;
    for (const auto &code : Event::knownCodes())
    {
        const QDateTime t = app_->server->sessions()->lastSeen(QString::fromStdString(code));
        if (t.isValid() && (!latest.isValid() || t > latest))
        {
            latest = t;
            start = QString::fromStdString(code);
        }
    }
    fillLanguages();
    if (!start.isEmpty())
    {
        selectCode(start);
    }
    else
    {
        const int i = language_->findData(QString(QChar::fromLatin1(systemLanguageLetter())));
        if (i >= 0)
            language_->setCurrentIndex(i);
    }
    refresh();
}

QString ChoosePage::currentCode() const
{
    return game_->currentData().toString() + language_->currentData().toString();
}

void ChoosePage::selectCode(const QString &code)
{
    if (code.size() != 4)
        return;
    const int g = game_->findData(code.left(3).toUpper());
    if (g < 0)
        return;
    game_->setCurrentIndex(g);
    const int l = language_->findData(code.right(1).toUpper());
    if (l >= 0)
        language_->setCurrentIndex(l);
}

void ChoosePage::fillLanguages()
{
    const QString keep = language_->currentData().toString();
    const QString prefix = game_->currentData().toString();
    int gen = 4;
    for (const auto &g : Event::games())
        if (QString::fromStdString(g.prefix) == prefix)
            gen = g.gen;
    language_->blockSignals(true);
    language_->clear();
    for (char c : Event::shippedLanguages(gen))
        language_->addItem(AppContext::languageName(QChar::fromLatin1(c)), QString(QChar::fromLatin1(c)));
    int i = language_->findData(keep);
    if (i < 0 && keep == "E")
        i = language_->findData("O"); // English is E in Gen 4, O in Gen 5
    if (i < 0 && keep == "O")
        i = language_->findData("E");
    language_->setCurrentIndex(std::max(0, i));
    language_->blockSignals(false);
}

void ChoosePage::fillEvents()
{
    const QString code = currentCode();
    const QString name = AppContext::codeName(code);
    const QDateTime seen = app_->server->sessions()->lastSeen(code);
    code_->setText(seen.isValid() ? QStringLiteral("<b>%1</b> · %2").arg(code, ago(seen)) : QStringLiteral("<b>%1</b>").arg(code));
    allLanguages_->setText(tr("Same event for every language of %1").arg(game_->currentText().section(" (", 0, 0)));

    const QString armed = app_->library.armedSha1(code);
    events_->blockSignals(true);
    events_->clear();
    auto *nothing = new QListWidgetItem(tr("Nothing (this version gets no gift)"), events_);
    nothing->setData(Qt::UserRole, QString());
    int current = 0;
    QList<const Event::LibraryEvent *> fit, unfit;
    for (const auto &e : app_->library.events())
        (Event::Library::whyNot(e, code).isEmpty() ? fit : unfit) << &e;
    for (const auto *e : fit)
    {
        auto *item = new QListWidgetItem(QStringLiteral("%1 — %2").arg(e->title(), AppContext::contentText(e->parsed)), events_);
        item->setData(Qt::UserRole, e->sha1);
        item->setToolTip(tr("%1\nGames: %2\nFile: %3").arg(e->title(), AppContext::gamesText(e->parsed), e->originalName));
        if (e->sha1 == armed)
            current = events_->count() - 1;
    }
    for (const auto *e : unfit)
    {
        const QString why = Event::Library::whyNot(*e, code);
        auto *item = new QListWidgetItem(QStringLiteral("%1 — %2").arg(e->title(), why), events_);
        item->setData(Qt::UserRole, e->sha1);
        item->setFlags(item->flags() & ~Qt::ItemIsEnabled & ~Qt::ItemIsSelectable);
        item->setToolTip(why);
    }
    if (app_->library.events().isEmpty())
    {
        auto *item = new QListWidgetItem(tr("Import events first: there is nothing to choose yet."), events_);
        item->setFlags(Qt::NoItemFlags);
    }
    else if (fit.isEmpty())
    {
        auto *item = new QListWidgetItem(tr("None of your events fits %1. Find one in the sources (Events step).").arg(name), events_);
        item->setFlags(Qt::NoItemFlags);
    }
    events_->setCurrentRow(current);
    events_->blockSignals(false);
    updatePreview();
}

void ChoosePage::updatePreview()
{
    const QString code = currentCode();
    const QString name = AppContext::codeName(code);
    auto *item = events_->currentItem();
    const QString sha1 = item ? item->data(Qt::UserRole).toString() : QString();
    const auto *e = app_->library.find(sha1);
    if (!e)
    {
        preview_->setText(tr("%1 will receive <b>nothing</b>.").arg(name));
    }
    else
    {
        QString text = tr("%1 will receive <b>%2</b>: %3").arg(name, e->title().toHtmlEscaped(), AppContext::contentText(e->parsed).toHtmlEscaped());
        if (e->parsed.cardId)
            text += tr(" · card #%1").arg(*e->parsed.cardId);
        preview_->setText(text);
    }
    const bool same = app_->library.armedSha1(code) == sha1;
    apply_->setEnabled(!same || allLanguages_->isChecked());
}

void ChoosePage::apply()
{
    auto *item = events_->currentItem();
    const QString sha1 = item ? item->data(Qt::UserRole).toString() : QString();
    QStringList codes { currentCode() };
    if (allLanguages_->isChecked())
    {
        codes.clear();
        for (int i = 0; i < language_->count(); i++)
            codes << game_->currentData().toString() + language_->itemData(i).toString();
    }
    QStringList errors, done;
    for (const auto &code : codes)
    {
        const QString err = app_->library.arm(code, sha1);
        if (err.isEmpty())
            done << code;
        else
            errors << QStringLiteral("%1: %2").arg(code, err);
    }
    QString text;
    if (!done.isEmpty())
        text = sha1.isEmpty() ? tr("%1 will get no gift.").arg(done.join(", ")) : tr("Chosen for %1.").arg(done.join(", "));
    if (!errors.isEmpty())
        text += (text.isEmpty() ? QString() : QStringLiteral("<br>")) + errors.join("<br>").toHtmlEscaped();
    message_->setText(text);
    message_->setVisible(!text.isEmpty());
    emit app_->changed();
}

void ChoosePage::refresh()
{
    fillEvents();
    chosen_->clear();
    const auto armed = app_->library.armed();
    for (auto it = armed.begin(); it != armed.end(); ++it)
    {
        const auto *e = app_->library.find(it.value());
        auto *item = new QTreeWidgetItem(chosen_);
        item->setText(0, it.key());
        item->setText(1, AppContext::codeName(it.key()));
        item->setText(2, e ? e->title() : QString());
        item->setText(3, ago(app_->server->sessions()->lastSeen(it.key())));
    }
    if (armed.isEmpty())
    {
        auto *item = new QTreeWidgetItem(chosen_);
        item->setText(1, tr("Nothing chosen yet"));
        item->setFlags(Qt::NoItemFlags);
    }
}
