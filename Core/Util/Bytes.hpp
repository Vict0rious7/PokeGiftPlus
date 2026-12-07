/*
 * This file is part of PokeGiftPlus.
 * Little-endian reads and writes on byte vectors.
 */

#ifndef UTIL_BYTES_HPP
#define UTIL_BYTES_HPP

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

namespace Util
{
    inline std::uint16_t u16(const Bytes &b, std::size_t o)
    {
        return static_cast<std::uint16_t>(b[o] | (b[o + 1] << 8));
    }

    inline std::uint32_t u32(const Bytes &b, std::size_t o)
    {
        return static_cast<std::uint32_t>(b[o]) | (static_cast<std::uint32_t>(b[o + 1]) << 8)
            | (static_cast<std::uint32_t>(b[o + 2]) << 16) | (static_cast<std::uint32_t>(b[o + 3]) << 24);
    }

    inline void put16(Bytes &b, std::uint16_t v)
    {
        b.push_back(static_cast<std::uint8_t>(v));
        b.push_back(static_cast<std::uint8_t>(v >> 8));
    }

    inline void put32(Bytes &b, std::uint32_t v)
    {
        for (int i = 0; i < 4; i++)
        {
            b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        }
    }

    inline Bytes slice(const Bytes &b, std::size_t from, std::size_t size)
    {
        if (from >= b.size())
        {
            return {};
        }
        size = std::min(size, b.size() - from);
        return Bytes(b.begin() + static_cast<long>(from), b.begin() + static_cast<long>(from + size));
    }

    inline Bytes toBytes(const std::string &s)
    {
        return Bytes(s.begin(), s.end());
    }

    inline std::string toString(const Bytes &b)
    {
        return std::string(b.begin(), b.end());
    }

    inline std::string toHex(const Bytes &b)
    {
        static const char *digits = "0123456789abcdef";
        std::string s;
        s.reserve(b.size() * 2);
        for (auto c : b)
        {
            s += digits[c >> 4];
            s += digits[c & 15];
        }
        return s;
    }

    inline Bytes fromHex(const std::string &s)
    {
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return 0;
        };
        Bytes b;
        b.reserve(s.size() / 2);
        for (std::size_t i = 0; i + 1 < s.size(); i += 2)
        {
            b.push_back(static_cast<std::uint8_t>(nibble(s[i]) << 4 | nibble(s[i + 1])));
        }
        return b;
    }

    // Appends one Unicode code point to a UTF-8 string.
    inline void appendUtf8(std::string &out, char32_t c)
    {
        if (c < 0x80)
        {
            out += static_cast<char>(c);
        }
        else if (c < 0x800)
        {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }

    // Trims ASCII whitespace (and newlines) at both ends, like Python's str.strip().
    inline std::string trim(const std::string &s)
    {
        const char *ws = " \t\r\n\v\f";
        auto a = s.find_first_not_of(ws);
        if (a == std::string::npos)
        {
            return {};
        }
        auto b = s.find_last_not_of(ws);
        return s.substr(a, b - a + 1);
    }
}

#endif
