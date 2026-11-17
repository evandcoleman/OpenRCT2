/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FakeEnclosureMapView.h"

#include <gtest/gtest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// The animal placement tool's preview (enclosure highlight and error), shared with AnimalPlaceAction.

TEST(ZooPlacementCheck, EnclosedRegionReturnsItsTiles)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 });

    const auto check = CheckAnimalPlacement(map, { 5, 5 });

    EXPECT_TRUE(check.enclosed);
    EXPECT_EQ(check.error, kStringIdNone);
    ASSERT_EQ(check.tiles.size(), 9u);
    EXPECT_EQ(check.tiles.front(), TileCoordsXY(4, 4));
    EXPECT_EQ(check.tiles.back(), TileCoordsXY(6, 6));
}

TEST(ZooPlacementCheck, OpenLandIsNotEnclosed)
{
    FakeEnclosureMapView map(16, 16);

    const auto check = CheckAnimalPlacement(map, { 5, 5 });

    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.error, STR_ZOO_AREA_NOT_ENCLOSED);
    EXPECT_TRUE(check.tiles.empty());
}

TEST(ZooPlacementCheck, GapInFenceIsNotEnclosed)
{
    FakeEnclosureMapView map(16, 16);
    map.wall({ 4, 4 }, kWest).wall({ 4, 4 }, kSouth).wall({ 4, 4 }, kNorth); // east edge open

    EXPECT_EQ(CheckAnimalPlacement(map, { 4, 4 }).error, STR_ZOO_AREA_NOT_ENCLOSED);
}

TEST(ZooPlacementCheck, PathTileReportsPath)
{
    FakeEnclosureMapView map(16, 16);
    map.path({ 5, 5 });

    const auto check = CheckAnimalPlacement(map, { 5, 5 });

    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.error, STR_ZOO_ENCLOSURE_HAS_PATH);
}

TEST(ZooPlacementCheck, OversizedRegionReportsTooLarge)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 1, 1 }, { 10, 10 });

    const auto check = CheckAnimalPlacement(map, { 5, 5 }, DetectorOptions{ .maxTiles = 50 });

    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.error, STR_ZOO_ENCLOSURE_TOO_LARGE);
}

// M5: placing a species beside one it doesn't get on with is allowed, with a warning.
namespace
{
    HabitatPreferences WithGroups(std::vector<std::string> groups)
    {
        HabitatPreferences prefs;
        prefs.compatibilityGroups = std::move(groups);
        return prefs;
    }
} // namespace

TEST(ZooPlacementCheck, IncompatibleResidentsWarnButAllowPlacement)
{
    FakeEnclosureMapView map(16, 16);
    map.fenceRect({ 4, 4 }, { 6, 6 });
    const auto flamingo = WithGroups({ "bird", "wetland" });
    const auto zebra = WithGroups({ "african_savanna", "herbivore" });
    const auto meerkat = WithGroups({ "african_savanna", "burrower" });

    const auto check = CheckAnimalPlacement(map, { 5, 5 }, {}, PlacementSpecies{ &flamingo, { &zebra } });
    EXPECT_TRUE(check.enclosed);
    EXPECT_EQ(check.error, kStringIdNone);
    EXPECT_EQ(check.warning, STR_ZOO_INCOMPATIBLE_SPECIES);

    const auto friendly = CheckAnimalPlacement(map, { 5, 5 }, {}, PlacementSpecies{ &meerkat, { &zebra, &meerkat } });
    EXPECT_TRUE(friendly.enclosed);
    EXPECT_EQ(friendly.warning, kStringIdNone);
}

TEST(ZooPlacementCheck, NoWarningWhenTheAreaIsNotEnclosed)
{
    FakeEnclosureMapView map(16, 16);
    const auto flamingo = WithGroups({ "bird" });
    const auto zebra = WithGroups({ "herbivore" });

    const auto check = CheckAnimalPlacement(map, { 5, 5 }, {}, PlacementSpecies{ &flamingo, { &zebra } });
    EXPECT_FALSE(check.enclosed);
    EXPECT_EQ(check.warning, kStringIdNone);
}
