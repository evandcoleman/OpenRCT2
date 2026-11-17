/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <cstring>
#include <tuple>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/core/Compression.h>
#include <openrct2/core/Crypt.h>
#include <openrct2/core/DataSerialiser.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/park/ZooParkChunk.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kAnimals = 3;

    // Every saved field of an animal, as the desync snapshot serialises it.
    std::vector<uint8_t> SerialiseAnimal(Animal& animal)
    {
        MemoryStream ms;
        DataSerialiser ds(true, ms);
        animal.serialise(ds);
        const auto* data = static_cast<const uint8_t*>(ms.GetData());
        return { data, data + ms.GetLength() };
    }

    struct ZooSnapshot
    {
        std::vector<Enclosure> enclosures;
        uint16_t nextId{};
        std::vector<std::pair<EntityId, std::vector<uint8_t>>> animals;
        std::vector<std::pair<EntityId, uint32_t>> keepersFed;
        ViewCooldowns viewCooldowns;

        bool operator==(const ZooSnapshot&) const = default;
    };

    ZooSnapshot TakeSnapshot(GameState_t& gameState)
    {
        ZooSnapshot snapshot;
        const auto& registry = GetZooState(gameState).enclosures;
        snapshot.enclosures = registry.all();
        snapshot.nextId = registry.nextId();
        snapshot.viewCooldowns = GetZooState(gameState).viewCooldowns;
        for (auto* animal : EntityList<Animal>())
            snapshot.animals.emplace_back(animal->id, SerialiseAnimal(*animal));
        for (auto* staff : EntityList<Staff>())
        {
            if (staff->assignedStaffType == StaffType::zookeeper)
                snapshot.keepersFed.emplace_back(staff->id, staff->staffAnimalsFed);
        }
        return snapshot;
    }

    uint8_t* MutableBytes(MemoryStream& ms)
    {
        return static_cast<uint8_t*>(const_cast<void*>(ms.GetData()));
    }

    // Offset of a chunk's entry in the chunk table, or 0 when absent.
    size_t FindChunkEntry(const MemoryStream& ms, uint32_t chunkId)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20;
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        uint32_t numChunks{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        for (uint32_t i = 0; i < numChunks; i++)
        {
            const size_t entry = kHeaderSize + i * kChunkEntrySize;
            uint32_t id{};
            std::memcpy(&id, bytes + entry, sizeof(id));
            if (id == chunkId)
                return entry;
        }
        return 0;
    }

    // Offset of a chunk's data inside an uncompressed park file, or 0 when absent.
    size_t FindChunkData(const MemoryStream& ms, uint32_t chunkId)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20; // id u32, offset u64, length u64
        const auto entry = FindChunkEntry(ms, chunkId);
        if (entry == 0)
            return 0;
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        uint32_t numChunks{};
        uint64_t offset{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        std::memcpy(&offset, bytes + entry + sizeof(uint32_t), sizeof(offset));
        return kHeaderSize + numChunks * kChunkEntrySize + offset;
    }

    // Rewrites the FNV-1a checksum in the header after the payload has been patched.
    void ResealParkFile(MemoryStream& ms)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20;
        constexpr size_t kChecksumOffset = 36; // after magic, versions, chunk count, sizes, compression
        auto* bytes = MutableBytes(ms);
        uint32_t numChunks{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        const size_t dataStart = kHeaderSize + numChunks * kChunkEntrySize;
        const auto checksum = Crypt::FNV1a(bytes + dataStart, ms.GetLength() - dataStart);
        std::memcpy(bytes + kChecksumOffset, checksum.data(), checksum.size());
    }
} // namespace

