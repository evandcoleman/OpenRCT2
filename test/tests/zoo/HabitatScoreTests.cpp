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

// M21 (D-3106): depth, land share, shade and the wrong exhibit kind.
namespace
{
    // A 5x5 exhibit: `deep` tiles two land steps deep out of `water` flooded ones, `shade` tiles in shade.
    EnclosureHabitat Pool(
        uint16_t water, uint16_t deep, uint16_t shade = 0, ExhibitKind kind = ExhibitKind::water, uint16_t foliage = 0)
    {
        auto habitat = Pen(25, foliage, water);
        habitat.deepWaterTiles = deep;
        habitat.shadeTiles = shade;
        habitat.kind = kind;
        return habitat;
    }

    HabitatPreferences Swimmer(uint8_t minDeep, uint8_t landMin, uint8_t landMax)
    {
        auto prefs = Prefers("", 0, true, true);
        prefs.exhibitKinds = { ExhibitKind::water };
        prefs.water = WaterNeeds{ minDeep, landMin, landMax };
        return prefs;
    }
} // namespace

TEST(ZooHabitatScore, ASwimmerWantsDeepWaterAndTheRightShareOfLand)
{
    const auto otter = Swimmer(4, 40, 70); // 4 deep tiles, 40-70 % dry
    // 8 of 25 flooded (68 % dry), 4 deep: both met.
    EXPECT_EQ(ScoreHabitat(Pool(8, 4), otter, kObjectEntryIndexNull).water, 255);
    // Deep water short: 2 of the 4 wanted.
    EXPECT_EQ(ScoreHabitat(Pool(8, 2), otter, kObjectEntryIndexNull).water, 178); // (127 * 60 + 255 * 40) / 100
    // Shallow only: flooded but nothing at depth (the M17 one-step pond), the depth part is 0.
    EXPECT_EQ(ScoreHabitat(Pool(8, 0), otter, kObjectEntryIndexNull).water, 102); // 255 * 40 / 100
}

TEST(ZooHabitatScore, TooLittleOrTooMuchLandCostsTheLandShare)
{
    const auto otter = Swimmer(1, 40, 70);
    // 24 of 25 flooded: 4 % dry, 36 points below the band: past the 30-point tolerance, so 0.
    EXPECT_EQ(ScoreHabitat(Pool(24, 24), otter, kObjectEntryIndexNull).water, 153); // depth 255 x 60 %
    // All dry but for one deep tile: 96 % dry against a 70 % ceiling, 26 points over: 255 - 26 * 255 / 30 = 34.
    EXPECT_EQ(ScoreHabitat(Pool(1, 1), otter, kObjectEntryIndexNull).water, (255 * 60 + 34 * 40) / 100);
}

TEST(ZooHabitatScore, ASpeciesWithoutWaterNeedsScoresTheOldWay)
{
    // The flamingo's one-step pond: flooded, not deep, and the water part is exactly what it was.
    const auto flamingo = Prefers("", 0, true, true);
    EXPECT_EQ(ScoreHabitat(Pool(3, 0, 0, ExhibitKind::pen), flamingo, kObjectEntryIndexNull).water, 255);
}

TEST(ZooHabitatScore, ShadeIsTheFoliageTermForASpeciesThatWantsIt)
{
    auto penguin = Swimmer(1, 0, 100);
    penguin.shadeShare = 25;
    // 25 % of 25 tiles is 6.25: six shaded tiles are 96 % of the want.
    EXPECT_EQ(ScoreHabitat(Pool(8, 4, 6), penguin, kObjectEntryIndexNull).foliage, 244);
    EXPECT_EQ(ScoreHabitat(Pool(8, 4, 0), penguin, kObjectEntryIndexNull).foliage, 0);
    EXPECT_EQ(ScoreHabitat(Pool(8, 4, 7), penguin, kObjectEntryIndexNull).foliage, 255);
}

TEST(ZooHabitatScore, TheWrongExhibitKindScoresNothing)
{
    const auto otter = Swimmer(1, 0, 100);
    const auto score = ScoreHabitat(Pool(8, 4, 0, ExhibitKind::pen), otter, kObjectEntryIndexNull);
    EXPECT_EQ(score, HabitatScore{});
    EXPECT_GT(ScoreHabitat(Pool(8, 4), otter, kObjectEntryIndexNull).overall, 0);
}
