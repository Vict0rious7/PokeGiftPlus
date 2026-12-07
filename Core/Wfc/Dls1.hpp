/*
 * This file is part of PokeGiftPlus.
 * DLS1 count / list / contents: the only place that decides what a game is offered.
 * Port of the reference's dls1.py (NDS-mystery-gift, server/mg), itself from AltWFC's dlc.py.
 *
 * - The game is identified by rhgamecd when it is a known code, else by gamecd (Gen 5 games send White's code as
 *   gamecd and their own as rhgamecd).
 * - Unknown code -> count 0 (never a fallback to some generation). Nothing armed for the code -> count 0.
 * - Gen 5: attr1 must be MYSTERY_<L> (other values are C-Gear skins, musicals... -> count 0); the list line carries
 *   attr1 and the requesting cartridge's version bit; attr2/attr3, when sent, must equal the listed values.
 *   Gen 5 games never ask count (observed): they go straight to list. Gen 4: attrs are ignored.
 * - contents serves the armed event only when the requested name is exactly the name listed.
 */

#ifndef WFC_DLS1_HPP
#define WFC_DLS1_HPP

#include <Core/Event/Formats.hpp>
#include <Core/Wfc/Nintendo.hpp>
#include <functional>

namespace Wfc
{
    // An event from the library, armed for one game code.
    struct ArmedEvent
    {
        std::string id; // 12 hex chars of the sha1 of the stored file
        std::string format;
        Bytes data; // the stored file, as imported
        Event::Parsed parsed;
    };
    using ArmedLookup = std::function<std::optional<ArmedEvent>(const std::string &code)>;

    struct Offer
    {
        std::string name; // filename listed and expected back in contents
        Bytes payload; // bytes served by contents
        std::string attr1, attr2, attr3;
        std::string listLine() const;
    };

    struct Decision
    {
        std::optional<Event::Game> game;
        std::string code; // the code the game was identified by (may be unknown or empty)
        std::optional<Offer> offer;
        std::string reason; // one sentence for the session log
        std::string eventId; // armed event id when offered
        std::string eventTitle;
    };

    std::pair<std::optional<Event::Game>, std::string> resolveGame(const Params &params);
    std::string requestLanguage(const Event::Game &game, const Params &params);
    Decision decide(const Params &params, const std::optional<ArmedEvent> &armed);
    std::string countBody(const Decision &d);
    std::string listBody(const Decision &d);
    // Payload, or nullopt (-> 404) with why.
    std::optional<Bytes> contentsBody(const Decision &d, const std::string &requested, std::string &why);
    // Python repr() of a plain string, for log details identical to the reference.
    std::string pyRepr(const std::string &s);
}

#endif
