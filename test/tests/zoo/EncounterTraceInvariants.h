/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M23a step 12 (game-presentation rules): the permanent invariants every per-tick trace of an encounter must pass. The
// checks were written first against synthetic teleport traces (ZooEncounterTraceInvariants.SyntheticTraces*), then
// applied to the full-session scenarios.
//
//   guest   moves at most kMaxGuestStepPerTick a tick; visible every tick while queued (and so while meeting); is
//           "standing" only on its slot's spot; changes between walking and standing only when it reaches a slot
//           (walking -> standing) or is sent to another one (standing -> walking, slot changed)
//   keeper  visible and moves at most kMaxKeeperStepPerTick a tick
//   animal  visible, within its gait and climb (the MotionViolations bounds)

#include "ZooEncounterFixture.h"

#include <openrct2/zoo/harness/EncounterTrace.h>

// The invariants and the recorder live in the library (zoo/harness/EncounterTrace.h, M23b D-3352) so the m23 tour runs
// the same checks; the tests name them here.
namespace OpenRCT2::ZooTest
{
    using Zoo::EncounterTraceRecorder;
    using Zoo::GuestSample;
    using Zoo::GuestTrace;
    using Zoo::GuestViolations;
    using Zoo::KeeperSample;
    using Zoo::KeeperTrace;
    using Zoo::KeeperViolations;
    using Zoo::kSlotArriveTolerance;
    using Zoo::StepOf;
} // namespace OpenRCT2::ZooTest
