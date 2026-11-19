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

#include <algorithm>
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
#include <openrct2/world/Map.h>
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/encounter/EncounterRules.h>
#include <openrct2/zoo/lifecycle/PopulationLimits.h>
#include <openrct2/zoo/staff/PenVisit.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/entity/Dung.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/park/ZooParkChunk.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kAnimals = 3;
    // buildZooPark(true) puts a water trough on each of these pen tiles.
    constexpr TileCoordsXY kTroughTile{ 12, 14 };
    constexpr TileCoordsXY kSecondTroughTile{ 14, 18 };
    constexpr std::string_view kTroughObject = "zoo.scenery_small.water_trough";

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

    // Offset of the one 32-bit field in the zoo chunk where two uncompressed saves of the same park differ (the
    // first differing byte: integers are stored little-endian as uint32, D-1903). Fails the test unless exactly one
    // field differs.
    size_t DifferingZooField(const MemoryStream& a, const MemoryStream& b)
    {
        const auto entry = FindChunkEntry(a, kZooParkChunkId);
        const auto chunk = FindChunkData(a, kZooParkChunkId);
        EXPECT_NE(chunk, 0u);
        EXPECT_EQ(a.GetLength(), b.GetLength());
        uint64_t length{};
        std::memcpy(&length, static_cast<const uint8_t*>(a.GetData()) + entry + sizeof(uint32_t) + sizeof(uint64_t), sizeof(length));
        const auto* x = static_cast<const uint8_t*>(a.GetData());
        const auto* y = static_cast<const uint8_t*>(b.GetData());
        size_t first = 0;
        size_t last = 0;
        for (size_t i = chunk; i < chunk + length; i++)
        {
            if (x[i] == y[i])
                continue;
            if (first == 0)
                first = i;
            last = i;
        }
        EXPECT_NE(first, 0u) << "the saves do not differ";
        EXPECT_LT(last - first, sizeof(uint32_t)) << "more than one field differs";
        return first;
    }

    void WriteWord(MemoryStream& ms, size_t offset, uint32_t value)
    {
        std::memcpy(MutableBytes(ms) + offset, &value, sizeof(value));
    }

    uint32_t ReadWord(const MemoryStream& ms, size_t offset)
    {
        uint32_t value{};
        std::memcpy(&value, static_cast<const uint8_t*>(ms.GetData()) + offset, sizeof(value));
        return value;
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
    void buildZooPark(bool withTroughs = false)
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
        if (withTroughs)
        {
            builder.scenery(kTroughTile, kTroughObject).scenery(kSecondTroughTile, kTroughObject);
        }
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

    void expectCorrupt(MemoryStream& ms)
    {
        ResealParkFile(ms);
        ms.SetPosition(0);
        auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
        auto result = importer->LoadFromStream(&ms, false);
        context->GetObjectManager().LoadObjects(result.RequiredObjects);
        EXPECT_THROW(importer->Import(gameState()), std::runtime_error);
    }

    std::vector<Animal*> animals()
    {
        std::vector<Animal*> list;
        for (auto* animal : EntityList<Animal>())
            list.push_back(animal);
        return list;
    }

    Staff* keeper()
    {
        for (auto* staff : EntityList<Staff>())
        {
            if (staff->assignedStaffType == StaffType::zookeeper)
                return staff;
        }
        return nullptr;
    }

    // The trough standing on `tile`, at `level` drinks.
    TroughLevel troughAt(const TileCoordsXY& tile, uint16_t level)
    {
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            return { tile, scenery->getBaseZ(), level };
        ADD_FAILURE() << "no trough at " << tile.x << "," << tile.y;
        return {};
    }

    const LifecycleParams& lifecycleOf(const Animal& animal)
    {
        const auto* species = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        EXPECT_NE(species, nullptr);
        EXPECT_TRUE(species->getSpecies().lifecycle.has_value());
        return *species->getSpecies().lifecycle;
    }

    // Saves once as is and once with `change` applied, then undoes it; returns the first save and the field that moved.
    template<typename Change>
    std::pair<MemoryStream, size_t> locateField(Change change)
    {
        auto base = save(Compression::kNoCompressionLevel);
        change(true);
        auto changed = save(Compression::kNoCompressionLevel);
        change(false);
        const auto field = DifferingZooField(base, changed);
        return { std::move(base), field };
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
    // OrcaStream stores integers up to 32 bits as uint32; the flag is the field that moves when it is switched on.
    auto [ms, flag] = locateField([this](bool on) { GetZooState(gameState()).features.ridesEnabled = on; });
    ASSERT_EQ(ReadWord(ms, flag), 0u);
    WriteWord(ms, flag, 4); // bits 0 and 1 are rides enabled and open art only (D-2825)
    expectCorrupt(ms);
}

// M18 review P1-B (D-2825): the open-art-only flag shares the feature byte, so the gate reads the same after a save.
TEST_F(ZooParkFile, OpenArtOnlyRoundTrips)
{
    for (const bool openArtOnly : { true, false })
    {
        buildZooPark();
        GetZooState(gameState()).features = { true, openArtOnly };
        auto ms = save();
        GetZooState(gameState()).features = { false, !openArtOnly };
        ASSERT_TRUE(load(ms));
        EXPECT_EQ(GetZooState(gameState()).features.openArtOnly, openArtOnly);
        EXPECT_TRUE(GetZooState(gameState()).features.ridesEnabled);
    }
}

// M9 (D-1903): lifecycle records, each pen's breeding flag and the lifecycle totals are saved in zoo chunk schema 7.
TEST_F(ZooParkFile, Schema7RoundTripsLifecycle)
{
    buildZooPark();
    tick(1);
    auto& zoo = GetZooState(gameState());
    const auto pen = zoo.enclosures.all().front().id;
    zoo.enclosures.setBreedingAllowed(pen, false);
    zoo.lifecycleTotals = { 4, 2, 1 };
    using Fields = std::tuple<EntityId, AnimalSex, uint16_t, uint16_t, uint16_t, uint8_t, uint16_t>;
    std::vector<Fields> expected;
    uint16_t n = 0;
    for (auto* animal : animals())
    {
        const bool mother = n % 2 == 1;
        animal->sex = mother ? AnimalSex::female : AnimalSex::male;
        animal->ageDays = static_cast<uint16_t>(100 + n);
        animal->lifespanDays = static_cast<uint16_t>(480 + n);
        animal->pregnancyDays = mother ? static_cast<uint16_t>(7 + n) : 0;
        animal->litter = mother ? 2 : 0;
        animal->breedCooldownDays = static_cast<uint16_t>(3 + n);
        expected.emplace_back(
            animal->id, animal->sex, animal->ageDays, animal->lifespanDays, animal->pregnancyDays, animal->litter,
            animal->breedCooldownDays);
        n++;
    }
    auto ms = save();
    for (auto* animal : animals())
    {
        animal->sex = AnimalSex::female;
        animal->ageDays = 1;
        animal->lifespanDays = 2;
        animal->pregnancyDays = 0;
        animal->litter = 0;
        animal->breedCooldownDays = 0;
    }
    zoo.enclosures.setBreedingAllowed(pen, true);
    zoo.lifecycleTotals = {};

    ASSERT_TRUE(load(ms));

    std::vector<Fields> loaded;
    for (const auto* animal : animals())
    {
        loaded.emplace_back(
            animal->id, animal->sex, animal->ageDays, animal->lifespanDays, animal->pregnancyDays, animal->litter,
            animal->breedCooldownDays);
    }
    EXPECT_EQ(loaded, expected);
    const auto& reloaded = GetZooState(gameState());
    ASSERT_NE(reloaded.enclosures.get(pen), nullptr);
    EXPECT_FALSE(reloaded.enclosures.get(pen)->breedingAllowed);
    EXPECT_EQ(reloaded.lifecycleTotals, (LifecycleTotals{ 4, 2, 1 }));
}

// Older parks: every animal is a young adult, sexes alternate in list order within each pen and species, breeding is on.
TEST_F(ZooParkFile, Schema6LoadsYoungAdultsAlternatingSex)
{
    buildZooPark();
    tick(1);
    for (auto* animal : animals())
    {
        animal->sex = AnimalSex::male;
        animal->ageDays = 300;
        animal->lifespanDays = 999;
    }
    auto& zoo = GetZooState(gameState());
    zoo.enclosures.setBreedingAllowed(zoo.enclosures.all().front().id, false);
    zoo.lifecycleTotals = { 9, 9, 9 };
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    WriteWord(ms, chunk, 6);
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    const std::array<AnimalSex, kAnimals> sexes = { AnimalSex::female, AnimalSex::male, AnimalSex::female };
    size_t i = 0;
    for (const auto* animal : animals())
    {
        const auto& lifecycle = lifecycleOf(*animal);
        ASSERT_LT(i, sexes.size());
        EXPECT_EQ(animal->sex, sexes[i]) << i;
        EXPECT_EQ(animal->ageDays, lifecycle.maturityDays);
        EXPECT_EQ(animal->lifespanDays, PlacedLifespan(lifecycle, animal->id.ToUnderlying()));
        EXPECT_EQ(animal->pregnancyDays, 0);
        EXPECT_EQ(animal->litter, 0);
        EXPECT_EQ(animal->breedCooldownDays, 0);
        i++;
    }
    EXPECT_EQ(i, kAnimals);
    for (const auto& enclosure : GetZooState(gameState()).enclosures.all())
        EXPECT_TRUE(enclosure.breedingAllowed);
    EXPECT_EQ(GetZooState(gameState()).lifecycleTotals, LifecycleTotals{});
}

TEST_F(ZooParkFile, UnsortedLifecycleRecordsRefused)
{
    buildZooPark();
    tick(1);
    const auto list = animals();
    ASSERT_GE(list.size(), 2u);
    // A record is (id, sex, ...): its id is the field before its sex.
    const auto flipSex = [](Animal* animal) {
        return [animal](bool on) { animal->sex = on ? AnimalSex::male : AnimalSex::female; };
    };
    for (auto* animal : list)
        animal->sex = AnimalSex::female;
    auto [base, sex0] = locateField(flipSex(list[0]));
    const auto sex1 = locateField(flipSex(list[1])).second;
    const auto id0 = sex0 - sizeof(uint32_t);
    const auto id1 = sex1 - sizeof(uint32_t);
    ASSERT_EQ(ReadWord(base, id0), list[0]->id.ToUnderlying());
    ASSERT_EQ(ReadWord(base, id1), list[1]->id.ToUnderlying());

    for (const bool duplicate : { false, true })
    {
        MemoryStream ms(base);
        const auto first = ReadWord(ms, id0);
        const auto second = ReadWord(ms, id1);
        WriteWord(ms, id0, duplicate ? first : second);
        WriteWord(ms, id1, first);
        expectCorrupt(ms);
    }
}

TEST_F(ZooParkFile, CorruptSexRefused)
{
    buildZooPark();
    tick(1);
    auto* animal = animals().front();
    auto [ms, sex] = locateField([animal](bool on) { animal->sex = on ? AnimalSex::male : AnimalSex::female; });
    WriteWord(ms, sex, 2);
    expectCorrupt(ms);
}

TEST_F(ZooParkFile, CorruptBreedingFlagRefused)
{
    buildZooPark();
    tick(1);
    auto& zoo = GetZooState(gameState());
    const auto pen = zoo.enclosures.all().front().id;
    auto [ms, flag] = locateField([&zoo, pen](bool on) { zoo.enclosures.setBreedingAllowed(pen, !on); });
    ASSERT_EQ(ReadWord(ms, flag), 1u);
    WriteWord(ms, flag, 2);
    expectCorrupt(ms);
}

TEST_F(ZooParkFile, PregnancyClampedOnLoad)
{
    buildZooPark();
    tick(1);
    const auto list = animals();
    ASSERT_GE(list.size(), 2u);
    list[0]->sex = AnimalSex::female;
    list[0]->litter = 2;
    list[0]->pregnancyDays = 9999;
    list[1]->sex = AnimalSex::female;
    list[1]->litter = 0;
    list[1]->pregnancyDays = 12; // no litter: not pregnant
    const auto first = list[0]->id;
    const auto second = list[1]->id;
    const auto gestation = lifecycleOf(*list[0]).gestationDays;
    auto ms = save();

    ASSERT_TRUE(load(ms));

    const auto* mother = gameState().entities.getEntity<Animal>(first);
    const auto* other = gameState().entities.getEntity<Animal>(second);
    ASSERT_NE(mother, nullptr);
    ASSERT_NE(other, nullptr);
    EXPECT_EQ(mother->pregnancyDays, gestation);
    EXPECT_EQ(mother->litter, 2);
    EXPECT_EQ(other->pregnancyDays, 0);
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

// Schema 8 (M11, D-2104): conditions, carers, home tiles, escape days, trough levels and the care totals.
TEST_F(ZooParkFile, Schema8RoundTripsCare)
{
    buildZooPark(true);
    tick(1);
    auto* carer = keeper();
    ASSERT_NE(carer, nullptr);
    carer->setState(PeepState::tendingEnclosure);
    // A carer is kept only while on a treat or recapture visit (D-2110); the task sits in subState bits 5-7.
    carer->subState = static_cast<uint8_t>(EnumValue(PenVisit::TaskKind::recapture) << 5);
    ASSERT_EQ(PenVisit::KindOf(*carer), PenVisit::TaskKind::recapture);
    auto& zoo = GetZooState(gameState());
    zoo.careTotals = { 6, 5, 4, 3, 2, 1 };
    zoo.troughLevels = { troughAt(kTroughTile, 3), troughAt(kSecondTroughTile, 0) };
    const auto troughs = zoo.troughLevels;
    using Fields = std::tuple<EntityId, AnimalCondition, uint16_t, EntityId, int32_t, int32_t, uint16_t>;
    std::vector<Fields> expected;
    uint16_t n = 0;
    for (auto* animal : animals())
    {
        animal->condition = n == 0 ? AnimalCondition::ill : (n == 1 ? AnimalCondition::injured : AnimalCondition::none);
        animal->conditionDays = n == 2 ? 0 : static_cast<uint16_t>(3 - n);
        animal->carerId = n == 0 ? carer->id : EntityId::GetNull();
        animal->homeTile = { 10 + n, 15 };
        animal->escapedDays = n;
        expected.emplace_back(
            animal->id, animal->condition, animal->conditionDays, animal->carerId, animal->homeTile.x, animal->homeTile.y,
            animal->escapedDays);
        n++;
    }
    auto ms = save();
    for (auto* animal : animals())
    {
        animal->condition = AnimalCondition::none;
        animal->conditionDays = 9;
        animal->carerId = EntityId::GetNull();
        animal->homeTile = kUnknownHomeTile;
        animal->escapedDays = 9;
    }
    zoo.careTotals = {};
    zoo.troughLevels.clear();

    ASSERT_TRUE(load(ms));

    std::vector<Fields> loaded;
    for (const auto* animal : animals())
    {
        loaded.emplace_back(
            animal->id, animal->condition, animal->conditionDays, animal->carerId, animal->homeTile.x, animal->homeTile.y,
            animal->escapedDays);
    }
    EXPECT_EQ(loaded, expected);
    const auto& reloaded = GetZooState(gameState());
    EXPECT_EQ(reloaded.careTotals, (CareTotals{ 6, 5, 4, 3, 2, 1 }));
    EXPECT_EQ(reloaded.troughLevels, troughs);
}

TEST_F(ZooParkFile, Schema9RoundTripsMotion)
{
    buildZooPark();
    tick(1);
    using Fields = std::tuple<EntityId, uint16_t, uint32_t>;
    std::vector<Fields> expected;
    uint16_t n = 1;
    for (auto* animal : animals())
    {
        animal->moveRemainder = static_cast<uint16_t>(1000 * n);
        animal->strideProgress = 70000u + n;
        expected.emplace_back(animal->id, animal->moveRemainder, animal->strideProgress);
        n++;
    }
    ASSERT_FALSE(expected.empty());
    auto ms = save();
    for (auto* animal : animals())
    {
        animal->moveRemainder = 0;
        animal->strideProgress = 0;
    }

    ASSERT_TRUE(load(ms));

    std::vector<Fields> loaded;
    for (const auto* animal : animals())
        loaded.emplace_back(animal->id, animal->moveRemainder, animal->strideProgress);
    EXPECT_EQ(loaded, expected);
}

namespace
{
    void StartFlight(Animal& animal)
    {
        animal.state = AnimalState::flying;
        animal.anim = AnimalAnimation::fly;
        animal.flightFrom = { 330, 530, 112 };
        animal.flightTo = { 400, 560, 136 };
        animal.flightCeiling = 208;
        animal.flightStep = 17;
        animal.flightSteps = 60;
        animal.flightArc = 12;
        animal.flightPurpose = AnimalState::goingToWater;
    }
} // namespace

TEST_F(ZooParkFile, Schema10RoundTripsAFlightInProgress)
{
    buildZooPark();
    tick(1);
    auto* bird = animals().front();
    StartFlight(*bird);
    const auto id = bird->id;
    auto ms = save();
    bird->clearFlight();
    bird->state = AnimalState::idle;

    ASSERT_TRUE(load(ms));

    const auto* loaded = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->state, AnimalState::flying);
    EXPECT_EQ(loaded->flightFrom, CoordsXYZ(330, 530, 112));
    EXPECT_EQ(loaded->flightTo, CoordsXYZ(400, 560, 136));
    EXPECT_EQ(loaded->flightCeiling, 208);
    EXPECT_EQ(loaded->flightStep, 17);
    EXPECT_EQ(loaded->flightSteps, 60);
    EXPECT_EQ(loaded->flightArc, 12);
    EXPECT_EQ(loaded->flightPurpose, AnimalState::goingToWater);
    for (const auto* other : animals())
        if (other->id != id)
            EXPECT_EQ(other->flightSteps, 0) << "only the flying animal has a record";
}

// A schema-9 park cannot hold a flight: whatever the entities chunk says, the bird stands where it is.
TEST_F(ZooParkFile, Schema9LoadsNothingInFlight)
{
    buildZooPark();
    tick(1);
    auto* bird = animals().front();
    StartFlight(*bird);
    const auto id = bird->id;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    WriteWord(ms, chunk, 9);
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    auto* loaded = gameState().entities.getEntity<Animal>(id);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->flightSteps, 0);
    tick(1);
    EXPECT_NE(loaded->state, AnimalState::flying) << "a flying animal with no segment is let down, not sent nowhere";
}

