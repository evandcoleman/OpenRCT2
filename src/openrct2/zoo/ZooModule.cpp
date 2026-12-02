/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooModule.h"
#include "../opendata/OpenDataRuntime.h"

#include "../Context.h"
#include "../Diagnostic.h"
#include "../GameState.h"
#include "../actions/GameActionRegistry.h"
#include "../entity/EntityList.h"
#include "../entity/EntityTypeRegistry.h"
#include "../entity/StaffTypeRegistry.h"
#include "../object/ObjectFactory.h"
#include "../OpenRCT2.h"
#include "../object/ObjectManager.h"
#include "../paint/tile_element/Paint.Wall.h"
#include "../scenario/Scenario.h"
#include "../scripting/ScriptEntityBindings.h"
#include "../world/Scenery.h"
#include "ZooPark.h"
#include "ZooState.h"
#include "actions/AnimalPlaceAction.h"
#include "actions/AnimalRemoveAction.h"
#include "actions/AnimalMoveAction.h"
#include "actions/AnimalSellAction.h"
#include "actions/AquariumStockAction.h"
#include "actions/AquariumTankAddAction.h"
#include "actions/AquariumTankRemoveAction.h"
#include "aquarium/AquariumCare.h"
#include "aquarium/AquariumGuests.h"
#include "actions/EnclosureSetBreedingAction.h"
#include "care/AnimalCare.h"
#include "encounter/EncounterGuestQueue.h"
#include "encounter/EncounterSession.h"
#include "enclosure/BarrierSecurity.h"
#include "enclosure/EnclosureMapView.h"
#include "enclosure/PenBuildCheck.h"
#include "enclosure/TrackClearance.h"
#include "enclosure/ServiceOnFootings.h"
#include "entity/Animal.h"
#include "entity/AnimalEntityType.h"
#include "encounter/EncounterResearch.h"
#include "aquarium/AquariumRide.h"
#include "research/HouseResearchGate.h"
#include "encounter/HatchPlacement.h"
#include "entity/Dung.h"
#include "object/AnimalObject.h"
#include "presentation/GateDoor.h"
#include "guest/GuestFear.h"
#include "guest/PassengerViewing.h"
#include "lifecycle/AnimalLifecycle.h"
#include "park/ZooParkChunk.h"
#include "scenario/ZooObjectives.h"
#include "scripting/ScAnimal.hpp"
#include "staff/VetStaffType.h"
#include "staff/ZookeeperStaffType.h"
#include "welfare/DungLevel.h"
#include "welfare/Habitat.h"
#include "welfare/WelfareTargets.h"
#include "../management/Research.h"
#include "../ride/Ride.h"
#include "../ride/RideData.h"
#include "../world/Map.h"
#include "rides/Footings.h"
#include "rides/OpenTrackSet.h"
#include "rides/RideViewBonus.h"
#include "rides/ZooRideSet.h"

