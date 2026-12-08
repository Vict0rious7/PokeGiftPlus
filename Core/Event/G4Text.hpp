/*
 * This file is part of PokeGiftPlus.
 * Text in event files: Gen 4 glyph indices (character table from PKHeX) and Gen 5 UTF-16LE, decoded to UTF-8.
 */

#ifndef EVENT_G4TEXT_HPP
#define EVENT_G4TEXT_HPP

#include <Core/Util/Bytes.hpp>

namespace Event
{
    // Gen 4 string: stops at 0xFFFF, 0xFFFE and 0xE000 are line breaks; maxChars < 0 = no limit. Trimmed like Python's strip().
    std::string decodeG4(const Bytes &data, int maxChars = -1);
    // Gen 5 string (UTF-16LE): stops at 0xFFFF or 0x0000, 0xFFFE is a line break. Trimmed.
    std::string decodeG5(const Bytes &data);
    // Strips Unicode whitespace at both ends of a UTF-32 string (same set as Python's str.strip()).
    std::u32string stripUnicode(const std::u32string &s);
    std::string toUtf8(const std::u32string &s);
}

#endif
