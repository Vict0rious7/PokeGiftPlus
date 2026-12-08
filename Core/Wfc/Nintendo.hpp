/*
 * This file is part of PokeGiftPlus.
 * Nintendo's form encoding used by NAS (/ac, /pr) and DLS1 (/download): k=v&k=v where every value is base64
 * with three characters swapped ('+' -> '.', '/' -> '-', '=' -> '*'). Port of the reference's nintendo.py.
 */

#ifndef WFC_NINTENDO_HPP
#define WFC_NINTENDO_HPP

#include <Core/Util/Bytes.hpp>
#include <map>
#include <optional>
#include <utility>

namespace Wfc
{
    using Params = std::map<std::string, std::string>; // values are raw bytes (latin-1), as decoded

    std::string b64encode(const std::string &value);
    // Also accepts AltWFC's variants ('>' and '?'); nullopt if not valid base64.
    std::optional<std::string> b64decode(const std::string &value);
    // Undecodable values are kept raw.
    Params parseBody(const std::string &raw);
    // k=<nintendo b64>&..., no trailing CRLF (v1, proven on hardware).
    std::string formatBody(const std::vector<std::pair<std::string, std::string>> &pairs);
}

#endif
