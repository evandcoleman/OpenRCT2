/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M18 (D-2826, D-2827): the squeeze corridor, laid out by ScriptedParkBuilder. The track tests and the m18 showcase
// tour build the same park from here.

#include "../../ride/ted/TrackElemType.h"
#include "../../world/Location.hpp"
#include "ScriptedParkBuilder.h"

#include <array>

// A one-tile-wide zebra corridor (x 9, y 8..14) on a 24x24 map that a junior coaster climb crosses along y = 11 from
// (7, 11), starting 48 above the ground (clear of a steel fence and a zebra, D-2805). The climb's one footing on the
// corridor, (9, 11), walls the trough on (9, 13) off from the zebra on (9, 9), so the zebra squeezes past it to drink.
namespace OpenRCT2::Zoo
{
    constexpr uint8_t kSqueezeLandHeight = 14;
    constexpr int32_t kSqueezeGroundZ = kSqueezeLandHeight * kCoordsZStep;
    constexpr int32_t kSqueezeTrackZ = kSqueezeGroundZ + 48;
    constexpr TileCoordsXY kCorridorFrom{ 9, 8 };
    constexpr TileCoordsXY kCorridorTo{ 9, 14 };
    constexpr TileCoordsXY kSqueezeClimbStart{ 7, 11 };
    constexpr TileCoordsXY kSqueezeFooting{ 9, 11 };
    constexpr TileCoordsXY kSqueezeTrough{ 9, 13 };
    constexpr TileCoordsXY kSqueezeZebra{ 9, 9 };
    constexpr std::array<TrackElemType, 5> kSqueezeClimb = { TrackElemType::flatToUp25, TrackElemType::up25,
                                                             TrackElemType::up25, TrackElemType::up25,
                                                             TrackElemType::up25ToFlat };

    inline ScriptedParkBuilder& BuildSqueezeCorridor(ScriptedParkBuilder& builder)
    {
        return builder.map(24, 24)
            .flatLand(kSqueezeLandHeight)
            .ownAll()
            .fenceRect(kCorridorFrom, kCorridorTo, "zoo.wall.fence_steel")
            .pathLine({ kCorridorFrom.x - 1, kCorridorTo.y + 1 }, { kCorridorTo.x + 1, kCorridorTo.y + 1 })
            .ride("rct2.ride.zldb")
            .trackRun(kSqueezeClimb, kSqueezeClimbStart, 2, kSqueezeTrackZ)
            .scenery(kSqueezeTrough, "zoo.scenery_small.water_trough")
            .animal(kSqueezeZebra, "zoo.animal.zebra");
    }
} // namespace OpenRCT2::Zoo
