/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../TestData.h"
#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/management/Finance.h>
#include <openrct2/object/ObjectEntryManager.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/PathAdditionEntry.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/tile_element/PathElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/harness/Scenarios.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    // The fixture path runs along y = 3; (5,3) looks into the pen across its +y edge.
    constexpr TileCoordsXY kViewTile{ 5, 3 };
    constexpr uint32_t kMaxTicksToStartViewing = 600;
    // A full-welfare capybara pen: 40 x (255 - 64) / 382 = 20 satisfaction, so 20 x 10p.
    constexpr int16_t kContentSatisfaction = 20;
    constexpr money64 kContentDonation = kContentSatisfaction * kDonationPerSatisfactionPoint;
} // namespace

class ZooDonation : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId animalId = EntityId::GetNull();
    EntityId guestId = EntityId::GetNull();

    void SetUp() override
    {
        ZooAnimalFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    // The fixture pen with a content capybara, a donation box (or not) on the view tile, and a guest viewing it.
    void buildViewingGuest(bool withBox)
    {
        buildPark();
        if (withBox)
        {
            const auto placed = ScriptedParkBuilder(gameState(), *context).pathAddition(kViewTile, kDonationBoxObject).finish();
            ASSERT_TRUE(placed.success) << placed.error;
        }
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
        auto* animal = spawnAnimal({ 5, 5 }, home);
        ASSERT_NE(animal, nullptr);
        animalId = animal->id;
        auto* guest = Guest::generate(tileCentre(kViewTile));
        ASSERT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        guestId = guest->id;
        for (uint32_t i = 0; i < kMaxTicksToStartViewing && !isViewing(); i++)
            tickWithoutDung(1);
        ASSERT_TRUE(isViewing());
        ASSERT_EQ(TileCoordsXY(CoordsXY{ this->guest().x, this->guest().y }), kViewTile) << "viewing from the box tile";
        clearDung();
        this->animal().welfare = Animal::kMaxNeed;
    }

    Guest& guest()
    {
        return *gameState().entities.getEntity<Guest>(guestId);
    }
    Animal& animal()
    {
        return *gameState().entities.getEntity<Animal>(animalId);
    }
    bool isViewing()
    {
        return guest().state == PeepState::watching && (guest().currentSeat & kSeatFlagAttraction) != 0;
    }
    money64 donationsThisMonth()
    {
        return gameState().park.expenditureTable[0][EnumValue(ExpenditureType::donations)];
    }
};

TEST_F(ZooDonation, ViewerOnABoxTilePaysSatisfactionTimesTenPence)
{
    buildViewingGuest(true);
    guest().cashInPocket = 50.00_GBP;
    guest().cashSpent = 0;
    const auto cashBefore = gameState().park.cash;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().cashInPocket, 50.00_GBP - kContentDonation);
    EXPECT_EQ(guest().cashSpent, kContentDonation);
    EXPECT_EQ(gameState().park.cash, cashBefore + kContentDonation);
    EXPECT_EQ(donationsThisMonth(), kContentDonation);
}

TEST_F(ZooDonation, DonationIsCappedAtTheCashInPocket)
{
    buildViewingGuest(true);
    guest().cashInPocket = 0.50_GBP;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().cashInPocket, 0);
    EXPECT_EQ(donationsThisMonth(), 0.50_GBP);
}

TEST_F(ZooDonation, NoBoxNoDonation)
{
    buildViewingGuest(false);
    guest().cashInPocket = 50.00_GBP;

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().cashInPocket, 50.00_GBP);
    EXPECT_EQ(donationsThisMonth(), 0);
}

TEST_F(ZooDonation, UnhappyViewerDoesNotDonate)
{
    buildViewingGuest(true);
    guest().cashInPocket = 50.00_GBP;
    animal().welfare = 32; // below neutral: viewers are upset

    GuestFinishViewing(guest());

    EXPECT_EQ(guest().cashInPocket, 50.00_GBP);
    EXPECT_EQ(donationsThisMonth(), 0);
}

TEST_F(ZooDonation, NoMoneyParkTakesNoDonations)
{
    buildViewingGuest(true);
    guest().cashInPocket = 50.00_GBP;
    gameState().park.flags.set(ParkFlag::noMoney);

    GuestFinishViewing(guest());

    gameState().park.flags.unset(ParkFlag::noMoney);
    EXPECT_EQ(guest().cashInPocket, 50.00_GBP);
    EXPECT_EQ(donationsThisMonth(), 0);
}

TEST_F(ZooDonation, DonationDrawsNoRandomNumbers)
{
    buildViewingGuest(true);
    guest().cashInPocket = 50.00_GBP;
    // The same view without a box draws exactly what a view with one does.
    auto& path = *MapGetPathElementAt(TileCoordsXYZ{ guest().nextLoc });
    ASSERT_TRUE(path.hasAddition());
    const auto before = ScenarioRandState();

    GuestFinishViewing(guest());

    EXPECT_EQ(ScenarioRandState().s0, before.s0);
    EXPECT_EQ(ScenarioRandState().s1, before.s1);
}

TEST_F(ZooDonation, DonationBoxObjectIsAFlaggedLampStyleAddition)
{
    auto& objectManager = context->GetObjectManager();
    ASSERT_NE(objectManager.LoadObject(kDonationBoxObject), nullptr);
    const auto index = objectManager.GetLoadedObjectEntryIndex(kDonationBoxObject);
    const auto* entry = ObjectEntryManager::GetObjectEntry<PathAdditionEntry>(index);
    ASSERT_NE(entry, nullptr);
    EXPECT_TRUE(entry->flags.has(PathAdditionFlag::isDonationBox));
    EXPECT_EQ(entry->draw_type, PathAdditionDrawType::light);
}

// Parks saved before the donations column existed read it as zero, whatever the last game left behind.
// Characterisation (D-1507): a save that predates the donations column loads it as zero, because loading resets the
// finance history (Park::Initialise) before ParkFile reads the min(saved, current) columns it has.
TEST_F(ZooDonation, OldSaveReadsADonationsColumnOfZero)
{
    buildPark();
    for (auto& month : gameState().park.expenditureTable)
        month[EnumValue(ExpenditureType::donations)] = 1234;

    ASSERT_TRUE(context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park")));

    for (const auto& month : gameState().park.expenditureTable)
        EXPECT_EQ(month[EnumValue(ExpenditureType::donations)], 0);
}
