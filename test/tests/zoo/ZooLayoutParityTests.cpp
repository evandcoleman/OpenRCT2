/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M25 (D-3709, D-3711): the layout file of a starter scenario builds the same park as the C++ starter, chunk for chunk.

#include "ZooParkChunks.h"
#include "ZooTestFixture.h"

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
    std::string FixturePath(const std::string& name)
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/layouts/" + name;
    }

    std::string Describe(const std::vector<LayoutError>& errors, const std::string& file)
    {
        std::string text;
        for (const auto& error : errors)
            text += "\n  " + FormatLayoutError(file, error);
        return text;
    }
} // namespace

class ZooLayoutParity : public ZooTestFixture
{
protected:
    std::map<uint32_t, std::vector<uint8_t>> exportedChunks()
    {
        MemoryStream stream;
        ExportStarterScenario(gameState(), stream);
        stream.SetPosition(0);
        return ParkChunks(stream);
    }

    std::map<uint32_t, std::vector<uint8_t>> chunksOfTheStarter(const std::string& id)
    {
        const auto* starter = FindStarterScenario(id);
        EXPECT_NE(starter, nullptr) << id;
        const auto built = BuildStarterScenario(gameState(), *context, *starter);
        EXPECT_TRUE(built.success) << built.error;
        return exportedChunks();
    }

    std::map<uint32_t, std::vector<uint8_t>> chunksOfTheLayout(const std::string& file)
    {
        const auto path = FixturePath(file);
        const auto parsed = ParseLayoutFile(path);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed.errors, file);
        const auto objectErrors = CheckLayoutObjects(parsed.layout, context->GetObjectRepository());
        EXPECT_TRUE(objectErrors.empty()) << Describe(objectErrors, file);
        const auto built = BuildLayoutPark(gameState(), *context, parsed.layout);
        EXPECT_TRUE(built.success()) << built.errorPath << ": " << built.park.error;
        return exportedChunks();
    }
};

// The layout file holds the exact call sequence of BuildStarterScenario plus BuildDuckweedCommon. A mismatch is fixed
// in the loader's order or the file, never in the C++ starter.
TEST_F(ZooLayoutParity, DuckweedLayoutMatchesTheStarterBuilder)
{
    // The layout goes first: the C++ starter loads objects the file must name itself, and building it first would leave
    // them loaded and hide an `objects` or `sceneryGroups` entry missing from the JSON.
    const auto layout = chunksOfTheLayout("duckweed-common.json");
    const auto starter = chunksOfTheStarter("duckweed-common");

    ExpectSameParkChunks(starter, layout, "duckweed-common.json", "the layout file and the C++ starter must build the same park");
}
