/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Animal.h"

#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../scenario/Scenario.h"
#include "../../world/Map.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../welfare/Habitat.h"
#include "AnimalRoute.h"
#include "FlightPath.h"
#include "EscapeTerrain.h"
#include "FootingLane.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <vector>

namespace OpenRCT2
{
    template<>
    bool EntityBase::is<Zoo::Animal>() const
    {
        return type == EntityType::animal;
    }
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    std::string_view AnimalStateName(AnimalState state)
    {
        switch (state)
        {
            case AnimalState::idle:
                return "idle";
            case AnimalState::roaming:
                return "roaming";
            case AnimalState::goingToFood:
                return "goingToFood";
            case AnimalState::eating:
                return "eating";
            case AnimalState::unhoused:
                return "unhoused";
            case AnimalState::goingToWater:
                return "goingToWater";
            case AnimalState::drinking:
                return "drinking";
            case AnimalState::sedated:
                return "sedated";
            case AnimalState::led:
                return "led";
            case AnimalState::beingTreated:
                return "beingTreated";
            case AnimalState::flying:
                return "flying";
            case AnimalState::goingToGuest:
                return "goingToGuest";
            case AnimalState::meeting:
                return "meeting";
            case AnimalState::count:
                break;
        }
        return "unknown";
    }

    namespace
    {
        constexpr uint8_t kTicksPerFrame = 4;
        constexpr uint16_t kMinIdleTicks = 32;
        constexpr uint16_t kIdleTicksRange = 160;
        // Roaming targets stay this far inside the tile centre so animals keep off fences.
        constexpr int32_t kRoamOffsetRange = 16; // offsets in [-8, 7]
        constexpr int32_t kRoamOffsetBias = kRoamOffsetRange / 2;
        constexpr uint32_t kNeedsPeriodMask = 127; // needs update every 128 ticks
        constexpr uint8_t kMealAnimationLoops = 2;
        // Animals eat a quarter tile in from the fence, facing the keeper's path.
        constexpr int32_t kFeedSpotInset = 4;
        // A hungry animal that cannot reach its feed point waits this long before trying again.
        constexpr uint16_t kFeedRetryTicks = 256;
        constexpr TileCoordsXY kNoRoute{ -1, -1 };
        constexpr uint8_t kDrinkAnimationLoops = 1;
        // An escaped animal picks somewhere within this many tiles of where it stands (D-1006).
        constexpr int32_t kEscapeRadiusTiles = 3;
        // Wandering (D-2703): hops last about this long at the amble, never more than three tiles, then a pause of
        // 6-15 s, standing or grazing.
        constexpr uint32_t kHopTicks = 320;
        constexpr int32_t kMaxHopTiles = 3;
        constexpr uint16_t kMinPauseTicks = 240;
        constexpr uint16_t kPauseTicksRange = 360;

        uint8_t Decay(uint8_t value, uint8_t amount)
        {
            return value > amount ? static_cast<uint8_t>(value - amount) : 0;
        }

        int32_t TileDistance(const TileCoordsXY& a, const TileCoordsXY& b)
        {
            return std::abs(a.x - b.x) + std::abs(a.y - b.y);
        }

        // The drink point nearest `from` (tile distance), first in habitat order on a tie: troughs and, for a swimmer or
        // wader, the flooded tiles in habitat order; a dry walker's bank spots follow.
        const DrinkPoint* NearestDrinkPoint(
            const EnclosureHabitat& habitat, const IEnclosureMapView& map, const TileCoordsXY& from, WaterAccess access)
        {
            const DrinkPoint* best = nullptr;
            int32_t bestDistance = std::numeric_limits<int32_t>::max();
            const auto consider = [&](const DrinkPoint& point) {
                const auto distance = TileDistance(from, TileCoordsXY{ point.spot });
                if (distance < bestDistance)
                {
                    best = &point;
                    bestDistance = distance;
                }
            };
            // A trough anywhere; a flooded tile from inside it when the walker may stand in it (a swimmer anywhere, a
            // wader in the shallows); a `dry` walker, and a wader at a deep tile, drink from the bank instead (D-3590).
            const auto mayStandIn = [&](const DrinkPoint& point) {
                return !WaterRefuses(access, map.contents(point.source).waterDepth);
            };
            for (const auto& point : habitat.drinkPoints)
                if (point.isTrough || mayStandIn(point))
                    consider(point);
            for (const auto& point : habitat.shorePoints)
                if (!mayStandIn(point))
                    consider(point);
            return best;
        }

        const DrinkPoint* DrinkPointAt(const EnclosureHabitat* habitat, const CoordsXY& spot)
        {
            if (habitat == nullptr)
                return nullptr;
            const auto matches = [&spot](const DrinkPoint& p) { return p.spot == spot; };
            if (const auto it = std::find_if(habitat->drinkPoints.begin(), habitat->drinkPoints.end(), matches);
                it != habitat->drinkPoints.end())
                return &*it;
            const auto shore = std::find_if(habitat->shorePoints.begin(), habitat->shorePoints.end(), matches);
            return shore == habitat->shorePoints.end() ? nullptr : &*shore;
        }

        // Engine directions: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        Direction DirectionOfStep(int32_t dx, int32_t dy)
        {
            if (dx != 0)
                return dx < 0 ? 0 : 2;
            return dy > 0 ? 1 : 3;
        }

        int32_t ClampStep(int32_t delta, int32_t maxStep)
        {
            return std::clamp(delta, -maxStep, maxStep);
        }

        // Where an animal stands to eat: on the enclosure tile behind the feed point's fence
        // edge, a quarter tile from the fence.
        CoordsXY FeedSpot(const ViewEdge& feedPoint)
        {
            const auto pathTile = TileCoordsXY(feedPoint.pathTile).toCoordsXY();
            const auto feedTile = pathTile + CoordsDirectionDelta[feedPoint.edge];
            return feedTile.toTileCentre() + CoordsDirectionDelta[DirectionReverse(feedPoint.edge)] / kFeedSpotInset;
        }

