/*
 * This file is part of PokeGiftPlus.
 * Port of the Python reference's g4text.py and formats._utf16 (NDS-mystery-gift, server/mg).
 */

#include "G4Text.hpp"

namespace Event
{
    namespace
    {
#include "G4TextTable.inc"

        bool isSpace(char32_t c)
        {
            return (c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680
                || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
        }

        // Gen 4 / Gen 5 private glyphs for the gender symbols.
        char32_t genderFix(char32_t c)
        {
            if (c == 0x246D)
                return 0x2642;
            if (c == 0x246E)
                return 0x2640;
            return c;
        }
    }

    std::u32string stripUnicode(const std::u32string &s)
    {
        std::size_t a = 0;
        std::size_t b = s.size();
        while (a < b && isSpace(s[a]))
            a++;
        while (b > a && isSpace(s[b - 1]))
            b--;
        return s.substr(a, b - a);
    }

    std::string toUtf8(const std::u32string &s)
    {
        std::string out;
        for (char32_t c : s)
        {
            Util::appendUtf8(out, c);
        }
        return out;
    }

    std::string decodeG4(const Bytes &data, int maxChars)
    {
        std::u32string out;
        const std::size_t intSize = sizeof(tableInt) / sizeof(tableInt[0]);
        const std::size_t korSize = sizeof(tableKor) / sizeof(tableKor[0]);
        for (std::size_t n = 0; n + 1 < data.size(); n += 2)
        {
            if (maxChars >= 0 && static_cast<int>(out.size()) >= maxChars)
            {
                break;
            }
            const unsigned v = data[n] | (data[n + 1] << 8);
            if (v == 0xFFFF)
            {
                break;
            }
            // 0xFFFE, and 0xE000 (the games' own line break, seen in real cards such as HGSS "Lock Capsule"), are line breaks.
            if (v == 0xFFFE || v == 0xE000)
            {
                out += U'\n';
                continue;
            }
            char32_t ch = 0;
            if (v < intSize)
            {
                ch = tableInt[v];
            }
            else if (v >= korStart && v - korStart < korSize)
            {
                ch = tableKor[v - korStart];
            }
            if (ch == 0)
            {
                if (v == 0)
                {
                    break;
                }
                continue;
            }
            out += genderFix(ch);
        }
        return toUtf8(stripUnicode(out));
    }

    std::string decodeG5(const Bytes &data)
    {
        std::u32string out;
        for (std::size_t n = 0; n + 1 < data.size(); n += 2)
        {
            const unsigned v = data[n] | (data[n + 1] << 8);
            if (v == 0xFFFF || v == 0x0000)
            {
                break;
            }
            if (v == 0xFFFE)
            {
                out += U'\n';
            }
            else if (v >= 0xD800 && v <= 0xDFFF)
            {
                out += U'�';
            }
            else
            {
                out += genderFix(v);
            }
        }
        return toUtf8(stripUnicode(out));
    }
}
