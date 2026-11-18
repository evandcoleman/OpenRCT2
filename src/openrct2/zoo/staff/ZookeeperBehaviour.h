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
#include "../enclosure/EnclosureDetector.h"
#include "PenVisit.h"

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
    class IEnclosureMapView;
    struct EnclosureDung;
    struct ViewEdge;

    // Rations a keeper drops per animal in the enclosure on each feed (PLAN 1.5).
    constexpr uint16_t kRationsPerAnimal = 2;
    // The feed animation (staffWatering slot) plays this many times per feed.
    constexpr uint8_t kFeedAnimationLoops = 2;
    // The clean-up animation (the same staffWatering slot) plays this many times per pile.
    constexpr uint8_t kCleanAnimationLoops = 2;
    // Piles a keeper cleans in one visit before walking out again.
    constexpr uint8_t kMaxPilesPerVisit = 8;
    // A keeper refills a trough holding fewer drinks than this: below half (M11, D-2102).
    constexpr uint16_t kRefillBelowDrinks = kTroughCapacityDrinks / 2;
    // The refill animation (the same staffWatering slot) plays this many times per trough.
    constexpr uint8_t kRefillAnimationLoops = 2;
    // Troughs a keeper refills in one visit before walking out again.
    constexpr uint8_t kMaxTroughsPerVisit = 8;
    // Recapture (M11, D-2112): the keeper aims from this close (tiles), and holds the aim this many ticks.
    constexpr int32_t kDartRangeTiles = 3;
    constexpr uint8_t kDartAimTicks = 32;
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
     * The gate a keeper standing on `keeperTile` should go in by to clean: a gate (path side in
     * `inPatrol`) of an enclosure with dung, nearest by tile distance to its path tile, the first
     * in enclosure and gate order on a tie. nullopt when no reachable pen needs cleaning (D-1409).
     */
    std::optional<ViewEdge> FindGateToClean(
        const EnclosureRegistry& enclosures, std::span<const EnclosureDung> dung, const TileCoordsXY& keeperTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol);

    /**
     * The gate a keeper standing on `keeperTile` should go in by to refill: a gate (path side in `inPatrol`) of an
     * enclosure holding a trough below kRefillBelowDrinks in `troughs` (ZooState::troughLevels), nearest by tile
     * distance to its path tile, the first in enclosure and gate order on a tie. A pen with no gate cannot be
     * refilled. nullopt when no reachable pen needs water (M11, D-2102).
     */
    std::optional<ViewEdge> FindGateToRefill(
        const EnclosureRegistry& enclosures, std::span<const TroughLevel> troughs, const TileCoordsXY& keeperTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol);

    // An escapee a keeper could recapture and the gate of its home pen.
    struct Recapture
    {
        EntityId animal;
        ViewEdge homeGate;
    };

    /**
     * The escapee a keeper standing on `keeperTile` should recapture (M11, D-2107, D-2111): loose (not already
     * sedated or led), unclaimed, with a valid home pen (FindHomePen, and no other species housed in it), in the
     * keeper's patrol or with its home gate there, and reachable on foot. Nearest by tile distance, entity order on
     * a tie. nullopt when there is none.
     */
    std::optional<Recapture> FindEscapeeToRecapture(
        const IEnclosureMapView& map, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol);

    /**
     * Zookeeper staff behaviour (StaffType::zookeeper, D-111). Keepers patrol footpaths like
     * security guards; when an enclosure in their patrol area runs low on food they walk to
     * its feed point, face the fence, play the feed animation and top up the stock. With no
     * feeding to do they go into pens through a gate to refill troughs below half (M11, D-2102)
     * or, with none, to clean up dung, and come back out (PeepState::tendingEnclosure, D-1409). The core reaches it through the
     * zookeeper's StaffTypeRegistry row (ZookeeperStaffType.cpp), using Staff's public API.
     */
    class ZookeeperBehaviour
    {
    public:
        // Staff::doPathFinding for a keeper. Same contract: false when a new destination was set.
        static bool doPathFinding(Staff& keeper);
        // Update for PeepState::feedingAnimals.
        static void updateFeeding(Staff& keeper);
        // Update for PeepState::tendingEnclosure.
        static void updateTending(Staff& keeper);

    private:
        static void startFeeding(Staff& keeper, Direction edge);
        // From a ground-level footpath, off toward an escapee to recapture it. True if it started.
        static bool tryStartRecapture(Staff& keeper);
        static void deliverFood(Staff& keeper);
    };
} // namespace OpenRCT2::Zoo
