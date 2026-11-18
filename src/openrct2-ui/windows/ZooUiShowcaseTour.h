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
#include <openrct2/interface/ScreenCoords.hpp>
#include <openrct2/world/Location.hpp>
#include <optional>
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
    // Where a world position appears on the screen through the main view; nullopt without one.
    std::optional<ScreenCoordsXY> WorldToScreen(const CoordsXYZ& world);
    // Saves the current frame as `outDir/name`; logs the result.
    void SaveScreenshot(const std::filesystem::path& outDir, const std::string& name);

    // ZOO_UI_SHOWCASE_TOUR=m8 (PLAN M8 step 10): the rides-off and legacy-off walk.
    std::unique_ptr<ITour> CreateM8Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m9 (M9 step 10): the lifecycle windows, a sale and a birth.
    std::unique_ptr<ITour> CreateM9Tour(std::filesystem::path outDir);

    // ZOO_UI_SHOWCASE_TOUR=m10 (M10 step 9): every species, juvenile, fence and the keeper at zoom 0, 1 and 2.
    std::unique_ptr<ITour> CreateM10Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m11 (M11 step 12): the care windows, the vet, a treatment and a recapture.
    std::unique_ptr<ITour> CreateM11Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m12 (M12 step 11): the scenario list, pointing at each zoo scenario in turn.
    std::unique_ptr<ITour> CreateM12Tour(std::filesystem::path outDir);
    // ZOO_UI_SHOWCASE_TOUR=m13 (M13 step 8): staff task names, the escapee's window, the gate's swing, every zoo window.
    std::unique_ptr<ITour> CreateM13Tour(std::filesystem::path outDir);
} // namespace OpenRCT2::Ui::Windows::Showcase
