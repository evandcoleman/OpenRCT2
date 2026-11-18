/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalCare.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/Staff.h"
#include "../../localisation/StringIds.h"
#include "../../scenario/Scenario.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "../lifecycle/AnimalLifecycle.h"
#include "../staff/PenVisit.h"
#include "../welfare/DungLevel.h"

#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool IsWorkingCarer(GameState_t& gameState, EntityId carer)
        {
            if (carer.IsNull())
                return false;
            const auto* staff = gameState.entities.getEntity<Staff>(carer);
            if (staff == nullptr || staff->state != PeepState::tendingEnclosure)
                return false;
            const auto kind = PenVisit::KindOf(*staff);
            return kind == PenVisit::TaskKind::treat || kind == PenVisit::TaskKind::recapture;
        }

        const CareParams* CareOf(const SpeciesLookup& speciesLookup, ObjectEntryIndex index)
        {
            const auto* species = speciesLookup(index);
            if (species == nullptr || !species->getSpecies().care.has_value())
                return nullptr;
            return &*species->getSpecies().care;
        }

        CareRecord RecordOf(
            const Animal& animal, const CareParams* params, const EnclosureRegistry& enclosures,
            std::span<const EnclosureDung> dung, uint8_t illnessBoost)
        {
            CareRecord record;
            record.hasCare = params != nullptr;
            record.escaped = !animal.isHoused();
            record.inCare = animal.isInCare();
            record.condition = animal.condition;
            record.conditionDays = animal.conditionDays;
            record.escapedDays = animal.escapedDays;
            record.inputs.welfare = animal.welfare;
            record.inputs.health = animal.health;
            record.inputs.social = animal.social;
            record.inputs.escaped = record.escaped;
            record.inputs.illnessBoost = illnessBoost;
            if (const auto* home = animal.isHoused() ? enclosures.get(animal.enclosure) : nullptr)
                record.inputs.dungPenalty = DungPenalty(DungIn(dung, animal.enclosure), home->tiles.size());
            return record;
        }
    } // namespace

    void ReleaseAbandonedCare(GameState_t& gameState)
    {
        for (auto* animal : EntityList<Animal>())
        {
            if (IsWorkingCarer(gameState, animal->carerId))
                continue;
            if (!animal->carerId.IsNull() || animal->isInCare())
                animal->releaseFromCarer();
        }
    }

    CareDayResult RunCareDay(GameState_t& gameState, const SpeciesLookup& speciesLookup, uint8_t illnessBoost)
    {
        auto& zoo = GetZooState(gameState);
        const auto dung = CountDungByEnclosure(zoo.enclosures);
        const CareRng rng = [](uint32_t max) { return max == 0 ? 0u : ScenarioRandMax(max); };
        CareDayResult result;
        std::vector<Animal*> dying;
        std::vector<Animal*> removed;
        for (auto* animal : EntityList<Animal>())
        {
            const auto* params = CareOf(speciesLookup, animal->speciesIndex);
            const auto day = AdvanceCareDay(params, RecordOf(*animal, params, zoo.enclosures, dung, illnessBoost), rng);
            animal->condition = day.record.condition;
            animal->conditionDays = day.record.conditionDays;
            animal->escapedDays = day.record.escapedDays;
            result.illnesses += day.fellIll ? 1 : 0;
            result.injuries += day.gotInjured ? 1 : 0;
            if (params != nullptr && DiesOfCondition(animal->condition, animal->health))
                dying.push_back(animal);
            else if (day.removeEscapee)
                removed.push_back(animal);
        }
        for (auto* animal : dying)
            RemoveDeadAnimal(gameState, *animal, speciesLookup(animal->speciesIndex), STR_ZOO_NEWS_ANIMAL_DIED_OF_ILLNESS);
        // Ten days loose: a sanctuary takes it, with no refund (D-2112).
        for (auto* animal : removed)
            RemoveAnimalWithNews(gameState, *animal, speciesLookup(animal->speciesIndex), STR_ZOO_NEWS_ANIMAL_TO_SANCTUARY);
        result.illnessDeaths = static_cast<uint32_t>(dying.size());
        result.escapeesRemoved = static_cast<uint32_t>(removed.size());
        zoo.careTotals.escapeesRemoved += result.escapeesRemoved;
        zoo.careTotals.illnesses += result.illnesses;
        zoo.careTotals.injuries += result.injuries;
        zoo.careTotals.illnessDeaths += result.illnessDeaths;
        return result;
    }
} // namespace OpenRCT2::Zoo
