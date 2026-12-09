/*
 * This file is part of PokeGiftPlus.
 * The DS setup tab: the IP to type as DNS on the DS with the server on one line (each service's state only when asked
 * or when one isn't running), Friend Codes (folded), then how-tos: the Wi-Fi it needs, the DS settings, Mystery Gift.
 */

#ifndef FORM_CONNECTPAGE_HPP
#define FORM_CONNECTPAGE_HPP

#include <QWidget>

class AppContext;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace PokePlus
{
    class Details;
}

class ConnectPage : public QWidget
{
    Q_OBJECT
public:
    explicit ConnectPage(AppContext *app, QWidget *parent = nullptr);
    void refresh();
    // Opens (and focuses) or closes the Friend Codes details (Gen 5 error 60000).
    void showFriendCodes(bool show = true);

signals:
    void openSettings();

private:
    AppContext *app_;
    QLabel *ip_;
    QLabel *dsForm_;
    QLabel *ipSource_;
    QPushButton *toggle_;
    PokePlus::Details *server_;
    QVBoxLayout *services_;
    PokePlus::Details *friendCodes_;
    PokePlus::Details *instructions_;
    QList<class QLineEdit *> codeEdits_;
    QList<QLabel *> codeStates_;
};

#endif