class ZooParkFile : public ZooTestFixture
{
protected:
    // The 32x32 loop park: a 7x7 pen inside a 9x9 path loop, three capybaras, one keeper, free entry.
    void buildZooPark()
    {
        seed();
        auto builder = ScriptedParkBuilder(gameState(), *context);
        builder.map(32, 32)
            .flatLand(14)
            .ownAll()
            .unown({ 1, 16 }, { 2, 16 })
            .parkEntrance({ 3, 16 }, 2)
            .pathLine({ 1, 16 }, { 2, 16 })
            .peepSpawn({ 1, 16 }, 0)
            .pathLine({ 4, 16 }, { 8, 16 })
            .pathLine({ 8, 12 }, { 16, 12 })
            .pathLine({ 16, 12 }, { 16, 20 })
            .pathLine({ 16, 20 }, { 8, 20 })
            .pathLine({ 8, 20 }, { 8, 12 })
            .fenceRect({ 9, 13 }, { 15, 19 });
        for (uint32_t i = 0; i < kAnimals; i++)
            builder.animal({ 11 + static_cast<int32_t>(i), 16 });
        auto result = builder.zookeeper().entranceFee(0).openPark().finish();
        ASSERT_TRUE(result.success) << result.error;
        seed();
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
};

TEST_F(ZooParkFile, RoundTripPreservesAnimalsAndEnclosures)
{
    buildZooPark();
    tickDays(3);
    const auto before = TakeSnapshot(gameState());
    ASSERT_EQ(before.animals.size(), kAnimals);
    ASSERT_EQ(before.enclosures.size(), 1u);
    ASSERT_EQ(before.keepersFed.size(), 1u);
    ASSERT_GT(before.keepersFed[0].second, 0u) << "the keeper should have fed by day 3";
    ASSERT_GT(before.enclosures[0].stats.views, 0u) << "guests should have viewed by day 3";

    auto ms = save();
    ASSERT_TRUE(load(ms));

    const auto after = TakeSnapshot(gameState());
    EXPECT_EQ(after.enclosures, before.enclosures);
    EXPECT_EQ(after.nextId, before.nextId);
    EXPECT_EQ(after.animals, before.animals);
    EXPECT_EQ(after.keepersFed, before.keepersFed);
    ASSERT_FALSE(before.viewCooldowns.entries().empty()) << "guests should be cooling down after views";
    EXPECT_EQ(after.viewCooldowns, before.viewCooldowns);
}

// M4 (D-1005): health and the fright counter are saved in zoo chunk schema 3.
TEST_F(ZooParkFile, AnimalHealthAndFrightsSurviveSaveAndLoad)
{
    buildZooPark();
    tick(1);
    std::vector<std::pair<EntityId, uint8_t>> health;
    uint8_t next = 70;
    for (auto* animal : EntityList<Animal>())
    {
        animal->health = next++;
        health.emplace_back(animal->id, animal->health);
    }
    GetZooState(gameState()).guestsScared = 5;

    auto ms = save();
    ASSERT_TRUE(load(ms));

    for (const auto& [id, expected] : health)
    {
        auto* animal = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(animal, nullptr);
        EXPECT_EQ(animal->health, expected);
    }
    EXPECT_EQ(GetZooState(gameState()).guestsScared, 5u);
}

// M5: habitat and social needs are saved with health in zoo chunk schema 4.
TEST_F(ZooParkFile, HabitatAndSocialNeedsSurviveSaveAndLoad)
{
    buildZooPark();
    tick(1);
    std::vector<std::tuple<EntityId, uint8_t, uint8_t>> expected;
    uint8_t next = 30;
    for (auto* animal : EntityList<Animal>())
    {
        animal->habitat = next++;
        animal->social = next++;
        expected.emplace_back(animal->id, animal->habitat, animal->social);
    }

    auto ms = save();
    ASSERT_TRUE(load(ms));

    for (const auto& [id, habitat, social] : expected)
    {
        auto* animal = gameState().entities.getEntity<Animal>(id);
        ASSERT_NE(animal, nullptr);
        EXPECT_EQ(animal->habitat, habitat);
        EXPECT_EQ(animal->social, social);
    }
}

TEST_F(ZooParkFile, SchemaTwoParkLoadsWithHealthyAnimals)
{
    buildZooPark();
    tick(1);
    for (auto* animal : EntityList<Animal>())
        animal->health = 10;
    GetZooState(gameState()).guestsScared = 5;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    const uint32_t schemaTwo = 2;
    std::memcpy(MutableBytes(ms) + chunk, &schemaTwo, sizeof(schemaTwo));
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    size_t animals = 0;
    for (const auto* animal : EntityList<Animal>())
    {
        EXPECT_EQ(animal->health, Animal::kMaxNeed);
        animals++;
    }
    EXPECT_EQ(animals, kAnimals);
    EXPECT_EQ(GetZooState(gameState()).guestsScared, 0u);
}

// M8 (D-1802): the rides-enabled flag is saved in zoo chunk schema 6.
TEST_F(ZooParkFile, Schema6RoundTripsRidesEnabled)
{
    for (const bool enabled : { true, false })
    {
        buildZooPark();
        GetZooState(gameState()).features.ridesEnabled = enabled;
        auto ms = save();
        GetZooState(gameState()).features.ridesEnabled = !enabled;
        ASSERT_TRUE(load(ms));
        EXPECT_EQ(GetZooState(gameState()).features.ridesEnabled, enabled);
    }
}

TEST_F(ZooParkFile, Schema5LoadsRidesOff)
{
    buildZooPark();
    GetZooState(gameState()).features.ridesEnabled = true;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    const uint32_t schemaFive = 5;
    std::memcpy(MutableBytes(ms) + chunk, &schemaFive, sizeof(schemaFive));
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    EXPECT_FALSE(GetZooState(gameState()).features.ridesEnabled);
    EXPECT_FALSE(GetZooState(gameState()).enclosures.all().empty());
}

TEST_F(ZooParkFile, CorruptRidesEnabledRefused)
{
    buildZooPark();
    GetZooState(gameState()).features.ridesEnabled = true;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto entry = FindChunkEntry(ms, kZooParkChunkId);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    uint64_t length{};
    std::memcpy(&length, MutableBytes(ms) + entry + sizeof(uint32_t) + sizeof(uint64_t), sizeof(length));
    // The flag ends the chunk; OrcaStream stores integers up to 32 bits as uint32.
    auto* flag = MutableBytes(ms) + chunk + length - sizeof(uint32_t);
    uint32_t stored{};
    std::memcpy(&stored, flag, sizeof(stored));
    ASSERT_EQ(stored, 1u);
    const uint32_t corrupt = 2;
    std::memcpy(flag, &corrupt, sizeof(corrupt));
    ResealParkFile(ms);

    auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
    auto result = importer->LoadFromStream(&ms, false);
    context->GetObjectManager().LoadObjects(result.RequiredObjects);
    EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
}

TEST_F(ZooParkFile, UpstreamFormatFileLoadsWithEmptyZoo)
{
    // Leave a zoo behind first, so stale state from the previous game would show.
    buildZooPark();
    tick(1);
    ASSERT_FALSE(GetZooState(gameState()).enclosures.all().empty());

    const auto path = TestData::GetParkPath("EverythingPark.park");
    FileStream fs(path, FileMode::open);
    const auto header = fs.ReadValue<std::array<uint32_t, 2>>(); // magic, target version
    ASSERT_LT(header[1], kParkFileCurrentVersion) << "fixture must be an older version";
    fs.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&fs, path));

    EXPECT_TRUE(GetZooState(gameState()).enclosures.all().empty());
    EXPECT_EQ(GetZooState(gameState()).enclosures.nextId(), 0);
    EXPECT_EQ(EntityList<Animal>().begin(), EntityList<Animal>().end());
    EXPECT_GT(gameState().park.numGuestsInPark, 0u) << "upstream entities still load";
}

