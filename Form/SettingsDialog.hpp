/*
 * This file is part of PokeGiftPlus.
 * Settings: theme (Auto/Dark/Light), network interface, start server on launch, open data folder.
 */

#ifndef FORM_SETTINGSDIALOG_HPP
#define FORM_SETTINGSDIALOG_HPP

#include <QDialog>

class AppContext;
class QCheckBox;
class QComboBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(AppContext *app, QWidget *parent = nullptr);
    void accept() override;

private:
    AppContext *app_;
    QComboBox *theme_;
    QComboBox *interface_;
    QCheckBox *startOnLaunch_;
};

#endif
