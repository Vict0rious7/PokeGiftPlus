/*
 * This file is part of PokeGiftPlus.
 */

#include "Dls1.hpp"
#include <cctype>
#include <cstdio>
#include <tuple>

namespace Wfc
{
    namespace
    {
        std::string upper(std::string s)
        {
            for (char &c : s)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return s;
        }

        std::string get(const Params &p, const std::string &key)
        {
            auto it = p.find(key);
            return it == p.end() ? std::string() : it->second;
        }

        std::string hexUpper(std::uint32_t v)
        {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%X", v);
            return buf;
        }
    }

    std::string pyRepr(const std::string &s)
    {
        const bool hasSingle = s.find('\'') != std::string::npos;
        const bool hasDouble = s.find('"') != std::string::npos;
        const char q = (hasSingle && !hasDouble) ? '"' : '\'';
        std::string out(1, q);
        for (unsigned char c : s)
        {
            if (c == '\\')
                out += "\\\\";
            else if (c == static_cast<unsigned char>(q))
                out += std::string("\\") + q;
            else if (c == '\n')
                out += "\\n";
            else if (c == '\r')
                out += "\\r";
            else if (c == '\t')
                out += "\\t";
            else if (c < 0x20 || (c >= 0x7F && c < 0xA1) || c == 0xAD)
            {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\x%02x", c);
                out += buf;
            }
            else if (c >= 0x80)
                Util::appendUtf8(out, c); // latin-1 char, printable
            else
                out += static_cast<char>(c);
        }
        return out + q;
    }

    std::string Offer::listLine() const
    {
        // 6 tab-separated fields: name, (unused), attr1, attr2, attr3, size
        return name + "\t\t" + attr1 + "\t" + attr2 + "\t" + attr3 + "\t" + std::to_string(payload.size()) + "\r\n";
    }

    std::pair<std::optional<Event::Game>, std::string> resolveGame(const Params &params)
    {
        const std::string rh = upper(Util::trim(get(params, "rhgamecd"))).substr(0, 4);
        const std::string gc = upper(Util::trim(get(params, "gamecd"))).substr(0, 4);
        if (auto g = Event::parseCode(rh))
        {
            return { g, rh };
        }
        return { Event::parseCode(gc), gc.empty() ? rh : gc };
    }

    std::string requestLanguage(const Event::Game &game, const Params &params)
    {
        const std::string attr1 = get(params, "attr1");
        if (attr1.size() == 9 && upper(attr1).rfind("MYSTERY_", 0) == 0)
        {
            const char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(attr1.back())));
            for (const char *lang : { "ja", "en", "fr", "de", "it", "es", "ko" })
            {
                if (Event::attrLetter(lang) == letter)
                {
                    return lang;
                }
            }
        }
        return game.lang;
    }

    Decision decide(const Params &params, const std::optional<ArmedEvent> &armed)
    {
        Decision d;
        std::tie(d.game, d.code) = resolveGame(params);
        if (!d.game)
        {
            d.reason = "unknown game code " + (d.code.empty() ? std::string("(none)") : d.code) + ": nothing offered";
            return d;
        }
        const Event::Game &game = *d.game;
        if (game.gen == 5)
        {
            auto it = params.find("attr1");
            if (it != params.end() && upper(it->second).rfind("MYSTERY", 0) != 0)
            {
                d.reason = "not a Mystery Gift request (attr1=" + it->second + "): nothing offered";
                return d;
            }
        }
        if (!armed)
        {
            d.reason = "no event armed for " + d.code;
            return d;
        }
        const std::string why = Event::whyNotCompatible(armed->parsed, game);
        if (!why.empty())
        {
            d.reason = "armed event " + armed->id + " does not fit " + d.code + ": " + why;
            return d;
        }
        Offer offer;
        if (game.gen == 4)
        {
            offer.name = armed->id + ".myg";
            offer.payload = Event::payload(armed->format, armed->data, armed->parsed.games, game.lang);
        }
        else
        {
            const std::string lang = requestLanguage(game, params);
            offer.name = armed->id + ".bin";
            offer.payload = Event::payload(armed->format, armed->data, armed->parsed.games, lang);
            offer.attr1 = std::string("MYSTERY_") + Event::attrLetter(lang);
            // The requesting cartridge's version bit (White 100000, Black 200000, White 2 400000, Black 2 800000): what
            // the emulator harness served to all four games (observed working). The reference lists the file's whole
            // mask (0xCC) instead.
            offer.attr2 = hexUpper(Event::g5Mask({ game.game }));
            for (const char *key : { "attr2", "attr3" })
            {
                auto it = params.find(key);
                const std::string &listed = std::string(key) == "attr2" ? offer.attr2 : offer.attr3;
                if (it != params.end() && it->second != listed)
                {
                    d.reason = std::string(key) + "=" + it->second + " does not match the listed " + pyRepr(listed);
                    return d;
                }
            }
        }
        d.offer = std::move(offer);
        d.eventId = armed->id;
        d.eventTitle = armed->parsed.title;
        d.reason = "offering " + armed->id + " (" + armed->parsed.title + ")";
        return d;
    }

    std::string countBody(const Decision &d)
    {
        return d.offer ? "1" : "0";
    }

    std::string listBody(const Decision &d)
    {
        // An empty list is still CRLF: "Pokemon BW at least expects this and will error without it" (AltWFC).
        return d.offer ? d.offer->listLine() : "\r\n";
    }

    std::optional<Bytes> contentsBody(const Decision &d, const std::string &requested, std::string &why)
    {
        if (!d.offer)
        {
            why = d.reason;
            return std::nullopt;
        }
        if (requested != d.offer->name)
        {
            why = "asked for " + pyRepr(requested) + ", but we listed " + pyRepr(d.offer->name);
            return std::nullopt;
        }
        why = "served " + d.offer->name + " (" + std::to_string(d.offer->payload.size()) + " bytes)";
        return d.offer->payload;
    }
}
