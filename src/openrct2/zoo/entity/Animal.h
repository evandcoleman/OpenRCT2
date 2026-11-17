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
#include "../object/AnimalObject.h"

#include <cstdint>

namespace OpenRCT2
{
    class DataSerialiser;
    struct GameState_t;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    class EnclosureRegistry;
    class IEnclosureMapView;

    enum class AnimalState : uint8_t
    {
        idle,        // standing for stateTimer ticks
        roaming,     // walking to a random tile of its enclosure
        goingToFood, // walking to the feed tile
        eating,
        unhoused, // its region is no longer enclosed; idles in place (escape comes in M4)
    };

    // What an animal sees while it updates. Built by ZooModule once per tick.
    struct AnimalEnvironment
    {
        const AnimalObject* species{}; // null when the species object is not loaded
        EnclosureRegistry& enclosures;
        const IEnclosureMapView& map;
        uint32_t currentTicks{}; // staggers the 128-tick needs update across animals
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
        uint16_t feedRetryTimer; // ticks before a hungry animal tries an unreachable feed point again

        // Spawns an idle, sated animal at `position`; nullptr when no entity slot is free.
        static Animal* create(
            GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, EnclosureId enclosure);

        // One game tick of behaviour and animation.
        void update(const AnimalEnvironment& env);
        void remove(GameState_t& gameState);
        void serialise(DataSerialiser& stream);
        // Park files are untrusted: puts any field used as an array index back in range (an
        // unknown state or animation becomes idle, a bad route is dropped). Draws no randomness.
        void sanitiseLoaded();

        // Image to draw for the given viewport-adjusted facing (0-31, as entity painting passes it).
        [[nodiscard]] ImageIndex getImage(const AnimalObject& species, int32_t imageDirection) const;

    private:
        void setState(AnimalState newState, uint16_t timer);
        void setAnimation(AnimalAnimation animation);
        void updateAnimation(const AnimalObject& species);
        void startIdle();
        void startRoaming(const AnimalEnvironment& env);
        // Needs decay once every 128 ticks, staggered by entity id. M1: welfare = fullness.
        void updateNeeds(const AnimalEnvironment& env);
        // Heads for the feed point when hungry and its enclosure has food. True if it did.
        bool tryStartFeeding(const AnimalEnvironment& env);
        void updateGoingToFood(const AnimalEnvironment& env);
        void updateEating(const AnimalEnvironment& env);
        void giveUpFeeding();
        // Moves up to walkSpeed units toward `target`, one axis per tick.
        WalkResult walkToward(const AnimalEnvironment& env, const CoordsXY& target);
        bool canStep(const AnimalEnvironment& env, const CoordsXY& from, const CoordsXY& to, Direction direction) const;
    };
    static_assert(sizeof(Animal) <= 512, "Animal must fit in an entity slot (Entity_t is 512 bytes)");
} // namespace OpenRCT2::Zoo
