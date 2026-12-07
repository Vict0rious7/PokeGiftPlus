/*
 * This file is part of PokeGiftPlus.
 */

#ifndef EVENT_SPECIES_HPP
#define EVENT_SPECIES_HPP

#include <string>

namespace Event
{
    constexpr int speciesCount = 649;
    // English name for a national dex number 1-649 ("Mew"), empty outside.
    std::string speciesName(int species);
}

#endif
