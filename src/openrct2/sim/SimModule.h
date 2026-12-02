/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "Attraction.h"
#include "AwardProvider.h"
#include "ObjectiveOption.h"
#include "ResearchProvider.h"
#include "../Identifiers.h"
#include "../localisation/StringIdType.h"
#include "../object/ObjectTypes.h"
#include "../ride/RideTypes.h"
#include "../ride/ted/TrackElemType.h"
#include "../world/Location.hpp"

#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace OpenRCT2
{
    class OrcaStream;
    class Object;
    class Formatter;
    class EntityTypeRegistry;
    class StaffTypeRegistry;
    namespace GameActions
    {
        class ModuleActionRegistry;
    }
    namespace ObjectFactory
    {
        class ModuleObjectTypeRegistry;
    }
    namespace Scripting
    {
        class ScriptEntityBindingRegistry;
    }
    struct GameState_t;
    struct TrackElement;
    struct Ride;
    namespace Park
    {
        struct ParkData;
    }
    namespace Scenario
    {
        struct Objective;
        enum class ObjectiveStatus : uint8_t;
    } // namespace Scenario
} // namespace OpenRCT2

/**
 * Generic park-sim extension seam. A module (the zoo, later a water park or ski
 * resort) plugs game logic into the core without the core knowing about it:
 *  - per-tick update, called from the game logic tick after misc entities;
 *  - per-game state kept in GameState_t::modules, wiped on every new game or load;
 *  - lifecycle hooks for a reset (new map) and after a park has been loaded;
 *  - its own park-file chunk, read and written after the core chunks.
 * Nothing here may name a specific module.
 */
namespace OpenRCT2::Sim
{
    /**
     * A build a game action is about to allow (M19, D-2901): the actions' Query asks the sim modules whether one
     * refuses it. A module reads map state and loaded objects only, so a server and its clients decide alike.
     */
    enum class BuildAttemptKind : uint8_t
    {
        trackPiece,       // one tile of a track piece; `z` is the piece's base z (its underside)
        mazePiece,        // a maze piece
        rideEntranceExit, // a ride entrance or exit
        smallScenery,     // small scenery of object `entry`
        pathSideWallCut,  // a piece's path side would remove the walls on `tile` that face `direction`, between z and topZ
        wall,             // a wall of object `entry` on `direction` of `tile`, its base at `z`, its top at `topZ` (M23, D-3303)
    };

    struct BuildAttempt
    {
        BuildAttemptKind kind{};
        TileCoordsXY tile;
        int32_t z{};
        ride_type_t rideType{ kRideTypeNull };           // the ride being built, for the ride kinds
        ObjectEntryIndex entry{ kObjectEntryIndexNull }; // the scenery object, for smallScenery and wall
        TrackElemType trackType{};                        // the piece and the block of it on `tile`, for trackPiece
        uint8_t sequence{};
        Direction direction{};                            // the edge of `tile`, for pathSideWallCut and wall
        int32_t topZ{};                                   // the top of the piece, for pathSideWallCut and wall
    };

    // Base for any per-game state a module keeps in GameState_t::modules.
    class IModuleState
    {
    public:
        virtual ~IModuleState() = default;
    };

    /**
     * Type-indexed store of module state. Owned by GameState_t, so it lives and dies
     * with the game: gameStateInitAll clears it. Lookup only; iteration order is never
     * observed, so the hash map does not affect determinism.
     */
    class ModuleStateStore
    {
    public:
        template<typename T>
        T& getOrCreate()
        {
            static_assert(std::is_base_of_v<IModuleState, T>);
            auto& slot = _states[std::type_index(typeid(T))];
            if (slot == nullptr)
                slot = std::make_unique<T>();
            return static_cast<T&>(*slot);
        }

        template<typename T>
        T* find() const
        {
            static_assert(std::is_base_of_v<IModuleState, T>);
            auto it = _states.find(std::type_index(typeid(T)));
            return it == _states.end() ? nullptr : static_cast<T*>(it->second.get());
        }

        void clear()
        {
            _states.clear();
        }

    private:
        std::unordered_map<std::type_index, std::unique_ptr<IModuleState>> _states;
    };

    class ISimModule
    {
    public:
        virtual ~ISimModule() = default;