        // Whether an animal of `access` may stand on `tile`: no trough on it, no water it refuses (D-3590, D-3595).
        bool Standable(const IEnclosureMapView& map, const TileCoordsXY& tile, WaterAccess access)
        {
            const auto contents = map.contents(tile);
            return !contents.hasTrough && !WaterRefuses(access, contents.waterDepth);
        }

        // Where this animal eats: the feed point's own spot when it can stand on that tile; when a trough or water it
        // may not enter holds it, a tile beside it (first in direction order, inside the enclosure, open across the edge
        // and standable), so a feed spot never starves the pen (D-3595 review). With none, the feed point's own spot.
        CoordsXY FeedStand(const AnimalEnvironment& env, const Enclosure& home)
        {
            const auto spot = FeedSpot(*home.feedPoint);
            const auto access = env.species->getSpecies().waterAccess();
            const TileCoordsXY feedTile{ spot };
            if (Standable(env.map, feedTile, access))
                return spot;
            for (Direction d = 0; d < kNumOrthogonalDirections; d++)
            {
                const auto next = feedTile + TileDirectionDelta[d];
                if (TileInEnclosure(home, next) && !IsEdgeBlocked(env.map, feedTile, d) && Standable(env.map, next, access))
                    return next.toCoordsXY().toTileCentre();
            }
            return spot;
        }

        uint8_t SaturatingAdd(uint8_t value, uint8_t amount)
        {
            return static_cast<uint8_t>(std::min<int32_t>(value + amount, Animal::kMaxNeed));
        }

        // The sprite view 0-3 for a paint image direction (0-31).
        uint8_t ViewFor(int32_t imageDirection)
        {
            return static_cast<uint8_t>((imageDirection >> 3) & 3);
        }
    } // namespace

    Animal* Animal::create(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure)
    {
        auto* animal = spawn(gameState, position, species, enclosure);
        if (animal == nullptr)
            return nullptr;
        animal->startIdle();
        return animal;
    }

    Animal* Animal::createNewborn(GameState_t& gameState, const Animal& mother)
    {
        auto* animal = spawn(gameState, mother.getLocation(), mother.speciesIndex, mother.enclosure);
        if (animal == nullptr)
            return nullptr;
        animal->orientation = mother.orientation;
        animal->flags |= kFlagBornHere;
        animal->setState(AnimalState::idle, kMinIdleTicks);
        animal->setAnimation(AnimalAnimation::idle);
        return animal;
    }

    Animal* Animal::spawn(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure)
    {
        auto* animal = gameState.entities.createEntity<Animal>();
        if (animal == nullptr)
            return nullptr;

        animal->spriteData.width = 24;
        animal->spriteData.heightMin = 8;
        animal->spriteData.heightMax = 24;
        animal->speciesIndex = species;
        animal->enclosure = enclosure;
        animal->subState = 0;
        animal->anim = AnimalAnimation::idle;
        animal->frame = 0;
        animal->frameTimer = 0;
        animal->moveRemainder = 0;
        animal->strideProgress = 0;
        animal->clearFlight();
        animal->destination = position;
        animal->fullness = kMaxNeed;
        animal->thirst = kMaxNeed;
        animal->space = kMaxNeed;
        animal->enrichment = kMaxNeed;
        animal->welfare = kMaxNeed;
        animal->flags = 0;
        animal->birthDate = gameState.date.GetMonthsElapsed();
        animal->nameIndex = 0;
        animal->orientation = 0;
        animal->routeFrom = kNoRoute;
        animal->routeDirection = 0;
        animal->feedRetryTimer = 0;
        animal->health = kMaxNeed;
        animal->habitat = kMaxNeed;
        animal->social = kMaxNeed;
        animal->clearLifecycle();
        animal->clearCare();
        animal->clearEncounters();
        animal->state = AnimalState::idle;
        animal->stateTimer = 0;
        animal->moveTo(position);
        return animal;
    }

    void Animal::remove(GameState_t& gameState)
    {
        invalidate();
        gameState.entities.entityRemove(this);
    }

    // The desync snapshot, and with it the game-state checksum. The walk's sub-unit remainder and stride progress
    // (M17) stay out, so a park's checksum at load is unchanged (ZooFormatPin); any divergence in them reaches the
    // position, which is in, once the remainder carries a whole unit: within about 25 ticks at the slowest gait (the
    // giant tortoise's amble). Both are saved in the zoo chunk.
    void Animal::serialise(DataSerialiser& stream)
    {
        EntityBase::serialise(stream);
        stream << speciesIndex << enclosure << state << subState << anim << frame << frameTimer << destination << stateTimer
               << fullness << thirst << space << enrichment << welfare << flags << birthDate << nameIndex << routeFrom
               << routeDirection << feedRetryTimer << health << habitat << social << sex << litter << ageDays
               << lifespanDays << pregnancyDays << breedCooldownDays << condition << conditionDays << carerId << homeTile
               << escapedDays;
    }

    void Animal::clearLifecycle()
    {
        sex = AnimalSex::female;
        litter = 0;
        ageDays = 0;
        lifespanDays = 0;
        pregnancyDays = 0;
        breedCooldownDays = 0;
    }

    void Animal::clearCare()
    {
        condition = AnimalCondition::none;
        conditionDays = 0;
        carerId = EntityId::GetNull();
        homeTile = kUnknownHomeTile;
        escapedDays = 0;
    }

    void Animal::releaseFromCarer()
    {
        carerId = EntityId::GetNull();
        if (state == AnimalState::sedated || state == AnimalState::led)
        {
            setState(AnimalState::unhoused, 0);
            setAnimation(AnimalAnimation::idle);
            routeFrom = kNoRoute;
        }
        else if (state == AnimalState::beingTreated)
        {
            setState(AnimalState::idle, kMinIdleTicks);
            setAnimation(AnimalAnimation::idle);
        }
    }

    void Animal::holdForTreatment(Direction facing)
    {
        setState(AnimalState::beingTreated, 0);
        setAnimation(AnimalAnimation::idle);
        routeFrom = kNoRoute;
        orientation = (facing & 3) << 3;
        invalidate();
    }

