/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalList.h"

#include "../../entity/EntityList.h"
#include "../enclosure/EnclosureRegistry.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"
#include "AnimalLifeSummary.h"
#include "AnimalWindowLines.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        AnimalListStatus StatusOf(const Animal& animal, const AnimalObject* species)
        {
            if (animal.isPregnant())
                return AnimalListStatus::pregnant;
            return animal.lifeStage(species) == LifeStage::juvenile ? AnimalListStatus::juvenile : AnimalListStatus::adult;
        }

        // Lifecycle-less animals sort after every animal that has one, whatever the direction of the stat.
        template<typename TKey>
        auto ByKeyThenLifecycle(TKey key)
        {
            return [key](const AnimalListRow& a, const AnimalListRow& b) {
                if (a.hasLifecycle != b.hasLifecycle)
                    return a.hasLifecycle;
                return key(a) < key(b);
            };
        }
    } // namespace

    std::vector<AnimalListRow> BuildAnimalList(const EnclosureRegistry& enclosures, const AnimalSpeciesLookup& species)
    {
        std::vector<AnimalListRow> rows;
        for (const auto* animal : EntityList<Animal>())
        {
            const auto* object = species ? species(animal->speciesIndex) : nullptr;
            const auto life = SummariseAnimalLife(*animal, object, false);
            const auto home = HomeLineOf(*animal, life.escape, enclosures);
            const auto atPen = home.kind == HomeLineKind::pen || home.kind == HomeLineKind::takenBackToPen;

            const auto needs = animal->needs();
            rows.push_back({
                .id = animal->id,
                .species = animal->speciesIndex,
                .pen = atPen ? home.pen : EnclosureId::GetNull(),
                .welfare = animal->welfare,
                .health = needs.health,
                .fullness = needs.food,
                .hasLifecycle = life.hasLifecycle,
                .ageDays = life.ageDays,
                .sex = life.sex,
                .status = StatusOf(*animal, object),
            });
        }
        std::stable_sort(rows.begin(), rows.end(), [](const AnimalListRow& a, const AnimalListRow& b) {
            return a.id.ToUnderlying() < b.id.ToUnderlying();
        });
        return rows;
    }

    void SortAnimalList(std::vector<AnimalListRow>& rows, AnimalListStat stat)
    {
        switch (stat)
        {
            case AnimalListStat::welfare:
                std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.welfare < b.welfare; });
                break;
            case AnimalListStat::health:
                std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.health < b.health; });
                break;
            case AnimalListStat::hunger:
                std::stable_sort(
                    rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.fullness < b.fullness; });
                break;
            case AnimalListStat::age:
                std::stable_sort(
                    rows.begin(), rows.end(), ByKeyThenLifecycle([](const AnimalListRow& r) { return -int32_t{ r.ageDays }; }));
                break;
            case AnimalListStat::sex:
                std::stable_sort(
                    rows.begin(), rows.end(),
                    ByKeyThenLifecycle([](const AnimalListRow& r) { return static_cast<uint8_t>(r.sex); }));
                break;
            case AnimalListStat::status:
                std::stable_sort(
                    rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.status < b.status; });
                break;
            case AnimalListStat::count:
                break;
        }
    }
} // namespace OpenRCT2::Zoo
