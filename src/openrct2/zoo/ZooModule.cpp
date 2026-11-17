/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooModule.h"

#include "../GameState.h"
#include "ZooState.h"
#include "enclosure/EnclosureMapView.h"

#include <vector>

namespace OpenRCT2::Zoo
{
    ZooModule::ZooModule()
        : _actionListener([](GameState_t& gameState, const GameActions::GameAction&, const GameActions::Result&) {
            GetZooState(gameState).enclosuresDirty = true;
        })
    {
    }

    namespace
    {
        // Until animals exist (M1 step 7), each enclosure is anchored at its first tile,
        // standing in for "its first tile still holding an animal" (D-104).
        std::vector<Occupant> CollectOccupants(const EnclosureRegistry& enclosures)
        {
            std::vector<Occupant> occupants;
            for (const auto& enclosure : enclosures.all())
            {
                if (!enclosure.tiles.empty())
                    occupants.push_back({ enclosure.id, enclosure.tiles.front() });
            }
            return occupants;
        }

        void RecomputeEnclosures(GameState_t& gameState)
        {
            auto& zoo = GetZooState(gameState);
            zoo.enclosuresDirty = false;
            if (zoo.enclosures.all().empty())
                return;
            const auto occupants = CollectOccupants(zoo.enclosures);
            zoo.enclosures.recompute(EnclosureMapView{}, occupants);
        }
    } // namespace

    void ZooModule::onTick(GameState_t& gameState)
    {
        if (GetZooState(gameState).enclosuresDirty)
            RecomputeEnclosures(gameState);
    }

    void ZooModule::onReset(GameState_t&)
    {
    }

    void ZooModule::onPostLoad(GameState_t& gameState)
    {
        RecomputeEnclosures(gameState);
    }
} // namespace OpenRCT2::Zoo
