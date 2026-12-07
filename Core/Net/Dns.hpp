/*
 * This file is part of PokeGiftPlus.
 * DNS answers as a pure function, byte-for-byte like v1's dns_server.py (proven on Gen 4 hardware):
 * - the DS's root query (type 0 / class 256, before DLS1) -> NOERROR + the root SOA in the authority section;
 * - A queries for Nintendo domains (and their subdomains) -> the server's IP, TTL 300;
 * - everything else -> NXDOMAIN.
 */

#ifndef NET_DNS_HPP
#define NET_DNS_HPP

#include <Core/Util/Bytes.hpp>
#include <array>
#include <optional>

namespace Net
{
    struct DnsAnswer
    {
        enum class Kind
        {
            Root, // root query answered NOERROR + SOA
            Redirect, // Nintendo domain -> our IP
            NxDomain
        };
        Kind kind = Kind::NxDomain;
        std::string qname; // "." for the root
        int qtype = 0;
        int qclass = 0;
        Bytes reply;
    };

    // nullopt = no reply (packet too short, no question, truncated question): v1 ignored those too.
    std::optional<DnsAnswer> answerDns(const Bytes &query, const std::array<std::uint8_t, 4> &ip);
    bool isNintendoDomain(const std::string &name);
}

#endif
