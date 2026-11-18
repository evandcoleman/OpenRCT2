/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M13 step 1: the sprite coverage audit (D-2303). The recorder is driven directly, so these tests need no
// window and no graphics; the JSON it writes is what tools/zoo-art/sprite_audit.py reads.

#include <atomic>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/drawing/SpriteAudit.h>
#include <string>
#include <thread>

using namespace OpenRCT2;
using namespace OpenRCT2::SpriteAudit;

namespace
{
    constexpr uint32_t kCovered = 100;
    constexpr uint32_t kBlank = 200;
    constexpr uint32_t kMissingA = 300;
    constexpr uint32_t kMissingB = 301;
    constexpr uint32_t kMissingC = 302;

    Coverage Classify(uint32_t index)
    {
        if (index == kCovered)
            return Coverage::covered;
        if (index == kBlank)
            return Coverage::intentionallyBlank;
        return Coverage::missing;
    }

    json_t Report(const Recorder& recorder)
    {
        return Json::FromString(recorder.toJson());
    }

    const json_t* FindMissing(const json_t& report, const std::string& kind, int64_t index, const std::string& surface)
    {
        for (const auto& entry : report.at("missing"))
        {
            if (entry.at("kind") == kind && entry.at("index") == index && entry.at("surface") == surface)
                return &entry;
        }
        return nullptr;
    }
} // namespace

TEST(ZooSpriteAudit, ReportsMissingG1WithSurfaceAndContext)
{
    Recorder recorder("open", Classify);
    recorder.setContext("m13:staff");
    recorder.recordG1(kMissingA, Surface::widget);
    recorder.recordG1(kMissingA, Surface::widget);
    recorder.setContext("m13:title");
    recorder.recordG1(kMissingA, Surface::widget);
    recorder.recordG1(kMissingB, Surface::viewport);

    const auto report = Report(recorder);
    const auto* widget = FindMissing(report, "g1", kMissingA, "widget");
    ASSERT_NE(widget, nullptr);
    EXPECT_EQ(widget->at("count"), 3);
    EXPECT_EQ(widget->at("contexts"), json_t::array({ "m13:staff", "m13:title" }));
    const auto* viewport = FindMissing(report, "g1", kMissingB, "viewport");
    ASSERT_NE(viewport, nullptr);
    EXPECT_EQ(viewport->at("count"), 1);
    // The same index on two surfaces is two entries: widget misses are M13's, viewport misses are M15's.
    EXPECT_EQ(FindMissing(report, "g1", kMissingA, "viewport"), nullptr);
}

TEST(ZooSpriteAudit, OpenAndIntentionallyBlankNotReported)
{
    Recorder recorder("open", Classify);
    recorder.recordG1(kCovered, Surface::widget);
    recorder.recordG1(kBlank, Surface::widget);
    recorder.recordG1(kMissingA, Surface::widget);

    const auto report = Report(recorder);
    ASSERT_EQ(report.at("missing").size(), 1u);
    EXPECT_EQ(report.at("missing")[0].at("index"), kMissingA);
    // Everything resolved is still `drawn`, covered or not, so M15 can see what the game touched.
    EXPECT_EQ(report.at("drawn").at("g1"), json_t::parse("[[100,100],[200,200],[300,300]]"));
}

TEST(ZooSpriteAudit, LoadTimeResolvesAreNotWidgetMisses)
{
    // An object copying a g1 image while it loads is not a draw: the walk's widget gate must not count it.
    Recorder recorder("open", Classify);
    recorder.recordG1(kMissingA, Surface::load);

    const auto report = Report(recorder);
    EXPECT_EQ(FindMissing(report, "g1", kMissingA, "widget"), nullptr);
    EXPECT_NE(FindMissing(report, "g1", kMissingA, "load"), nullptr);
}

TEST(ZooSpriteAudit, ObjDataMissesAreKeyedByFile)
{
    Recorder recorder("open", Classify);
    recorder.recordObjData("TARMAC.DAT", 7);
    recorder.recordObjData("TARMAC.DAT", 7);

    const auto report = Report(recorder);
    ASSERT_EQ(report.at("missing").size(), 1u);
    const auto& entry = report.at("missing")[0];
    EXPECT_EQ(entry.at("kind"), "objdata");
    EXPECT_EQ(entry.at("file"), "TARMAC.DAT");
    EXPECT_EQ(entry.at("index"), 7);
    EXPECT_EQ(entry.at("count"), 2);
}

TEST(ZooSpriteAudit, DrawnIsMergedIndexRanges)
{
    Recorder recorder("open", Classify);
    for (uint32_t index : { kMissingC, kMissingA, kMissingB, kCovered })
        recorder.recordG1(index, Surface::widget);

    EXPECT_EQ(Report(recorder).at("drawn").at("g1"), json_t::parse("[[100,100],[300,302]]"));
}

