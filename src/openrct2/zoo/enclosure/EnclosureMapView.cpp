/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureMapView.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../object/ObjectLimits.h"
#include "../../object/Object.h"
#include "../../object/ObjectManager.h"
#include "../../object/WallSceneryEntry.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/Wall.h"
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../../world/tile_element/TileElement.h"
#include "../../world/tile_element/TrackElement.h"
#include "../../world/tile_element/WallElement.h"

#include "../ZooState.h"
#include "../encounter/EncounterKiosk.h"
#include "../encounter/HatchPlacement.h"
#include "../object/AnimalObject.h"
#include "../welfare/Habitat.h"
#include "TrackClearance.h"
#include "../rides/Footings.h"

#include <algorithm>
#include <optional>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr int32_t kLandStep = 2 * kCoordsZStep; // one land height step in world z
    }

    uint8_t WallBarrierStrength(const WallElement& wall)
    {
        const auto* entry = wall.getEntry();
        return entry == nullptr ? 1 : entry->barrierStrength;
    }

    int32_t WalkingZ(const CoordsXY& loc)
    {
        return std::max<int32_t>(TileElementHeight(loc), TileElementWaterHeight(loc));
    }

    bool IsFlooded(const TileCoordsXY& tile)
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        return surface != nullptr && surface->getWaterHeight() > surface->getBaseZ();
    }

    namespace
    {
        bool IsTrough(const SmallSceneryElement& scenery)
        {
            return !scenery.isGhost() && LoadedSceneryHasTag(scenery.getEntryIndex(), kWaterTag);
        }
    } // namespace

    bool HasTrough(const TileCoordsXY& tile)
    {
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
            if (IsTrough(*scenery))
                return true;
        return false;
    }

    bool IsOffLimitsToStaff(const TileCoordsXY& tile)
    {
        return IsFlooded(tile) || HasTrough(tile);
    }

    int32_t TallestLoadedStandingHeight()
    {
        auto* context = GetContext();
        if (context == nullptr)
            return kDefaultStandingHeight;
        auto& objects = context->GetObjectManager();
        std::optional<int32_t> tallest;
        for (ObjectEntryIndex i = 0; i < kMaxAnimalObjects; i++)
        {
            if (const auto* animal = objects.GetLoadedObject<AnimalObject>(i))
                tallest = std::max(tallest.value_or(0), animal->getSpecies().standingHeight);
        }
        return tallest.value_or(kDefaultStandingHeight);
    }

    const EnclosureRegistry* CurrentPens()
    {
        const auto* zoo = getGameState().modules.find<ZooState>();
        return zoo == nullptr ? nullptr : &zoo->enclosures;
    }

    EnclosureMapView::EnclosureMapView(BarrierStrengthOf strengthOf, int32_t tallestStanding, const EnclosureRegistry* pens)
        : _strengthOf(std::move(strengthOf))
        , _tallestStanding(tallestStanding)
        , _pens(pens)
    {
    }

    int32_t EnclosureMapView::tallestBarrierTopZ(const TileCoordsXY& tile) const
    {
        int32_t top = 0;
        for (const auto* wall : TileElementsView<WallElement>(tile))
        {
            if (!wall->isGhost() && _strengthOf(*wall) > 0)
                top = std::max(top, wall->getClearanceZ());
        }
        return top;
    }

    bool EnclosureMapView::isValid(const TileCoordsXY& tile) const
    {
        const auto coords = tile.toCoordsXY();
        return MapIsLocationValid(coords) && !MapIsEdge(coords);
    }

    bool EnclosureMapView::isInPark(const TileCoordsXY& tile) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        return surface != nullptr && surface->getOwnership().has(OwnershipFlag::landOwned);
    }

    int32_t EnclosureMapView::surfaceZ(const TileCoordsXY& tile) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        return surface == nullptr ? 0 : surface->getBaseZ();
    }

    int32_t EnclosureMapView::edgeLowZ(const TileCoordsXY& tile, Direction direction) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        if (surface == nullptr)
            return 0;
        // The table WallPlaceAction uses: an elevated edge starts one land step up.
        const auto edgeSlope = GetWallSlopeFromEdgeSlope(surface->getSlope(), direction & 3);
        return surface->getBaseZ() + ((edgeSlope & EDGE_SLOPE_ELEVATED) ? kLandStep : 0);
    }

    int32_t EnclosureMapView::edgeTopZ(const TileCoordsXY& tile, Direction direction) const
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        if (surface == nullptr)
            return 0;
        // A sloped edge rises one more step from its start.
        const auto edgeSlope = GetWallSlopeFromEdgeSlope(surface->getSlope(), direction & 3);
        return edgeLowZ(tile, direction) + ((edgeSlope & (EDGE_SLOPE_UPWARDS | EDGE_SLOPE_DOWNWARDS)) ? kLandStep : 0);
    }

    int32_t EnclosureMapView::trackClearanceZ(const TileCoordsXY& tile) const
    {
        return PenClearanceZ(surfaceZ(tile), tallestBarrierTopZ(tile), _tallestStanding);
    }

    TileContents EnclosureMapView::contents(const TileCoordsXY& tile) const
    {
        TileContents result;
        for (const auto* element : TileElementsView(tile))
        {
            if (element->isGhost())
                continue;
            switch (element->getType())
            {
                case TileElementType::path:
                {
                    const auto z = element->getBaseZ();
                    result.lowestPathZ = result.lowestPathZ.has_value() ? std::min(*result.lowestPathZ, z) : z;
                    break;
                }
                case TileElementType::track:
                {
                    // Track that clears the fence and the animals passes overhead (D-2805). Over a pen a support stands
                    // only on a footing (D-2804) and the animals walk under the rest; elsewhere every support stands.
                    // A hanging car's underside is below the element's base (D-2906).
                    const auto* track = element->asTrack();
                    if (element->getBaseZ() - HangingDropZ(track->getRideType()) < trackClearanceZ(tile))
                        result.hasTrack = true;
                    else
                    {
                        result.onFooting = result.onFooting || IsFootingTile(*track, tile);
                        if (TrackSupportStands(*track, tile, _pens))
                        {
                            result.hasFooting = true;
                            result.footingAnchor = FootingAnchor(*track);
                        }
                    }
                    break;
                }
                case TileElementType::entrance:
                    result.hasEntrance = true;
                    break;
                case TileElementType::largeScenery:
                    result.hasLargeScenery = true;
                    break;
                case TileElementType::smallScenery:
                    result.hasTrough = result.hasTrough || IsTrough(*element->asSmallScenery());
                    break;
                case TileElementType::surface:
                {
                    const auto* surface = element->asSurface();
                    result.waterDepth = std::max(0, surface->getWaterHeight() - surface->getBaseZ());
                    break;
                }
                default:
                    break;
            }
        }
        return result;
    }

    std::vector<BarrierWall> EnclosureMapView::barriers(const TileCoordsXY& tile) const
    {
        std::vector<BarrierWall> result;
        for (const auto* wall : TileElementsView<WallElement>(tile))
        {
            if (wall->isGhost())
                continue;
            const auto strength = _strengthOf(*wall);
            if (strength == 0)
                continue;
            const auto* entry = wall->getEntry();
            const bool isDoor = entry != nullptr && entry->flags.has(WallSceneryFlag::isDoor);
            const auto barrierClass = entry != nullptr ? entry->zooBarrier : BarrierClass::fence;
            result.push_back({ wall->getDirection(), wall->getBaseZ(), wall->getClearanceZ(), strength, isDoor, barrierClass,
                               IsEncounterWallObject(wall->getEntryIndex()) });
        }
        return result;
    }
} // namespace OpenRCT2::Zoo
