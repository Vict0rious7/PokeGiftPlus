/*
 * This file is part of PokeGiftPlus.
 * Replays the 10 DS sessions the emulator harness recorded (Test/Fixtures/sessions, from NDS-mystery-gift branch
 * v2-harness: every game received its gift and kept it) through the app and compares the answers.
 */

#ifndef REPLAYTEST_HPP
#define REPLAYTEST_HPP

#include <QObject>

class ReplayTest : public QObject
{
    Q_OBJECT
private slots:
    void sessions_data();
    void sessions();
};

#endif