    void Animal::sedate()
    {
        setState(AnimalState::sedated, 0);
        setAnimation(AnimalAnimation::idle);
        frame = 0;
        routeFrom = kNoRoute;
        destination = { x, y };
        invalidate();
    }

    void Animal::startLed()
    {
        setState(AnimalState::led, 0);
        // First to the centre of its own tile, so the keeper waits for it there and the lead runs centre to centre:
        // at its walk gait an animal lags its keeper by up to a tile, and from an off-centre start it would drift
        // further (M17).
        destination = CoordsXY{ x, y }.toTileCentre();
    }

    void Animal::leadTo(const CoordsXY& target)
    {
        destination = target;
    }

    bool Animal::hasReachedLeadTarget() const
    {
        return x == destination.x && y == destination.y;
    }

    void Animal::releaseHome()
    {
        carerId = EntityId::GetNull();
        setState(AnimalState::idle, kMinIdleTicks);
        setAnimation(AnimalAnimation::idle);
        routeFrom = kNoRoute;
    }

    void Animal::goToEncounter(const CoordsXY& spot)
    {
        destination = spot;
        routeFrom = kNoRoute;
        setState(AnimalState::goingToGuest, 0);
        setAnimation(AnimalAnimation::walk);
    }

    void Animal::startEncounter(Direction facing, bool isFeeding)
    {
        setState(AnimalState::meeting, 0);
        setAnimation(isFeeding ? AnimalAnimation::eat : AnimalAnimation::idle);
        orientation = (facing & 3) << 3;
        invalidate();
    }

    void Animal::endEncounter()
    {
        // Where it stands: the ordinary idle takes over, so it ambles off from here (no teleport, no random draw).
        setState(AnimalState::idle, kMinIdleTicks);
        setAnimation(AnimalAnimation::idle);
        routeFrom = kNoRoute;
    }

    // The keeper only sets targets along tiles it has walked through, so the walk checks no barriers.
    void Animal::updateLed(const AnimalEnvironment& env)
    {
        if (x == destination.x && y == destination.y)
        {
            setAnimation(AnimalAnimation::idle);
            return;
        }
        setAnimation(AnimalAnimation::walk);
        stepToward(env, destination, false);
    }

    LifeStage Animal::lifeStage(const AnimalObject* species) const
    {
        if (species == nullptr || !species->getSpecies().lifecycle.has_value() || lifespanDays == 0)
            return LifeStage::adult;
        return StageFor(*species->getSpecies().lifecycle, ageDays, lifespanDays);
    }

    void Animal::sanitiseLoaded(bool keepHeld)
    {
        // Not in the entities chunk: the zoo chunk (schema 3+, 4+) restores them afterwards; older parks start content.
        health = kMaxNeed;
        habitat = kMaxNeed;
        social = kMaxNeed;
        // Unset until the zoo chunk (schema 7) restores it; older parks get young adults on post-load (D-1903).
        clearLifecycle();
        // Restored by the zoo chunk (schema 8); older parks load healthy (D-2104).
        clearCare();
        // Restored by the zoo chunk (schema 9); older parks start a fresh stride (D-2706).
        moveRemainder = 0;
        strideProgress = 0;
        if (state >= AnimalState::count || anim >= AnimalAnimation::count)
        {
            setState(AnimalState::idle, kMinIdleTicks);
            anim = AnimalAnimation::idle;
            frame = 0;
            frameTimer = 0;
        }
        if (routeDirection >= std::size(CoordsDirectionDelta))
        {
            routeDirection = 0;
            routeFrom = kNoRoute;
        }
        // Restored by the zoo chunk (schema 10); older parks have nothing in flight (D-3109).
        clearFlight();
        // Restored by the zoo chunk (schema 11); older parks start with no encounters (D-3314).
        clearEncounters();
        // A pickup is the player's hand on the cursor, which a file can't carry: the animal is put back (D-3481). The map
        // a server sends a joining client is the exception (D-3486).
        if (!keepHeld)
            flags &= static_cast<uint8_t>(~kFlagHeld);
    }

    void Animal::clearFlight()
    {
        flightFrom = {};
        flightTo = {};
        flightCeiling = 0;
        flightStep = 0;
        flightSteps = 0;
        flightArc = 0;
        flightPurpose = AnimalState::idle;
    }

    bool Animal::hasValidFlight() const
    {
        return flightSteps > 0 && flightSteps <= kMaxFlightSteps && flightStep <= flightSteps && flightArc >= 0
            && flightArc <= kMaxFlightArc
            && (flightPurpose == AnimalState::roaming || flightPurpose == AnimalState::goingToFood
                || flightPurpose == AnimalState::goingToWater || flightPurpose == AnimalState::idle);
    }

    // Juveniles draw with the species' juvenile set when it has one (D-1907); the frame index carries over.
    ImageIndex Animal::getImage(const AnimalObject& species, int32_t imageDirection) const
    {
        return species.getImage(anim, frame, ViewFor(imageDirection), lifeStage(&species));
    }

    uint32_t Animal::getRelativeImage(const AnimalObject& species, int32_t imageDirection) const
    {
        return species.getRelativeImage(anim, frame, ViewFor(imageDirection), lifeStage(&species));
    }

    void Animal::setState(AnimalState newState, uint16_t timer)
    {
        state = newState;
        subState = 0;
        stateTimer = timer;
    }

    void Animal::setAnimation(AnimalAnimation animation)
    {
        if (anim == animation)
            return;
        anim = animation;
        frame = 0;
        frameTimer = 0;
        strideProgress = 0;
    }

    void Animal::advanceStride(const AnimalObject& species, uint32_t distance)
    {
        const auto frames = species.getFrameCount(AnimalAnimation::walk);
        if (anim != AnimalAnimation::walk || frames == 0)
            return;
        const auto perFrame = std::max<uint32_t>(1, species.getSpecies().walkStride / frames);
        strideProgress += distance;
        if (strideProgress < perFrame)
            return;
        frame = static_cast<uint8_t>((frame + strideProgress / perFrame) % frames);
        strideProgress %= perFrame;
        invalidate();
    }

