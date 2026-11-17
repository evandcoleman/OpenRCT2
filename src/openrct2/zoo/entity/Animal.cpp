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
#include "../enclosure/EnclosureRegistry.h"
#include "AnimalRoute.h"

#include <algorithm>
#include <cstdlib>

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

        uint8_t SaturatingAdd(uint8_t value, uint8_t amount)
        {
            return static_cast<uint8_t>(std::min<int32_t>(value + amount, Animal::kMaxNeed));
        }

        bool TileInEnclosure(const Enclosure& enclosure, const TileCoordsXY& tile)
        {
            return std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), tile, TileOrder{});
        }
    } // namespace

    Animal* Animal::create(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure)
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
        animal->startIdle();
        animal->moveTo(position);
        return animal;
    }

    void Animal::remove(GameState_t& gameState)
    {
        invalidate();
        gameState.entities.entityRemove(this);
    }

    void Animal::serialise(DataSerialiser& stream)
    {
        EntityBase::serialise(stream);
        stream << speciesIndex << enclosure << state << subState << anim << frame << frameTimer << destination << stateTimer
               << fullness << thirst << space << enrichment << welfare << flags << birthDate << nameIndex << routeFrom
               << routeDirection << feedRetryTimer;
    }

    void Animal::sanitiseLoaded()
    {
        if (state > AnimalState::unhoused || anim >= AnimalAnimation::count)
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
    }

    ImageIndex Animal::getImage(const AnimalObject& species, int32_t imageDirection) const
    {
        const auto view = static_cast<uint8_t>((imageDirection >> 3) & 3);
        return species.getImage(anim, frame, view);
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
    }

    void Animal::updateAnimation(const AnimalObject& species)
    {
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

    void Animal::startRoaming(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        if (home == nullptr || home->tiles.empty())
        {
            startIdle();
            return;
        }
        const auto& tile = home->tiles[ScenarioRandMax(static_cast<uint32_t>(home->tiles.size()))];
        const auto offsetX = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
        const auto offsetY = static_cast<int32_t>(ScenarioRandMax(kRoamOffsetRange)) - kRoamOffsetBias;
        destination = tile.toCoordsXY().toTileCentre() + CoordsXY{ offsetX, offsetY };
        setState(AnimalState::roaming, 0);
        setAnimation(AnimalAnimation::walk);
    }

    bool Animal::canStep(const AnimalEnvironment& env, const CoordsXY& from, const CoordsXY& to, Direction direction) const
    {
        const TileCoordsXY fromTile{ from };
        const TileCoordsXY toTile{ to };
        if (fromTile == toTile)
            return true;
        const auto* home = env.enclosures.get(enclosure);
        return home != nullptr && TileInEnclosure(*home, toTile) && !IsEdgeBlocked(env.map, fromTile, direction);
    }

    WalkResult Animal::walkToward(const AnimalEnvironment& env, const CoordsXY& target)
    {
        const CoordsXY position{ x, y };
        const auto dx = target.x - x;
        const auto dy = target.y - y;
        if (dx == 0 && dy == 0)
            return WalkResult::arrived;

        const int32_t speed = std::max<int32_t>(1, env.species->getSpecies().walkSpeed);
        // One axis per tick (x first) so the per-tick displacement never exceeds walkSpeed.
        const std::array<CoordsXY, 2> steps = {
            CoordsXY{ ClampStep(dx, speed), 0 },
            CoordsXY{ 0, ClampStep(dy, speed) },
        };
        for (const auto& step : steps)
        {
            if (step.x == 0 && step.y == 0)
                continue;
            const auto direction = DirectionOfStep(step.x, step.y);
            const auto next = position + step;
            if (!canStep(env, position, next, direction))
                continue;
            orientation = direction << 3;
            moveTo({ next, TileElementHeight(next) });
            return WalkResult::moving;
        }
        // Blocked on both axes (an internal fence or a concave corner).
        return WalkResult::blocked;
    }

    void Animal::updateNeeds(const AnimalEnvironment& env)
    {
        if ((env.currentTicks & kNeedsPeriodMask) != (id.ToUnderlying() & kNeedsPeriodMask))
            return;
        const auto decay = env.species->getSpecies().foodDecayPer128Ticks;
        fullness = fullness > decay ? static_cast<uint8_t>(fullness - decay) : 0;
        welfare = fullness;
    }

    bool Animal::tryStartFeeding(const AnimalEnvironment& env)
    {
        if (feedRetryTimer > 0 || fullness >= env.species->getSpecies().hungryThreshold)
            return false;
        const auto* home = env.enclosures.get(enclosure);
        if (home == nullptr || home->foodStock == 0 || !home->feedPoint.has_value())
            return false;
        destination = FeedSpot(*home->feedPoint);
        routeFrom = kNoRoute;
        setState(AnimalState::goingToFood, 0);
        setAnimation(AnimalAnimation::walk);
        return true;
    }

    void Animal::giveUpFeeding()
    {
        startIdle();
        feedRetryTimer = kFeedRetryTicks;
    }

    void Animal::updateGoingToFood(const AnimalEnvironment& env)
    {
        const auto* home = env.enclosures.get(enclosure);
        // Another animal took the last ration, or the feed point moved: give up for now.
        if (home == nullptr || home->foodStock == 0 || !home->feedPoint.has_value()
            || destination != FeedSpot(*home->feedPoint))
        {
            startIdle();
            return;
        }

        // Tile by tile along a breadth-first route (concave enclosures), then to the feed spot.
        const TileCoordsXY tile{ CoordsXY{ x, y } };
        const TileCoordsXY feedTile{ destination };
        auto target = destination;
        if (tile != feedTile)
        {
            if (tile != routeFrom)
            {
                const auto step = NextStepToward(*home, env.map, tile, feedTile);
                if (!step.has_value())
                {
                    giveUpFeeding();
                    return;
                }
                routeFrom = tile;
                routeDirection = *step;
            }
            target = (tile.toCoordsXY() + CoordsDirectionDelta[routeDirection]).toTileCentre();
        }

        switch (walkToward(env, target))
        {
            case WalkResult::moving:
                break;
            case WalkResult::arrived:
            {
                if (target != destination)
                    break; // in the next tile; the next tick plans the following step
                const auto frames = std::max<uint8_t>(1, env.species->getFrameCount(AnimalAnimation::eat));
                setState(AnimalState::eating, static_cast<uint16_t>(frames * kTicksPerFrame * kMealAnimationLoops));
                setAnimation(AnimalAnimation::eat);
                break;
            }
            case WalkResult::blocked:
                giveUpFeeding();
                break;
        }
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
        if (env.species == nullptr)
            return;

        if (enclosure.IsNull() || env.enclosures.get(enclosure) == nullptr)
        {
            if (state != AnimalState::unhoused)
            {
                setState(AnimalState::unhoused, 0);
                setAnimation(AnimalAnimation::idle);
            }
        }

        updateNeeds(env);
        if (feedRetryTimer > 0)
            feedRetryTimer--;

        switch (state)
        {
            case AnimalState::idle:
                if (tryStartFeeding(env))
                    break;
                if (stateTimer > 0)
                    stateTimer--;
                else
                    startRoaming(env);
                break;
            case AnimalState::roaming:
                if (tryStartFeeding(env))
                    break;
                if (walkToward(env, destination) != WalkResult::moving)
                    startIdle();
                break;
            case AnimalState::goingToFood:
                updateGoingToFood(env);
                break;
            case AnimalState::eating:
                updateEating(env);
                break;
            case AnimalState::unhoused:
                if (!enclosure.IsNull() && env.enclosures.get(enclosure) != nullptr)
                    startIdle();
                break;
        }
        updateAnimation(*env.species);
    }
} // namespace OpenRCT2::Zoo
