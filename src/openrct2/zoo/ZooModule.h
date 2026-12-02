/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../actions/GameActionRunner.h"
#include "../object/ObjectTypes.h"
#include "../sim/SimModule.h"
#include "awards/ZooAwards.h"
#include "enclosure/PenBuildCheck.h"
#include "lifecycle/PopulationLimits.h"
#include "guest/EnclosureAttractionProvider.h"
#include "research/AnimalResearch.h"

#include <functional>
#include <optional>
#include <string_view>

namespace OpenRCT2::Zoo
{
    class AnimalObject;

    // What says a barrier ring is a pen, read from synced state: the registered enclosures and the animals no enclosure
    // houses (M19 review).
    [[nodiscard]] PenEvidence PenEvidenceOf(const GameState_t& gameState);

    /**
     * The zoo's park-sim module: keeps ZooState up to date. It listens to every executed
     * game action and marks enclosures dirty; the next zoo tick (and every park load)
     * recomputes them, with animals as the occupants. Each tick it then updates every animal
     * in entity list order.
     */
    class ZooModule final : public Sim::ISimModule
    {
    public:
        static constexpr std::string_view kId = "zoo";

        using SpeciesLookup = Zoo::SpeciesLookup;

        // Looks species up in the context's object manager.
        ZooModule();
        explicit ZooModule(PopulationLimits limits);
        // Whether this machine lacks RCT2 graphics; read only when a scenario starts (onScenarioReset). Empty means
        // OpenData::IsNoRCT2Mode.
        using ArtProbe = std::function<bool()>;
        explicit ZooModule(SpeciesLookup speciesLookup, PopulationLimits limits = {}, ArtProbe lacksRct2Art = {});

        [[nodiscard]] std::string_view id() const override
        {
            return kId;
        }
        void onTick(GameState_t& gameState) override;
        void onReset(GameState_t& gameState) override;
        void onPostLoad(GameState_t& gameState) override;
        void onScenarioReset(GameState_t& gameState) override;
        // Chunk 0x40 (ZooParkChunk): the enclosure registry. Animals are in the entities chunk.
        void readWriteChunk(OrcaStream& os, GameState_t& gameState) override;
        // The animal (EntityType::animal).
        void registerEntityTypes(EntityTypeRegistry& entityTypes) override;
        // The zookeeper (StaffType::zookeeper).
        void registerStaffTypes(StaffTypeRegistry& staffTypes) override;
        // AnimalPlaceAction, AnimalRemoveAction and EnclosureSetBreedingAction.
        void registerActions(GameActions::ModuleActionRegistry& actions) override;
        // AnimalObject (ObjectType::animal, JSON "animal").
        void registerObjectTypes(ObjectFactory::ModuleObjectTypeRegistry& objectTypes) override;
        // ScAnimal, the plugin API class for animals.
        void registerScriptBindings(Scripting::ScriptEntityBindingRegistry& bindings) override;
        void registerAttractions(Sim::AttractionRegistry& attractions) override;
        // Species as research items (D-1704).
        void registerResearch(Sim::ResearchRegistry& research) override;
        void registerAwards(Sim::AwardRegistry& awards) override;
        [[nodiscard]] std::optional<Scenario::ObjectiveStatus> checkObjective(
            const Scenario::Objective& objective, const Park::ParkData& park, const GameState_t& gameState) const override;
        bool formatObjective(const Scenario::Objective& objective, Formatter& ft) const override;
        [[nodiscard]] Sim::AttractionContribution attractionContribution(const GameState_t& gameState) const override;
        // In a zoo park (any species loaded, D-1801) unless its ridesEnabled flag is on (D-1802).
        [[nodiscard]] bool hidesRides(const GameState_t& gameState) const override;
        // The zoo ride set (M18, D-2801, D-2808): its rides and every shop with RCT2 graphics; in open graphics mode
        // only shops and facilities with open art.
        [[nodiscard]] bool allowsRideType(
            const GameState_t& gameState, ride_type_t rideType, const Object* rideObject) const override;
        // While rides are hidden: the junior coaster and boat hire file under gentle, and categories carry zoo labels
        // (D-2802).
        [[nodiscard]] std::optional<ResearchCategory> researchCategory(
            const GameState_t& gameState, const ResearchItem& item) const override;
        [[nodiscard]] StringId researchCategoryLabel(const GameState_t& gameState, ResearchCategory category) const override;
        // The exhibit houses are researched under Animals but labelled, and listed in the New Ride window, as Animal
        // Houses (D-3821).
        [[nodiscard]] StringId researchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item) const override;
        [[nodiscard]] bool listsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry) const override;
        // Researching an animal house or the aquarium brings the first species it can hold (D-3832).
        [[nodiscard]] std::optional<ResearchItem> bundledResearch(
            const GameState_t& gameState, const ResearchItem& item) const override;
        // Over a pen, track keeps its supports on footing tiles only (D-2804).
        [[nodiscard]] bool paintsTrackSupports(
            const GameState_t& gameState, const TrackElement& track, const TileCoordsXY& tile) const override;
        // A ride that passes a pen gains excitement from the view (D-2806).
        [[nodiscard]] int32_t rideExcitementBonus(const GameState_t& gameState, const Ride& ride) const override;
        // An aquarium's batch visit (M24, D-3403), from its tanks; nullopt for every other ride.
        [[nodiscard]] std::optional<uint16_t> rideVisitTicks(const GameState_t& gameState, const Ride& ride) const override;
        // Drops a demolished aquarium's tanks (M24, D-3417).
        void onRideRemoved(GameState_t& gameState, RideId ride) override;
        void onRideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest) override;
        [[nodiscard]] std::optional<Sim::ViewingText> rideActionText(
            const GameState_t& gameState, const Guest& guest, const Ride& ride) const override;
        // Ride building and trough placement inside a pen (M19, D-2901).
        [[nodiscard]] bool offersTrackPiece(
            const GameState_t& gameState, ride_type_t rideType, TrackElemType piece) const override;
        [[nodiscard]] StringId refusesBuild(const GameState_t& gameState, const Sim::BuildAttempt& attempt) const override;
        // The zoo objectives, in a zoo park only.
        [[nodiscard]] std::vector<Sim::ModuleObjectiveOption> objectiveOptions(const GameState_t& gameState) const override;

        /**
         * Run settings for the daily care pass (M11), not saved: the harness sets them for one run and puts them
         * back (`--set care=0`). Off, the pass is skipped entirely (no rolls, no draws): for runs that measure an
         * earlier milestone's mechanics, which care would confound (D-2119). `illnessBoost` multiplies every illness
         * chance (`--set illnessBoost=8`, the m11-sick runs).
         */
        struct CareSettings
        {
            bool enabled{ true };
            uint8_t illnessBoost{ 1 };
            bool operator==(const CareSettings&) const = default;
        };
        [[nodiscard]] CareSettings careSettings() const
        {
            return _care;
        }
        void setCareSettings(const CareSettings& settings)
        {
            _care = settings;
        }

    private:
        void updateAnimals(GameState_t& gameState);

        SpeciesLookup _speciesLookup;
        ArtProbe _lacksRct2Art;
        PopulationLimits _limits;
        CareSettings _care;
        EnclosureAttractionProvider _attractions;
        AnimalResearchProvider _research;
        ZooAwardProvider _awards;
        GameActions::ExecuteListenerSubscription _actionListener;
    };
} // namespace OpenRCT2::Zoo
