/*
 * This file is part of PokeGiftPlus.
 */

#include "ChoosePage.hpp"
#include "AppContext.hpp"
#include "EventsPage.hpp"
#include "Widgets.hpp"
#include <Core/Event/GameCodes.hpp>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLocale>
#include <QPushButton>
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
    Ui::addHeader(layout, tr("Gifts"),
                  tr("Pick your game, its language and an event, then press <b>Activate event</b>. One event is active at a "
                     "time: only that game and language receive it."));

    // Import: buttons here, or drop files anywhere in the window.
    auto *importRow = new QHBoxLayout;
    auto *files = new QPushButton(tr("Import files…"));
    connect(files, &QPushButton::clicked, this, [this] {
        const QStringList f = QFileDialog::getOpenFileNames(this, tr("Event files"), {},
                                                            tr("Event files (*.myg *.pcd *.wc4 *.pgf *.wc5 *.bin *.wc5full *.zip)"));
        if (!f.isEmpty())
            importPaths(f);
    });
    auto *folder = new QPushButton(tr("Import a folder…"));
    connect(folder, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Folder of event files"));
        if (!d.isEmpty())
            importPaths({ d });
    });
    library_ = new QPushButton;
    connect(library_, &QPushButton::clicked, this, &ChoosePage::openLibrary);
    importRow->addWidget(files);
    importRow->addWidget(folder);
    importRow->addStretch();
    importRow->addWidget(library_);
    layout->addLayout(importRow);
    layout->addWidget(Ui::note(tr("Or drop files, a folder or a .zip anywhere in this window. Events: "
                                  "<a href=\"https://github.com/InternalLoss/DLS1-Files\">InternalLoss/DLS1-Files</a> (import the whole "
                                  "folder: its game-code folders tell each event's language) or the "
                                  "<a href=\"https://github.com/projectpokemon/EventsGallery\">Project Pokémon Events Gallery</a>. "
                                  "The app never downloads anything for you.")));
    imported_ = Ui::paragraph({});
    imported_->hide();
    layout->addWidget(imported_);
    layout->addWidget(Ui::line());

    auto *form = new QFormLayout;
    game_ = new QComboBox;
    for (const auto &g : Event::games())
        game_->addItem(QStringLiteral("%1 (Gen %2)").arg(QString::fromStdString(g.name)).arg(g.gen), QString::fromStdString(g.prefix));
    language_ = new QComboBox;
    auto *gl = new QHBoxLayout;
    gl->addWidget(game_);
    gl->addWidget(language_);
    code_ = new QLabel;
    gl->addWidget(code_);
    gl->addStretch();
    form->addRow(tr("Game"), gl);
    event_ = new QComboBox;
    event_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    event_->setMinimumContentsLength(40);
    auto *eventColumn = new QVBoxLayout;
    eventColumn->addWidget(event_);
    details_ = Ui::note({});
    eventColumn->addWidget(details_);
    unknown_ = Ui::note({});
    eventColumn->addWidget(unknown_);
    form->addRow(tr("Event"), eventColumn);
    layout->addLayout(form);

    auto *row = new QHBoxLayout;
    activate_ = new QPushButton;
    activate_->setCheckable(true);
    activate_->setMinimumWidth(220);
    activate_->setDefault(true);
    row->addWidget(activate_);
    row->addStretch();
    layout->addLayout(row);

    // What the server offers right now.
    auto *box = new QFrame;
    box->setObjectName(QStringLiteral("activeBox"));
    box->setStyleSheet(QStringLiteral("QFrame#activeBox { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 8px; }"));
    auto *bl = new QHBoxLayout(box);
    active_ = Ui::paragraph({});
    bl->addWidget(active_, 1);
    stop_ = new QPushButton(tr("Stop"));
    stop_->setToolTip(tr("No event offered to any game"));
    connect(stop_, &QPushButton::clicked, this, [this] {
        app_->library.deactivateAll();
        emit app_->changed();
    });
    bl->addWidget(stop_, 0, Qt::AlignTop);
    layout->addWidget(box);
    layout->addStretch();

    connect(game_, &QComboBox::currentIndexChanged, this, [this] {
        fillLanguages();
        fillEvents();
    });
    connect(language_, &QComboBox::currentIndexChanged, this, [this] { fillEvents(); });
    connect(event_, &QComboBox::currentIndexChanged, this, &ChoosePage::updateState);
    connect(activate_, &QPushButton::clicked, this, &ChoosePage::toggleActive);

    // Start on the active event, else the game last seen, else the system language.
    QString start = app_->library.armed().isEmpty() ? QString() : app_->library.armed().firstKey();
    QDateTime latest;
    for (const auto &code : Event::knownCodes())
    {
        if (!start.isEmpty())
            break;
        const QDateTime t = app_->server->sessions()->lastSeen(QString::fromStdString(code));
        if (t.isValid() && (!latest.isValid() || t > latest))
            latest = t;
    }
    if (start.isEmpty() && latest.isValid())
        for (const auto &code : Event::knownCodes())
            if (app_->server->sessions()->lastSeen(QString::fromStdString(code)) == latest)
                start = QString::fromStdString(code);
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

