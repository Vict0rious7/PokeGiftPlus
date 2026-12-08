/*
 * This file is part of PokeGiftPlus.
 * Mystery Gift file formats: parse, validate, convert to what DLS1 serves.
 * Port of the Python reference (NDS-mystery-gift, server/mg/formats.py), checked by Test/Vectors/formats.json.
 * Sources: PKHeX (PCD, PGT, PGF, WC5Full; GPL-3.0) and AdmiralCurtiss/MysteryGiftConvert (MIT).
 *
 * Gen 4
 *   .pcd / .wc4  856 B  wonder card = PGT (260 B gift) + card data (title, games, card id, text)
 *   .myg         936 B  DLS1 file = pcd[0x104:0x154] (80 B) + the 856-byte pcd
 *   .pgt         260 B  gift only, no card: cannot be served over Wi-Fi (rejected)
 * Gen 5
 *   .pgf / .wc5  204 B  wonder card
 *   .wc5full     720 B  DLS1 file (also *.bin) = pgf + version mask + download text + language + CRC-16
 */

#ifndef EVENT_FORMATS_HPP
#define EVENT_FORMATS_HPP

#include <Core/Event/GameCodes.hpp>
#include <Core/Util/Bytes.hpp>
#include <optional>

namespace Event
{
    constexpr std::size_t pcdSize = 856;
    constexpr std::size_t pgtSize = 260;
    constexpr std::size_t mygSize = 936;
    constexpr std::size_t mygHeader = 0x50;
    constexpr std::size_t pgfSize = 204;
    constexpr std::size_t wc5fullSize = 720;

    struct Content
    {
        std::string kind; // "pokemon" | "item" | "other"
        std::optional<int> species;
        std::optional<int> item;
        std::string label; // "Pokémon", "Item", "Secret Key"...
    };

    struct Parsed
    {
        std::string format; // myg pcd wc4 pgf wc5 wc5full
        int gen = 0;
        std::string title;
        std::optional<int> cardId;
        Content content;
        std::vector<std::string> games; // game names, table order
        std::optional<std::vector<std::string>> langs; // language tags the file is restricted to
        std::string payloadSha1; // identity of the gift itself, to spot the same gift in two formats
        std::string downloadText; // wc5full only
    };

    struct ParseResult
    {
        std::optional<Parsed> parsed;
        std::string reason; // plain sentence when rejected
    };

    // Format for a filename by extension ("myg", ..., "wc5full" for .wc5full and .bin), empty if not an event file.
    std::string formatFor(const std::string &filename);
    // Extensions accepted, for messages: ".myg .pcd .wc4 .pgf .wc5 .wc5full .bin"
    std::string acceptedExtensions();
    ParseResult parse(const std::string &filename, const Bytes &data);

    // Bytes served on DLS1 "contents" for a stored file and the requesting game's language.
    Bytes payload(const std::string &format, const Bytes &data, const std::vector<std::string> &games, const std::string &lang);
    // Can this event be armed for this game? Empty = yes, else the plain reason.
    std::string whyNotCompatible(const Parsed &parsed, const Game &game);

    Bytes pcdToMyg(const Bytes &pcd);
    Bytes buildWc5full(const Bytes &pgf, const std::vector<std::string> &games, const std::string &lang, const std::string &text = {});
    std::uint32_t g5Mask(const std::vector<std::string> &games);
    std::uint16_t crc16Ccitt(const Bytes &data);
    // Decrypted PK4 (species at 0x08), or nullopt if the checksum never matches.
    std::optional<Bytes> decryptPk4(const Bytes &pk);
}

#endif
