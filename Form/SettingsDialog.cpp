/*
 * This file is part of PokeGiftPlus.
 */

#include "SettingsDialog.hpp"
#include "AppContext.hpp"
#include "CertificatePage.hpp"
#include <Core/Net/BindError.hpp>
#include <Core/Net/Interfaces.hpp>
#include <PokePlusUi/PokePlusUi.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

SettingsDialog::SettingsDialog(AppContext *app, QWidget *parent) :
    PokePlus::SettingsDialog(app->theme(), app->library.dataDir(), parent), app_(app)
{
    interface_ = new QComboBox;
    interface_->addItem(tr("Automatic (%1)").arg(Net::defaultIp().isEmpty() ? tr("no network") : Net::defaultIp()), QString());
    for (const auto &i : Net::interfaces())
        interface_->addItem(QStringLiteral("%1 — %2").arg(i.ip, i.label), i.ip);
    const int current = interface_->findData(app->interfaceIp());
    interface_->setCurrentIndex(std::max(0, current));
    if (Net::listensOnAnyFirst())
        interface_->setToolTip(tr("On a Mac the services listen on every network (0.0.0.0): macOS lets apps open ports below 1024 "
                                  "only there. The DS is still told this address."));
    addRow(tr("Network"), interface_);
    auto *note = PokePlus::note(tr("Change it only if this computer is on several networks."));
    note->setWordWrap(false);
    addRow(QString(), note);

    auto *certRow = new QWidget;
    auto *certLayout = new QHBoxLayout(certRow);
    certLayout->setContentsMargins(0, 0, 0, 0);
    auto *certState = new QLabel(app->certificates.hasServerCreds() ? tr("installed, valid until %1").arg(app->certificates.notAfter())
                                                                    : tr("missing"));
    auto *cert = new QPushButton(tr("Change…"));
    connect(cert, &QPushButton::clicked, this, [this, certState] {
        openCertificateDialog(app_, this);
        certState->setText(app_->certificates.hasServerCreds() ? tr("installed, valid until %1").arg(app_->certificates.notAfter())
                                                               : tr("missing"));
    });
    certLayout->addWidget(certState, 1);
    certLayout->addWidget(cert);
    addRow(tr("Wii certificate"), certRow);

    startOnLaunch_ = new QCheckBox(tr("Start the server when the app opens"));
    startOnLaunch_->setChecked(app->startOnLaunch());
    addRow(QString(), startOnLaunch_);
}

void SettingsDialog::accept()
{
    const QString oldIp = app_->serverIp();
    app_->setSetting("theme", theme());
    app_->setSetting("interface_ip", interface_->currentData().toString());
    app_->setSetting("start_on_launch", startOnLaunch_->isChecked());
    PokePlus::applyTheme(app_->theme());
    if (app_->server->isRunning() && app_->serverIp() != oldIp)
        app_->startServer();
    emit app_->changed();
    QDialog::accept();
}
