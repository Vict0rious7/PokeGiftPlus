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
    explicit CertificatePage(AppContext *app, QWidget *parent = nullptr);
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

#endif
