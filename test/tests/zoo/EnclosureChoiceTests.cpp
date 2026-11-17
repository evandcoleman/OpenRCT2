/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/ride/ShopItem.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/guest/EnclosureChoice.h>
#include <stdexcept>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

TEST(ZooEnclosureChoiceDraw, SixteenPerSatisfactionPointHalvedForASeenSpecies)
{
    EXPECT_EQ(EnclosureDraw(20, false), 320);
    EXPECT_EQ(EnclosureDraw(20, true), 160);
    EXPECT_EQ(EnclosureDraw(0, false), 0);
    EXPECT_LT(EnclosureDraw(-5, false), 0);
}

TEST(ZooEnclosureChoiceDraw, NearestEdgeByManhattanDistanceTiesByEdgeOrder)
{
    const std::vector<ViewEdge> edges{ { { 4, 3, 14 }, 1 }, { { 7, 3, 14 }, 1 }, { { 3, 5, 14 }, 2 } };
    EXPECT_EQ(NearestViewEdge(edges, { 8, 3 }), edges[1]);
    EXPECT_EQ(NearestViewEdge(edges, { 2, 6 }), edges[2]);
    EXPECT_EQ(NearestViewEdge(edges, { 4, 4 }), edges[0]);
    const std::vector<ViewEdge> tied{ { { 4, 3, 14 }, 1 }, { { 6, 3, 14 }, 1 } };
    EXPECT_EQ(NearestViewEdge(tied, { 5, 3 }), tied[0]);
    EXPECT_FALSE(NearestViewEdge({}, { 5, 3 }).has_value());
}

class ZooEnclosureChoice : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId guestId = EntityId::GetNull();

    // The fixture pen with one capybara at `welfare` and a guest at `guestTile`.
    void buildChoicePark(uint8_t welfare, const TileCoordsXY& guestTile = { 3, 3 })
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal({ 5, 5 }, home);
        ASSERT_NE(animal, nullptr);
        animal->welfare = welfare;
        auto* guest = Guest::generate(tileCentre(guestTile));
        ASSERT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        guestId = guest->id;
    }

    Guest& guest()
    {
        return *gameState().entities.getEntity<Guest>(guestId);
    }

    EnclosureAttractionProvider& provider()
    {
        for (auto* p : context->GetSimModules().attractions().providers())
        {
            if (auto* enclosures = dynamic_cast<EnclosureAttractionProvider*>(p))
                return *enclosures;
        }
        throw std::logic_error("no enclosure provider");
    }

    std::vector<Sim::AttractionCandidate> candidates()
    {
        std::vector<Sim::AttractionCandidate> out;
        provider().appendCandidates(gameState(), guest(), out);
        return out;
    }

    int32_t drawAt(uint8_t welfare)
    {
        buildChoicePark(welfare);
        const auto offered = candidates();
        return offered.size() == 1 ? offered[0].draw : -1;
    }
};

TEST_F(ZooEnclosureChoice, OccupiedPenIsOfferedAtItsDraw)
{
    buildChoicePark(Animal::kMaxNeed);
    const auto offered = candidates();

    ASSERT_EQ(offered.size(), 1u);
    EXPECT_EQ(offered[0].ref, (Sim::AttractionRef{ Sim::AttractionKind::enclosure, home.ToUnderlying() }));
    const auto satisfaction = ViewSatisfaction(provider().audienceOf(home));
    ASSERT_GT(satisfaction, 0);
    EXPECT_EQ(offered[0].draw, EnclosureDraw(satisfaction, false));
}

TEST_F(ZooEnclosureChoice, HigherWelfareRaisesTheDraw)
{
    const auto content = drawAt(Animal::kMaxNeed);
    const auto middling = drawAt(160);
    EXPECT_GT(middling, 0);
    EXPECT_GT(content, middling);
}

TEST_F(ZooEnclosureChoice, SeenSpeciesHalvesTheDraw)
{
    buildChoicePark(Animal::kMaxNeed);
    const auto fresh = candidates();
    ASSERT_EQ(fresh.size(), 1u);
    GetZooState(gameState()).viewHistory.recordFor(guestId, guest().peepId).addSeenSpecies(capybara);

    const auto seen = candidates();

    ASSERT_EQ(seen.size(), 1u);
    EXPECT_EQ(seen[0].draw, fresh[0].draw / 2);
}

TEST_F(ZooEnclosureChoice, PenViewedThisVisitIsExcluded)
{
    buildChoicePark(Animal::kMaxNeed);
    GetZooState(gameState()).viewHistory.recordFor(guestId, guest().peepId).addViewedPen(home);
    EXPECT_TRUE(candidates().empty());

    // An earlier guest with the same entity id viewed it, not this one.
    GetZooState(gameState()).viewHistory.recordFor(guestId, guest().peepId + 1).addViewedPen(home);
    EXPECT_EQ(candidates().size(), 1u);
}

TEST_F(ZooEnclosureChoice, SadOrNeutralPenIsExcluded)
{
    buildChoicePark(kWelfareNeutral);
    EXPECT_TRUE(candidates().empty());
    buildChoicePark(10);
    EXPECT_TRUE(candidates().empty());
}

TEST_F(ZooEnclosureChoice, EmptyPenIsExcluded)
{
    buildChoicePark(Animal::kMaxNeed);
    for (auto* animal : EntityList<Animal>())
        animal->remove(gameState());
    EXPECT_TRUE(candidates().empty());
}

TEST_F(ZooEnclosureChoice, GoalIsTheNearestViewEdge)
{
    buildChoicePark(Animal::kMaxNeed, { 8, 3 });
    const auto east = candidates();
    ASSERT_EQ(east.size(), 1u);
    EXPECT_EQ(east[0].goalTile, (TileCoordsXYZ{ 7, 3, east[0].goalTile.z }));
    EXPECT_EQ(east[0].goalEdge, 1);

    buildChoicePark(Animal::kMaxNeed, { 3, 3 });
    const auto west = candidates();
    ASSERT_EQ(west.size(), 1u);
    EXPECT_EQ(west[0].goalTile, (TileCoordsXYZ{ 4, 3, west[0].goalTile.z }));
}

TEST_F(ZooEnclosureChoice, FarPenNeedsAMap)
{
    // The view edges run along y = 3 (x 4..7); (15, 15) is 12 tiles south of them.
    buildChoicePark(Animal::kMaxNeed, { 15, 15 });
    EXPECT_TRUE(candidates().empty());

    guest().giveItem(ShopItem::map);
    EXPECT_EQ(candidates().size(), 1u);

    buildChoicePark(Animal::kMaxNeed, { 7, 13 });
    EXPECT_EQ(candidates().size(), 1u) << "10 tiles away is still in sight";
}

TEST_F(ZooEnclosureChoice, OfferingDrawsNoRandomNumbers)
{
    buildChoicePark(Animal::kMaxNeed);
    const auto before = ScenarioRandState();
    (void)candidates();
    EXPECT_EQ(ScenarioRandState().s0, before.s0);
    EXPECT_EQ(ScenarioRandState().s1, before.s1);
}
