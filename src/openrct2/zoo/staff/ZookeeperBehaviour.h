/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../drawing/Colour.h"
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"
#include "../ZooState.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace OpenRCT2
{
    struct Staff;
}

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;

    // Rations a keeper drops per animal in the enclosure on each feed (PLAN 1.5).
    constexpr uint16_t kRationsPerAnimal = 2;
    // The feed animation (staffWatering slot) plays this many times per feed.
    constexpr uint8_t kFeedAnimationLoops = 2;
    constexpr money64 kZookeeperWage = 45.00_GBP;
    constexpr Drawing::Colour kZookeeperColour = Drawing::Colour::darkGreen;

    /**
     * The enclosure a keeper standing on `keeperTile` should feed next: one whose stock is
     * below its headcount, with a feed point that `inPatrol` accepts, nearest by tile
     * distance to the feed point, lowest id on a tie. nullopt when none needs food.
     */
    std::optional<EnclosureId> FindEnclosureToFeed(
        const EnclosureRegistry& enclosures, std::span<const EnclosureHeadcount> headcounts,
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol);

    /**
     * Zookeeper staff behaviour (StaffType::zookeeper, D-111). Keepers patrol footpaths like
     * security guards; when an enclosure in their patrol area runs low on food they walk to
     * its feed point, face the fence, play the feed animation and top up the stock. They
     * never leave the footpath (M1 feeds over the fence). The core reaches it through the
     * zookeeper's StaffTypeRegistry row (ZookeeperStaffType.cpp), using Staff's public API.
     */
    class ZookeeperBehaviour
    {
    public:
        // Staff::doPathFinding for a keeper. Same contract: false when a new destination was set.
        static bool doPathFinding(Staff& keeper);
        // Update for PeepState::feedingAnimals.
        static void updateFeeding(Staff& keeper);

    private:
        static void startFeeding(Staff& keeper, Direction edge);
        static void deliverFood(Staff& keeper);
    };
} // namespace OpenRCT2::Zoo
