/*
 * This file is part of PokeGiftPlus.
 */

#include "GameSpy.hpp"
#include <Core/Event/Zip.hpp>
#include <Core/Util/Md5.hpp>
#include <cctype>
#include <cstdio>
#include <random>

namespace GameSpy
{
    namespace
    {
        const std::string upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        const std::string hexDigits = "0123456789abcdef";
        const std::string digits = "0123456789";

        std::string get(const Message &m, const std::string &key, const std::string &fallback = {})
        {
            auto it = m.fields.find(key);
            return it == m.fields.end() ? fallback : it->second;
        }
    }

    std::string randomString(const std::string &alphabet, int n)
    {
        static thread_local std::mt19937 rng { std::random_device {}() };
        std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
        std::string s;
        for (int i = 0; i < n; i++)
            s += alphabet[pick(rng)];
        return s;
    }

    Message parse(const std::string &message)
    {
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (true)
        {
            const auto slash = message.find('\\', start);
            parts.push_back(message.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
            if (slash == std::string::npos)
                break;
            start = slash + 1;
        }
        Message m;
        if (parts.size() > 1)
            m.command = parts[1];
        for (std::size_t i = 1; i + 1 < parts.size(); i += 2)
            m.fields[parts[i]] = parts[i + 1];
        return m;
    }

    std::string format(const Fields &fields)
    {
        std::string out;
        for (const auto &[k, v] : fields)
            out += "\\" + k + "\\" + v;
        return out + "\\final\\";
    }

    std::optional<Available> availability(const Bytes &datagram)
    {
        if (datagram.empty() || datagram[0] != 0x09)
            return std::nullopt;
        Available a;
        for (std::size_t i = 5; i < datagram.size() && datagram[i] != 0; i++)
            a.gamename += static_cast<char>(datagram[i]);
        a.reply = { 0xFE, 0xFD, 0x09, 0x00, 0x00, 0x00, 0x00 };
        return a;
    }

    std::string loginHash(const std::string &nasChallenge, const std::string &authtoken, const std::string &first, const std::string &second)
    {
        const std::string h = Util::md5Hex(nasChallenge);
        return Util::md5Hex(h + std::string(0x30, ' ') + authtoken + first + second + h);
    }

    std::uint64_t friendCode(std::uint32_t profileId, const std::string &gameId)
    {
        Bytes buf;
        Util::put32(buf, profileId);
        for (auto it = gameId.rbegin(); it != gameId.rend(); ++it)
            buf.push_back(static_cast<std::uint8_t>(*it));
        const Bytes digest = Util::md5(buf);
        return (static_cast<std::uint64_t>(digest[0] >> 1) << 32) | profileId;
    }

    std::string formatFriendCode(std::uint64_t code)
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%012llu", static_cast<unsigned long long>(code));
        const std::string s = buf;
        return s.substr(0, 4) + "-" + s.substr(4, 4) + "-" + s.substr(8, 4);
    }

    const char *gen5GameId()
    {
        return "IRAJ";
    }

    FriendCodeCheck decodeFriendCode(const std::string &typed, const std::vector<std::string> &gameIds)
    {
        FriendCodeCheck c;
        std::string d;
        for (char ch : typed)
        {
            if (std::isdigit(static_cast<unsigned char>(ch)))
                d += ch;
            else if (ch != ' ' && ch != '-' && ch != '.')
            {
                c.error = "a Friend Code has only digits";
                return c;
            }
        }
        if (d.size() != 12)
        {
            c.error = "a Friend Code has 12 digits; this one has " + std::to_string(d.size());
            return c;
        }
        const std::uint64_t code = std::stoull(d);
        const auto pid = static_cast<std::uint32_t>(code & 0xFFFFFFFF);
        if (pid == 0 || (code >> 32) > 0x7F)
        {
            c.error = "this isn't a Friend Code (check the digits)";
            return c;
        }
        for (const auto &id : gameIds)
        {
            if (friendCode(pid, id) == code)
            {
                c.ok = true;
                c.profileId = pid;
                c.gameId = id;
                return c;
            }
        }
        c.error = "the Friend Code's check digits don't match: a digit is probably wrong";
        return c;
    }

    std::uint32_t mintProfileId(const std::string &userId, const std::string &gsbrcd)
    {
        const std::string key = userId + ":" + gsbrcd.substr(0, 4);
        return 100000000u + Event::crc32(Util::toBytes(key)) % 900000000u;
    }

    Gpcm::Gpcm(Hooks hooks) : hooks_(std::move(hooks))
    {
        if (!hooks_.random)
            hooks_.random = randomString;
    }