TEST_F(ZooParkFile, FutureZooSchemaFailsCleanly)
{
    buildZooPark();
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u) << "saves must carry the zoo chunk";
    uint32_t schema{};
    std::memcpy(&schema, MutableBytes(ms) + chunk, sizeof(schema));
    ASSERT_EQ(schema, kZooSchemaVersion);
    const uint32_t future = kZooSchemaVersion + 1;
    std::memcpy(MutableBytes(ms) + chunk, &future, sizeof(future));
    ResealParkFile(ms);

    auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
    auto result = importer->LoadFromStream(&ms, false);
    context->GetObjectManager().LoadObjects(result.RequiredObjects);
    EXPECT_THROW(importer->Import(gameState()), UnsupportedZooSchemaException);
}

TEST_F(ZooParkFile, SimulationContinuesIdenticallyAfterReload)
{
    buildZooPark();
    tickDays(5);
    auto saved = save();

    const auto ticks = tickDays(5);
    const auto straightEntities = gameState().entities.getAllEntitiesChecksum().raw;
    const auto straightZoo = TakeSnapshot(gameState());
    const auto straightCash = gameState().park.cash;
    const auto straightGuests = gameState().park.numGuestsInPark;
    ASSERT_GT(straightGuests, 0u);

    ASSERT_TRUE(load(saved));
    tick(ticks);

    EXPECT_EQ(gameState().entities.getAllEntitiesChecksum().raw, straightEntities);
    EXPECT_EQ(TakeSnapshot(gameState()), straightZoo);
    EXPECT_EQ(gameState().park.cash, straightCash);
    EXPECT_EQ(gameState().park.numGuestsInPark, straightGuests);
}

