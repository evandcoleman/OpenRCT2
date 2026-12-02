/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M29 (D-3773, D-3780): a characterisation pin. Layout files written before M29 (no polygon water, scatter, credits...)
// must keep building the same park chunk for chunk. The constants were recorded at the M29 base; a change here means
// the M29 loader changed what an old file builds, which is a bug unless the plan says otherwise.

#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <openrct2/GameState.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/zoo/layout/LayoutBuilder.h>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <openrct2/zoo/scenario/StarterScenarios.h>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using namespace OpenRCT2::ZooTest;

namespace
{
    // D-3831: re-pinned once. Every layout park now opens with RCT2's four queue surfaces (the two files below list none of
    // their own), so their parks gained those four objects and nothing else; duckweed-common already listed them.
    constexpr uint64_t kBronxV0Digest = 18118592841384401735ULL;
    constexpr uint64_t kScale160Digest = 15785073361276483712ULL;
    // D-3832: duckweed-common's layout asks for the animal-house gate, so its houses wait for a species.
    constexpr uint64_t kDuckweedCommonDigest = 8688565922063432687ULL;

    constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
    constexpr uint64_t kFnvPrime = 1099511628211ULL;

    uint64_t Fnv1a(uint64_t hash, const uint8_t* data, size_t size)
    {
        for (size_t i = 0; i < size; i++)
            hash = (hash ^ data[i]) * kFnvPrime;
        return hash;
    }

    // Chunk id, length and bytes, in id order (std::map), authoring chunk (build date) erased.
    uint64_t DigestChunks(std::map<uint32_t, std::vector<uint8_t>> chunks)
    {
        chunks.erase(kAuthoringChunkId);
        uint64_t hash = kFnvOffset;
        for (const auto& [id, bytes] : chunks)
        {
            const uint64_t size = bytes.size();
            hash = Fnv1a(hash, reinterpret_cast<const uint8_t*>(&id), sizeof(id));
            hash = Fnv1a(hash, reinterpret_cast<const uint8_t*>(&size), sizeof(size));
            hash = Fnv1a(hash, bytes.data(), bytes.size());
        }
        return hash;
    }

    std::string Describe(const std::vector<LayoutError>& errors, const std::string& file)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError(file, error);
        return text;
    }
} // namespace

class ZooLayoutPin : public ZooTestFixture
{
protected:
    uint64_t digestOfTheLayout(const std::string& file)
    {
        const auto parsed = ParseLayoutFile(std::string(ZOO_TEST_DATA_DIR) + "/layouts/" + file);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors, file);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors, file);
        const auto built = BuildLayoutPark(gameState(), *context, parsed.layout);
        EXPECT_TRUE(built.success()) << file << ": " << built.errorPath << ": " << built.park.error;
        MemoryStream stream;
        ExportStarterScenario(gameState(), stream);
        stream.SetPosition(0);
        return DigestChunks(ParkChunks(stream));
    }
};

TEST_F(ZooLayoutPin, PreM29LayoutsBuildUnchanged)
{
    const auto bronx = digestOfTheLayout("bronx-v0.json");
    const auto scale = digestOfTheLayout("scale-160.json");
    const auto duckweed = digestOfTheLayout("duckweed-common.json");
    std::printf("PIN bronx-v0=%llu scale-160=%llu duckweed-common=%llu\n", static_cast<unsigned long long>(bronx),
        static_cast<unsigned long long>(scale), static_cast<unsigned long long>(duckweed));

    EXPECT_EQ(bronx, kBronxV0Digest) << "bronx-v0.json no longer builds the same park";
    EXPECT_EQ(scale, kScale160Digest) << "scale-160.json no longer builds the same park";
    EXPECT_EQ(duckweed, kDuckweedCommonDigest) << "duckweed-common.json no longer builds the same park";
}
