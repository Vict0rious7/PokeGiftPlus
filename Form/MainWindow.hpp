/*
 * This file is part of PokeGiftPlus.
 * One window in the Poke*Plus frame (PokePlusUi): header row, tabs, status bar with "Settings…". Until a Wii
 * certificate is installed it shows only the certificate screen (first launch); then three tabs: Gifts (import +
 * choose), DS setup, Live (shown by itself when a DS connects). When something blocks the DS and its place is another
 * tab, a card at the top of the page says so; the status bar says where each part stands. Settings (theme, network,
 * certificate, data folder) is a dialog from the status bar button or ⌘,.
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
class QTimer;

namespace PokePlus
{
    class Card;
    class Frame;
}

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

    // The PokeGuidePlus page every "Guide ↗" opens (listed in the site's src/app-links.txt).
    static const char *const guideUrl;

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
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    // A tab's page under the frame's header, with the next-step card above it.
    QWidget *withStepCard(QWidget *page);
    void refresh();
    void scheduleRefresh();

    AppContext *app_;
    QStackedWidget *root_; // 0: certificate screen, 1: the tabs
    PokePlus::Frame *welcome_;
    PokePlus::Frame *frame_;
    QList<PokePlus::Card *> stepCards_; // one per tab
    QList<QLabel *> stepTexts_;
    QList<QPushButton *> stepActions_;
    CertificatePage *certificate_;
    ChoosePage *gifts_;
    ConnectPage *setup_;
    LivePage *live_;
    QTimer *refreshTimer_;
    int stepTarget_ = -1; // the tab that fixes the most blocking problem, -1 when nothing blocks
    int lastSessionId_ = 0; // the newest DS session seen: a newer one brings the Live tab forward
};

#endif
