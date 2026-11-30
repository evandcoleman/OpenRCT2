/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ScenarioPlayers.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../object/ObjectManager.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "../harness/ScriptedParkBuilder.h"
#include "../lifecycle/Lifecycle.h"
#include "../object/AnimalObject.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        const AnimalObject* SpeciesObject(std::string_view id)
        {
            auto& objects = GetContext()->GetObjectManager();
            const auto index = objects.GetLoadedObjectEntryIndex(id);
            return index == kObjectEntryIndexNull ? nullptr : objects.GetLoadedObject<AnimalObject>(index);
        }

        const AnimalObject* SpeciesObject(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        }

        // Read only: a zoo park always has its state, so getOrCreate creates nothing here.
        const ZooState& ReadZooState(const GameState_t& gameState)
        {
            return GetZooState(const_cast<GameState_t&>(gameState));
        }
    } // namespace

    PlayerStep Step(std::string name, std::function<void(ScriptedParkBuilder&)> act)
    {
        return PlayerStep{ std::move(name), nullptr, std::move(act) };
    }

    PlayerStep StepWhen(
        std::string name, std::function<bool(const GameState_t&)> ready, std::function<void(ScriptedParkBuilder&)> act)
    {
        return PlayerStep{ std::move(name), std::move(ready), std::move(act) };
    }

    PlayerStep Repeat(
        std::string name, std::function<bool(const GameState_t&)> ready, std::function<void(ScriptedParkBuilder&)> act)
    {
        return PlayerStep{ std::move(name), std::move(ready), std::move(act), true };
    }

    std::vector<StockedPen> SurveyPens(const GameState_t& gameState)
    {
        std::vector<StockedPen> pens;
        for (const auto& enclosure : ReadZooState(gameState).enclosures.all())
        {
            if (enclosure.tiles.empty())
                continue;
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->enclosure != enclosure.id)
                    continue;
                const auto* species = SpeciesObject(animal->speciesIndex);
                if (species == nullptr)
                    break;
                const auto tiles = static_cast<uint32_t>(enclosure.tiles.size());
                pens.push_back({ enclosure.tiles.front(), std::string(species->GetIdentifier()),
                                 PenCapacity(tiles, species->getSpecies().spacePerAnimal) });
                break;
            }
        }
        return pens;
    }

    uint32_t PenHeadcount(const GameState_t& gameState, const TileCoordsXY& tile)
    {
        const auto pen = ReadZooState(gameState).enclosures.findByTile(tile);
        if (!pen)
            return 0;
        uint32_t count = 0;
        for (const auto* animal : EntityList<Animal>())
            count += animal->isHoused() && animal->enclosure == *pen ? 1 : 0;
        return count;
    }

    std::optional<money64> SpeciesPrice(std::string_view species)
    {
        const auto* object = SpeciesObject(species);
        if (object == nullptr)
            return std::nullopt;
        return object->getSpecies().price;
    }

    bool CanAfford(const GameState_t& gameState, money64 amount, money64 reserve)
    {
        return gameState.park.cash >= amount + reserve;
    }

    std::optional<StockedPen> PenToRestock(const GameState_t& gameState, std::span<const StockedPen> pens, money64 reserve)
    {
        for (const auto& pen : pens)
        {
            const auto price = SpeciesPrice(pen.species);
            if (price && CanAfford(gameState, *price, reserve) && PenHeadcount(gameState, pen.tile) < pen.capacity)
                return pen;
        }
        return std::nullopt;
    }

    namespace
    {
        // `a` is older than `b`, or as old and bought first.
        bool IsOlder(const Animal* a, const Animal* b)
        {
            return a->ageDays != b->ageDays ? a->ageDays > b->ageDays : a->id.ToUnderlying() < b->id.ToUnderlying();
        }

        // The oldest of `animals` that `matches`, or nullptr.
        template<typename Pred>
        const Animal* Oldest(const std::vector<const Animal*>& animals, Pred matches)
        {
            const Animal* oldest = nullptr;
            for (const auto* animal : animals)
            {
                if (matches(animal) && (oldest == nullptr || IsOlder(animal, oldest)))
                    oldest = animal;
            }
            return oldest;
        }
    } // namespace

    std::optional<EntityId> SurplusAnimal(const GameState_t& gameState, const StockedPen& pen)
    {
        const auto* species = SpeciesObject(pen.species);
        const auto enclosure = ReadZooState(gameState).enclosures.findByTile(pen.tile);
        if (species == nullptr || !species->getSpecies().lifecycle.has_value() || !enclosure)
            return std::nullopt;
        const auto& life = *species->getSpecies().lifecycle;

        std::vector<const Animal*> animals;
        uint32_t reservedYoung = 0;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->isHoused() && animal->enclosure == *enclosure)
            {
                animals.push_back(animal);
                reservedYoung += animal->litter;
            }
        }
        if (static_cast<uint32_t>(animals.size()) + reservedYoung + life.litterMax <= pen.capacity)
            return std::nullopt;

        const auto isAdult = [species](const Animal* a) { return a->lifeStage(species) == LifeStage::adult; };
        const auto* male = Oldest(animals, [&](const Animal* a) { return a->sex == AnimalSex::male && isAdult(a); });
        const auto* hen = Oldest(animals, [&](const Animal* a) {
            return a->sex == AnimalSex::female && isAdult(a) && !a->isPregnant() && a->breedCooldownDays == 0
                && a->welfare >= life.minBreedingWelfare;
        });
        if (male == nullptr || hen == nullptr)
            return std::nullopt;

        const Animal* youngest = nullptr;
        for (const auto* animal : animals)
        {
            if (animal != male && animal != hen && !animal->isPregnant() && !animal->isInCare()
                && (youngest == nullptr || IsOlder(youngest, animal)))
                youngest = animal;
        }
        if (youngest == nullptr)
            return std::nullopt;
        return youngest->id;
    }

    PlayerStep RestockStep(std::function<std::vector<StockedPen>()> pens, money64 reserve)
    {
        return Repeat(
            "restock", [pens, reserve](const GameState_t& gs) { return PenToRestock(gs, pens(), reserve).has_value(); },
            [pens, reserve](ScriptedParkBuilder& b) {
                if (const auto pen = PenToRestock(getGameState(), pens(), reserve))
                    b.animal(pen->tile, pen->species);
            });
    }

    namespace
    {
        constexpr std::string_view kZebra = "zoo.animal.zebra";
        constexpr std::string_view kTortoise = "zoo.animal.giant_tortoise";
        constexpr std::string_view kMacaw = "zoo.animal.scarlet_macaw";
        constexpr std::string_view kOtter = "zoo.animal.otter";
        constexpr std::string_view kGlassWallObject = "zoo.wall.glass";
        constexpr std::string_view kNetWallObject = "zoo.wall.net";
        constexpr std::string_view kNetDoorObject = "zoo.wall.net_door";
        constexpr std::string_view kPerchPostObject = "zoo.scenery_small.perch_post";
        constexpr std::string_view kPerchBranchObject = "zoo.scenery_small.perch_branch";

        // The pen's foliage kept off `keep` (D-3611): an item laid out on one of those tiles moves to the first tile of
        // the pen (row by row) that no item, pond or the gate uses.
        PenLayout FoliageClearOf(PenLayout pen, const std::vector<TileCoordsXY>& keep, const TileCoordsXY& gate)
        {
            const auto Contains = [](const std::vector<TileCoordsXY>& tiles, const TileCoordsXY& tile) {
                return std::find(tiles.begin(), tiles.end(), tile) != tiles.end();
            };
            const auto used = [&pen, &keep, &gate, &Contains](const TileCoordsXY& tile) {
                return tile == gate || Contains(keep, tile) || Contains(pen.foliage, tile) || Contains(pen.troughs, tile)
                    || Contains(pen.enrichment, tile) || Contains(pen.ponds, tile);
            };
            for (auto& tile : pen.foliage)
            {
                if (!Contains(keep, tile))
                    continue;
                for (int32_t y = pen.min.y; y <= pen.max.y && Contains(keep, tile); y++)
                    for (int32_t x = pen.min.x; x <= pen.max.x && Contains(keep, tile); x++)
                        if (!used({ x, y }))
                            tile = { x, y };
            }
            return pen;
        }
    } // namespace

    PenSite SpinePenSite(const TileCoordsXY& min, int32_t width, int32_t depth, int32_t spineY)
    {
        const bool isNorth = min.y < spineY;
        return { min, width, depth, SpineGate(min, depth, spineY), static_cast<Direction>(isNorth ? 1 : 3) };
    }

    std::string_view FenceFor(std::string_view species)
    {
        if (species == kMacaw)
            return kNetWallObject;
        return species == kZebra || species == kTortoise ? kSteelFenceObject : kWoodFenceObject;
    }

    void Aviary(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec)
    {
        const auto& min = site.min;
        const auto& gate = site.gate;
        const TileCoordsXY post{ min.x + 1, min.y + 2 };
        const TileCoordsXY branch{ min.x + 2, min.y + 4 };
        const auto pen = FoliageClearOf(LayOutPen(min, site.width, site.depth, spec, gate), { post, branch }, gate);
        builder.fenceRect(pen.min, pen.max, kNetWallObject);
        PlaceHabitat(builder, pen, spec.surface);
        PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
        builder.removeFence(gate, site.gateEdge).fence(gate, site.gateEdge, kNetDoorObject);
        builder.scenery(post, kPerchPostObject).scenery(branch, kPerchBranchObject);
    }

    void WaterExhibit(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec, std::string_view fence)
    {
        constexpr uint8_t kPoolDepthSteps = 2;
        const auto& min = site.min;
        const auto pen = LayOutPen(min, site.width, site.depth, spec, site.gate);
        for (int32_t y = min.y + 1; y <= pen.max.y - 1; y++)
            for (int32_t x = min.x + 1; x <= min.x + 2; x++)
                builder.pool({ x, y }, kPoolDepthSteps);
        builder.exhibitRect(pen.min, pen.max, fence, kGlassWallObject, site.gateEdge);
        for (const auto& tile : pen.enrichment)
            builder.scenery(tile, kEnrichmentLogObject);
        PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
        builder.removeFence(site.gate, site.gateEdge).fence(site.gate, site.gateEdge, kGateObject);
    }

    void Pen(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec)
    {
        if (spec.species == kOtter)
        {
            WaterExhibit(builder, site, spec);
            return;
        }
        if (spec.species == kMacaw)
        {
            Aviary(builder, site, spec);
            return;
        }
        FencedPen(builder, site, spec, FenceFor(spec.species));
    }

    // BuildSpinePen with the site's own gate.
    void FencedPen(ScriptedParkBuilder& builder, const PenSite& site, const PenSpec& spec, std::string_view fence)
    {
        const auto pen = LayOutPen(site.min, site.width, site.depth, spec, site.gate);
        builder.fenceRect(pen.min, pen.max, fence);
        PlaceHabitat(builder, pen, spec.surface);
        PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
        builder.removeFence(site.gate, site.gateEdge).fence(site.gate, site.gateEdge, kGateObject);
    }

    bool CanAffordPen(const GameState_t& gameState, std::string_view species, uint32_t animals)
    {
        const auto price = SpeciesPrice(species);
        return price.has_value() && CanAfford(gameState, kPenBudget + *price * animals);
    }

    ScenarioPlayer MediumPlayer()
    {
        auto pens = std::make_shared<std::vector<StockedPen>>();
        return {
            Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
            Step("survey the pens", [pens](ScriptedParkBuilder&) { *pens = SurveyPens(getGameState()); }),
            RestockStep([pens] { return *pens; }),
        };
    }
} // namespace OpenRCT2::Zoo
