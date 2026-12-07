/*
 * This file is part of PokeGiftPlus.
 */

#include "Formats.hpp"
#include "G4Text.hpp"
#include <Core/Util/Sha1.hpp>
#include <algorithm>
#include <array>
#include <cctype>

namespace Event
{
    namespace
    {
        struct Bit
        {
            const char *game;
            std::uint32_t bit;
        };
        // Gen 4 card compatibility mask (u16 at pcd 0x14C)
        const Bit g4GameBits[] = { { "Diamond", 0x0400 }, { "Pearl", 0x0800 }, { "Platinum", 0x1000 },
                                   { "HeartGold", 0x0080 }, { "SoulSilver", 0x0100 } };
        // Gen 5 distribution version mask (u32 at wc5full 0xCC)
        const Bit g5GameBits[] = { { "White", 0x100000 }, { "Black", 0x200000 }, { "White 2", 0x400000 }, { "Black 2", 0x800000 } };
        constexpr std::uint32_t g5All = 0xF00000;

        const char *g4GiftType(int type)
        {
            switch (type)
            {
            case 1:
                return "Pokémon";
            case 2:
                return "Pokémon Egg";
            case 3:
                return "Item";
            case 4:
                return "Battle rule";
            case 5:
            case 6:
                return "Seal / accessory / backdrop";
            case 7:
                return "Manaphy Egg";
            case 8:
                return "Member Card";
            case 9:
                return "Oak's Letter";
            case 10:
                return "Azure Flute";
            case 11:
                return "Pokétch app";
            case 12:
                return "Secret Key";
            case 13:
                return "Pokémon (movie gift)";
            case 14:
                return "Pokéwalker course";
            case 15:
                return "Memorial photo";
            default:
                return nullptr;
            }
        }

        const char *g5CardType(int type)
        {
            switch (type)
            {
            case 1:
                return "Pokémon";
            case 2:
                return "Item";
            case 3:
                return "Pass Power";
            default:
                return nullptr;
            }
        }

        // PGF OriginGame (PKHeX GameVersion): W=20, B=21, W2=22, B2=23
        const char *g5Origin(int origin)
        {
            switch (origin)
            {
            case 20:
                return "White";
            case 21:
                return "Black";
            case 22:
                return "White 2";
            case 23:
                return "Black 2";
            default:
                return nullptr;
            }
        }

        // PK4 block order, PKHeX PokeCrypto.BlockPosition
        constexpr std::array<std::uint8_t, 96> blockPosition = {
            0, 1, 2, 3, 0, 1, 3, 2, 0, 2, 1, 3, 0, 3, 1, 2, 0, 2, 3, 1, 0, 3, 2, 1, 1, 0, 2, 3, 1, 0, 3, 2,
            2, 0, 1, 3, 3, 0, 1, 2, 2, 0, 3, 1, 3, 0, 2, 1, 1, 2, 0, 3, 1, 3, 0, 2, 2, 1, 0, 3, 3, 1, 0, 2,
            2, 3, 0, 1, 3, 2, 0, 1, 1, 2, 3, 0, 1, 3, 2, 0, 2, 1, 3, 0, 3, 1, 2, 0, 2, 3, 1, 0, 3, 2, 1, 0,
        };

        std::uint16_t pk4Checksum(const Bytes &pk)
        {
            std::uint32_t sum = 0;
            for (std::size_t i = 0; i < 64; i++)
            {
                sum += Util::u16(pk, 8 + 2 * i);
            }
            return static_cast<std::uint16_t>(sum);
        }

        struct Rejected
        {
            std::string reason;
        };

        Content parsePgtGift(const Bytes &pgt)
        {
            const int type = Util::u16(pgt, 0);
            const char *label = g4GiftType(type);
            if (!label)
            {
                throw Rejected { "unknown Gen 4 gift type " + std::to_string(type) + ": this does not look like a Gen 4 wonder card" };
            }
            Content c { "other", std::nullopt, std::nullopt, label };
            if (type == 1 || type == 2 || type == 13)
            {
                auto pk = decryptPk4(Util::slice(pgt, 8, 236));
                std::optional<int> species;
                if (pk)
                {
                    const int s = Util::u16(*pk, 8);
                    if (s >= 1 && s <= 493)
                    {
                        species = s;
                    }
                }
                c.kind = "pokemon";
                c.species = species;
            }
            else if (type == 7)
            {
                c.kind = "pokemon";
                c.species = 490; // Manaphy egg
            }
            else if (type == 3)
            {
                c.kind = "item";
                c.item = static_cast<int>(Util::u32(pgt, 4));
            }
            return c;
        }

