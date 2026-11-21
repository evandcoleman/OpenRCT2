/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// PLAN M8 step 8 (D-1811): with legacy import off, the user entry points accept only .park files and the track tools
// are hidden, while the importers and LoadParkFromFile still load RCT2 files (upstream's tests rely on that).

#include "ZooTestFixture.h"

#include <algorithm>
#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/FileClassifier.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/StartupHelpers.h>
#include <openrct2/core/LegacyImport.h>
#include <openrct2/core/Path.hpp>
#include <openrct2/core/String.hpp>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <string>
#include <system_error>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr auto kOff = LegacyImport::off;
    constexpr auto kOn = LegacyImport::on;
    const std::string kSv6Fixture = "testdata/parks/bpb.sv6";

    bool Contains(std::string_view pattern, std::string_view extension)
    {
        return pattern.find(extension) != std::string_view::npos;
    }

    // A scratch folder removed at the end of the test.
    struct TempDir
    {
        std::filesystem::path path;

        explicit TempDir(const std::string& name)
            : path(std::filesystem::temp_directory_path() / name)
        {
            std::filesystem::remove_all(path);
            std::filesystem::create_directories(path);
        }
        ~TempDir()
        {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };
} // namespace

TEST(ZooLegacyImport, DefaultIsOff)
{
    EXPECT_EQ(DefaultLegacyImport(), kOff);
}

TEST(ZooLegacyImport, OnlyParkFilesWhenOff)
{
    for (const auto extension : { FileExtension::sc4, FileExtension::sv4, FileExtension::td4, FileExtension::sc6,
                                  FileExtension::sv6, FileExtension::td6, FileExtension::unknown })
    {
        EXPECT_FALSE(IsLegacyFileAllowed(kOff, extension)) << static_cast<int>(extension);
        EXPECT_TRUE(IsLegacyFileAllowed(kOn, extension)) << static_cast<int>(extension);
    }
    EXPECT_TRUE(IsLegacyFileAllowed(kOff, FileExtension::park));

    for (const auto type : { FileType::savedGame, FileType::scenario, FileType::trackDesign, FileType::undefined })
    {
        EXPECT_FALSE(IsLegacyFileAllowed(kOff, type)) << static_cast<int>(type);
        EXPECT_TRUE(IsLegacyFileAllowed(kOn, type)) << static_cast<int>(type);
    }
    EXPECT_TRUE(IsLegacyFileAllowed(kOff, FileType::park));
}

TEST(ZooLegacyImport, ScanSpecsDropLegacyFormats)
{
    const auto off = ScenarioScanSpec(kOff);
    EXPECT_EQ(off.pattern, "*.park");
    EXPECT_FALSE(off.legacyFolders);
    const auto on = ScenarioScanSpec(kOn);
    EXPECT_TRUE(Contains(on.pattern, "*.sc6") && Contains(on.pattern, "*.sc4") && Contains(on.pattern, "*.park"));
    EXPECT_TRUE(on.legacyFolders);

    EXPECT_FALSE(Contains(TrackScanPattern(kOff), ".td6") || Contains(TrackScanPattern(kOff), ".td4"));
    EXPECT_TRUE(Contains(TrackScanPattern(kOff), "*.td7"));
    EXPECT_TRUE(Contains(TrackScanPattern(kOn), "*.td6") && Contains(TrackScanPattern(kOn), "*.td4"));
}

TEST(ZooLegacyImport, LegacyRootCommandsHiddenWhenOff)
{
    for (const auto* name : { "set-rct2", "track" })
    {
        EXPECT_FALSE(IsRootCommandShown(kOff, name)) << name;
        EXPECT_TRUE(IsRootCommandShown(kOn, name)) << name;
    }
    for (const auto* name : { "", "convert", "screenshot", "zoo", "zoo-sim", "scan-objects" })
        EXPECT_TRUE(IsRootCommandShown(kOff, name)) << name;
}

TEST(ZooLegacyImport, TitleToolboxHasNoTrackToolsWhenOff)
{
    const auto off = TitleToolboxEntries(kOff);
    EXPECT_EQ(std::count(off.begin(), off.end(), TitleToolboxEntry::trackDesigner), 0);
    EXPECT_EQ(std::count(off.begin(), off.end(), TitleToolboxEntry::trackManager), 0);
    EXPECT_EQ(std::count(off.begin(), off.end(), TitleToolboxEntry::scenarioEditor), 1);
    EXPECT_EQ(TitleToolboxEntries(kOn).size(), 5u);
}

