/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "HatchPlacement.h"

#include "../../Context.h"
#include "../../localisation/StringIds.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/IEnclosureMapView.h"
#include "EncounterKiosk.h"

#include <cstdlib>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The strength of a hatch (D-3324): the gate's, so it holds what a gate holds.
        constexpr uint8_t kHatchStrength = 3;

        // The view with the hatch standing as a net panel on its edge.
        class WithHatchAsNet final : public IEnclosureMapView
        {
        public:
            WithHatchAsNet(const IEnclosureMapView& inner, const HatchAttempt& hatch)
                : _inner(inner)
                , _hatch(hatch)
            {
            }

            bool isValid(const TileCoordsXY& tile) const override
            {
                return _inner.isValid(tile);
            }
            bool isInPark(const TileCoordsXY& tile) const override
            {
                return _inner.isInPark(tile);
            }
            int32_t surfaceZ(const TileCoordsXY& tile) const override
            {
                return _inner.surfaceZ(tile);
            }
            int32_t edgeLowZ(const TileCoordsXY& tile, Direction direction) const override
            {
                return _inner.edgeLowZ(tile, direction);
            }
            int32_t edgeTopZ(const TileCoordsXY& tile, Direction direction) const override
            {
                return _inner.edgeTopZ(tile, direction);
            }
            int32_t trackClearanceZ(const TileCoordsXY& tile) const override
            {
                return _inner.trackClearanceZ(tile);
            }
            TileContents contents(const TileCoordsXY& tile) const override
            {
                return _inner.contents(tile);
            }
            std::vector<BarrierWall> barriers(const TileCoordsXY& tile) const override
            {
                auto walls = _inner.barriers(tile);
                if (tile == _hatch.tile)
                {
                    BarrierWall hatch;
                    hatch.edge = _hatch.edge;
                    hatch.baseZ = _hatch.baseZ;
                    hatch.clearanceZ = _hatch.topZ;
                    hatch.strength = kHatchStrength;
                    hatch.barrierClass = BarrierClass::net;
                    walls.push_back(hatch);
                }
                return walls;
            }

        private:
            const IEnclosureMapView& _inner;
            HatchAttempt _hatch;
        };

        bool HasPathAtBase(const IEnclosureMapView& view, const TileCoordsXY& tile, int32_t baseZ)
        {
            if (!view.isValid(tile))
                return false;
            const auto pathZ = view.contents(tile).lowestPathZ;
            return pathZ.has_value() && std::abs(*pathZ - baseZ) <= kGateMaxStep;
        }

        bool HasAnyPath(const IEnclosureMapView& view, const TileCoordsXY& tile)
        {
            return view.isValid(tile) && view.contents(tile).lowestPathZ.has_value();
        }

        bool IsOnAnAviary(const IEnclosureMapView& view, const TileCoordsXY& tile, const TileCoordsXY& across, const HatchAttempt& hatch)
        {
            const WithHatchAsNet withHatch{ view, hatch };
            for (const auto& side : { tile, across })
            {
                if (!view.isValid(side) || ProvablyOpen(withHatch, side))
                    continue;
                const auto region = DetectRegion(withHatch, side);
                if (region.enclosed && region.kind == ExhibitKind::aviary)
                    return true;
            }
            return false;
        }
    } // namespace

    bool IsEncounterWallObject(ObjectEntryIndex entry)
    {
        auto* context = GetContext();
        if (context == nullptr)
            return false;
        const auto* object = context->GetObjectManager().GetLoadedObject(ObjectType::walls, entry);
        return object != nullptr && object->HasTag(kEncounterTag);
    }

    StringId RefuseHatchPlacement(const IEnclosureMapView& view, const HatchAttempt& attempt)
    {
        const auto across = attempt.tile + TileDirectionDelta[attempt.edge];
        const bool pathHere = HasPathAtBase(view, attempt.tile, attempt.baseZ) && !HasAnyPath(view, across);
        const bool pathAcross = HasPathAtBase(view, across, attempt.baseZ) && !HasAnyPath(view, attempt.tile);
        if (!pathHere && !pathAcross)
            return STR_ZOO_HATCH_NEEDS_PATH;
        return IsOnAnAviary(view, attempt.tile, across, attempt) ? STR_ZOO_HATCH_ON_AVIARY : kStringIdNone;
    }
} // namespace OpenRCT2::Zoo
