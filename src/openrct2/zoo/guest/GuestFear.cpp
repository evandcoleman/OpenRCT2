/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GuestFear.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../util/Util.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../entity/Animal.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool HasThought(const Guest& guest, PeepThoughtType type)
        {
            return std::any_of(
                std::begin(guest.thoughts), std::end(guest.thoughts), [type](const PeepThought& t) { return t.type == type; });
        }

        uint8_t Lower(uint8_t value, uint8_t amount)
        {
            return value > amount ? static_cast<uint8_t>(value - amount) : 0;
        }

        void Frighten(Guest& guest, ZooState& zoo)
        {
            guest.insertNewThought(PeepThoughtType::scaredByAnimal);
            guest.happiness = Lower(guest.happiness, kFearHappinessPenalty);
            guest.happinessTarget = Lower(guest.happinessTarget, kFearHappinessPenalty);
            zoo.guestsScared = AddClamp<uint32_t>(zoo.guestsScared, 1);
        }
    } // namespace

    void ScareGuestsNearEscapedAnimals(GameState_t& gameState)
    {
        ZooState* zoo = nullptr;
        for (const auto* animal : EntityList<Animal>())
        {
            // Sedated and led animals frighten nobody (D-2112).
            if (animal->isHoused() || animal->isInCare() || (gameState.currentTicks & kFearPeriodMask) != (animal->id.ToUnderlying() & kFearPeriodMask))
                continue;
            if (zoo == nullptr)
                zoo = &GetZooState(gameState);
            const TileCoordsXY centre{ CoordsXY{ animal->x, animal->y } };
            for (int32_t dy = -kFearRadiusTiles; dy <= kFearRadiusTiles; dy++)
            {
                for (int32_t dx = -kFearRadiusTiles; dx <= kFearRadiusTiles; dx++)
                {
                    const auto tile = (centre + TileCoordsXY{ dx, dy }).toCoordsXY();
                    if (!MapIsLocationValid(tile))
                        continue;
                    for (auto* guest : EntityTileList<Guest>(tile))
                    {
                        if (guest->outsideOfPark || HasThought(*guest, PeepThoughtType::scaredByAnimal))
                            continue;
                        Frighten(*guest, *zoo);
                    }
                }
            }
        }
    }
} // namespace OpenRCT2::Zoo
