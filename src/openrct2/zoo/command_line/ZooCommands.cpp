/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../Context.h"
#include "../../Game.h"
#include "../../GameState.h"
#include "../../OpenRCT2.h"
#include "../../core/Console.hpp"
#include "../../entity/EntityRegistry.h"
#include "../../scenario/Scenario.h"
#include "../MinimalPark.h"
#include "../harness/DemoPark.h"
#include "../layout/LayoutBuilder.h"
#include "../layout/LayoutParse.h"
#include "../scenario/StarterScenarios.h"
#include "../title/ZooTitleSequence.h"
#include "../../command_line/CommandLine.hpp"

#include <memory>

using namespace OpenRCT2::CommandLine;

namespace OpenRCT2
{
    // clang-format off
    static ExitCode HandleZooNewPark(CommandLineArgEnumerator* argEnumerator);
    static ExitCode HandleZooDemoPark(CommandLineArgEnumerator* argEnumerator);
    static ExitCode HandleZooScenarios(CommandLineArgEnumerator* argEnumerator);
    static ExitCode HandleZooTitle(CommandLineArgEnumerator* argEnumerator);
    static ExitCode HandleZooBuildPark(CommandLineArgEnumerator* argEnumerator);

    const CommandLineCommand CommandLine::kZooCommands[]{
        DefineCommand("newpark", "<output park> <ticks>", kNoOptions, HandleZooNewPark),
        DefineCommand("demopark", "<output park> <ticks>", kNoOptions, HandleZooDemoPark),
        DefineCommand("scenarios", "<output directory>", kNoOptions, HandleZooScenarios),
        DefineCommand("title", "<output .parkseq>", kNoOptions, HandleZooTitle),
        DefineCommand("buildpark", "<layout.json> <output park>", kNoOptions, HandleZooBuildPark),
        kCommandTableEnd
    };
    // clang-format on

    // Builds a park headless (no RCT2 data, no graphics) with `build`, advances it and saves it.
    template<typename BuildFn>
    static ExitCode BuildAndSavePark(CommandLineArgEnumerator* argEnumerator, BuildFn&& build)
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
        if (!build(*context, gameState))
            return ExitCode::fail;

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

    static ExitCode HandleZooNewPark(CommandLineArgEnumerator* argEnumerator)
    {
        return BuildAndSavePark(argEnumerator, [](IContext& context, GameState_t& gameState) {
            auto result = Zoo::CreateMinimalPark(context, gameState, {});
            if (!result.success)
            {
                Console::Error::WriteLine("Failed to create park: %s", result.error.c_str());
                return false;
            }
            Console::WriteLine(
                "Created %dx%d park with %zu path tiles", gameState.mapSize.x, gameState.mapSize.y, result.pathTiles.size());
            return true;
        });
    }

    // A small open zoo with an enclosure, animals and staff; guests arrive while the ticks run.
    static ExitCode HandleZooDemoPark(CommandLineArgEnumerator* argEnumerator)
    {
        return BuildAndSavePark(argEnumerator, [](IContext& context, GameState_t& gameState) {
            auto result = Zoo::CreateDemoPark(context, gameState);
            if (!result.success)
            {
                Console::Error::WriteLine("Failed to create demo park: %s", result.error.c_str());
                return false;
            }
            Console::WriteLine("Created demo zoo with %d animals and %d staff", result.animals, result.staff);
            return true;
        });
    }

    // Regenerates the starter scenarios (D-1712) as <dir>/<id>.park, byte for byte as committed.
    static ExitCode HandleZooScenarios(CommandLineArgEnumerator* argEnumerator)
    {
        const utf8* outputDir;
        if (!argEnumerator->TryPopString(&outputDir))
        {
            Console::Error::WriteLine("Expected an output directory");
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

        if (const auto error = Zoo::WriteStarterScenarios(*context, outputDir); !error.empty())
        {
            Console::Error::WriteLine("zoo scenarios: %s", error.c_str());
            return ExitCode::fail;
        }
        for (const auto& scenario : Zoo::StarterScenarios())
            Console::WriteLine("Saved %s/%s.park (%s)", outputDir, std::string(scenario.id).c_str(), std::string(scenario.name).c_str());
        return ExitCode::ok;
    }

    // M25 (D-3710): builds the park a layout file describes and saves it. Every problem is printed as
    // `<layout>: <json path>: <message>`; the park is only written when there is none.
    static ExitCode HandleZooBuildPark(CommandLineArgEnumerator* argEnumerator)
    {
        const utf8* layoutPath;
        const utf8* outputPath;
        if (!argEnumerator->TryPopString(&layoutPath) || !argEnumerator->TryPopString(&outputPath))
        {
            Console::Error::WriteLine("Expected a layout .json path and an output park path");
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

        const auto errors = Zoo::Layout::WriteLayoutPark(*context, layoutPath, outputPath);
        // Straight to stderr (Console::Error::WriteLine goes through the context, to stdout in red), so scripts can capture them.
        for (const auto& error : errors)
            Console::Error::WriteFormat("%s\n", Zoo::Layout::FormatLayoutError(layoutPath, error).c_str());
        if (errors.size() >= Zoo::Layout::kMaxLayoutErrors)
            Console::Error::WriteFormat("(only the first %zu problems are listed)\n", Zoo::Layout::kMaxLayoutErrors);
        if (!errors.empty())
            return ExitCode::fail;
        Console::WriteLine("Saved %s", outputPath);
        return ExitCode::ok;
    }

    // Regenerates the zoo title sequence (D-1812), the same as committed in data/zoo/sequence/zoo.parkseq.
    static ExitCode HandleZooTitle(CommandLineArgEnumerator* argEnumerator)
    {
        const utf8* outputPath;
        if (!argEnumerator->TryPopString(&outputPath))
        {
            Console::Error::WriteLine("Expected an output .parkseq path");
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

        if (const auto error = Zoo::WriteZooTitleSequence(*context, outputPath); !error.empty())
        {
            Console::Error::WriteLine("zoo title: %s", error.c_str());
            return ExitCode::fail;
        }
        Console::WriteLine("Saved %s", outputPath);
        return ExitCode::ok;
    }
} // namespace OpenRCT2
