/*
 * This file is part of PokeGiftPlus.
 * Step 4: the IP to type as DNS on the DS, the Wi-Fi it needs, where the settings are, how to get to Mystery Gift,
 * and the server switch with each service's state.
 */

#ifndef FORM_CONNECTPAGE_HPP
#define FORM_CONNECTPAGE_HPP

#include <QWidget>

class AppContext;
class QLabel;
class QPushButton;
class QVBoxLayout;

class ConnectPage : public QWidget
{
    Q_OBJECT
public:
    explicit ConnectPage(AppContext *app, QWidget *parent = nullptr);
    void refresh();
    // Scrolls to and focuses the Friend Codes box (Gen 5 error 60000).
    void showFriendCodes();

signals:
    void openSettings();

private:
    AppContext *app_;
    QLabel *ip_;
    QLabel *dsForm_;
    QLabel *ipSource_;
    QPushButton *toggle_;
    QVBoxLayout *services_;
    QWidget *servicesBox_;
    QWidget *friendCodes_;
    QList<class QLineEdit *> codeEdits_;
    QList<QLabel *> codeStates_;
};

#endif