        [[nodiscard]] virtual std::string_view id() const = 0;

        // Once per game logic tick, after misc entities have updated.
        virtual void onTick(GameState_t& gameState) = 0;

        // After gameStateInitAll has cleared GameState_t::modules for a new map.
        virtual void onReset(GameState_t& gameState) = 0;

        // After a park has been loaded and the core has finished its own load set-up.
        virtual void onPostLoad(GameState_t& gameState) = 0;

        // When the park starts afresh as a scenario (ScenarioReset: a scenario begins, a saved game is converted to
        // one, or the editor saves one), after the core's own resets. Clear whatever counts from the scenario's start.
        // Loading a saved game does not call it.
        virtual void onScenarioReset(GameState_t&)
        {
        }

        /**
         * Reads or writes the module's park-file chunk (os.readWriteChunk with an id the core does
         * not use; 0x40-0x7F are left for modules). Runs after every core chunk, in registration
         * order, on save and on load. On load the tiles chunk has already reset GameState_t::modules,
         * so a file without the chunk leaves the module's fresh state. Throw to refuse a file.
         */
        virtual void readWriteChunk(OrcaStream&, GameState_t&)
        {
        }

        /**
         * Called once when the module is added: register the entity types it owns (PLAN 1.6 M3).
         * The registry is process-wide, because entity type ids are saved; a module fills the
         * slot its ids reserve and registering the same descriptor again is a no-op.
         */
        virtual void registerEntityTypes(EntityTypeRegistry&)
        {
        }

        // Called once when the module is added: add the module's staff-type rows (same rules).
        virtual void registerStaffTypes(StaffTypeRegistry&)
        {
        }

        // Called once when the module is added: register the game actions it owns (same rules).
        virtual void registerActions(GameActions::ModuleActionRegistry&)
        {
        }

        // Called once when the module is added: register the object types it owns (same rules).
        virtual void registerObjectTypes(ObjectFactory::ModuleObjectTypeRegistry&)
        {
        }

        // Called once when the module is added, in builds with scripting: register the plugin API
        // classes for its entity types (same rules).
        virtual void registerScriptBindings(Scripting::ScriptEntityBindingRegistry&)
        {
        }

        // Called once when the module is added: register attraction providers it owns.
        virtual void registerAttractions(AttractionRegistry&)
        {
        }

        // Called once when the module is added: register the park awards it owns (D-1708).
        virtual void registerAwards(AwardRegistry&)
        {
        }

        // Called once when the module is added: register the research item types it owns (D-1704).
        virtual void registerResearch(ResearchRegistry&)
        {
        }

        // What the module's attractions add to park rating and guest generation (D-401).
        [[nodiscard]] virtual AttractionContribution attractionContribution(const GameState_t&) const
        {
            return {};
        }

        /**
         * ObjectiveType::module (D-1706): the status of an objective this module owns, or nullopt when the
         * objective is not the module's (another module, or none, may own it). Must not draw random numbers.
         */
        [[nodiscard]] virtual std::optional<Scenario::ObjectiveStatus> checkObjective(
            const Scenario::Objective&, const Park::ParkData&, const GameState_t&) const
        {
            return std::nullopt;
        }

        // Adds a StringId and its arguments describing an objective this module owns; false when not its own.
        virtual bool formatObjective(const Scenario::Objective&, Formatter&) const
        {
            return false;
        }

        /**
         * Whether this park hides rides (D-1803): ride construction, ride research and ride objectives are
         * gated off, though existing rides keep running. False unless the module owns the park and its rides
         * are switched off; with no module every gate keeps upstream behaviour.
         */
        [[nodiscard]] virtual bool hidesRides(const GameState_t&) const
        {
            return false;
        }

        /**
         * While this module hides rides, whether it still lets the park build this ride type from this ride object
         * (M18, D-2801). `rideObject` may be null. The default keeps D-1806: shops and facilities only.
         */
        [[nodiscard]] virtual bool allowsRideType(const GameState_t&, ride_type_t rideType, const Object* rideObject) const;

        // In a park this module owns, the category research files an item under (M18, D-2802). nullopt keeps the saved
        // category, which is never rewritten.
        [[nodiscard]] virtual std::optional<ResearchCategory> researchCategory(const GameState_t&, const ResearchItem&) const
        {
            return std::nullopt;
        }