    void Animal::updateAnimation(const AnimalObject& species)
    {
        // The walk cycle follows the ground covered instead (advanceStride, D-2702).
        if (anim == AnimalAnimation::walk)
            return;
        if (++frameTimer < kTicksPerFrame)
            return;
        frameTimer = 0;
        const auto frames = species.getFrameCount(anim);
        frame = frames == 0 ? 0 : static_cast<uint8_t>((frame + 1) % frames);
        invalidate();
    }

    void Animal::startIdle()
    {
        setState(AnimalState::idle, static_cast<uint16_t>(kMinIdleTicks + ScenarioRandMax(kIdleTicksRange)));
        setAnimation(AnimalAnimation::idle);
    }

    void Animal::startPause(const AnimalObject& species)
    {
        setState(AnimalState::idle, static_cast<uint16_t>(kMinPauseTicks + ScenarioRandMax(kPauseTicksRange)));
        const bool graze = species.getFrameCount(AnimalAnimation::eat) > 0 && ScenarioRandMax(2) == 0;
        setAnimation(graze ? AnimalAnimation::eat : AnimalAnimation::idle);
    }

    uint32_t Animal::gaitSpeed(const AnimalSpecies& species) const
    {
        // In deep water a swimmer moves at its swim gait whatever it is doing (M21, D-3108).
        if (anim == AnimalAnimation::swim && species.canSwim())
            return species.gaits.swim;
        switch (state)
        {
            case AnimalState::roaming:
                return species.gaits.amble;
            case AnimalState::unhoused:
                return species.gaits.run;
            default:
                return species.gaits.walk;
        }
    }

    namespace
    {
        int32_t WaterDepthOn(const AnimalEnvironment& env, const TileCoordsXY& tile)
        {
            return env.map.contents(tile).waterDepth;
        }
    } // namespace

    // The medium is derived, never saved: a swimmer on a flooded tile swims, a wader on a flooded tile it may stand in shows
    // its wade pose, drawn in the same swim slot (D-3652; it keeps its walk gait, gaitSpeed reads the swim gait for a
    // swimmer only), anything else on its feet walks (D-3591: any
    // flooded tile, a pond as much as a pool; D-3108 had the deep only). Runs after the
    // state logic so the pose a tick ends in always matches the tile it ends on (M21, D-3108). In the deep every pose is
    // the swim pose, a pause, a drink and care included: a land pose there would stand on the water surface (M21b,
    // D-3121). A vet treats from the next tile, so a swimmer can be treated or sedated where it swims; sedated, it
    // holds swim frame 0 (setAnimation resets the frame and a sedated animal's frames do not advance, D-2112).
    void Animal::settleLocomotion(const AnimalEnvironment& env)
    {
        const auto access = env.species->getSpecies().waterAccess();
        const auto depth = WaterDepthOn(env, TileCoordsXY{ CoordsXY{ x, y } });
        const bool inWater = access != WaterAccess::dry && depth > 0 && !WaterRefuses(access, depth);
        if (inWater && anim != AnimalAnimation::fly)
            setAnimation(AnimalAnimation::swim);
        else if (!inWater && anim == AnimalAnimation::swim)
            setAnimation(AnimalAnimation::walk);
    }

    bool Animal::isAboveGround() const
    {
        return z > WalkingZ(CoordsXY{ x, y }) + kCoordsZStep / 2;
    }

    void Animal::beginFlight(const AnimalEnvironment& env, const CoordsXYZ& target, AnimalState purpose)
    {
        const TileCoordsXY here{ CoordsXY{ x, y } };
        const TileCoordsXY there{ CoordsXY{ target.x, target.y } };
        const auto ceiling = std::max(env.map.surfaceZ(here), env.map.surfaceZ(there)) + kAviaryCeilingRise;
        const auto plan = PlanFlight(getLocation(), target, env.species->getSpecies().gaits.fly, ceiling);
        flightFrom = plan.from;
        flightTo = plan.to;
        flightCeiling = plan.ceiling;
        flightSteps = static_cast<uint16_t>(plan.steps);
        flightArc = static_cast<int16_t>(plan.arc);
        flightStep = 0;
        flightPurpose = purpose;
        destination = { target.x, target.y };
        routeFrom = kNoRoute;
        moveRemainder = 0;
        setState(AnimalState::flying, 0);
        setAnimation(AnimalAnimation::fly);
    }

    // Perch or floor, never a footpath the guests walk (D-3109): mostly a perch when the aviary has one.
    void Animal::startFlightRoam(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        const TileCoordsXY here{ CoordsXY{ x, y } };
        std::vector<CoordsXYZ> perches;
        std::vector<CoordsXYZ> floor;
        if (env.habitat != nullptr)
            for (const auto& perch : env.habitat->perches)
                if (perch.tile != here)
                    perches.push_back({ perch.tile.toCoordsXY().toTileCentre(), perch.z });
        if (home != nullptr)
        {
            for (const auto& tile : home->tiles)
            {
                const auto contents = env.map.contents(tile);
                if (tile == here || contents.lowestPathZ.has_value() || TrackBlocksAnimals(contents)
                    || WaterRefuses(env.species->getSpecies().waterAccess(), contents.waterDepth))
                    continue;
                const auto centre = tile.toCoordsXY().toTileCentre();
                floor.push_back({ centre, WalkingZ(centre) });
            }
        }
        const bool perch = !perches.empty() && (floor.empty() || ScenarioRandMax(4) != 0);
        const auto& pool = perch ? perches : floor;
        if (pool.empty())
        {
            startIdle();
            return;
        }
        beginFlight(env, pool[ScenarioRandMax(static_cast<uint32_t>(pool.size()))], AnimalState::roaming);
    }

