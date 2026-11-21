/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "LegacyImport.h"

#include "../FileClassifier.h"

#include <array>

#ifndef ZOO_LEGACY_IMPORT_DEFAULT
    #error "ZOO_LEGACY_IMPORT_DEFAULT must be defined by the build (src/openrct2/CMakeLists.txt)"
#endif

namespace OpenRCT2
{
    namespace
    {
        // Upstream's scan patterns.
        constexpr std::string_view kLegacyScenarioPattern = "*.sc4;*.sc6;*.sea;*.park";
        constexpr std::string_view kLegacyTrackPattern = "*.td4;*.td6;*.td7";
        constexpr std::string_view kParkPattern = "*.park";
        constexpr std::string_view kTrackPattern = "*.td7";
        constexpr std::array<std::string_view, 2> kLegacyRootCommands = { "set-rct2", "track" };
    } // namespace

    LegacyImport DefaultLegacyImport()
    {
        return ZOO_LEGACY_IMPORT_DEFAULT ? LegacyImport::on : LegacyImport::off;
    }

    bool IsLegacyFileAllowed(LegacyImport policy, FileExtension extension)
    {
        return policy == LegacyImport::on || extension == FileExtension::park;
    }

    bool IsLegacyFileAllowed(LegacyImport policy, FileType type)
    {
        return policy == LegacyImport::on || type == FileType::park;
    }

    ScenarioScan ScenarioScanSpec(LegacyImport policy)
    {
        if (policy == LegacyImport::on)
            return { kLegacyScenarioPattern, true };
        return { kParkPattern, false };
    }

    std::string_view TrackScanPattern(LegacyImport policy)
    {
        return policy == LegacyImport::on ? kLegacyTrackPattern : kTrackPattern;
    }

    bool IsRootCommandShown(LegacyImport policy, std::string_view name)
    {
        if (policy == LegacyImport::on)
            return true;
        for (const auto legacy : kLegacyRootCommands)
        {
            if (name == legacy)
                return false;
        }
        return true;
    }

    std::vector<TitleToolboxEntry> TitleToolboxEntries(LegacyImport policy)
    {
        if (policy == LegacyImport::on)
            return {
                TitleToolboxEntry::scenarioEditor, TitleToolboxEntry::convertSavedGame, TitleToolboxEntry::trackDesigner,
                TitleToolboxEntry::trackManager,   TitleToolboxEntry::openContentFolder,
            };
        return { TitleToolboxEntry::scenarioEditor, TitleToolboxEntry::convertSavedGame, TitleToolboxEntry::openContentFolder };
    }

    StartupArt DecideStartupArt(bool headless, bool noRct2Requested, const std::function<bool()>& locateRct2)
    {
        if (headless)
            return StartupArt::openHeadless;
        if (noRct2Requested)
            return StartupArt::openExplicit;
        return locateRct2() ? StartupArt::rct2 : StartupArt::openCancelled;
    }

    bool ShouldCopyOriginalUserFiles(LegacyImport policy)
    {
        return policy == LegacyImport::on;
    }

    std::string_view DefaultTitleSequencePreset(LegacyImport policy)
    {
        return policy == LegacyImport::on ? "*OPENRCT2" : "*ZOO";
    }
} // namespace OpenRCT2
