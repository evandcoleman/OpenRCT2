/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <array>
#include <span>
#include <string_view>

namespace OpenRCT2::Zoo
{
    // M27 (D-3751): a house theme's ride object and its display-only species, in the order a park researches them: the
    // house first, then the species (cheapest first).
    struct HouseResearchStep
    {
        std::string_view house;
        std::span<const std::string_view> species;
    };
    constexpr std::array<std::string_view, 7> kReptileHouseSpecies{
        "zoo.animal.poison_dart_frog",
        "zoo.animal.eastern_hellbender",
        "zoo.animal.fly_river_turtle",
        "zoo.animal.blue_iguana",
        "zoo.animal.king_cobra",
        "zoo.animal.green_anaconda",
        "zoo.animal.komodo_dragon",
    };
    constexpr std::array<std::string_view, 9> kBirdHouseSpecies{
        "zoo.animal.white_throated_bee_eater",
        "zoo.animal.inca_tern",
        "zoo.animal.nicobar_pigeon",
        "zoo.animal.scarlet_ibis",
        "zoo.animal.lettered_aracari",
        "zoo.animal.tufted_puffin",
        "zoo.animal.roseate_spoonbill",
        "zoo.animal.maleo",
        "zoo.animal.andean_cock_of_the_rock",
    };
    constexpr std::array<HouseResearchStep, 2> kHouseResearchOrder{ {
        { "zoo.ride.house_reptile", kReptileHouseSpecies },
        { "zoo.ride.house_bird", kBirdHouseSpecies },
    } };
} // namespace OpenRCT2::Zoo
