/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/interface/ScreenCoords.hpp>
#include <openrct2/zoo/presentation/HabitatText.h>
#include <string>

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

// Shared by the pen window's Habitat tab and the species card (habitat info, D-3490). Zoo fork only.
namespace OpenRCT2::Ui::Windows
{
    // Width of the column the tick or cross sits in, so rows with and without a mark line up.
    constexpr int32_t kHabitatMarkColumn = 14;

    // Species and terrain names from the loaded objects, other texts from the language.
    [[nodiscard]] Zoo::HabitatTextNames LoadedHabitatNames();

    // One row at `pos`: the verdict's tick or cross in the first column (none on the species card), then the text,
    // ellipsised to `width`, or wrapped when `isWrapped`. Returns the height it took.
    int32_t ZooDrawHabitatLine(
        Drawing::RenderTarget& rt, const ScreenCoordsXY& pos, int32_t width, const Zoo::HabitatLine& line,
        bool isWrapped = false);

    // The row as plain text, for the walks: "[ok] ", "[no] " or nothing before it.
    [[nodiscard]] std::string ZooHabitatLineText(const Zoo::HabitatLine& line);
} // namespace OpenRCT2::Ui::Windows