    void Animal::updateFlying(const AnimalEnvironment& env)
    {
        if (!hasValidFlight())
        {
            // A segment that cannot be followed: stand where it is rather than fly nowhere.
            clearFlight();
            startIdle();
            return;
        }
        flightStep++;
        const FlightPlan plan{ flightFrom, flightTo, flightSteps, flightArc, flightCeiling };
        const auto next = FlightPosition(plan, flightStep);
        const auto dx = next.x - x;
        const auto dy = next.y - y;
        if (dx != 0 || dy != 0)
            orientation = (std::abs(dx) >= std::abs(dy) ? DirectionOfStep(dx, 0) : DirectionOfStep(0, dy)) << 3;
        moveTo(next);
        if (flightStep >= flightSteps)
            landFlight(env);
    }

    void Animal::landFlight(const AnimalEnvironment& env)
    {
        const auto purpose = flightPurpose;
        clearFlight();
        // Its home went while it was in the air (or on the perch): it comes down first, then it is loose (D-3109).
        if (enclosure.IsNull() || env.enclosures.get(enclosure) == nullptr)
        {
            // On a perch top it flies down first: the loose bird is a ground walker and would step from the perch to
            // the ground in one tick.
            if (isAboveGround())
            {
                beginFlight(env, { x, y, WalkingZ(CoordsXY{ x, y }) }, AnimalState::idle);
                return;
            }
            setState(AnimalState::unhoused, 0);
            setAnimation(AnimalAnimation::idle);
            return;
        }
        if (purpose == AnimalState::goingToFood || purpose == AnimalState::goingToWater)
        {
            setState(purpose, 0);
            setAnimation(AnimalAnimation::walk);
            return;
        }
        startPause(*env.species);
    }

    void Animal::startRoaming(const AnimalEnvironment& env)
    {
        if (env.species->getSpecies().canFly())
        {
            startFlightRoam(env);
            return;
        }
        const auto* home = env.enclosures.get(enclosure);
        const TileCoordsXY here{ CoordsXY{ x, y } };
        // In water it may not stand in (a player's drop, a pond dug under it): head for the nearest bank, whatever the
        // hop would reach, rather than idle there for good (D-3590).
        if (const auto access = env.species->getSpecies().waterAccess();
            home != nullptr
            && (WaterRefuses(access, WaterDepthOn(env, here)) || env.map.contents(here).hasTrough))
        {
            const TileCoordsXY* bank = nullptr;
            for (const auto& tile : home->tiles)
            {
                const auto contents = env.map.contents(tile);
                if (WaterRefuses(access, contents.waterDepth) || TrackBlocksAnimals(contents) || contents.hasTrough)
                    continue;
                if (bank == nullptr || TileDistance(tile, here) < TileDistance(*bank, here))
                    bank = &tile;
            }
            if (bank != nullptr)
            {
                destination = bank->toCoordsXY().toTileCentre();
                setState(AnimalState::roaming, 0);
                setAnimation(AnimalAnimation::walk);
                return;
            }
        }
        // As far as the amble covers in kHopTicks, to the nearest tile (D-2703). An amble too slow to cover half a
        // tile (the giant tortoise's) would round to 0 and never leave its own tile: it heads for a neighbour instead
        // and stops after kHopTicks, so it shuffles from tile to tile over several hops and still mostly stands.
        const auto hopUnits = static_cast<int32_t>((uint64_t{ env.species->getSpecies().gaits.amble } * kHopTicks) >> 16);
        const auto reach = (hopUnits + kCoordsXYStep / 2) / kCoordsXYStep;
        const auto hopTiles = std::clamp(reach, 1, kMaxHopTiles);
        const uint16_t hopLimit = reach < 1 ? static_cast<uint16_t>(kHopTicks) : 0;
        std::vector<TileCoordsXY> near;
        if (home != nullptr)
            std::copy_if(home->tiles.begin(), home->tiles.end(), std::back_inserter(near), [&](const TileCoordsXY& t) {
                const auto contents = env.map.contents(t);
                return TileDistance(t, here) <= hopTiles && !TrackBlocksAnimals(contents) && !contents.hasTrough
                    && !WaterRefuses(env.species->getSpecies().waterAccess(), contents.waterDepth);
            });
        if (near.empty())
        {
            startIdle();
            return;
        }
        const auto& tile = near[ScenarioRandMax(static_cast<uint32_t>(near.size()))];
        const auto offsetX = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
        const auto offsetY = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
        destination = tile.toCoordsXY().toTileCentre() + CoordsXY{ offsetX, offsetY };
        setState(AnimalState::roaming, hopLimit);
        setAnimation(AnimalAnimation::walk);
    }

    bool Animal::canStep(const AnimalEnvironment& env, const CoordsXY& from, const CoordsXY& to) const
    {
        const TileCoordsXY fromTile{ from };
        const TileCoordsXY toTile{ to };
        if (fromTile == toTile)
            return true;
        // Barriers are checked on the edge the step crosses, so only into a tile beside this one (M18 review, D-2827).
        const auto dx = toTile.x - fromTile.x;
        const auto dy = toTile.y - fromTile.y;
        if (std::abs(dx) + std::abs(dy) != 1)
            return false;
        const auto direction = DirectionOfStep(dx, dy);
        if (!isHoused())
            return canStepFree(env, fromTile, toTile, direction);
        const auto* home = env.enclosures.get(enclosure);
        if (home == nullptr || !TileInEnclosure(*home, toTile) || IsEdgeBlocked(env.map, fromTile, direction))
            return false;
        // A housed walker keeps out of the water it may not enter (D-3590; the deep end for all but a swimmer, M21, D-3108);
        // escapees have their own limits (CanEscapeeStep).
        if (refusesWater(env, fromTile, toTile))
            return false;
        // A trough is walked round (D-3595); one already under the animal (placed there) it may step off.
        if (env.map.contents(toTile).hasTrough && !env.map.contents(fromTile).hasTrough)
            return false;
        // Round a track support (D-2804). On a trip to food or water the route (NextStepToward) goes round supports
        // when it can and squeezes past one when they wall the goal off (M18 review P1-C); low track still blocks.
        const auto contents = env.map.contents(toTile);
        const bool onTrip = state == AnimalState::goingToFood || state == AnimalState::goingToWater
            || state == AnimalState::goingToGuest;
        return onTrip ? !contents.hasTrack : !TrackBlocksAnimals(contents);
    }