TEST_F(ZooParkFile, ASegmentThatCannotBeFollowedIsNotAFlight)
{
    buildZooPark();
    tick(1);
    auto& bird = *animals().front();
    StartFlight(bird);
    ASSERT_TRUE(bird.hasValidFlight());
    bird.flightStep = bird.flightSteps + 1;
    EXPECT_FALSE(bird.hasValidFlight()) << "progress past the end";
    StartFlight(bird);
    bird.flightSteps = 0;
    EXPECT_FALSE(bird.hasValidFlight()) << "no ticks";
    StartFlight(bird);
    bird.flightSteps = 60000;
    EXPECT_FALSE(bird.hasValidFlight()) << "longer than the map";
    StartFlight(bird);
    bird.flightPurpose = AnimalState::eating;
    EXPECT_FALSE(bird.hasValidFlight()) << "lands in a state it never plans";
}

// Older parks: healthy animals with no carer, a home where they stand when housed, troughs full, no totals.
TEST_F(ZooParkFile, Schema7LoadsHealthyWithHomeTile)
{
    buildZooPark(true);
    tick(1);
    auto& zoo = GetZooState(gameState());
    zoo.careTotals = { 9, 9, 9, 9, 9, 9 };
    zoo.troughLevels = { troughAt(kTroughTile, 1), troughAt(kSecondTroughTile, 2) };
    const auto list = animals();
    ASSERT_EQ(list.size(), kAnimals);
    for (auto* animal : list)
    {
        animal->condition = AnimalCondition::ill;
        animal->conditionDays = 4;
        animal->escapedDays = 2;
        animal->homeTile = { 1, 1 };
    }
    list.back()->state = AnimalState::unhoused;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    WriteWord(ms, chunk, 7);
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    const auto reloaded = animals();
    ASSERT_EQ(reloaded.size(), kAnimals);
    for (const auto* animal : reloaded)
    {
        EXPECT_EQ(animal->condition, AnimalCondition::none);
        EXPECT_EQ(animal->conditionDays, 0);
        EXPECT_TRUE(animal->carerId.IsNull());
        EXPECT_EQ(animal->escapedDays, 0);
        const TileCoordsXY here{ CoordsXY{ animal->x, animal->y } };
        if (animal == reloaded.back())
            EXPECT_EQ(animal->homeTile, kUnknownHomeTile);
        else
            EXPECT_EQ(animal->homeTile, here);
    }
    const auto& state = GetZooState(gameState());
    EXPECT_EQ(state.careTotals, CareTotals{});
    for (const auto& trough : state.troughLevels)
        EXPECT_EQ(trough.level, kTroughCapacityDrinks);
}

