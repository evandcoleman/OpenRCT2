/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M23a step 5 (D-3302, D-3303, D-3313): the encounter hatch wall, its detection on a pen's fence ring and when the
// kiosk is open. The simulation that uses the kiosk is later steps.

#include "ZooAnimalFixture.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterKiosk.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/welfare/Habitat.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kHatchId = "zoo.wall.encounter_kiosk";
    constexpr std::string_view kSteelId = "zoo.wall.fence_steel";
    constexpr std::string_view kZebraId = "zoo.animal.zebra";
    constexpr std::string_view kMeerkatId = "zoo.animal.meerkat";
    constexpr std::string_view kCapybaraId = "zoo.animal.capybara";

    constexpr TileCoordsXY kPenMin{ 4, 4 };
    constexpr TileCoordsXY kPenMax{ 9, 8 };
    constexpr TileCoordsXY kHatchPenTile{ 6, 4 }; // on the path side of the pen
    constexpr TileCoordsXY kHatchPathTile{ 6, 3 };
    constexpr Direction kTowardPath = 3;          // from the pen tile (6, 4) to the path (6, 3)
    constexpr Direction kTowardPen = 1;           // and back
    constexpr TileCoordsXY kFarPenTile{ 6, 8 };   // the pen's far (south) side, no path there

    // Where the hatch is attached.
    enum class Side
    {
        penTile,
        pathTile,
    };
} // namespace

class ZooEncounterKiosk : public ZooAnimalFixture
{
protected:
    // A 16x16 park: a footpath along y = 3, a steel-fenced 6x5 pen below it, and `hatch` placed on the pen's boundary.
    void buildPen(const TileCoordsXY& hatchPenTile, Direction towardOutside, Side side, bool withPath = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        if (withPath)
            builder.pathLine({ 3, 3 }, { 10, 3 });
        builder.fenceRect(kPenMin, kPenMax, kSteelId).removeFence(hatchPenTile, towardOutside);
        if (side == Side::penTile)
        {
            builder.fence(hatchPenTile, towardOutside, kHatchId);
        }
        else
        {
            const auto outside = hatchPenTile + TileDirectionDelta[towardOutside];
            builder.fence(outside, DirectionReverse(towardOutside), kHatchId);
        }
        const auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
        zebra = loadSpeciesObject(kZebraId);
        ASSERT_NE(zebra, kObjectEntryIndexNull);
    }

    EnclosureId addPenAnimals(std::initializer_list<ObjectEntryIndex> species)
    {
        pen = encloseAround({ 5, 5 });
        EXPECT_FALSE(pen.IsNull());
        int32_t x = 5;
        for (const auto index : species)
            animals.push_back(spawnAnimal({ x++, 6 }, pen, index));
        tick(1); // the first zoo tick scans habitats
        return pen;
    }

    const EnclosureHabitat* habitat()
    {
        const auto& all = GetZooState(gameState()).habitats;
        const auto it = std::find_if(all.begin(), all.end(), [this](const auto& h) { return h.id == pen; });
        return it == all.end() ? nullptr : &*it;
    }

    ObjectEntryIndex zebra = kObjectEntryIndexNull;
    EnclosureId pen = EnclosureId::GetNull();
    std::vector<Animal*> animals;
};

class ZooEncounterKioskAttached : public ZooEncounterKiosk, public testing::WithParamInterface<Side>
{
};

TEST_P(ZooEncounterKioskAttached, AHatchOnAZebraPenFacingAPathGivesOneKioskWhicheverTileItIsAttachedTo)
{
    buildPen(kHatchPenTile, kTowardPath, GetParam());
    addPenAnimals({ zebra });

    const auto* found = habitat();
    ASSERT_NE(found, nullptr);
    ASSERT_EQ(found->kiosks.size(), 1u);
    const auto& kiosk = found->kiosks.front();
    EXPECT_EQ(kiosk.key.tile, kHatchPenTile) << "keyed by the pen tile it faces out of";
    EXPECT_EQ(kiosk.key.edge, kTowardPath);
    EXPECT_EQ(kiosk.pathTile.x, kHatchPathTile.x);
    EXPECT_EQ(kiosk.pathTile.y, kHatchPathTile.y);
    EXPECT_EQ(kiosk.facing, kTowardPath);
}

