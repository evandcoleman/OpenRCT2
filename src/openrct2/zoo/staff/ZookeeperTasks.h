/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "PenVisit.h"

namespace OpenRCT2::Zoo
{
    // The keeper's in-pen tasks over PenVisit (D-2102): cleaning dung (D-1409) and refilling troughs.
    [[nodiscard]] const PenVisit::Task& CleanTask();
    [[nodiscard]] const PenVisit::Task& RefillTask();
    // Recapture's steps off the path are its own (task5-7); in a pen it only walks out (M11, D-2112).
    [[nodiscard]] const PenVisit::Task& RecaptureTask();
} // namespace OpenRCT2::Zoo
