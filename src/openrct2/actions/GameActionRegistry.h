/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>
#include "GameCommand.h"

#include <array>
#include <optional>
#include <string_view>

namespace OpenRCT2
{
    enum class GameCommand : int32_t;
}

namespace OpenRCT2::GameActions
{
    class GameAction;

    using GameActionFactory = GameAction* (*)();

    std::optional<GameActionFactory> getFactory(GameCommand command);
    const char* GetName(GameCommand id);
    bool IsValidId(uint32_t id);

    /**
     * Game actions a sim module adds (PLAN 1.6 M3), so the core registry never includes a
     * module's headers. Each action keeps the GameCommand id its enum slot reserves, because ids
     * travel over the network and in replays. The core's own actions are fixed at compile time.
     */
    class ModuleActionRegistry
    {
    public:
        // Throws std::logic_error for an out-of-range id, a core action's id, or a taken slot
        // (registering the same factory again, from a second Context, is a no-op).
        void add(GameCommand id, GameActionFactory factory, const char* name, std::string_view scriptName);

        template<typename T>
        void add(const char* name, std::string_view scriptName)
        {
            add(T::kType, &Construct<T>, name, scriptName);
        }

        struct Entry
        {
            GameActionFactory factory{};
            const char* name{};
            // The plugin API's name (context.executeAction / queryAction).
            std::string_view scriptName{};
        };

        [[nodiscard]] const Entry* find(GameCommand id) const;
        [[nodiscard]] std::optional<GameCommand> findByScriptName(std::string_view scriptName) const;

    private:
        template<typename T>
        static GameAction* Construct()
        {
            return new T();
        }

        std::array<Entry, static_cast<size_t>(GameCommand::count)> _entries{};
    };

    // Process-wide, like the command ids it indexes.
    ModuleActionRegistry& GetModuleActionRegistry();

} // namespace OpenRCT2::GameActions