TEST_F(ZooParkFile, OutOfRangeAnimalFieldsAreSanitisedOnLoad)
{
    buildZooPark();
    tick(1);
    auto* corrupt = *EntityList<Animal>().begin();
    const auto corruptId = corrupt->id;
    corrupt->anim = static_cast<AnimalAnimation>(200);   // indexes the species' animation table
    corrupt->state = static_cast<AnimalState>(99);       // no such state
    corrupt->routeDirection = 200;                       // indexes CoordsDirectionDelta
    corrupt->routeFrom = { 3, 3 };
    auto ms = save();
    ASSERT_TRUE(load(ms));

    const auto* animal = gameState().entities.getEntity<Animal>(corruptId);
    ASSERT_NE(animal, nullptr);
    EXPECT_EQ(animal->anim, AnimalAnimation::idle);
    EXPECT_EQ(animal->state, AnimalState::idle);
    EXPECT_EQ(animal->routeDirection, 0);
    EXPECT_EQ(animal->routeFrom, TileCoordsXY(-1, -1));
    for (const auto* other : EntityList<Animal>())
    {
        EXPECT_LT(other->anim, AnimalAnimation::count);
        EXPECT_LT(other->routeDirection, 8);
    }
    tickDays(1); // and it carries on living
    EXPECT_NE(gameState().entities.getEntity<Animal>(corruptId), nullptr);
}

TEST_F(ZooParkFile, MoreEnclosuresThanAnimalsCanFillIsCorrupt)
{
    buildZooPark();
    auto& zoo = GetZooState(gameState());
    auto enclosures = zoo.enclosures.all();
    ASSERT_EQ(enclosures.size(), 1u);
    // Every live enclosure holds an animal, so a park never has more than kMaxAnimalsInPark.
    for (uint16_t id = 1; id <= kMaxAnimalsInPark; id++)
        enclosures.push_back({ EnclosureId::FromUnderlying(id), {}, {}, std::nullopt, 0, {}, {} });
    zoo.enclosures = EnclosureRegistry(std::move(enclosures), kMaxAnimalsInPark + 1);
    auto ms = save();

    auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
    auto result = importer->LoadFromStream(&ms, false);
    context->GetObjectManager().LoadObjects(result.RequiredObjects);
    EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
}

TEST_F(ZooParkFile, CurrentVersionParkWithoutZooChunkIsRejected)
{
    // A v64+ file with no zoo chunk wasn't written by this build (perhaps by an upstream build
    // whose v64 means something else), so its animal entities can't be trusted.
    buildZooPark();
    auto ms = save(Compression::kNoCompressionLevel);
    const auto entry = FindChunkEntry(ms, kZooParkChunkId);
    ASSERT_NE(entry, 0u);
    const uint32_t unknownChunk = 0x7F; // a module id nothing registers
    std::memcpy(MutableBytes(ms) + entry, &unknownChunk, sizeof(unknownChunk));

    auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
    auto result = importer->LoadFromStream(&ms, false);
    context->GetObjectManager().LoadObjects(result.RequiredObjects);
    EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
}

