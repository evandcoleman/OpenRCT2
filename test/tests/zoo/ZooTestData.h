/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <openrct2/core/Json.hpp>
#include <openrct2/zoo/entity/WaterAccess.h>
#include <string>
#include <string_view>

#ifndef ZOO_SOURCE_DATA_DIR
    #error "ZOO_SOURCE_DATA_DIR must point at the repository's data/zoo directory"
#endif
#ifndef ZOO_TEST_DATA_DIR
    #error "ZOO_TEST_DATA_DIR must point at test/tests/testdata/zoo"
#endif

namespace OpenRCT2::ZooTest
{
    constexpr std::string_view kCapybaraObjectId = "zoo.animal.capybara";
    // Every committed species with pipeline art (data/zoo/objects/zoo.animal.*).
    constexpr auto kSpeciesObjectIds = std::to_array<std::string_view>({
        kCapybaraObjectId,  "zoo.animal.flamingo", "zoo.animal.giant_tortoise",     "zoo.animal.meerkat",
        "zoo.animal.zebra", "zoo.animal.otter",    "zoo.animal.humboldt_penguin",   "zoo.animal.scarlet_macaw",
        "zoo.animal.kookaburra",         "zoo.animal.ring_tailed_lemur",  "zoo.animal.red_panda",
        "zoo.animal.giraffe",            "zoo.animal.red_kangaroo",       "zoo.animal.lion",
        "zoo.animal.elephant",            "zoo.animal.gorilla",            "zoo.animal.white_rhino",
        "zoo.animal.tiger",              "zoo.animal.polar_bear",
        "zoo.animal.hippo",              "zoo.animal.nile_crocodile",
    });
    // The species that walk: the birds are left out because a flier is unhoused outside an aviary
    // (UnhouseFliersOutsideAviaries), so a ground pen can't hold them. Their flight is covered by ZooFlightTests.
    constexpr auto kWalkerObjectIds = std::to_array<std::string_view>({
        kCapybaraObjectId,  "zoo.animal.flamingo", "zoo.animal.giant_tortoise",   "zoo.animal.meerkat",
        "zoo.animal.zebra", "zoo.animal.otter",    "zoo.animal.humboldt_penguin",   "zoo.animal.ring_tailed_lemur",
        "zoo.animal.red_panda", "zoo.animal.giraffe",            "zoo.animal.red_kangaroo",
        "zoo.animal.lion",  "zoo.animal.elephant", "zoo.animal.gorilla", "zoo.animal.white_rhino", "zoo.animal.tiger", "zoo.animal.polar_bear",
        "zoo.animal.hippo", "zoo.animal.nile_crocodile",
    });
    // The species whose art has swim frames, cut at the water surface (M21b, D-3117; the capybara since D-3610).
    constexpr auto kSwimmerObjectIds = std::to_array<std::string_view>({
        "zoo.animal.otter",
        "zoo.animal.humboldt_penguin",
        "zoo.animal.capybara",
        "zoo.animal.elephant",
        "zoo.animal.tiger",
        "zoo.animal.polar_bear",
        "zoo.animal.hippo",
        "zoo.animal.nile_crocodile",
    });

    // The swimmers that learned to swim after their land art (D-3610, D-3651, D-3654): their land layout is the M9 one and
    // the swim frames follow the dung pile, adult then juvenile. The rest of kSwimmerObjectIds were born with swim frames.
    constexpr auto kLateSwimmerObjectIds = std::to_array<std::string_view>({
        "zoo.animal.capybara",
        "zoo.animal.elephant",
        "zoo.animal.tiger",
        "zoo.animal.polar_bear",
        "zoo.animal.hippo",
        "zoo.animal.nile_crocodile",
    });

    // D-3652: the species that wade (`habitat.wades`, no swim gait): in shallows they show the wade pose drawn in their
    // swim slot. The C++ twin of tools/zoo-art/water_guards.WADERS; ZooSwimRoster.WaderListMatchesObjectData.
    constexpr auto kWaderObjectIds = std::to_array<std::string_view>({
        "zoo.animal.flamingo",
    });

    // The species whose swim slot was filled after their land art, so its frames follow the dung pile and the land frames'
    // ids never moved: the late swimmers' swim, and every wader's wade pose (D-3652).
    constexpr bool HasLateSwimSlot(std::string_view id)
    {
        return std::find(kLateSwimmerObjectIds.begin(), kLateSwimmerObjectIds.end(), id) != kLateSwimmerObjectIds.end()
            || std::find(kWaderObjectIds.begin(), kWaderObjectIds.end(), id) != kWaderObjectIds.end();
    }

