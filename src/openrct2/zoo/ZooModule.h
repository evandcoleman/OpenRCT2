/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../actions/GameActionRunner.h"
#include "../sim/SimModule.h"

#include <string_view>

namespace OpenRCT2::Zoo
{
    /**
     * The zoo's park-sim module: keeps ZooState up to date. It listens to every executed
     * game action and marks enclosures dirty; the next zoo tick (and every park load)
     * recomputes them.
     */
    class ZooModule final : public Sim::ISimModule
    {
    public:
        static constexpr std::string_view kId = "zoo";

        ZooModule();

        [[nodiscard]] std::string_view id() const override
        {
            return kId;
        }
        void onTick(GameState_t& gameState) override;
        void onReset(GameState_t& gameState) override;
        void onPostLoad(GameState_t& gameState) override;

    private:
        GameActions::ExecuteListenerSubscription _actionListener;
    };
} // namespace OpenRCT2::Zoo
