/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/StringIdType.h"

namespace OpenRCT2::Zoo
{
    // Habitat info strings (D-3492), data/language/en-GB.txt STR_7900-7949. Their own block, clear of the 77xx strings
    // the other zoo branches add.
    enum : StringId
    {
        STR_ZOO_HABITAT_TAB_OVERVIEW = 7900,
        STR_ZOO_HABITAT_TAB_HABITAT = 7901,
        STR_ZOO_HABITAT_NO_ANIMALS = 7902,
        STR_ZOO_HABITAT_SPECIES_HEADER = 7903,
        STR_ZOO_HABITAT_GROUND = 7910,
        STR_ZOO_HABITAT_FOLIAGE = 7911,
        STR_ZOO_HABITAT_SHADE = 7912,
        STR_ZOO_HABITAT_WATER_NONE = 7913,
        STR_ZOO_HABITAT_WATER_ANY = 7914,
        STR_ZOO_HABITAT_WATER_FLOODED = 7915,
        STR_ZOO_HABITAT_HAVE_NOTHING = 7916,
        STR_ZOO_HABITAT_HAVE_TROUGH = 7917,
        STR_ZOO_HABITAT_HAVE_POND = 7918,
        STR_ZOO_HABITAT_DEEP_WATER = 7919,
        STR_ZOO_HABITAT_DRY_LAND = 7920,
        STR_ZOO_HABITAT_GROUP = 7921,
        STR_ZOO_HABITAT_MATES_OK = 7922,
        STR_ZOO_HABITAT_MATES_CLASH = 7923,
        STR_ZOO_HABITAT_EXHIBIT = 7924,
        STR_ZOO_HABITAT_KIND_PEN = 7925,
        STR_ZOO_HABITAT_KIND_WATER = 7926,
        STR_ZOO_HABITAT_KIND_AVIARY = 7927,
        STR_ZOO_HABITAT_KIND_TANK = 7928,
        STR_ZOO_HABITAT_OR = 7929,
        // The species card (targets only).
        STR_ZOO_HABITAT_CARD_GROUND = 7930,
        STR_ZOO_HABITAT_CARD_FOLIAGE = 7931,
        STR_ZOO_HABITAT_CARD_SHADE = 7932,
        STR_ZOO_HABITAT_CARD_WATER_ANY = 7933,
        STR_ZOO_HABITAT_CARD_WATER_FLOODED = 7934,
        STR_ZOO_HABITAT_CARD_DEEP_WATER = 7935,
        STR_ZOO_HABITAT_CARD_DRY_LAND = 7936,
        STR_ZOO_HABITAT_CARD_GROUP = 7937,
        STR_ZOO_HABITAT_CARD_MATES = 7938,
        STR_ZOO_HABITAT_CARD_MATES_ANY = 7939,
        STR_ZOO_HABITAT_CARD_KINDS = 7940,
        STR_ZOO_HABITAT_CARD_MATES_NONE = 7941,
        // A species list past kHabitatMaxListedSpecies names the first few and the count of the rest.
        STR_ZOO_HABITAT_CARD_MATES_MORE = 7942,
        STR_ZOO_HABITAT_MATES_CLASH_MORE = 7943,
    };
} // namespace OpenRCT2::Zoo
