/*
 * This file is part of PokeGiftPlus.
 * Step 2: the event library. Drop files, folders or .zip; list with title, gen, games, content, card id.
 */

#ifndef FORM_EVENTSPAGE_HPP
#define FORM_EVENTSPAGE_HPP

#include <QWidget>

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
    void importPaths(const QStringList &paths);

private:
    void removeSelected();

    AppContext *app_;
    QLabel *result_;
    QComboBox *game_;
    QLineEdit *search_;
    QStackedWidget *listState_;
    QTreeWidget *list_;
    QLabel *noMatch_;
    QPushButton *delete_;
};

#endif
