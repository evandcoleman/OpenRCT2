/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M22b: the monorail paint-truth file (docs/plans/2026-11-19-zoo-m22b-truth.md). Every distinct use of a g1 slot by a
// monorail piece, with the engine's own screen math, and the car's reference path for each piece and direction. The
// Python guards read it; nothing re-derives the projection.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <openrct2/interface/Viewport.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/ride/VehicleSubpositionData.h>
#include <openrct2/ride/ted/TrackElemType.h>
#include <openrct2/world/Location.hpp>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace OpenRCT2::ZooTest
{
    enum class PaintKind : uint8_t
    {
        track,
        support,
        station,
        entrance,
    };

    inline std::string_view PaintKindName(PaintKind kind)
    {
        constexpr std::array<std::string_view, 4> names = { "track", "support", "station", "entrance" };
        return names[static_cast<size_t>(kind)];
    }

    struct Screen
    {
        int32_t x{}, y{};
        bool operator==(const Screen&) const = default;
        auto operator<=>(const Screen&) const = default;
    };

    // One distinct use of a g1 slot. A use is the same image drawn the same way (paint point and bounding box in the
    // tile) whatever the height and the land: a support stack repeats one image at many heights, and listing each
    // height would make the file tens of megabytes. The first use wins: the fewest land steps, then the slope order.
    struct PaintUse
    {
        PaintKind kind{};
        TrackElemType piece{};
        uint8_t direction{};
        uint8_t sequence{};
        uint8_t rotation{};
        CoordsXYZ paint;       // tile-relative x, y; z relative to the piece's base
        CoordsXYZ boundOffset; // same frame
        CoordsXYZ boundLength;
        Screen anchor;
        std::vector<Screen> rail;    // relative to `anchor`
        std::vector<Screen> ends;    // relative to `anchor`
        std::vector<Screen> surface; // N, E, S, W corners of the tile's land, relative to `anchor`
        int32_t landSteps{};
        int32_t slope{};

        auto key() const
        {
            return std::make_tuple(
                kind, piece, direction, sequence, rotation, paint.x, paint.y, boundOffset.x, boundOffset.y, boundLength.x,
                boundLength.y, boundLength.z);
        }
    };

    // A path point of the car: world units from the piece's origin tile corner and base z.
    struct PathPoint
    {
        int32_t x, y, z, yaw, pitch;
    };

    // The engine's subposition data for `piece` facing `direction`, vehicleZOffset included in z.
    inline std::vector<PathPoint> EnginePath(TrackElemType piece, uint8_t direction, int32_t vehicleZOffset)
    {
        std::vector<PathPoint> path;
        const auto index = (static_cast<size_t>(piece) << 2) | (direction & 3);
        const auto* list = gTrackVehicleInfo[static_cast<size_t>(VehicleTrackSubposition::standard)][index];
        for (uint16_t i = 0; list != nullptr && i < list->size; i++)
        {
            const auto& info = list->info[i];
            path.push_back({ info.x, info.y, info.z + vehicleZOffset, info.yaw, static_cast<int32_t>(info.pitch) });
        }
        return path;
    }

} // namespace OpenRCT2::ZooTest
