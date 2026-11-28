/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 B3 (D-3738): what a moat holds. A water moat holds every species but a swimmer; a dry moat holds all of them.

#include "FakeEnclosureMapView.h"

#include <gtest/gtest.h>
#include <openrct2/zoo/enclosure/BarrierSecurity.h>
#include <openrct2/zoo/enclosure/MoatEdge.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kStep = 2 * kCoordsZStep;

    // A 3x3 pen at (3,3)..(5,5): fenced on three sides, a moat along the fourth (the y = 2 row).
    FakeEnclosureMapView MoatedPen(MoatKind kind)
    {
        FakeEnclosureMapView view(10, 10);
        for (int32_t y = 3; y <= 5; y++)
            view.wall({ 3, y }, kWest).wall({ 5, y }, kEast);
        for (int32_t x = 3; x <= 5; x++)
        {
            view.wall({ x, 5 }, kNorth);
            if (kind == MoatKind::dry)
                view.height({ x, 2 }, kFakeGroundZ - 2 * kStep);
            else
                view.water({ x, 2 }, kDeepWaterDepthZ);
        }
        return view;
    }

    // Housed in the one pen the occupant stands in, then run through the swimmer rule.
    EnclosureId HousedAfterTheMoatRule(const FakeEnclosureMapView& view, bool isSwimmer)
    {
        EnclosureRegistry registry;
        const std::vector<Occupant> occupants{ { EnclosureId::GetNull(), { 4, 4 } } };
        const auto assignment = registry.recompute(view, occupants);
        EXPECT_FALSE(assignment[0].IsNull()) << "the moat closes the pen for the registry";
        const std::vector<uint8_t> swimmers{ static_cast<uint8_t>(isSwimmer ? 1 : 0) };
        return UnhouseWhereMoatsDoNotHold(view, registry, assignment, swimmers)[0];
    }
} // namespace

TEST(ZooMoatContainment, ASwimmerBehindAWaterMoatIsUnhoused)
{
    EXPECT_TRUE(HousedAfterTheMoatRule(MoatedPen(MoatKind::water), true).IsNull());
}

TEST(ZooMoatContainment, ANonSwimmerStaysHoused)
{
    EXPECT_FALSE(HousedAfterTheMoatRule(MoatedPen(MoatKind::water), false).IsNull());
}

TEST(ZooMoatContainment, ASwimmerBehindADryMoatStaysHoused)
{
    EXPECT_FALSE(HousedAfterTheMoatRule(MoatedPen(MoatKind::dry), true).IsNull());
}

TEST(ZooMoatContainment, ASwimmerInAWallClosedPenStaysHousedWhateverWaterIsInside)
{
    FakeEnclosureMapView view(10, 10);
    view.fenceRect({ 3, 3 }, { 5, 5 });
    view.water({ 4, 4 }, kDeepWaterDepthZ).water({ 3, 4 }, kDeepWaterDepthZ);

    EXPECT_FALSE(HousedAfterTheMoatRule(view, true).IsNull());
}

TEST(ZooMoatContainment, PlacingASwimmerBehindAWaterMoatIsRefused)
{
    const auto view = MoatedPen(MoatKind::water);
    HabitatPreferences otter;
    PlacementSpecies swimmer{ &otter, {}, true };
    PlacementSpecies walker{ &otter, {}, false };

    const auto refused = CheckAnimalPlacement(view, { 4, 4 }, {}, swimmer);
    EXPECT_FALSE(refused.enclosed);
    EXPECT_NE(refused.error, kStringIdNone);
    EXPECT_TRUE(CheckAnimalPlacement(view, { 4, 4 }, {}, walker).enclosed);
    EXPECT_TRUE(CheckAnimalPlacement(MoatedPen(MoatKind::dry), { 4, 4 }, {}, swimmer).enclosed);
}

// Review fix: a moat pen with a deep pool inside holds a land animal and a swimmer in one enclosure, in either order.
TEST(ZooMoatContainment, APoolInsideAMoatPenIsOneEnclosureWhateverTheOccupantOrder)
{
    auto view = MoatedPen(MoatKind::water);
    view.water({ 4, 4 }, kDeepWaterDepthZ);
    const Occupant onLand{ EnclosureId::GetNull(), { 3, 3 } };
    const Occupant inThePool{ EnclosureId::GetNull(), { 4, 4 } };

    for (const auto& occupants : { std::vector<Occupant>{ onLand, inThePool }, std::vector<Occupant>{ inThePool, onLand } })
    {
        EnclosureRegistry registry;
        const auto assignment = registry.recompute(view, occupants);
        EXPECT_EQ(registry.all().size(), 1u);
        EXPECT_FALSE(assignment[0].IsNull());
        EXPECT_EQ(assignment[0], assignment[1]);
    }
}
