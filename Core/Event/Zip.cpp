/*
 * This file is part of PokeGiftPlus.
 * The inflate follows the structure of Mark Adler's puff.c (zlib licence): canonical Huffman tables decoded
 * one bit at a time, which is plenty for event packs of a few hundred kilobytes.
 */

#include "Zip.hpp"
#include <array>

namespace Event
{
    namespace
    {
        constexpr int maxBits = 15;

        struct Huffman
        {
            std::array<short, maxBits + 1> count {};
            std::array<short, 288> symbol {};
        };

        struct Error
        {
        };

        class Inflater
        {
        public:
            Inflater(const Bytes &in, std::size_t maxSize) : in_(in), maxSize_(maxSize)
            {
            }

            Bytes run()
            {
                int last;
                do
                {
                    last = bits(1);
                    const int type = bits(2);
                    if (type == 0)
                        stored();
                    else if (type == 1)
                        fixed();
                    else if (type == 2)
                        dynamic();
                    else
                        throw Error {};
                } while (!last);
                return out_;
            }

        private:
            int bits(int need)
            {
                long val = bitBuf_;
                while (bitCount_ < need)
                {
                    if (pos_ >= in_.size())
                        throw Error {};
                    val |= static_cast<long>(in_[pos_++]) << bitCount_;
                    bitCount_ += 8;
                }
                bitBuf_ = static_cast<int>(val >> need);
                bitCount_ -= need;
                return static_cast<int>(val & ((1L << need) - 1));
            }

            void put(std::uint8_t b)
            {
                if (out_.size() >= maxSize_)
                    throw Error {};
                out_.push_back(b);
            }

            void stored()
            {
                bitBuf_ = 0;
                bitCount_ = 0;
                if (pos_ + 4 > in_.size())
                    throw Error {};
                const unsigned len = in_[pos_] | (in_[pos_ + 1] << 8);
                const unsigned nlen = in_[pos_ + 2] | (in_[pos_ + 3] << 8);
                pos_ += 4;
                if (len != (~nlen & 0xFFFF) || pos_ + len > in_.size())
                    throw Error {};
                for (unsigned i = 0; i < len; i++)
                    put(in_[pos_++]);
            }

            int decode(const Huffman &h)
            {
                int code = 0, first = 0, index = 0;
                for (int len = 1; len <= maxBits; len++)
                {
                    code |= bits(1);
                    const int count = h.count[static_cast<std::size_t>(len)];
                    if (code - count < first)
                        return h.symbol[static_cast<std::size_t>(index + (code - first))];
                    index += count;
                    first += count;
                    first <<= 1;
                    code <<= 1;
                }
                throw Error {};
            }

            static int construct(Huffman &h, const short *length, int n)
            {
                h.count.fill(0);
                for (int s = 0; s < n; s++)
                    h.count[static_cast<std::size_t>(length[s])]++;
                if (h.count[0] == n)
                    return 0;
                int left = 1;
                for (int len = 1; len <= maxBits; len++)
                {
                    left <<= 1;
                    left -= h.count[static_cast<std::size_t>(len)];
                    if (left < 0)
                        return left;
                }
                std::array<short, maxBits + 1> offs {};
                for (int len = 1; len < maxBits; len++)
                    offs[static_cast<std::size_t>(len + 1)] = static_cast<short>(offs[static_cast<std::size_t>(len)] + h.count[static_cast<std::size_t>(len)]);
                for (int s = 0; s < n; s++)
                    if (length[s] != 0)
                        h.symbol[static_cast<std::size_t>(offs[static_cast<std::size_t>(length[s])]++)] = static_cast<short>(s);
                return left;
            }

            void codes(const Huffman &lencode, const Huffman &distcode)
            {
                static const short lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
                static const short lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
                static const short dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
                static const short dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
                int symbol;
                do
                {
                    symbol = decode(lencode);
                    if (symbol < 0)
                        throw Error {};
                    if (symbol < 256)
                    {
                        put(static_cast<std::uint8_t>(symbol));
                    }
                    else if (symbol > 256)
                    {
                        symbol -= 257;
                        if (symbol >= 29)
                            throw Error {};
                        const int len = lbase[symbol] + bits(lext[symbol]);
                        const int ds = decode(distcode);
                        if (ds < 0 || ds >= 30)
                            throw Error {};
                        const std::size_t dist = static_cast<std::size_t>(dbase[ds] + bits(dext[ds]));
                        if (dist > out_.size())
                            throw Error {};
                        for (int i = 0; i < len; i++)
                            put(out_[out_.size() - dist]);
                    }
                } while (symbol != 256);
            }

            void fixed()
            {
                static Huffman lencode, distcode;
                static bool built = false;
                if (!built)
                {
                    short lengths[288];
                    int s = 0;
                    for (; s < 144; s++)
                        lengths[s] = 8;
                    for (; s < 256; s++)
                        lengths[s] = 9;
                    for (; s < 280; s++)
                        lengths[s] = 7;
                    for (; s < 288; s++)
                        lengths[s] = 8;
                    construct(lencode, lengths, 288);
                    for (s = 0; s < 30; s++)
                        lengths[s] = 5;
                    construct(distcode, lengths, 30);
                    built = true;
                }
                codes(lencode, distcode);
            }

