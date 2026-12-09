/*
 * This file is part of PokeGiftPlus.
 * Step 5: one card per DS session, newest first: dns → conntest → login → svcloc → count → list → download with
 * ✓/✗, the failing step highlighted with a plain hint, and a Copy button for a one-line summary.
 */

#ifndef FORM_LIVEPAGE_HPP
#define FORM_LIVEPAGE_HPP

#include "Diagnosis.hpp"
#include <PokePlusUi/Widgets.hpp>
#include <QWidget>

class AppContext;
class QLabel;
class QVBoxLayout;

class SessionCard : public PokePlus::Card
{
    Q_OBJECT
public:
    SessionCard(const Net::Session &session, QWidget *parent = nullptr);

signals:
    void action(Diagnosis::Action action, const QString &code);
};

class LivePage : public QWidget
{
    Q_OBJECT
public:
    explicit LivePage(AppContext *app, QWidget *parent = nullptr);
    void refresh();

signals:
    void action(Diagnosis::Action action, const QString &code);

private:
    AppContext *app_;
    PokePlus::Card *waitingCard_;
    QLabel *waiting_;
    QVBoxLayout *cards_;
};

#endif
