/*
 * This file is part of PokeGiftPlus.
 */

#include "Base64.hpp"

namespace Util
{
    namespace
    {
        const char *const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        int value(char c)
        {
            if (c >= 'A' && c <= 'Z')
                return c - 'A';
            if (c >= 'a' && c <= 'z')
                return c - 'a' + 26;
            if (c >= '0' && c <= '9')
                return c - '0' + 52;
            if (c == '+')
                return 62;
            if (c == '/')
                return 63;
            return -1;
        }
    }

    std::string base64Encode(const Bytes &data)
    {
        std::string out;
        std::size_t i = 0;
        for (; i + 2 < data.size(); i += 3)
        {
            const std::uint32_t v = data[i] << 16 | data[i + 1] << 8 | data[i + 2];
            out += alphabet[v >> 18];
            out += alphabet[(v >> 12) & 63];
            out += alphabet[(v >> 6) & 63];
            out += alphabet[v & 63];
        }
        if (data.size() - i == 1)
        {
            const std::uint32_t v = data[i] << 16;
            out += alphabet[v >> 18];
            out += alphabet[(v >> 12) & 63];
            out += "==";
        }
        else if (data.size() - i == 2)
        {
            const std::uint32_t v = data[i] << 16 | data[i + 1] << 8;
            out += alphabet[v >> 18];
            out += alphabet[(v >> 12) & 63];
            out += alphabet[(v >> 6) & 63];
            out += '=';
        }
        return out;
    }

    std::optional<Bytes> base64Decode(const std::string &text)
    {
        if (text.size() % 4 != 0)
        {
            return std::nullopt;
        }
        Bytes out;
        for (std::size_t i = 0; i < text.size(); i += 4)
        {
            const bool last = i + 4 == text.size();
            int v[4];
            int pad = 0;
            for (int j = 0; j < 4; j++)
            {
                const char c = text[i + static_cast<std::size_t>(j)];
                if (c == '=' && last && j >= 2)
                {
                    v[j] = 0;
                    pad++;
                    continue;
                }
                if (pad > 0)
                {
                    return std::nullopt; // data after padding
                }
                v[j] = value(c);
                if (v[j] < 0)
                {
                    return std::nullopt;
                }
            }
            const std::uint32_t n = static_cast<std::uint32_t>(v[0] << 18 | v[1] << 12 | v[2] << 6 | v[3]);
            out.push_back(static_cast<std::uint8_t>(n >> 16));
            if (pad < 2)
                out.push_back(static_cast<std::uint8_t>(n >> 8));
            if (pad < 1)
                out.push_back(static_cast<std::uint8_t>(n));
        }
        return out;
    }
}
