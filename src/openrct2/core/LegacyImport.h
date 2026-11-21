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
#include <functional>
#include <string_view>
#include <vector>

enum class FileExtension;
enum class FileType;

namespace OpenRCT2
{
    /**
     * Whether the user entry points accept RollerCoaster Tycoon 1 and 2 files (zoo fork, D-1811). The build option
     * ZOO_LEGACY_IMPORT sets the default, which is off; the context owns the value and passes it to each gate. The
     * importers and Context::LoadParkFromFile stay compiled and ungated either way, so upstream tests still load
     * .sv6 fixtures, and RCT2 graphics from an explicit game_path or --rct2-data-path still load.
     */
    enum class LegacyImport : uint8_t
    {
        off,
        on,
    };

    // The ZOO_LEGACY_IMPORT build option.
    [[nodiscard]] LegacyImport DefaultLegacyImport();

    // Off: only .park files (saves, scenarios and landscapes) are accepted; .sv4, .sc4, .sv6, .sc6, .td4 and .td6 are not.
    [[nodiscard]] bool IsLegacyFileAllowed(LegacyImport policy, FileExtension extension);
    // Off: only FileType::park; RCT1/RCT2 saves, scenarios and track designs are refused.
    [[nodiscard]] bool IsLegacyFileAllowed(LegacyImport policy, FileType type);

    struct ScenarioScan
    {
        std::string_view pattern;
        // Scan the RCT1 and RCT2 installs' scenario folders.
        bool legacyFolders{};
    };
    [[nodiscard]] ScenarioScan ScenarioScanSpec(LegacyImport policy);
    [[nodiscard]] std::string_view TrackScanPattern(LegacyImport policy);

    // Off: `set-rct2` and `track` are hidden from help and refused.
    [[nodiscard]] bool IsRootCommandShown(LegacyImport policy, std::string_view name);

    enum class TitleToolboxEntry : uint8_t
    {
        scenarioEditor,
        convertSavedGame,
        trackDesigner,
        trackManager,
        openContentFolder,
    };
    // Off: no track designer or track designs manager.
    [[nodiscard]] std::vector<TitleToolboxEntry> TitleToolboxEntries(LegacyImport policy);

    // How the GUI picks its art (D-3470). Headless runs and ZOO_NO_RCT2=1 never look for an RCT2 install. Otherwise the GUI
    // runs upstream's search and "locate RCT2" prompt; open art starts only when that comes back empty (the player cancelled).
    enum class StartupArt : uint8_t
    {
        rct2,
        openExplicit, // ZOO_NO_RCT2 was set.
        openHeadless, // no GUI, no RCT2 lookup; the headless graphics path decides what it can draw.
        openCancelled, // the player cancelled the locate-RCT2 prompt, or the lookup found nothing.
    };
    // `locateRct2` runs the search and prompt and returns whether it resolved an install. Called at most once.
    [[nodiscard]] StartupArt DecideStartupArt(bool headless, bool noRct2Requested, const std::function<bool()>& locateRct2);
    // Off: the install's saved games and landscapes are not copied into the user folder.
    [[nodiscard]] bool ShouldCopyOriginalUserFiles(LegacyImport policy);

    // The title sequence config.ini starts with: off, the zoo's own (*ZOO, D-1812); on, upstream's (*OPENRCT2).
    [[nodiscard]] std::string_view DefaultTitleSequencePreset(LegacyImport policy);
} // namespace OpenRCT2
