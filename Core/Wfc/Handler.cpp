/*
 * This file is part of PokeGiftPlus.
 */

#include "Handler.hpp"
#include <cctype>
#include <cstdio>

namespace Wfc
{
    namespace
    {
        const char *const token = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"; // v1 value; the DS echoes it back, nothing checks it
        const char *const userId = "0000000000002"; // AltWFC's first userid
        const char *const dls1Host = "dls1.nintendowifi.net";

        const char *const ctNas = "text/plain;charset=ISO-8859-1";
        // v1 (Flask) appended a charset to /pr's type; kept byte for byte (Test/Vectors/v1_gen4.json).
        const char *const ctProfile = "text/plain;charset=ISO-8859-1; charset=utf-8";
        const char *const ctCount = "text/plain; charset=utf-8";
        const char *const ctList = "text/plain";
        const char *const ctContents = "application/x-dsdl";
        const char *const ctEmpty = "text/html; charset=utf-8";
        const char *const ctConntest = "text/html";

        struct Civil
        {
            int year, month, day, hour, minute, second, weekday;
        };

        // Howard Hinnant's civil_from_days.
        Civil civil(std::int64_t t)
        {
            std::int64_t days = t >= 0 ? t / 86400 : (t - 86399) / 86400;
            std::int64_t secs = t - days * 86400;
            Civil c {};
            c.hour = static_cast<int>(secs / 3600);
            c.minute = static_cast<int>(secs / 60 % 60);
            c.second = static_cast<int>(secs % 60);
            c.weekday = static_cast<int>((days % 7 + 11) % 7); // 0 = Sunday (1970-01-01 was a Thursday)
            days += 719468;
            const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
            const std::int64_t doe = days - era * 146097;
            const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
            const std::int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
            const std::int64_t mp = (5 * doy + 2) / 153;
            c.day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
            c.month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
            c.year = static_cast<int>(yoe + era * 400 + (c.month <= 2 ? 1 : 0));
            return c;
        }

        std::string lower(std::string s)
        {
            for (char &c : s)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        std::string upper(std::string s)
        {
            for (char &c : s)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return s;
        }

        std::string get(const Params &p, const std::string &key, const std::string &fallback = {})
        {
            auto it = p.find(key);
            return it == p.end() ? fallback : it->second;
        }

        Response make(int status, const char *ctype, const Bytes &body, Step step, std::int64_t now,
                      std::vector<std::pair<std::string, std::string>> extra = {})
        {
            Response r;
            r.status = status;
            r.headers = { { "Date", httpDate(now) }, { "Content-Type", ctype } };
            r.headers.insert(r.headers.end(), extra.begin(), extra.end());
            r.headers.emplace_back("Content-Length", std::to_string(body.size()));
            r.body = body;
            r.step = std::move(step);
            return r;
        }

        Step step(const std::string &name, bool ok, const std::string &detail, const std::string &gamecd = {})
        {
            Step s;
            s.name = name;
            s.ok = ok;
            s.detail = detail;
            s.gamecd = gamecd;
            return s;
        }
    }

    std::string httpDate(std::int64_t now)
    {
        static const char *days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
        static const char *months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        const Civil c = civil(now);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s, %02d %s %04d %02d:%02d:%02d GMT", days[c.weekday], c.day, months[c.month - 1], c.year, c.hour,
                      c.minute, c.second);
        return buf;
    }

    std::string stamp(std::int64_t now)
    {
        const Civil c = civil(now);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02d", c.year, c.month, c.day, c.hour, c.minute, c.second);
        return buf;
    }

    Bytes Response::wire() const
    {
        std::string head = "HTTP/1.0 " + std::to_string(status) + (status == 200 ? " OK" : " NOT FOUND") + "\r\n";
        for (const auto &[k, v] : headers)
        {
            head += k + ": " + v + "\r\n";
        }
        head += "\r\n";
        Bytes out = Util::toBytes(head);
        out.insert(out.end(), body.begin(), body.end());
        return out;
    }

