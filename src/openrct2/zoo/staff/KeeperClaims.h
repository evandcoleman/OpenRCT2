/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace OpenRCT2
{
    struct Staff;
}

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;
    struct Enclosure;
    struct EnclosureDung;
    struct TroughLevel;

    /**
     * Where the other zookeepers have already committed to go (D-3521), so a group of keepers spreads over the pens that
     * need care instead of all choosing the nearest one. Nothing is saved: a claim is read from another keeper's own
     * state at the moment a keeper chooses. A keeper claims a pen when it is inside for cleaning or refilling or on its
     * way in (walking toward one of the pen's gates; the pathfinder keeps that goal in `pathfindGoal`), and claims a
     * pen's feed point while it feeds or walks to it. Keepers are updated in entity order and read each other's
     * current state, so the choice is the same on every client and in a replay.
     */
    class KeeperClaims
    {
    public:
        // The claims of every zookeeper but `self`.
        [[nodiscard]] static KeeperClaims Of(const Staff& self, const EnclosureRegistry& enclosures);

        [[nodiscard]] uint32_t visitsTo(EnclosureId pen) const;
        [[nodiscard]] bool isFeeding(EnclosureId pen) const;
        // Another keeper is walking to this path tile for a task of its own (an aquarium's door).
        [[nodiscard]] bool isHeadingTo(const TileCoordsXYZ& pathTile) const;

    private:
        std::vector<EnclosureId> _visits;
        std::vector<EnclosureId> _feeds;
        std::vector<TileCoordsXYZ> _goals;
    };

    // Visits of work a pen holds: a keeper cleans kMaxPilesPerVisit piles and refills kMaxTroughsPerVisit troughs per
    // visit, so a pen has ceil(piles / max) + ceil(low troughs / max) of them. It takes at most that many keepers.
    [[nodiscard]] uint32_t PenWorkVisits(
        const Enclosure& pen, std::span<const EnclosureDung> dung, std::span<const TroughLevel> troughs);

    // Whether a pen still has work for another keeper (true for any pen when empty).
    using PenOpen = std::function<bool(EnclosureId)>;
} // namespace OpenRCT2::Zoo
