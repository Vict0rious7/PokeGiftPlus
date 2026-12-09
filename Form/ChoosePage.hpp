/*
 * This file is part of PokeGiftPlus.
 * The Gifts tab: import events, then pick a game, its language and one of the events meant for that language
 * (a dropdown), and press Activate event. One event is active at a time: the server offers it to that exact game
 * and language, every other game gets nothing (Victor, 2026-12-09). The full library (filters, delete) is a dialog.
 */

#ifndef FORM_CHOOSEPAGE_HPP
#define FORM_CHOOSEPAGE_HPP

#include <QWidget>

class AppContext;
class QComboBox;
class QLabel;
class QPushButton;

class ChoosePage : public QWidget
{
    Q_OBJECT
public:
    explicit ChoosePage(AppContext *app, QWidget *parent = nullptr);
    void refresh();
    // Files, folders and .zip packs; says what was added.
    void importPaths(const QStringList &paths);
    // Preselects a code (from a Live hint, or the active event).
    void selectCode(const QString &code);
    QString currentCode() const;
    // The event picked in the dropdown (sha1), empty if none.
    QString currentEvent() const;

signals:
    void openLibrary();

private:
    void fillLanguages();
    void fillEvents(bool force = false);
    void updateState();
    void toggleActive();

    AppContext *app_;
    QComboBox *game_;
    QComboBox *language_;
    QLabel *code_;
    QComboBox *event_;
    QLabel *details_;
    QLabel *unknown_;
    QPushButton *activate_;
    QLabel *active_;
    QPushButton *stop_;
    QPushButton *library_;
    QLabel *imported_;
    QString filledKey_; // what the event dropdown was last built from: rebuilt only when it changes
};

#endif
