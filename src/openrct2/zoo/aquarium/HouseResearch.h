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
    // M27 (D-3751), M28 (D-3760): a house theme's ride object and its display-only species, in the order a park researches them: the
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
    // M28 (D-3760): the jungle houses (Madagascar!, JungleWorld), the Mouse House and World of Darkness.
    constexpr std::array<std::string_view, 11> kJungleHouseSpecies{
        "zoo.animal.panther_chameleon",
        "zoo.animal.rodrigues_fruit_bat",
        "zoo.animal.radiated_tortoise",
        "zoo.animal.ebony_langur",
        "zoo.animal.red_ruffed_lemur",
        "zoo.animal.coquerels_sifaka",
        "zoo.animal.fosa",
        "zoo.animal.matschies_tree_kangaroo",
        "zoo.animal.white_cheeked_gibbon",
        "zoo.animal.indian_gharial",
        "zoo.animal.malayan_tapir",
    };
    // The naked mole-rat is researched with the Mouse House; its nocturnal case also stands in World of Darkness.
    constexpr std::array<std::string_view, 4> kSmallMammalHouseSpecies{
        "zoo.animal.naked_mole_rat",
        "zoo.animal.chinchilla",
        "zoo.animal.giant_cloud_rat",
        "zoo.animal.giant_elephant_shrew",
    };
    constexpr std::array<std::string_view, 6> kNocturnalHouseSpecies{
        "zoo.animal.egyptian_fruit_bat",
        "zoo.animal.common_vampire_bat",
        "zoo.animal.slow_loris",
        "zoo.animal.sand_cat",
        "zoo.animal.aye_aye",
        "zoo.animal.two_toed_sloth",
    };
    constexpr std::array<HouseResearchStep, 5> kHouseResearchOrder{ {
        { "zoo.ride.house_reptile", kReptileHouseSpecies },
        { "zoo.ride.house_bird", kBirdHouseSpecies },
        { "zoo.ride.house_jungle", kJungleHouseSpecies },
        { "zoo.ride.house_small_mammal", kSmallMammalHouseSpecies },
        { "zoo.ride.house_nocturnal", kNocturnalHouseSpecies },
    } };
    // How many display-only species the houses research in all.
    constexpr size_t kHouseSpeciesCount = kReptileHouseSpecies.size() + kBirdHouseSpecies.size()
        + kJungleHouseSpecies.size() + kSmallMammalHouseSpecies.size() + kNocturnalHouseSpecies.size();
} // namespace OpenRCT2::Zoo