#include <algorithm>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Water, enrichment and the welfare targets follow the map (D-1003) and, since M11, the troughs' water
        // (D-2105). Trough levels follow the troughs now in pens: kept, new ones full, gone ones dropped.
        void RefreshHabitats(ZooState& zoo, const SpeciesLookup& speciesLookup)
        {
            zoo.habitatsDirty = false;
            const EnclosureMapView map;
            zoo.habitats.clear();
            std::vector<TroughLevel> troughs;
            for (const auto& enclosure : zoo.enclosures.all())
            {
                zoo.habitats.push_back(ScanHabitat(enclosure, map, LoadedSceneryHasTag, LoadedSceneryCover, zoo.troughLevels));
                const auto& found = zoo.habitats.back().troughLevels;
                troughs.insert(troughs.end(), found.begin(), found.end());
            }
            zoo.troughLevels = ReconcileTroughLevels(zoo.troughLevels, troughs);
            // Who lives where only changes through actions too (placing, removing, a pen opening).
            zoo.welfareTargets = ComputeWelfareTargets(zoo.habitats, CountAnimalsBySpecies(), speciesLookup, LoadedSurfaceIndex);
        }

        // Animals, in entity list (id) order, are the occupants that keep enclosures alive (D-102, D-104).
        void RecomputeEnclosures(GameState_t& gameState, const SpeciesLookup& speciesLookup)
        {
            auto& zoo = GetZooState(gameState);
            zoo.enclosuresDirty = false;

            std::vector<Animal*> animals;
            std::vector<Occupant> occupants;
            std::vector<uint8_t> strengths;
            std::vector<uint8_t> fliers;
            std::vector<uint8_t> swimmers;
            for (auto* animal : EntityList<Animal>())
            {
                animals.push_back(animal);
                const TileCoordsXY tile{ CoordsXY{ animal->x, animal->y } };
                // An unhoused animal still standing in a pen (its fence too weak for it, D-1406) speaks
                // for that pen, so the pen keeps its id rather than being re-created each recompute.
                const auto previous = animal->enclosure.IsNull()
                    ? zoo.enclosures.findByTile(tile).value_or(EnclosureId::GetNull())
                    : animal->enclosure;
                occupants.push_back({ previous, tile });
                const auto* species = speciesLookup(animal->speciesIndex);
                strengths.push_back(
                    species == nullptr ? kMinAnimalBarrierStrength : species->getSpecies().habitat.barrierStrength);
                fliers.push_back(species != nullptr && species->getSpecies().canFly() ? 1 : 0);
                swimmers.push_back(species != nullptr && species->getSpecies().canSwim() ? 1 : 0);
            }
            if (zoo.enclosures.all().empty() && occupants.empty())
            {
                RemoveStrayDung(gameState, zoo.enclosures);
                zoo.attractionGoals = {};
                zoo.habitats.clear();
                zoo.welfareTargets.clear();
                zoo.troughLevels.clear();
                zoo.habitatsDirty = false;
                return;
            }

            const EnclosureMapView map;
            const auto kept = UnhouseWhereBarriersAreTooWeak(
                map, zoo.enclosures, zoo.enclosures.recompute(map, occupants), strengths);
            const auto held = UnhouseWhereMoatsDoNotHold(map, zoo.enclosures, kept, swimmers);
            const auto assignment = UnhouseFliersOutsideAviaries(zoo.enclosures, held, fliers);
            // Pens only change here: piles left outside every pen go with them (D-1413), and so do goals (D-1504).
            RemoveStrayDung(gameState, zoo.enclosures);
            zoo.attractionGoals.dropUnless([&zoo](Sim::AttractionRef ref) {
                return zoo.enclosures.get(EnclosureId::FromUnderlying(ref.id)) != nullptr;
            });
            for (size_t i = 0; i < animals.size(); i++)
                animals[i]->enclosure = assignment[i];

            RefreshHabitats(zoo, speciesLookup);
        }

        uint16_t HousematesOf(const std::vector<EnclosureHeadcount>& headcounts, EnclosureId enclosure)
        {
            const auto it = std::lower_bound(
                headcounts.begin(), headcounts.end(), enclosure,
                [](const EnclosureHeadcount& h, EnclosureId id) { return h.enclosure < id; });
            return it != headcounts.end() && it->enclosure == enclosure ? it->animals : 0;
        }

        // One more pile where the animal stands, unless its pen or the park is already full of it.
        void DropDung(
            GameState_t& gameState, const Animal& animal, const Enclosure& home, std::vector<EnclosureDung>& dung, size_t& total)
        {
            auto it = std::lower_bound(dung.begin(), dung.end(), home.id, [](const EnclosureDung& d, EnclosureId id) {
                return d.enclosure < id;
            });
            const size_t piles = it != dung.end() && it->enclosure == home.id ? it->piles : 0u;
            // Nothing is left in the water (D-3590): nobody could clean it.
            if (piles >= home.tiles.size() || total >= kMaxDungInPark || IsFlooded(TileCoordsXY{ CoordsXY{ animal.x, animal.y } }))
                return;
            if (Dung::create(
                    gameState, { animal.x, animal.y, WalkingZ(CoordsXY{ animal.x, animal.y }) }, animal.speciesIndex, gameState.currentTicks) == nullptr)
                return;
            total++;
            if (it != dung.end() && it->enclosure == home.id)
                it->piles++;
            else
                dung.insert(it, { home.id, 1 });
        }

        const AnimalObject* LookUpLoadedSpecies(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }
    } // namespace

    ZooModule::ZooModule()
        : ZooModule(LookUpLoadedSpecies)
    {
    }

    ZooModule::ZooModule(PopulationLimits limits)
        : ZooModule(LookUpLoadedSpecies, limits)
    {
    }

    ZooModule::ZooModule(SpeciesLookup speciesLookup, PopulationLimits limits, ArtProbe lacksRct2Art)
        : _speciesLookup(std::move(speciesLookup))
        , _lacksRct2Art(lacksRct2Art ? std::move(lacksRct2Art) : ArtProbe(OpenData::IsNoRCT2Mode))
        , _limits(limits)
        , _attractions(_speciesLookup)
        , _research(_speciesLookup)
        , _actionListener([](GameState_t& gameState, const GameActions::GameAction& action, const GameActions::Result&) {
            // Ghosts are build-tool previews: the detector ignores them, so they never change an enclosure.
            if (action.GetFlags().has(GameActions::CommandFlag::ghost))
                return;
            GetZooState(gameState).enclosuresDirty = true;
        })
    {
        // The pen gate's door swing is painted from the live positions of whoever crosses it (M13, D-2302). The seam
        // is process-wide, like the staff-type table, and this is the only module that sets it.
        SetWallDoorFrameProvider(GateDoor::PaintFrame);
    }

    void ZooModule::onTick(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        if (zoo.enclosuresDirty)
            RecomputeEnclosures(gameState, _speciesLookup);
        else if (zoo.habitatsDirty)
            RefreshHabitats(zoo, _speciesLookup);
        // Guests who left the park take their history and goal with them (D-1505).
        if (gameState.date.IsDayStart())
        {
            zoo.viewHistory.pruneDeparted(gameState);
            zoo.attractionGoals.pruneDeparted(gameState);
            PruneServedGuests(gameState);
        }
        // A carer fired or gone since the last tick lets its animal go before the animals move (D-2110).
        ReleaseAbandonedCare(gameState);
        updateAnimals(gameState);
        // Guests queued at encounter kiosks (M23, D-3307): their wait, their slots, and a hatch removed under them.
        TickGuestQueues(gameState);
        // The sessions that keepers host at them (M23, D-3310, D-3338): the animal walks up, the guest pays, 384 ticks.
        TickEncounterSessions(gameState);
        // The lifecycle's daily pass (D-1901) runs after the animals moved, so a newborn appears exactly where its
        // mother stands this tick. Pens and welfare targets follow the new population at once: an emptied pen
        // dissolves (D-102).
        // The care pass (D-2101, D-2118) goes first: conditions start and age, and the ill whose health ran out die
        // before the lifecycle pass, so a dying mother's litter is lost with her (D-1906).
        if (gameState.date.IsDayStart())
        {
            // Encounter stress moves first (D-3314), so the care and lifecycle passes see tomorrow's stress.
            for (auto* animal : EntityList<Animal>())
            {
                const auto* species = _speciesLookup(animal->speciesIndex);
                animal->advanceEncounterDay(species == nullptr ? std::nullopt : species->getSpecies().encounter);
            }
            const auto care = _care.enabled ? RunCareDay(gameState, _speciesLookup, _care.illnessBoost) : CareDayResult{};
            const auto lifecycle = RunLifecycleDay(gameState, _speciesLookup, _limits, true);
            if (lifecycle.changedPopulation() || care.changedPopulation())
                RecomputeEnclosures(gameState, _speciesLookup);
            // The aquariums after the animals (D-3417): tanks decay and an unguarded octopus gets out (D-3407, D-3408).
            RunAquariumDay(gameState, _speciesLookup);
        }
        ScareGuestsNearEscapedAnimals(gameState);
        if (gameState.currentTicks % kPassengerViewInterval == 0)
            UpdatePassengerViewing(gameState, _attractions);
    }

    void ZooModule::updateAnimals(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        const EnclosureMapView map;
        const auto headcounts = CountAnimalsByEnclosure();
        auto dung = CountDungByEnclosure(zoo.enclosures);
        auto totalDung = CountAllDung();
        TroughWater water(zoo.troughLevels);
        for (auto* animal : EntityList<Animal>())
        {
            const auto* home = zoo.enclosures.get(animal->enclosure);
            const auto piles = home == nullptr ? 0 : DungIn(dung, animal->enclosure);
            AnimalEnvironment env{ _speciesLookup(animal->speciesIndex),
                                   zoo.enclosures,
                                   map,
                                   gameState.currentTicks,
                                   zoo.findHabitat(animal->enclosure),
                                   HousematesOf(headcounts, animal->enclosure) };
            env.water = &water;
            if (const auto* targets = zoo.findWelfareTargets(animal->enclosure, animal->speciesIndex))
            {
                // Dung fouls the habitat (D-1408).
                const auto penalty = DungPenalty(piles, home == nullptr ? 0 : home->tiles.size());
                env.habitatTarget = static_cast<uint8_t>(std::max(0, targets->habitat.overall - penalty));
                env.socialTarget = targets->social;
            }
            animal->update(env);
            if (home != nullptr && animal->isHoused() && IsDungTick(gameState.currentTicks, animal->id))
                DropDung(gameState, *animal, *home, dung, totalDung);
        }
        // A trough ran dry: its pen offers less water from the next tick (D-2105).
        zoo.habitatsDirty = zoo.habitatsDirty || water.wetnessChanged();
    }

    void ZooModule::registerEntityTypes(EntityTypeRegistry& entityTypes)
    {
        entityTypes.add(GetAnimalEntityTypeDescriptor());
        entityTypes.add(GetDungEntityTypeDescriptor());
    }

    void ZooModule::registerStaffTypes(StaffTypeRegistry& staffTypes)
    {
        staffTypes.add(GetZookeeperStaffTypeDescriptor());
        staffTypes.add(GetVetStaffTypeDescriptor());
    }

    void ZooModule::registerActions(GameActions::ModuleActionRegistry& actions)
    {
        // Same names as the core registry's REGISTER_ACTION gave them in M1.
        actions.add<AnimalPlaceAction>("Zoo::AnimalPlaceAction", "animalplace");
        actions.add<AnimalRemoveAction>("Zoo::AnimalRemoveAction", "animalremove");
        actions.add<EnclosureSetBreedingAction>("Zoo::EnclosureSetBreedingAction", "enclosuresetbreeding");
        actions.add<AnimalSellAction>("Zoo::AnimalSellAction", "animalsell");
        actions.add<AnimalMoveAction>("Zoo::AnimalMoveAction", "animalmove");
        actions.add<AquariumTankAddAction>("Zoo::AquariumTankAddAction", "aquariumtankadd");
        actions.add<AquariumTankRemoveAction>("Zoo::AquariumTankRemoveAction", "aquariumtankremove");
        actions.add<AquariumStockAction>("Zoo::AquariumStockAction", "aquariumstock");
    }

    void ZooModule::registerObjectTypes(ObjectFactory::ModuleObjectTypeRegistry& objectTypes)
    {
        objectTypes.add(ObjectType::animal, "animal", []() -> std::unique_ptr<Object> {
            return std::make_unique<AnimalObject>();
        });
    }

    void ZooModule::registerScriptBindings([[maybe_unused]] Scripting::ScriptEntityBindingRegistry& bindings)
    {
#ifdef ENABLE_SCRIPTING
        bindings.add(GetAnimalScriptBinding());
#endif
    }

    void ZooModule::registerAttractions(Sim::AttractionRegistry& attractions)
    {
        attractions.add(_attractions);
    }

    void ZooModule::registerResearch(Sim::ResearchRegistry& research)
    {
        research.add(_research);
    }

    void ZooModule::registerAwards(Sim::AwardRegistry& awards)
    {
        awards.add(_awards);
    }

    std::optional<Scenario::ObjectiveStatus> ZooModule::checkObjective(
        const Scenario::Objective& objective, const Park::ParkData&, const GameState_t& gameState) const
    {
        const auto spec = ZooObjectiveFromObjective(objective);
        if (!spec.has_value())
            return std::nullopt;
        return EvaluateZooObjective(
            *spec, CollectZooObjectiveFacts(gameState), gameState.date.GetMonthsElapsed(), AllowEarlyCompletion());
    }

    bool ZooModule::formatObjective(const Scenario::Objective& objective, Formatter& ft) const
    {
        return FormatZooObjective(objective, ft);
    }

    Sim::AttractionContribution ZooModule::attractionContribution(const GameState_t& gameState) const
    {
        auto contribution = _attractions.contribution(gameState);
        contribution.ratingPoints += AquariumRatingPoints(gameState, _speciesLookup);
        return contribution;
    }

    bool ZooModule::hidesRides(const GameState_t& gameState) const
    {
        return RidesHidden(gameState, _speciesLookup);
    }

    std::optional<ResearchCategory> ZooModule::researchCategory(const GameState_t& gameState, const ResearchItem& item) const
    {
        if (!RidesHidden(gameState, _speciesLookup))
            return std::nullopt;
        // The encounters group borrows the water bit, which a zoo park does not use for rides (M23, D-3315).
        if (IsEncountersGroupItem(item))
            return kCareResearchCategory;
        if (item.type != Research::EntryType::ride)
            return std::nullopt;
        return ZooResearchCategory(item.baseRideType);
    }

    StringId ZooModule::researchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item) const
    {
        if (item.type != Research::EntryType::ride || !listsAsAnimalHouse(gameState, item.entryIndex))
            return kStringIdNone;
        return STR_ZOO_RESEARCH_ANIMAL_HOUSES;
    }

    bool ZooModule::listsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry) const
    {
        if (!RidesHidden(gameState, _speciesLookup))
            return false;
        const auto* entry = GetRideEntryByIndex(rideEntry);
        // The aquarium (theme 0) and the exhibit houses are all aquarium-type ride objects; stalls are not.
        return entry != nullptr && entry->GetFirstNonNullRideType() == RIDE_TYPE_AQUARIUM;
    }

    std::optional<ResearchItem> ZooModule::bundledResearch(const GameState_t& gameState, const ResearchItem& item) const
    {
        if (item.type != Research::EntryType::ride || !listsAsAnimalHouse(gameState, item.entryIndex))
            return std::nullopt;
        const auto* entry = GetRideEntryByIndex(item.entryIndex);
        const auto theme = entry == nullptr ? HouseTheme::aquarium : static_cast<HouseTheme>(entry->zooHouseTheme);
        return BundledSpecies(theme, gameState.researchItemsUninvented, TankSpeciesFrom(_speciesLookup));
    }

    bool ZooModule::paintsTrackSupports(const GameState_t& gameState, const TrackElement& track, const TileCoordsXY& tile) const
    {
        // An upstream park has no enclosures, so nothing changes there.
        const auto* zoo = gameState.modules.find<ZooState>();
        return TrackSupportStands(track, tile, zoo == nullptr ? nullptr : &zoo->enclosures);
    }

    std::optional<uint16_t> ZooModule::rideVisitTicks(const GameState_t& gameState, const Ride& ride) const
    {
        if (ride.type != RIDE_TYPE_AQUARIUM)
            return std::nullopt;
        const auto* zoo = gameState.modules.find<ZooState>();
        const auto* record = zoo == nullptr ? nullptr : zoo->aquariums.find(ride.id);
        if (record == nullptr)
            return VisitTicks(0, 0);
        return VisitTicks(static_cast<uint32_t>(record->tanks.size()), DistinctSpecies(*record));
    }

    void ZooModule::onRideRemoved(GameState_t& gameState, RideId ride)
    {
        auto* zoo = gameState.modules.find<ZooState>();
        if (zoo != nullptr && zoo->aquariums.find(ride) != nullptr)
            zoo->aquariums = WithoutAquarium(std::move(zoo->aquariums), ride);
    }

    int32_t ZooModule::rideExcitementBonus(const GameState_t& gameState, const Ride& ride) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return 0;
        const auto tanks = AquariumExcitementBonus(gameState, ride, _speciesLookup);
        if (zoo->enclosures.all().empty())
            return tanks;
        return tanks + RideViewExcitementBonus(PensSeenByRide(ride.id, zoo->enclosures, _speciesLookup));
    }

    void ZooModule::onRideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest)
    {
        EndAquariumVisit(gameState, ride, guest, _speciesLookup);
    }

    std::optional<Sim::ViewingText> ZooModule::rideActionText(
        const GameState_t& gameState, const Guest& guest, const Ride& ride) const
    {
        return AquariumActionText(gameState, guest, ride, _speciesLookup);
    }

    StringId ZooModule::researchCategoryLabel(const GameState_t& gameState, ResearchCategory category) const
    {
        if (!RidesHidden(gameState, _speciesLookup))
            return kStringIdNone;
        if (category == kCareResearchCategory)
            return HasEncountersResearch(gameState) ? STR_ZOO_RESEARCH_CARE : kStringIdNone;
        return ZooResearchCategoryLabel(category);
    }

    // Synced state only (the saved open-art flag and the loaded object's content), so a client and a replay decide as
    // the host does whatever graphics they have (D-2825).
    bool ZooModule::allowsRideType(const GameState_t& gameState, ride_type_t rideType, const Object* rideObject) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        const bool openArtOnly = zoo != nullptr && zoo->features.openArtOnly;
        if (!openArtOnly && rideObject != nullptr && IsSupersededByRct2Ride(rideObject->GetIdentifier()))
            return false;
        return IsZooRideAllowed(rideType, openArtOnly, rideObject != nullptr && HasOpenArt(*rideObject));
    }

    PenEvidence PenEvidenceOf(const GameState_t& gameState)
    {
        PenEvidence evidence;
        if (const auto* zoo = gameState.modules.find<ZooState>(); zoo != nullptr)
            evidence.registered = [zoo](const TileCoordsXY& tile) { return zoo->enclosures.findByTile(tile).has_value(); };
        for (const auto* animal : EntityList<Animal>())
            if (!animal->isHoused() && animal->x != kLocationNull)
                evidence.looseAnimals.push_back(TileCoordsXY{ CoordsXY{ animal->x, animal->y } });
        return evidence;
    }

    namespace
    {
        // A piece overhead may not put a support on a trough; one low in a pen is refused outright, with a message that
        // fits the ride (a flat ride cannot be raised).
        StringId RefuseTrackPiece(const IEnclosureMapView& view, const PenEvidence& evidence, const Sim::BuildAttempt& attempt)
        {
            const auto lowRefusal = RefuseBuildInPen(
                view, evidence, BuildKind::track, attempt.tile, attempt.z - HangingDropZ(attempt.rideType));
            if (lowRefusal != kStringIdNone)
                return GetRideTypeDescriptor(attempt.rideType).flags.has(RtdFlag::isFlatRide) ? STR_ZOO_FLAT_RIDE_IN_PEN
                                                                                               : lowRefusal;
            if (HasTroughAt(attempt.tile) && IsFootingTile(attempt.trackType, attempt.sequence, attempt.tile)
                && IsInPen(view, evidence, attempt.tile))
                return STR_ZOO_ON_FOOTING;
            return kStringIdNone;
        }

        // The piece's path side removes the walls on `attempt.tile` that face it (WallRemoveIntersectingWalls). A pen's
        // fence is one: refused when either side of the wall is in a pen.
        StringId RefuseWallCut(const IEnclosureMapView& view, const PenEvidence& evidence, const Sim::BuildAttempt& attempt)
        {
            const auto walls = view.barriers(attempt.tile);
            const bool cutsABarrier = std::any_of(walls.begin(), walls.end(), [&attempt](const BarrierWall& wall) {
                return wall.edge == attempt.direction && wall.clearanceZ > attempt.z && wall.baseZ < attempt.topZ;
            });
            if (!cutsABarrier)
                return kStringIdNone;
            const TileCoordsXY across{ attempt.tile.x + CoordsDirectionDelta[attempt.direction].x / kCoordsXYStep,
                                       attempt.tile.y + CoordsDirectionDelta[attempt.direction].y / kCoordsXYStep };
            return IsInPen(view, evidence, attempt.tile) || IsInPen(view, evidence, across) ? STR_ZOO_STALL_OPENS_PEN
                                                                                          : kStringIdNone;
        }

        // Only the encounter hatch is refused (M23, D-3303); every other wall, fences included, is upstream's. The hatch
        // needs its group researched unless the editor or the research cheat places it, and a footpath on one side of
        // its edge; the editor lays paths later, so it skips the geometry too.
        StringId RefuseWall(const GameState_t& gameState, const Sim::BuildAttempt& attempt)
        {
            if (!IsEncounterWallObject(attempt.entry))
                return kStringIdNone;
            if (isInEditorMode())
                return kStringIdNone;
            if (!gameState.cheats.ignoreResearchStatus && !SceneryIsInvented({ SCENERY_TYPE_WALL, attempt.entry }))
                return STR_ZOO_HATCH_NOT_RESEARCHED;
            const EnclosureMapView view;
            return RefuseHatchPlacement(view, { attempt.tile, attempt.direction, attempt.z, attempt.topZ });
        }
    } // namespace

    namespace
    {
        bool IsOpenTrackPieceBuildable(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece)
        {
            const auto* zoo = gameState.modules.find<ZooState>();
            if (zoo == nullptr || !zoo->features.openArtOnly)
                return true;
            if (GetRideTypeDescriptor(rideType).flags.has(RtdFlag::isShopOrFacility))
                return true;
            return IsOpenTrackPieceAllowed(rideType, piece);
        }
    } // namespace

    bool ZooModule::offersTrackPiece(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece) const
    {
        return IsOpenTrackPieceBuildable(gameState, rideType, piece);
    }

    // Pure reads of the map and the loaded objects (D-2901): the server and every client refuse alike. The pens are
    // re-detected, not read from the registry, which can be stale in a Query (D-2902).
    StringId ZooModule::refusesBuild(const GameState_t& gameState, const Sim::BuildAttempt& attempt) const
    {
        // Open mode lays only the pieces the zoo has open art for (D-3205). A shop or facility has no piece art to
        // miss. Read from the synced flag like allowsRideType, so every peer decides alike.
        if (attempt.kind == Sim::BuildAttemptKind::trackPiece && !IsOpenTrackPieceBuildable(gameState, attempt.rideType, attempt.trackType))
            return STR_ZOO_TRACK_PIECE_NOT_OPEN;
        if (!IsZooPark(_speciesLookup))
            return kStringIdNone;
        if (attempt.kind == Sim::BuildAttemptKind::wall)
            return RefuseWall(gameState, attempt);
        const EnclosureMapView view;
        const auto evidence = PenEvidenceOf(gameState);
        switch (attempt.kind)
        {
            case Sim::BuildAttemptKind::trackPiece:
                return RefuseTrackPiece(view, evidence, attempt);
            case Sim::BuildAttemptKind::pathSideWallCut:
                return RefuseWallCut(view, evidence, attempt);
            case Sim::BuildAttemptKind::mazePiece:
                return RefuseBuildInPen(view, evidence, BuildKind::maze, attempt.tile, attempt.z);
            case Sim::BuildAttemptKind::rideEntranceExit:
                return RefuseBuildInPen(view, evidence, BuildKind::entrance, attempt.tile, attempt.z);
            case Sim::BuildAttemptKind::wall:
                return kStringIdNone; // handled above, before the pens are read
            case Sim::BuildAttemptKind::smallScenery:
                // The water trough is the one service object placed by hand: food is delivered by keepers to a feed
                // point outside the pens, so it has no placement to refuse (D-2905).
                if (LoadedSceneryHasTag(attempt.entry, kWaterTag) && IsFootingInPen(view, evidence, attempt.tile))
                    return STR_ZOO_ON_FOOTING;
                return kStringIdNone;
        }
        return kStringIdNone;
    }

    std::vector<Sim::ModuleObjectiveOption> ZooModule::objectiveOptions(const GameState_t&) const
    {
        return IsZooPark(_speciesLookup) ? ZooObjectiveOptions() : std::vector<Sim::ModuleObjectiveOption>{};
    }

    void ZooModule::onReset(GameState_t& gameState)
    {
        GetZooState(gameState).patientAssignments.reset();
    }

    void ZooModule::readWriteChunk(OrcaStream& os, GameState_t& gameState)
    {
        ReadWriteZooParkChunk(os, GetZooState(gameState), gameState);
    }

    void ZooModule::onPostLoad(GameState_t& gameState)
    {
        GetZooState(gameState).patientAssignments.reset();
        const EnclosureMapView view;
        // Read before RecomputeEnclosures drops a pen the saved registry still holds. A hanging ride built to the M18
        // clearance now has its car inside the pen (D-2906); there is no migration, the log says which ride and pen.
        if (IsZooPark(_speciesLookup))
        {
            for (const auto& found : FindHangingRidesInPens(gameState, view, PenEvidenceOf(gameState)))
            {
                const auto* ride = GetRide(found.ride);
                LOG_WARNING(
                    "Zoo: ride \"%s\" hangs into the pen at (%d, %d): its car is below the pen's clearance, so the pen "
                    "is open",
                    ride != nullptr ? ride->getName().c_str() : "?", found.tile.x, found.tile.y);
            }
        }
        RecomputeEnclosures(gameState, _speciesLookup);
        auto& zoo = GetZooState(gameState);
        SanitiseLifecycleOnLoad(gameState, _speciesLookup, zoo.lifecycleFromLegacyPark);
        zoo.lifecycleFromLegacyPark = false;
        ReleaseAbandonedCare(gameState);
        // A trough already on a footing is left where it is (D-2908): nothing on the map changes, the log says where.
        const auto evidence = PenEvidenceOf(gameState);
        for (const auto& tile : FindServiceObjectsOnFootings(gameState, view, evidence))
            LOG_WARNING("Zoo: a trough stands on a ride support footing at (%d, %d)", tile.x, tile.y);
    }

    // D-2214: the lifecycle and care totals are the scenario's (birthsBy reads births), so a park that starts afresh
    // as a scenario starts them at zero. Its animals and their conditions stay.
    void ZooModule::onScenarioReset(GameState_t& gameState)
    {
        auto& zoo = GetZooState(gameState);
        zoo.lifecycleTotals = {};
        zoo.careTotals = {};
        // The only read of this machine's graphics on the sim side: the host starting the scenario fixes it for the
        // park (D-2825).
        zoo.features.openArtOnly = _lacksRct2Art();
    }
} // namespace OpenRCT2::Zoo
