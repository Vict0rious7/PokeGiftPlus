/*
 * This file is part of PokeGiftPlus.
 * MD5 (RFC 1321): GameSpy login proofs and Friend Code checksums need it. Not for security.
 */

#ifndef UTIL_MD5_HPP
#define UTIL_MD5_HPP

#include <Core/Util/Bytes.hpp>

namespace Util
{
    Bytes md5(const Bytes &data);
    std::string md5Hex(const std::string &data);
}

#endif
