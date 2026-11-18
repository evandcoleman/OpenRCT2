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
    // How strongly a wall keeps animals in; 0 means not at all (D-1406).
    using BarrierStrengthOf = std::function<uint8_t(const WallElement&)>;

    // The wall object's barrierStrength. A wall whose object is missing counts as 1 (M1: any non-door wall).
    uint8_t WallBarrierStrength(const WallElement& wall);

    // The height animals and keepers walk at: the land, or the water's surface on a flooded tile, so they wade
    // across a pond rather than drop to its bed (M17: ponds are dug in, their surface level with the land around).
    int32_t WalkingZ(const CoordsXY& loc);

    /**
     * IEnclosureMapView over the live tile elements of the current map. Ghost
     * (preview) elements are ignored. Land counts as in the park when it is owned.
     */
    class EnclosureMapView final : public IEnclosureMapView
    {
    public:
        explicit EnclosureMapView(BarrierStrengthOf strengthOf = WallBarrierStrength);

        [[nodiscard]] bool isValid(const TileCoordsXY& tile) const override;
        [[nodiscard]] bool isInPark(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t surfaceZ(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override;
        [[nodiscard]] TileContents contents(const TileCoordsXY& tile) const override;
        [[nodiscard]] std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const override;

    private:
        BarrierStrengthOf _strengthOf;
    };
} // namespace OpenRCT2::Zoo
