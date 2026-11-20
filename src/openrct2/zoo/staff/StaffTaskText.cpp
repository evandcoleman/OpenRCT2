/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "StaffTaskText.h"

#include "../../entity/Staff.h"
#include "../../localisation/StringIds.h"
#include "PenVisit.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        StringId PenTaskText(PenVisit::TaskKind kind)
        {
            switch (kind)
            {
                case PenVisit::TaskKind::clean:
                    return STR_ZOO_STAFF_TASK_CLEANING;
                case PenVisit::TaskKind::refill:
                    return STR_ZOO_STAFF_TASK_REFILLING;
                case PenVisit::TaskKind::treat:
                    return STR_ZOO_STAFF_TASK_TREATING;
                case PenVisit::TaskKind::recapture:
                    return STR_ZOO_STAFF_TASK_RECAPTURING;
            }
            return STR_ZOO_STAFF_TASK_CLEANING;
        }
    } // namespace

    std::optional<StringId> StaffTaskText(const Staff& staff)
    {
        switch (staff.state)
        {
            case PeepState::feedingAnimals:
                return STR_ZOO_STAFF_TASK_FEEDING;
            case PeepState::hostingEncounter:
                return STR_ZOO_STAFF_TASK_HOSTING;
            case PeepState::servicingTanks:
                return STR_ZOO_STAFF_TASK_SERVICING_TANKS;
            case PeepState::tendingEnclosure:
                return PenTaskText(PenVisit::KindOf(staff));
            default:
                return std::nullopt;
        }
    }
} // namespace OpenRCT2::Zoo
