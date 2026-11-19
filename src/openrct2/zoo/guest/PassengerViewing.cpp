/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "PassengerViewing.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../ride/Vehicle.h"
#include "../ZooState.h"
#include "EnclosureAttractionProvider.h"

#include <optional>

namespace OpenRCT2::Zoo
{
    namespace
    {
        std::optional<EnclosureId> PenInView(const EnclosureRegistry& pens, const TileCoordsXY& from)
        {
            for (int32_t dy = -1; dy <= 1; dy++)
                for (int32_t dx = -1; dx <= 1; dx++)
                    if (auto pen = pens.findByTile({ from.x + dx, from.y + dy }))
                        return pen;
            return std::nullopt;
        }
    } // namespace

    void UpdatePassengerViewing(GameState_t& gameState, EnclosureAttractionProvider& attractions)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr || zoo->enclosures.all().empty())
            return;
        for (const auto* vehicle : EntityList<Vehicle>())
        {
            if (vehicle->num_peeps == 0 || vehicle->x == kLocationNull)
                continue;
            const auto pen = PenInView(zoo->enclosures, TileCoordsXY{ CoordsXY{ vehicle->x, vehicle->y } });
            if (!pen.has_value())
                continue;
            for (uint8_t seat = 0; seat < vehicle->num_peeps; seat++)
            {
                if (auto* guest = gameState.entities.getEntity<Guest>(vehicle->peep[seat]))
                    attractions.viewFromRide(gameState, *pen, *guest);
            }
        }
    }
} // namespace OpenRCT2::Zoo