TEST_F(ZooParkFile, TruncatedZooChunkFailsCleanly)
{
    // The data ends partway through the zoo chunk, with sizes and checksum fixed up so the zoo
    // reader is the one that runs out. (OrcaStream ignores declared chunk lengths, so shortening
    // the table entry alone truncates nothing.)
    constexpr size_t kHeaderSize = 64;
    constexpr size_t kNumChunksOffset = 12;
    constexpr size_t kUncompressedSizeOffset = 16;
    constexpr size_t kCompressedSizeOffset = 28;
    constexpr size_t kChunkEntrySize = 20;
    buildZooPark();
    tickDays(3); // so the chunk carries enclosure tiles, stats and view cooldowns
    const auto pristine = save(Compression::kNoCompressionLevel);
    const auto* bytes = static_cast<const uint8_t*>(pristine.GetData());
    const auto zooData = FindChunkData(pristine, kZooParkChunkId);
    ASSERT_NE(zooData, 0u);
    uint32_t numChunks{};
    std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
    const size_t dataStart = kHeaderSize + numChunks * kChunkEntrySize;

    uint64_t zooLength{};
    std::memcpy(
        &zooLength, bytes + FindChunkEntry(pristine, kZooParkChunkId) + sizeof(uint32_t) + sizeof(uint64_t),
        sizeof(zooLength));
    ASSERT_GT(zooLength, 200u);

    // The last cut keeps the whole chunk: the control that proves the surgery itself is sound.
    for (const size_t cut : { size_t{ 2 }, size_t{ 40 }, size_t{ 200 }, static_cast<size_t>(zooLength) })
    {
        const size_t end = zooData + cut;
        ASSERT_LT(end, pristine.GetLength());
        MemoryStream ms;
        ms.Write(bytes, end);
        auto* out = MutableBytes(ms);
        // Chunks stored after the zoo chunk are gone: give their entries ids nothing reads.
        for (uint32_t i = 0; i < numChunks; i++)
        {
            const size_t entry = kHeaderSize + i * kChunkEntrySize;
            uint64_t offset{};
            std::memcpy(&offset, out + entry + sizeof(uint32_t), sizeof(offset));
            if (dataStart + offset > zooData)
            {
                const uint32_t unread = 0x7E00 + i;
                std::memcpy(out + entry, &unread, sizeof(unread));
            }
        }
        const uint64_t dataSize = end - dataStart;
        std::memcpy(out + kUncompressedSizeOffset, &dataSize, sizeof(dataSize));
        std::memcpy(out + kCompressedSizeOffset, &dataSize, sizeof(dataSize));
        ResealParkFile(ms);
        ms.SetPosition(0);

        auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
        auto result = importer->LoadFromStream(&ms, false);
        context->GetObjectManager().LoadObjects(result.RequiredObjects);
        if (cut == zooLength)
            EXPECT_NO_THROW(importer->Import(gameState())) << "the whole zoo chunk must still load";
        else
            EXPECT_THROW(importer->Import(gameState()), IOException) << "zoo chunk cut after " << cut << " bytes";
    }
}

TEST_F(ZooParkFile, DungSurvivesSaveAndLoad)
{
    buildZooPark();
    tick(1);
    const auto* animal = *EntityList<Animal>().begin();
    ASSERT_NE(animal, nullptr);
    const auto* dung = Dung::create(gameState(), animal->getLocation(), animal->speciesIndex, 1234);
    ASSERT_NE(dung, nullptr);
    const auto id = dung->id;
    const auto location = dung->getLocation();

    auto ms = save();
    ASSERT_TRUE(load(ms));

    const auto* loaded = gameState().entities.getEntity<Dung>(id);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->getLocation(), location);
    EXPECT_EQ(loaded->speciesIndex, animal->speciesIndex);
    EXPECT_EQ(loaded->droppedTick, 1234u);
}

namespace
{
    // Distinctive peep ids, so a test can find their records' bytes in the zoo chunk.
    constexpr uint32_t kMarkedPeepIdA = 0xC0FFEE01;
    constexpr uint32_t kMarkedPeepIdB = 0xC0FFEE02;
    constexpr TileCoordsXY kGuestTile{ 8, 16 };

    size_t FindBytes(const MemoryStream& ms, size_t from, uint32_t value)
    {
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        for (size_t i = from; i + sizeof(value) <= ms.GetLength(); i++)
        {
            if (std::memcmp(bytes + i, &value, sizeof(value)) == 0)
                return i;
        }
        return 0;
    }

    Sim::AttractionGoal GoalAt(EnclosureId pen, const ViewEdge& edge)
    {
        return { { Sim::AttractionKind::enclosure, pen.ToUnderlying() }, edge.pathTile, edge.edge, 1234 };
    }
} // namespace

class ZooParkFileGuests : public ZooParkFile
{
protected:
    std::vector<EntityId> guests;
    EnclosureId pen = EnclosureId::GetNull();
    ViewEdge edge;

