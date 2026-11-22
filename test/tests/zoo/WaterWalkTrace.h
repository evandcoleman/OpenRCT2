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
#include <openrct2/world/TileElementsView.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/welfare/Habitat.h>
#include <optional>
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
        bool onTrough{}; // D-3595: a water trough (full-tile scenery) stands on the tile under the entity
    };

    using WaterTrace = std::vector<WaterSample>;

    inline int32_t WaterDepthAt(const CoordsXY& position)
    {
        return Zoo::EnclosureMapView{}.contents(TileCoordsXY{ position }).waterDepth;
    }

    // A water trough stands on the tile, read from the tile's own scenery elements, not from the zoo's trough registry.
    inline bool TroughAt(const CoordsXY& position)
    {
        for (const auto* scenery : TileElementsView<SmallSceneryElement>(TileCoordsXY{ position }))
            if (!scenery->isGhost() && Zoo::LoadedSceneryHasTag(scenery->getEntryIndex(), Zoo::kWaterTag))
                return true;
        return false;
    }

    inline WaterSample WaterSampleOf(uint32_t tick, const EntityBase& entity)
    {
        const auto location = entity.getLocation();
        const bool visible = location.x != kLocationNull;
        return { tick, location, visible ? WaterDepthAt(CoordsXY{ location }) : 0, visible,
                 visible && TroughAt(CoordsXY{ location }) };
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

    // D-3610 (no teleports): visible, then hidden, then visible again within about a second (40 ticks) is a flicker by
    // definition. A gap longer than that is a real absence (held, led off the map); hidden to the end of the trace is
    // leaving, not a flicker.
    constexpr uint32_t kFlickerWindowTicks = 40;

    inline std::vector<std::string> FlickerViolations(const WaterTrace& trace)
    {
        std::vector<std::string> violations;
        std::optional<size_t> lastSeen;
        for (size_t i = 0; i < trace.size(); i++)
        {
            if (!trace[i].visible)
                continue;
            if (lastSeen.has_value() && i > *lastSeen + 1
                && trace[i].tick - trace[*lastSeen].tick <= kFlickerWindowTicks + 1)
            {
                violations.push_back(
                    "hidden from tick " + std::to_string(trace[*lastSeen + 1].tick) + " to " + std::to_string(trace[i].tick)
                    + " at tile " + std::to_string(trace[i].position.x / 32) + "," + std::to_string(trace[i].position.y / 32));
            }
            lastSeen = i;
        }
        return violations;
    }

    // D-3595: troughs block animals and keepers. Every tick the entity stands on a trough's tile. A drink spot, a refill
    // spot and every route lie beside it.
    inline std::vector<std::string> TroughViolations(const WaterTrace& trace)
    {
        std::vector<std::string> violations;
        for (const auto& s : trace)
        {
            if (s.visible && s.onTrough)
            {
                violations.push_back(
                    "on a trough at tile " + std::to_string(s.position.x / 32) + "," + std::to_string(s.position.y / 32)
                    + " at tick " + std::to_string(s.tick));
            }
        }
        return violations;
    }

    // The trace from the first tick the entity is off every trough tile: a trough placed under an animal starts it on one,
    // and what the rule asks is that it steps off and never steps on again.
    inline WaterTrace FromFirstOffTrough(const WaterTrace& trace)
    {
        const auto first = std::find_if(trace.begin(), trace.end(), [](const WaterSample& s) {
            return s.visible && !s.onTrough;
        });
        return WaterTrace(first, trace.end());
    }
} // namespace OpenRCT2::ZooTest
