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

        const auto& tuning = species->getSpecies();
        const CoordsXYZ boundOffset{ -kTileHalfExtent * tuning.footprintX, -kTileHalfExtent * tuning.footprintY, animal.z };
        const CoordsXYZ boundLength{ 2 * kTileHalfExtent * tuning.footprintX, 2 * kTileHalfExtent * tuning.footprintY,
                                     kBoundingHeight };
        PaintAddImageAsParent(session, ImageId(image), { 0, 0, animal.z }, { boundOffset, boundLength });
    }
} // namespace OpenRCT2::Zoo