TEST_P(ZooEncounterKioskAttached, TheKeyAndTheSpotDoNotDependOnWhichTileTheWallIsAttachedTo)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });
    const auto onPenTile = habitat()->kiosks;

    buildPen(kHatchPenTile, kTowardPath, GetParam());
    pen = EnclosureId::GetNull();
    animals.clear();
    addPenAnimals({ zebra });

    EXPECT_EQ(habitat()->kiosks, onPenTile);
}

INSTANTIATE_TEST_SUITE_P(
    ZooHatchEitherTile, ZooEncounterKioskAttached, testing::Values(Side::penTile, Side::pathTile),
    [](const testing::TestParamInfo<Side>& info) { return info.param == Side::penTile ? "PenTile" : "PathTile"; });

TEST_F(ZooEncounterKiosk, TheSpotIsInTheTileAcrossTheEdgeAQuarterTileFromTheFenceFacingIt)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });

    ASSERT_NE(habitat(), nullptr);
    ASSERT_EQ(habitat()->kiosks.size(), 1u);
    const auto& kiosk = habitat()->kiosks.front();
    // The pen tile's centre moved towards the path by the trough drink-point rule (D-1003): CoordsDirectionDelta / 4.
    const auto expected = kHatchPenTile.toCoordsXY().toTileCentre() + CoordsDirectionDelta[kTowardPath] / 4;
    EXPECT_EQ(kiosk.spot, expected);
    EXPECT_EQ(TileCoordsXY{ kiosk.spot }, kHatchPenTile) << "inside the pen tile";
}

TEST_F(ZooEncounterKiosk, AHatchWithNoPathBesideItGivesNoKiosk)
{
    // The hatch is on the far side of the pen: outside it is bare ground.
    buildPen(kFarPenTile, 1, Side::penTile);
    addPenAnimals({ zebra });

    ASSERT_NE(habitat(), nullptr);
    EXPECT_TRUE(habitat()->kiosks.empty());
}

TEST_F(ZooEncounterKiosk, AHatchOnAPenWithNoPathAnywhereGivesNoKiosk)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile, false);
    addPenAnimals({ zebra });

    ASSERT_NE(habitat(), nullptr);
    EXPECT_TRUE(habitat()->kiosks.empty());
}

TEST_F(ZooEncounterKiosk, ThePenStaysClosedOfKindPenAndNoZebraEscapes)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra, zebra });
    const auto before = enclosure(pen)->tiles;

    tick(1200);

    const auto* after = enclosure(pen);
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->kind, ExhibitKind::pen);
    EXPECT_EQ(after->tiles, before) << "the hatch holds animals in like the fence it replaced";
    for (const auto id : { animals[0]->id, animals[1]->id })
    {
        const auto* zebraNow = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(zebraNow, nullptr);
        EXPECT_NE(zebraNow->state, AnimalState::unhoused);
        EXPECT_TRUE(TileInEnclosure(*after, TileCoordsXY{ zebraNow->getLocation() }));
    }
}

TEST_F(ZooEncounterKiosk, TheHatchsEdgeIsAViewEdgeOfThePen)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });

    const auto& edges = enclosure(pen)->viewEdges;
    const auto it = std::find_if(edges.begin(), edges.end(), [](const ViewEdge& e) {
        return e.pathTile.x == kHatchPathTile.x && e.pathTile.y == kHatchPathTile.y && e.edge == kTowardPen;
    });
    EXPECT_NE(it, edges.end());
}

TEST_F(ZooEncounterKiosk, TheKioskIsOpenWithAZebraAndSellsItsFeedAtItsPrice)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });

    const auto offer = PenOffer(pen);
    ASSERT_TRUE(offer.has_value());
    EXPECT_EQ(offer->species, zebra);
    EXPECT_EQ(offer->kind, EncounterKind::feed);
    EXPECT_EQ(offer->price, 30) << "£3 (D-3304)";
}

TEST_F(ZooEncounterKiosk, TheKioskIsClosedWhenNoAnimalInThePenHasEncounters)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    const auto meerkat = loadSpeciesObject(kMeerkatId);
    ASSERT_NE(meerkat, kObjectEntryIndexNull);
    addPenAnimals({ meerkat });

    ASSERT_EQ(habitat()->kiosks.size(), 1u) << "the hatch is still on the ring";
    EXPECT_FALSE(PenOffer(pen).has_value());
}

