/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Welfare.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint8_t kMaxNeed = 255;
        constexpr uint32_t kPercent = 100;

        uint8_t ScaleToNeed(uint64_t have, uint64_t want)
        {
            if (want == 0 || have >= want)
                return kMaxNeed;
            return static_cast<uint8_t>((have * kMaxNeed) / want);
        }

        constexpr std::array<std::string_view, kAnimalNeedCount> kNeedNames = {
            "food", "water", "space", "enrichment", "health", "habitat", "social",
        };

        constexpr std::array<std::string_view, static_cast<size_t>(AnimalThought::count)> kThoughtNames = {
            "escaped", "hungry", "thirsty", "unwell", "cramped", "bored", "homesick", "stressed", "content", "elderly", "expecting", "ill", "injured",
        };
    } // namespace

    std::string_view AnimalNeedName(AnimalNeed need)
    {
        const auto index = static_cast<size_t>(need);
        return index < kNeedNames.size() ? kNeedNames[index] : std::string_view("unknown");
    }

    uint8_t AnimalNeeds::get(AnimalNeed need) const
    {
        switch (need)
        {
            case AnimalNeed::food:
                return food;
            case AnimalNeed::water:
                return water;
            case AnimalNeed::space:
                return space;
            case AnimalNeed::enrichment:
                return enrichment;
            case AnimalNeed::health:
                return health;
            case AnimalNeed::habitat:
                return habitat;
            case AnimalNeed::social:
                return social;
            case AnimalNeed::count:
                break;
        }
        return 0;
    }

    WelfareBreakdown ComputeWelfare(const AnimalNeeds& needs, uint8_t stress)
    {
        WelfareBreakdown result;
        uint32_t weightedSum = 0;
        uint8_t lowest = kMaxNeed;
        for (size_t i = 0; i < kAnimalNeedCount; i++)
        {
            const auto need = static_cast<AnimalNeed>(i);
            const uint32_t value = needs.get(need);
            weightedSum += value * kNeedWeights[i];
            result.contributions[i] = static_cast<uint8_t>((value * kNeedWeights[i]) / kPercent);
            if (value < lowest)
            {
                lowest = static_cast<uint8_t>(value);
                result.limitingNeed = need;
            }
        }
        result.weightedMean = static_cast<uint8_t>(weightedSum / kPercent);
        result.cap = static_cast<uint8_t>(std::min<uint32_t>(uint32_t{ lowest } + kWorstNeedAllowance, kMaxNeed));
        result.stress = std::min(stress, kMaxStress);
        result.welfare = ApplyStress(std::min(result.weightedMean, result.cap), result.stress);
        return result;
    }

    uint8_t SpaceTarget(uint32_t tiles, uint32_t animals, uint8_t tilesPerAnimal)
    {
        return ScaleToNeed(tiles, uint64_t{ animals } * tilesPerAnimal);
    }

    uint8_t EnrichmentTarget(uint32_t items, uint8_t itemsWanted)
    {
        return ScaleToNeed(items, itemsWanted);
    }

    uint8_t DriftToward(uint8_t value, uint8_t target, uint8_t step)
    {
        if (value < target)
            return static_cast<uint8_t>(std::min<int32_t>(value + step, target));
        return static_cast<uint8_t>(std::max<int32_t>(value - step, target));
    }

    uint8_t NextHealth(uint8_t health, uint8_t food, uint8_t water)
    {
        if (food < kCriticalNeed || water < kCriticalNeed)
            return static_cast<uint8_t>(std::max<int32_t>(health - kHealthLossPerUpdate, 0));
        if (food >= kHealthyNeed && water >= kHealthyNeed)
            return static_cast<uint8_t>(std::min<int32_t>(health + kHealthGainPerUpdate, kMaxNeed));
        return health;
    }

    std::string_view AnimalThoughtName(AnimalThought thought)
    {
        const auto index = static_cast<size_t>(thought);
        return index < kThoughtNames.size() ? kThoughtNames[index] : std::string_view("unknown");
    }

    std::vector<AnimalThought> AnimalThoughtsFor(const AnimalThoughtInputs& inputs)
    {
        const auto& needs = inputs.needs;
        std::vector<AnimalThought> thoughts;
        const auto add = [&thoughts](bool condition, AnimalThought thought) {
            if (condition)
                thoughts.push_back(thought);
        };
        add(!inputs.isHoused, AnimalThought::escaped);
        add(needs.food < inputs.hungryThreshold, AnimalThought::hungry);
        add(needs.water < inputs.thirstyThreshold, AnimalThought::thirsty);
        add(inputs.condition == AnimalCondition::ill, AnimalThought::ill);
        add(inputs.condition == AnimalCondition::injured, AnimalThought::injured);
        add(needs.health <= kNeedThoughtThreshold, AnimalThought::unwell);
        add(needs.space <= kNeedThoughtThreshold, AnimalThought::cramped);
        add(needs.enrichment <= kNeedThoughtThreshold, AnimalThought::bored);
        add(needs.habitat <= kNeedThoughtThreshold, AnimalThought::homesick);
        add(needs.social <= kNeedThoughtThreshold, AnimalThought::stressed);
        add(thoughts.empty() && inputs.welfare >= kContentWelfare, AnimalThought::content);
        add(inputs.isElderly, AnimalThought::elderly);
        add(inputs.isExpecting, AnimalThought::expecting);
        return thoughts;
    }

    ViewReaction ViewReactionFor(uint8_t meanWelfare)
    {
        if (meanWelfare >= kGuestHappyWelfare)
            return ViewReaction::happy;
        if (meanWelfare < kGuestSadWelfare)
            return ViewReaction::sad;
        return ViewReaction::none;
    }
} // namespace OpenRCT2::Zoo
