/*
 * This file is part of PokeGiftPlus.
 */

#include "Sha1.hpp"

namespace Util
{
    namespace
    {
        std::uint32_t rol(std::uint32_t v, int n)
        {
            return (v << n) | (v >> (32 - n));
        }
    }

    Bytes sha1(const Bytes &data)
    {
        std::uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
        Bytes msg = data;
        const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8;
        msg.push_back(0x80);
        while (msg.size() % 64 != 56)
        {
            msg.push_back(0);
        }
        for (int i = 7; i >= 0; i--)
        {
            msg.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
        }
        for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64)
        {
            std::uint32_t w[80];
            for (int i = 0; i < 16; i++)
            {
                const std::size_t o = chunk + 4 * static_cast<std::size_t>(i);
                w[i] = static_cast<std::uint32_t>(msg[o]) << 24 | static_cast<std::uint32_t>(msg[o + 1]) << 16
                    | static_cast<std::uint32_t>(msg[o + 2]) << 8 | msg[o + 3];
            }
            for (int i = 16; i < 80; i++)
            {
                w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            }
            std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
            for (int i = 0; i < 80; i++)
            {
                std::uint32_t f, k;
                if (i < 20)
                {
                    f = (b & c) | (~b & d);
                    k = 0x5A827999;
                }
                else if (i < 40)
                {
                    f = b ^ c ^ d;
                    k = 0x6ED9EBA1;
                }
                else if (i < 60)
                {
                    f = (b & c) | (b & d) | (c & d);
                    k = 0x8F1BBCDC;
                }
                else
                {
                    f = b ^ c ^ d;
                    k = 0xCA62C1D6;
                }
                const std::uint32_t t = rol(a, 5) + f + e + k + w[i];
                e = d;
                d = c;
                c = rol(b, 30);
                b = a;
                a = t;
            }
            h[0] += a;
            h[1] += b;
            h[2] += c;
            h[3] += d;
            h[4] += e;
        }
        Bytes out;
        for (auto v : h)
        {
            for (int i = 3; i >= 0; i--)
            {
                out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
            }
        }
        return out;
    }

    std::string sha1Hex(const Bytes &data)
    {
        return toHex(sha1(data));
    }
}
