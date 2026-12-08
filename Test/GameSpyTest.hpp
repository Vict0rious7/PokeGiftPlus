/*
 * This file is part of PokeGiftPlus.
 * GameSpy for Gen 5: messages, login proof, availability answer, Friend Codes, profile ids, a whole GPCM dance
 * (as the harness saw it), and the servers on real sockets after a NAS login.
 */

#ifndef GAMESPYTEST_HPP
#define GAMESPYTEST_HPP

#include <QObject>

class GameSpyTest : public QObject
{
    Q_OBJECT
private slots:
    void md5();
    void messagesAndHash();
    void friendCodes();
    void gpcmDance();
    void profilesStore();
    void onSockets();
    void profileRefused();
};

#endif
