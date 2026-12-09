/*
 * This file is part of PokeGiftPlus.
 */

#include "Diagnosis.hpp"
#include "AppContext.hpp"
#include <Core/Event/GameCodes.hpp>
#include <QCoreApplication>

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("Diagnosis", text);
    }

    QString hintFor(const QString &step, Diagnosis::Action &action)
    {
        if (step == "dns")
        {
            action = Diagnosis::Action::Network;
            return tr("The DS isn't using this computer as its DNS, or asked for an address this server doesn't answer. "
                      "Check the DNS values on the DS.");
        }
        if (step == "conntest")
        {
            action = Diagnosis::Action::None;
            return tr("The DS found this computer but couldn't reach it on port 80. Check both are on the same network and "
                      "nothing (firewall) blocks port 80.");
        }
        if (step == "login")
        {
            action = Diagnosis::Action::Certificate;
            return tr("Certificate problem: the DS refused the secure connection. Check the certificate (button below, or "
                      "Settings) and make sure the HTTPS service is running.");
        }
        if (step == "gs-avail")
        {
            action = Diagnosis::Action::Network;
            return tr("The game couldn't reach GameSpy (error 61002 on the DS): the GameSpy check didn't run. Check that the "
                      "GameSpy services are running and that no firewall blocks UDP port 27900.");
        }
        if (step == "gs-login")
        {
            action = Diagnosis::Action::Network;
            return tr("The GameSpy login didn't go through (error 61002 on the DS, or a login this app didn't expect). Check that "
                      "the GameSpy login service is running and that no firewall blocks TCP port 29900, then try again.");
        }
        if (step == "svcloc" || step == "count")
        {
            action = Diagnosis::Action::Copy;
            return tr("The server answered something the DS didn't accept. Please copy the line below into a bug report.");
        }
        action = Diagnosis::Action::None;
        return tr("The download didn't finish. Try again closer to the access point; if it keeps failing, the event may "
                  "not suit this game version.");
    }
}

namespace
{
    QString profileHint(const Net::Session &s)
    {
        return tr("Error 60000: this save already has a GameSpy profile from another server (Nintendo, Wiimmfi…). Type the "
                  "Friend Code the game shows (Pal Pad) for %1 under Friend Codes on the DS setup tab, then try again. "
                  "Without one, the game can reset its Wi-Fi user info, which erases its friend list.")
            .arg(AppContext::codeName(s.gamecd));
    }
}

QString stepLabel(const QString &name)
{
    if (name == "dns")
        return tr("DNS");
    if (name == "conntest")
        return tr("Connection test");
    if (name == "login")
        return tr("Login");
    if (name == "svcloc")
        return tr("Find server");
    if (name == "gs-avail")
        return tr("Online check"); // GameSpy availability, UDP 27900
    if (name == "gs-login")
        return tr("Profile"); // GameSpy login, TCP 29900: the save's profile id is checked here
    if (name == "count")
        return tr("Gift count");
    if (name == "list")
        return tr("Gift list");
    if (name == "download")
        return tr("Download");
    return name;
}

QString resultLabel(Net::Session::Result r)
{
    switch (r)
    {
    case Net::Session::Result::InProgress:
        return tr("In progress");
    case Net::Session::Result::Delivered:
        return tr("Gift sent");
    case Net::Session::Result::NoGift:
        return tr("No gift");
    case Net::Session::Result::Failed:
        return tr("Failed");
    case Net::Session::Result::Stalled:
        return tr("Stopped responding");
    case Net::Session::Result::ConnectionTest:
        return tr("Connection test OK");
    }
    return {};
}

Diagnosis diagnose(const Net::Session &s, const QDateTime &now)
{
    Diagnosis d;
    const auto result = s.result();
    if (result == Net::Session::Result::Delivered)
    {
        const auto *dl = s.lastStep("download");
        const QString title = dl && !dl->eventTitle.isEmpty() ? dl->eventTitle : tr("the event");
        d.hint = tr("Gift sent: %1. Load your save and collect it from the delivery person.").arg(title);
        return d;
    }
    if (result == Net::Session::Result::ConnectionTest)
    {
        d.hint = tr("The DS's connection test (Nintendo WFC settings) reached this computer. Now open Mystery Gift in the game "
                    "and receive via Wi-Fi.");
        return d;
    }
    if (result == Net::Session::Result::NoGift)
    {
        d.highlight = s.order().contains("count") ? "count" : "list"; // Gen 5 never asks count
        if (Event::parseCode(s.gamecd.toStdString()))
        {
            d.hint = tr("No event is active for %1. On the Gifts tab, pick %1, an event, press Activate event, and try again.")
                         .arg(AppContext::codeName(s.gamecd));
            d.action = Diagnosis::Action::Choose;
        }
        else
        {
            d.hint = tr("This game code (%1) isn't one this app knows. Please report it with the line below.")
                         .arg(s.gamecd.isEmpty() ? QStringLiteral("????") : s.gamecd);
            d.action = Diagnosis::Action::Copy;
        }
        return d;
    }
    // First failing step in canonical order.
    for (const QString &name : s.order())
    {
        const auto *st = s.lastStep(name);
        if (st && !st->ok)
        {
            d.highlight = name;
            if (name == "gs-login" && st->detail.contains(QLatin1String("60000")))
            {
                d.action = Diagnosis::Action::FriendCode;
                d.hint = profileHint(s);
                return d;
            }
            d.hint = hintFor(name, d.action);
            return d;
        }
    }
    const bool silent = s.closed || s.last.secsTo(now) > 60;
    if (silent)
    {
        // Stopped after the last step seen: the next one is the culprit (dashed ✗).
        QString lastSeen;
        for (const QString &name : s.order())
        {
            if (s.lastStep(name))
                lastSeen = name;
        }
        const int next = s.order().indexOf(lastSeen) + 1;
        if (lastSeen.isEmpty())
        {
            d.highlight = "dns";
        }
        else if (next < s.order().size())
        {
            d.highlight = s.order()[next];
        }
        else
        {
            d.highlight = lastSeen;
            d.hint = tr("The session ended without saying why. Please report it.");
            d.action = Diagnosis::Action::Copy;
            return d;
        }
        d.expectedButMissing = true;
        if (lastSeen == "gs-login")
        {
            // GameSpy login answered, then nothing: the game compared our profile id with its save's (error 60000).
            d.highlight = "gs-login";
            d.expectedButMissing = false;
            d.action = Diagnosis::Action::FriendCode;
            d.hint = profileHint(s);
            return d;
        }
        d.hint = hintFor(d.highlight, d.action);
        return d;
    }
    return d; // in progress, nothing wrong yet
}

QString copyLine(const Net::Session &s, const QString &appVersion)
{
    return QStringLiteral("%1 · %2 · %3 · app %4")
        .arg(s.gamecd.isEmpty() ? QStringLiteral("????") : s.gamecd, s.summary(), Net::Session::resultKey(s.result()), appVersion);
}
