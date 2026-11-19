/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../world/Location.hpp"

#include <cstdint>
#include <vector>

// Which painter an image came from. Only the ones a test needs to tell apart are named.
enum class PaintCallSource : uint8_t
{
    other,
    supports,
};

// One image a painter asked for: the tile being painted, the image, its z, and its bounding box as the painter gave
// it (unrotated, relative to the tile's origin; M18, D-2827). `offset` is the paint point the painter gave (M22): the
// world point, relative to the tile's origin, that the image's anchor is drawn at; its z equals `z`.
struct PaintCall
{
    CoordsXY tile;
    uint32_t imageIndex{};
    int32_t z{};
    PaintCallSource source{ PaintCallSource::other };
    CoordsXYZ boundOffset;
    CoordsXYZ boundLength;
    CoordsXYZ offset;
};

/**
 * Test seam (M18, D-2804): a paint session that carries a recorder logs every image its painters ask for and draws
 * nothing, so headless tests with no sprite data can check what was painted where. Sessions made by the painter
 * carry none, and painting is unchanged.
 */
class PaintCallRecorder
{
public:
    void record(
        const CoordsXY& tile, uint32_t imageIndex, int32_t z, const CoordsXYZ& boundOffset = {},
        const CoordsXYZ& boundLength = {}, const CoordsXY& offsetXY = {})
    {
        _calls.push_back({ tile, imageIndex, z, _source, boundOffset, boundLength, { offsetXY, z } });
    }

    [[nodiscard]] const std::vector<PaintCall>& calls() const
    {
        return _calls;
    }

    [[nodiscard]] PaintCallSource source() const
    {
        return _source;
    }

    void setSource(PaintCallSource source)
    {
        _source = source;
    }

private:
    std::vector<PaintCall> _calls;
    PaintCallSource _source{ PaintCallSource::other };
};

// Tags the images painted in its scope with `source`; does nothing when no recorder is attached.
class ScopedPaintCallSource
{
public:
    ScopedPaintCallSource(PaintCallRecorder* recorder, PaintCallSource source)
        : _recorder(recorder)
        , _previous(recorder == nullptr ? PaintCallSource::other : recorder->source())
    {
        if (_recorder != nullptr)
            _recorder->setSource(source);
    }

    ~ScopedPaintCallSource()
    {
        if (_recorder != nullptr)
            _recorder->setSource(_previous);
    }

    ScopedPaintCallSource(const ScopedPaintCallSource&) = delete;
    ScopedPaintCallSource& operator=(const ScopedPaintCallSource&) = delete;

private:
    PaintCallRecorder* _recorder;
    PaintCallSource _previous;
};