    std::string Gpcm::greeting()
    {
        serverChallenge_ = hooks_.random(upper, 10);
        return format({ { "lc", "1" }, { "challenge", serverChallenge_ }, { "id", "1" } });
    }

    std::vector<Gpcm::Event> Gpcm::takeEvents()
    {
        auto out = std::move(events_);
        events_.clear();
        return out;
    }

    std::string Gpcm::feed(const std::string &data)
    {
        buffer_ += data;
        std::string out;
        const std::string final = "\\final\\";
        std::size_t pos;
        while (!loggedOut_ && (pos = buffer_.find(final)) != std::string::npos)
        {
            const std::string one = buffer_.substr(0, pos);
            buffer_.erase(0, pos + final.size());
            out += handle(parse(one));
        }
        if (buffer_.size() > 64 * 1024)
            buffer_.clear();
        return out;
    }

    std::string Gpcm::handle(const Message &m)
    {
        const std::string id = get(m, "id", "1");
        if (profileId_ != 0)
            messagesAfterLogin_++;
        if (m.command == "login")
        {
            const std::string token = get(m, "authtoken");
            const auto nas = hooks_.findLogin ? hooks_.findLogin(token) : std::nullopt;
            if (!nas)
            {
                events_.push_back({ "gs-login", false, "GameSpy login with an authtoken no NAS login gave out (NAS login not seen, or the app restarted in between)", {} });
                return format({ { "error", "" }, { "err", "266" }, { "fatal", "" }, { "errmsg", "There was an error validating the pre-authentication." }, { "id", id } });
            }
            const std::string clientChallenge = get(m, "challenge");
            const bool responseOk = get(m, "response") == loginHash(nas->challenge, token, clientChallenge, serverChallenge_);
            const std::string proof = loginHash(nas->challenge, token, serverChallenge_, clientChallenge);
            const ProfileChoice choice = hooks_.chooseProfile ? hooks_.chooseProfile(*nas) : ProfileChoice { mintProfileId(nas->userId, nas->gsbrcd), "new" };
            profileId_ = choice.profileId;
            gamecd_ = nas->gamecd;
            messagesAfterLogin_ = 0;
            const std::string pid = std::to_string(profileId_);
            const std::string nick = (nas->gsbrcd.empty() ? std::string("nds") : nas->gsbrcd.substr(0, 4)) + pid;
            std::string detail = "profile " + pid + " (" + choice.source + "), Friend Code " + formatFriendCode(friendCode(profileId_, gen5GameId()));
            if (!responseOk)
                detail += "; the DS's login hash didn't match (answered anyway)";
            events_.push_back({ "gs-login", true, detail, gamecd_ });
            return format({ { "lc", "2" },
                            { "sesskey", std::to_string(1 + std::stoul(hooks_.random(digits, 9)) % 2147483646u) },
                            { "proof", proof },
                            { "userid", nas->userId },
                            { "profileid", pid },
                            { "uniquenick", nick },
                            { "lt", hooks_.random(letters, 22) + "__" },
                            { "id", id } });
        }
        if (m.command == "getprofile")
        {
            std::string pidText = get(m, "profileid", std::to_string(profileId_));
            std::uint32_t pid = 0;
            try
            {
                pid = static_cast<std::uint32_t>(std::stoul(pidText));
            }
            catch (...)
            {
            }
            const auto info = hooks_.loadProfile ? hooks_.loadProfile(pid) : std::map<std::string, std::string> {};
            Fields f { { "pi", "" },       { "profileid", pidText }, { "nick", pidText }, { "userid", "0" },
                       { "email", pidText + "@nds" }, { "sig", hooks_.random(hexDigits, 32) }, { "uniquenick", pidText }, { "pid", "11" } };
            for (const char *k : { "firstname", "lastname" })
            {
                auto it = info.find(k);
                if (it != info.end() && !it->second.empty())
                    f.emplace_back(k, it->second);
            }
            f.insert(f.end(), { { "lon", "0.000000" }, { "lat", "0.000000" }, { "loc", "" }, { "id", get(m, "id", "2") } });
            return format(f);
        }
        if (m.command == "updatepro" && profileId_)
        {
            auto info = hooks_.loadProfile ? hooks_.loadProfile(profileId_) : std::map<std::string, std::string> {};
            for (const auto &[k, v] : m.fields)
                if (k != "updatepro" && k != "sesskey" && k != "partnerid")
                    info[k] = v;
            if (hooks_.saveProfile)
                hooks_.saveProfile(profileId_, info);
            return {};
        }
        if (m.command == "ka")
            return format({ { "ka", "" } });
        if (m.command == "logout")
        {
            loggedOut_ = true;
            return {};
        }
        return {}; // status, bm, addbuddy...: nothing to answer for Mystery Gift
    }
}