TEST_F(ZooParkFile, UnsortedCareRecordsRefused)
{
    buildZooPark();
    tick(1);
    const auto list = animals();
    ASSERT_GE(list.size(), 2u);
    // A care record is (id, condition, ...): its id is the field before its condition.
    const auto flipCondition = [](Animal* animal) {
        return [animal](bool on) { animal->condition = on ? AnimalCondition::ill : AnimalCondition::none; };
    };
    auto [base, condition0] = locateField(flipCondition(list[0]));
    const auto condition1 = locateField(flipCondition(list[1])).second;
    const auto id0 = condition0 - sizeof(uint32_t);
    const auto id1 = condition1 - sizeof(uint32_t);
    ASSERT_EQ(ReadWord(base, id0), list[0]->id.ToUnderlying());
    ASSERT_EQ(ReadWord(base, id1), list[1]->id.ToUnderlying());

    for (const bool duplicate : { false, true })
    {
        MemoryStream ms(base);
        const auto first = ReadWord(ms, id0);
        const auto second = ReadWord(ms, id1);
        WriteWord(ms, id0, duplicate ? first : second);
        WriteWord(ms, id1, first);
        expectCorrupt(ms);
    }
}

TEST_F(ZooParkFile, CorruptConditionRefused)
{
    buildZooPark();
    tick(1);
    auto* animal = animals().front();
    auto [ms, condition] = locateField(
        [animal](bool on) { animal->condition = on ? AnimalCondition::injured : AnimalCondition::none; });
    ASSERT_EQ(ReadWord(ms, condition), 0u);
    WriteWord(ms, condition, static_cast<uint32_t>(AnimalCondition::count));
    expectCorrupt(ms);
}

