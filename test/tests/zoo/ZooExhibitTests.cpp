/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M21a acceptance, per species: placement in the right exhibit kind, refusal in the wrong one, and welfare answering to
// what the species needs (pool, shade, group, perches). Pure kind logic is in ExhibitKindTests.cpp.

#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    struct SpeciesExhibit
    {
        std::string_view id;
        bool needsWater; // else an aviary
        StringId needed; // what the wrong-kind refusal says
    };

    constexpr SpeciesExhibit kExhibitSpecies[] = {
        { kOtterId, true, STR_ZOO_NEEDS_WATER_EXHIBIT },
        { kPenguinId, true, STR_ZOO_NEEDS_WATER_EXHIBIT },
        { "zoo.animal.hippo", true, STR_ZOO_NEEDS_WATER_EXHIBIT },          // round 2 pair 3 (D-3654)
        { "zoo.animal.nile_crocodile", true, STR_ZOO_NEEDS_WATER_EXHIBIT }, // round 2 pair 3 (D-3654)
        { kMacawId, false, STR_ZOO_NEEDS_AVIARY },
        { kKookaburraId, false, STR_ZOO_NEEDS_AVIARY },
    };

    std::string CaseName(const testing::TestParamInfo<SpeciesExhibit>& info)
    {
        return std::string(info.param.id.substr(info.param.id.rfind('.') + 1));
    }
} // namespace

class ZooExhibitPlacement : public ZooExhibitFixture, public testing::WithParamInterface<SpeciesExhibit>
{
protected:
    GameActions::Result query(const TileCoordsXY& tile)
    {
        const auto species = loadSpeciesObject(GetParam().id);
        EXPECT_NE(species, kObjectEntryIndexNull);
        const AnimalPlaceAction action(tile.toCoordsXY(), species);
        return GameActions::Query(&action, gameState());
    }

    static StringId messageOf(const GameActions::Result& result)
    {
        return std::get<StringId>(result.errorMessage);
    }
};

TEST_P(ZooExhibitPlacement, IsAcceptedInItsOwnKindOfExhibit)
{
    if (GetParam().needsWater)
        buildWaterExhibit();
    else
        buildAviary();
    EXPECT_EQ(query({ 5, 4 }).error, GameActions::Status::ok);
}

