/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M3 moved the zoo's entity, staff, action and object types behind core registries. The saved
// ids and the park-file layout must not move with them: these tests pin both, against a park
// saved by the last pre-M3 build (testdata/zoo/format/m3-format-pin.park, made with
// `zoo-sim scripted:m1-capybara --days 12 --seed 3 --save-park`).

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <cstring>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/core/Compression.h>
#include <openrct2/core/Crypt.h>
#include <openrct2/core/FileStream.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/Path.hpp>
#include <openrct2/core/String.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Peep.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectTypes.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/peep/PeepAnimations.h>
#include <openrct2/zoo/entity/Animal.h>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kEntitiesChunkId = 0x31;

    // Recorded from the pre-M3 build (94325479f7) as db1a7026fa2ef35d / f9cf0ac6a368da40, re-recorded for M5
    // (D-14xx): the animal's desync serialisation gained the habitat and social needs (full at load, since the
    // fixture's zoo chunk is schema 3), and after 500 ticks the habitat need has started to drift. The entities
    // chunk hash below is unchanged: the new needs live in the zoo chunk. Re-recorded for M9 (D-1903) from
    // d576e07c4472121f / 2f708caec075eb7d: the desync serialisation gained the lifecycle fields, which a schema 3
    // chunk leaves to post-load (young adults, sexes alternating). The entities chunk hash is unchanged again.
    // Re-recorded again from 0b29b8d18f39ac4d / c15ff50391e4799e when capybara and meerkat lifespans grew (D-1913):
    // post-load gives each legacy animal a lifespan from its species. Re-recorded for M11 (D-2104) from
    // 6429da82b6ca6da0 / a222a773284abaef: the desync serialisation gained the care fields (condition, its days, the
    // carer, the home tile and days loose), which a schema 3 chunk leaves healthy with a home where each housed animal
    // stands. The entities chunk hash is unchanged. The 500-tick value re-recorded at M11 step 7 from
    // 6ba292ff9be9a9f6: a housed animal's home tile now follows it on every needs update (D-2111), and the home
    // tile is in the desync serialisation. The load value and the entities chunk hash are unchanged.
    // The 500-tick value re-recorded for M17 (D-2701, D-2703) from 6ba29229d2826ccb: animals walk at their species'
    // gaits with a distance-driven walk cycle and wander in short hops with pauses, so where they stand after 500
    // ticks moved. The load value and the entities chunk hash are unchanged.
    // The 500-tick value re-recorded for D-3531 from ba190273feb5e921: the fixture is a zoo park whose guests spawn during
    // the 500 ticks, and a zoo's guests are now generated with no minimum intensity, so their intensity bytes (in the
    // checksum) changed. The load value and the entities chunk hash are unchanged.
    constexpr const char* kChecksumAtLoad = "a5f7424e68c3efaa";
    constexpr const char* kChecksumAfter500Ticks = "36942fcee5c6892d";
    // FNV-1a of the uncompressed entities chunk after loading the fixture and saving it again.
    constexpr const char* kEntitiesChunkHash = "d04f62f35e62537e";

    std::string FormatPinPath()
    {
        return Path::Combine(TestData::GetBasePath(), u8"zoo", u8"format", u8"m3-format-pin.park");
    }

    std::string ShortChecksum(GameState_t& gameState)
    {
        return gameState.entities.getAllEntitiesChecksum().toString().substr(0, 16);
    }

    // The bytes of one chunk of an uncompressed park file.
    std::vector<uint8_t> ChunkBytes(const MemoryStream& ms, uint32_t chunkId)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20; // id u32, offset u64, length u64
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        uint32_t numChunks{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        const size_t dataStart = kHeaderSize + numChunks * kChunkEntrySize;
        for (uint32_t i = 0; i < numChunks; i++)
        {
            const auto* entry = bytes + kHeaderSize + i * kChunkEntrySize;
            uint32_t id{};
            uint64_t offset{};
            uint64_t length{};
            std::memcpy(&id, entry, sizeof(id));
            std::memcpy(&offset, entry + 4, sizeof(offset));
            std::memcpy(&length, entry + 12, sizeof(length));
            if (id == chunkId)
                return { bytes + dataStart + offset, bytes + dataStart + offset + length };
        }
        return {};
    }

    std::string Hex(const std::vector<uint8_t>& bytes)
    {
        const auto hash = Crypt::FNV1a(bytes.data(), bytes.size());
        return String::StringFromHex(hash);
    }
} // namespace

class ZooFormatPin : public ZooTestFixture
{
protected:
    bool loadFixture()
    {
        FileStream fs(FormatPinPath(), FileMode::open);
        return context->LoadParkFromStream(&fs, FormatPinPath());
    }

