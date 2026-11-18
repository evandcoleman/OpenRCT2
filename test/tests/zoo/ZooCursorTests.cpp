/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M15 step 10 (D-2517): open mode must hand the cursor repository the generated zoo cursors for every CursorID,
// never the RCT2 bitmaps; standard mode keeps them. The cursor art itself is guarded in tools/zoo-art/test_cursors.py.

#include <cstring>
#include <gtest/gtest.h>
#include <openrct2-ui/ZooCursorData.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/interface/Cursors.h>

using namespace OpenRCT2::Ui;

namespace
{
    bool maskBit(const CursorData& data, int x, int y)
    {
        return (data.Mask[y * 4 + x / 8] >> (7 - x % 8)) & 1;
    }
} // namespace

TEST(ZooCursorTests, OpenModeUsesAZooCursorForEveryId)
{
    for (uint8_t i = 0; i < EnumValue(CursorID::count); i++)
    {
        const auto id = static_cast<CursorID>(i);
        const CursorData* open = selectCursorData(id, true);
        ASSERT_NE(open, nullptr) << +i;
        EXPECT_EQ(open, getZooCursorData(id)) << +i;
        if (id == CursorID::blank)
            continue;
        // Upstream has no bitmap for arrow and handPoint: the repository uses the system cursors for those.
        if (const CursorData* upstream = getCursorData(id); upstream != nullptr)
            EXPECT_NE(std::memcmp(open, upstream, sizeof(CursorData)), 0) << +i << " matches the RCT2 cursor";
        EXPECT_TRUE(maskBit(*open, open->HotSpot.X, open->HotSpot.Y)) << +i << ": hotspot off the cursor";
    }
}

TEST(ZooCursorTests, StandardModeKeepsTheUpstreamCursors)
{
    for (uint8_t i = 0; i < EnumValue(CursorID::count); i++)
    {
        const auto id = static_cast<CursorID>(i);
        EXPECT_EQ(selectCursorData(id, false), getCursorData(id)) << +i;
    }
}

TEST(ZooCursorTests, UndefinedAndCountHaveNoCursor)
{
    EXPECT_EQ(selectCursorData(CursorID::undefined, true), nullptr);
    EXPECT_EQ(selectCursorData(CursorID::count, true), nullptr);
}
