/*
 * This file is part of PokeGiftPlus.
 * Settings on the Poke*Plus skeleton (PokePlusUi): Theme first; network interface, Wii certificate, start server on
 * launch; Open data folder last.
 */

#ifndef FORM_SETTINGSDIALOG_HPP
#define FORM_SETTINGSDIALOG_HPP

#include <PokePlusUi/SettingsDialog.hpp>

class AppContext;
class QCheckBox;
class QComboBox;

class SettingsDialog : public PokePlus::SettingsDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(AppContext *app, QWidget *parent = nullptr);
    void accept() override;

private:
    AppContext *app_;
    QComboBox *interface_;
    QCheckBox *startOnLaunch_;
};

#endif