        Parsed parsePcd(const Bytes &pcd, const std::string &fmt)
        {
            Parsed p;
            p.format = fmt;
            p.gen = 4;
            p.content = parsePgtGift(Util::slice(pcd, 0, pgtSize));
            p.title = decodeG4(Util::slice(pcd, 0x104, 0x48), 36);
            const auto mask = Util::u16(pcd, 0x14C);
            for (const auto &b : g4GameBits)
            {
                if (mask & b.bit)
                {
                    p.games.emplace_back(b.game);
                }
            }
            if (p.games.empty())
            {
                throw Rejected { "the wonder card does not list any Gen 4 game it can be received by" };
            }
            p.cardId = Util::u16(pcd, 0x150);
            if (p.title.empty())
            {
                p.title = "Gen 4 card " + std::to_string(*p.cardId);
            }
            p.payloadSha1 = Util::sha1Hex(pcdToMyg(pcd));
            return p;
        }

        Parsed parseGen4(const Bytes &data, const std::string &fmt)
        {
            if (fmt == "pgt")
            {
                throw Rejected { "a .pgt holds only the gift, without the wonder card the game needs to receive it over "
                                 "Wi-Fi; import the matching .pcd or .wc4 instead" };
            }
            if (fmt == "myg")
            {
                const Bytes header = Util::slice(data, 0, mygHeader);
                const Bytes pcd = Util::slice(data, mygHeader, data.size());
                if (header != Util::slice(pcd, 0x104, mygHeader))
                {
                    throw Rejected { "the .myg header does not match its wonder card (corrupted or not a .myg)" };
                }
                return parsePcd(pcd, "myg");
            }
            return parsePcd(data, fmt);
        }

        Content pgfContent(const Bytes &pgf)
        {
            const int type = pgf[0xB3];
            const char *label = g5CardType(type);
            if (!label)
            {
                throw Rejected { "unknown Gen 5 card type " + std::to_string(type) + ": this does not look like a Gen 5 wonder card" };
            }
            Content c { "other", std::nullopt, std::nullopt, label };
            if (type == 1)
            {
                const int s = Util::u16(pgf, 0x1A);
                c.kind = "pokemon";
                if (s >= 1 && s <= 649)
                {
                    c.species = s;
                }
            }
            else if (type == 2)
            {
                c.kind = "item";
                c.item = Util::u16(pgf, 0x00);
            }
            return c;
        }

        std::vector<std::string> gen5Games()
        {
            std::vector<std::string> names;
            for (const auto &g : games())
            {
                if (g.gen == 5)
                {
                    names.push_back(g.name);
                }
            }
            return names;
        }

        std::vector<std::string> pgfGames(const Bytes &pgf, std::optional<std::uint32_t> mask)
        {
            if (const char *origin = g5Origin(pgf[0x04]))
            {
                return { origin };
            }
            auto all = gen5Games();
            if (!mask)
            {
                return all;
            }
            std::vector<std::string> out;
            for (const auto &name : all)
            {
                for (const auto &b : g5GameBits)
                {
                    if (name == b.game && (*mask & b.bit))
                    {
                        out.push_back(name);
                    }
                }
            }
            return out;
        }

        Bytes canonicalPgf(const Bytes &pgf)
        {
            Bytes b = Util::slice(pgf, 0, pgfSize);
            std::fill(b.begin() + 0xAC, b.begin() + 0xB0, 0); // received date: cleared for distribution
            return b;
        }