TEST_P(ZooExhibitPlacement, IsRefusedInAPlainPenWithAMessageNamingTheKind)
{
    buildPen();
    const auto result = query({ 5, 5 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(messageOf(result), GetParam().needed);
}

TEST_P(ZooExhibitPlacement, IsRefusedInTheOtherKindOfExhibit)
{
    if (GetParam().needsWater)
        buildAviary();
    else
        buildWaterExhibit();
    const auto result = query({ 5, 4 });
    EXPECT_NE(result.error, GameActions::Status::ok);
    EXPECT_EQ(messageOf(result), GetParam().needed);
}

INSTANTIATE_TEST_SUITE_P(EveryNewSpecies, ZooExhibitPlacement, testing::ValuesIn(kExhibitSpecies), CaseName);

class ZooExhibitSpeciesInPens : public ZooExhibitFixture
{
};

TEST_F(ZooExhibitSpeciesInPens, ACapybaraStillLivesInAPenAndIsRefusedInAnAviaryAndAWaterExhibit)
{
    buildPen();
    const auto place = [this](const TileCoordsXY& tile) {
        const AnimalPlaceAction action(tile.toCoordsXY(), capybara);
        return GameActions::Query(&action, gameState());
    };
    EXPECT_EQ(place({ 5, 5 }).error, GameActions::Status::ok);

    buildAviary();
    EXPECT_EQ(std::get<StringId>(place({ 5, 5 }).errorMessage), STR_ZOO_NEEDS_PEN_EXHIBIT);
    buildWaterExhibit();
    EXPECT_EQ(std::get<StringId>(place({ 5, 4 }).errorMessage), STR_ZOO_NEEDS_PEN_EXHIBIT);
}

// ---- welfare: what each species needs ----

class ZooExhibitWelfare : public ZooExhibitFixture
{
protected:
    // Spawns `count` of `species` on the exhibit's north row and lets the zoo scan it; returns their pen.
    EnclosureId house(std::string_view species, uint32_t count)
    {
        const auto index = loadSpeciesObject(species);
        EXPECT_NE(index, kObjectEntryIndexNull);
        const auto pen = encloseAround({ 5, 4 });
        EXPECT_FALSE(pen.IsNull());
        for (uint32_t i = 0; i < count; i++)
            EXPECT_NE(spawnAnimal({ 4 + static_cast<int32_t>(i), 4 }, pen, index), nullptr);
        tick(1);
        speciesIndex = index;
        return pen;
    }

    const SpeciesWelfareTargets& targets(EnclosureId pen)
    {
        const auto* found = GetZooState(gameState()).findWelfareTargets(pen, speciesIndex);
        EXPECT_NE(found, nullptr);
        static const SpeciesWelfareTargets none{};
        return found != nullptr ? *found : none;
    }

    void place(const TileCoordsXY& tile, std::string_view object)
    {
        auto result = Zoo::ScriptedParkBuilder(gameState(), *context).scenery(tile, object).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    ObjectEntryIndex speciesIndex = kObjectEntryIndexNull;
};

TEST_F(ZooExhibitWelfare, AnOtterIsAtEaseWithADeepPoolAndALandBank)
{
    buildWaterExhibit(2);
    const auto pen = house(kOtterId, 3);
    const auto& found = targets(pen);
    EXPECT_EQ(found.habitat.water, 255) << "12 deep tiles, 60 % dry, inside the 30-65 band";
    EXPECT_EQ(found.social, 255);
}

TEST_F(ZooExhibitWelfare, ADrySpellOfShallowWaterIsNotAPoolForAnOtter)
{
    buildWaterExhibit(1); // the M17 one-step pond: wading, not swimming
    const auto pen = house(kOtterId, 3);
    // Depth counts for 60 % of the pool score; the land share (60 % dry) is fine, so only that part is left.
    EXPECT_EQ(targets(pen).habitat.water, 255 * 40 / 100);
}

TEST_F(ZooExhibitWelfare, NoWaterAtAllCostsAnOtterTheWholePoolScore)
{
    buildWaterExhibit(0);
    // A glass-fronted pen with no pool is a water exhibit by its walls, and an otter placed there finds none.
    const auto pen = house(kOtterId, 3);
    EXPECT_EQ(targets(pen).habitat.water, 0) << "no deep tile, and 100 % dry is 40 points over the band";
}

TEST_F(ZooExhibitWelfare, ALoneOtterIsLonelyAndAGroupIsNot)
{
    buildWaterExhibit(2);
    const auto pen = house(kOtterId, 1);
    EXPECT_EQ(targets(pen).social, 255 / 3) << "one of the three an otter wants";
    ASSERT_NE(spawnAnimal({ 5, 4 }, pen, speciesIndex), nullptr);
    ASSERT_NE(spawnAnimal({ 6, 4 }, pen, speciesIndex), nullptr);
    tick(1);
    GetZooState(gameState()).habitatsDirty = true;
    tick(1);
    EXPECT_EQ(targets(pen).social, 255);
}

TEST_F(ZooExhibitWelfare, APenguinNeedsShadeAndAShadeRockGivesIt)
{
    buildWaterExhibit(2);
    const auto pen = house(kPenguinId, 4);
    EXPECT_EQ(targets(pen).habitat.foliage, 0) << "no foliage, no rock";

    for (int32_t x = 4; x <= 9; x++)
        place({ x, 8 }, kShadeRockId); // six of the 7.5 tiles a quarter of the exhibit is
    GetZooState(gameState()).habitatsDirty = true;
    tick(1);
    EXPECT_GT(targets(pen).habitat.foliage, 150);
    EXPECT_LT(targets(pen).habitat.foliage, 255);

    place({ 4, 7 }, kShadeRockId);
    place({ 9, 7 }, kShadeRockId);
    GetZooState(gameState()).habitatsDirty = true;
    tick(1);
    EXPECT_EQ(targets(pen).habitat.foliage, 255);
}

TEST_F(ZooExhibitWelfare, APenguinInAPenScoresNothing)
{
    // Housed before its glass came down, or placed by a script: the wrong kind of exhibit suits it not at all.
    buildPen();
    const auto pen = house(kPenguinId, 4);
    EXPECT_EQ(targets(pen).habitat, HabitatScore{});
}

TEST_F(ZooExhibitWelfare, PerchesAreEnrichmentForABird)
{
    buildAviary();
    const auto pen = house(kMacawId, 2);
    const auto* habitat = GetZooState(gameState()).findHabitat(pen);
    ASSERT_NE(habitat, nullptr);
    EXPECT_EQ(habitat->enrichmentItems, 0);
    EXPECT_EQ(habitat->kind, ExhibitKind::aviary);

    place({ 5, 5 }, kPerchBranchId);
    place({ 8, 7 }, kPerchBranchId);
    GetZooState(gameState()).habitatsDirty = true;
    tick(1);
    EXPECT_EQ(GetZooState(gameState()).findHabitat(pen)->enrichmentItems, 2);
}