        // In a park this module owns, its label for a research category (D-2802); kStringIdNone keeps upstream's.
        [[nodiscard]] virtual StringId researchCategoryLabel(const GameState_t&, ResearchCategory) const
        {
            return kStringIdNone;
        }

        // In a park this module owns, its label for one research item that its category label does not fit (D-3821);
        // kStringIdNone defers to the category's. Presentation only: the item's category and priority are unchanged.
        [[nodiscard]] virtual StringId researchItemCategoryLabel(const GameState_t&, const ResearchItem&) const
        {
            return kStringIdNone;
        }

        // In a park this module owns, whether the New Ride window lists this ride object under its own Animal Houses
        // tab rather than the tab its ride category names (D-3821). Presentation only.
        [[nodiscard]] virtual bool listsAsAnimalHouse(const GameState_t&, ObjectEntryIndex) const
        {
            return false;
        }

        // In a park this module owns, the research item that comes with this one when it is invented (D-3831: an
        // animal house brings the first species it can hold). Read-only: the research code retires the item and
        // announces both.
        [[nodiscard]] virtual std::optional<ResearchItem> bundledResearch(const GameState_t&, const ResearchItem&) const
        {
            return std::nullopt;
        }

        // Whether the supports of this track element paint on `tile` (M18, D-2804). Called from support painting, on
        // the paint threads, so it only reads. True keeps upstream's supports.
        [[nodiscard]] virtual bool paintsTrackSupports(const GameState_t&, const TrackElement&, const TileCoordsXY&) const
        {
            return true;
        }

        // Excitement (hundredths) this module adds to a ride's ratings when they are calculated (M18, D-2806). Must be
        // deterministic: ratings feed guest decisions. 0 keeps upstream's ratings.
        [[nodiscard]] virtual int32_t rideExcitementBonus(const GameState_t&, const Ride&) const
        {
            return 0;
        }

        // The batch visit, in ticks, of a walk-in ride this module runs (M24, D-3403): its Crooked House operating cycle
        // lasts this long instead of 600. Must be deterministic. nullopt keeps upstream's.
        [[nodiscard]] virtual std::optional<uint16_t> rideVisitTicks(const GameState_t&, const Ride&) const
        {
            return std::nullopt;
        }

        // A ride is about to be deleted (M24, D-3417): the module drops what it keeps on it at once, so a ride later given
        // the same id starts clean. Runs inside the demolishing action, on every peer.
        virtual void onRideRemoved(GameState_t&, RideId)
        {
        }

        // A guest is leaving a ride, before its happiness takes the target (M24, D-3432): a module running the ride may
        // add to the target, record what the guest saw and take a donation. Runs in the guest's update on every peer, so
        // it must be deterministic.
        virtual void onRideVisitEnded(GameState_t&, const Ride&, Guest&)
        {
        }

        // What a guest on a ride this module runs is doing, for the guest window and list (M24, D-3410): the aquarium
        // tank it is watching. Presentation only. nullopt keeps upstream's words.
        [[nodiscard]] virtual std::optional<ViewingText> rideActionText(const GameState_t&, const Guest&, const Ride&) const
        {
            return std::nullopt;
        }

        // Whether the construction window offers `piece` of a ride of `rideType` (M22b, D-3205). Presentation only: the
        // Query refusal is refusesBuild. Reads synced state, so a window agrees with the server.
        [[nodiscard]] virtual bool offersTrackPiece(const GameState_t&, ride_type_t, TrackElemType) const
        {
            return true;
        }

        // The message refusing this build, or kStringIdNone (M19, D-2901). Called from game actions' Query, on the server
        // and on every client, so it reads only synced state: the map and the loaded objects.
        [[nodiscard]] virtual StringId refusesBuild(const GameState_t&, const BuildAttempt&) const
        {
            return kStringIdNone;
        }

        // The module's objectives the scenario editor offers for this park, after upstream's (D-1809). Empty in a
        // park the module does not own.
        [[nodiscard]] virtual std::vector<ModuleObjectiveOption> objectiveOptions(const GameState_t&) const
        {
            return {};
        }
    };

