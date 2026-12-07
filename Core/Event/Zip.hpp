/*
 * This file is part of PokeGiftPlus.
 * Reads the files of a .zip (stored or deflated), so event packs can be imported as they are downloaded.
 */

#ifndef EVENT_ZIP_HPP
#define EVENT_ZIP_HPP

#include <Core/Util/Bytes.hpp>
#include <optional>

namespace Event
{
    struct ZipEntry
    {
        std::string name; // path inside the zip, '/' separated
        Bytes data; // empty with error set if this entry couldn't be read
        std::string error;
    };

    // Every file entry (folders skipped), or nullopt with error if this isn't a zip.
    // Entries over maxEntrySize bytes are listed with an error instead of being inflated.
    std::optional<std::vector<ZipEntry>> readZip(const Bytes &zip, std::string &error, std::size_t maxEntrySize = 16 * 1024 * 1024);
    // Raw DEFLATE (RFC 1951) decoder; nullopt if the stream is invalid or grows beyond maxSize.
    std::optional<Bytes> inflate(const Bytes &in, std::size_t maxSize);
    std::uint32_t crc32(const Bytes &data);
}

#endif
