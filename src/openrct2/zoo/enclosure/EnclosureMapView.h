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

    class EnclosureRegistry;

    // The tallest standing height among the loaded species; the default when none is loaded (D-2805).
    int32_t TallestLoadedStandingHeight();
    // The current park's enclosures; null in a park with no zoo state.
    const EnclosureRegistry* CurrentPens();

    // The height animals and keepers walk at: the land, or the water's surface on a flooded tile, so they wade
    // across a pond rather than drop to its bed (M17: ponds are dug in, their surface level with the land around).
    int32_t WalkingZ(const CoordsXY& loc);

    // Water stands above the tile's surface (D-3590). Keepers and vets never stand on such a tile; a species with no swim
    // gait never walks onto one.
    bool IsFlooded(const TileCoordsXY& tile);

    // A water trough stands on the tile (D-3595): small scenery tagged "water", which fills the tile.
    bool HasTrough(const TileCoordsXY& tile);

    // Where a keeper or vet never stands (D-3590, D-3595): a flooded tile or a trough. A pile there is not theirs to clean.
    bool IsOffLimitsToStaff(const TileCoordsXY& tile);

    /**
     * IEnclosureMapView over the live tile elements of the current map. Ghost
     * (preview) elements are ignored. Land counts as in the park when it is owned.
     */
    class EnclosureMapView final : public IEnclosureMapView
    {
    public:
        // `tallestStanding` is the standing height ride track must clear (D-2805): by default, the tallest loaded species'.
        // `pens` decides where overhead track keeps every support (D-2804): by default, the current park's enclosures.
        explicit EnclosureMapView(
            BarrierStrengthOf strengthOf = WallBarrierStrength, int32_t tallestStanding = TallestLoadedStandingHeight(),
            const EnclosureRegistry* pens = CurrentPens());

        [[nodiscard]] bool isValid(const TileCoordsXY& tile) const override;
        [[nodiscard]] bool isInPark(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t surfaceZ(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t edgeLowZ(const TileCoordsXY& tile, Direction direction) const override;
        [[nodiscard]] int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override;
        [[nodiscard]] TileContents contents(const TileCoordsXY& tile) const override;
        [[nodiscard]] int32_t trackClearanceZ(const TileCoordsXY& tile) const override;
        [[nodiscard]] std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const override;

    private:
        [[nodiscard]] int32_t tallestBarrierTopZ(const TileCoordsXY& tile) const;

        BarrierStrengthOf _strengthOf;
        int32_t _tallestStanding;
        const EnclosureRegistry* _pens;
    };
} // namespace OpenRCT2::Zoo