TEST(ZooSpriteAudit, RctModeNeverReportsMissing)
{
    // With real RCT2 data every g1 entry is real: `drawn` is still recorded, `missing` is empty.
    Recorder recorder("rct2", [](uint32_t) { return Coverage::covered; });
    recorder.recordG1(kMissingA, Surface::widget);

    const auto report = Report(recorder);
    EXPECT_EQ(report.at("mode"), "rct2");
    EXPECT_TRUE(report.at("missing").empty());
    EXPECT_EQ(report.at("drawn").at("g1"), json_t::parse("[[300,300]]"));
}

TEST(ZooSpriteAudit, JsonV1Shape)
{
    Recorder recorder("open", Classify);
    recorder.setContext("a");
    recorder.recordG1(kMissingA, Surface::widget);

    const auto report = Report(recorder);
    EXPECT_EQ(report.at("version"), 1);
    EXPECT_EQ(report.at("mode"), "open");
    EXPECT_EQ(report.at("contexts"), json_t::array({ "a" }));
    const auto& entry = report.at("missing")[0];
    for (const char* key : { "kind", "index", "surface", "count", "contexts" })
        EXPECT_TRUE(entry.contains(key)) << key;
    EXPECT_FALSE(entry.contains("file"));
}

TEST(ZooSpriteAudit, DisabledRecordsNothing)
{
    Stop();
    const auto path = (std::filesystem::temp_directory_path() / "zoo-sprite-audit-disabled.json").string();
    std::filesystem::remove(path);

    EXPECT_FALSE(IsEnabled());
    SetContext("ignored");
    RecordG1(kMissingA);
    RecordObjData("TARMAC.DAT", 1);
    Flush();
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(ZooSpriteAudit, EnabledFlushWritesTheReportWithTheCurrentSurface)
{
    const auto path = (std::filesystem::temp_directory_path() / "zoo-sprite-audit-enabled.json").string();
    std::filesystem::remove(path);
    Start(path, "open", Classify);
    SetContext("tour:stage");
    RecordG1(kMissingA); // widget by default
    {
        SurfaceScope scope(Surface::viewport);
        RecordG1(kMissingB);
    }
    RecordG1(kMissingC); // back to widget after the scope
    Flush();
    Stop();

    ASSERT_TRUE(std::filesystem::exists(path));
    const auto report = Json::ReadFromFile(path);
    EXPECT_NE(FindMissing(report, "g1", kMissingA, "widget"), nullptr);
    EXPECT_NE(FindMissing(report, "g1", kMissingB, "viewport"), nullptr);
    EXPECT_NE(FindMissing(report, "g1", kMissingC, "widget"), nullptr);
    std::filesystem::remove(path);
}

// A loader thread copying g1 images must not turn the UI thread's widget draws into loads (the title menu's
// icons were read as load misses while a park's objects loaded).
TEST(ZooSpriteAudit, SurfaceScopeIsPerThread)
{
    const auto path = (std::filesystem::temp_directory_path() / "zoo-sprite-audit-threads.json").string();
    std::filesystem::remove(path);
    Start(path, "open", Classify);
    std::atomic<bool> loading{ false };
    std::atomic<bool> drawn{ false };
    std::thread loader([&] {
        SurfaceScope scope(Surface::load);
        loading = true;
        while (!drawn)
            std::this_thread::yield();
    });
    while (!loading)
        std::this_thread::yield();
    RecordG1(kMissingA); // this thread draws a widget while the loader's scope is open
    drawn = true;
    loader.join();
    Flush();
    Stop();

    const auto report = Json::ReadFromFile(path);
    EXPECT_NE(FindMissing(report, "g1", kMissingA, "widget"), nullptr);
    EXPECT_EQ(FindMissing(report, "g1", kMissingA, "load"), nullptr);
    std::filesystem::remove(path);
}

TEST(ZooSpriteAudit, ViewportScopeCoversWorkerThreads)
{
    const auto path = (std::filesystem::temp_directory_path() / "zoo-sprite-audit-workers.json").string();
    std::filesystem::remove(path);
    Start(path, "open", Classify);
    {
        SurfaceScope scope(Surface::viewport);
        std::thread worker([] { RecordG1(kMissingB); });
        worker.join();
    }
    Flush();
    Stop();

    const auto report = Json::ReadFromFile(path);
    EXPECT_NE(FindMissing(report, "g1", kMissingB, "viewport"), nullptr);
    std::filesystem::remove(path);
}
