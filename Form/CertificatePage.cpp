/*
 * This file is part of PokeGiftPlus.
 */

#include "CertificatePage.hpp"
#include "AppContext.hpp"
#include <PokePlusUi/PokePlusUi.hpp>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace
{
    // The two write-ups the author followed for v1 (2026-12-08): flewkey's explains the exploit and where the
    // Wii certificate comes from; KaeruTeam's repository has the tools.
    const char *const writeupUrl = "https://flewkey.com/blog/2020-07-12-nds-constraint.html";
    const char *const toolsUrl = "https://github.com/KaeruTeam/nds-constraint";
}

CertificatePage::CertificatePage(AppContext *app, QWidget *parent, bool header) : QWidget(parent), app_(app)
{
    auto *layout = new QVBoxLayout(this);
    if (header)
        PokePlus::addHeader(layout, tr("Your Wii certificate"));
    layout->addWidget(
        PokePlus::paragraph(tr("A DS only connects to a server whose certificate is signed by Nintendo. Every Wii holds such a certificate "
                               "(<code>WII_NWC_1_CERT.p12</code>). This app uses yours to sign its own server certificate, so your DS "
                               "accepts this computer as Nintendo's server.")));
    layout->addWidget(PokePlus::paragraph(tr("We can't give you this file: you extract it from your own Wii. It stays on this computer; "
                                             "the app never uploads, shares or publishes it.")));
    layout->addWidget(
        PokePlus::link(QString::fromLatin1(writeupUrl), tr("How it works and where the certificate comes from (flewkey's write-up)")));
    layout->addWidget(PokePlus::link(QString::fromLatin1(toolsUrl), tr("Tools and notes: nds-constraint (KaeruTeam)")));

    if (!Net::Certificates::tlsAvailable())
    {
        noTls_ = PokePlus::paragraph(tr("<b>This build has no TLS support</b> (Core/Tls is missing): certificates can't be "
                                        "installed and the DS can't log in. Everything else works for testing."));
        layout->addWidget(noTls_);
    }
    layout->addWidget(PokePlus::line());

    state_ = new QStackedWidget;
    state_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum); // its page's height, not the window's
    // Page 0: not installed
    auto *none = new QWidget;
    auto *nl = new QVBoxLayout(none);
    nl->setContentsMargins(0, 0, 0, 0);
    auto *drop = new PokePlus::DropZone(tr("Drop <b>WII_NWC_1_CERT.p12</b> here (or NWC.crt and NWC.key together)"));
    connect(drop, &PokePlus::DropZone::dropped, this, &CertificatePage::importFiles);
    nl->addWidget(drop);
    auto *row = new QHBoxLayout;
    auto *choose = new QPushButton(tr("Choose .p12 file…"));
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Wii certificate"), {}, tr("Certificate (*.p12 *.pfx)"));
        if (!f.isEmpty())
            importFiles({ f });
    });
    row->addWidget(choose);
    auto *pem = new QPushButton(tr("Choose NWC.crt + NWC.key…"));
    connect(pem, &QPushButton::clicked, this, [this] {
        const QStringList f = QFileDialog::getOpenFileNames(this, tr("NWC.crt and NWC.key"), {}, tr("PEM files (*.crt *.key *.pem)"));
        if (!f.isEmpty())
            importFiles(f);
    });
    row->addWidget(pem);
    row->addStretch();
    nl->addLayout(row);
    auto *form = new QFormLayout;
    chosen_ = new QLabel(tr("No file chosen"));
    form->addRow(tr("File"), chosen_);
    password_ = new QLineEdit;
    password_->setEchoMode(QLineEdit::Password);
    password_->setPlaceholderText(tr("leave empty for the usual one, alpine"));
    form->addRow(tr("Password"), password_);
    nl->addLayout(form);
    install_ = new PokePlus::PrimaryButton(tr("Install"));
    install_->setEnabled(false);
    connect(install_, &QPushButton::clicked, this, [this] { install(p12Path_); });
    connect(password_, &QLineEdit::returnPressed, install_, &QPushButton::click);
    auto *ir = new QHBoxLayout;
    ir->addWidget(install_);
    ir->addStretch();
    nl->addLayout(ir);
    nl->addStretch();
    state_->addWidget(none);

    // Page 1: installed
    auto *done = new QWidget;
    auto *dl = new QVBoxLayout(done);
    dl->setContentsMargins(0, 0, 0, 0);
    installed_ = PokePlus::paragraph({});
    dl->addWidget(installed_);
    auto *buttons = new QHBoxLayout;
    auto *replace = new QPushButton(tr("Replace…"));
    connect(replace, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Wii certificate"), {}, tr("Certificate (*.p12 *.pfx)"));
        if (!f.isEmpty())
            importFiles({ f });
    });
    auto *remove = new QPushButton(tr("Remove"));
    connect(remove, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Remove the certificate?"),
                                  tr("The DS won't be able to log in until you install a certificate again."))
            == QMessageBox::Yes)
        {
            app_->certificates.remove();
            emit app_->changed();
        }
    });
    buttons->addWidget(replace);
    buttons->addWidget(remove);
    buttons->addStretch();
    dl->addLayout(buttons);
    dl->addStretch();
    state_->addWidget(done);
    layout->addWidget(state_);

    error_ = PokePlus::paragraph({});
    error_->hide();
    layout->addWidget(error_);
    layout->addStretch();
    refresh();
}

