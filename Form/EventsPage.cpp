/*
 * This file is part of PokeGiftPlus.
 */

#include "EventsPage.hpp"
#include "AppContext.hpp"
#include <Core/Event/GameCodes.hpp>
#include <PokePlusUi/PokePlusUi.hpp>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

EventsPage::EventsPage(AppContext *app, QWidget *parent) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    PokePlus::addHeader(layout, tr("Event library"), tr("Every event you imported. The active one is in bold."));

    auto *filters = new QHBoxLayout;
    game_ = new QComboBox;
    game_->addItem(tr("All games"), QString());
    for (const auto &g : Event::games())
        game_->addItem(QString::fromStdString(g.name), QString::fromStdString(g.name));
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Search by title or file name"));
    search_->setClearButtonEnabled(true);
    filters->addWidget(new QLabel(tr("Filter the list:")));
    filters->addWidget(game_);
    filters->addWidget(search_, 1);
    layout->addLayout(filters);
    connect(game_, &QComboBox::currentIndexChanged, this, &EventsPage::refresh);
    connect(search_, &QLineEdit::textChanged, this, &EventsPage::refresh);

    listState_ = new QStackedWidget;
    auto *empty = PokePlus::paragraph(tr("<b>Your library is empty.</b> Import event files to offer them to your games."));
    empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    listState_->addWidget(empty);
    auto *listPage = new QWidget;
    auto *lp = new QVBoxLayout(listPage);
    lp->setContentsMargins(0, 0, 0, 0);
    list_ = new QTreeWidget;
    list_->setRootIsDecorated(false);
    list_->setAlternatingRowColors(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setHeaderLabels({ tr("Title"), tr("Gen"), tr("Games"), tr("Language"), tr("Content"), tr("Card"), tr("File"), tr("Added") });
    list_->header()->setSectionResizeMode(QHeaderView::Interactive);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c : { 1, 3, 5, 7 })
        list_->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    list_->setColumnWidth(2, 190);
    list_->setColumnWidth(4, 170);
    list_->setColumnWidth(6, 130);
    list_->header()->setMinimumSectionSize(40);
    list_->setSortingEnabled(true);
    lp->addWidget(list_);
    noMatch_ = PokePlus::paragraph(tr("No event matches this filter."));
    lp->addWidget(noMatch_);
    listState_->addWidget(listPage);
    layout->addWidget(listState_, 1);

    auto *bottom = new QHBoxLayout;
    delete_ = new QPushButton(tr("Delete…"));
    delete_->setEnabled(false);
    connect(delete_, &QPushButton::clicked, this, &EventsPage::removeSelected);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] { delete_->setEnabled(!list_->selectedItems().isEmpty()); });
    bottom->addStretch();
    bottom->addWidget(delete_);
    layout->addLayout(bottom);
    refresh();
}

void EventsPage::refresh()
{
    const auto &events = app_->library.events();
    listState_->setCurrentIndex(events.isEmpty() ? 0 : 1);
    const QString game = game_->currentData().toString();
    const QString needle = search_->text().trimmed();
    list_->setSortingEnabled(false);
    list_->clear();
    for (const auto &e : events)
    {
        if (!game.isEmpty() && std::find(e.parsed.games.begin(), e.parsed.games.end(), game.toStdString()) == e.parsed.games.end())
            continue;
        if (!needle.isEmpty() && !e.title().contains(needle, Qt::CaseInsensitive) && !e.originalName.contains(needle, Qt::CaseInsensitive))
            continue;
        auto *item = new QTreeWidgetItem(list_);
        item->setText(0, e.title());
        item->setText(1, QString::number(e.parsed.gen));
        item->setText(2, AppContext::gamesText(e.parsed));
        const QStringList langs = e.languages();
        item->setText(3, langs.isEmpty() ? QStringLiteral("?") : langs.join(", "));
        item->setToolTip(3,
                         langs.isEmpty() ? tr("Not known: Gen 4 files don't say. Import them from their game-code folder (DLS1-Files: "
                                              "ADAD = German Diamond…) and the app reads it from the folder name.")
                                         : QString());
        item->setText(4, AppContext::contentText(e.parsed));
        item->setText(5, e.parsed.cardId ? QString::number(*e.parsed.cardId) : QString());
        item->setText(6, e.originalName);
        item->setText(7, e.added.toLocalTime().toString(QStringLiteral("yyyy-MM-dd")));
        item->setData(0, Qt::UserRole, e.sha1);
        const QStringList armed = app_->library.codesArmedWith(e.sha1);
        item->setToolTip(0, armed.isEmpty() ? e.title() : tr("%1\nActive for %2").arg(e.title(), armed.join(", ")));
        if (!armed.isEmpty())
        {
            QFont f = item->font(0);
            f.setBold(true);
            item->setFont(0, f);
        }
    }
    list_->setSortingEnabled(true);
    noMatch_->setVisible(list_->topLevelItemCount() == 0 && !events.isEmpty());
    delete_->setEnabled(!list_->selectedItems().isEmpty());
}

QString EventsPage::importSummary(const Event::ImportResult &r)
{
    QString html;
    if (r.hinted > 0)
    {
        html += tr("<b>Language found for %n event(s)</b> already in your library (from their folder's game code).<br>", nullptr, r.hinted);
    }
    if (r.added.isEmpty() && r.hinted == 0 && !r.skipped.isEmpty())
    {
        html += tr("<b>Nothing was added.</b>");
    }
    else if (!r.added.isEmpty())
    {
        QStringList titles;
        for (const auto &e : r.added.mid(0, 12))
            titles << e.title().toHtmlEscaped();
        if (r.added.size() > 12)
            titles << tr("…");
        html += tr("<b>Added %n event(s):</b> %1", nullptr, int(r.added.size())).arg(titles.join(", "));
    }
    if (!r.skipped.isEmpty())
    {
        html += tr("<br><b>Skipped %n file(s):</b>", nullptr, int(r.skipped.size()));
        int shown = 0;
        for (const auto &s : r.skipped)
        {
            if (++shown > 6)
            {
                html += tr("<br>… and %n more", nullptr, int(r.skipped.size()) - 6);
                break;
            }
            html += QStringLiteral("<br>%1 — %2").arg(s.first.toHtmlEscaped(), s.second.toHtmlEscaped());
        }
    }
    return html;
}

void EventsPage::removeSelected()
{
    const auto items = list_->selectedItems();
    if (items.isEmpty())
        return;
    QString question;
    QStringList armed;
    for (auto *item : items)
        armed += app_->library.codesArmedWith(item->data(0, Qt::UserRole).toString());
    if (items.size() == 1)
    {
        question = tr("Delete <b>%1</b>?").arg(items[0]->text(0).toHtmlEscaped());
    }
    else
    {
        question = tr("Delete %n events?", nullptr, int(items.size()));
    }
    if (!armed.isEmpty())
    {
        question += tr(" It is the active event (%1): nothing will be offered until you activate another one.", nullptr, int(armed.size()))
                        .arg(armed.join(", "));
    }
    if (QMessageBox::question(this, tr("Delete events"), question) != QMessageBox::Yes)
        return;
    for (auto *item : items)
        app_->library.remove(item->data(0, Qt::UserRole).toString());
    refresh();
    emit app_->changed();
}
