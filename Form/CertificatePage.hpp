/*
 * This file is part of PokeGiftPlus.
 * Step 1: the user's own Wii certificate (WII_NWC_1_CERT.p12, or NWC.crt + NWC.key).
 */

#ifndef FORM_CERTIFICATEPAGE_HPP
#define FORM_CERTIFICATEPAGE_HPP

#include <QWidget>

class AppContext;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

class CertificatePage : public QWidget
{
    Q_OBJECT
public:
    // header: its own title, for the dialog (the first-launch screen has the window's header row).
    explicit CertificatePage(AppContext *app, QWidget *parent = nullptr, bool header = true);
    void refresh();
    // Imports a .p12/.pfx, or a .crt + .key pair (dropped together).
    void importFiles(const QStringList &paths);

private:
    void install(const QString &p12Path);
    void showError(const QString &error);

    AppContext *app_;
    QStackedWidget *state_;
    QLabel *installed_;
    QLabel *error_;
    QLabel *noTls_ = nullptr;
    QLineEdit *password_;
    QLabel *chosen_;
    QPushButton *install_;
    QString p12Path_;
};

// The certificate page in a dialog (Settings, a Live card's "Certificate" button, a .p12 dropped later on); files are
// imported straight away.
void openCertificateDialog(AppContext *app, QWidget *parent, const QStringList &files = {});

#endif
