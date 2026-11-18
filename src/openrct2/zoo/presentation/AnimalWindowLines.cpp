/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalWindowLines.h"

#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool IsBeingTakenBack(EscapeStatus escape)
        {
            return escape == EscapeStatus::sedated || escape == EscapeStatus::ledHome;
        }
    } // namespace

    HomeLine HomeLineOf(const Animal& animal, EscapeStatus escape, const EnclosureRegistry& enclosures)
    {
        if (IsBeingTakenBack(escape))
        {
            if (animal.homeTile != kUnknownHomeTile)
            {
                if (const auto pen = enclosures.findByTile(animal.homeTile); pen.has_value())
                    return { HomeLineKind::takenBackToPen, *pen };
            }
            return { HomeLineKind::takenBack, EnclosureId::GetNull() };
        }
        if (animal.enclosure.IsNull())
            return { HomeLineKind::none, EnclosureId::GetNull() };
        return { HomeLineKind::pen, animal.enclosure };
    }

    std::vector<WindowThought> WindowThoughtsOf(const Animal& animal, const AnimalObject* species, EscapeStatus escape)
    {
        if (escape == EscapeStatus::sedated)
            return { { WindowThoughtKind::sedated, AnimalThought::content } };
        if (escape == EscapeStatus::ledHome)
            return { { WindowThoughtKind::ledHome, AnimalThought::content } };
        std::vector<WindowThought> thoughts;
        for (const auto thought : animal.thoughts(species))
            thoughts.push_back({ WindowThoughtKind::need, thought });
        return thoughts;
    }
} // namespace OpenRCT2::Zoo
