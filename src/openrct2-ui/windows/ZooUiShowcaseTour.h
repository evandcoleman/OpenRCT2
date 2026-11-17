/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace OpenRCT2::Ui::Windows::Showcase
{
    // One scripted UI tour (ZooUiShowcase.cpp). The driver window calls tick() from its update; a tour lives for the
    // whole process, so it carries on across park loads and the title scene, which close every window.
    class ITour
    {
    public:
        virtual ~ITour() = default;
        virtual void tick() = 0;
    };

    void Log(const std::string& message);
    // Saves the current frame as `outDir/name`; logs the result.
    void SaveScreenshot(const std::filesystem::path& outDir, const std::string& name);

    // ZOO_UI_SHOWCASE_TOUR=m8 (PLAN M8 step 10): the rides-off and legacy-off walk.
    std::unique_ptr<ITour> CreateM8Tour(std::filesystem::path outDir);
} // namespace OpenRCT2::Ui::Windows::Showcase
