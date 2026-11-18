/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../ZooIdentifiers.h"
#include "../welfare/Welfare.h"
#include "AnimalLifeSummary.h"

#include <vector>

namespace OpenRCT2::Zoo
{
    struct Animal;
    class AnimalObject;
    class EnclosureRegistry;

    // The animal window's home row (M13, D-2306). An escapee being taken back is not homeless: it is on its way to
    // the pen it was last housed in.
    enum class HomeLineKind : uint8_t
    {
        pen,            // housed: "Enclosure 3"
        none,           // loose: "none - its fence is open"
        takenBackToPen, // sedated or led, home pen known: "Enclosure 3 - being taken back"
        takenBack,      // sedated or led, home pen unknown: "being taken back"
    };

    struct HomeLine
    {
        HomeLineKind kind{ HomeLineKind::none };
        EnclosureId pen{ EnclosureId::GetNull() }; // pen and takenBackToPen only
    };

    [[nodiscard]] HomeLine HomeLineOf(const Animal& animal, EscapeStatus escape, const EnclosureRegistry& enclosures);

    // One entry of the window's thoughts row: a need thought, or what a darted or led escapee is doing instead of
    // "I'm free!".
    enum class WindowThoughtKind : uint8_t
    {
        need,
        sedated, // "Zzz..."
        ledHome, // "Going home"
    };

    struct WindowThought
    {
        WindowThoughtKind kind{ WindowThoughtKind::need };
        AnimalThought thought{ AnimalThought::content }; // need only
    };

    // Sedated and led escapees think only of that; everything else shows its need thoughts, most pressing first.
    [[nodiscard]] std::vector<WindowThought> WindowThoughtsOf(
        const Animal& animal, const AnimalObject* species, EscapeStatus escape);
} // namespace OpenRCT2::Zoo
