/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "WaterSupply.h"

#include "../welfare/Habitat.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        template<typename TList>
        auto FindTrough(TList& levels, const TileCoordsXY& tile, int32_t baseZ)
        {
            const TroughLevel key{ tile, baseZ, 0 };
            auto it = std::lower_bound(levels.begin(), levels.end(), key, TroughBefore);
            return it != levels.end() && it->key() == key.key() ? &*it : nullptr;
        }
    } // namespace

    uint16_t TroughLevelAt(std::span<const TroughLevel> levels, const TileCoordsXY& tile, int32_t baseZ)
    {
        const auto* trough = FindTrough(levels, tile, baseZ);
        return trough == nullptr ? kTroughCapacityDrinks : trough->level;
    }

    std::vector<TroughLevel> ReconcileTroughLevels(std::span<const TroughLevel> levels, std::span<const TroughLevel> present)
    {
        std::vector<TroughLevel> result;
        result.reserve(present.size());
        for (const auto& trough : present)
            result.push_back({ trough.tile, trough.baseZ, TroughLevelAt(levels, trough.tile, trough.baseZ) });
        std::sort(result.begin(), result.end(), TroughBefore);
        result.erase(
            std::unique(
                result.begin(), result.end(), [](const TroughLevel& a, const TroughLevel& b) { return a.key() == b.key(); }),
            result.end());
        return result;
    }

    TroughLevel* TroughWater::find(const TileCoordsXY& tile, int32_t baseZ)
    {
        return FindTrough(_levels, tile, baseZ);
    }

    bool TroughWater::drink(const DrinkPoint& point)
    {
        if (!point.isTrough)
            return true;
        auto* trough = find(point.source, point.baseZ);
        if (trough == nullptr)
            return true; // not tracked yet (placed this tick): a new trough is full
        if (trough->level == 0)
            return false;
        trough->level--;
        _wetnessChanged = _wetnessChanged || trough->level == 0;
        return true;
    }

    bool TroughWater::refill(const TileCoordsXY& tile, int32_t baseZ)
    {
        auto* trough = find(tile, baseZ);
        if (trough == nullptr)
            return false;
        _wetnessChanged = _wetnessChanged || trough->level == 0;
        trough->level = kTroughCapacityDrinks;
        return true;
    }

    uint16_t TroughWater::level(const TileCoordsXY& tile, int32_t baseZ) const
    {
        return TroughLevelAt(_levels, tile, baseZ);
    }
} // namespace OpenRCT2::Zoo
