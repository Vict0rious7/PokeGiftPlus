/*
 * This file is part of PokeGiftPlus.
 * GameSpy profile ids for Gen 5 games, kept in the data folder (profiles.json).
 *
 * The GameSpy login must give back the profile id the save already holds, or the game stops with error 60000
 * (dwc_login.c). The DS never sends it, so, in this order:
 *   1. the Friend Code the player typed for that game (its low 32 bits are the save's profile id);
 *   2. the profile this app gave that console and cartridge before;
 *   3. a new one (same formula as the harness server, so saves that went through it keep working).
 */

#ifndef NET_PROFILES_HPP
#define NET_PROFILES_HPP

#include <Core/Wfc/GameSpy.hpp>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace Net
{
    class Profiles
    {
    public:
        explicit Profiles(const QString &dataDir);
        void load();

        // Gen 5 game prefixes that take a Friend Code: IRB, IRA, IRE, IRD.
        static QStringList friendCodeGames();
        // "0123-4567-8901", or empty.
        QString friendCode(const QString &prefix) const;
        // Checks and stores a Friend Code for a game prefix (or a full code); empty text clears it.
        // Returns the plain reason when it's refused.
        QString setFriendCode(const QString &game, const QString &typed);

        GameSpy::ProfileChoice choose(const GameSpy::NasLogin &login);
        std::map<std::string, std::string> fields(std::uint32_t profileId) const;
        void setFields(std::uint32_t profileId, const std::map<std::string, std::string> &fields);
        int rememberedCount() const;

    private:
        bool save() const;

        QString path_;
        QJsonObject data_;
    };
}

#endif