    Response handle(const Request &req, const ArmedLookup &armedFor, std::int64_t now, const LoginIssuer &issuer)
    {
        const std::string path = req.path.substr(0, req.path.find('?'));

        if (req.method == "GET")
        {
            return make(200, ctConntest, Util::toBytes("ok"), step("conntest", true, "GET " + path), now, { { "X-Organization", "Nintendo" } });
        }

        const Params params = parseBody(req.body);
        std::string gamecd = get(params, "rhgamecd");
        if (gamecd.empty())
        {
            gamecd = get(params, "gamecd");
        }
        gamecd = upper(gamecd).substr(0, 4);

        if (path == "/ac")
        {
            const std::string action = get(params, "action", "login");
            const std::string act = lower(action);
            std::vector<std::pair<std::string, std::string>> pairs;
            Step s;
            if (act == "svcloc")
            {
                pairs = { { "retry", "0" }, { "returncd", "007" }, { "statusdata", "Y" }, { "svchost", dls1Host }, { "token", token },
                          { "datetime", stamp(now) } };
                s = step("svcloc", true, "svc=" + get(params, "svc"), gamecd);
            }
            else if (act == "acctcreate")
            {
                // The DS's own user id back (as the harness server did; observed working), else AltWFC's first.
                const std::string echo = get(params, "userid");
                pairs = { { "retry", "0" }, { "returncd", "002" }, { "userid", echo.empty() ? std::string(userId) : echo }, { "datetime", stamp(now) } };
                s = step("login", true, "acctcreate (new Wi-Fi profile)", gamecd);
            }
            else
            {
                if (issuer)
                {
                    // Gen 5 proves its GameSpy login with this challenge; the token becomes its authtoken.
                    const IssuedLogin login = issuer(params);
                    pairs = { { "challenge", login.challenge }, { "locator", dls1Host }, { "retry", "0" }, { "returncd", "001" },
                              { "token", login.token }, { "datetime", stamp(now) } };
                }
                else
                {
                    pairs = { { "locator", dls1Host }, { "retry", "0" }, { "returncd", "001" }, { "token", token }, { "datetime", stamp(now) } };
                }
                s = step("login", true, "action=" + action, gamecd);
            }
            return make(200, ctNas, Util::toBytes(formatBody(pairs)), s, now);
        }

        if (path == "/pr")
        {
            const std::string body = formatBody({ { "returncd", "001" }, { "datetime", stamp(now) } });
            return make(200, ctProfile, Util::toBytes(body), step("profile", true, "profanity check", gamecd), now);
        }

        if (path == "/download")
        {
            const std::string action = lower(Util::trim(get(params, "action")));
            auto [game, code] = resolveGame(params);
            std::optional<ArmedEvent> armed;
            if (game && armedFor)
            {
                armed = armedFor(code);
            }
            const Decision d = decide(params, armed);
            std::string fields;
            for (const char *k : { "gamecd", "rhgamecd", "attr1", "attr2", "attr3" })
            {
                auto it = params.find(k);
                if (it != params.end())
                {
                    fields += (fields.empty() ? "" : " ") + std::string(k) + "=" + it->second;
                }
            }
            auto withEvent = [&](Step s) {
                s.eventId = d.eventId;
                s.eventTitle = d.eventTitle;
                return s;
            };
            if (action == "count")
            {
                const std::string body = countBody(d);
                Step s = withEvent(step("count", d.game.has_value(), "count=" + body + ": " + d.reason + " [" + fields + "]", code));
                s.count = d.offer ? 1 : 0;
                return make(200, ctCount, Util::toBytes(body), s, now);
            }
            if (action == "list")
            {
                // Gen 5 never asks count (observed): the list tells whether there is a gift.
                Step s = withEvent(step("list", d.offer.has_value(), d.reason + " [" + fields + "]", code));
                if (d.game)
                    s.count = d.offer ? 1 : 0;
                return make(200, ctList, Util::toBytes(listBody(d)), s, now);
            }
            if (action == "contents")
            {
                std::string why;
                auto payload = contentsBody(d, get(params, "contents"), why);
                if (!payload)
                {
                    return make(404, ctEmpty, {}, withEvent(step("download", false, why, code)), now);
                }
                return make(200, ctContents, *payload, withEvent(step("download", true, why, code)), now);
            }
            return make(200, ctEmpty, {}, step("unknown", false, "unknown DLS1 action " + pyRepr(action), code), now);
        }

        return make(200, ctEmpty, {}, step("unknown", false, "unexpected " + req.method + " " + path, gamecd), now);
    }
}
