/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooSimStats.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../entity/Staff.h"
#include "../../object/ObjectManager.h"
#include "../ZooState.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Date::GetMonth counts from March (0); the stats report calendar months.
        constexpr int32_t kFirstCalendarMonth = 3;

        std::string_view AnimalStateName(AnimalState state)
        {
            switch (state)
            {
                case AnimalState::idle:
                    return "idle";
                case AnimalState::roaming:
                    return "roaming";
                case AnimalState::goingToFood:
                    return "goingToFood";
                case AnimalState::eating:
                    return "eating";
                case AnimalState::unhoused:
                    return "unhoused";
            }
            return "unknown";
        }

        std::string_view StaffTypeName(StaffType type)
        {
            switch (type)
            {
                case StaffType::handyman:
                    return "handyman";
                case StaffType::mechanic:
                    return "mechanic";
                case StaffType::security:
                    return "security";
                case StaffType::entertainer:
                    return "entertainer";
                case StaffType::zookeeper:
                    return "zookeeper";
                case StaffType::count:
                    break;
            }
            return "unknown";
        }

        std::string SpeciesName(ObjectEntryIndex index)
        {
            const auto* object = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
            return object == nullptr ? std::string("unknown") : std::string(object->GetIdentifier());
        }

        // Mean happiness of the guests inside the park (0 with none), rounded.
        double AverageHappiness()
        {
            uint64_t sum = 0;
            uint32_t count = 0;
            for (const auto* guest : EntityList<Guest>())
            {
                if (guest->outsideOfPark)
                    continue;
                sum += guest->happiness;
                count++;
            }
            return count == 0 ? 0.0 : RoundStat(static_cast<double>(sum) / count);
        }

        std::vector<ZooSimAnimalRow> CaptureAnimals()
        {
            std::vector<ZooSimAnimalRow> rows;
            for (const auto* animal : EntityList<Animal>())
            {
                rows.push_back({ animal->id.ToUnderlying(), SpeciesName(animal->speciesIndex),
                                 animal->enclosure.IsNull() ? std::nullopt : std::optional{ animal->enclosure.ToUnderlying() },
                                 std::string(AnimalStateName(animal->state)), animal->fullness, animal->welfare });
            }
            return rows;
        }

        std::vector<ZooSimEnclosureRow> CaptureEnclosures(GameState_t& gameState)
        {
            std::vector<ZooSimEnclosureRow> rows;
            for (const auto& enclosure : GetZooState(gameState).enclosures.all())
            {
                uint32_t animals = 0;
                uint32_t welfareSum = 0;
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->enclosure != enclosure.id)
                        continue;
                    animals++;
                    welfareSum += animal->welfare;
                }
                const auto& stats = enclosure.stats;
                rows.push_back({ enclosure.id.ToUnderlying(), static_cast<uint32_t>(enclosure.tiles.size()), animals,
                                 enclosure.foodStock, stats.views,
                                 stats.views == 0 ? 0.0 : RoundStat(static_cast<double>(stats.satisfactionSum) / stats.views),
                                 animals == 0 ? 0.0 : RoundStat(static_cast<double>(welfareSum) / animals) });
            }
            return rows;
        }

        std::vector<ZooSimStaffRow> CaptureStaff()
        {
            std::vector<ZooSimStaffRow> rows;
            for (const auto* staff : EntityList<Staff>())
            {
                const bool isKeeper = staff->assignedStaffType == StaffType::zookeeper;
                rows.push_back({ staff->id.ToUnderlying(), std::string(StaffTypeName(staff->assignedStaffType)),
                                 isKeeper ? std::optional{ staff->staffAnimalsFed } : std::nullopt });
            }
            return rows;
        }
    } // namespace

    double RoundStat(double value)
    {
        return std::round(value * 100.0) / 100.0;
    }

    ZooSimSnapshot CaptureZooSimSnapshot(GameState_t& gameState)
    {
        const auto& date = gameState.date;
        const auto& park = gameState.park;
        return ZooSimSnapshot{ date.GetYear() + 1,
                               date.GetMonth() + kFirstCalendarMonth,
                               date.GetDay() + 1,
                               park.numGuestsInPark,
                               AverageHappiness(),
                               park.cash,
                               park.rating,
                               CaptureAnimals(),
                               CaptureEnclosures(gameState),
                               CaptureStaff() };
    }

    ZooSimDaySample CaptureZooSimDaySample(GameState_t& gameState, uint32_t day)
    {
        std::optional<uint8_t> minFullness;
        for (const auto* animal : EntityList<Animal>())
            minFullness = std::min<uint8_t>(minFullness.value_or(Animal::kMaxNeed), animal->fullness);

        uint32_t views = 0;
        for (const auto& enclosure : GetZooState(gameState).enclosures.all())
            views += enclosure.stats.views;

        const auto& park = gameState.park;
        return ZooSimDaySample{ day, park.numGuestsInPark, AverageHappiness(), park.cash, park.rating, minFullness, views };
    }
} // namespace OpenRCT2::Zoo