    MemoryStream saveUncompressed()
    {
        MemoryStream ms;
        ParkFileExporter exporter;
        exporter.Export(gameState(), ms, Compression::kNoCompressionLevel);
        ms.SetPosition(0);
        return ms;
    }
};

TEST(ZooFormatPinIds, EntityTypeIdsAreFixed)
{
    // Saved in every park file's entities chunk and in desync snapshots.
    EXPECT_EQ(EnumValue(EntityType::vehicle), 0);
    EXPECT_EQ(EnumValue(EntityType::guest), 1);
    EXPECT_EQ(EnumValue(EntityType::staff), 2);
    EXPECT_EQ(EnumValue(EntityType::litter), 3);
    EXPECT_EQ(EnumValue(EntityType::steamParticle), 4);
    EXPECT_EQ(EnumValue(EntityType::moneyEffect), 5);
    EXPECT_EQ(EnumValue(EntityType::crashedVehicleParticle), 6);
    EXPECT_EQ(EnumValue(EntityType::explosionCloud), 7);
    EXPECT_EQ(EnumValue(EntityType::crashSplash), 8);
    EXPECT_EQ(EnumValue(EntityType::explosionFlare), 9);
    EXPECT_EQ(EnumValue(EntityType::jumpingFountain), 10);
    EXPECT_EQ(EnumValue(EntityType::balloon), 11);
    EXPECT_EQ(EnumValue(EntityType::duck), 12);
    EXPECT_EQ(EnumValue(EntityType::animal), 13);
    EXPECT_EQ(EnumValue(EntityType::dung), 14);
    EXPECT_EQ(EnumValue(EntityType::count), 15);
    EXPECT_EQ(EnumValue(EntityType::null), 255);
}

TEST(ZooFormatPinIds, StaffAndRelatedIdsAreFixed)
{
    EXPECT_EQ(EnumValue(StaffType::handyman), 0);
    EXPECT_EQ(EnumValue(StaffType::mechanic), 1);
    EXPECT_EQ(EnumValue(StaffType::security), 2);
    EXPECT_EQ(EnumValue(StaffType::entertainer), 3);
    EXPECT_EQ(EnumValue(StaffType::zookeeper), 4);
    EXPECT_EQ(EnumValue(StaffType::vet), 5); // M11, D-2110
    EXPECT_EQ(EnumValue(StaffType::count), 6);
    EXPECT_EQ(EnumValue(AnimationPeepType::zookeeper), 5);
    EXPECT_EQ(EnumValue(AnimationPeepType::vet), 6);
    EXPECT_EQ(EnumValue(PeepState::feedingAnimals), 24);
    EXPECT_EQ(EnumValue(PeepState::hostingEncounter), 26); // M23, D-3337: appended after tendingEnclosure
    EXPECT_EQ(EnumValue(ObjectType::animal), EnumValue(ObjectType::climate) + 1);
}

TEST_F(ZooFormatPin, PreM3ParkLoadsAndSimulatesIdentically)
{
    ASSERT_TRUE(loadFixture());

    EXPECT_EQ(gameState().entities.getEntityListCount(EntityType::animal), 3u);
    uint32_t keepers = 0;
    for (auto* staff : EntityList<Staff>())
        keepers += staff->assignedStaffType == StaffType::zookeeper ? 1 : 0;
    EXPECT_EQ(keepers, 1u);
    // A schema 3 zoo chunk has no habitat or social needs: they start full (D-14xx).
    for (const auto* animal : EntityList<Zoo::Animal>())
    {
        EXPECT_EQ(animal->habitat, Zoo::Animal::kMaxNeed);
        EXPECT_EQ(animal->social, Zoo::Animal::kMaxNeed);
        // Nor a lifecycle: the animals are young adults (D-1903).
        EXPECT_GT(animal->lifespanDays, animal->ageDays);
        EXPECT_FALSE(animal->isPregnant());
    }

    EXPECT_EQ(ShortChecksum(gameState()), kChecksumAtLoad);
    tick(500);
    EXPECT_EQ(ShortChecksum(gameState()), kChecksumAfter500Ticks);
}

TEST_F(ZooFormatPin, SaveRoundTripKeepsTheEntitiesChunk)
{
    ASSERT_TRUE(loadFixture());
    auto first = saveUncompressed();
    const auto entities = ChunkBytes(first, kEntitiesChunkId);
    ASSERT_FALSE(entities.empty());
    EXPECT_EQ(Hex(entities), kEntitiesChunkHash) << "entities chunk layout changed";

    ASSERT_TRUE(context->LoadParkFromStream(&first, ""));
    EXPECT_EQ(ShortChecksum(gameState()), kChecksumAtLoad);
    auto second = saveUncompressed();
    EXPECT_EQ(ChunkBytes(second, kEntitiesChunkId), entities);
}
