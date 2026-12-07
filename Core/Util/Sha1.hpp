/*
 * This file is part of PokeGiftPlus.
 * SHA-1 (FIPS 180-4), for file identity only (dedupe, stored names), not for security.
 */

#ifndef UTIL_SHA1_HPP
#define UTIL_SHA1_HPP

#include <Core/Util/Bytes.hpp>

namespace Util
{
    Bytes sha1(const Bytes &data);
    std::string sha1Hex(const Bytes &data);
}

#endif
