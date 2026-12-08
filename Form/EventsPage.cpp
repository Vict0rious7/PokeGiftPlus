/*
 * This file is part of PokeGiftPlus.
 */

#include "EventsPage.hpp"
#include "AppContext.hpp"
#include "Widgets.hpp"
#include <Core/Event/GameCodes.hpp>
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

namespace
{
    QString sourcesHtml()
    {
        return QObject::tr("Where to find events: <a href=\"https://github.com/InternalLoss/DLS1-Files\">InternalLoss/DLS1-Files</a> "
                           "(<code>.myg</code> and Gen 5 <code>.bin</code>, one folder per game code) and the "
                           "<a href=\"https://github.com/projectpokemon/EventsGallery\">Project Pokémon Events Gallery</a> "
                           "(<code>Released/Gen 4</code>: <code>.wc4</code> / <code>.pcd</code>; Gen 5: <code>.pgf</code>). "
                           "This app never downloads anything for you: download the files yourself, then import them here.");
    }
}

EventsPage::EventsPage(AppContext *app, QWidget *parent) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    Ui::addHeader(layout, tr("Events"), tr("Import the Mystery Gift files you want to offer. Accepted: <code>.myg .pcd .wc4 .pgf .wc5 "
                                           ".bin .wc5full</code> and <code>.zip</code> packs or whole folders."));
    layout->addWidget(Ui::small(sourcesHtml()));

    auto *drop = new Ui::DropZone(tr("Drop event files, a folder or a .zip here"));
    connect(drop, &Ui::DropZone::dropped, this, &EventsPage::importPaths);
    layout->addWidget(drop);
    auto *row = new QHBoxLayout;
    auto *files = new QPushButton(tr("Add files…"));
    connect(files, &QPushButton::clicked, this, [this] {
        const QStringList f = QFileDialog::getOpenFileNames(this, tr("Event files"), {},
                                                            tr("Event files (*.myg *.pcd *.wc4 *.pgf *.wc5 *.bin *.wc5full *.zip)"));
        if (!f.isEmpty())
            importPaths(f);
    });
    auto *folder = new QPushButton(tr("Add a folder…"));
    connect(folder, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Folder of event files"));
        if (!d.isEmpty())
            importPaths({ d });
    });
    row->addWidget(files);
    row->addWidget(folder);
    row->addStretch();
    layout->addLayout(row);

    result_ = Ui::paragraph({});
    result_->hide();
    layout->addWidget(result_);

    auto *filters = new QHBoxLayout;
    game_ = new QComboBox;
    game_->addItem(tr("All games"), QString());
    for (const auto &g : Event::games())
        game_->addItem(QString::fromStdString(g.name), QString::fromStdString(g.name));
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Search title or file name"));
    search_->setClearButtonEnabled(true);
    filters->addWidget(game_);
    filters->addWidget(search_, 1);
    layout->addLayout(filters);
    connect(game_, &QComboBox::currentIndexChanged, this, &EventsPage::refresh);
    connect(search_, &QLineEdit::textChanged, this, &EventsPage::refresh);

    listState_ = new QStackedWidget;
    auto *empty = Ui::paragraph(tr("<b>Your library is empty.</b> Import event files to offer them to your games."));
    empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    listState_->addWidget(empty);
    auto *listPage = new QWidget;
    auto *lp = new QVBoxLayout(listPage);
    lp->setContentsMargins(0, 0, 0, 0);
    list_ = new QTreeWidget;
    list_->setRootIsDecorated(false);
    list_->setAlternatingRowColors(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setHeaderLabels({ tr("Title"), tr("Gen"), tr("Games"), tr("Content"), tr("Card"), tr("File"), tr("Added") });
    list_->header()->setSectionResizeMode(QHeaderView::Interactive);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c : { 1, 4, 6 })
        list_->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    list_->setColumnWidth(2, 190);
    list_->setColumnWidth(3, 170);
    list_->setColumnWidth(5, 130);
    list_->header()->setMinimumSectionSize(40);
    list_->setSortingEnabled(true);
    lp->addWidget(list_);
    noMatch_ = Ui::paragraph(tr("No event matches this filter."));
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
        item->setText(3, AppContext::contentText(e.parsed));
        item->setText(4, e.parsed.cardId ? QString::number(*e.parsed.cardId) : QString());
        item->setText(5, e.originalName);
        item->setText(6, e.added.toLocalTime().toString(QStringLiteral("yyyy-MM-dd")));
        item->setData(0, Qt::UserRole, e.sha1);
        const QStringList armed = app_->library.codesArmedWith(e.sha1);
        item->setToolTip(0, armed.isEmpty() ? e.title() : tr("%1\nChosen for %2").arg(e.title(), armed.join(", ")));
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

void EventsPage::importPaths(const QStringList &paths)
{
    const Event::ImportResult r = app_->library.importPaths(paths);
    QString html;
    if (r.added.isEmpty() && !r.skipped.isEmpty())
    {
        html += tr("<b>Nothing was added.</b>");
    }
    else if (!r.added.isEmpty())
    {
        QStringList titles;
        for (const auto &e : r.added)
            titles << e.title().toHtmlEscaped();
        html += tr("<b>Added %n event(s):</b> %1", nullptr, int(r.added.size())).arg(titles.join(", "));
    }
    if (!r.skipped.isEmpty())
    {
        html += tr("<br><b>Skipped %n file(s):</b>", nullptr, int(r.skipped.size()));
        int shown = 0;
        for (const auto &s : r.skipped)
        {
            if (++shown > 12)
            {
                html += tr("<br>… and %n more", nullptr, int(r.skipped.size()) - 12);
                break;
            }
            html += QStringLiteral("<br>%1 — %2").arg(s.first.toHtmlEscaped(), s.second.toHtmlEscaped());
        }
    }
    result_->setText(html);
    result_->setVisible(!html.isEmpty());
    refresh();
    emit app_->changed();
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
        question += tr(" It is offered to %n game version(s) (%1); they will offer nothing until you choose another event.", nullptr,
                       int(armed.size()))
                        .arg(armed.join(", "));
    }
    if (QMessageBox::question(this, tr("Delete events"), question) != QMessageBox::Yes)
        return;
    for (auto *item : items)
        app_->library.remove(item->data(0, Qt::UserRole).toString());
    refresh();
    emit app_->changed();
}