TEST_F(ZooParkFile, UnsortedTroughRecordsRefused)
{
    buildZooPark(true);
    tick(1);
    auto& zoo = GetZooState(gameState());
    zoo.troughLevels = { troughAt(kTroughTile, 2), troughAt(kSecondTroughTile, 2) };
    // A trough record is (x, y, z, level): x is three fields before its level.
    const auto changeLevel = [&zoo](size_t index) {
        return [&zoo, index](bool on) { zoo.troughLevels[index].level = on ? 1 : 2; };
    };
    auto [base, level0] = locateField(changeLevel(0));
    const auto level1 = locateField(changeLevel(1)).second;
    const auto x0 = level0 - 3 * sizeof(uint32_t);
    const auto x1 = level1 - 3 * sizeof(uint32_t);
    ASSERT_EQ(ReadWord(base, x0), static_cast<uint32_t>(kTroughTile.x));
    ASSERT_EQ(ReadWord(base, x1), static_cast<uint32_t>(kSecondTroughTile.x));

    for (const bool duplicate : { false, true })
    {
        MemoryStream ms(base);
        const auto firstX = ReadWord(ms, x0);
        const auto firstY = ReadWord(ms, x0 + sizeof(uint32_t));
        const auto secondX = ReadWord(ms, x1);
        const auto secondY = ReadWord(ms, x1 + sizeof(uint32_t));
        WriteWord(ms, x0, duplicate ? firstX : secondX);
        WriteWord(ms, x0 + sizeof(uint32_t), duplicate ? firstY : secondY);
        WriteWord(ms, x1, firstX);
        WriteWord(ms, x1 + sizeof(uint32_t), firstY);
        expectCorrupt(ms);
    }
}