    // The loop park after one tick (enclosures computed), with `count` guests standing on the loop.
    void buildWithGuests(uint32_t count)
    {
        guests.clear();
        buildZooPark();
        tick(1);
        const auto& enclosures = GetZooState(gameState()).enclosures.all();
        ASSERT_EQ(enclosures.size(), 1u);
        pen = enclosures.front().id;
        ASSERT_FALSE(enclosures.front().viewEdges.empty());
        edge = enclosures.front().viewEdges.front();
        for (uint32_t i = 0; i < count; i++)
        {
            const auto location = CoordsXYZ{ kGuestTile.toCoordsXY().toTileCentre(), 14 * kCoordsZStep };
            auto* guest = Guest::generate(location);
            ASSERT_NE(guest, nullptr);
            guests.push_back(guest->id);
        }
    }

    Guest& guest(size_t i)
    {
        return *gameState().entities.getEntity<Guest>(guests[i]);
    }

    ZooState& zoo()
    {
        return GetZooState(gameState());
    }

    void expectImportThrows(MemoryStream& ms)
    {
        ms.SetPosition(0);
        auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
        auto result = importer->LoadFromStream(&ms, false);
        context->GetObjectManager().LoadObjects(result.RequiredObjects);
        EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
    }
};

TEST_F(ZooParkFileGuests, ViewHistoryAndGoalsRoundTrip)
{
    buildWithGuests(2);
    auto& first = zoo().viewHistory.recordFor(guests[0], guest(0).peepId);
    first.addViewedPen(pen);
    first.addSeenSpecies(3);
    first.addSeenSpecies(1);
    first.addGaveUpPen(EnclosureId::FromUnderlying(7));
    first.addGaveUpPen(EnclosureId::FromUnderlying(2));
    first.favouriteSpecies = 3;
    first.favouriteRating = 37;
    zoo().viewHistory.recordFor(guests[1], guest(1).peepId).addViewedPen(pen);
    zoo().attractionGoals.set(guests[1], guest(1).peepId, GoalAt(pen, edge));
    const auto history = zoo().viewHistory;
    const auto goals = zoo().attractionGoals;
    auto ms = save();

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(zoo().viewHistory, history);
    EXPECT_EQ(zoo().attractionGoals, goals);
    EXPECT_EQ(zoo().viewHistory.records().size(), 2u);
    EXPECT_EQ(zoo().attractionGoals.entries().size(), 1u);
}

TEST_F(ZooParkFileGuests, SchemaFourParkLoadsWithNoHistoryOrGoals)
{
    buildWithGuests(1);
    zoo().viewHistory.recordFor(guests[0], guest(0).peepId).addViewedPen(pen);
    zoo().attractionGoals.set(guests[0], guest(0).peepId, GoalAt(pen, edge));
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    const uint32_t schemaFour = 4;
    std::memcpy(MutableBytes(ms) + chunk, &schemaFour, sizeof(schemaFour));
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    EXPECT_TRUE(zoo().viewHistory.records().empty());
    EXPECT_TRUE(zoo().attractionGoals.entries().empty());
    EXPECT_FALSE(zoo().enclosures.all().empty());
}

TEST_F(ZooParkFileGuests, StaleRecordsAndBadGoalsAreDroppedOnLoad)
{
    buildWithGuests(5);
    const auto departed = EntityId::FromUnderlying(kMaxEntities - 1);
    ASSERT_EQ(gameState().entities.getEntity<Guest>(departed), nullptr);
    zoo().viewHistory.recordFor(guests[0], guest(0).peepId).addViewedPen(pen);
    zoo().viewHistory.recordFor(departed, 77).addViewedPen(pen);
    zoo().viewHistory.recordFor(guests[1], guest(1).peepId + 1).addViewedPen(pen); // an earlier guest's
    auto offMap = GoalAt(pen, edge);
    offMap.tile = { 200, 200, edge.pathTile.z };
    auto badEdge = GoalAt(pen, edge);
    badEdge.edge = 4;
    auto ride = GoalAt(pen, edge);
    ride.ref.kind = Sim::AttractionKind::ride;
    zoo().attractionGoals.set(guests[0], guest(0).peepId, GoalAt(pen, edge));
    zoo().attractionGoals.set(guests[1], guest(1).peepId, GoalAt(EnclosureId::FromUnderlying(999), edge));
    zoo().attractionGoals.set(guests[2], guest(2).peepId, offMap);
    zoo().attractionGoals.set(guests[3], guest(3).peepId, badEdge);
    zoo().attractionGoals.set(guests[4], guest(4).peepId, ride);
    zoo().attractionGoals.set(departed, 77, GoalAt(pen, edge));
    auto ms = save();

    ASSERT_TRUE(load(ms));

    const auto& records = zoo().viewHistory.records();
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records.begin()->first, guests[0]);
    const auto& goals = zoo().attractionGoals.entries();
    ASSERT_EQ(goals.size(), 1u);
    EXPECT_EQ(goals.begin()->first, guests[0]);
}

