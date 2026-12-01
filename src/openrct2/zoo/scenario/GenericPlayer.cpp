/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "GenericPlayer.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Staff.h"
#include "../../object/ObjectList.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"
#include "../../world/tile_element/Slope.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../ZooState.h"
#include "../aquarium/AquariumRide.h"
#include "../aquarium/AquariumRules.h"
#include "../aquarium/AquariumState.h"
#include "../care/Care.h"
#include "../entity/Animal.h"
#include "../harness/ScriptedParkBuilder.h"
#include "../lifecycle/Lifecycle.h"
#include "../object/AnimalObject.h"
#include "../research/AnimalResearch.h"
#include "../welfare/HabitatScore.h"
#include "StarterScenarios.h"
#include "ZooObjectives.h"

#include <algorithm>
#include <array>
#include <functional>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <string>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Staffing: a vet always, and one more for every kIllPerVet animals ill or hurt, up to kMaxVets; a keeper for
        // every kAnimalsPerKeeper animals.
        constexpr uint32_t kIllPerVet = 3;
        constexpr uint32_t kMaxVets = 4;
        constexpr uint32_t kAnimalsPerKeeper = 10;
        // D-3827: under avgWelfareBy a keeper for every kWelfareAnimalsPerKeeper animals, so pens are fed and cleaned
        // more often, and no animal bought once the park houses kWelfareHeadroomPercent of the target.
        constexpr uint32_t kWelfareAnimalsPerKeeper = 5;
        constexpr uint32_t kWelfareHeadroomPercent = 110;
        // D-3829: each staff member is paid a quarter of the month's wage every week (FinancePayWages).
        constexpr money64 kPayPacketsPerMonth = 4;
        // A new pen is sized for kPenHeadcount at the species' space, at least kMinPenSide and at most kMaxPenSide a
        // side; for a welfare objective it is kRoomyPercent of that, so the same animals have room to spare.
        constexpr uint32_t kPenHeadcount = 6;
        constexpr uint32_t kRoomyPercent = 150;
        constexpr int32_t kMinPenSide = 4;
        constexpr int32_t kMaxPenSide = 8;
        // S7b: an aviary or a water exhibit is the starters' 4x6 slot. Measured on generic-plot without its animals, the
        // aviary (net, perches, habitat) costs about £550 and the water exhibit (glass, the pool dug and flooded) about
        // £1,290; the budgets leave room for steel sides and dearer ground.
        constexpr int32_t kExhibitWidth = 4;
        constexpr int32_t kExhibitDepth = 6;
        constexpr money64 kAviaryBudget = 1000.00_GBP;
        constexpr money64 kWaterExhibitBudget = 2000.00_GBP;
        // kPenBudget pays for a 4x6 pen's 24 tiles and 20 fence panels; a pen of another size scales it by whichever
        // of the two it has more of.
        constexpr uint64_t kBudgetTiles = 24;
        constexpr uint64_t kBudgetPanels = 20;
        // A species that wades or drinks from a pool gets this many flooded tiles (the starters' flamingo pens).
        constexpr uint32_t kFloodedPonds = 2;
        constexpr uint32_t kPair = 2;
        constexpr uint32_t kPercent = 100;
        // ScriptedParkBuilder::fence's edges: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        constexpr std::array<TileCoordsXY, 4> kEdgeOffsets{ { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } } };

        uint32_t CeilDiv(uint32_t a, uint32_t b)
        {
            return (a + b - 1) / b;
        }

        // Read only: a zoo park always has its state, so getOrCreate creates nothing here.
        const ZooState& ReadZooState(const GameState_t& gameState)
        {
            return GetZooState(const_cast<GameState_t&>(gameState));
        }

        struct Census
        {
            uint32_t animals{};
            uint32_t ill{};
            uint32_t vets{};
            uint32_t keepers{};
            std::set<ObjectEntryIndex> species;
        };

        Census TakeCensus()
        {
            Census census;
            for (const auto* animal : EntityList<Animal>())
            {
                census.animals++;
                census.ill += animal->condition != AnimalCondition::none ? 1 : 0;
                census.species.insert(animal->speciesIndex);
            }
            for (const auto* staff : EntityList<Staff>())
            {
                census.vets += staff->assignedStaffType == StaffType::vet ? 1 : 0;
                census.keepers += staff->assignedStaffType == StaffType::zookeeper ? 1 : 0;
            }
            return census;
        }

        uint32_t VetsWanted(const Census& census)
        {
            return std::min(kMaxVets, std::max(1u, CeilDiv(census.ill, kIllPerVet)));
        }

        uint32_t KeepersWanted(const Census& census, ZooObjectiveKind kind)
        {
            const auto perKeeper = kind == ZooObjectiveKind::avgWelfareBy ? kWelfareAnimalsPerKeeper : kAnimalsPerKeeper;
            return CeilDiv(census.animals, perKeeper);
        }

        // The next weekly payroll, as FinancePayWages charges it: every staff member's pay packet.
        money64 WeeklyPayroll()
        {
            money64 payroll = 0;
            for (const auto* staff : EntityList<Staff>())
                payroll += GetStaffWage(staff->assignedStaffType) / kPayPacketsPerMonth;
            return payroll;
        }

        // D-3829 (D-3800): a hire needs the cash for the next payroll with the new hand on it, so the payday after it
        // cannot take cash below zero; no reserve applies, so a vet comes whenever that payroll is covered.
        bool CanAffordHire(const GameState_t& gameState, StaffType type)
        {
            return CanAfford(gameState, WeeklyPayroll() + GetStaffWage(type) / kPayPacketsPerMonth);
        }

        // D-3827: a welfare objective's headcount, with room to spare, is housed: buying more would only dilute the mean.
        bool WelfareHeadcountMet(const GameState_t& gameState, const std::optional<ZooObjectiveSpec>& goal)
        {
            if (!goal || goal->kind != ZooObjectiveKind::avgWelfareBy)
                return false;
            const auto wanted = CeilDiv(goal->target * kWelfareHeadroomPercent, kPercent);
            return CollectZooObjectiveFacts(gameState).housedAnimals >= wanted;
        }

        // ---- Species ----
        // A species and the exhibit the player houses it in.
        struct Candidate
        {
            std::string_view id;
            const AnimalSpecies* species{};
            ObjectEntryIndex index{};
            ExhibitKind kind{ ExhibitKind::pen };
        };

        // The exhibit a species gets (S7b): a fenced pen when it lives in one and needs no pool, else an aviary, else a
        // water exhibit. A tank species is not housed on the map (PlanTank stocks it). `wanted` asks for that kind.
        std::optional<ExhibitKind> HomeKind(const AnimalSpecies& species, std::optional<ExhibitKind> wanted)
        {
            const auto& habitat = species.habitat;
            const bool needsPool = habitat.water.has_value();
            const auto fits = [&](ExhibitKind kind) {
                switch (kind)
                {
                    case ExhibitKind::pen:
                        return habitat.acceptsKind(kind) && !needsPool && !species.canFly();
                    case ExhibitKind::aviary:
                        return habitat.acceptsKind(kind) && !needsPool;
                    case ExhibitKind::water:
                        return habitat.acceptsKind(kind);
                    default:
                        return false;
                }
            };
            if (wanted)
                return fits(*wanted) ? wanted : std::nullopt;
            for (const auto kind : { ExhibitKind::pen, ExhibitKind::aviary, ExhibitKind::water })
                if (fits(kind))
                    return kind;
            return std::nullopt;
        }

        // Species the park can buy now and house on the map: researched and living as entities.
        std::vector<Candidate> HousableSpecies(const GameState_t& gameState, std::optional<ExhibitKind> wanted)
        {
            auto& objects = GetContext()->GetObjectManager();
            std::vector<Candidate> out;
            const auto count = getObjectEntryGroupCount(ObjectType::animal);
            for (size_t i = 0; i < count; i++)
            {
                const auto index = static_cast<ObjectEntryIndex>(i);
                const auto* object = objects.GetLoadedObject<AnimalObject>(index);
                if (object == nullptr || !IsSpeciesResearched(gameState, index))
                    continue;
                const auto& species = object->getSpecies();
                if (species.isDisplayOnly() || species.price <= 0)
                    continue;
                if (const auto kind = HomeKind(species, wanted))
                    out.push_back({ object->GetIdentifier(), &species, index, *kind });
            }
            return out;
        }

        bool Cheaper(const Candidate& a, const Candidate& b)
        {
            return a.species->price != b.species->price ? a.species->price < b.species->price : a.id < b.id;
        }

        // The objective's species (D-3805): the cheapest a head, of those the park lacks for speciesCount and of the
        // breeders for birthsBy; only those that live in `wanted` when it is set.
        std::optional<Candidate> ChooseSpecies(
            const GameState_t& gameState, ZooObjectiveKind kind, const Census& census, std::optional<ExhibitKind> wanted)
        {
            auto pool = HousableSpecies(gameState, wanted);
            std::erase_if(pool, [kind, &census](const Candidate& c) {
                if (kind == ZooObjectiveKind::speciesCount)
                    return census.species.contains(c.index);
                if (kind == ZooObjectiveKind::birthsBy)
                    return !c.species->lifecycle.has_value();
                return false;
            });
            const auto it = std::min_element(pool.begin(), pool.end(), Cheaper);
            return it == pool.end() ? std::nullopt : std::optional<Candidate>(*it);
        }

        // ---- Pens ----
        // Finds a `width` x `depth` pen site (FindPenSite's rules) on the map as the day's plan sees it.
        using SiteFinder = std::function<std::optional<PenSite>(int32_t width, int32_t depth)>;

        struct PenPlan
        {
            Candidate species;
            PenSite site;
            uint32_t animals{};
            bool pair{};
        };

        std::pair<int32_t, int32_t> PenShape(const Candidate& candidate, ZooObjectiveKind kind)
        {
            // The aviary's perches and the water exhibit's pool are laid out for the starters' 4x6 slot (M21).
            if (candidate.kind != ExhibitKind::pen)
                return { kExhibitWidth, kExhibitDepth };
            uint32_t tiles = std::max<uint32_t>(candidate.species->spacePerAnimal, 1) * kPenHeadcount;
            if (kind == ZooObjectiveKind::avgWelfareBy)
                tiles = tiles * kRoomyPercent / kPercent;
            int32_t width = kMinPenSide;
            while (width < kMaxPenSide && static_cast<uint32_t>(width * width) < tiles)
                width++;
            const auto depth = std::clamp(
                static_cast<int32_t>(CeilDiv(tiles, static_cast<uint32_t>(width))), kMinPenSide, kMaxPenSide);
            return { width, depth };
        }

        money64 PenBudget(int32_t width, int32_t depth, ExhibitKind kind)
        {
            if (kind == ExhibitKind::aviary)
                return kAviaryBudget;
            if (kind == ExhibitKind::water)
                return kWaterExhibitBudget;
            const auto tiles = static_cast<uint64_t>(width) * depth;
            const auto panels = 2 * static_cast<uint64_t>(width + depth);
            const auto scale = std::max(tiles * kBudgetPanels, panels * kBudgetTiles);
            const auto unit = kBudgetTiles * kBudgetPanels;
            return static_cast<money64>((static_cast<uint64_t>(kPenBudget) * scale + unit - 1) / unit);
        }

        // The species' habitat over `tiles`: its water, enrichment, cover and ground. A water exhibit's pool is its water.
        PenSpec HabitatFor(const Candidate& candidate, uint32_t tiles)
        {
            const auto& habitat = candidate.species->habitat;
            const bool hasPool = candidate.kind == ExhibitKind::water;
            PenSpec spec{};
            spec.species = candidate.id;
            spec.troughs = !hasPool && habitat.needsWater && !habitat.needsFloodedWater ? 1 : 0;
            spec.ponds = !hasPool && (habitat.needsFloodedWater || habitat.wades) ? kFloodedPonds : 0;
            spec.enrichmentItems = std::min<uint32_t>(candidate.species->enrichmentWanted, kMaxPenItems);
            spec.foliageItems = CeilDiv(WantedShadeShare(habitat) * tiles, kPercent);
            spec.surface = habitat.preferredSurface;
            return spec;
        }

        std::string_view FenceForStrength(uint8_t strength)
        {
            return strength <= kMinBarrierStrength ? kWoodFenceObject : kSteelFenceObject;
        }

        std::optional<PenPlan> PlanPen(
            const GameState_t& gameState, ZooObjectiveKind kind, const Census& census, const SiteFinder& findSite,
            std::optional<ExhibitKind> wanted = std::nullopt)
        {
            const auto species = ChooseSpecies(gameState, kind, census, wanted);
            if (!species)
                return std::nullopt;
            auto [width, depth] = PenShape(*species, kind);
            const bool pair = kind == ZooObjectiveKind::birthsBy;
            const auto capacity = PenCapacity(static_cast<uint32_t>(width * depth), species->species->spacePerAnimal);
            const auto animals = pair ? kPair : std::min(std::max<uint32_t>(kPair, species->species->habitat.groupMin), capacity);
            const auto cost = PenBudget(width, depth, species->kind) + species->species->price * animals;
            if (animals == 0 || !CanAfford(gameState, cost, kGenericReserve))
                return std::nullopt;
            auto site = findSite(width, depth);
            if (!site && width != depth && species->kind == ExhibitKind::pen)
                site = findSite(depth, width);
            if (!site)
                return std::nullopt;
            return PenPlan{ *species, *site, animals, pair };
        }

        void BuildPen(ScriptedParkBuilder& builder, const PenPlan& plan)
        {
            const auto& site = plan.site;
            auto spec = HabitatFor(plan.species, static_cast<uint32_t>(site.width * site.depth));
            spec.animals = plan.pair ? 0 : plan.animals;
            const auto fence = FenceForStrength(plan.species.species->habitat.barrierStrength);
            switch (plan.species.kind)
            {
                case ExhibitKind::aviary:
                    Aviary(builder, site, spec);
                    break;
                case ExhibitKind::water:
                    WaterExhibit(builder, site, spec, fence);
                    break;
                default:
                    FencedPen(builder, site, spec, fence);
                    break;
            }
            if (!plan.pair)
                return;
            const auto layout = LayOutPen(site.min, site.width, site.depth, spec, site.gate);
            PlaceAnimals(builder, layout, 0, 1, spec.species, AnimalSex::female);
            PlaceAnimals(builder, layout, 1, 1, spec.species, AnimalSex::male);
        }

        // ---- Tanks (S7b) ----
        // A species for a tank an aquarium already has: one the park houses nowhere yet, the cheapest that fits.
        struct TankPlan
        {
            RideId ride;
            uint8_t tank{};
            std::string_view species;
            int16_t count{};
        };

        // Species housed anywhere: as animals, or stocked in a tank.
        std::set<ObjectEntryIndex> HousedSpecies(const GameState_t& gameState, const Census& census)
        {
            auto housed = census.species;
            for (const auto& record : ReadZooState(gameState).aquariums.aquariums)
                for (const auto& tank : record.tanks)
                    for (const auto& row : tank.stock)
                        housed.insert(row.species);
            return housed;
        }

        std::optional<TankPlan> PlanTank(const GameState_t& gameState, const Census& census)
        {
            auto& objects = GetContext()->GetObjectManager();
            const auto housed = HousedSpecies(gameState, census);
            std::vector<Candidate> pool;
            const auto count = getObjectEntryGroupCount(ObjectType::animal);
            for (size_t i = 0; i < count; i++)
            {
                const auto index = static_cast<ObjectEntryIndex>(i);
                const auto* object = objects.GetLoadedObject<AnimalObject>(index);
                if (object != nullptr && object->getSpecies().display.has_value() && object->getSpecies().price > 0
                    && !housed.contains(index) && IsSpeciesAvailable(gameState, index))
                    pool.push_back({ object->GetIdentifier(), &object->getSpecies(), index, ExhibitKind::tank });
            }
            std::sort(pool.begin(), pool.end(), Cheaper);
            const auto lookup = TankSpeciesFrom(
                [&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); });
            for (const auto& record : ReadZooState(gameState).aquariums.aquariums)
            {
                if (GetAquarium(record.ride) == nullptr)
                    continue;
                for (size_t tank = 0; tank < record.tanks.size(); tank++)
                {
                    const auto& here = record.tanks[tank];
                    for (const auto& candidate : pool)
                    {
                        const auto& traits = *candidate.species->display;
                        const auto stock = std::max<uint32_t>(traits.groupMin, 1);
                        if (CanStock(here.kind, TankLoad(here, lookup), CountOf(here, candidate.index), traits, stock)
                                != StockRefusal::none
                            || !CanAfford(gameState, candidate.species->price * stock, kGenericReserve))
                            continue;
                        return TankPlan{ record.ride, static_cast<uint8_t>(tank), candidate.id, static_cast<int16_t>(stock) };
                    }
                }
            }
            return std::nullopt;
        }

        // The pens worth restocking: those whose species the park has researched (a prebuilt pen may hold one it has not).
        std::vector<StockedPen> ResearchedPens(const GameState_t& gameState)
        {
            auto pens = SurveyPens(gameState);
            auto& objects = GetContext()->GetObjectManager();
            std::erase_if(pens, [&](const StockedPen& pen) {
                const auto index = objects.GetLoadedObjectEntryIndex(pen.species);
                return index == kObjectEntryIndexNull || !IsSpeciesResearched(gameState, index);
            });
            return pens;
        }

        using Move = std::function<void(ScriptedParkBuilder&)>;

        Move BuildMove(PenPlan plan)
        {
            return [plan = std::move(plan)](ScriptedParkBuilder& b) { BuildPen(b, plan); };
        }

        Move StockMove(const TankPlan& plan)
        {
            return [plan](ScriptedParkBuilder& b) { b.currentRide(plan.ride).stockTank(plan.tank, plan.species, plan.count); };
        }

        // The exhibit kind the objective still needs a species in (M21, D-3111), if any.
        std::optional<ExhibitKind> MissingKind(const GameState_t& gameState, const std::optional<ZooObjectiveSpec>& goal)
        {
            if (!goal || !goal->requiredKind)
                return std::nullopt;
            const auto facts = CollectZooObjectiveFacts(gameState);
            return facts.speciesInKind[static_cast<size_t>(*goal->requiredKind)] == 0 ? goal->requiredKind : std::nullopt;
        }

        // The day's move, the first of GenericPlayer.h's list that applies; nullopt when there is nothing to do.
        std::optional<Move> NextMove(const GameState_t& gameState, const SiteFinder& findSite)
        {
            const auto goal = ZooObjectiveFromObjective(gameState.scenarioOptions.objective);
            const auto kind = goal ? goal->kind : ZooObjectiveKind::animalsBy;
            const auto census = TakeCensus();
            if (census.vets < VetsWanted(census) && CanAffordHire(gameState, StaffType::vet))
                return [](ScriptedParkBuilder& b) { b.vet(); };
            if (census.keepers < KeepersWanted(census, kind) && CanAfford(gameState, 0, kGenericReserve))
                return [](ScriptedParkBuilder& b) { b.zookeeper(); };
            if (WelfareHeadcountMet(gameState, goal))
                return std::nullopt;
            if (const auto missing = MissingKind(gameState, goal))
            {
                if (*missing == ExhibitKind::tank)
                {
                    if (const auto plan = PlanTank(gameState, census))
                        return StockMove(*plan);
                }
                else if (auto plan = PlanPen(gameState, kind, census, findSite, missing))
                    return BuildMove(std::move(*plan));
            }
            if (kind == ZooObjectiveKind::speciesCount)
            {
                if (auto plan = PlanPen(gameState, kind, census, findSite))
                    return BuildMove(std::move(*plan));
                if (const auto plan = PlanTank(gameState, census))
                    return StockMove(*plan);
            }
            // Restocking serves a headcount or welfare goal; for species or births it would spend what a new exhibit needs.
            if (kind == ZooObjectiveKind::animalsBy || kind == ZooObjectiveKind::avgWelfareBy)
            {
                if (const auto pen = PenToRestock(gameState, ResearchedPens(gameState), kGenericReserve))
                    return [pen = *pen](ScriptedParkBuilder& b) { b.animal(pen.tile, pen.species); };
            }
            if (auto plan = PlanPen(gameState, kind, census, findSite))
                return BuildMove(std::move(*plan));
            return std::nullopt;
        }

        // ---- Sites ----
        // Each tile's surface height when it is bare, owned, flat and dry and in no enclosure; -1 otherwise.
        class BareTiles
        {
        public:
            explicit BareTiles(const GameState_t& gameState)
                : _size(gameState.mapSize)
                , _z(static_cast<size_t>(_size.x) * _size.y, -1)
            {
                const auto& enclosures = ReadZooState(gameState).enclosures;
                for (int32_t y = 1; y < _size.y - 1; y++)
                    for (int32_t x = 1; x < _size.x - 1; x++)
                        _z[index(x, y)] = BareHeight({ x, y }, enclosures);
            }

            int32_t at(int32_t x, int32_t y) const
            {
                return x < 0 || y < 0 || x >= _size.x || y >= _size.y ? -1 : _z[index(x, y)];
            }

            const TileCoordsXY& size() const
            {
                return _size;
            }

        private:
            size_t index(int32_t x, int32_t y) const
            {
                return static_cast<size_t>(y) * _size.x + x;
            }

            static int32_t BareHeight(const TileCoordsXY& tile, const EnclosureRegistry& enclosures)
            {
                const auto* first = MapGetFirstElementAt(tile);
                const auto* surface = first == nullptr ? nullptr : first->as<SurfaceElement>();
                if (surface == nullptr || !first->isLastForTile() || !surface->hasOwnership(OwnershipFlag::landOwned)
                    || surface->getSlope() != kTileSlopeFlat || surface->getWaterHeight() != 0
                    || enclosures.findByTile(tile).has_value())
                    return -1;
                return surface->getBaseZ();
            }

            TileCoordsXY _size;
            std::vector<int32_t> _z;
        };

        // A path element on the park's own land, as (x, y, base z).
        using PathKey = std::tuple<int32_t, int32_t, int32_t>;

        bool IsOwned(const TileCoordsXY& tile)
        {
            const auto* surface = MapGetSurfaceElementAt(tile);
            return surface != nullptr && surface->hasOwnership(OwnershipFlag::landOwned);
        }

        // The path elements guests and keepers can walk to from a park entrance: on the park's own land, joined edge to
        // edge (each side's edge bit set, within kMaxPathStep of each other) from a path beside an entrance. The spawn
        // path outside the entrance, and any road beyond the boundary, are left out.
        std::set<PathKey> EntrancePathNetwork(const GameState_t& gameState)
        {
            constexpr int32_t kMaxPathStep = 2 * kCoordsZStep; // a sloped path climbs one land step
            std::set<PathKey> seen;
            std::vector<PathKey> frontier;
            const auto visitAt = [&frontier](const TileCoordsXY& tile, int32_t z, std::optional<Direction> from) {
                if (!IsOwned(tile))
                    return;
                for (const auto* path : TileElementsView<PathElement>(tile))
                {
                    const bool joined = !from || (path->getEdges() & (1u << ((*from + 2) % 4))) != 0;
                    if (joined && std::abs(path->getBaseZ() - z) <= kMaxPathStep)
                        frontier.emplace_back(tile.x, tile.y, path->getBaseZ());
                }
            };
            for (const auto& entrance : gameState.park.entrances)
            {
                const TileCoordsXY at{ CoordsXY{ entrance.x, entrance.y } };
                for (const auto& offset : kEdgeOffsets)
                    visitAt({ at.x + offset.x, at.y + offset.y }, entrance.z, std::nullopt);
            }
            while (!frontier.empty())
            {
                const auto key = frontier.back();
                frontier.pop_back();
                if (!seen.insert(key).second)
                    continue;
                const auto [x, y, z] = key;
                for (const auto* path : TileElementsView<PathElement>(TileCoordsXY{ x, y }))
                {
                    if (path->getBaseZ() != z)
                        continue;
                    for (Direction edge = 0; edge < kEdgeOffsets.size(); edge++)
                        if ((path->getEdges() & (1u << edge)) != 0)
                            visitAt({ x + kEdgeOffsets[edge].x, y + kEdgeOffsets[edge].y }, z, edge);
                }
            }
            return seen;
        }

        bool IsLevelPathAt(const TileCoordsXY& tile, int32_t z, const std::set<PathKey>& network)
        {
            for (const auto* path : TileElementsView<PathElement>(tile))
            {
                if (!path->isQueue() && !path->isSloped() && path->getBaseZ() == z
                    && network.contains({ tile.x, tile.y, z }))
                    return true;
            }
            return false;
        }

        bool IsBareRect(const BareTiles& bare, const TileCoordsXY& min, int32_t width, int32_t depth, int32_t z)
        {
            for (int32_t y = min.y; y < min.y + depth; y++)
                for (int32_t x = min.x; x < min.x + width; x++)
                    if (bare.at(x, y) != z)
                        return false;
            return true;
        }

        // The first rim tile, row by row, with a level path of the entrance's network across an outer edge (edges in
        // 0..3 order).
        std::optional<std::pair<TileCoordsXY, Direction>> GateOntoPath(
            const TileCoordsXY& min, int32_t width, int32_t depth, int32_t z, const std::set<PathKey>& network)
        {
            const TileCoordsXY max{ min.x + width - 1, min.y + depth - 1 };
            for (int32_t y = min.y; y <= max.y; y++)
            {
                for (int32_t x = min.x; x <= max.x; x++)
                {
                    for (Direction edge = 0; edge < kEdgeOffsets.size(); edge++)
                    {
                        const TileCoordsXY out{ x + kEdgeOffsets[edge].x, y + kEdgeOffsets[edge].y };
                        const bool outside = out.x < min.x || out.x > max.x || out.y < min.y || out.y > max.y;
                        if (outside && IsLevelPathAt(out, z, network))
                            return std::make_pair(TileCoordsXY{ x, y }, edge);
                    }
                }
            }
            return std::nullopt;
        }

        // One pass over the map (its bare tiles and the entrance's path network) that answers FindPenSite for any shape.
        class SiteScan
        {
        public:
            explicit SiteScan(const GameState_t& gameState)
                : _bare(gameState)
                , _network(EntrancePathNetwork(gameState))
            {
            }

            std::optional<PenSite> find(int32_t width, int32_t depth) const
            {
                if (width <= 0 || depth <= 0)
                    return std::nullopt;
                for (int32_t y = 1; y + depth <= _bare.size().y - 1; y++)
                {
                    for (int32_t x = 1; x + width <= _bare.size().x - 1; x++)
                    {
                        const auto z = _bare.at(x, y);
                        if (z < 0 || !IsBareRect(_bare, { x, y }, width, depth, z))
                            continue;
                        if (const auto gate = GateOntoPath({ x, y }, width, depth, z, _network))
                            return PenSite{ { x, y }, width, depth, gate->first, gate->second };
                    }
                }
                return std::nullopt;
            }

        private:
            BareTiles _bare;
            std::set<PathKey> _network;
        };

        /**
         * D-3828: the player's site scans, one a day. A scan is kept, with every shape asked of it, for the moment it was
         * taken at (the tick and the cash in hand): the day's check and the day's move both see that moment, and nothing
         * the player does to the map leaves the cash as it was. A later moment scans afresh, so moves stay as they were.
         */
        class SiteCache
        {
        public:
            explicit SiteCache(GenericPlayerHooks hooks)
                : _hooks(std::move(hooks))
            {
            }

            SiteFinder finderFor(const GameState_t& gameState)
            {
                return [this, &gameState](int32_t width, int32_t depth) { return find(gameState, width, depth); };
            }

        private:
            using Moment = std::pair<uint32_t, money64>;
            using Shape = std::pair<int32_t, int32_t>;

            std::optional<PenSite> find(const GameState_t& gameState, int32_t width, int32_t depth)
            {
                const Moment now{ gameState.currentTicks, gameState.park.cash };
                if (!_scan || _moment != now)
                {
                    if (_hooks.onSiteScan)
                        _hooks.onSiteScan(gameState);
                    _scan.emplace(gameState);
                    _moment = now;
                    _found.clear();
                }
                const Shape shape{ width, depth };
                if (const auto it = _found.find(shape); it != _found.end())
                    return it->second;
                return _found.emplace(shape, _scan->find(width, depth)).first->second;
            }

            GenericPlayerHooks _hooks;
            std::optional<SiteScan> _scan;
            Moment _moment{};
            std::map<Shape, std::optional<PenSite>> _found;
        };
    } // namespace

    std::optional<PenSite> FindPenSite(const GameState_t& gameState, int32_t width, int32_t depth)
    {
        if (width <= 0 || depth <= 0)
            return std::nullopt;
        return SiteScan(gameState).find(width, depth);
    }

    ScenarioPlayer GenericPlayer(GenericPlayerHooks hooks)
    {
        // Shared by the step's check and its move, and by every copy of the player.
        const auto sites = std::make_shared<SiteCache>(std::move(hooks));
        return {
            Repeat(
                "manage the zoo",
                [sites](const GameState_t& gs) { return NextMove(gs, sites->finderFor(gs)).has_value(); },
                [sites](ScriptedParkBuilder& b) {
                    const auto& gs = getGameState();
                    if (const auto move = NextMove(gs, sites->finderFor(gs)))
                        (*move)(b);
                }),
        };
    }

    std::optional<ScenarioPlayer> FindScenarioPlayer(const GameState_t& gameState, PlayerStrategy strategy)
    {
        if (strategy == PlayerStrategy::generic)
            return GenericPlayer();
        return FindStarterScenarioPlayer(gameState, strategy);
    }
} // namespace OpenRCT2::Zoo
