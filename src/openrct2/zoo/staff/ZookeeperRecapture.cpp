/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The zookeeper's recapture (M11, D-2107, D-2111, D-2112). From a footpath at ground level the keeper walks off the
// path toward an escapee (task5), aims a dart within kDartRangeTiles (task6, no projectile), walks up to the
// sedated animal and leads it along a route to its home pen's gate (task7). Through the gate, one tile further
// in, the animal is let go and the pens are recomputed, which houses it again; the keeper walks out through
// PenVisit. Any abort lets the animal go where it stands and walks the keeper back to a path.

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../care/RecaptureRoute.h"
#include "../enclosure/EnclosureMapView.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"
#include "ZookeeperBehaviour.h"
#include "ZookeeperTasks.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        using PenVisit::Step;

        constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

        // task5's counter: walking up to the animal, before and after the dart, or back to a path after an abort.
        constexpr uint8_t kApproaching = 0;
        constexpr uint8_t kSedatedApproach = 1;
        constexpr uint8_t kReturning = 2;
        // task7's counter: leading it outside, crossing the gate, inside the pen.
        constexpr uint8_t kLeadOutside = 0;
        constexpr uint8_t kLeadCrossing = 1;
        constexpr uint8_t kLeadInside = 2;

        TileCoordsXY TileOfAnimal(const Animal& animal)
        {
            return TileCoordsXY{ CoordsXY{ animal.x, animal.y } };
        }

        int32_t Distance(const TileCoordsXY& a, const TileCoordsXY& b)
        {
            return std::abs(a.x - b.x) + std::abs(a.y - b.y);
        }

        uint8_t StrengthOf(const Animal& animal)
        {
            const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
            return species == nullptr ? kMinAnimalBarrierStrength : species->getSpecies().habitat.barrierStrength;
        }

        bool OnGroundPath(const IEnclosureMapView& map, const TileCoordsXY& tile)
        {
            const auto pathZ = map.contents(tile).lowestPathZ;
            return pathZ.has_value() && *pathZ == map.surfaceZ(tile);
        }

        bool InTiles(const std::vector<TileCoordsXY>& tiles, const TileCoordsXY& tile)
        {
            return std::binary_search(tiles.begin(), tiles.end(), tile, TileOrder{});
        }

        // Its home pen, unless another species lives there now (D-2111).
        std::optional<HomePen> HomeOf(const Animal& animal, const IEnclosureMapView& map)
        {
            if (animal.homeTile == kUnknownHomeTile)
                return std::nullopt;
            auto home = FindHomePen(map, animal.homeTile, StrengthOf(animal), TileOfAnimal(animal));
            if (!home.has_value())
                return std::nullopt;
            for (const auto* other : EntityList<Animal>())
            {
                if (other->speciesIndex != animal.speciesIndex && other->isHoused() && InTiles(home->tiles, TileOfAnimal(*other)))
                    return std::nullopt;
            }
            return home;
        }

        Animal* Claimed(const Staff& keeper)
        {
            for (auto* animal : EntityList<Animal>())
                if (animal->carerId == keeper.id)
                    return animal;
            return nullptr;
        }

        void StepTo(Staff& keeper, const TileCoordsXY& tile)
        {
            PenVisit::SetNextTile(keeper, tile, std::nullopt);
            keeper.setDestination(PenVisit::CentreOf(tile), 0);
        }

        // One tick of walking over the ground; false once at the destination.
        bool Walk(Staff& keeper)
        {
            if (auto loc = keeper.updateAction(); loc.has_value())
            {
                keeper.moveTo({ *loc, WalkingZ(*loc) });
                return true;
            }
            return false;
        }

        void Face(Staff& keeper, const TileCoordsXY& here, const TileCoordsXY& there)
        {
            const auto dx = there.x - here.x;
            const auto dy = there.y - here.y;
            Direction direction{};
            if (std::abs(dx) >= std::abs(dy))
                direction = dx < 0 ? 0 : 2;
            else
                direction = dy > 0 ? 1 : 3;
            keeper.orientation = direction << 3;
        }

        // The aim: the watchRide pose held on its first frame (D-2112).
        void Aim(Staff& keeper)
        {
            keeper.animationType = PeepAnimationType::watchRide;
            keeper.animationFrameNum = 0;
            keeper.animationImageIdOffset = 0;
            keeper.invalidate();
            keeper.updateSpriteBoundingBox();
            keeper.invalidate();
        }

        void StopAiming(Staff& keeper)
        {
            keeper.action = PeepActionType::walking;
            keeper.updateCurrentAnimationType();
        }

        // The animal goes loose again where it stands; the keeper heads back to a footpath.
        void Abort(Staff& keeper)
        {
            if (auto* animal = Claimed(keeper))
                animal->releaseFromCarer();
            StopAiming(keeper);
            PenVisit::SetStep(keeper, Step::task5);
            PenVisit::SetCounter(keeper, kReturning);
        }

        void ReturnToPath(Staff& keeper, const IEnclosureMapView& map, const TileCoordsXY& here)
        {
            if (OnGroundPath(map, here))
            {
                PenVisit::SetNextTile(keeper, here, map.contents(here).lowestPathZ);
                PenVisit::Release(keeper);
                return;
            }
            const auto route = RouteToNearest(
                map, here, [&map](const TileCoordsXY& tile) { return OnGroundPath(map, tile); }, kMinAnimalBarrierStrength);
            if (!route.has_value())
            {
                PenVisit::PlaceOnNearestPath(keeper);
                return;
            }
            StepTo(keeper, route->front());
        }

        void UpdateApproach(Staff& keeper)
        {
            if (Walk(keeper))
                return;
            const EnclosureMapView map;
            const auto here = PenVisit::TileOf(keeper);
            const auto phase = PenVisit::Counter(keeper);
            if (phase == kReturning)
            {
                ReturnToPath(keeper, map, here);
                return;
            }
            auto* animal = Claimed(keeper);
            const auto home = animal != nullptr && !animal->isHoused() ? HomeOf(*animal, map) : std::nullopt;
            if (!home.has_value())
            {
                Abort(keeper);
                return;
            }
            PenVisit::SetExitGate(keeper, home->gate);
            const auto target = TileOfAnimal(*animal);
            if (phase == kApproaching && Distance(here, target) <= kDartRangeTiles)
            {
                Face(keeper, here, target);
                Aim(keeper);
                PenVisit::SetStep(keeper, Step::task6);
                PenVisit::SetCounter(keeper, kDartAimTicks);
                return;
            }
            const auto route = RecaptureRoute(map, here, target, kMinAnimalBarrierStrength);
            if (!route.has_value())
            {
                Abort(keeper);
                return;
            }
            if (phase == kSedatedApproach && route->size() <= 1)
            {
                // Beside it (or on its tile): lead it from here.
                animal->startLed();
                PenVisit::SetStep(keeper, Step::task7);
                PenVisit::SetCounter(keeper, kLeadOutside);
                return;
            }
            StepTo(keeper, route->front());
        }

        void UpdateAim(Staff& keeper)
        {
            if (const auto left = PenVisit::Counter(keeper); left > 0)
            {
                PenVisit::SetCounter(keeper, left - 1);
                return;
            }
            StopAiming(keeper);
            auto* animal = Claimed(keeper);
            if (animal == nullptr || animal->isHoused())
            {
                Abort(keeper);
                return;
            }
            animal->sedate();
            PenVisit::SetStep(keeper, Step::task5);
            PenVisit::SetCounter(keeper, kSedatedApproach);
        }

        // A tile of the pen next to the first one in (straight on first), so the animal can step off the gate.
        std::optional<TileCoordsXY> TilePastGate(const IEnclosureMapView& map, const HomePen& home)
        {
            const auto inside = PenVisit::InsideOf(home.gate);
            // The gate's edge points from its path tile into the pen.
            const auto straight = home.gate.edge;
            for (const auto d : { straight, static_cast<Direction>((straight + 1) & 3), static_cast<Direction>((straight + 3) & 3) })
            {
                const auto next = inside + kStep[d];
                if (InTiles(home.tiles, next) && !IsEdgeBlocked(map, inside, d))
                    return next;
            }
            return std::nullopt;
        }

        void LetGoHome(Staff& keeper, Animal& animal)
        {
            animal.releaseHome();
            auto& zoo = GetZooState(getGameState());
            zoo.enclosuresDirty = true;
            zoo.careTotals.recaptures++;
            // PenVisit walks the keeper back to the gate and out.
            PenVisit::SetStep(keeper, Step::walking);
        }

        void LeadInside(Staff& keeper, Animal& animal, const TileCoordsXY& here, const ViewEdge& gate)
        {
            const auto inside = PenVisit::InsideOf(gate);
            if (here != inside)
            {
                LetGoHome(keeper, animal);
                return;
            }
            const EnclosureMapView map;
            const auto home = HomeOf(animal, map);
            const auto next = home.has_value() ? TilePastGate(map, *home) : std::nullopt;
            if (!next.has_value())
            {
                // The pen changed under them: the animal stays loose at the gate and the keeper walks out.
                animal.releaseFromCarer();
                PenVisit::SetStep(keeper, Step::walking);
                return;
            }
            animal.leadTo(PenVisit::CentreOf(here));
            StepTo(keeper, *next);
        }

        void UpdateCrossing(Staff& keeper, const ViewEdge& gate)
        {
            const TileCoordsXY pathTile{ gate.pathTile.x, gate.pathTile.y };
            const auto inside = PenVisit::InsideOf(gate);
            if (auto loc = keeper.updateAction(); loc.has_value())
            {
                keeper.moveTo({ *loc, PenVisit::CrossingZ(*loc, pathTile, gate.pathTile.z * kCoordsZStep, inside) });
                return;
            }
            PenVisit::SetNextTile(keeper, inside, std::nullopt);
            PenVisit::SetCounter(keeper, kLeadInside);
        }

        void UpdateLead(Staff& keeper)
        {
            const auto phase = PenVisit::Counter(keeper);
            const auto gate = PenVisit::ExitGate(keeper);
            if (phase == kLeadCrossing && gate.has_value())
            {
                UpdateCrossing(keeper, *gate);
                return;
            }
            if (Walk(keeper))
                return;
            auto* animal = Claimed(keeper);
            if (animal == nullptr || animal->state != AnimalState::led || !gate.has_value())
            {
                if (animal != nullptr)
                    animal->releaseFromCarer();
                if (phase == kLeadInside)
                    PenVisit::SetStep(keeper, Step::walking);
                else
                    Abort(keeper);
                return;
            }
            // The keeper waits for the animal to come up behind it.
            if (!animal->hasReachedLeadTarget())
                return;
            const auto here = PenVisit::TileOf(keeper);
            if (phase == kLeadInside)
            {
                LeadInside(keeper, *animal, here, *gate);
                return;
            }
            const EnclosureMapView map;
            const auto home = HomeOf(*animal, map);
            if (!home.has_value())
            {
                Abort(keeper);
                return;
            }
            PenVisit::SetExitGate(keeper, home->gate);
            const TileCoordsXY pathTile{ home->gate.pathTile.x, home->gate.pathTile.y };
            animal->leadTo(PenVisit::CentreOf(here));
            if (here == pathTile)
            {
                PenVisit::SetCounter(keeper, kLeadCrossing);
                keeper.setDestination(PenVisit::CentreOf(PenVisit::InsideOf(home->gate)), 0);
                return;
            }
            const auto route = RecaptureRoute(map, here, pathTile, kMinAnimalBarrierStrength);
            if (!route.has_value() || route->empty())
            {
                Abort(keeper);
                return;
            }
            StepTo(keeper, route->front());
        }

        void UpdateOwnStep(Staff& keeper)
        {
            keeper.staffMowingTimeout = 0;
            switch (PenVisit::StepOf(keeper))
            {
                case Step::task5:
                    UpdateApproach(keeper);
                    break;
                case Step::task6:
                    UpdateAim(keeper);
                    break;
                default:
                    UpdateLead(keeper);
                    break;
            }
        }
    } // namespace

    const PenVisit::Task& RecaptureTask()
    {
        static const PenVisit::Task task{
            .workHere = [](Staff&, const Enclosure&, const TileCoordsXY&) -> std::optional<Direction> { return std::nullopt; },
            .goal = [](Staff&, const Enclosure&, const TileCoordsXY&) -> std::optional<TileCoordsXY> { return std::nullopt; },
            .giveUp = [](Staff&) {},
            .finishWork = [](Staff&, const TileCoordsXY&) {},
            .updateOwnStep = UpdateOwnStep,
        };
        return task;
    }

    std::optional<Recapture> FindEscapeeToRecapture(
        const IEnclosureMapView& map, const TileCoordsXY& keeperTile, const std::function<bool(const TileCoordsXY&)>& inPatrol)
    {
        // Nearest first (entity order on a tie), checked in that order: the home and the routes cost a search each.
        std::vector<std::pair<int32_t, Animal*>> loose;
        for (auto* animal : EntityList<Animal>())
        {
            // A held animal is in a player's hand, not loose in the park (D-3484).
            if (animal->state != AnimalState::unhoused || animal->isHeld() || !animal->carerId.IsNull()
                || animal->homeTile == kUnknownHomeTile)
                continue;
            const auto distance = Distance(keeperTile, TileOfAnimal(*animal));
            if (distance <= kRecaptureRadiusTiles)
                loose.emplace_back(distance, animal);
        }
        std::stable_sort(loose.begin(), loose.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [distance, animal] : loose)
        {
            const auto home = HomeOf(*animal, map);
            if (!home.has_value())
                continue;
            const TileCoordsXY gateTile{ home->gate.pathTile.x, home->gate.pathTile.y };
            const auto tile = TileOfAnimal(*animal);
            // A keeper with a patrol takes an escapee in it, or one whose home gate is (D-2107).
            if (!inPatrol(tile) && !inPatrol(gateTile))
                continue;
            if (RecaptureRoute(map, keeperTile, tile, kMinAnimalBarrierStrength).has_value())
                return Recapture{ animal->id, home->gate };
        }
        return std::nullopt;
    }

    std::optional<Recapture> ZookeeperBehaviour::findRecaptureJob(const Staff& keeper)
    {
        const EnclosureMapView map;
        const TileCoordsXY here{ keeper.nextLoc };
        // Off the path only from a footpath at ground level, so the step down is not a jump.
        if (!OnGroundPath(map, here) || keeper.nextLoc.z != map.surfaceZ(here))
            return std::nullopt;
        return FindEscapeeToRecapture(
            map, here, [&keeper](const TileCoordsXY& tile) { return keeper.isLocationInPatrol(tile.toCoordsXY()); });
    }

    bool ZookeeperBehaviour::tryStartRecapture(Staff& keeper)
    {
        const TileCoordsXY here{ keeper.nextLoc };
        const auto job = findRecaptureJob(keeper);
        if (!job.has_value())
            return false;
        auto* animal = getGameState().entities.getEntity<Animal>(job->animal);
        if (animal == nullptr)
            return false;
        animal->carerId = keeper.id;
        PenVisit::Begin(keeper, PenVisit::TaskKind::recapture, Step::task5);
        PenVisit::SetExitGate(keeper, job->homeGate);
        // To the middle of this tile first, then off the path.
        keeper.setDestination(PenVisit::CentreOf(here), 0);
        return true;
    }
} // namespace OpenRCT2::Zoo
