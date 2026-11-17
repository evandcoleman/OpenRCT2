/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M5 habitat score: how well an enclosure suits a species (pure, zoo/welfare/HabitatScore.h).

#include <gtest/gtest.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/Habitat.h>
#include <openrct2/zoo/welfare/HabitatScore.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    constexpr ObjectEntryIndex kGrass = 0;
    constexpr ObjectEntryIndex kSand = 3;

    // A 5x5 pen: `grassTiles` grass and the rest sand.
    EnclosureHabitat Pen(uint16_t grassTiles, uint16_t foliageTiles = 0, uint16_t waterTiles = 0, uint16_t troughs = 0)
    {
        EnclosureHabitat habitat;
        habitat.tiles = 25;
        habitat.foliageTiles = foliageTiles;
        habitat.waterTiles = waterTiles;
        habitat.troughs = troughs;
        if (grassTiles > 0)
            habitat.surfaces.push_back({ kGrass, grassTiles });
        if (grassTiles < 25)
            habitat.surfaces.push_back({ kSand, static_cast<uint16_t>(25 - grassTiles) });
        return habitat;
    }

    HabitatPreferences Prefers(std::string surface, uint8_t foliagePercent, bool needsWater, bool flooded)
    {
        HabitatPreferences prefs;
        prefs.preferredSurface = std::move(surface);
        prefs.foliagePercent = foliagePercent;
        prefs.needsWater = needsWater;
        prefs.needsFloodedWater = flooded;
        return prefs;
    }
} // namespace

TEST(ZooHabitatScore, NoPreferencesScoreFull)
{
    const auto score = ScoreHabitat(Pen(0), Prefers("", 0, false, false), kObjectEntryIndexNull);
    EXPECT_EQ(score.surface, 255);
    EXPECT_EQ(score.foliage, 255);
    EXPECT_EQ(score.water, 255);
    EXPECT_EQ(score.overall, 255);
}

TEST(ZooHabitatScore, SurfaceIsTheShareOfTilesWithThePreferredTerrain)
{
    const auto prefs = Prefers("rct2.terrain_surface.grass", 0, false, false);
    EXPECT_EQ(ScoreHabitat(Pen(25), prefs, kGrass).surface, 255);
    EXPECT_EQ(ScoreHabitat(Pen(10), prefs, kGrass).surface, 102); // 10 of 25
    EXPECT_EQ(ScoreHabitat(Pen(0), prefs, kGrass).surface, 0);
    // The preferred terrain isn't loaded in this park, so no tile can have it.
    EXPECT_EQ(ScoreHabitat(Pen(25), prefs, kObjectEntryIndexNull).surface, 0);
}

TEST(ZooHabitatScore, FoliageBelowTheWantedShareScalesDown)
{
    const auto prefs = Prefers("", 40, false, false); // wants 10 of 25 tiles
    EXPECT_EQ(ScoreHabitat(Pen(25, 10), prefs, kGrass).foliage, 255);
    EXPECT_EQ(ScoreHabitat(Pen(25, 25), prefs, kGrass).foliage, 255); // more is not worse
    EXPECT_EQ(ScoreHabitat(Pen(25, 5), prefs, kGrass).foliage, 127);
    EXPECT_EQ(ScoreHabitat(Pen(25, 0), prefs, kGrass).foliage, 0);
}

TEST(ZooHabitatScore, ATroughIsEnoughUnlessTheSpeciesNeedsFloodedWater)
{
    const auto trough = Prefers("", 0, true, false);
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 0, 1), trough, kGrass).water, 255);
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 1, 0), trough, kGrass).water, 255);
    EXPECT_EQ(ScoreHabitat(Pen(25), trough, kGrass).water, 0);

    const auto flooded = Prefers("", 0, true, true);
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 1, 0), flooded, kGrass).water, 255);
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 0, 2), flooded, kGrass).water, kTroughOnlyWaterScore);
    EXPECT_EQ(ScoreHabitat(Pen(25), flooded, kGrass).water, 0);

    EXPECT_EQ(ScoreHabitat(Pen(25), Prefers("", 0, false, true), kGrass).water, 255);
}

TEST(ZooHabitatScore, OverallIsTheWeightedMeanOfTheParts)
{
    // Surface 40 %, foliage 30 %, water 30 %.
    const auto prefs = Prefers("rct2.terrain_surface.grass", 0, true, false);
    EXPECT_EQ(ScoreHabitat(Pen(0, 0, 0, 1), prefs, kGrass).overall, 153); // no grass: 0.6 x 255
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 0, 0), prefs, kGrass).overall, 178); // no water: 0.7 x 255
    EXPECT_EQ(ScoreHabitat(Pen(25, 0, 0, 1), prefs, kGrass).overall, 255);
}

TEST(ZooHabitatScore, EmptySurveyScoresNothingForPreferences)
{
    EnclosureHabitat empty;
    const auto score = ScoreHabitat(empty, Prefers("rct2.terrain_surface.grass", 40, true, false), kGrass);
    EXPECT_EQ(score.surface, 0);
    EXPECT_EQ(score.foliage, 0);
    EXPECT_EQ(score.water, 0);
}
