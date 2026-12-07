/*
 * This file is part of PokeGiftPlus.
 * Standard base64 (RFC 4648), strict decoding.
 */

#ifndef UTIL_BASE64_HPP
#define UTIL_BASE64_HPP

#include <Core/Util/Bytes.hpp>
#include <optional>

namespace Util
{
    std::string base64Encode(const Bytes &data);
    // Returns nullopt unless the input is valid padded base64 (like Python's b64decode(validate=True)).
    std::optional<Bytes> base64Decode(const std::string &text);
}

#endif
