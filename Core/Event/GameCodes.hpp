/*
 * This file is part of PokeGiftPlus.
 * Game codes: the 4 characters a DS game sends as gamecd (3-char game prefix + 1 language char).
 * Same table as the Python reference (NDS-mystery-gift, server/mg/games.py) and docs/DESIGN.md.
 */

#ifndef EVENT_GAMECODES_HPP
#define EVENT_GAMECODES_HPP

#include <optional>
#include <string>
#include <vector>

namespace Event
{
    struct Game
    {
        std::string code; // "CPUF"
        std::string game; // "Platinum"
        int gen = 0; // 4 or 5
        std::string lang; // "fr"
    };

    struct GameInfo
    {
        std::string prefix; // "CPU"
        std::string name; // "Platinum"
        int gen;
    };

    // The nine games, in display order (Gen 4 first).
    const std::vector<GameInfo> &games();
    // Language chars each gen shipped with (Gen 4 "JEFDISK", Gen 5 "JOFDISK").
    std::string shippedLanguages(int gen);
    // Every code a game shipped with, in table order.
    std::vector<std::string> knownCodes();

    // The Game for a 4-char code (case-insensitive), or nullopt if the prefix or language is unknown.
    std::optional<Game> parseCode(const std::string &code);

    // "fr" for 'F'; empty if unknown.
    std::string languageTag(char letter);
    // Language name in English for the code's 4th char: 'F' -> "French", 'E' -> "English (Americas)".
    std::string languageName(char letter);
    // Gen 5 DLS1 attr1 letter for a language tag (German is 'G' there).
    char attrLetter(const std::string &lang);
    // Gen 5 language byte (PKHeX LanguageID) and back.
    int languageId(const std::string &lang);
    std::string languageFromId(int id);
}

#endif