TEST_F(ZooEncounterKiosk, TheKioskIsClosedWhenTheOnlyZebraIsIll)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });
    animals[0]->condition = AnimalCondition::ill;

    EXPECT_FALSE(PenOffer(pen).has_value());
}

TEST_F(ZooEncounterKiosk, TheKioskIsClosedWhenTheOnlyZebraIsBelowTheServingWelfare)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    addPenAnimals({ zebra });
    animals[0]->welfare = kServerMinWelfare - 1;

    EXPECT_FALSE(PenOffer(pen).has_value());
}

// D-3652: a flamingo in shallows shows its wade pose, drawn in the swim slot. It is standing, not swimming: it can still
// be served (only a swimmer in the water is out of reach, D-3311).
TEST_F(ZooEncounterKiosk, TheKioskIsOpenWithAFlamingoWadingInTheShallows)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    const auto flamingo = loadSpeciesObject("zoo.animal.flamingo");
    ASSERT_NE(flamingo, kObjectEntryIndexNull);
    addPenAnimals({ flamingo });
    animals[0]->anim = AnimalAnimation::swim; // the wade pose settleLocomotion gives it on a flooded tile

    const auto offer = PenOffer(pen);
    ASSERT_TRUE(offer.has_value()) << "a wading flamingo still serves";
    EXPECT_EQ(offer->species, flamingo);
}

// A swimmer in the water is out of reach of the hatch (D-3311): the capybara serves on land and not while it swims.
TEST_F(ZooEncounterKiosk, TheKioskIsClosedWhenTheOnlyCapybaraIsSwimming)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    const auto capybara = loadSpeciesObject(kCapybaraId);
    ASSERT_NE(capybara, kObjectEntryIndexNull);
    addPenAnimals({ capybara });
    ASSERT_TRUE(PenOffer(pen).has_value()) << "on land it serves";

    animals[0]->anim = AnimalAnimation::swim;
    EXPECT_FALSE(PenOffer(pen).has_value()) << "swimming it does not";
}

TEST_F(ZooEncounterKiosk, TheKioskIsClosedForAnUnknownPen)
{
    buildPen(kHatchPenTile, kTowardPath, Side::penTile);
    EXPECT_FALSE(PenOffer(EnclosureId::FromUnderlying(999)).has_value());
}

namespace
{
    PenAnimal AnimalOf(ObjectEntryIndex species, std::optional<EncounterSpec> encounter, bool eligible = true)
    {
        PenAnimal animal;
        animal.species = species;
        animal.encounter = encounter;
        animal.candidate.welfare = eligible ? 200 : 0;
        return animal;
    }

    constexpr EncounterSpec kFeedThree{ EncounterKind::feed, 30, 6 };
    constexpr EncounterSpec kMeetTwoFifty{ EncounterKind::meet, 25, 6 };
} // namespace

TEST(ZooEncounterKioskOffer, TheLeadingSpeciesIsTheOneWithMostEligibleAnimals)
{
    const std::vector<PenAnimal> pen = {
        AnimalOf(2, kMeetTwoFifty), AnimalOf(1, kFeedThree), AnimalOf(2, kMeetTwoFifty), AnimalOf(1, kFeedThree, false),
    };
    const auto offer = LeadingOffer(pen);
    ASSERT_TRUE(offer.has_value());
    EXPECT_EQ(*offer, (KioskOffer{ 2, EncounterKind::meet, 25 }));
}

TEST(ZooEncounterKioskOffer, ATieGoesToTheLowerSpeciesIndex)
{
    const std::vector<PenAnimal> pen = { AnimalOf(5, kMeetTwoFifty), AnimalOf(3, kFeedThree) };
    const auto offer = LeadingOffer(pen);
    ASSERT_TRUE(offer.has_value());
    EXPECT_EQ(offer->species, 3);
}

TEST(ZooEncounterKioskOffer, IneligibleAndNoEncounterAnimalsDoNotCount)
{
    const std::vector<PenAnimal> pen = {
        AnimalOf(1, kFeedThree, false), AnimalOf(1, kFeedThree, false), AnimalOf(2, std::nullopt), AnimalOf(3, kMeetTwoFifty),
    };
    const auto offer = LeadingOffer(pen);
    ASSERT_TRUE(offer.has_value());
    EXPECT_EQ(offer->species, 3);
    EXPECT_FALSE(LeadingOffer(std::span<const PenAnimal>{}).has_value());
}
