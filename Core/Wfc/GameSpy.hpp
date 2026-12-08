/*
 * This file is part of PokeGiftPlus.
 * The GameSpy services Gen 5 games need before Mystery Gift, as pure functions and a sans-IO GPCM session.
 * Port of the emulator harness's server/gamespy.py (NDS-mystery-gift, branch v2-harness, after AltWFC's
 * gamespy_qr_server.py and gamespy_profile_server.py), observed working with Black, White, Black 2, White 2.
 *
 * Gen 5 runs the full DWC login before Mystery Gift (Gen 4 doesn't):
 *   1. UDP 27900 "<gamename>.available.gs.nintendowifi.net": is the game's server up? (else error 61002)
 *   2. NAS /ac login, whose answer carries a challenge; its token becomes the GameSpy authtoken
 *   3. TCP 29900 gpcm.gs.nintendowifi.net: presence login proven with that challenge. The profile id sent back must
 *      equal the one the save holds (else error 60000, dwc_login.c).
 */

#ifndef WFC_GAMESPY_HPP
#define WFC_GAMESPY_HPP

#include <Core/Util/Bytes.hpp>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace GameSpy
{
    using Fields = std::vector<std::pair<std::string, std::string>>;

    struct Message
    {
        std::string command; // "login"
        std::map<std::string, std::string> fields; // the command's own key included ("login" -> "")
    };
    // One message without its trailing "\final\": "\login\\challenge\xxx\..." (backslash-separated key/value pairs).
    Message parse(const std::string &message);
    // "\k\v\k\v\final\"
    std::string format(const Fields &fields);

    // UDP 27900: "\x09\0\0\0\0<gamename>\0" -> "\xFE\xFD\x09\0\0\0\0". Other packet types: nullopt (ignored).
    struct Available
    {
        std::string gamename;
        Bytes reply;
    };
    std::optional<Available> availability(const Bytes &datagram);

    // GameSpy login hash: md5(h + 48 spaces + authtoken + first + second + h), h = md5(NAS challenge).
    // The DS's response = hash(client challenge, server challenge); the server's proof = hash(server, client).
    std::string loginHash(const std::string &nasChallenge, const std::string &authtoken, const std::string &first, const std::string &second);

    // ---- Friend Codes: ((md5(pid as 4 LE bytes + reversed game id)[0] >> 1) << 32) | pid, shown as 12 digits.
    std::uint64_t friendCode(std::uint32_t profileId, const std::string &gameId);
    std::string formatFriendCode(std::uint64_t code); // "0123-4567-8901"
    struct FriendCodeCheck
    {
        bool ok = false;
        std::uint32_t profileId = 0;
        std::string gameId; // the game id whose checksum matched
        std::string error; // plain reason when not ok
    };
    // Accepts digits with any spaces or dashes. Valid only if the checksum matches one of the game ids (typo check).
    FriendCodeCheck decodeFriendCode(const std::string &typed, const std::vector<std::string> &gameIds);
    // The game id Pokémon Black/White/Black 2/White 2 use for GameSpy and Friend Codes (gsbrcd prefix, observed).
    const char *gen5GameId();

    // A stable profile id per console user id and game, as the harness server minted them (so saves that went
    // through it keep working): 100000000 + crc32("<userid>:<gsbrcd[:4]>") % 900000000.
    std::uint32_t mintProfileId(const std::string &userId, const std::string &gsbrcd);

    // What the NAS login handed out, looked up by the GameSpy login's authtoken.
    struct NasLogin
    {
        std::string token;
        std::string challenge;
        std::string userId;
        std::string gsbrcd;
        std::string gamecd; // the cartridge code the NAS login carried
    };

    struct ProfileChoice
    {
        std::uint32_t profileId = 0;
        std::string source; // "friend code", "remembered", "new"
    };

    // One GPCM (TCP 29900) connection, sans IO.
    class Gpcm
    {
    public:
        struct Hooks
        {
            std::function<std::optional<NasLogin>(const std::string &token)> findLogin;
            std::function<ProfileChoice(const NasLogin &login)> chooseProfile;
            std::function<std::map<std::string, std::string>(std::uint32_t profileId)> loadProfile;
            std::function<void(std::uint32_t profileId, const std::map<std::string, std::string> &fields)> saveProfile;
            // n random characters from the alphabet
            std::function<std::string(const std::string &alphabet, int n)> random;
        };
        struct Event
        {
            std::string step; // "gs-login"
            bool ok = false;
            std::string detail;
            std::string gamecd;
        };

        explicit Gpcm(Hooks hooks);
        // Sent as soon as the DS connects: \lc\1\challenge\<10 uppercase>\id\1\final\.
        std::string greeting();
        // Bytes from the DS; returns what to send back.
        std::string feed(const std::string &data);
        bool loggedOut() const
        {
            return loggedOut_;
        }
        // Session steps since the last call.
        std::vector<Event> takeEvents();
        std::uint32_t profileId() const
        {
            return profileId_;
        }
        std::string gamecd() const
        {
            return gamecd_;
        }
        // The DS closed the connection right after our login answer, without a single message (no getprofile,
        // status, ka...): what Black/White/Black 2/White 2 do when the profile id isn't their save's (error 60000).
        bool droppedAfterLogin() const
        {
            return profileId_ != 0 && messagesAfterLogin_ == 0 && !loggedOut_;
        }

    private:
        std::string handle(const Message &m);

        Hooks hooks_;
        std::string serverChallenge_;
        std::string buffer_;
        std::uint32_t profileId_ = 0;
        std::string gamecd_;
        bool loggedOut_ = false;
        int messagesAfterLogin_ = 0;
        std::vector<Event> events_;
    };

    // Random characters from a real random source (the default Hooks::random).
    std::string randomString(const std::string &alphabet, int n);
}

#endif