        Parsed parseGen5(const Bytes &data, const std::string &fmt)
        {
            const Bytes pgf = Util::slice(data, 0, pgfSize);
            Parsed p;
            p.format = fmt;
            p.gen = 5;
            p.content = pgfContent(pgf);
            p.title = decodeG5(Util::slice(pgf, 0x60, 0x4A));
            p.cardId = Util::u16(pgf, 0xB0);
            std::optional<std::uint32_t> mask;
            if (fmt == "wc5full")
            {
                if (crc16Ccitt(Util::slice(data, 0, 0x2CE)) != Util::u16(data, 0x2CE))
                {
                    throw Rejected { "checksum mismatch: the 720-byte Gen 5 file is corrupted" };
                }
                mask = Util::u32(data, 0xCC);
                const std::string lang = languageFromId(data[0x2CB]);
                if (!lang.empty())
                {
                    p.langs = std::vector<std::string> { lang };
                }
                p.downloadText = decodeG5(Util::slice(data, 0xD0, 0x2CA - 0xD0));
            }
            p.games = pgfGames(pgf, mask);
            if (p.games.empty())
            {
                throw Rejected { "the file does not allow any Gen 5 game to receive it" };
            }
            if (p.title.empty())
            {
                p.title = "Gen 5 card " + std::to_string(*p.cardId);
            }
            p.payloadSha1 = Util::sha1Hex(canonicalPgf(pgf));
            return p;
        }

        std::size_t expectedSize(const std::string &fmt)
        {
            if (fmt == "myg")
                return mygSize;
            if (fmt == "pcd" || fmt == "wc4")
                return pcdSize;
            if (fmt == "pgt")
                return pgtSize;
            if (fmt == "pgf" || fmt == "wc5")
                return pgfSize;
            if (fmt == "wc5full")
                return wc5fullSize;
            return 0;
        }

        std::string lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        std::string join(const std::vector<std::string> &v, const std::string &sep)
        {
            std::string out;
            for (std::size_t i = 0; i < v.size(); i++)
            {
                out += (i ? sep : "") + v[i];
            }
            return out;
        }
    }

    std::uint16_t crc16Ccitt(const Bytes &data)
    {
        std::uint16_t crc = 0xFFFF;
        for (auto byte : data)
        {
            crc ^= static_cast<std::uint16_t>(byte << 8);
            for (int i = 0; i < 8; i++)
            {
                crc = (crc & 0x8000) ? static_cast<std::uint16_t>((crc << 1) ^ 0x1021) : static_cast<std::uint16_t>(crc << 1);
            }
        }
        return crc;
    }

    std::optional<Bytes> decryptPk4(const Bytes &in)
    {
        if (in.size() < 0x88)
        {
            return std::nullopt;
        }
        const std::uint16_t chk = Util::u16(in, 6);
        if (pk4Checksum(in) == chk)
        {
            return in; // stored unencrypted
        }
        const std::uint32_t pid = Util::u32(in, 0);
        Bytes blocks;
        std::uint32_t seed = chk;
        for (std::size_t i = 0; i < 64; i++)
        {
            seed = seed * 0x41C64E6D + 0x6073;
            Util::put16(blocks, static_cast<std::uint16_t>(Util::u16(in, 8 + 2 * i) ^ (seed >> 16)));
        }
        const unsigned sv = ((pid >> 13) & 31) % 24;
        Bytes out = Util::slice(in, 0, 8);
        for (unsigned b = 0; b < 4; b++)
        {
            const unsigned src = blockPosition[sv * 4 + b];
            out.insert(out.end(), blocks.begin() + src * 32, blocks.begin() + src * 32 + 32);
        }
        out.insert(out.end(), in.begin() + 0x88, in.end());
        if (pk4Checksum(out) != chk)
        {
            return std::nullopt;
        }
        return out;
    }

    Bytes pcdToMyg(const Bytes &pcd)
    {
        Bytes out = Util::slice(pcd, 0x104, mygHeader);
        out.insert(out.end(), pcd.begin(), pcd.end());
        return out;
    }

    std::uint32_t g5Mask(const std::vector<std::string> &names)
    {
        std::uint32_t mask = 0;
        for (const auto &b : g5GameBits)
        {
            if (std::find(names.begin(), names.end(), b.game) != names.end())
            {
                mask |= b.bit;
            }
        }
        return mask ? mask : g5All;
    }

