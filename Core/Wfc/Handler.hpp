/*
 * This file is part of PokeGiftPlus.
 * DS-facing HTTP handler as a pure function: request in, exact response bytes out (port of the reference's ds.py).
 * The caller owns the transport (plain HTTP on 80 for conntest, SSLv3 on 443 for NAS and DLS1), speaks HTTP/1.0
 * and closes the connection after each response.
 *
 * Wire format is v1's (proven on Gen 4 hardware, March 2026), with two changes backed by AltWFC:
 * - conntest (any GET) answers "ok" with X-Organization: Nintendo (v1 sent an empty body without it);
 * - /ac action=acctcreate answers returncd 002 + userid (v1 answered it as a login).
 * v1's "Server: WSGIServer/0.2 CPython/3.12.x" header carries no meaning and is left out.
 */

#ifndef WFC_HANDLER_HPP
#define WFC_HANDLER_HPP

#include <Core/Wfc/Dls1.hpp>
#include <cstdint>

namespace Wfc
{
    struct Request
    {
        std::string method;
        std::string path;
        std::string body;
    };

    // One step of a DS session, for the live view and the logs.
    struct Step
    {
        std::string name; // dns | conntest | login | svcloc | profile | count | list | download | unknown
        bool ok = false;
        std::string detail;
        std::string gamecd; // empty if none
        // DLS1 extras for the session summary
        int count = -1; // count and list steps of a known game: gifts offered, 0 or 1
        std::string eventId;
        std::string eventTitle;
    };

    struct Response
    {
        int status = 200;
        std::vector<std::pair<std::string, std::string>> headers;
        Bytes body;
        Step step;
        Bytes wire() const;
    };

    // NAS login (Gen 5's GameSpy login needs it): hands out a token and a challenge for this login and remembers
    // them for the GPCM server. Without one, the login is answered as the reference does (fixed token, no challenge).
    struct IssuedLogin
    {
        std::string token;
        std::string challenge;
    };
    using LoginIssuer = std::function<IssuedLogin(const Params &params)>;

    // now = seconds since the Unix epoch (UTC).
    Response handle(const Request &request, const ArmedLookup &armedFor, std::int64_t now, const LoginIssuer &issuer = {});

    // "Mon, 07 Dec 2026 18:30:00 GMT" and "20261207183000".
    std::string httpDate(std::int64_t now);
    std::string stamp(std::int64_t now);
}

#endif
