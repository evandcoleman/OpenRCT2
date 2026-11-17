/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../Context.h"
#include "../Game.h"
#include "../GameState.h"
#include "../OpenRCT2.h"
#include "../core/Console.hpp"
#include "../entity/EntityRegistry.h"
#include "../scenario/Scenario.h"
#include "../zoo/MinimalPark.h"
#include "CommandLine.hpp"

#include <memory>

using namespace OpenRCT2::CommandLine;

namespace OpenRCT2
{
    // clang-format off
    static ExitCode HandleZooNewPark(CommandLineArgEnumerator* argEnumerator);

    const CommandLineCommand CommandLine::kZooCommands[]{
        DefineCommand("newpark", "<output park> <ticks>", kNoOptions, HandleZooNewPark),
        kCommandTableEnd
    };
    // clang-format on

    // Builds a blank park headless (no RCT2 data, no graphics), advances it and saves it.
    static ExitCode HandleZooNewPark(CommandLineArgEnumerator* argEnumerator)
    {
        const utf8* outputPath;
        if (!argEnumerator->TryPopString(&outputPath))
        {
            Console::Error::WriteLine("Expected an output park path");
            return ExitCode::fail;
        }

        int32_t ticks;
        if (!argEnumerator->TryPopInteger(&ticks) || ticks < 0)
        {
            Console::Error::WriteLine("Expected a non-negative number of ticks to simulate");
            return ExitCode::fail;
        }

        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;

        std::unique_ptr<IContext> context(CreateContext());
        if (!context->Initialise())
        {
            Console::Error::WriteLine("Context initialization failed.");
            return ExitCode::fail;
        }

        auto& gameState = getGameState();
        auto result = Zoo::CreateMinimalPark(*context, gameState, {});
        if (!result.success)
        {
            Console::Error::WriteLine("Failed to create park: %s", result.error.c_str());
            return ExitCode::fail;
        }
        Console::WriteLine("Created %dx%d park with %zu path tiles", gameState.mapSize.x, gameState.mapSize.y, result.pathTiles.size());

        for (int32_t i = 0; i < ticks; i++)
        {
            gameStateUpdateLogic();
        }
        Console::WriteLine(
            "Ran %d ticks (currentTicks=%u), entity checksum %s", ticks, gameState.currentTicks,
            gameState.entities.getAllEntitiesChecksum().toString().c_str());

        if (!ScenarioSave(gameState, outputPath, {}))
        {
            Console::Error::WriteLine("Failed to save park to %s", outputPath);
            return ExitCode::fail;
        }
        Console::WriteLine("Saved %s", outputPath);
        return ExitCode::ok;
    }
} // namespace OpenRCT2
