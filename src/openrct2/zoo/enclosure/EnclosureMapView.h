/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "IEnclosureMapView.h"

#include <functional>

namespace OpenRCT2
{
    struct WallElement;
}

namespace OpenRCT2::Zoo
{
    // Decides whether a wall keeps animals in. M1: any wall that is not a door.
    using BarrierPredicate = std::function<bool(const WallElement&)>;

    bool IsNonDoorWall(const WallElement& wall);

    /**
     * IEnclosureMapView over the live tile elements of the current map. Ghost
     * (preview) elements are ignored. Land counts as in the park when it is owned.
     */
    class EnclosureMapView final : public IEnclosureMapView
    {
    public:
        explicit EnclosureMapView(BarrierPredicate isBarrier = IsNonDoorWall);

        [[nodiscard]] bool isValid(const TileCoordsXY& tile) const override;
        [[nodiscard]] bool isInPark(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t surfaceZ(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override;
        [[nodiscard]] TileContents contents(const TileCoordsXY& tile) const override;
        [[nodiscard]] std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const override;

    private:
        BarrierPredicate _isBarrier;
    };
} // namespace OpenRCT2::Zoo
