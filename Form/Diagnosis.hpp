/*
 * This file is part of PokeGiftPlus.
 * What went wrong in a DS session, in plain words: which step to highlight and the hint under the timeline
 * (rules from the UX notes, NDS-mystery-gift docs/UX-NOTES.md section 4).
 */

#ifndef FORM_DIAGNOSIS_HPP
#define FORM_DIAGNOSIS_HPP

#include <Core/Net/Session.hpp>
#include <functional>

struct Diagnosis
{
    enum class Action
    {
        None,
        Network, // Connect your DS page
        Certificate, // Certificate page
        Choose, // Choose page, with the code
        FriendCode, // Connect page, Friend Codes (Gen 5 error 60000)
        Copy // copy the summary line for a bug report
    };
    QString highlight; // step name to highlight, empty if none
    bool expectedButMissing = false; // the highlighted step never came (dashed ✗)
    QString hint;
    Action action = Action::None;
};

// isArmed(code): whether an event is chosen for that code; eventTitle: what was sent (for "Gift sent").
Diagnosis diagnose(const Net::Session &session, const QDateTime &now);
// "IREF · conntest ✓ · login ✓ · list ✓ · download ✗ · failed · app 0.1.0"
QString copyLine(const Net::Session &session, const QString &appVersion);
QString stepLabel(const QString &name);
QString resultLabel(Net::Session::Result result);

#endif
