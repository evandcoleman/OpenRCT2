/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../Context.h"
#include "../../OpenRCT2.h"
#include "../../core/Console.hpp"
#include "../../core/File.h"
#include "../../core/String.hpp"
#include "../harness/Scenarios.h"
#include "../harness/ZooSim.h"
#include "../scenario/GenericPlayer.h"
#include "../scenario/StarterScenarios.h"
#include "../../command_line/CommandLine.hpp"

#include <memory>
#include <string>

using namespace OpenRCT2::CommandLine;

namespace OpenRCT2
{
    namespace
    {
        struct ZooSimOptions
        {
            int32_t days{ 30 };
            int32_t seed{ 1 };
            int32_t sampleEvery{ 1 };
            u8string out;
            u8string savePark;
            u8string set;
            bool check{};
            bool listScenarios{};
            bool scenario{};
        };

        // The parser writes into static storage; reset after each run so in-process callers start clean.
        ZooSimOptions _options;

        ExitCode HandleZooSim(CommandLineArgEnumerator* argEnumerator);

        // clang-format off
        constexpr CommandLineOptionDefinition kZooSimOptionsDef[]
        {
            { CMDLINE_TYPE_INTEGER, &_options.days,          kNAC, "days",           "in-game days to simulate (default 30)" },
            { CMDLINE_TYPE_INTEGER, &_options.seed,          kNAC, "seed",           "RNG seed; fully determines the run (default 1)" },
            { CMDLINE_TYPE_INTEGER, &_options.sampleEvery,   kNAC, "sample-every",   "record a daily sample every N days (default 1)" },
            { CMDLINE_TYPE_STRING,  &_options.out,           kNAC, "out",            "write the stats JSON here (default: stdout)" },
            { CMDLINE_TYPE_STRING,  &_options.savePark,      kNAC, "save-park",      "save the park here after the run" },
            { CMDLINE_TYPE_STRING,  &_options.set,           kNAC, "set",            "key=value[,key=value...] overrides (see --list-scenarios)" },
            { CMDLINE_TYPE_SWITCH,  &_options.check,         kNAC, "check",          "exit 2 if an animal leaves its enclosure" },
            { CMDLINE_TYPE_SWITCH,  &_options.scenario,      kNAC, "scenario",       "load the .park as a scenario (objective, cash and research start afresh)" },
            { CMDLINE_TYPE_SWITCH,  &_options.listScenarios, kNAC, "list-scenarios", "list scripted parks and --set keys" },
            kOptionTableEnd
        };
        // clang-format on

        class OptionsReset
        {
        public:
            ~OptionsReset()
            {
                _options = {};
            }
        };

        void ListScenarios()
        {
            Console::WriteLine("Scripted parks (use as scripted:<name>):");
            for (const auto& scenario : Zoo::ScriptedScenarios())
                Console::WriteLine("  %-14s %s", std::string(scenario.name).c_str(), std::string(scenario.description).c_str());
            Console::WriteLine("--set keys:");
            for (const auto& [key, description] : Zoo::ZooSimOverrideKeys())
                Console::WriteLine("  %-18s %s", std::string(key).c_str(), std::string(description).c_str());
        }

        // "a=1,b=2" -> {{a,1},{b,2}}; false on an entry without '='.
        bool ParseOverrides(const u8string& text, std::vector<std::pair<std::string, std::string>>& out)
        {
            for (const auto& entry : String::split(text, ","))
            {
                if (entry.empty())
                    continue;
                const auto equals = entry.find('=');
                if (equals == std::string::npos || equals == 0)
                    return false;
                out.emplace_back(std::string(entry.substr(0, equals)), std::string(entry.substr(equals + 1)));
            }
            return true;
        }

        ExitCode HandleZooSim(CommandLineArgEnumerator* argEnumerator)
        {
            const OptionsReset resetOptions;
            if (_options.listScenarios)
            {
                ListScenarios();
                return ExitCode::ok;
            }

            const utf8* source;
            if (!argEnumerator->TryPopString(&source))
            {
                Console::Error::WriteLine("Expected a park: a .park file or scripted:<name> (see --list-scenarios)");
                return ExitCode::fail;
            }
            if (_options.days <= 0 || _options.sampleEvery <= 0 || _options.seed < 0)
            {
                Console::Error::WriteLine("--days and --sample-every must be positive, --seed non-negative");
                return ExitCode::fail;
            }

            Zoo::ZooSimConfig config;
            config.source = source;
            config.days = static_cast<uint32_t>(_options.days);
            config.seed = static_cast<uint64_t>(_options.seed);
            config.sampleEveryDays = static_cast<uint32_t>(_options.sampleEvery);
            config.check = _options.check;
            config.asScenario = _options.scenario;
            config.playerLookup = Zoo::FindScenarioPlayer;
            if (!_options.savePark.empty())
                config.savePark = _options.savePark;
            if (!ParseOverrides(_options.set, config.overrides))
            {
                Console::Error::WriteLine("--set expects key=value[,key=value...]");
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

            const auto result = Zoo::RunZooSim(*context, config);
            if (!result.success)
            {
                Console::Error::WriteLine("zoo-sim: %s", result.error.c_str());
                return ExitCode::fail;
            }

            const auto stats = Zoo::ZooSimStatsToString(result);
            if (_options.out.empty())
                Console::Write(stats.c_str());
            else
            {
                try
                {
                    File::WriteAllBytes(_options.out, stats.data(), stats.size());
                }
                catch (const std::exception& e)
                {
                    Console::Error::WriteLine("Could not write %s: %s", _options.out.c_str(), e.what());
                    return ExitCode::fail;
                }
            }

            if (result.violationCount > 0)
            {
                Console::Error::WriteLine("%u invariant violation(s); first ones:", result.violationCount);
                for (const auto& violation : result.violations)
                    Console::Error::WriteLine("  %s", violation.c_str());
                return ExitCode::invariantViolation;
            }
            return ExitCode::ok;
        }
    } // namespace

    // clang-format off
    const CommandLineCommand CommandLine::kZooSimCommands[]{
        DefineCommand("", "<park.park | scripted:<name>>", kZooSimOptionsDef, HandleZooSim),
        kCommandTableEnd
    };
    // clang-format on
} // namespace OpenRCT2
