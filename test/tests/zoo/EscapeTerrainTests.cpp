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
#include <openrct2/zoo/entity/EscapeTerrain.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// Where an escaped animal may step (D-1006, D-1012): the tile east of (4,4) is the target.
class ZooEscapeTerrain : public testing::Test
{
protected:
    static constexpr TileCoordsXY kFrom{ 4, 4 };
    static constexpr TileCoordsXY kTo{ 5, 4 };
    FakeEnclosureMapView view{ 10, 10 };

    bool canStep() const
    {
        return CanEscapeeStep(view, kFrom, kTo, kEast);
    }
};

TEST_F(ZooEscapeTerrain, OpenGroundAndGroundLevelPathsAreWalkable)
{
    EXPECT_TRUE(canStep());
    view.path(kTo);
    EXPECT_TRUE(canStep());
}

TEST_F(ZooEscapeTerrain, FenceBlocks)
{
    view.wall(kFrom, kEast);
    EXPECT_FALSE(canStep());
}

TEST_F(ZooEscapeTerrain, TrackStationsAndShopsBlock)
{
    view.track(kTo); // ride track, stations and stalls are all track elements
    EXPECT_FALSE(canStep());
}

TEST_F(ZooEscapeTerrain, EntrancesBlock)
{
    view.entrance(kTo);
    EXPECT_FALSE(canStep());
}

TEST_F(ZooEscapeTerrain, LargeSceneryBlocks)
{
    view.largeScenery(kTo);
    EXPECT_FALSE(canStep());
}

TEST_F(ZooEscapeTerrain, WaterDeeperThanTheClimbLimitBlocks)
{
    view.water(kTo, kEscapeMaxClimb);
    EXPECT_TRUE(canStep()) << "wading depth";
    view.water(kTo, kEscapeMaxClimb + kCoordsZStep);
    EXPECT_FALSE(canStep());
}

TEST_F(ZooEscapeTerrain, LandOutsideTheParkBlocks)
{
    view.unowned(kTo);
    EXPECT_FALSE(canStep());
}