TEST(ZooLegacyImport, CopiesOriginalUserFilesOnlyWhenOn)
{
    EXPECT_FALSE(ShouldCopyOriginalUserFiles(kOff));
    EXPECT_TRUE(ShouldCopyOriginalUserFiles(kOn));
}

TEST(ZooLegacyImport, GuiSearchesForRCT2EvenWithLegacyImportOff)
{
    int lookups = 0;
    const auto found = [&] { ++lookups; return true; };
    EXPECT_EQ(DecideStartupArt(false, false, found), StartupArt::rct2);
    EXPECT_EQ(lookups, 1);
}

TEST(ZooLegacyImport, OpenArtStartsOnlyOnExplicitRequestOrCancelledPrompt)
{
    int lookups = 0;
    const auto cancelled = [&] { ++lookups; return false; };
    EXPECT_EQ(DecideStartupArt(false, false, cancelled), StartupArt::openCancelled);
    EXPECT_EQ(DecideStartupArt(false, true, cancelled), StartupArt::openExplicit);
    EXPECT_EQ(lookups, 1) << "ZOO_NO_RCT2 never prompts";
}

TEST(ZooLegacyImport, HeadlessNeverLooksForRCT2)
{
    int lookups = 0;
    const auto locate = [&] { ++lookups; return false; };
    EXPECT_EQ(DecideStartupArt(true, false, locate), StartupArt::openHeadless);
    EXPECT_EQ(DecideStartupArt(true, true, locate), StartupArt::openHeadless);
    EXPECT_EQ(lookups, 0);
}

class ZooLegacyImportContext : public ZooTestFixture
{
};

TEST_F(ZooLegacyImportContext, ContextOwnsTheBuildDefault)
{
    EXPECT_EQ(context->GetLegacyImport(), DefaultLegacyImport());
}

// A user scenario folder holding an .sc6 and a .park: only the .park is listed, and nothing from an RCT install.
TEST_F(ZooLegacyImportContext, ScenarioRepositoryListsOnlyParkWhenOff)
{
    TempDir user("zoo-m8-legacy-user");
    const auto scenarios = user.path / "scenario";
    std::filesystem::create_directories(scenarios);
    std::filesystem::copy_file(kSv6Fixture, scenarios / "legacy.sc6");
    const auto zooScenario = std::filesystem::path(ZOO_SOURCE_DATA_DIR) / "scenarios" / "duckweed-common.park";
    std::filesystem::copy_file(zooScenario, scenarios / "mine.park");

    auto& contextEnv = context->GetPlatformEnvironment();
    DirBaseValues basePaths;
    for (size_t i = 0; i < kDirBaseCount; i++)
        basePaths[i] = contextEnv.GetDirectoryPath(static_cast<DirBase>(i));
    basePaths[static_cast<size_t>(DirBase::user)] = user.path.string();
    basePaths[static_cast<size_t>(DirBase::cache)] = user.path.string();
    auto env = CreatePlatformEnvironment(basePaths);

    auto repository = CreateScenarioRepository(*env, kOff);
    repository->Scan(LANGUAGE_ENGLISH_UK);
    bool listsMine = false;
    for (size_t i = 0; i < repository->GetCount(); i++)
    {
        const auto& path = repository->GetByIndex(i)->Path;
        EXPECT_TRUE(String::endsWith(path, ".park", true)) << path;
        listsMine |= String::endsWith(path, "mine.park", true);
    }
    EXPECT_TRUE(listsMine);
}

TEST_F(ZooLegacyImportContext, StartupRefusesSv6WhenOff)
{
    ASSERT_EQ(context->GetLegacyImport(), kOff);
    const auto result = loadStartupFile(*context, context->GetPlatformEnvironment(), kSv6Fixture);
    EXPECT_EQ(result.status, StartupOpenStatus::fileOpenFailure);
    EXPECT_EQ(result.message, STR_LEGACY_FILES_DISABLED);
}

TEST_F(ZooLegacyImportContext, LoadParkFromFileStillLoadsSv6)
{
    ASSERT_EQ(context->GetLegacyImport(), kOff);
    EXPECT_TRUE(context->LoadParkFromFile(kSv6Fixture));
}
