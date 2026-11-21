/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <openrct2/entity/EntityBase.h>
#include <openrct2/world/Location.hpp>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/welfare/Habitat.h>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    // D-3590 (game-presentation rules: absolute facts, per-tick traces). Where an entity stands against the water, read
    // from the map under it every tick, never from the entity's own idea of where it is.

    // What a walker may stand on: `dry` nothing flooded (keepers, vets, species with no swim gait), `shallow` flooded
    // tiles under kDeepWaterDepthZ (a wader), `any` (a swimmer).
    enum class Footing
    {
        dry,
        shallow,
        any,
    };

    struct WaterSample
    {
        uint32_t tick{};
        CoordsXYZ position;
        int32_t depth{}; // world z of water above the surface under the entity; 0 on dry ground
        bool visible{};
    };

    using WaterTrace = std::vector<WaterSample>;

    inline int32_t WaterDepthAt(const CoordsXY& position)
    {
        return Zoo::EnclosureMapView{}.contents(TileCoordsXY{ position }).waterDepth;
    }

    inline WaterSample WaterSampleOf(uint32_t tick, const EntityBase& entity)
    {
        const auto location = entity.getLocation();
        const bool visible = location.x != kLocationNull;
        return { tick, location, visible ? WaterDepthAt(CoordsXY{ location }) : 0, visible };
    }

    inline bool FootingRefuses(Footing footing, int32_t depth)
    {
        switch (footing)
        {
            case Footing::dry:
                return depth > 0;
            case Footing::shallow:
                return depth >= Zoo::kDeepWaterDepthZ;
            case Footing::any:
                return false;
        }
        return false;
    }

    // The trace from the first tick the entity stands where its footing allows: a park saved with an animal in a pond, or
    // a player dropping one there, starts it in water, and what the rules ask is that it never goes in again.
    inline WaterTrace FromFirstAllowedTile(const WaterTrace& trace, Footing footing)
    {
        const auto first = std::find_if(trace.begin(), trace.end(), [footing](const WaterSample& s) {
            return s.visible && !FootingRefuses(footing, s.depth);
        });
        return WaterTrace(first, trace.end());
    }

    // Every tick the entity stands on a tile its footing may not.
    inline std::vector<std::string> WaterViolations(const WaterTrace& trace, Footing footing)
    {
        std::vector<std::string> violations;
        for (const auto& s : trace)
        {
            if (s.visible && FootingRefuses(footing, s.depth))
            {
                violations.push_back(
                    "on water " + std::to_string(s.depth) + " deep at tile " + std::to_string(s.position.x / 32) + ","
                    + std::to_string(s.position.y / 32) + " at tick " + std::to_string(s.tick));
            }
        }
        return violations;
    }
} // namespace OpenRCT2::ZooTest
