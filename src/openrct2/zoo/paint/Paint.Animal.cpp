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
#include "../../paint/Paint.h"
#include "../../profiling/Profiling.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "../entity/FootingLane.h"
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

    bool StandsBesideFooting(const TileCoordsXY& tile)
    {
        // Where the animals' own map view stands a footing in a pen (D-2827): overhead track above the pen's clearance,
        // on a tile that keeps its support. Elsewhere every support stands, and an escapee beside one keeps its box.
        const auto* pens = CurrentPens();
        if (pens == nullptr || pens->all().empty() || !pens->findByTile(tile).has_value())
            return false;
        return EnclosureMapView().contents(tile).hasFooting;
    }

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

        const auto box = AnimalBoundBox(
            species->getSpecies(), animal.z, StandsBesideFooting(TileCoordsXY{ CoordsXY{ animal.x, animal.y } }));
        PaintAddImageAsParent(session, ImageId(image), { 0, 0, animal.z }, { box.offset, box.length });
    }
} // namespace OpenRCT2::Zoo