// A carer must be a staff member at work off the path; otherwise the animal is let go where it stands.
TEST_F(ZooParkFile, StaleCarerClearedOnLoad)
{
    buildZooPark();
    tick(1);
    const auto list = animals();
    ASSERT_EQ(list.size(), kAnimals);
    auto* walker = keeper();
    ASSERT_NE(walker, nullptr);
    ASSERT_NE(walker->state, PeepState::tendingEnclosure);
    list[0]->state = AnimalState::sedated;
    list[0]->carerId = walker->id;   // a keeper, but not at work in a pen
    list[1]->state = AnimalState::beingTreated;
    list[1]->carerId = list[2]->id;  // not staff at all
    const auto where0 = list[0]->getLocation();
    const auto where1 = list[1]->getLocation();
    auto ms = save();

    ASSERT_TRUE(load(ms));

    const auto reloaded = animals();
    ASSERT_EQ(reloaded.size(), kAnimals);
    EXPECT_TRUE(reloaded[0]->carerId.IsNull());
    EXPECT_EQ(reloaded[0]->state, AnimalState::unhoused);
    EXPECT_EQ(reloaded[0]->getLocation(), where0);
    EXPECT_TRUE(reloaded[1]->carerId.IsNull());
    EXPECT_EQ(reloaded[1]->state, AnimalState::idle);
    EXPECT_EQ(reloaded[1]->getLocation(), where1);
}

