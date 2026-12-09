/*
 * This file is part of PokeGiftPlus.
 * The event library (a dialog from the Gifts tab): every imported event with title, gen, games, language, content,
 * card id, file; filters and delete. Importing happens on the Gifts tab (or a drop anywhere in the window).
 */

#ifndef FORM_EVENTSPAGE_HPP
#define FORM_EVENTSPAGE_HPP

#include <QWidget>

#include <Core/Event/Library.hpp>

class AppContext;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

class EventsPage : public QWidget
{
    Q_OBJECT
public:
    explicit EventsPage(AppContext *app, QWidget *parent = nullptr);
    void refresh();
    // What an import did, for a message: added, languages found, skipped with reasons.
    static QString importSummary(const Event::ImportResult &r);

private:
    void removeSelected();

    AppContext *app_;
    QComboBox *game_;
    QLineEdit *search_;
    QStackedWidget *listState_;
    QTreeWidget *list_;
    QLabel *noMatch_;
    QPushButton *delete_;
};

#endif
