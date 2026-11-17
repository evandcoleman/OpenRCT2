/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTitleSequence.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/File.h"
#include "../../core/FileStream.h"
#include "../../core/Path.hpp"
#include "../harness/ZooSim.h"
#include "../scenario/StarterScenarios.h"

#include <filesystem>
#include <system_error>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::string_view kTitleScenarioId = "willow-meadow";
        constexpr uint16_t kViewMilliseconds = 9000;
        constexpr uint8_t kTitleZoom = 1;

        // Willow Meadow's spine park (StarterScenarios.cpp): the capybara pen in slot 0 north of the spine at y=16,
        // and the meerkat pen the player builds in slot 1 south of it.
        constexpr Title::SetLocationCommand kCapybaraView{ .Location = { 10, 14 } };
        constexpr Title::SetLocationCommand kMeerkatView{ .Location = { 10, 19 } };
        constexpr Title::SetLocationCommand kSpineView{ .Location = { 14, 16 } };

        // A scratch file next to `near`, removed when it goes out of scope.
        struct ScratchFile
        {
            std::string path;

            explicit ScratchFile(std::string p)
                : path(std::move(p))
            {
            }
            ~ScratchFile()
            {
                std::error_code ignored;
                std::filesystem::remove(path, ignored);
            }
            ScratchFile(const ScratchFile&) = delete;
            ScratchFile& operator=(const ScratchFile&) = delete;
        };
    } // namespace

    std::vector<Title::TitleCommand> ZooTitleCommands()
    {
        return {
            Title::LoadParkCommand{ .SaveIndex = 0 },
            Title::SetZoomCommand{ .Zoom = kTitleZoom },
            kCapybaraView,
            Title::WaitCommand{ .Milliseconds = kViewMilliseconds },
            kMeerkatView,
            Title::WaitCommand{ .Milliseconds = kViewMilliseconds },
            Title::RotateViewCommand{ .Rotations = 1 },
            kSpineView,
            Title::WaitCommand{ .Milliseconds = kViewMilliseconds },
            Title::RestartCommand{},
        };
    }

    std::string BuildZooTitlePark(IContext& context, const std::string& parkPath)
    {
        const auto* scenario = FindStarterScenario(kTitleScenarioId);
        if (scenario == nullptr)
            return "no starter scenario " + std::string(kTitleScenarioId);

        // The scenario as committed, then played as a player starts it: loaded as a scenario, with its player.
        const ScratchFile scenarioFile(parkPath + ".scenario.park");
        const auto built = BuildStarterScenario(getGameState(), context, *scenario);
        if (!built.success)
            return "building " + std::string(kTitleScenarioId) + " failed: " + built.error;
        try
        {
            FileStream fs(scenarioFile.path, FileMode::write);
            ExportStarterScenario(getGameState(), fs);
        }
        catch (const std::exception& e)
        {
            return "could not write " + scenarioFile.path + ": " + e.what();
        }

        ZooSimConfig config;
        config.source = scenarioFile.path;
        config.asScenario = true;
        config.playerLookup = FindStarterScenarioPlayer;
        config.overrides = { { "player", "1" } }; // play the scenario's own steps (ZooSimOverrideKeys)
        config.days = kZooTitleDays;
        config.seed = kZooTitleSeed;
        config.savePark = parkPath;
        const auto result = RunZooSim(context, config);
        if (!result.success)
            return "playing " + std::string(kTitleScenarioId) + " failed: " + result.error;
        return {};
    }

    std::string WriteZooTitleSequence(IContext& context, const std::string& sequencePath)
    {
        const ScratchFile parkFile(sequencePath + "." + std::string(kZooTitleParkName));
        if (auto error = BuildZooTitlePark(context, parkFile.path); !error.empty())
            return error;

        std::error_code ignored;
        std::filesystem::remove(sequencePath, ignored);
        Title::TitleSequence sequence;
        sequence.Name = kZooTitleSequenceName;
        sequence.Path = sequencePath;
        sequence.IsZip = true;
        sequence.Commands = ZooTitleCommands();
        const auto parkName = std::string(kZooTitleParkName);
        if (!Title::TitleSequenceAddPark(sequence, parkFile.path.c_str(), parkName.c_str()))
            return "could not add the park to " + sequencePath;
        if (!Title::TitleSequenceSave(sequence))
            return "could not write the script to " + sequencePath;
        return {};
    }
} // namespace OpenRCT2::Zoo