// M23a step 8 (D-3331): encounter state is saved in zoo chunk schema 11.
class ZooEncounterSave : public ZooParkFileGuests
{
protected:
    static KioskKey KeyAt(int32_t x, int32_t y, Direction edge = 0)
    {
        return { { x, y }, 112, edge };
    }

    static KioskRecord KioskWith(const KioskKey& key, std::vector<EntityId> queue)
    {
        KioskRecord kiosk;
        kiosk.key = key;
        kiosk.queue = std::move(queue);
        return kiosk;
    }

    // Two kiosks: one mid-session with a queue out of id order (the order is the queue), one only waiting.
    void seedSession()
    {
        buildWithGuests(5);
        auto& state = zoo().encounters;
        auto session = KioskWith(KeyAt(10, 13), { guests[2], guests[0], guests[1] });
        session.phase = EncounterPhase::inSession;
        session.phaseTicks = 120;
        session.host = keeper()->id;
        session.animal = animals().front()->id;
        session.stint = 3;
        auto waiting = KioskWith(KeyAt(12, 19, 2), { guests[3] });
        waiting.phase = EncounterPhase::waitingForAnimal;
        waiting.phaseTicks = 40;
        waiting.host = keeper()->id;
        state.kiosks = { session, waiting };
        state.servedGuests = { guests[0], guests[4] };
        state.totals = { 17, 9001 };
    }

