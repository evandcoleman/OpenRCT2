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