QString ChoosePage::currentEvent() const
{
    return event_->currentData().toString();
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

void ChoosePage::fillEvents(bool force)
{
    const QString code = currentCode();
    const QDateTime seen = app_->server->sessions()->lastSeen(code);
    code_->setText(seen.isValid() ? QStringLiteral("<b>%1</b> · %2").arg(code, ago(seen)) : QStringLiteral("<b>%1</b>").arg(code));
    library_->setText(tr("Event library (%1)…").arg(app_->library.events().size()));

    // Rebuild only when something it shows changed: the clock refreshes every page every 15 s.
    qsizetype hints = 0; // languages learnt by importing a folder again
    for (const auto &e : app_->library.events())
        hints += e.langHints.size();
    const QString key = QStringLiteral("%1|%2|%3").arg(code).arg(app_->library.events().size()).arg(hints);
    if (key == filledKey_ && !force)
    {
        updateState();
        return;
    }
    filledKey_ = key;

    // Only events this exact game and language can receive, meant for that language.
    const auto game = Event::parseCode(code.toStdString());
    const QString lang = game ? QString::fromStdString(game->lang) : QString();
    const QString keep = currentEvent();
    const QString active = app_->library.armedSha1(code);
    int unknown = 0;
    event_->blockSignals(true);
    event_->clear();
    for (const auto &e : app_->library.events())
    {
        if (!Event::Library::whyNot(e, code).isEmpty())
            continue;
        const auto fit = e.fitsLanguage(lang);
        if (fit == Event::LibraryEvent::LangFit::Unknown && e.sha1 != active)
            unknown++;
        if (fit != Event::LibraryEvent::LangFit::Yes && e.sha1 != active) // the active one is always listed
            continue;
        event_->addItem(QStringLiteral("%1 — %2").arg(e.title(), AppContext::contentText(e.parsed)), e.sha1);
    }
    const QString name = AppContext::codeName(code);
    event_->setEnabled(event_->count() > 0);
    if (event_->count() == 0)
        event_->addItem(app_->library.events().isEmpty() ? tr("Import events first (buttons above)")
                                                         : tr("No event for %1 in your library").arg(name));
    int i = event_->findData(active.isEmpty() ? keep : active);
    if (i < 0)
        i = event_->findData(keep);
    event_->setCurrentIndex(std::max(0, i));
    event_->blockSignals(false);
    unknown_->setText(unknown == 0 ? QString()
                                   : (unknown == 1 ? tr("1 event for this game has no known language, so it isn't listed.")
                                                   : tr("%1 events for this game have no known language, so they aren't listed.").arg(unknown))
                          + tr(" Import their DLS1-Files folder again: each game-code folder (ADAF = French Diamond…) tells it."));
    unknown_->setVisible(unknown > 0);
    updateState();
}

void ChoosePage::updateState()
{
    const QString code = currentCode();
    const QString sha1 = currentEvent();
    const auto *e = app_->library.find(sha1);
    if (e)
    {
        QString text = AppContext::contentText(e->parsed).toHtmlEscaped();
        if (e->parsed.cardId)
            text += tr(" · card #%1").arg(*e->parsed.cardId);
        text += tr(" · %1 · file %2").arg(AppContext::gamesText(e->parsed).toHtmlEscaped(), e->originalName.toHtmlEscaped());
        details_->setText(text);
    }
    details_->setVisible(e != nullptr);

    // The button shows whether the picked game, language and event are the one being offered.
    const bool isActive = e && app_->library.armedSha1(code) == sha1;
    activate_->setEnabled(e != nullptr);
    activate_->setChecked(isActive);
    activate_->setText(isActive ? tr("✓ Active — click to stop") : tr("Activate event"));

    const auto armed = app_->library.armed();
    stop_->setVisible(!armed.isEmpty());
    if (armed.isEmpty())
    {
        active_->setText(tr("<b>No event is active.</b> A DS that connects now receives nothing."));
    }
    else
    {
        QStringList lines;
        for (auto it = armed.begin(); it != armed.end(); ++it)
        {
            const auto *a = app_->library.find(it.value());
            lines << tr("<b>Active:</b> %1 → <b>%2</b> (%3)")
                         .arg(a ? a->title().toHtmlEscaped() : it.value().left(12), AppContext::codeName(it.key()).toHtmlEscaped(), it.key());
        }
        active_->setText(lines.join(QStringLiteral("<br>")) + tr("<br>Any other game or language receives nothing."));
    }
}

void ChoosePage::toggleActive()
{
    const QString code = currentCode();
    const QString sha1 = currentEvent();
    if (!sha1.isEmpty() && app_->library.armedSha1(code) == sha1)
    {
        app_->library.deactivateAll();
    }
    else if (!sha1.isEmpty())
    {
        const QString err = app_->library.activate(code, sha1);
        imported_->setText(err.toHtmlEscaped());
        imported_->setVisible(!err.isEmpty());
    }
    emit app_->changed();
}

void ChoosePage::importPaths(const QStringList &paths)
{
    const QString html = EventsPage::importSummary(app_->library.importPaths(paths));
    imported_->setText(html);
    imported_->setVisible(!html.isEmpty());
    emit app_->changed();
}

void ChoosePage::refresh()
{
    fillEvents();
}
