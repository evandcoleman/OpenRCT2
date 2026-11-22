/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Paint.Animal.h"

#include "../../Context.h"
#include "../../drawing/FilterPaletteIds.h"
#include "../../object/ObjectManager.h"
#include "../../paint/Paint.h"
#include "../../profiling/Profiling.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "../entity/FootingLane.h"
#include "../object/AnimalObject.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr ZoomLevel kMaxAnimalZoom{ 2 };
        // Half-extent of the bounding box per footprint tile, in world units.
        constexpr int32_t kTileHalfExtent = 12;
        // The least a sort box is high. A tall species' box reaches its sprite's top (D-3623).
        constexpr int32_t kMinBoundingHeight = 16;
        constexpr int32_t kShadowBoundingHeight = 1; // a shadow is flat
        constexpr int32_t kWallClear = 3;            // tile-local units a box keeps from a walled edge
    } // namespace

    // The sort treats a struct whose base is above this box's top as above the animal, and draws it over the animal. A box
    // as high as the species stands keeps a fence, a guest on higher ground or a lift behind a giraffe from clipping its
    // head (D-3623); species that stand lower than the minimum keep the minimum box.
    static int32_t SortBoxHeight(const AnimalSpecies& species)
    {
        return std::max(kMinBoundingHeight, species.standingHeight);
    }

    AnimalBox AnimalBoundBox(const AnimalSpecies& species, int32_t z, bool besideSupport)
    {
        if (besideSupport)
        {
            // The largest square that fits inside the clearance circle: 2h^2 < clearance^2.
            const auto clearance = FootingClearance(species.standingHeight);
            int32_t half = 1;
            while (2 * (half + 1) * (half + 1) < clearance * clearance)
                half++;
            return { { -half, -half, z }, { 2 * half, 2 * half, SortBoxHeight(species) } };
        }
        const CoordsXYZ offset{ -kTileHalfExtent * species.footprintX, -kTileHalfExtent * species.footprintY, z };
        const CoordsXYZ length{ 2 * kTileHalfExtent * species.footprintX, 2 * kTileHalfExtent * species.footprintY,
                                SortBoxHeight(species) };
        return { offset, length };
    }

    AnimalBox ClearOfWalls(const AnimalBox& box, const CoordsXY& position, const std::array<bool, 4>& walled)
    {
        // Paint.Wall.cpp gives a flat wall a 1-unit box 1 unit in from its edge on its own tile (30 on the neighbour's
        // side of the same edge), so a box that stops 3 units short of a walled edge is clear of either. The paint code
        // rotates a box's offset into the view, so the shrunk box stays a square centred on the animal.
        const auto tile = position.toTileStart();
        const std::array<int32_t, 4> toEdge = { position.x - tile.x, tile.y + kCoordsXYStep - position.y,
                                                tile.x + kCoordsXYStep - position.x, position.y - tile.y };
        auto half = std::max(-box.offset.x, -box.offset.y);
        bool reaches = false;
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
        {
            if (walled[d] && toEdge[d] - kWallClear < half)
            {
                half = toEdge[d] - kWallClear;
                reaches = true;
            }
        }
        if (!reaches)
            return box;
        half = std::max(half, 1);
        return { { -half, -half, box.offset.z }, { 2 * half, 2 * half, box.length.z } };
    }

    // Which edges of `tile` hold a barrier, from either side, by direction.
    static std::array<bool, 4> WalledEdges(const TileCoordsXY& tile)
    {
        const EnclosureMapView view;
        std::array<bool, 4> walled{};
        for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            walled[d] = IsEdgeBlocked(view, tile, d);
        return walled;
    }

    bool StandsBesideFooting(const TileCoordsXY& tile)
    {
        // Where the animals' own map view stands a footing in a pen (D-2827): overhead track above the pen's clearance,
        // on a tile that keeps its support. Elsewhere every support stands, and an escapee beside one keeps its box.
        const auto* pens = CurrentPens();
        if (pens == nullptr || pens->all().empty() || !pens->findByTile(tile).has_value())
            return false;
        return EnclosureMapView().contents(tile).hasFooting;
    }

    std::optional<CoordsXYZ> FlierShadowPosition(const Animal& animal, int32_t groundZ)
    {
        if (animal.state != AnimalState::flying || animal.z <= groundZ)
            return std::nullopt;
        return CoordsXYZ{ animal.x, animal.y, groundZ };
    }

    std::optional<CoordsXYZ> FlierShadowPosition(const Animal& animal)
    {
        return FlierShadowPosition(animal, WalkingZ(CoordsXY{ animal.x, animal.y }));
    }

    static void PaintFlierShadow(PaintSession& session, const AnimalObject& species, const Animal& animal)
    {
        const auto shadowImage = species.getShadowImage();
        if (shadowImage == kImageIndexUndefined)
            return;
        const auto shadow = FlierShadowPosition(animal);
        if (!shadow.has_value())
            return;
        // A flat box on the ground, so the shadow sorts with the floor and under the net, not with the bird above it.
        auto box = AnimalBoundBox(species.getSpecies(), shadow->z, false);
        box.length.z = kShadowBoundingHeight;
        PaintAddImageAsParent(
            session, ImageId(shadowImage).WithTransparency(Drawing::FilterPaletteID::paletteDarken2), { 0, 0, shadow->z },
            { box.offset, box.length });
    }

    void PaintAnimal(PaintSession& session, const Animal& animal, int32_t imageDirection)
    {
        PROFILED_FUNCTION();

        if (session.rt.zoom_level > kMaxAnimalZoom)
            return;
        // Picked up: in the player's hand, drawn at the cursor by the window that holds it (D-3480).
        if (animal.isHeld())
            return;

        const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        if (species == nullptr)
            return;
        const auto image = animal.getImage(*species, imageDirection);
        if (image == kImageIndexUndefined)
            return;

        const auto position = CoordsXY{ animal.x, animal.y };
        const auto tile = TileCoordsXY{ position };
        const auto box = ClearOfWalls(
            AnimalBoundBox(species->getSpecies(), animal.z, StandsBesideFooting(tile)), position, WalledEdges(tile));
        PaintAddImageAsParent(session, ImageId(image), { 0, 0, animal.z }, { box.offset, box.length });
        PaintFlierShadow(session, *species, animal);
    }
} // namespace OpenRCT2::Zoo
