/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN M8 step 9 (D-1812): the zoo title sequence is generated, pinned, loads with legacy import off, and is the
// default title sequence when legacy import is off.

#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/FileClassifier.h>
#include <openrct2/core/LegacyImport.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/Zip.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/scenes/title/TitleSequence.h>
#include <openrct2/scenes/title/TitleSequenceManager.h>
#include <openrct2/zoo/ZooPark.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/title/ZooTitleSequence.h>
#include <string>
#include <system_error>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    const std::string kCommittedSequence = std::string(ZOO_SOURCE_DATA_DIR) + "/sequence/zoo.parkseq";
    constexpr std::string_view kScript = "script.txt";

    std::string ScriptText(const std::string& sequencePath)
    {
        auto zip = Zip::Open(sequencePath, ZipAccess::read);
        const auto bytes = zip->GetFileData(kScript);
        return { bytes.begin(), bytes.end() };
    }

    std::map<uint32_t, std::vector<uint8_t>> TitleParkChunks(const std::string& sequencePath)
    {
        auto sequence = Title::LoadTitleSequence(sequencePath);
        if (sequence == nullptr || sequence->Saves.empty())
            return {};
        auto handle = Title::TitleSequenceGetParkHandle(*sequence, 0);
        if (handle == nullptr || handle->Stream == nullptr)
            return {};
        auto chunks = ParkChunks(*handle->Stream);
        chunks.erase(kAuthoringChunkId);
        return chunks;
    }
} // namespace

class ZooTitle : public ZooTestFixture
{
};

// The committed sequence is exactly what `openrct2-cli zoo title` makes: the same script, and the same park chunk by
// chunk (the authoring chunk holds the build date).
TEST_F(ZooTitle, CommittedSequenceMatchesBuilder)
{
    const auto fresh = (std::filesystem::temp_directory_path() / "zoo-m8-title.parkseq").string();
    ASSERT_EQ(WriteZooTitleSequence(*context, fresh), "");

    EXPECT_EQ(ScriptText(fresh), ScriptText(kCommittedSequence))
        << "regenerate with `openrct2-cli zoo title data/zoo/sequence/zoo.parkseq`";
    const auto freshChunks = TitleParkChunks(fresh);
    auto committedChunks = TitleParkChunks(kCommittedSequence);
    ASSERT_FALSE(freshChunks.empty());
    EXPECT_EQ(freshChunks.size(), committedChunks.size());
    for (const auto& [id, bytes] : freshChunks)
        EXPECT_TRUE(committedChunks.contains(id) && committedChunks[id] == bytes)
            << "chunk 0x" << std::hex << id << " differs; regenerate with `openrct2-cli zoo title`";
    std::error_code ignored;
    std::filesystem::remove(fresh, ignored);
}

// Every park in the sequence is a .park, so the title loads with legacy import off, and it is a zoo with animals.
TEST_F(ZooTitle, LoadsWithLegacyOff)
{
    ASSERT_EQ(context->GetLegacyImport(), LegacyImport::off);
    auto sequence = Title::LoadTitleSequence(kCommittedSequence);
    ASSERT_NE(sequence, nullptr);
    ASSERT_FALSE(sequence->Saves.empty());
    for (const auto& save : sequence->Saves)
        EXPECT_TRUE(IsLegacyFileAllowed(LegacyImport::off, GetFileExtensionType(save))) << save;

    auto handle = Title::TitleSequenceGetParkHandle(*sequence, 0);
    ASSERT_NE(handle, nullptr);
    ASSERT_TRUE(context->LoadParkFromStream(handle->Stream.get(), handle->HintPath));
    EXPECT_TRUE(IsZooPark());
    size_t animals = 0;
    for ([[maybe_unused]] const auto* animal : EntityList<Animal>())
        animals++;
    EXPECT_GT(animals, 0u);
}

TEST_F(ZooTitle, DefaultIsZooWhenOff)
{
    EXPECT_EQ(DefaultTitleSequencePreset(LegacyImport::off), "*ZOO");
    EXPECT_EQ(DefaultTitleSequencePreset(LegacyImport::on), "*OPENRCT2");

    // The installed sequence is a predefined one under that id.
    TitleSequenceManager::Scan();
    const auto index = TitleSequenceManager::GetIndexForConfigID("*ZOO");
    ASSERT_LT(index, TitleSequenceManager::GetCount()) << "zoo.parkseq is not installed in data/sequence";
    EXPECT_NE(TitleSequenceManager::GetPredefinedIndex(index), TitleSequenceManager::kPredefinedIndexCustom);
}