void CertificatePage::refresh()
{
    error_->setStyleSheet(QStringLiteral("color: %1;").arg(PokePlus::failColor().name()));
    if (noTls_)
        noTls_->setStyleSheet(QStringLiteral("color: %1;").arg(PokePlus::warnColor().name()));
    auto &c = app_->certificates;
    state_->setCurrentIndex(c.hasWiiCert() ? 1 : 0);
    if (c.hasWiiCert())
    {
        QString text
            = tr("<b>Certificate installed.</b> Valid until %1.<br>%2").arg(c.notAfter().toHtmlEscaped(), c.subject().toHtmlEscaped());
        if (!c.hasServerCreds())
        {
            text += tr("<br><b>The server certificate couldn't be made:</b> %1. Install the .p12 again or check the password.")
                        .arg(c.serverProblem().toHtmlEscaped());
        }
        installed_->setText(text);
    }
}

void CertificatePage::showError(const QString &error)
{
    error_->setText(error.isEmpty() ? QString() : error.left(1).toUpper() + error.mid(1) + (error.endsWith('.') ? "" : "."));
    error_->setVisible(!error.isEmpty());
}

void CertificatePage::importFiles(const QStringList &paths)
{
    showError({});
    QString crt, key, p12;
    for (const QString &p : paths)
    {
        const QString ext = QFileInfo(p).suffix().toLower();
        if (ext == "p12" || ext == "pfx")
            p12 = p;
        else if (ext == "crt" || ext == "cer")
            crt = p;
        else if (ext == "key")
            key = p;
        else if (ext == "pem")
            (crt.isEmpty() ? crt : key) = p;
    }
    if (!p12.isEmpty())
    {
        p12Path_ = p12;
        chosen_->setText(QFileInfo(p12).fileName());
        install_->setEnabled(true);
        install(p12);
        return;
    }
    if (!crt.isEmpty() && !key.isEmpty())
    {
        QFile a(crt), b(key);
        if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly))
        {
            showError(tr("can't read the files"));
            return;
        }
        const QString err = app_->certificates.importPem(a.readAll(), b.readAll());
        showError(err);
        emit app_->changed();
        return;
    }
    showError(tr("Drop the .p12 file, or both NWC.crt and NWC.key."));
}

void CertificatePage::install(const QString &p12Path)
{
    QFile f(p12Path);
    if (!f.open(QIODevice::ReadOnly))
    {
        showError(tr("can't read %1").arg(QFileInfo(p12Path).fileName()));
        return;
    }
    const QString err = app_->certificates.importP12(f.readAll(), password_->text());
    showError(err);
    if (app_->certificates.hasWiiCert())
    {
        password_->clear();
        // Restart the server so HTTPS uses the new certificate.
        if (app_->server->isRunning())
            app_->startServer();
    }
    emit app_->changed();
}

void openCertificateDialog(AppContext *app, QWidget *parent, const QStringList &files)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Certificate"));
    dialog.resize(720, 520);
    auto *layout = new QVBoxLayout(&dialog);
    auto *page = new CertificatePage(app);
    layout->addWidget(page, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    QObject::connect(app, &AppContext::changed, page, &CertificatePage::refresh);
    if (!files.isEmpty())
        page->importFiles(files);
    dialog.exec();
}
