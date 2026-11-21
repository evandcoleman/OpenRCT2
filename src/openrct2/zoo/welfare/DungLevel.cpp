/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "DungLevel.h"

#include "../../entity/EntityList.h"
#include "../enclosure/EnclosureMapView.h"
#include "../entity/Dung.h"

#include <algorithm>
#include <map>

namespace OpenRCT2::Zoo
{
    uint8_t DungPenalty(size_t piles, size_t tiles)
    {
        if (piles == 0)
            return 0;
        if (tiles == 0)
            return kMaxDungPenalty;
        const auto penalty = static_cast<uint64_t>(kDungPenaltyScale) * piles / tiles;
        return static_cast<uint8_t>(std::min<uint64_t>(penalty, kMaxDungPenalty));
    }

    bool IsDungTick(uint32_t currentTicks, EntityId animal)
    {
        return (currentTicks + animal.ToUnderlying() * kDungStaggerTicks) % kDungIntervalTicks == 0;
    }

    std::vector<EnclosureDung> CountDungByEnclosure(const EnclosureRegistry& enclosures)
    {
        std::map<EnclosureId, uint16_t> piles;
        for (const auto* dung : EntityList<Dung>())
        {
            // A pile in the water is not there to clean: nobody who cleans stands in it (D-3590).
            const TileCoordsXY tile{ CoordsXY{ dung->x, dung->y } };
            if (const auto id = enclosures.findByTile(tile); id.has_value() && !IsOffLimitsToStaff(tile))
                piles[*id]++;
        }
        std::vector<EnclosureDung> result;
        for (const auto& [id, count] : piles)
            result.push_back({ id, count });
        return result;
    }

    size_t CountAllDung()
    {
        size_t count = 0;
        for ([[maybe_unused]] const auto* dung : EntityList<Dung>())
            count++;
        return count;
    }

    void RemoveStrayDung(GameState_t& gameState, const EnclosureRegistry& enclosures)
    {
        std::vector<Dung*> stray;
        for (auto* dung : EntityList<Dung>())
        {
            // Piles left outside every pen go with them (D-1413); so do piles the water has covered (D-3590).
            const TileCoordsXY tile{ CoordsXY{ dung->x, dung->y } };
            if (!enclosures.findByTile(tile).has_value() || IsOffLimitsToStaff(tile))
                stray.push_back(dung);
        }
        for (auto* dung : stray)
            dung->remove(gameState);
    }

    uint16_t DungIn(std::span<const EnclosureDung> counts, EnclosureId enclosure)
    {
        const auto it = std::lower_bound(
            counts.begin(), counts.end(), enclosure, [](const EnclosureDung& d, EnclosureId id) { return d.enclosure < id; });
        return it != counts.end() && it->enclosure == enclosure ? it->piles : 0;
    }
} // namespace OpenRCT2::Zoo
