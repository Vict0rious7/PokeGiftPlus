/*
 * This file is part of PokeGiftPlus.
 */

#include "Nintendo.hpp"
#include <Core/Util/Base64.hpp>

namespace Wfc
{
    namespace
    {
        int hexValue(char c)
        {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return -1;
        }

        // urllib.parse.unquote_plus, keeping bytes as they are.
        std::string unquotePlus(const std::string &s)
        {
            std::string out;
            for (std::size_t i = 0; i < s.size(); i++)
            {
                if (s[i] == '+')
                {
                    out += ' ';
                }
                else if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0)
                {
                    out += static_cast<char>(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
                    i += 2;
                }
                else
                {
                    out += s[i];
                }
            }
            return out;
        }
    }

    std::string b64encode(const std::string &value)
    {
        std::string s = Util::base64Encode(Util::toBytes(value));
        for (char &c : s)
        {
            if (c == '+')
                c = '.';
            else if (c == '/')
                c = '-';
            else if (c == '=')
                c = '*';
        }
        return s;
    }

    std::optional<std::string> b64decode(const std::string &value)
    {
        std::string s = Util::trim(value);
        for (char &c : s)
        {
            if (c == '.' || c == '>')
                c = '+';
            else if (c == '-' || c == '?')
                c = '/';
            else if (c == '*')
                c = '=';
        }
        while (s.size() % 4 != 0)
        {
            s += '=';
        }
        auto bytes = Util::base64Decode(s);
        if (!bytes)
        {
            return std::nullopt;
        }
        return Util::toString(*bytes);
    }

    Params parseBody(const std::string &raw)
    {
        Params params;
        const std::string body = Util::trim(raw);
        std::size_t start = 0;
        while (start <= body.size())
        {
            std::size_t end = body.find('&', start);
            if (end == std::string::npos)
            {
                end = body.size();
            }
            const std::string part = body.substr(start, end - start);
            const auto eq = part.find('=');
            if (eq != std::string::npos)
            {
                const std::string key = Util::trim(unquotePlus(part.substr(0, eq)));
                const std::string value = unquotePlus(part.substr(eq + 1));
                auto decoded = b64decode(value);
                params[key] = decoded ? *decoded : value;
            }
            start = end + 1;
        }
        return params;
    }

    std::string formatBody(const std::vector<std::pair<std::string, std::string>> &pairs)
    {
        std::string out;
        for (std::size_t i = 0; i < pairs.size(); i++)
        {
            out += (i ? "&" : "") + pairs[i].first + "=" + b64encode(pairs[i].second);
        }
        return out;
    }
}