    // D-3650: the water role every walker is pinned to. It must equal what the object data declares (AnimalSpecies::
    // waterAccess: swim gait, else habitat.wades, else dry); a species changes role only by changing here and in its data,
    // so the role is a decision and never an accident of a field. ZooSwimRoster.EverySpeciesHasAPinnedWaterRole.
    struct SpeciesWaterRole
    {
        std::string_view objectId;
        Zoo::WaterAccess access;
    };
    constexpr auto kSpeciesWaterRole = std::to_array<SpeciesWaterRole>({
        { kCapybaraObjectId, Zoo::WaterAccess::swim },
        { "zoo.animal.flamingo", Zoo::WaterAccess::wade },
        { "zoo.animal.giant_tortoise", Zoo::WaterAccess::dry },
        { "zoo.animal.meerkat", Zoo::WaterAccess::dry },
        { "zoo.animal.zebra", Zoo::WaterAccess::dry },
        { "zoo.animal.otter", Zoo::WaterAccess::swim },
        { "zoo.animal.humboldt_penguin", Zoo::WaterAccess::swim },
        { "zoo.animal.ring_tailed_lemur", Zoo::WaterAccess::dry },
        { "zoo.animal.red_panda", Zoo::WaterAccess::dry },
        { "zoo.animal.giraffe", Zoo::WaterAccess::dry },
        { "zoo.animal.red_kangaroo", Zoo::WaterAccess::dry },
        { "zoo.animal.lion", Zoo::WaterAccess::dry },
        { "zoo.animal.elephant", Zoo::WaterAccess::swim }, // D-3651 (was dry, D-3627)
        { "zoo.animal.gorilla", Zoo::WaterAccess::dry },     // D-3654
        { "zoo.animal.white_rhino", Zoo::WaterAccess::dry }, // D-3654: swims poorly, wallowing isn't modelled
        { "zoo.animal.tiger", Zoo::WaterAccess::swim },      // D-3654: a pond-pen swimmer, swim 0.6
        { "zoo.animal.polar_bear", Zoo::WaterAccess::swim }, // D-3654: a pool swimmer, swim 0.9
        { "zoo.animal.hippo", Zoo::WaterAccess::swim },          // D-3654: a pool swimmer, swim 0.4
        { "zoo.animal.nile_crocodile", Zoo::WaterAccess::swim }, // D-3654: a pool swimmer, swim 0.7
    });

    // The aquarium's tank-only species (M24, D-3405): never entities, no animations, image 0 is the window icon.
    constexpr auto kTankSpeciesObjectIds = std::to_array<std::string_view>({
        "zoo.animal.clownfish",
        "zoo.animal.moon_jelly",
        "zoo.animal.blacktip_reef_shark",
        "zoo.animal.giant_pacific_octopus",
    });

    // The species whose art has fly frames and a ground shadow (M21c).
    constexpr auto kFlierObjectIds = std::to_array<std::string_view>({
        "zoo.animal.scarlet_macaw",
        "zoo.animal.kookaburra",
    });

    // The committed (source tree) object.json of a zoo object, as the art pipeline wrote it.
    inline std::string CommittedObjectJsonPath(std::string_view objectId)
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/objects/" + std::string(objectId) + "/object.json";
    }

    // Whether the committed object.json of a species names a house display icon (`properties.display.icon`, not 0). Read
    // from the raw JSON, not from the parsed object, so an icon the loader dropped still counts as declared and the image
    // count check fails for it.
    inline bool CommittedObjectDeclaresDisplayIcon(std::string_view objectId)
    {
        const auto root = Json::ReadFromFile(CommittedObjectJsonPath(objectId));
        const auto& properties = root.at("properties");
        return properties.contains("display") && properties.at("display").value("icon", 0) != 0;
    }

    // The committed open base graphics (data/zoo/g1-open) used by ZOO_NO_RCT2 mode.
    inline std::string G1OpenPath()
    {
        return std::string(ZOO_SOURCE_DATA_DIR) + "/g1-open";
    }

    // A test-only object the art pipeline builds into test/tests/testdata/zoo/objects (tools/zoo-art/make_all.sh).
    inline std::string FixtureObjectJsonPath(std::string_view objectId)
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/objects/" + std::string(objectId) + "/object.json";
    }

    // Geometry truth exported by tools/zoo-art for an animal's sprites (absolute: any cwd works).
    inline std::string SpriteTruthPath(std::string_view objectId)
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/sprite-truth/" + std::string(objectId) + ".json";
    }
} // namespace OpenRCT2::ZooTest
