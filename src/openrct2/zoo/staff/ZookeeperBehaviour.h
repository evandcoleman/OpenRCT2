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
#include "../encounter/EncounterState.h"
#include "PenVisit.h"

#include "KeeperClaims.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace OpenRCT2
{
    struct GameState_t;
    struct Staff;
}

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;
    class IEnclosureMapView;
    struct EnclosureDung;
    struct ViewEdge;

    // Where on a path tile a keeper stands to work a fence edge (indexed by the edge it faces): a few units from the
    // fenced edge, mid-edge (same spots the handyman uses to water a neighbouring flower bed). Feeding and hosting an
    // encounter use it; an encounter queue's four slots sit either side of it.
    inline constexpr CoordsXY kFenceSpotOffsets[kNumOrthogonalDirections] = {
        { 3, 16 },
        { 16, 29 },
        { 29, 16 },
        { 16, 3 },
    };
    inline constexpr int32_t kFenceSpotTolerance = 3;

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
     * distance to the feed point, lowest id on a tie. nullopt when none needs food. `isOpen` drops enclosures another
     * keeper is already feeding (D-3521).
     */
    std::optional<EnclosureId> FindEnclosureToFeed(
        const EnclosureRegistry& enclosures, std::span<const EnclosureHeadcount> headcounts,
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol,
        const PenOpen& isOpen = {});

    /**
     * The tiles of `pen` a keeper can walk to on dry land from the inside of any of its gates that do not open onto water
     * (D-3590, D-3595): no flooded tile, no trough, no low track.
     */
    std::vector<TileCoordsXY> KeeperWalkableTiles(const Enclosure& pen, const IEnclosureMapView& map);

    /**
     * The troughs of `pen` below kRefillBelowDrinks that a keeper can stand beside: the tile an animal drinks from is
     * among KeeperWalkableTiles. A trough on an island or across a stream is no refill job (D-3595 review): it would
     * send the keeper in again and again.
     */
    std::vector<TroughLevel> LowTroughsKeepersCanReach(
        const Enclosure& pen, const IEnclosureMapView& map, std::span<const TroughLevel> troughs);

    /**
     * Dung per enclosure as CountDungByEnclosure counts it, less the piles a keeper cannot walk to on dry land from any
     * of the pen's gates (an island in a pond; D-3590). Cleaning is chosen by this count, so a pile no keeper can reach
     * does not keep sending them in.
     */
    std::vector<EnclosureDung> CountDungKeepersCanReach(const EnclosureRegistry& enclosures);

    /**
     * The gate a keeper standing on `keeperTile` should go in by to clean: a gate (path side in
     * `inPatrol`) of an enclosure with dung, nearest by tile distance to its path tile, the first
     * in enclosure and gate order on a tie. nullopt when no reachable pen needs cleaning (D-1409). `isOpen` drops pens
     * that have all the keepers their work needs (D-3521).
     */
    std::optional<ViewEdge> FindGateToClean(
        const EnclosureRegistry& enclosures, std::span<const EnclosureDung> dung, const TileCoordsXY& keeperTile,
        const std::function<bool(const TileCoordsXY&)>& inPatrol, const PenOpen& isOpen = {});

    /**
     * The gate a keeper standing on `keeperTile` should go in by to refill: a gate (path side in `inPatrol`) of an
     * enclosure holding a trough below kRefillBelowDrinks in `troughs` (ZooState::troughLevels), nearest by tile
     * distance to its path tile, the first in enclosure and gate order on a tie, and with a low trough a keeper can reach
     * (LowTroughsKeepersCanReach, read through `map`). A pen with no gate cannot be refilled. nullopt when no
     * reachable pen needs water (M11, D-2102). `isOpen` as for FindGateToClean (D-3521).
     */
    std::optional<ViewEdge> FindGateToRefill(
        const EnclosureRegistry& enclosures, std::span<const TroughLevel> troughs, const IEnclosureMapView& map,
        const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol, const PenOpen& isOpen = {});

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
     * The encounter kiosk a keeper standing on `keeperTile` should go and host (M23, D-3309): one with guests queued, no
     * session running, no living host (a keeper that is not hosting, or is gone, does not count), not resting after a
     * full stint (D-3337), whose hatch is still on a pen with an open kiosk, with its path tile in `inPatrol`.
     * Nearest by tile distance to its path tile, the lowest key on a tie; the first of those `canReach` accepts, so a
     * kiosk the keeper cannot walk to is passed over. nullopt when none qualifies. Draws no ScenarioRand.
     */
    std::optional<KioskKey> FindKioskToHost(
        GameState_t& gameState, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol,
        const std::function<bool(const TileCoordsXYZ&)>& canReach);

    // A keeper takes this long over each tank that needs service (M24, D-3409).
    constexpr uint32_t kServiceTicksPerTank = 160;

    /**
     * The aquarium a keeper standing on `keeperTile` should service (M24, D-3409): one with a tank that NeedsService, no
     * keeper already inside servicing it, an entrance whose path tile `inPatrol` accepts. Nearest by tile distance to
     * that path tile, the lowest ride id on a tie; the first of those `canReach` accepts. nullopt when none qualifies.
     * `isClaimed` drops an aquarium whose door path tile another keeper is already walking to (D-3525). Draws no
     * ScenarioRand.
     */
    std::optional<RideId> FindAquariumToService(
        GameState_t& gameState, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol,
        const std::function<bool(const TileCoordsXYZ&)>& canReach,
        const std::function<bool(const TileCoordsXYZ&)>& isClaimed = {});

    /**
     * Whether the record's host is a living keeper in PeepState::hostingEncounter standing at its keeper spot, and its
     * stint has a session left. The condition for step 11 to start a session.
     */
    [[nodiscard]] bool IsHostReady(GameState_t& gameState, const KioskRecord& record);

    /**
     * A hosted session at the kiosk ended (served, or the guest sent away): one more in the host's stint (D-3337).
     * Does nothing when the kiosk has no record.
     */
    void CountHostedSession(GameState_t& gameState, const KioskKey& key);

    /**
     * The kiosk loses its host, for abort paths (D-3337): the record's host is cleared (a full stint starts the kiosk's
     * rest, any other stint ends) and a keeper still in PeepState::hostingEncounter goes back to normal behaviour where
     * it stands, with no move. Does nothing when the kiosk has no record or no host.
     */
    void ReleaseHost(GameState_t& gameState, const KioskKey& key);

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
        // Update for PeepState::hostingEncounter (D-3309): walks to the keeper spot, holds it facing the pen, and
        // leaves cleanly when the kiosk loses its queue, hatch or pen or something outranks hosting.
        static void updateHosting(Staff& keeper);
        // Update for PeepState::servicingTanks (M24, D-3409): walks to the entrance side of the path tile, goes in
        // (hidden), services each tank in need in kServiceTicksPerTank, and comes out where it went in. A keeper no
        // record lists comes out at once.
        static void updateServicing(Staff& keeper);

    private:
        static void startFeeding(Staff& keeper, Direction edge);
        // Off toward a kiosk to host, or into hostingEncounter when already on its path tile. Same contract as
        // doPathFinding.
        static bool goToKiosk(Staff& keeper, const TileCoordsXYZ& here, const KioskKey& key);
        // Off toward an aquarium's entrance, or into servicingTanks when already on its path tile. Same contract as
        // doPathFinding.
        static bool goToAquarium(Staff& keeper, const TileCoordsXYZ& here, RideId ride);
        // Whether anything that outranks hosting (recapture, feed, refill) is waiting for this keeper.
        static bool hasHigherPriorityWork(Staff& keeper);
        // The escapee this keeper would recapture from where it stands, if it could start now.
        static std::optional<Recapture> findRecaptureJob(const Staff& keeper);
        // From a ground-level footpath, off toward an escapee to recapture it. True if it started.
        static bool tryStartRecapture(Staff& keeper);
        static void deliverFood(Staff& keeper);
    };
} // namespace OpenRCT2::Zoo
