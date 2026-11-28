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

#include "../TestData.h"
#include "ZooAquariumFixture.h"
#include "ZooParkFileBytes.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/core/Compression.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/Path.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/aquarium/AquariumRide.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/zoo/park/ZooParkChunk.h>

#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kClownfish = "zoo.animal.clownfish";
    constexpr std::string_view kMoonJelly = "zoo.animal.moon_jelly";
    constexpr std::string_view kCapybara = "zoo.animal.capybara";
    constexpr std::string_view kOctopus = "zoo.animal.giant_pacific_octopus";
    constexpr std::string_view kShark = "zoo.animal.blacktip_reef_shark";
    constexpr std::string_view kCrocodile = "zoo.animal.nile_crocodile";
    constexpr std::string_view kReptileHouse = "zoo.ride.house_reptile";

    // M26 A1: a park saved by the last schema 12 build, with the digest of what it does over 30 days. M26 generalises
    // the aquarium into exhibit houses; an aquarium save must keep loading and playing out exactly as before.
    constexpr std::string_view kPinParkName = "aquarium-v12.park";
    constexpr std::string_view kPinDigestName = "aquarium-v12.digest.txt";
    constexpr uint32_t kPinDays = 30;
    constexpr uint32_t kVisitLimit = 10000;

    std::string PinPath(std::string_view name)
    {
        return Path::Combine(TestData::GetBasePath(), u8"zoo", u8"saves", std::string(name));
    }

    std::string ReadTextFile(const std::string& path)
    {
        std::ifstream in(path);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    }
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
        AquariumTank reef{ .kind = DisplayKind::reef, .water = 140, .food = 90, .denSecurity = kTankFull };
        reef.stock = { { loadedIndex(kClownfish), 6 } };
        AquariumTank jelly{ .kind = DisplayKind::jellyfish, .water = 60, .food = 20, .denSecurity = kTankFull };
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
        expectFileRefused(ms);
    }

    // The saved park, as the importer sees it, throws on import (the corrupt-data path).
    void expectFileRefused(MemoryStream& ms)
    {
        ms.SetPosition(0);
        auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
        auto result = importer->LoadFromStream(&ms, false);
        context->GetObjectManager().LoadObjects(result.RequiredObjects);
        EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
    }

    // One aquarium, four stocked tanks, a zookeeper and a rider inside the building mid-visit.
    MemoryStream buildPinPark()
    {
        buildWithKeeper();
        EXPECT_EQ(addTank(DisplayKind::reef).error, GameActions::Status::ok);
        EXPECT_EQ(addTank(DisplayKind::jellyfish).error, GameActions::Status::ok);
        EXPECT_EQ(addTank(DisplayKind::octopusDen).error, GameActions::Status::ok);
        EXPECT_EQ(addTank(DisplayKind::sharkTunnel).error, GameActions::Status::ok);
        EXPECT_EQ(stock(0, kClownfish, 6).error, GameActions::Status::ok);
        EXPECT_EQ(stock(1, kMoonJelly, 4).error, GameActions::Status::ok);
        EXPECT_EQ(stock(2, kOctopus, 1).error, GameActions::Status::ok);
        EXPECT_EQ(stock(3, kShark, 1).error, GameActions::Status::ok);
        ScriptedParkBuilder riders(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        const auto sent = riders.currentRide(ride).boardRiders(kPathFrom, 1).finish();
        EXPECT_TRUE(sent.success) << sent.error;
        const auto rider = sent.riders.empty() ? EntityId::GetNull() : sent.riders.front();
        for (uint32_t t = 0; t < kVisitLimit; t++)
        {
            const auto* guest = gameState().entities.getEntity<Guest>(rider);
            if (guest == nullptr || (guest->state == PeepState::onRide && guest->x == kLocationNull))
                break;
            tick(1);
        }
        tick(100);
        const auto* inside = gameState().entities.getEntity<Guest>(rider);
        EXPECT_TRUE(inside != nullptr && inside->state == PeepState::onRide && inside->x == kLocationNull)
            << "the rider is not mid-visit";
        return save();
    }

    // Loads the park, plays kPinDays days and describes the zoo, its guests and the building, one fact a line.
    std::string digestAfterLoading(MemoryStream& ms)
    {
        EXPECT_TRUE(load(ms));
        tickDays(kPinDays);
        const auto& park = gameState().park;
        std::ostringstream out;
        out << "entityChecksum=" << gameState().entities.getAllEntitiesChecksum().toString().substr(0, 16) << '\n';
        out << "day=" << gameState().date.GetMonthsElapsed() << '/' << gameState().date.GetDay() << '\n';
        out << "cash=" << park.cash << '\n';
        out << "parkRating=" << park.rating << '\n';
        out << "guestsInPark=" << park.numGuestsInPark << '\n';
        out << "admissions=" << park.totalAdmissions << '\n';
        for (const auto& record : aquariums().aquariums)
        {
            const auto* aquarium = GetRide(record.ride);
            out << "ride=" << (aquarium == nullptr ? "-" : aquarium->getName()) << '\n';
            if (aquarium != nullptr)
            {
                out << "ratings=" << aquarium->ratings.excitement << '/' << aquarium->ratings.intensity << '/'
                    << aquarium->ratings.nausea << '\n';
                out << "customers=" << aquarium->totalCustomers << '\n';
            }
            out << "visits=" << record.totals.visits << " donations=" << record.totals.donations
                << " escapes=" << record.totals.escapes << '\n';
            for (const auto& tank : record.tanks)
            {
                out << "tank kind=" << static_cast<int>(tank.kind) << " water=" << static_cast<int>(tank.water)
                    << " food=" << static_cast<int>(tank.food) << " den=" << static_cast<int>(tank.denSecurity)
                    << " stock=";
                for (const auto& row : tank.stock)
                    out << row.species << 'x' << row.count << ',';
                out << '\n';
            }
        }
        return out.str();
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
    ASSERT_EQ(ReadWord(ms, chunk), kZooSchemaVersion);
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
    unknownKind.tanks[0].kind = static_cast<DisplayKind>(kDisplayKindCount);
    expectRefused({ { unknownKind } });

    auto sevenTanks = valid;
    sevenTanks.tanks.assign(kMaxTanksPerAquarium + 1, AquariumTank{ .kind = DisplayKind::jellyfish });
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

// M26 (D-3734): schema 13 lets a record hold any display kind its house's theme allows. The record bytes did not move;
// v12 and older still hold tank kinds only.
TEST_F(ZooAquariumSave, AHouseRoundTrips)
{
    houseObject = kReptileHouse;
    extraSpecies = { kCrocodile };
    buildWithKeeper();
    AquariumRecord record;
    record.ride = ride;
    AquariumTank terrarium{ .kind = DisplayKind::terrarium, .water = 200, .food = 150, .denSecurity = kTankFull };
    terrarium.stock = { { loadedIndex(kCrocodile), 1 } };
    record.tanks = { terrarium, AquariumTank{ .kind = DisplayKind::habitatCase } };
    record.totals = { .visits = 12, .donations = 340, .escapes = 0 };
    aquariums().aquariums = { record };
    auto ms = save();
    aquariums() = {};

    ASSERT_TRUE(load(ms));

    ASSERT_EQ(aquariums().aquariums.size(), 1u);
    EXPECT_EQ(aquariums().aquariums.front(), record);
    EXPECT_EQ(HouseThemeOf(*GetRide(ride)), HouseTheme::reptile) << "the theme comes back from the object, not the save";
}

TEST_F(ZooAquariumSave, ASchemaTwelveKindAboveTheTankRangeIsCorrupt)
{
    houseObject = kReptileHouse;
    buildWithKeeper();
    AquariumRecord record;
    record.ride = ride;
    record.tanks = { AquariumTank{ .kind = DisplayKind::terrarium } };
    aquariums().aquariums = { record };
    auto current = save(Compression::kNoCompressionLevel);
    ASSERT_EQ(ReadWord(current, FindChunkData(current, kZooParkChunkId)), kZooSchemaHouses);
    auto asSchemaTwelve = save(Compression::kNoCompressionLevel);
    WriteWord(asSchemaTwelve, FindChunkData(asSchemaTwelve, kZooParkChunkId), kZooSchemaAquarium);
    ResealParkFile(asSchemaTwelve);

    expectFileRefused(asSchemaTwelve);

    EXPECT_TRUE(load(current)) << "the same record is fine at schema 13";
}

// M26 review: one display its house's theme does not hold is dropped on load (with its stock, as removing it would),
// rather than refusing the whole park.
TEST_F(ZooAquariumSave, AKindTheThemeDoesNotAllowIsDroppedOnLoad)
{
    houseObject = kReptileHouse;
    extraSpecies = { kCrocodile };
    buildWithKeeper();
    AquariumRecord record;
    record.ride = ride;
    AquariumTank reef{ .kind = DisplayKind::reef };
    reef.stock = { { loadedIndex(kClownfish), 4 } };
    AquariumTank terrarium{ .kind = DisplayKind::terrarium };
    terrarium.stock = { { loadedIndex(kCrocodile), 1 } };
    AquariumTank aviary{ .kind = DisplayKind::aviaryRoom };
    record.tanks = { reef, terrarium, aviary };
    aquariums().aquariums = { record };
    auto ms = save();

    ASSERT_TRUE(load(ms));

    ASSERT_EQ(aquariums().aquariums.size(), 1u);
    EXPECT_EQ(aquariums().aquariums.front().tanks, (std::vector<AquariumTank>{ terrarium }));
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

// M26 A1: the characterization pin for the exhibit-house work. The digest was recorded at base, before any M26
// change, by RecordSchemaTwelvePin. If a later step moves a line of it, the aquarium's behaviour moved.
TEST_F(ZooAquariumSave, SchemaTwelveParkLoadsAndSimulatesIdentically)
{
    FileStream fs(PinPath(kPinParkName), FileMode::open);
    MemoryStream ms;
    std::vector<uint8_t> bytes(static_cast<size_t>(fs.GetLength()));
    fs.Read(bytes.data(), bytes.size());
    ms.Write(bytes.data(), bytes.size());

    EXPECT_EQ(digestAfterLoading(ms), ReadTextFile(PinPath(kPinDigestName)));
}

// Not a test: records the pin. Run once at base with
//   ZOO_PIN_OUT=<dir> OpenRCT2Tests --gtest_also_run_disabled_tests --gtest_filter=*RecordSchemaTwelvePin
TEST_F(ZooAquariumSave, DISABLED_RecordSchemaTwelvePin)
{
    const char* dir = std::getenv("ZOO_PIN_OUT");
    ASSERT_NE(dir, nullptr) << "set ZOO_PIN_OUT to the output directory";
    auto ms = buildPinPark();
    ASSERT_FALSE(HasFailure());
    ms.SetPosition(0);
    {
        std::ofstream park(Path::Combine(dir, std::string(kPinParkName)), std::ios::binary);
        park.write(static_cast<const char*>(ms.GetData()), static_cast<std::streamsize>(ms.GetLength()));
    }
    const auto digest = digestAfterLoading(ms);
    std::ofstream(Path::Combine(dir, std::string(kPinDigestName))) << digest;
}