    // A step into water this species may not stand in. One already standing in such water (put there by a player, or a
    // pond dug under it) may step on, so it can wade out rather than be stuck.
    bool Animal::refusesWater(const AnimalEnvironment& env, const TileCoordsXY& from, const TileCoordsXY& to) const
    {
        const auto access = env.species->getSpecies().waterAccess();
        return WaterRefuses(access, WaterDepthOn(env, to)) && !WaterRefuses(access, WaterDepthOn(env, from));
    }

    bool Animal::canStepFree(
        const AnimalEnvironment& env, const TileCoordsXY& from, const TileCoordsXY& to, Direction direction) const
    {
        if (refusesWater(env, from, to))
            return false;
        const auto& species = env.species->getSpecies();
        return CanEscapeeStep(env.map, from, to, direction, species.habitat.barrierStrength, species.waterAccess());
    }

    WalkResult Animal::walkLane(const AnimalEnvironment& env, const TileCoordsXY& footing, const CoordsXY& anchor)
    {
        // The gait's budget as stepToward spends it (D-2701), every unit along the lane, facing the way it goes.
        const auto& species = env.species->getSpecies();
        const auto speed = gaitSpeed(species);
        const uint32_t budget = uint32_t{ moveRemainder } + speed;
        const auto units = static_cast<int32_t>(budget >> 16);
        const CoordsXY position{ x, y };
        const auto next = LaneStep(
            position, footing, anchor, routeDirection, FootingClearance(species.standingHeight), units);
        if (!canStep(env, position, next))
        {
            moveRemainder = 0;
            return WalkResult::blocked;
        }
        orientation = routeDirection << 3;
        moveRemainder = static_cast<uint16_t>(budget & 0xFFFF);
        if (next != position)
            moveTo({ next, WalkingZ(next) });
        else
            invalidate();
        advanceStride(*env.species, speed);
        return WalkResult::moving;
    }

    WalkResult Animal::walkToward(const AnimalEnvironment& env, const CoordsXY& target)
    {
        return stepToward(env, target, true);
    }

    WalkResult Animal::stepToward(const AnimalEnvironment& env, const CoordsXY& target, bool checkBarriers)
    {
        const CoordsXY position{ x, y };
        const auto dx = target.x - x;
        const auto dy = target.y - y;
        if (dx == 0 && dy == 0)
            return WalkResult::arrived;

        // Q16 ground speed (D-2701): whole units this tick, the fraction carried to the next. A tick with no whole
        // unit still counts as walking, so the legs keep their cadence.
        const auto speed = gaitSpeed(env.species->getSpecies());
        const uint32_t budget = uint32_t{ moveRemainder } + speed;
        const auto units = static_cast<int32_t>(budget >> 16);
        const auto probe = std::max(units, 1);
        // One axis per tick (x first) so the per-tick displacement never exceeds the gait.
        const std::array<CoordsXY, 2> steps = {
            CoordsXY{ ClampStep(dx, probe), 0 },
            CoordsXY{ 0, ClampStep(dy, probe) },
        };
        for (const auto& step : steps)
        {
            if (step.x == 0 && step.y == 0)
                continue;
            const auto direction = DirectionOfStep(step.x, step.y);
            const auto next = position + step;
            if (checkBarriers && !canStep(env, position, next))
                continue;
            orientation = direction << 3;
            moveRemainder = static_cast<uint16_t>(budget & 0xFFFF);
            if (units > 0)
                moveTo({ next, WalkingZ(next) });
            else
                invalidate();
            advanceStride(*env.species, speed);
            return WalkResult::moving;
        }
        // Blocked on both axes (an internal fence or a concave corner).
        moveRemainder = 0;
        return WalkResult::blocked;
    }

    void Animal::updateNeeds(const AnimalEnvironment& env)
    {
        if ((env.currentTicks & kNeedsPeriodMask) != (id.ToUnderlying() & kNeedsPeriodMask))
            return;
        const auto& species = env.species->getSpecies();
        fullness = Decay(fullness, species.foodDecayPer128Ticks);
        thirst = Decay(thirst, species.thirstDecayPer128Ticks);
        // Escaped animals keep the space and enrichment they had; housed ones ease toward what the pen offers.
        const auto* home = isHoused() ? env.enclosures.get(enclosure) : nullptr;
        if (home != nullptr)
        {
            const auto tiles = static_cast<uint32_t>(home->tiles.size());
            space = DriftToward(space, SpaceTarget(tiles, env.housemates, species.spacePerAnimal), kSpaceDriftPerUpdate);
            const uint32_t items = env.habitat != nullptr ? env.habitat->enrichmentItems : 0;
            enrichment = DriftToward(
                enrichment, EnrichmentTarget(items, species.enrichmentWanted), kEnrichmentDriftPerUpdate);
            habitat = DriftToward(habitat, env.habitatTarget, kHabitatDriftPerUpdate);
            social = DriftToward(social, env.socialTarget, kSocialDriftPerUpdate);
            // Where a keeper would lead it back to if it got out (M11, D-2111).
            if (const TileCoordsXY here{ CoordsXY{ x, y } }; TileInEnclosure(*home, here))
                homeTile = here;
        }
        const auto nextHealth = NextHealth(health, fullness, thirst);
        // A condition overrides the M4 rule (M11, D-2103); a species without a care block ignores one.
        health = species.care.has_value() && condition != AnimalCondition::none
            ? ConditionHealth(*species.care, condition, health, nextHealth)
            : nextHealth;
        welfare = ComputeWelfare(needs(), stress).welfare;
    }

    void Animal::pickUp()
    {
        flags |= kFlagHeld;
        invalidate();
    }

    void Animal::putBack()
    {
        flags &= static_cast<uint8_t>(~kFlagHeld);
        invalidate();
    }

