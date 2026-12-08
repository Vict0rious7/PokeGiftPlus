/*
 * This file is part of PokeGiftPlus.
 */

#include "Dns.hpp"
#include <cctype>

namespace Net
{
    namespace
    {
        const char *const redirectDomains[] = { "nintendowifi.net", "gamestats.com", "gamestats2.com", "crl.nintendo.com" };

        void encodeName(Bytes &out, const std::string &name)
        {
            std::string n = name;
            while (!n.empty() && n.back() == '.')
                n.pop_back();
            std::size_t start = 0;
            while (true)
            {
                const auto dot = n.find('.', start);
                const std::string part = n.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
                out.push_back(static_cast<std::uint8_t>(part.size()));
                out.insert(out.end(), part.begin(), part.end());
                if (dot == std::string::npos)
                    break;
                start = dot + 1;
            }
            out.push_back(0);
        }

        void be16(Bytes &b, unsigned v)
        {
            b.push_back(static_cast<std::uint8_t>(v >> 8));
            b.push_back(static_cast<std::uint8_t>(v));
        }

        void be32(Bytes &b, std::uint32_t v)
        {
            be16(b, v >> 16);
            be16(b, v & 0xFFFF);
        }

        Bytes soaAuthority()
        {
            Bytes rdata;
            encodeName(rdata, "a.root-servers.net");
            encodeName(rdata, "nstld.verisign-grs.com");
            be32(rdata, 2026040400); // serial
            be32(rdata, 1800); // refresh
            be32(rdata, 900); // retry
            be32(rdata, 604800); // expire
            be32(rdata, 86400); // minimum
            Bytes rr { 0x00 }; // root name
            be16(rr, 6); // SOA
            be16(rr, 1); // IN
            be32(rr, 86400);
            be16(rr, static_cast<unsigned>(rdata.size()));
            rr.insert(rr.end(), rdata.begin(), rdata.end());
            return rr;
        }
    }

    bool isNintendoDomain(const std::string &qname)
    {
        std::string name = qname;
        while (!name.empty() && name.back() == '.')
            name.pop_back();
        for (char &c : name)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const char *domain : redirectDomains)
        {
            const std::string d = domain;
            if (name == d || (name.size() > d.size() && name.compare(name.size() - d.size() - 1, d.size() + 1, "." + d) == 0))
            {
                return true;
            }
        }
        return false;
    }

    std::optional<DnsAnswer> answerDns(const Bytes &data, const std::array<std::uint8_t, 4> &ip)
    {
        if (data.size() < 12)
        {
            return std::nullopt;
        }
        const unsigned qdcount = static_cast<unsigned>(data[4] << 8 | data[5]);
        if (qdcount == 0)
        {
            return std::nullopt;
        }
        std::size_t offset = 12;
        std::string qname;
        bool first = true;
        while (offset < data.size())
        {
            const std::size_t length = data[offset++];
            if (length == 0)
                break;
            if ((length & 0xC0) || offset + length > data.size())
                return std::nullopt; // compression pointers have no place in a question
            if (!first)
                qname += '.';
            // v1 decoded labels as ASCII with replacement; non-ASCII bytes become '?' here.
            for (std::size_t i = 0; i < length; i++)
            {
                const auto c = data[offset + i];
                qname += c < 0x80 ? static_cast<char>(c) : '?';
            }
            first = false;
            offset += length;
        }
        if (offset + 4 > data.size())
        {
            return std::nullopt;
        }
        DnsAnswer a;
        a.qtype = data[offset] << 8 | data[offset + 1];
        a.qclass = data[offset + 2] << 8 | data[offset + 3];
        a.qname = qname.empty() ? "." : qname;
        const Bytes question(data.begin() + 12, data.begin() + static_cast<long>(offset + 4));

        Bytes &r = a.reply;
        r = { data[0], data[1] };
        if (qname.empty())
        {
            a.kind = DnsAnswer::Kind::Root;
            be16(r, 0x8180); // QR+RD+RA, NOERROR
            be16(r, 1);
            be16(r, 0);
            be16(r, 1);
            be16(r, 0);
            r.insert(r.end(), question.begin(), question.end());
            const Bytes soa = soaAuthority();
            r.insert(r.end(), soa.begin(), soa.end());
            return a;
        }
        if (a.qtype == 1 && isNintendoDomain(qname))
        {
            a.kind = DnsAnswer::Kind::Redirect;
            be16(r, 0x8180);
            be16(r, 1);
            be16(r, 1);
            be16(r, 0);
            be16(r, 0);
            r.insert(r.end(), question.begin(), question.end());
            encodeName(r, qname);
            be16(r, 1); // A
            be16(r, 1); // IN
            be32(r, 300);
            be16(r, 4);
            r.insert(r.end(), ip.begin(), ip.end());
            return a;
        }
        a.kind = DnsAnswer::Kind::NxDomain;
        be16(r, 0x8183);
        be16(r, 1);
        be16(r, 0);
        be16(r, 0);
        be16(r, 0);
        r.insert(r.end(), question.begin(), question.end());
        return a;
    }
}
