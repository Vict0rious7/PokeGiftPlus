/*
 * This file is part of PokeGiftPlus.
 * Step 3: pick the game and language, then a compatible event. One event per full game code.
 */

#ifndef FORM_CHOOSEPAGE_HPP
#define FORM_CHOOSEPAGE_HPP

#include <QWidget>

class AppContext;
class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTreeWidget;

class ChoosePage : public QWidget
{
    Q_OBJECT
public:
    explicit ChoosePage(AppContext *app, QWidget *parent = nullptr);
    void refresh();
    // Preselects a code (from a Live hint).
    void selectCode(const QString &code);
    QString currentCode() const;

private:
    void fillLanguages();
    void fillEvents();
    void updatePreview();
    void apply();

    AppContext *app_;
    QComboBox *game_;
    QComboBox *language_;
    QLabel *code_;
    QListWidget *events_;
    QLabel *preview_;
    QCheckBox *allLanguages_;
    QPushButton *apply_;
    QLabel *message_;
    QTreeWidget *chosen_;
};

#endif
