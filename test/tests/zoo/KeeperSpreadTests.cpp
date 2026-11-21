/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/staff/ZookeeperBehaviour.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

// "All my zookeepers keep going into the same pen together" (D-3521): keepers pick their pen from where they stand,
// so a group that starts together all picks the same one and the other pens wait. Scripted: three keepers hired on
// the same spot, a pen each with dung, food stocked so the keepers' only job is cleaning.
class ZooKeeperSpread : public ZooTestFixture
{
protected:
    static constexpr uint32_t kMaxTicks = 12000;
    static constexpr uint32_t kKeepers = 3;

    void SetUp() override
    {
        ZooTestFixture::SetUp();
        const auto* scenario = FindScriptedScenario("m6-variety");
        ASSERT_NE(scenario, nullptr);
        auto options = scenario->defaults;
        options.keepers = kKeepers;
        seed();
        const auto built = scenario->build(gameState(), *context, options);
        ASSERT_TRUE(built.success) << built.error;
        tick(1);
    }

    // Puts `count` piles on the first free tiles of every pen, and keeps every pen fed.
    void soilEveryPen(size_t count)
    {
        auto& zoo = GetZooState(gameState());
        for (const auto& pen : zoo.enclosures.all())
        {
            size_t placed = 0;
            for (const auto& tile : pen.tiles)
            {
                const auto centre = tile.toCoordsXY().toTileCentre();
                if (placed < count && Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0) != nullptr)
                    placed++;
            }
            ASSERT_EQ(placed, count);
        }
    }

    void keepEveryPenFed()
    {
        auto& zoo = GetZooState(gameState());
        for (const auto& pen : zoo.enclosures.all())
            zoo.enclosures.addFood(pen.id, 200);
    }

    // The pens the keepers are visiting (inside or on their way through the gate), by keeper.
    static std::map<uint32_t, EnclosureId> visits()
    {
        std::map<uint32_t, EnclosureId> found;
        for (auto* staff : EntityList<Staff>())
        {
            if (staff->assignedStaffType != StaffType::zookeeper || staff->state != PeepState::tendingEnclosure)
                continue;
            const auto gate = PenVisit::ExitGate(*staff);
            if (!gate.has_value())
                continue;
            if (const auto* pen = PenVisit::PenAt(PenVisit::InsideOf(*gate)))
                found.emplace(staff->id.ToUnderlying(), pen->id);
        }
        return found;
    }

    static size_t dungCount()
    {
        size_t n = 0;
        for (auto* dung : EntityList<Dung>())
        {
            (void)dung;
            n++;
        }
        return n;
    }
};

// A pen with one pile has one visit of work: only one keeper goes in at a time, and every pen is served.
TEST_F(ZooKeeperSpread, KeepersSpreadAcrossPensThatNeedCare)
{
    keepEveryPenFed();
    soilEveryPen(2);
    const auto pens = GetZooState(gameState()).enclosures.all().size();
    ASSERT_GE(pens, kKeepers);

    size_t mostKeepersInOnePen = 0;
    std::set<uint16_t> pensVisited;
    for (uint32_t t = 0; t < kMaxTicks && dungCount() > 0; t++)
    {
        tick(1);
        std::map<uint16_t, size_t> perPen;
        for (const auto& [keeper, pen] : visits())
        {
            perPen[pen.ToUnderlying()]++;
            pensVisited.insert(pen.ToUnderlying());
        }
        for (const auto& [pen, n] : perPen)
            mostKeepersInOnePen = std::max(mostKeepersInOnePen, n);
    }
    EXPECT_EQ(dungCount(), 0u) << "dung left after " << kMaxTicks << " ticks";
    EXPECT_EQ(pensVisited.size(), pens) << "a pen with dung was never visited";
    EXPECT_EQ(mostKeepersInOnePen, 1u) << "keepers piled into one pen that needed one visit";
}

// One pen holding more piles than a keeper cleans in a visit takes a second keeper, but never a third: the
// keepers a pen gets are the visits of work it has (D-3521).
TEST_F(ZooKeeperSpread, ABusyPenTakesAsManyKeepersAsItHasVisitsOfWork)
{
    keepEveryPenFed();
    const auto& pens = GetZooState(gameState()).enclosures.all();
    ASSERT_GE(pens.size(), 1u);
    size_t placed = 0;
    constexpr size_t kTwoVisits = size_t{ kMaxPilesPerVisit } + 4;
    for (const auto& tile : pens.front().tiles)
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        if (placed < kTwoVisits && Dung::create(gameState(), { centre, TileElementHeight(centre) }, 0, 0) != nullptr)
            placed++;
    }
    ASSERT_EQ(placed, kTwoVisits);

    size_t mostKeepersInOnePen = 0;
    for (uint32_t t = 0; t < kMaxTicks && dungCount() > 0; t++)
    {
        tick(1);
        std::map<uint16_t, size_t> perPen;
        for (const auto& [keeper, pen] : visits())
            perPen[pen.ToUnderlying()]++;
        for (const auto& [pen, n] : perPen)
            mostKeepersInOnePen = std::max(mostKeepersInOnePen, n);
    }
    EXPECT_EQ(dungCount(), 0u) << "dung left after " << kMaxTicks << " ticks";
    EXPECT_EQ(mostKeepersInOnePen, 2u) << "a pen with two visits of work gets two keepers, no more and no fewer";
}