    void Animal::dropAt(const CoordsXYZ& position, EnclosureId home)
    {
        invalidate();
        enclosure = home;
        moveTo(position);
        const TileCoordsXY tile{ CoordsXY{ position.x, position.y } };
        homeTile = tile;
        escapedDays = 0;
        destination = CoordsXY{ position.x, position.y };
        routeFrom = kNoRoute;
        feedRetryTimer = 0;
        moveRemainder = 0;
        strideProgress = 0;
        clearFlight();
        carerId = EntityId::GetNull();
        // A sedated or led escapee, or one being treated, can't be held (pickupBlock), so only a plain wanderer lands here.
        startIdle();
        putBack();
    }

    void Animal::addStress(uint8_t amount)
    {
        stress = static_cast<uint8_t>(std::min<int32_t>(int32_t{ stress } + amount, kMaxStress));
    }

    void Animal::clearEncounters()
    {
        encountersToday = 0;
        stress = 0;
    }

    void Animal::advanceEncounterDay(const std::optional<EncounterSpec>& encounter)
    {
        // A species without a block has no allowance and never serves, so its count is 0 and only recovery runs.
        const auto allowance = encounter.has_value() ? encounter->dailyPerAnimal : EncounterSpec{}.dailyPerAnimal;
        stress = NextStress(stress, encountersToday, allowance);
        encountersToday = 0;
    }

    std::vector<AnimalThought> Animal::thoughts(const AnimalObject* species) const
    {
        AnimalThoughtInputs inputs;
        inputs.needs = needs();
        inputs.welfare = welfare;
        inputs.isHoused = isHoused();
        inputs.isElderly = lifeStage(species) == LifeStage::elder;
        inputs.isExpecting = isPregnant();
        inputs.condition = condition;
        if (species != nullptr)
        {
            inputs.hungryThreshold = species->getSpecies().hungryThreshold;
            inputs.thirstyThreshold = species->getSpecies().thirstyThreshold;
        }
        return AnimalThoughtsFor(inputs);
    }

    bool Animal::tryStartNeedTrip(const AnimalEnvironment& env)
    {
        if (thirst <= fullness)
            return tryStartDrinking(env) || tryStartFeeding(env);
        return tryStartFeeding(env) || tryStartDrinking(env);
    }

    bool Animal::tryStartDrinking(const AnimalEnvironment& env)
    {
        if (feedRetryTimer > 0 || thirst >= env.species->getSpecies().thirstyThreshold || env.habitat == nullptr)
            return false;
        const auto* point = NearestDrinkPoint(
            *env.habitat, env.map, TileCoordsXY{ CoordsXY{ x, y } }, env.species->getSpecies().waterAccess());
        if (point == nullptr)
            return false;
        destination = point->spot;
        routeFrom = kNoRoute;
        setState(AnimalState::goingToWater, 0);
        setAnimation(AnimalAnimation::walk);
        if (env.species->getSpecies().canFly())
            beginFlight(env, { destination, WalkingZ(destination) }, AnimalState::goingToWater);
        return true;
    }

    bool Animal::tryStartFeeding(const AnimalEnvironment& env)
    {
        if (feedRetryTimer > 0 || fullness >= env.species->getSpecies().hungryThreshold)
            return false;
        const auto* home = env.enclosures.get(enclosure);
        if (home == nullptr || home->foodStock == 0 || !home->feedPoint.has_value())
            return false;
        destination = FeedStand(env, *home);
        routeFrom = kNoRoute;
        setState(AnimalState::goingToFood, 0);
        setAnimation(AnimalAnimation::walk);
        if (env.species->getSpecies().canFly())
            beginFlight(env, { destination, WalkingZ(destination) }, AnimalState::goingToFood);
        return true;
    }

    void Animal::giveUpTrip()
    {
        startIdle();
        feedRetryTimer = kFeedRetryTicks;
    }

    WalkResult Animal::followRoute(const AnimalEnvironment& env, const Enclosure& home)
    {
        // Tile by tile along a breadth-first route (concave enclosures), then straight to the spot.
        const TileCoordsXY tile{ CoordsXY{ x, y } };
        const TileCoordsXY goalTile{ destination };
        auto target = destination;
        if (tile != goalTile)
        {
            if (tile != routeFrom)
            {
                const auto step = NextStepToward(home, env.map, tile, goalTile, env.species->getSpecies().waterAccess());
                if (!step.has_value())
                    return WalkResult::blocked;
                routeFrom = tile;
                routeDirection = *step;
            }
            // Squeezing past a support (D-2826): round it on the lane, never through it (D-2827).
            if (const auto contents = env.map.contents(tile); contents.hasFooting)
                return walkLane(env, tile, tile.toCoordsXY() + contents.footingAnchor);
            target = (tile.toCoordsXY() + CoordsDirectionDelta[routeDirection]).toTileCentre();
        }
        const auto result = walkToward(env, target);
        // In the next tile: the next tick plans the following step.
        if (result == WalkResult::arrived && target != destination)
            return WalkResult::moving;
        return result;
    }

    void Animal::updateGoingToFood(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        // Another animal took the last ration, or the feed point moved: give up for now.
        if (home == nullptr || home->foodStock == 0 || !home->feedPoint.has_value()
            || destination != FeedStand(env, *home))
        {
            startIdle();
            return;
        }

        switch (followRoute(env, *home))
        {
            case WalkResult::moving:
                break;
            case WalkResult::arrived:
            {
                const auto frames = std::max<uint8_t>(1, env.species->getFrameCount(AnimalAnimation::eat));
                setState(AnimalState::eating, static_cast<uint16_t>(frames * kTicksPerFrame * kMealAnimationLoops));
                setAnimation(AnimalAnimation::eat);
                break;
            }
            case WalkResult::blocked:
                giveUpTrip();
                break;
        }
    }

