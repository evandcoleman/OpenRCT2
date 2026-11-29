/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M30 (D-3784): stepping through a run of track pieces laid end to end, as TrackDesignPlaceRide lays a design out. The
// builder's trackRun and a layout's `rides[]` both walk a run with these, so a run covers the same tiles either way.

#include "../../ride/TrackData.h"
#include "../../ride/ted/TrackElemType.h"
#include "../../ride/ted/TrackElementDescriptor.h"
#include "../../world/Location.hpp"
#include "../../world/Map.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace OpenRCT2::Zoo
{
    // Where the next piece of a run starts: its origin tile, the height the track enters it at (world z) and the way the
    // run heads.
    struct TrackCursor
    {
        CoordsXYZ position;
        Direction direction{};

        bool operator==(const TrackCursor&) const = default;
    };

    // The base z (world units) of `piece` laid at `cursor`: a piece that enters above its own base sits lower.
    inline int32_t TrackPieceBaseZ(TrackElemType piece, const TrackCursor& cursor)
    {
        return cursor.position.z - TrackMetadata::GetTrackElementDescriptor(piece).coordinates.zBegin;
    }

    // Where the piece after `piece` starts when `piece` is laid at `cursor`, or nothing for a piece that ends on a
    // diagonal, which a run does not lay.
    inline std::optional<TrackCursor> NextTrackCursor(TrackElemType piece, const TrackCursor& cursor)
    {
        const auto& coordinates = TrackMetadata::GetTrackElementDescriptor(piece).coordinates;
        if (coordinates.rotationEnd & (1 << 2))
            return std::nullopt;
        const auto offset = CoordsXY{ coordinates.x, coordinates.y }.rotate(cursor.direction);
        const Direction direction = (cursor.direction + coordinates.rotationEnd - coordinates.rotationBegin) & 3;
        const CoordsXY end = CoordsXY{ cursor.position } + offset + CoordsDirectionDelta[direction];
        return TrackCursor{ { end, TrackPieceBaseZ(piece, cursor) + coordinates.zEnd }, direction };
    }

    // One block of a piece: its sequence index and the tile it stands on.
    struct TrackPieceBlock
    {
        uint8_t sequence{};
        TileCoordsXY tile;
    };

    // The blocks of `piece` laid at `cursor`, in sequence order.
    inline std::vector<TrackPieceBlock> TrackPieceBlocks(TrackElemType piece, const TrackCursor& cursor)
    {
        const auto& sequences = TrackMetadata::GetTrackElementDescriptor(piece).sequenceData;
        std::vector<TrackPieceBlock> blocks;
        for (uint8_t i = 0; i < sequences.numSequences; i++)
        {
            const auto& block = sequences.sequences[i].clearance;
            blocks.push_back({ i, TileCoordsXY{ CoordsXY{ cursor.position } + CoordsXY{ block.x, block.y }.rotate(cursor.direction) } });
        }
        return blocks;
    }

    // The tiles `piece` covers when laid at `cursor`, in its sequence order, each once.
    inline std::vector<TileCoordsXY> TrackPieceTiles(TrackElemType piece, const TrackCursor& cursor)
    {
        std::vector<TileCoordsXY> tiles;
        for (const auto& block : TrackPieceBlocks(piece, cursor))
            if (std::find(tiles.begin(), tiles.end(), block.tile) == tiles.end())
                tiles.push_back(block.tile);
        return tiles;
    }
} // namespace OpenRCT2::Zoo
