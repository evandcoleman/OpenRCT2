/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M18 (D-2804): where track supports are actually painted, read from the paint calls the tile painter makes (through
// PaintCallRecorder), not from the footing predicate. Headless: the recorder draws nothing and needs no sprites.

#include <openrct2/paint/Paint.h>
#include <openrct2/paint/PaintCallRecorder.h>
#include <openrct2/paint/tile_element/Paint.TileElement.h>
#include <openrct2/world/Location.hpp>

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <utility>

namespace OpenRCT2::ZooTest
{
    // Tile (x, y) to the lowest z of a support image painted on it; tiles with no support image are absent.
    using SupportBases = std::map<std::pair<int32_t, int32_t>, int32_t>;

    // Paints every tile of the inclusive rectangle [from, to] in rotation 0 and returns where supports were painted.
    inline SupportBases CaptureSupportBases(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        for (int32_t y = from.y; y <= to.y; y++)
            for (int32_t x = from.x; x <= to.x; x++)
                TileElementPaintSetup(*session, TileCoordsXY{ x, y }.toCoordsXY());

        SupportBases bases;
        for (const auto& call : recorder.calls())
        {
            if (call.source != PaintCallSource::supports)
                continue;
            const std::pair<int32_t, int32_t> tile{ call.tile.x / kCoordsXYStep, call.tile.y / kCoordsXYStep };
            const auto it = bases.find(tile);
            bases[tile] = it == bases.end() ? call.z : std::min(it->second, call.z);
        }
        return bases;
    }

    // Where a support stands on a tile, from its paint geometry (D-2827): the centre of the support images' bounding
    // boxes in world coordinates, and their half-extent on the ground (the larger of x and y).
    struct SupportAnchor
    {
        CoordsXY position;
        int32_t halfExtent{};
    };
    using SupportAnchors = std::map<std::pair<int32_t, int32_t>, SupportAnchor>;

    // Paints every tile of the inclusive rectangle [from, to] in rotation 0 and returns each painted support's anchor.
    inline SupportAnchors CaptureSupportAnchors(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        auto session = std::make_unique<PaintSession>();
        session->rt.y = -100000;
        session->rt.height = 200000;
        session->rt.width = 200000;
        session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
        PaintCallRecorder recorder;
        session->Recorder = &recorder;
        for (int32_t y = from.y; y <= to.y; y++)
            for (int32_t x = from.x; x <= to.x; x++)
                TileElementPaintSetup(*session, TileCoordsXY{ x, y }.toCoordsXY());

        // The union of the support images' boxes per tile, in world coordinates (rotation 0 is unrotated).
        struct Box
        {
            int32_t x0, y0, x1, y1;
        };
        std::map<std::pair<int32_t, int32_t>, Box> boxes;
        for (const auto& call : recorder.calls())
        {
            if (call.source != PaintCallSource::supports)
                continue;
            const std::pair<int32_t, int32_t> tile{ call.tile.x / kCoordsXYStep, call.tile.y / kCoordsXYStep };
            const Box box{ call.tile.x + call.boundOffset.x, call.tile.y + call.boundOffset.y,
                           call.tile.x + call.boundOffset.x + call.boundLength.x,
                           call.tile.y + call.boundOffset.y + call.boundLength.y };
            const auto it = boxes.find(tile);
            boxes[tile] = it == boxes.end()
                ? box
                : Box{ std::min(it->second.x0, box.x0), std::min(it->second.y0, box.y0), std::max(it->second.x1, box.x1),
                       std::max(it->second.y1, box.y1) };
        }
        SupportAnchors anchors;
        for (const auto& [tile, box] : boxes)
            anchors[tile] = { { (box.x0 + box.x1) / 2, (box.y0 + box.y1) / 2 },
                              (std::max(box.x1 - box.x0, box.y1 - box.y0) + 1) / 2 };
        return anchors;
    }
} // namespace OpenRCT2::ZooTest
