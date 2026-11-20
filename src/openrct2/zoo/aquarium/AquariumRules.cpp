/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumRules.h"

#include <algorithm>
#include <numeric>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // The most a full tank's stock adds to its daily water decay (D-3404).
        constexpr uint32_t kLoadWaterDecay = 16;
        constexpr uint32_t kFoodPerLoadUnit = 2;
        constexpr uint32_t kVisitTicksPerTank = 128;
        constexpr uint32_t kVisitTicksPerSpecies = 96;
        constexpr int32_t kGlassPercent = 125;
        constexpr int32_t kExcitementBase = 150;
        constexpr int32_t kExcitementPerTank = 60;
        constexpr int32_t kExcitementPerSpecies = 40;
        constexpr int32_t kExcitementShark = 80;
        constexpr int32_t kWelfareFloor = 96;
        constexpr int32_t kWelfareCeiling = 230;
        constexpr int32_t kWelfareNeutralFactor = 192;
        constexpr uint32_t kHealthPerWaterPoint = 4;
    } // namespace

    StockRefusal CanStock(
        TankKind kind, uint32_t load, uint32_t alreadyHere, const TankSpeciesTraits& species, uint32_t adding)
    {
        const auto& spec = GetTankSpec(kind);
        if ((species.tankKinds & TankKindBit(kind)) == 0)
            return StockRefusal::wrongKind;
        if ((species.temperature & TemperatureBit(spec.temperature)) == 0)
            return StockRefusal::wrongTemperature;
        if (species.maxPerTank != 0 && static_cast<uint64_t>(alreadyHere) + adding > species.maxPerTank)
            return StockRefusal::tooManyOfSpecies;
        if (static_cast<uint64_t>(load) + static_cast<uint64_t>(species.size) * adding > spec.capacity)
            return StockRefusal::tankFull;
        return StockRefusal::none;
    }

    uint8_t DailyWaterDecay(TankKind kind, uint32_t load)
    {
        const auto& spec = GetTankSpec(kind);
        if (!spec.loadFoulsWater || spec.capacity == 0)
            return spec.baseWaterDecay;
        const uint32_t fullness = std::min<uint32_t>(load, spec.capacity);
        return static_cast<uint8_t>(spec.baseWaterDecay + kLoadWaterDecay * fullness / spec.capacity);
    }

    uint32_t DailyFoodDecay(uint32_t load)
    {
        return kFoodPerLoadUnit * load;
    }

    uint8_t Decayed(uint8_t value, uint32_t decay)
    {
        return decay >= value ? 0 : static_cast<uint8_t>(value - decay);
    }

    AnimalNeeds TankNeeds(const TankCondition& tank, bool fits, uint32_t count, uint8_t groupMin)
    {
        AnimalNeeds needs;
        needs.food = tank.food;
        needs.water = tank.water;
        needs.space = kTankFull;
        needs.enrichment = kTankEnrichment;
        needs.health = tank.water < kTankHealthyWater ? static_cast<uint8_t>(tank.water * kHealthPerWaterPoint)
                                                      : kTankFull;
        needs.habitat = fits ? kTankFull : 0;
        const uint32_t group = std::max<uint32_t>(groupMin, 1);
        needs.social = count >= group ? kTankFull : static_cast<uint8_t>(kTankFull * count / group);
        return needs;
    }

    uint16_t VisitTicks(uint32_t tanks, uint32_t distinctSpecies)
    {
        const uint64_t ticks = kMinVisitTicks + uint64_t{ kVisitTicksPerTank } * tanks
            + uint64_t{ kVisitTicksPerSpecies } * distinctSpecies;
        return static_cast<uint16_t>(std::clamp<uint64_t>(ticks, kMinVisitTicks, kMaxVisitTicks));
    }

    int32_t VisitSatisfaction(std::span<const int16_t> stockedTankSatisfaction, uint32_t distinctSpecies)
    {
        if (stockedTankSatisfaction.empty())
            return 0;
        const int32_t sum = std::accumulate(stockedTankSatisfaction.begin(), stockedTankSatisfaction.end(), int32_t{ 0 });
        const int32_t mean = sum / static_cast<int32_t>(stockedTankSatisfaction.size());
        return mean * kGlassPercent / 100 + kSpeciesVarietyBonus * static_cast<int32_t>(distinctSpecies);
    }

    int32_t Excitement(uint32_t tanks, uint32_t distinctSpecies, bool hasShark, uint8_t meanWelfare)
    {
        const int32_t base = kExcitementBase + kExcitementPerTank * static_cast<int32_t>(tanks)
            + kExcitementPerSpecies * static_cast<int32_t>(distinctSpecies) + (hasShark ? kExcitementShark : 0);
        const int32_t welfare = std::clamp<int32_t>(meanWelfare, kWelfareFloor, kWelfareCeiling);
        return base * welfare / kWelfareNeutralFactor;
    }

    bool OctopusEscapes(uint8_t denSecurity, bool escapeArtistStocked)
    {
        return escapeArtistStocked && denSecurity == 0;
    }
} // namespace OpenRCT2::Zoo
