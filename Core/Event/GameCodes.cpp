/*
 * This file is part of PokeGiftPlus.
 */

#include "GameCodes.hpp"
#include <cctype>

namespace Event
{
    const std::vector<GameInfo> &games()
    {
        static const std::vector<GameInfo> table = {
            { "ADA", "Diamond", 4 },   { "APA", "Pearl", 4 }, { "CPU", "Platinum", 4 },
            { "IPK", "HeartGold", 4 }, { "IPG", "SoulSilver", 4 }, { "IRB", "Black", 5 },
            { "IRA", "White", 5 },     { "IRE", "Black 2", 5 },  { "IRD", "White 2", 5 },
        };
        return table;
    }

    std::string shippedLanguages(int gen)
    {
        // Gen 4 English is E (no P code in AltWFC's DLS1 data); Gen 5 English is O.
        return gen == 4 ? "JEFDISK" : "JOFDISK";
    }

    std::vector<std::string> knownCodes()
    {
        std::vector<std::string> codes;
        for (const auto &g : games())
        {
            for (char c : shippedLanguages(g.gen))
            {
                codes.push_back(g.prefix + c);
            }
        }
        return codes;
    }

    std::string languageTag(char letter)
    {
        switch (std::toupper(static_cast<unsigned char>(letter)))
        {
        case 'J':
            return "ja";
        case 'E':
        case 'P':
        case 'O':
            return "en";
        case 'F':
            return "fr";
        case 'D':
            return "de";
        case 'I':
            return "it";
        case 'S':
            return "es";
        case 'K':
            return "ko";
        default:
            return {};
        }
    }

    std::string languageName(char letter)
    {
        switch (std::toupper(static_cast<unsigned char>(letter)))
        {
        case 'J':
            return "Japanese";
        case 'E':
            return "English (Americas)";
        case 'P':
            return "English (Europe)";
        case 'O':
            return "English (international)";
        case 'F':
            return "French";
        case 'D':
            return "German";
        case 'I':
            return "Italian";
        case 'S':
            return "Spanish";
        case 'K':
            return "Korean";
        default:
            return {};
        }
    }

    std::optional<Game> parseCode(const std::string &raw)
    {
        if (raw.size() != 4)
        {
            return std::nullopt;
        }
        std::string code;
        for (char c : raw)
        {
            code += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        const std::string lang = languageTag(code[3]);
        if (lang.empty())
        {
            return std::nullopt;
        }
        for (const auto &g : games())
        {
            if (code.compare(0, 3, g.prefix) == 0)
            {
                return Game { code, g.name, g.gen, lang };
            }
        }
        return std::nullopt;
    }

    char attrLetter(const std::string &lang)
    {
        if (lang == "ja")
            return 'J';
        if (lang == "fr")
            return 'F';
        if (lang == "de")
            return 'G';
        if (lang == "it")
            return 'I';
        if (lang == "es")
            return 'S';
        if (lang == "ko")
            return 'K';
        return 'E';
    }

    int languageId(const std::string &lang)
    {
        if (lang == "ja")
            return 1;
        if (lang == "en")
            return 2;
        if (lang == "fr")
            return 3;
        if (lang == "it")
            return 4;
        if (lang == "de")
            return 5;
        if (lang == "es")
            return 7;
        if (lang == "ko")
            return 8;
        return 0;
    }

    std::string languageFromId(int id)
    {
        switch (id)
        {
        case 1:
            return "ja";
        case 2:
            return "en";
        case 3:
            return "fr";
        case 4:
            return "it";
        case 5:
            return "de";
        case 7:
            return "es";
        case 8:
            return "ko";
        default:
            return {};
        }
    }
}
