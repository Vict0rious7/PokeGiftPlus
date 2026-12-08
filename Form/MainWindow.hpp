/*
 * This file is part of PokeGiftPlus.
 * One window, five steps down the left, each with a ✓ when done: Certificate, Events, Choose, Connect your DS, Live.
 * A banner on top says the most blocking thing to do next.
 */

#ifndef FORM_MAINWINDOW_HPP
#define FORM_MAINWINDOW_HPP

#include <QMainWindow>

class AppContext;
class CertificatePage;
class ChoosePage;
class ConnectPage;
class EventsPage;
class LivePage;
class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    enum Step
    {
        Certificate,
        Events,
        Choose,
        Connect,
        Live
    };

    explicit MainWindow(AppContext *app, QWidget *parent = nullptr);
    void showStep(int step);
    int currentStep() const;
    void openSettings();
    // Development aid: every step in light and dark, as PNGs in a folder.
    void saveScreenshots(const QString &folder);

protected:
    void changeEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void refresh();
    void scheduleRefresh();
    bool stepDone(int step) const;

    AppContext *app_;
    QListWidget *steps_;
    QStackedWidget *pages_;
    QLabel *bannerTitle_;
    QLabel *bannerBody_;
    QPushButton *bannerAction_;
    QLabel *status_;
    CertificatePage *certificate_;
    EventsPage *events_;
    ChoosePage *choose_;
    ConnectPage *connect_;
    LivePage *live_;
    QTimer *refreshTimer_;
    int bannerTarget_ = -1;
    bool restyling_ = false;
};

#endif
