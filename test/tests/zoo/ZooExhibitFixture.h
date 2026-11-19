/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "ZooAnimalFixture.h"

#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

namespace OpenRCT2::ZooTest
{
    constexpr std::string_view kSteelFenceId = "zoo.wall.fence_steel";
    constexpr std::string_view kGlassWallId = "zoo.wall.glass";
    constexpr std::string_view kNetWallId = "zoo.wall.net";
    constexpr std::string_view kNetDoorId = "zoo.wall.net_door";
    constexpr std::string_view kPerchBranchId = "zoo.scenery_small.perch_branch";
    constexpr std::string_view kPerchPostId = "zoo.scenery_small.perch_post";
    constexpr std::string_view kShadeRockId = "zoo.scenery_small.shade_rock";
    constexpr std::string_view kOtterId = "zoo.animal.otter";
    constexpr std::string_view kPenguinId = "zoo.animal.humboldt_penguin";
    constexpr std::string_view kMacawId = "zoo.animal.scarlet_macaw";
    constexpr std::string_view kKookaburraId = "zoo.animal.kookaburra";

    /**
     * M21 exhibits on a 16x16 park. Every exhibit fills tiles 4..9 x 4..8 with a footpath along y = 3 on its south side
     * (direction 3 faces it), and the capybara loaded as the default species.
     * - water: steel fence round three sides and a glass pane facing the path; a pool of `depth` land steps on the
     *   interior tiles x 5..8, y 5..7 (12 of the 30 tiles, so 60 % dry).
     * - aviary: net round all four sides, a net door on the path side at x = 6, and a footpath from the door in to
     *   (6, 6).
     * - pen: the same rectangle in steel, no pool.
     */
    class ZooExhibitFixture : public ZooAnimalFixture
    {
    protected:
        static constexpr TileCoordsXY kExhibitMin{ 4, 4 };
        static constexpr TileCoordsXY kExhibitMax{ 9, 8 };
        static constexpr TileCoordsXY kPoolMin{ 5, 5 };
        static constexpr TileCoordsXY kPoolMax{ 8, 7 };
        static constexpr TileCoordsXY kDoorTile{ 6, 4 };
        static constexpr Direction kPathSide = 3;

        static void StartPark(Zoo::ScriptedParkBuilder& builder)
        {
            builder.map(16, 16).flatLand(14).ownAll().pathLine({ 3, 3 }, { 10, 3 });
        }

        void buildWaterExhibit(uint8_t depthSteps = 2)
        {
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            StartPark(builder);
            for (int32_t y = kPoolMin.y; y <= kPoolMax.y; y++)
                for (int32_t x = kPoolMin.x; x <= kPoolMax.x; x++)
                    if (depthSteps > 0)
                        builder.pool({ x, y }, depthSteps);
            builder.exhibitRect(kExhibitMin, kExhibitMax, kSteelFenceId, kGlassWallId, kPathSide);
            finish(builder);
        }

        void buildPen()
        {
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            StartPark(builder);
            builder.fenceRect(kExhibitMin, kExhibitMax, kSteelFenceId);
            finish(builder);
        }

        // Two perches, a low branch and a tall post, on tiles (5, 6) and (8, 7).
        static constexpr TileCoordsXY kBranchTile{ 5, 6 };
        static constexpr TileCoordsXY kPostTile{ 8, 7 };

        void buildAviary(bool withPerches = false)
        {
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            StartPark(builder);
            builder.fenceRect(kExhibitMin, kExhibitMax, kNetWallId)
                .removeFence(kDoorTile, kPathSide)
                .fence(kDoorTile, kPathSide, kNetDoorId)
                .pathLine({ 6, 4 }, { 6, 6 });
            if (withPerches)
                builder.scenery(kBranchTile, kPerchBranchId).scenery(kPostTile, kPerchPostId);
            finish(builder);
        }

        // The tile centre at the ground, as a world position.
        CoordsXY centreOf(const TileCoordsXY& tile)
        {
            return tile.toCoordsXY().toTileCentre();
        }

    private:
        void finish(Zoo::ScriptedParkBuilder& builder)
        {
            auto result = builder.finish();
            ASSERT_TRUE(result.success) << result.error;
            loadSpecies();
        }
    };
} // namespace OpenRCT2::ZooTest