    void Animal::updateGoingToWater(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        const auto* point = DrinkPointAt(env.habitat, destination);
        // The trough was removed or the water drained: give up for now.
        if (home == nullptr || point == nullptr)
        {
            startIdle();
            return;
        }

        switch (followRoute(env, *home))
        {
            case WalkResult::moving:
                break;
            case WalkResult::arrived:
            {
                orientation = point->facing << 3;
                const auto frames = std::max<uint8_t>(1, env.species->getFrameCount(AnimalAnimation::eat));
                setState(AnimalState::drinking, static_cast<uint16_t>(frames * kTicksPerFrame * kDrinkAnimationLoops));
                setAnimation(AnimalAnimation::eat);
                invalidate();
                break;
            }
            case WalkResult::blocked:
                giveUpTrip();
                break;
        }
    }

    void Animal::updateDrinking(const AnimalEnvironment& env)
    {
        if (stateTimer > 0)
        {
            stateTimer--;
            return;
        }
        // The drink is taken when it ends; a trough that ran dry meanwhile (or went) gives nothing (D-2105).
        const auto* point = DrinkPointAt(env.habitat, destination);
        if (point != nullptr && (env.water == nullptr || env.water->drink(*point)))
            thirst = SaturatingAdd(thirst, env.species->getSpecies().drinkSize);
        startIdle();
    }

    void Animal::updateGoingToGuest(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        if (home == nullptr)
        {
            startIdle();
            return;
        }
        switch (followRoute(env, *home))
        {
            case WalkResult::moving:
                break;
            case WalkResult::arrived:
                // Held there until the session starts it (startEncounter); it faces whichever way it came in meanwhile.
                setState(AnimalState::meeting, 0);
                setAnimation(AnimalAnimation::idle);
                invalidate();
                break;
            case WalkResult::blocked:
                giveUpTrip();
                break;
        }
    }

    void Animal::updateEscaped(const AnimalEnvironment& env)
    {
        if (subState == 0)
        {
            if (stateTimer > 0)
            {
                stateTimer--;
                return;
            }
            // Somewhere near, at random; walking stops early at any barrier.
            const auto span = static_cast<uint32_t>(kEscapeRadiusTiles * 2 + 1);
            const auto dx = static_cast<int32_t>(ScenarioRandMax(span)) - kEscapeRadiusTiles;
            const auto dy = static_cast<int32_t>(ScenarioRandMax(span)) - kEscapeRadiusTiles;
            const auto offsetX = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
            const auto offsetY = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
            const TileCoordsXY here{ CoordsXY{ x, y } };
            destination = (here + TileCoordsXY{ dx, dy }).toCoordsXY().toTileCentre() + CoordsXY{ offsetX, offsetY };
            subState = 1;
            setAnimation(AnimalAnimation::walk);
            return;
        }
        if (walkToward(env, destination) == WalkResult::moving)
            return;
        subState = 0;
        stateTimer = static_cast<uint16_t>(kMinIdleTicks + ScenarioRandMax(kIdleTicksRange));
        setAnimation(AnimalAnimation::idle);
    }

    void Animal::updateEating(const AnimalEnvironment& env)
    {
        if (stateTimer > 0)
        {
            stateTimer--;
            return;
        }
        // The ration is taken when the meal ends; if the stock ran dry meanwhile, no gain.
        if (env.enclosures.consumeFood(enclosure))
            fullness = SaturatingAdd(fullness, env.species->getSpecies().mealSize);
        startIdle();
    }

    void Animal::update(const AnimalEnvironment& env)
    {
        if (env.species == nullptr || isHeld())
            return;

        // A sedated or led animal is loose already, and its keeper decides where it goes (M11).
        const bool lostHome = enclosure.IsNull() || env.enclosures.get(enclosure) == nullptr;
        // A bird in the air finishes its flight and one on a perch flies down first (landFlight unhouses it).
        if (lostHome && state != AnimalState::flying && state != AnimalState::unhoused && state != AnimalState::sedated
            && state != AnimalState::led && env.species->getSpecies().canFly() && isAboveGround())
            beginFlight(env, { x, y, WalkingZ(CoordsXY{ x, y }) }, AnimalState::idle);
        if (lostHome && state != AnimalState::sedated && state != AnimalState::led && state != AnimalState::flying)
        {
            if (state != AnimalState::unhoused)
            {
                setState(AnimalState::unhoused, 0);
                setAnimation(AnimalAnimation::idle);
                routeFrom = kNoRoute;
            }
        }

        updateNeeds(env);
        if (feedRetryTimer > 0)
            feedRetryTimer--;

        switch (state)
        {
            case AnimalState::idle:
                if (tryStartNeedTrip(env))
                    break;
                if (stateTimer > 0)
                    stateTimer--;
                else
                    startRoaming(env);
                break;
            case AnimalState::roaming:
                if (tryStartNeedTrip(env))
                    break;
                // A hop with a limit (a slow amble's, see startRoaming) ends when it runs out; 0 means none.
                if (walkToward(env, destination) != WalkResult::moving || (stateTimer > 0 && --stateTimer == 0))
                    startPause(*env.species);
                break;
            case AnimalState::goingToFood:
                updateGoingToFood(env);
                break;
            case AnimalState::eating:
                updateEating(env);
                break;
            case AnimalState::goingToWater:
                updateGoingToWater(env);
                break;
            case AnimalState::drinking:
                updateDrinking(env);
                break;
            case AnimalState::unhoused:
                if (!enclosure.IsNull() && env.enclosures.get(enclosure) != nullptr)
                    startIdle();
                else
                    updateEscaped(env);
                break;
            case AnimalState::led:
                updateLed(env);
                break;
            case AnimalState::flying:
                updateFlying(env);
                break;
            case AnimalState::goingToGuest:
                updateGoingToGuest(env);
                break;
            case AnimalState::meeting:
                // Held at the kiosk's spot: the session decides when it ends (EncounterSession), and without one it is
                // let go the same tick (the session pass sweeps orphans).
                break;
            case AnimalState::sedated:
            case AnimalState::beingTreated:
                // Its carer decides (M11); without one it is let go (ReleaseAbandonedCare).
                break;
            case AnimalState::count:
                startIdle();
                break;
        }
        // Sedated, it holds idle frame 0 (D-2112).
        settleLocomotion(env);
        if (state != AnimalState::sedated)
            updateAnimation(*env.species);
    }
} // namespace OpenRCT2::Zoo