    void expectRefused(const EncounterState& state)
    {
        buildWithGuests(1);
        zoo().encounters = state;
        auto ms = save();
        expectImportThrows(ms);
    }
};

TEST_F(ZooEncounterSave, SchemaTenParkLoadsWithNoEncounterState)
{
    seedSession();
    animals().front()->stress = 20;
    auto ms = save(Compression::kNoCompressionLevel);
    const auto chunk = FindChunkData(ms, kZooParkChunkId);
    ASSERT_NE(chunk, 0u);
    ASSERT_EQ(ReadWord(ms, chunk), kZooSchemaEncounters);
    WriteWord(ms, chunk, kZooSchemaFlight);
    ResealParkFile(ms);

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(zoo().encounters, EncounterState{});
    for (const auto* animal : animals())
    {
        EXPECT_EQ(animal->stress, 0);
        EXPECT_EQ(animal->encountersToday, 0);
    }
    EXPECT_FALSE(zoo().enclosures.all().empty());
}

TEST_F(ZooEncounterSave, KioskSavedMidSessionSurvivesARoundTrip)
{
    seedSession();
    const auto before = zoo().encounters;
    auto ms = save();
    zoo().encounters = {};

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(zoo().encounters, before);
    ASSERT_EQ(zoo().encounters.kiosks.size(), 2u);
    const auto& session = zoo().encounters.kiosks[0];
    EXPECT_EQ(session.queue, (std::vector<EntityId>{ guests[2], guests[0], guests[1] })) << "queue order is kept";
    EXPECT_EQ(session.phase, EncounterPhase::inSession);
    EXPECT_EQ(session.phaseTicks, 120);
    EXPECT_EQ(session.stint, 3);
    EXPECT_EQ(zoo().encounters.totals, (EncounterTotals{ 17, 9001 }));
}

TEST_F(ZooEncounterSave, CorruptKioskAndServedDataIsRefused)
{
    const auto a = EntityId::FromUnderlying(10);
    const auto b = EntityId::FromUnderlying(20);
    const auto one = KioskWith(KeyAt(10, 13), { a });
    const auto two = KioskWith(KeyAt(12, 13), { b });

    EncounterState unsortedKiosks;
    unsortedKiosks.kiosks = { two, one };
    expectRefused(unsortedKiosks);

    EncounterState duplicateKiosks;
    duplicateKiosks.kiosks = { one, one };
    expectRefused(duplicateKiosks);

    EncounterState longQueue;
    longQueue.kiosks = { KioskWith(KeyAt(10, 13), { a, b, a, b, a }) };
    expectRefused(longQueue);

    EncounterState unknownPhase;
    unknownPhase.kiosks = { one };
    unknownPhase.kiosks[0].phase = static_cast<EncounterPhase>(7);
    expectRefused(unknownPhase);

    EncounterState unknownEdge;
    unknownEdge.kiosks = { KioskWith(KeyAt(10, 13, 4), { a }) };
    expectRefused(unknownEdge);

    EncounterState unsortedServed;
    unsortedServed.servedGuests = { b, a };
    expectRefused(unsortedServed);

    EncounterState duplicateServed;
    duplicateServed.servedGuests = { a, a };
    expectRefused(duplicateServed);
}

TEST_F(ZooEncounterSave, AnimalRecordsAreCappedSortedAndUnique)
{
    const auto record = [](uint16_t id) {
        return AnimalEncounterRecord{ EntityId::FromUnderlying(id), 1, 1 };
    };
    EXPECT_NO_THROW(ValidateAnimalEncounterRecords({ record(1), record(2), record(9) }));

    EXPECT_THROW(ValidateAnimalEncounterRecords({ record(2), record(1) }), std::runtime_error);
    EXPECT_THROW(ValidateAnimalEncounterRecords({ record(2), record(2) }), std::runtime_error);

    std::vector<AnimalEncounterRecord> tooMany;
    for (uint16_t id = 0; id <= kMaxAnimalsInPark; id++)
        tooMany.push_back(record(id));
    EXPECT_THROW(ValidateAnimalEncounterRecords(tooMany), std::runtime_error);
}