TEST_F(ZooParkFileGuests, OverfullOrUnsortedListsAreCorrupt)
{
    buildWithGuests(1);
    auto& record = zoo().viewHistory.recordFor(guests[0], guest(0).peepId);
    for (uint16_t id = 0; id <= kMaxViewedPensPerGuest; id++)
        record.viewedPens.push_back(EnclosureId::FromUnderlying(id));
    auto overfull = save();
    expectImportThrows(overfull);

    buildWithGuests(1);
    zoo().viewHistory.recordFor(guests[0], guest(0).peepId).seenSpecies = { 4, 2 };
    auto unsorted = save();
    expectImportThrows(unsorted);

    buildWithGuests(1);
    zoo().viewHistory.recordFor(guests[0], guest(0).peepId).gaveUpPens = { EnclosureId::FromUnderlying(3),
                                                                           EnclosureId::FromUnderlying(3) };
    auto duplicated = save();
    expectImportThrows(duplicated);
}

TEST_F(ZooParkFileGuests, UnsortedOrDuplicateGuestIdsAreCorrupt)
{
    for (const bool duplicate : { false, true })
    {
        buildWithGuests(0);
        const auto low = EntityId::FromUnderlying(10);
        const auto high = EntityId::FromUnderlying(20);
        zoo().viewHistory.recordFor(low, kMarkedPeepIdA);
        zoo().viewHistory.recordFor(high, kMarkedPeepIdB);
        auto ms = save(Compression::kNoCompressionLevel);
        const auto chunk = FindChunkData(ms, kZooParkChunkId);
        ASSERT_NE(chunk, 0u);
        // Each record starts with its guest id followed by the peep id (OrcaStream stores both as 32 bits).
        const auto first = FindBytes(ms, chunk, kMarkedPeepIdA);
        const auto second = FindBytes(ms, chunk, kMarkedPeepIdB);
        ASSERT_NE(first, 0u);
        ASSERT_NE(second, 0u);
        uint32_t storedId{};
        std::memcpy(&storedId, MutableBytes(ms) + first - sizeof(uint32_t), sizeof(storedId));
        ASSERT_EQ(storedId, low.ToUnderlying());
        const uint32_t firstId = duplicate ? 20 : 30;
        std::memcpy(MutableBytes(ms) + first - sizeof(uint32_t), &firstId, sizeof(firstId));
        ResealParkFile(ms);
        expectImportThrows(ms);
    }
}

TEST_F(ZooParkFileGuests, PruneDropsDepartedAndReusedIds)
{
    buildWithGuests(2);
    zoo().viewHistory.recordFor(guests[0], guest(0).peepId).addViewedPen(pen);
    zoo().viewHistory.recordFor(guests[1], guest(1).peepId).addViewedPen(pen);
    zoo().attractionGoals.set(guests[0], guest(0).peepId, GoalAt(pen, edge));
    zoo().attractionGoals.set(guests[1], guest(1).peepId, GoalAt(pen, edge));

    guest(1).peepId += 100; // the id now belongs to another guest
    zoo().viewHistory.pruneDeparted(gameState());
    zoo().attractionGoals.pruneDeparted(gameState());
    EXPECT_EQ(zoo().viewHistory.records().size(), 1u);
    EXPECT_EQ(zoo().attractionGoals.entries().size(), 1u);

    guest(0).remove();
    zoo().viewHistory.pruneDeparted(gameState());
    zoo().attractionGoals.pruneDeparted(gameState());
    EXPECT_TRUE(zoo().viewHistory.records().empty());
    EXPECT_TRUE(zoo().attractionGoals.entries().empty());
}
