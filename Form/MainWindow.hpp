/*
 * This file is part of PokeGiftPlus.
 * One window. Until a Wii certificate is installed it shows only the certificate screen (first launch); then three
 * tabs: Gifts (import + choose), DS setup, Live (shown by itself when a DS connects). A banner on top says the most
 * blocking thing to do next; the status bar says where each part stands. Settings (theme, network, certificate,
 * data folder) is a dialog from the button beside the tabs.
 */

#ifndef FORM_MAINWINDOW_HPP
#define FORM_MAINWINDOW_HPP

#include <QMainWindow>

class AppContext;
class CertificatePage;
class ChoosePage;
class ConnectPage;
class LivePage;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    enum Tab
    {
        Gifts,
        Setup,
        Live
    };

    explicit MainWindow(AppContext *app, QWidget *parent = nullptr);
    void showTab(int tab);
    int currentTab() const;
    // True while the first-launch certificate screen is shown instead of the tabs.
    bool certificateScreen() const;
    void openSettings();
    void openLibrary();
    // Development aid: every tab in light and dark, as PNGs in a folder.
    void saveScreenshots(const QString &folder);

protected:
    void changeEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void refresh();
    void scheduleRefresh();

    AppContext *app_;
    QStackedWidget *root_; // 0: certificate screen, 1: banner + tabs
    QTabWidget *tabs_;
    QLabel *bannerTitle_;
    QLabel *bannerBody_;
    QPushButton *bannerAction_;
    QLabel *status_;
    CertificatePage *certificate_;
    ChoosePage *gifts_;
    ConnectPage *setup_;
    LivePage *live_;
    QTimer *refreshTimer_;
    int bannerTarget_ = -1;
    int lastSessionId_ = 0; // the newest DS session seen: a newer one brings the Live tab forward
    bool restyling_ = false;
};

#endif
