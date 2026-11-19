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
#include "../../object/ObjectManager.h"
#include "../../GameState.h"
#include "../../paint/Paint.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/TrackElement.h"
#include "../ZooState.h"
#include "../entity/FootingLane.h"
#include "../rides/Footings.h"
#include "../../profiling/Profiling.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr ZoomLevel kMaxAnimalZoom{ 2 };
        // Half-extent of the bounding box per footprint tile, in world units.
        constexpr int32_t kTileHalfExtent = 12;
        constexpr int32_t kBoundingHeight = 16;
    } // namespace

    AnimalBox AnimalBoundBox(const AnimalSpecies& species, int32_t z, bool besideSupport)
    {
        if (besideSupport)
        {
            // The largest square that fits inside the clearance circle: 2h^2 < clearance^2.
            const auto clearance = FootingClearance(species.standingHeight);
            int32_t half = 1;
            while (2 * (half + 1) * (half + 1) < clearance * clearance)
                half++;
            return { { -half, -half, z }, { 2 * half, 2 * half, kBoundingHeight } };
        }
        const CoordsXYZ offset{ -kTileHalfExtent * species.footprintX, -kTileHalfExtent * species.footprintY, z };
        const CoordsXYZ length{ 2 * kTileHalfExtent * species.footprintX, 2 * kTileHalfExtent * species.footprintY,
                                kBoundingHeight };
        return { offset, length };
    }

    namespace
    {
        // Whether a track support stands on the animal's tile (D-2804, D-2827). Reads only, as support paint does.
        bool BesideSupport(const Animal& animal)
        {
            const auto* zoo = getGameState().modules.find<ZooState>();
            if (zoo == nullptr || zoo->enclosures.all().empty())
                return false;
            const TileCoordsXY tile{ CoordsXY{ animal.x, animal.y } };
            for (const auto* track : TileElementsView<TrackElement>(tile))
            {
                if (!track->isGhost() && TrackSupportStands(*track, tile, &zoo->enclosures))
                    return true;
            }
            return false;
        }
    } // namespace

    void PaintAnimal(PaintSession& session, const Animal& animal, int32_t imageDirection)
    {
        PROFILED_FUNCTION();

        if (session.rt.zoom_level > kMaxAnimalZoom)
            return;

        const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        if (species == nullptr)
            return;
        const auto image = animal.getImage(*species, imageDirection);
        if (image == kImageIndexUndefined)
            return;

        const auto box = AnimalBoundBox(species->getSpecies(), animal.z, BesideSupport(animal));
        PaintAddImageAsParent(session, ImageId(image), { 0, 0, animal.z }, { box.offset, box.length });
    }
} // namespace OpenRCT2::Zoo