    /**
     * Owns the modules for one Context. Calls run in registration order, which is
     * fixed at start-up, so module ticks stay deterministic across peers.
     */
    class SimModuleRegistry
    {
    public:
        ISimModule& add(std::unique_ptr<ISimModule> module);
        [[nodiscard]] ISimModule* find(std::string_view id) const;

        void tick(GameState_t& gameState);
        void reset(GameState_t& gameState);
        void postLoad(GameState_t& gameState);
        void scenarioReset(GameState_t& gameState);
        void rideRemoved(GameState_t& gameState, RideId ride);
        void rideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest);
        void readWriteChunks(OrcaStream& os, GameState_t& gameState);
        // Sum over modules, in registration order.
        [[nodiscard]] AttractionContribution attractionContribution(const GameState_t& gameState) const;
        // The first module, in registration order, that owns the objective; nullopt when none does.
        [[nodiscard]] std::optional<Scenario::ObjectiveStatus> checkObjective(
            const Scenario::Objective& objective, const Park::ParkData& park, const GameState_t& gameState) const;
        // Same order; false when no module describes it.
        bool formatObjective(const Scenario::Objective& objective, Formatter& ft) const;
        // True when any module hides rides in this park.
        [[nodiscard]] bool ridesHidden(const GameState_t& gameState) const;
        // The first module's remap, in registration order; nullopt when none remaps the item.
        [[nodiscard]] std::optional<ResearchCategory> researchCategory(
            const GameState_t& gameState, const ResearchItem& item) const;
        // The first module's label, in registration order; kStringIdNone when none has one.
        [[nodiscard]] StringId researchCategoryLabel(const GameState_t& gameState, ResearchCategory category) const;
        // The first module's label for this item, in registration order; kStringIdNone when none has one (D-3821).
        [[nodiscard]] StringId researchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item) const;
        // True when any module lists this ride object under the Animal Houses tab (D-3821).
        [[nodiscard]] bool listsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry) const;
        // The first module's bundled item for this research item, in registration order (D-3831).
        [[nodiscard]] std::optional<ResearchItem> bundledResearch(const GameState_t& gameState, const ResearchItem& item) const;
        // Upstream's answer (true) unless rides are hidden; then true when a module hiding them still allows the type.
        [[nodiscard]] bool rideTypeAllowed(
            const GameState_t& gameState, ride_type_t rideType, const Object* rideObject) const;
        // True unless a module does not offer this piece for this ride type.
        [[nodiscard]] bool trackPieceOffered(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece) const;
        // The first module's refusal, in registration order; kStringIdNone when none refuses.
        [[nodiscard]] StringId buildRefusal(const GameState_t& gameState, const BuildAttempt& attempt) const;
        // Every module's ride excitement bonus, summed.
        [[nodiscard]] int32_t rideExcitementBonus(const GameState_t& gameState, const Ride& ride) const;
        // The first module's visit length, in registration order; nullopt when none sets one.
        [[nodiscard]] std::optional<uint16_t> rideVisitTicks(const GameState_t& gameState, const Ride& ride) const;
        // The first module's words, in registration order; nullopt when none has any.
        [[nodiscard]] std::optional<ViewingText> rideActionText(
            const GameState_t& gameState, const Guest& guest, const Ride& ride) const;
        // True unless a module drops this element's supports on this tile.
        [[nodiscard]] bool trackSupportsPainted(
            const GameState_t& gameState, const TrackElement& track, const TileCoordsXY& tile) const;
        // Every module's options, in registration order.
        [[nodiscard]] std::vector<ModuleObjectiveOption> objectiveOptions(const GameState_t& gameState) const;

        [[nodiscard]] size_t size() const
        {
            return _modules.size();
        }

        [[nodiscard]] AttractionRegistry& attractions()
        {
            return _attractions;
        }

        [[nodiscard]] const AwardRegistry& awards() const
        {
            return _awards;
        }

        [[nodiscard]] const ResearchRegistry& research() const
        {
            return _research;
        }

    private:
        // Declared before the modules so providers (owned by modules) are never dangling while they live.
        AttractionRegistry _attractions;
        AwardRegistry _awards;
        ResearchRegistry _research;
        std::vector<std::unique_ptr<ISimModule>> _modules;
    };
} // namespace OpenRCT2::Sim