            void dynamic()
            {
                static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
                short lengths[320] = {};
                const int nlen = bits(5) + 257;
                const int ndist = bits(5) + 1;
                const int ncode = bits(4) + 4;
                if (nlen > 286 || ndist > 30)
                    throw Error {};
                int index = 0;
                for (; index < ncode; index++)
                    lengths[order[index]] = static_cast<short>(bits(3));
                for (; index < 19; index++)
                    lengths[order[index]] = 0;
                Huffman lencode, distcode;
                if (construct(lencode, lengths, 19) != 0)
                    throw Error {};
                index = 0;
                while (index < nlen + ndist)
                {
                    int symbol = decode(lencode);
                    if (symbol < 16)
                    {
                        lengths[index++] = static_cast<short>(symbol);
                    }
                    else
                    {
                        short len = 0;
                        if (symbol == 16)
                        {
                            if (index == 0)
                                throw Error {};
                            len = lengths[index - 1];
                            symbol = 3 + bits(2);
                        }
                        else if (symbol == 17)
                            symbol = 3 + bits(3);
                        else
                            symbol = 11 + bits(7);
                        if (index + symbol > nlen + ndist)
                            throw Error {};
                        while (symbol--)
                            lengths[index++] = len;
                    }
                }
                if (lengths[256] == 0)
                    throw Error {};
                int err = construct(lencode, lengths, nlen);
                if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1))
                    throw Error {};
                err = construct(distcode, lengths + nlen, ndist);
                if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1))
                    throw Error {};
                codes(lencode, distcode);
            }

            const Bytes &in_;
            std::size_t maxSize_;
            std::size_t pos_ = 0;
            int bitBuf_ = 0;
            int bitCount_ = 0;
            Bytes out_;
        };

        std::uint32_t le32(const Bytes &b, std::size_t o)
        {
            return Util::u32(b, o);
        }
    }

    std::optional<Bytes> inflate(const Bytes &in, std::size_t maxSize)
    {
        try
        {
            return Inflater(in, maxSize).run();
        }
        catch (const Error &)
        {
            return std::nullopt;
        }
    }

    std::uint32_t crc32(const Bytes &data)
    {
        std::uint32_t crc = 0xFFFFFFFF;
        for (auto b : data)
        {
            crc ^= b;
            for (int i = 0; i < 8; i++)
                crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
        }
        return ~crc;
    }

    std::optional<std::vector<ZipEntry>> readZip(const Bytes &zip, std::string &error, std::size_t maxEntrySize)
    {
        // End of central directory: last 22 bytes + up to 64 KiB of comment.
        std::size_t eocd = std::string::npos;
        if (zip.size() >= 22)
        {
            const std::size_t stop = zip.size() > 22 + 65535 ? zip.size() - 22 - 65535 : 0;
            for (std::size_t i = zip.size() - 22 + 1; i-- > stop;)
            {
                if (le32(zip, i) == 0x06054b50)
                {
                    eocd = i;
                    break;
                }
            }
        }
        if (eocd == std::string::npos)
        {
            error = "not a zip file";
            return std::nullopt;
        }
        const unsigned total = Util::u16(zip, eocd + 10);
        std::size_t p = le32(zip, eocd + 16);
        std::vector<ZipEntry> entries;
        for (unsigned n = 0; n < total; n++)
        {
            if (p + 46 > zip.size() || le32(zip, p) != 0x02014b50)
            {
                error = "the zip's directory is damaged";
                return std::nullopt;
            }
            const unsigned flags = Util::u16(zip, p + 8);
            const unsigned method = Util::u16(zip, p + 10);
            const std::uint32_t crc = le32(zip, p + 16);
            const std::uint32_t csize = le32(zip, p + 20);
            const std::uint32_t usize = le32(zip, p + 24);
            const unsigned nameLen = Util::u16(zip, p + 28);
            const unsigned extraLen = Util::u16(zip, p + 30);
            const unsigned commentLen = Util::u16(zip, p + 32);
            const std::size_t local = le32(zip, p + 42);
            if (p + 46 + nameLen > zip.size())
            {
                error = "the zip's directory is damaged";
                return std::nullopt;
            }
            ZipEntry e;
            e.name.assign(zip.begin() + static_cast<long>(p + 46), zip.begin() + static_cast<long>(p + 46 + nameLen));
            p += 46 + nameLen + extraLen + commentLen;
            if (!e.name.empty() && e.name.back() == '/')
            {
                continue; // folder
            }
            if (flags & 1)
            {
                e.error = "encrypted in the zip";
            }
            else if (usize > maxEntrySize)
            {
                e.error = "too large to be an event file";
            }
            else if (local + 30 > zip.size() || le32(zip, local) != 0x04034b50)
            {
                e.error = "damaged in the zip";
            }
            else
            {
                const std::size_t start = local + 30 + Util::u16(zip, local + 26) + Util::u16(zip, local + 28);
                if (start + csize > zip.size())
                {
                    e.error = "damaged in the zip";
                }
                else
                {
                    const Bytes raw = Util::slice(zip, start, csize);
                    std::optional<Bytes> data;
                    if (method == 0)
                        data = raw;
                    else if (method == 8)
                        data = inflate(raw, maxEntrySize);
                    if (method != 0 && method != 8)
                        e.error = "compressed with a method this app can't read";
                    else if (!data || data->size() != usize || crc32(*data) != crc)
                        e.error = "damaged in the zip";
                    else
                        e.data = std::move(*data);
                }
            }
            entries.push_back(std::move(e));
        }
        return entries;
    }
}
