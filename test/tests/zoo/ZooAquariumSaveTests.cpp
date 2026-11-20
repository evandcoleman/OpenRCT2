/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M24 (D-3417): zoo chunk schema 12 saves each aquarium's tanks, stock, servicing keeper and totals. A schema 11 park
// loads with none; corrupt records refuse the file; records the park no longer backs are dropped on load.

#include "ZooAquariumFixture.h"
#include "ZooParkFileBytes.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/core/Compression.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/park/ZooParkChunk.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
} // namespace

class ZooAquariumSave : public ZooAquariumFixture
{
protected:
    EntityId keeper{ EntityId::GetNull() };

    // The aquarium, a zookeeper and the capybara object (a land species) loaded beside the tank species.
    void buildWithKeeper()
    {
        build();
        if (HasFatalFailure())
            return;
        ScriptedParkBuilder staff(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        const auto hired = staff.zookeeper().finish();
        ASSERT_TRUE(hired.success) << hired.error;
        for (const auto* member : EntityList<Staff>())
            keeper = member->id;
        ASSERT_FALSE(keeper.IsNull());
        ASSERT_NE(context->GetObjectManager().LoadObject(kCapybara), nullptr);
    }

    AquariumState& aquariums()
    {
        return GetZooState(gameState()).aquariums;
    }

    // Two tanks part-used and stocked, the keeper mid-service, totals under way.
    AquariumRecord seededRecord()
    {
        AquariumRecord record;
        record.ride = ride;
        record.serviceKeeper = keeper;
        AquariumTank reef{ .kind = TankKind::reef, .water = 140, .food = 90, .denSecurity = kTankFull };
        reef.stock = { { loadedIndex(kClownfish), 6 } };
        AquariumTank jelly{ .kind = TankKind::jellyfish, .water = 60, .food = 20, .denSecurity = kTankFull };
        jelly.stock = { { loadedIndex(kMoonJelly), 5 } };
        record.tanks = { reef, jelly };
        record.totals = { .visits = 321, .donations = 4567, .escapes = 2 };
        return record;
    }

    MemoryStream save(int16_t compressionLevel = kParkFileNetCompressionLevel)
    {
        MemoryStream ms;
        ParkFileExporter exporter;
        exporter.Export(gameState(), ms, compressionLevel);
        ms.SetPosition(0);
        return ms;
    }

    bool load(MemoryStream& ms)
    {
        ms.SetPosition(0);
        return context->LoadParkFromStream(&ms, "");
    }

    void expectRefused(AquariumState state)
    {
        buildWithKeeper();
        aquariums() = std::move(state);
        auto ms = save();
        ms.SetPosition(0);
        auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
        auto result = importer->LoadFromStream(&ms, false);
        context->GetObjectManager().LoadObjects(result.RequiredObjects);
        EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
    }
};

TEST_F(ZooAquariumSave, TanksStockAndAMidServiceKeeperSurviveARoundTrip)
{
    buildWithKeeper();
    // Inside the building, hidden, 70 ticks into a tank (D-3409).
    auto* staff = gameState().entities.getEntity<Staff>(keeper);
    staff->setState(PeepState::servicingTanks);
    staff->subState = 1;
    staff->moveTo({ kLocationNull, 0, 0 });
    auto seeded = seededRecord();
    seeded.serviceTick = gameState().currentTicks - 70;
    aquariums().aquariums = { seeded };
    const auto before = aquariums();
    auto ms = save();
    aquariums() = {};

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(aquariums(), before);
    ASSERT_NE(aquariums().find(ride), nullptr);
    EXPECT_EQ(aquariums().find(ride)->serviceKeeper, keeper);
    EXPECT_EQ(aquariums().find(ride)->totals.donations, 4567);
    EXPECT_EQ(aquariums().find(ride)->serviceTick, seeded.serviceTick);
    const auto* loaded = gameState().entities.getEntity<Staff>(keeper);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->state, PeepState::servicingTanks);
    EXPECT_EQ(loaded->x, kLocationNull);
}

TEST_F(ZooAquariumSave, SchemaElevenParkLoadsWithNoAquariumState)
{
    buildWithKeeper();
    aquariums().aquariums = { seededRecord() };
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    ASSERT_EQ(ReadWord(ms, chunk), kZooSchemaAquarium);
    WriteWord(ms, chunk, kZooSchemaEncounters);
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(aquariums(), AquariumState{});
    EXPECT_NE(GetRide(ride), nullptr) << "the building itself is on the map, not in the zoo chunk";
}

TEST_F(ZooAquariumSave, CorruptAquariumDataIsRefused)
{
    buildWithKeeper();
    const auto valid = seededRecord();
    const auto other = RideId::FromUnderlying(ride.ToUnderlying() + 1);

    auto unsorted = valid;
    unsorted.ride = other;
    expectRefused({ { unsorted, valid } });
    expectRefused({ { valid, valid } });

    auto unknownKind = valid;
    unknownKind.tanks[0].kind = static_cast<TankKind>(4);
    expectRefused({ { unknownKind } });

    auto sevenTanks = valid;
    sevenTanks.tanks.assign(kMaxTanksPerAquarium + 1, AquariumTank{ .kind = TankKind::jellyfish });
    expectRefused({ { sevenTanks } });

    auto overCapacity = valid;
    overCapacity.tanks[0].stock = { { loadedIndex(kClownfish), 13 } }; // 26 load units in a 24 unit reef
    expectRefused({ { overCapacity } });

    auto unsortedStock = valid;
    unsortedStock.tanks[0].stock = { { loadedIndex(kMoonJelly), 1 }, { loadedIndex(kClownfish), 1 } };
    if (loadedIndex(kMoonJelly) < loadedIndex(kClownfish))
        std::swap(unsortedStock.tanks[0].stock[0], unsortedStock.tanks[0].stock[1]);
    expectRefused({ { unsortedStock } });

    auto emptyRow = valid;
    emptyRow.tanks[0].stock = { { loadedIndex(kClownfish), 0 } };
    expectRefused({ { emptyRow } });
}

TEST_F(ZooAquariumSave, RecordsTheParkNoLongerBacksAreDroppedOnLoad)
{
    buildWithKeeper();
    const auto missingRide = RideId::FromUnderlying(ride.ToUnderlying() + 5);
    auto valid = seededRecord();
    // A land species and an index no object has fall out of the reef; the clownfish stay.
    valid.tanks[0].stock.push_back({ loadedIndex(kCapybara), 2 });
    valid.tanks[0].stock.push_back({ static_cast<ObjectEntryIndex>(kObjectEntryIndexNull - 1), 1 });
    std::ranges::sort(valid.tanks[0].stock, {}, &TankStockRow::species);
    // The keeper is gone: an id that is not a staff member. (The live keeper is walking, not servicing, so it would be
    // released too.)
    valid.serviceKeeper = EntityId::FromUnderlying(keeper.ToUnderlying() + 400);
    auto orphan = seededRecord();
    orphan.ride = missingRide;
    aquariums().aquariums = { valid, orphan };
    auto ms = save();

    ASSERT_TRUE(load(ms));

    ASSERT_EQ(aquariums().aquariums.size(), 1u) << "the record of a ride that no longer exists was kept";
    const auto* record = aquariums().find(ride);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->tanks[0].stock, (std::vector<TankStockRow>{ { loadedIndex(kClownfish), 6 } }));
    EXPECT_TRUE(record->serviceKeeper.IsNull());
    EXPECT_EQ(record->totals.visits, 321u);
}