    Bytes buildWc5full(const Bytes &pgf, const std::vector<std::string> &names, const std::string &lang, const std::string &text)
    {
        Bytes out = canonicalPgf(pgf);
        Util::put32(out, g5Mask(names));
        // Download text as UTF-16LE (the reference's default sentence; ASCII only here), 0xFFFE = newline.
        std::string desc = text.empty() ? "No description available." : text;
        Bytes raw;
        for (std::size_t i = 0; i < desc.size(); i++)
        {
            if (desc[i] == '\r' && i + 1 < desc.size() && desc[i + 1] == '\n')
            {
                continue;
            }
            Util::put16(raw, desc[i] == '\n' ? 0xFFFE : static_cast<std::uint8_t>(desc[i]));
        }
        raw.resize(std::min<std::size_t>(raw.size(), 0x2CA - 0xD0 - 2));
        out.insert(out.end(), raw.begin(), raw.end());
        out.resize(0x2CA, 0xFF);
        const int id = languageId(lang);
        out.push_back(0x00);
        out.push_back(static_cast<std::uint8_t>(id ? id : 2));
        out.push_back(0x00);
        out.push_back(0x00);
        Util::put16(out, crc16Ccitt(out));
        return out;
    }

    std::string acceptedExtensions()
    {
        return ".myg .pcd .wc4 .pgf .wc5 .wc5full .bin";
    }

    std::string formatFor(const std::string &filename)
    {
        const std::string l = lower(filename);
        auto ends = [&](const std::string &ext) { return l.size() >= ext.size() && l.compare(l.size() - ext.size(), ext.size(), ext) == 0; };
        if (ends(".wc5full"))
            return "wc5full";
        if (ends(".bin"))
            return "wc5full"; // AltWFC / DLS1-Files name Gen 5 distribution files *.bin
        for (const char *ext : { "myg", "pcd", "wc4", "pgt", "pgf", "wc5" })
        {
            if (ends(std::string(".") + ext))
                return ext;
        }
        return {};
    }

    ParseResult parse(const std::string &filename, const Bytes &data)
    {
        const std::string fmt = formatFor(filename);
        if (fmt.empty())
        {
            const auto dot = filename.rfind('.');
            const std::string ext = dot == std::string::npos ? "no extension" : filename.substr(dot);
            return { std::nullopt, "not an event file (" + ext + "); accepted: " + acceptedExtensions() };
        }
        const std::size_t want = expectedSize(fmt);
        if (data.size() != want)
        {
            std::string hint;
            for (const char *other : { "myg", "pcd", "wc4", "pgt", "pgf", "wc5", "wc5full" })
            {
                if (expectedSize(other) == data.size() && other != fmt)
                {
                    hint = std::string(" (that is the size of a .") + other + ")";
                    break;
                }
            }
            return { std::nullopt, "a ." + fmt + " file is " + std::to_string(want) + " bytes; this one is " + std::to_string(data.size())
                         + " bytes" + hint };
        }
        try
        {
            if (fmt == "myg" || fmt == "pcd" || fmt == "wc4" || fmt == "pgt")
            {
                return { parseGen4(data, fmt), {} };
            }
            return { parseGen5(data, fmt), {} };
        }
        catch (const Rejected &r)
        {
            return { std::nullopt, r.reason };
        }
    }

    Bytes payload(const std::string &fmt, const Bytes &data, const std::vector<std::string> &names, const std::string &lang)
    {
        if (fmt == "myg" || fmt == "wc5full")
            return data;
        if (fmt == "pcd" || fmt == "wc4")
            return pcdToMyg(data);
        if (fmt == "pgf" || fmt == "wc5")
            return buildWc5full(data, names, lang);
        return {};
    }

    std::string whyNotCompatible(const Parsed &parsed, const Game &game)
    {
        if (parsed.gen != game.gen)
        {
            return "this is a Gen " + std::to_string(parsed.gen) + " event; " + game.code + " is a Gen " + std::to_string(game.gen)
                + " game (" + game.game + ")";
        }
        if (std::find(parsed.games.begin(), parsed.games.end(), game.game) == parsed.games.end())
        {
            return "the card can only be received by " + join(parsed.games, ", ") + ", not " + game.game;
        }
        if (parsed.langs && std::find(parsed.langs->begin(), parsed.langs->end(), game.lang) == parsed.langs->end())
        {
            return "the file is restricted to " + join(*parsed.langs, "/") + " games; " + game.code + " is " + game.lang;
        }
        return {};
    }
}
