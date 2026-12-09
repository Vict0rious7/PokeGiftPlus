/*
 * This file is part of PokeGiftPlus.
 */

#include "SettingsDialog.hpp"
#include "AppContext.hpp"
#include "CertificatePage.hpp"
#include "Widgets.hpp"
#include <Core/Net/BindError.hpp>
#include <Core/Net/Interfaces.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(AppContext *app, QWidget *parent) : QDialog(parent), app_(app)
{
    setWindowTitle(tr("Settings"));
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    theme_ = new QComboBox;
    theme_->addItem(tr("Automatic"), QStringLiteral("auto"));
    theme_->addItem(tr("Dark"), QStringLiteral("dark"));
    theme_->addItem(tr("Light"), QStringLiteral("light"));
    theme_->setCurrentIndex(std::max(0, theme_->findData(app->theme())));
    form->addRow(tr("Theme"), theme_);

    interface_ = new QComboBox;
    interface_->addItem(tr("Automatic (%1)").arg(Net::defaultIp().isEmpty() ? tr("no network") : Net::defaultIp()), QString());
    for (const auto &i : Net::interfaces())
        interface_->addItem(QStringLiteral("%1 — %2").arg(i.ip, i.label), i.ip);
    const int current = interface_->findData(app->interfaceIp());
    interface_->setCurrentIndex(std::max(0, current));
    form->addRow(tr("Network"), interface_);
    form->addRow(QString(), Ui::note(tr("The address the DS uses as DNS. Change it only if this computer is on several networks.")));
    if (Net::listensOnAnyFirst())
        form->addRow(QString(), Ui::note(tr("On a Mac the services listen on every network of this computer (0.0.0.0): macOS lets apps "
                                            "open ports below 1024 only there. The DS is still told the address above.")));

    auto *certRow = new QHBoxLayout;
    auto *certState = new QLabel(app->certificates.hasServerCreds() ? tr("installed, valid until %1").arg(app->certificates.notAfter())
                                                                    : tr("missing"));
    auto *cert = new QPushButton(tr("Change…"));
    connect(cert, &QPushButton::clicked, this, [this, certState] {
        openCertificateDialog(app_, this);
        certState->setText(app_->certificates.hasServerCreds() ? tr("installed, valid until %1").arg(app_->certificates.notAfter())
                                                               : tr("missing"));
    });
    certRow->addWidget(certState, 1);
    certRow->addWidget(cert);
    form->addRow(tr("Wii certificate"), certRow);

    startOnLaunch_ = new QCheckBox(tr("Start the server when the app opens"));
    startOnLaunch_->setChecked(app->startOnLaunch());
    form->addRow(QString(), startOnLaunch_);

    auto *open = new QPushButton(tr("Open data folder"));
    connect(open, &QPushButton::clicked, this, [app] { QDesktopServices::openUrl(QUrl::fromLocalFile(app->library.dataDir())); });
    form->addRow(tr("Data"), open);
    form->addRow(QString(), Ui::note(QDir::toNativeSeparators(app->library.dataDir())));
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    layout->addWidget(buttons);
}

void SettingsDialog::accept()
{
    const QString oldIp = app_->serverIp();
    app_->setSetting("theme", theme_->currentData().toString());
    app_->setSetting("interface_ip", interface_->currentData().toString());
    app_->setSetting("start_on_launch", startOnLaunch_->isChecked());
    Ui::applyTheme(app_->theme());
    if (app_->server->isRunning() && app_->serverIp() != oldIp)
        app_->startServer();
    emit app_->changed();
    QDialog::accept();
}