TEST_F(ZooEncounterSave, PerAnimalTodayAndStressSurviveAndZeroRowsStayZero)
{
    buildWithGuests(0);
    const auto list = animals();
    ASSERT_EQ(list.size(), kAnimals);
    list[0]->encountersToday = 7;
    list[0]->stress = 24;
    list[2]->stress = 32;
    const auto first = list[0]->id;
    const auto quiet = list[1]->id;
    const auto last = list[2]->id;
    auto ms = save();
    for (auto* animal : list)
    {
        animal->encountersToday = 99;
        animal->stress = 99;
    }

    ASSERT_TRUE(load(ms));

    const auto* a = gameState().entities.getEntity<Animal>(first);
    const auto* b = gameState().entities.getEntity<Animal>(quiet);
    const auto* c = gameState().entities.getEntity<Animal>(last);
    ASSERT_TRUE(a != nullptr && b != nullptr && c != nullptr);
    EXPECT_EQ(a->encountersToday, 7);
    EXPECT_EQ(a->stress, 24);
    EXPECT_EQ(b->encountersToday, 0);
    EXPECT_EQ(b->stress, 0);
    EXPECT_EQ(c->encountersToday, 0);
    EXPECT_EQ(c->stress, 32);
}

TEST_F(ZooEncounterSave, StressAboveTheCapIsClampedOnLoad)
{
    buildWithGuests(0);
    auto* animal = animals().front();
    const auto id = animal->id;
    animal->stress = 200;
    auto ms = save();

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(gameState().entities.getEntity<Animal>(id)->stress, kMaxStress);
}

TEST_F(ZooEncounterSave, GuestsWhoLeftArePrunedFromQueuesAndTheServedSet)
{
    seedSession();
    const auto departed = EntityId::FromUnderlying(kMaxEntities - 1);
    ASSERT_EQ(gameState().entities.getEntity<Guest>(departed), nullptr);
    zoo().encounters.kiosks[0].queue = { guests[2], departed, guests[0], guests[2] };
    zoo().encounters.servedGuests = { guests[0], guests[3], departed };
    std::sort(zoo().encounters.servedGuests.begin(), zoo().encounters.servedGuests.end());
    auto ms = save();

    ASSERT_TRUE(load(ms));

    EXPECT_EQ(zoo().encounters.kiosks[0].queue, (std::vector<EntityId>{ guests[2], guests[0] }))
        << "the gone guest and the second sighting of a guest drop out, order kept";
    auto served = std::vector<EntityId>{ guests[0], guests[3] };
    std::sort(served.begin(), served.end());
    EXPECT_EQ(zoo().encounters.servedGuests, served);
}

TEST_F(ZooEncounterSave, OrphanedSessionsAreReleasedInPlace)
{
    seedSession();
    const auto pet = animals().front()->id;
    const auto gone = EntityId::FromUnderlying(kMaxEntities - 2);
    ASSERT_EQ(gameState().entities.getEntity<Animal>(gone), nullptr);
    auto& kiosks = zoo().encounters.kiosks;
    // Session whose host is no keeper (an animal's id): the host is released and the session falls back to idle.
    kiosks[0].host = pet;
    // A waiting kiosk whose serving animal is gone: the animal is released, the wait stays.
    kiosks[1].animal = gone;
    // A kiosk with nothing left (no queue, no host): dropped.
    auto empty = KioskWith(KeyAt(14, 19), {});
    empty.phase = EncounterPhase::inSession;
    empty.host = gone;
    empty.animal = pet;
    kiosks.push_back(empty);
    auto ms = save();

    ASSERT_TRUE(load(ms));

    const auto& loaded = zoo().encounters.kiosks;
    ASSERT_EQ(loaded.size(), 2u);
    EXPECT_TRUE(loaded[0].host.IsNull());
    EXPECT_EQ(loaded[0].phase, EncounterPhase::idle);
    EXPECT_EQ(loaded[0].phaseTicks, 0);
    EXPECT_TRUE(loaded[0].animal.IsNull());
    EXPECT_EQ(loaded[0].queue.size(), 3u) << "the guests keep their places";
    EXPECT_EQ(loaded[1].phase, EncounterPhase::waitingForAnimal);
    EXPECT_EQ(loaded[1].host, keeper()->id);
    EXPECT_TRUE(loaded[1].animal.IsNull());
}
