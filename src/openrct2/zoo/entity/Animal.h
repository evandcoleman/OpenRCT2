/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../entity/EntityBase.h"
#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"
#include "../ZooIdentifiers.h"
#include "../care/Care.h"
#include "../object/AnimalObject.h"
#include "../welfare/Welfare.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    class DataSerialiser;
    struct GameState_t;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;
    class IEnclosureMapView;
    struct EnclosureHabitat;
    class TroughWater;
    struct Enclosure;

    enum class AnimalState : uint8_t
    {
        idle,        // standing for stateTimer ticks
        roaming,     // walking to a random tile of its enclosure
        goingToFood, // walking to the feed tile
        eating,
        unhoused,     // its region is no longer enclosed: it has escaped and wanders (subState 1 = walking)
        goingToWater, // walking to a drink point (M4)
        drinking,
        sedated,      // M11: an escapee a keeper has darted; lies still where it was hit (D-2112)
        led,          // M11: an escapee walked home beside its keeper
        beingTreated, // M11: holds still while a vet treats it
        flying,       // M21: a bird on a flight segment (flightFrom..flightTo); lands in its purpose state
        goingToGuest, // M23: walking to an encounter kiosk's spot (D-3338); the session owns it from there
        meeting,      // M23: at the spot, holding still and facing the guest while a session runs (D-3338)
        count,
    };

    // An animal's home tile before it has ever been housed, or in a park saved before M11 while it was loose.
    constexpr TileCoordsXY kUnknownHomeTile{ -1, -1 };

    // Stable name of a state, as the stats JSON and the plugin API report it.
    std::string_view AnimalStateName(AnimalState state);

    // What an animal sees while it updates. Built by ZooModule once per tick.
    struct AnimalEnvironment
    {
        const AnimalObject* species{}; // null when the species object is not loaded
        EnclosureRegistry& enclosures;
        const IEnclosureMapView& map;
        uint32_t currentTicks{}; // staggers the 128-tick needs update across animals
        const EnclosureHabitat* habitat{}; // its enclosure's water and enrichment; null when unknown
        uint16_t housemates{};             // animals in its enclosure, itself included
        // M5: what its enclosure offers its species (ZooState::welfareTargets); 255 when unknown.
        uint8_t habitatTarget{ 255 };
        uint8_t socialTarget{ 255 };
        // M11: the troughs' water (D-2105); null means unlimited water (tests that build an environment by hand).
        TroughWater* water{};
    };

    enum class WalkResult : uint8_t
    {
        moving,
        arrived,
        blocked,
    };

    /**
     * An animal living in an enclosure (EntityType::animal, D-105). Its own entity list,
     * not misc: ZooModule updates it, never updateAllMiscEntities. All randomness is
     * ScenarioRand and animals update in list (id) order, so the sim stays deterministic.
     */
    struct Animal : EntityBase
    {
        static constexpr auto kEntityType = EntityType::animal;
        static constexpr uint8_t kMaxNeed = 255;

        ObjectEntryIndex speciesIndex;
        EnclosureId enclosure;
        AnimalState state;
        uint8_t subState;
        AnimalAnimation anim;
        uint8_t frame;
        uint8_t frameTimer;
        CoordsXY destination;
        uint16_t stateTimer;
        uint8_t fullness;
        uint8_t thirst;
        uint8_t space;
        uint8_t enrichment;
        uint8_t welfare;
        uint8_t flags;
        uint32_t birthDate;
        uint16_t nameIndex;
        // goingToFood route: the tile the current step was planned from, and its direction.
        // Re-planned (BFS over the enclosure) only when the animal enters a new tile.
        TileCoordsXY routeFrom;
        Direction routeDirection;
        uint16_t feedRetryTimer; // ticks before a hungry or thirsty animal tries an unreachable spot again
        // M4 (D-1001). `thirst` above is the water need: 255 = fully watered, like `fullness`.
        // Health is not in the entities chunk; the zoo chunk (schema 3) saves it per animal.
        uint8_t health;
        // M5 needs (D-14xx), saved by the zoo chunk (schema 4) like health.
        uint8_t habitat;
        uint8_t social;
        // M9 lifecycle (D-1903). Like health, saved by the zoo chunk (schema 7), not the entities chunk.
        AnimalSex sex;
        uint8_t litter; // young expected; 0 when not pregnant
        uint16_t ageDays;
        uint16_t lifespanDays; // 0 until set: a species without a lifecycle, or a park saved before M9
        uint16_t pregnancyDays;
        uint16_t breedCooldownDays;
        // M11 care (D-2104). Like health, saved by the zoo chunk (schema 8), not the entities chunk.
        AnimalCondition condition;
        uint16_t conditionDays; // days since the condition began: 0 on its first day
        EntityId carerId;       // the keeper or vet working on it; null when none
        TileCoordsXY homeTile;  // where it was last housed (D-2111); kUnknownHomeTile when never
        uint16_t escapedDays;   // days loose: 0 while housed
        // M17 motion (D-2701, D-2702). Saved by the zoo chunk (schema 9), not the entities chunk.
        uint16_t moveRemainder;  // Q16 fraction of a world unit carried to the next tick
        uint32_t strideProgress; // Q16 world units walked since the walk frame last stepped
        // M21 flight (D-3109): the segment being flown while state == flying. Saved by the zoo chunk (schema 10), not the
        // entities chunk, and out of the desync snapshot like the motion remainder (D-2706).
        CoordsXYZ flightFrom;
        CoordsXYZ flightTo;
        int32_t flightCeiling;
        uint16_t flightStep;  // ticks flown
        uint16_t flightSteps; // ticks the segment takes; 0 when not flying
        int16_t flightArc;
        AnimalState flightPurpose; // what the bird does on landing: roaming, goingToFood or goingToWater
        // M23 encounters (D-3314). Sessions served today and the stress they built up. Saved by the zoo chunk (schema
        // 11), not the entities chunk, and out of the desync snapshot like the motion remainder (D-2706).
        uint8_t encountersToday;
        uint8_t stress; // 0 .. kMaxStress; comes off welfare (ComputeWelfare)

        // Spawns an idle, sated animal at `position`; nullptr when no entity slot is free.
        static Animal* create(
            GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure);
        // A newborn (M9, D-1901): where its mother stands, in her enclosure, facing her way, idle for the minimum
        // time. Draws no randomness; the caller sets its lifecycle. nullptr when no entity slot is free.
        static Animal* createNewborn(GameState_t& gameState, const Animal& mother);

        // One game tick of behaviour and animation.
        void update(const AnimalEnvironment& env);
        void remove(GameState_t& gameState);
        void serialise(DataSerialiser& stream);
        // Park files are untrusted: puts any field used as an array index back in range (an
        // unknown state or animation becomes idle, a bad route is dropped). Draws no randomness.
        // `keepHeld`: the park came over the network, where a held animal is still held (HoldSurvivesLoadIn).
        void sanitiseLoaded(bool keepHeld = false);
        // Lifecycle unset (lifespan 0): ZooModule gives it one on placement, birth or post-load.
        void clearLifecycle();
        // Healthy, uncared for, with no known home and no days loose.
        void clearCare();
        // Its carer is gone: a sedated or led animal is loose again where it stands, one being treated goes idle.
        void releaseFromCarer();
        // Held still where it stands, facing `facing` (toward its vet), until releaseFromCarer (M11, D-2110).
        void holdForTreatment(Direction facing);
        // Recapture (M11, D-2112). Darted: frozen where it stands on idle frame 0.
        void sedate();
        // Led by its keeper: walks to `destination` (leadTo) at its walk gait, and waits there.
        void startLed();
        void leadTo(const CoordsXY& target);
        [[nodiscard]] bool hasReachedLeadTarget() const;
        // Let go inside its home pen: idle, no carer. The keeper marks the pens dirty so it is housed again.
        void releaseHome();
        // Encounters (M23, D-3338). The session picks an animal and sends it to the kiosk's spot by the drink route;
        // `arrivedAtEncounter` is true once it stands there (state meeting). startEncounter faces it `facing` (towards
        // the guest) and plays the session animation (eat for a feed session, idle for a meeting); endEncounter lets it
        // go where it stands, with no random draw. Neither moves the animal.
        void goToEncounter(const CoordsXY& spot);
        void startEncounter(Direction facing, bool isFeeding);
        void endEncounter();
        [[nodiscard]] bool isInEncounter() const
        {
            return state == AnimalState::goingToGuest || state == AnimalState::meeting;
        }

        // Animal moves (D-3480). `flags` bit 0: a player has picked the animal up. It stays where it stood, but is not
        // painted, not updated and not picked by a keeper, vet or encounter, until it is put back or dropped. Nothing
        // else is saved or changed, so a park file written mid-pickup loads with the animal put back (sanitiseLoaded).
        static constexpr uint8_t kFlagHeld = 1U << 0;
        [[nodiscard]] bool isHeld() const
        {
            return (flags & kFlagHeld) != 0;
        }
        // Zoo awards (D-3545). `flags` bit 1: born in this zoo, set by createNewborn and kept for life. Placed animals
        // never have it, so the breeding award can tell offspring from purchases without a saved birth history. The
        // byte was already saved and its bit 1 was always 0, so the layout and old files are unchanged.
        static constexpr uint8_t kFlagBornHere = 1U << 1;
        [[nodiscard]] bool isBornHere() const
        {
            return (flags & kFlagBornHere) != 0;
        }
        // Why it can't be picked up right now: in a paid encounter, or a keeper or vet is working on it.
        enum class PickupBlock : uint8_t
        {
            none,
            encounter,
            care,
        };
        [[nodiscard]] PickupBlock pickupBlock() const
        {
            if (isInEncounter())
                return PickupBlock::encounter;
            if (isInCare() || !carerId.IsNull())
                return PickupBlock::care;
            return PickupBlock::none;
        }
        void pickUp();
        void putBack();
        // Dropped at `position` in `home`: idle where it stands, loose or not, and no longer led anywhere. Identity, age,
        // sex, health, needs and a pregnancy are untouched. Clears the held flag.
        void dropAt(const CoordsXYZ& position, EnclosureId home);
        // Adds welfare stress, capped at the most stress can take (M23, D-3314); the day pass takes it off again.
        void addStress(uint8_t amount);

        // The seven needs, 255 = fully met (read by the animal window and the stats).
        [[nodiscard]] AnimalNeeds needs() const
        {
            return { fullness, thirst, space, enrichment, health, habitat, social };
        }
        [[nodiscard]] WelfareBreakdown welfareBreakdown() const
        {
            return ComputeWelfare(needs(), stress);
        }
        // Nothing served today and no stress; a fresh animal, and what a park saved before M23 loads with.
        void clearEncounters();
        // The day pass (D-3314): today's sessions over the species' allowance raise stress, a quiet day lowers it, and
        // the count starts again. `encounter` is the species' block; none means no allowance, so only recovery.
        void advanceEncounterDay(const std::optional<EncounterSpec>& encounter);
        // Sedated and led animals are still escapees: they are loose until a keeper lets them go in their pen.
        [[nodiscard]] bool isHoused() const
        {
            return state != AnimalState::unhoused && state != AnimalState::sedated && state != AnimalState::led;
        }
        // A keeper or vet is moving it, or it is held still for one (M11).
        [[nodiscard]] bool isInCare() const
        {
            return state == AnimalState::sedated || state == AnimalState::led || state == AnimalState::beingTreated;
        }
        [[nodiscard]] bool isPregnant() const
        {
            return litter > 0;
        }
        // Adult when the species is unknown or has no lifecycle.
        [[nodiscard]] LifeStage lifeStage(const AnimalObject* species) const;
        // What the animal thinks right now, most pressing first. Null species: no hunger/thirst thresholds.
        [[nodiscard]] std::vector<AnimalThought> thoughts(const AnimalObject* species) const;

        // Valid flight record: a flying bird has a segment to follow (a corrupt file may not).
        [[nodiscard]] bool hasValidFlight() const;
        // Flight is derived from the segment alone: nothing else decides where a flying bird is.
        void clearFlight();

        // Image to draw for the given viewport-adjusted facing (0-31, as entity painting passes it).
        [[nodiscard]] ImageIndex getImage(const AnimalObject& species, int32_t imageDirection) const;
        // The same image relative to the species' first one (drawable without loaded images).
        [[nodiscard]] uint32_t getRelativeImage(const AnimalObject& species, int32_t imageDirection) const;

    private:
        // The common part of create and createNewborn: a sated animal with no lifecycle, idle with no timer yet.
        static Animal* spawn(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure);
        void setState(AnimalState newState, uint16_t timer);
        void setAnimation(AnimalAnimation animation);
        void updateAnimation(const AnimalObject& species);
        void startIdle();
        // M21 (D-3109): a bird crosses between perch, floor, trough and water by flight, never on foot, so no tick moves
        // it up or down more than a bird climbs. Starts a segment to `target` that lands in `purpose`.
        void beginFlight(const AnimalEnvironment& env, const CoordsXYZ& target, AnimalState purpose);
        void startFlightRoam(const AnimalEnvironment& env);
        void updateFlying(const AnimalEnvironment& env);
        void landFlight(const AnimalEnvironment& env);
        // Above the ground it would walk on: on a perch, or in the air.
        [[nodiscard]] bool isAboveGround() const;
        // Picks the walk or swim animation for the tile it stands on (M21, D-3108).
        void settleLocomotion(const AnimalEnvironment& env);
        // After a wandering hop: stands or grazes (the eat animation, no food taken) for a while (D-2703).
        void startPause(const AnimalObject& species);
        // A short hop to somewhere near, inside the pen (D-2703).
        void startRoaming(const AnimalEnvironment& env);
        // The gait its state moves at (D-2701): amble when wandering, run when loose, walk otherwise.
        [[nodiscard]] uint32_t gaitSpeed(const AnimalSpecies& species) const;
        // Walk frames follow ground covered, one per walkStride / frames (D-2702).
        void advanceStride(const AnimalObject& species, uint32_t distance);
        // Needs change once every 128 ticks, staggered by entity id; welfare is then recomputed.
        void updateNeeds(const AnimalEnvironment& env);
        // Starts a trip to eat or drink, the lower need first. True if it did.
        bool tryStartNeedTrip(const AnimalEnvironment& env);
        // Heads for the feed point when hungry and its enclosure has food. True if it did.
        bool tryStartFeeding(const AnimalEnvironment& env);
        // Heads for the nearest drink point when thirsty and its enclosure has water. True if it did.
        bool tryStartDrinking(const AnimalEnvironment& env);
        void updateGoingToFood(const AnimalEnvironment& env);
        void updateEating(const AnimalEnvironment& env);
        void updateGoingToWater(const AnimalEnvironment& env);
        void updateDrinking(const AnimalEnvironment& env);
        void updateGoingToGuest(const AnimalEnvironment& env);
        void updateEscaped(const AnimalEnvironment& env);
        void updateLed(const AnimalEnvironment& env);
        void giveUpTrip();
        // Walks the breadth-first route through `home` to `destination`.
        WalkResult followRoute(const AnimalEnvironment& env, const Enclosure& home);
        // One tick across a footing tile on the lane round its support anchored at `anchor` (D-2827).
        WalkResult walkLane(const AnimalEnvironment& env, const TileCoordsXY& footing, const CoordsXY& anchor);
        // Moves toward `target` at the state's gait, one axis per tick (x first), checking barriers.
        WalkResult walkToward(const AnimalEnvironment& env, const CoordsXY& target);
        // The same; `checkBarriers` false when a keeper picks the way (led).
        WalkResult stepToward(const AnimalEnvironment& env, const CoordsXY& target, bool checkBarriers);
        // Whether a step from `from` to `to` may cross the edge between their tiles (any step within one tile may).
        bool canStep(const AnimalEnvironment& env, const CoordsXY& from, const CoordsXY& to) const;
        // An escaped animal may go anywhere in the park that no barrier or cliff blocks.
        bool canStepFree(const AnimalEnvironment& env, const TileCoordsXY& from, const TileCoordsXY& to, Direction direction) const;
        // A step into water this species may not stand in (D-3590), unless it already stands in such water.
        bool refusesWater(const AnimalEnvironment& env, const TileCoordsXY& from, const TileCoordsXY& to) const;
    };
    static_assert(sizeof(Animal) <= 512, "Animal must fit in an entity slot (Entity_t is 512 bytes)");
} // namespace OpenRCT2::Zoo
