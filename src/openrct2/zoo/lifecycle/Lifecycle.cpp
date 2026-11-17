/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Lifecycle.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr uint32_t kPercent = 100;
        // Each animal's lifespan varies by up to a tenth of the species' either way.
        constexpr uint16_t kLifespanSpreadDivisor = 10;
        constexpr uint32_t kConceptionRollRange = 256;
        constexpr uint32_t kSexes = static_cast<uint32_t>(AnimalSex::count);
        constexpr uint16_t kMaxDays = std::numeric_limits<uint16_t>::max();
        // Sale price as a share of the purchase price, by stage (D-1908).
        constexpr std::array<uint32_t, static_cast<size_t>(LifeStage::count)> kSalePercent = { 50, 75, 25 };
        constexpr uint32_t kMaxWelfare = 255;

        constexpr std::array<std::string_view, kSexes> kSexNames = { "female", "male" };
        constexpr std::array<std::string_view, static_cast<size_t>(LifeStage::count)> kStageNames = {
            "juvenile",
            "adult",
            "elder",
        };

        uint16_t LifespanFrom(const LifecycleParams& params, uint32_t pick)
        {
            const uint32_t base = params.lifespanDays;
            const uint32_t spread = base / kLifespanSpreadDivisor;
            const uint32_t lifespan = base - spread + pick % (spread * 2 + 1);
            return static_cast<uint16_t>(std::clamp<uint32_t>(lifespan, uint32_t{ params.maturityDays } + 1, kMaxDays));
        }

        uint32_t SaturatingSub(uint32_t a, uint32_t b)
        {
            return a > b ? a - b : 0;
        }

        // Running per-pen counts during one daily pass.
        struct PenState
        {
            PenFacts facts;
            uint32_t headcount{};
            uint32_t reservedYoung{};
        };

        PenState* FindPen(std::vector<PenState>& pens, EnclosureId id)
        {
            if (id.IsNull())
                return nullptr;
            const auto it = std::lower_bound(
                pens.begin(), pens.end(), id, [](const PenState& p, EnclosureId key) { return p.facts.id < key; });
            return it != pens.end() && it->facts.id == id ? &*it : nullptr;
        }

        using PenSpecies = std::pair<EnclosureId, ObjectEntryIndex>;

        std::vector<PenState> CountPens(
            std::span<const LifeRecord> records, std::span<const PenFacts> pens)
        {
            std::vector<PenState> state;
            state.reserve(pens.size());
            for (const auto& pen : pens)
                state.push_back({ pen, 0, 0 });
            for (const auto& record : records)
            {
                if (auto* pen = FindPen(state, record.pen))
                {
                    pen->headcount++;
                    pen->reservedYoung += record.litter;
                }
            }
            return state;
        }

        // (pen, species) pairs with an adult male at the start of the day, sorted.
        std::vector<PenSpecies> AdultMales(std::span<const LifeRecord> records, const SpeciesLifeLookup& species)
        {
            std::vector<PenSpecies> males;
            for (const auto& record : records)
            {
                if (record.pen.IsNull() || record.sex != AnimalSex::male)
                    continue;
                const auto* params = species(record.species).lifecycle;
                if (params != nullptr && StageFor(*params, record.ageDays, record.lifespanDays) == LifeStage::adult)
                    males.emplace_back(record.pen, record.species);
            }
            std::sort(males.begin(), males.end());
            males.erase(std::unique(males.begin(), males.end()), males.end());
            return males;
        }

        struct DayCounters
        {
            uint32_t parkAnimals{};
            uint32_t freeEntities{};
        };

        LifeBirth Deliver(
            size_t index, LifeRecord& mother, const LifecycleParams& params, const SpeciesLife& life, PenState& pen,
            DayCounters& counters, const PopulationLimits& limits, const LifecycleRng& rng)
        {
            const BirthRoom room{ pen.headcount, PenCapacity(pen.facts.tiles, life.spacePerAnimal), counters.parkAnimals,
                                  counters.freeEntities, limits };
            const auto young = ClampLitter(mother.litter, room);
            LifeBirth birth{ index, {} };
            for (uint8_t i = 0; i < young; i++)
            {
                LifeRecord child;
                child.pen = mother.pen;
                child.species = mother.species;
                child.sex = static_cast<AnimalSex>(rng(kSexes));
                child.lifespanDays = DrawLifespan(params, rng);
                child.welfare = mother.welfare;
                birth.young.push_back(child);
            }
            pen.headcount += young;
            pen.reservedYoung = SaturatingSub(pen.reservedYoung, mother.litter);
            counters.parkAnimals += young;
            counters.freeEntities = SaturatingSub(counters.freeEntities, young);
            mother.litter = 0;
            mother.pregnancyDays = 0;
            mother.cooldownDays = params.breedingIntervalDays;
            return birth;
        }
    } // namespace

    std::string_view AnimalSexName(AnimalSex sex)
    {
        const auto index = static_cast<size_t>(sex);
        return index < kSexNames.size() ? kSexNames[index] : std::string_view("unknown");
    }

    std::string_view LifeStageName(LifeStage stage)
    {
        const auto index = static_cast<size_t>(stage);
        return index < kStageNames.size() ? kStageNames[index] : std::string_view("unknown");
    }

    uint16_t ElderAge(const LifecycleParams& params, uint16_t lifespanDays)
    {
        const uint32_t elderDays = uint32_t{ lifespanDays } * params.elderPercent / kPercent;
        return static_cast<uint16_t>(std::max<uint32_t>(lifespanDays - elderDays, params.maturityDays));
    }

    LifeStage StageFor(const LifecycleParams& params, uint16_t ageDays, uint16_t lifespanDays)
    {
        if (ageDays < params.maturityDays)
            return LifeStage::juvenile;
        return ageDays >= ElderAge(params, lifespanDays) ? LifeStage::elder : LifeStage::adult;
    }

    uint32_t PenCapacity(uint32_t tiles, uint8_t spacePerAnimal)
    {
        return spacePerAnimal == 0 ? tiles : tiles / spacePerAnimal;
    }

    AnimalSex PlacementSex(uint32_t females, uint32_t males)
    {
        return males < females ? AnimalSex::male : AnimalSex::female;
    }

    uint16_t PlacedLifespan(const LifecycleParams& params, uint32_t entityId)
    {
        return LifespanFrom(params, entityId);
    }

    uint16_t DrawLifespan(const LifecycleParams& params, const LifecycleRng& rng)
    {
        const uint32_t spread = params.lifespanDays / kLifespanSpreadDivisor;
        return LifespanFrom(params, rng(spread * 2 + 1));
    }

    money64 SaleValue(money64 price, LifeStage stage, uint8_t welfare)
    {
        const auto index = static_cast<size_t>(stage);
        if (price <= 0 || index >= kSalePercent.size())
            return 0;
        // price × stage share × (½ + ½ × welfare / 255)
        return price * kSalePercent[index] * (kMaxWelfare + welfare) / (kPercent * kMaxWelfare * 2);
    }

    bool CanConceive(const LifecycleParams& params, const ConceptionInputs& in)
    {
        return params.conceptionChance > 0 && in.sex == AnimalSex::female && in.stage == LifeStage::adult && !in.pregnant
            && in.cooldownDays == 0 && in.welfare >= params.minBreedingWelfare && in.housed && in.breedingAllowed
            && in.adultMaleInPen && in.penHeadcount + in.reservedYoung + params.litterMax <= in.capacity;
    }

    uint8_t ClampLitter(uint8_t litter, const BirthRoom& room)
    {
        const auto penRoom = SaturatingSub(room.capacity, room.penHeadcount);
        const auto parkRoom = SaturatingSub(room.limits.maxAnimals, room.parkAnimals);
        const auto entityRoom = SaturatingSub(room.freeEntities, room.limits.minFreeEntities);
        return static_cast<uint8_t>(std::min({ uint32_t{ litter }, penRoom, parkRoom, entityRoom }));
    }

    LifecycleDay AdvanceLifecycleDay(
        std::span<const LifeRecord> records, std::span<const PenFacts> pens, const SpeciesLifeLookup& species,
        const PopulationCounts& counts, const LifecycleRng& rng)
    {
        LifecycleDay day;
        day.records.assign(records.begin(), records.end());
        auto penState = CountPens(records, pens);
        const auto males = AdultMales(records, species);
        DayCounters counters{ counts.parkAnimals, counts.freeEntities };

        for (size_t i = 0; i < day.records.size(); i++)
        {
            auto& r = day.records[i];
            const auto life = species(r.species);
            if (life.lifecycle == nullptr)
                continue;
            const auto& params = *life.lifecycle;
            auto* pen = FindPen(penState, r.pen);

            if (r.ageDays < kMaxDays)
                r.ageDays++;
            if (r.ageDays >= r.lifespanDays)
            {
                // Old age (D-1906): any pregnancy is lost with her.
                if (pen != nullptr)
                    pen->reservedYoung = SaturatingSub(pen->reservedYoung, r.litter);
                r.litter = 0;
                r.pregnancyDays = 0;
                day.deaths.push_back(i);
                continue;
            }
            if (r.cooldownDays > 0)
                r.cooldownDays--;

            if (r.isPregnant())
            {
                if (r.pregnancyDays < params.gestationDays)
                    r.pregnancyDays++;
                // Young are only born in a pen: an escaped mother carries them until she is back.
                if (r.pregnancyDays >= params.gestationDays && pen != nullptr)
                    day.births.push_back(Deliver(i, r, params, life, *pen, counters, counts.limits, rng));
                continue;
            }

            ConceptionInputs in;
            in.stage = StageFor(params, r.ageDays, r.lifespanDays);
            in.sex = r.sex;
            in.cooldownDays = r.cooldownDays;
            in.welfare = r.welfare;
            in.housed = pen != nullptr;
            in.breedingAllowed = pen != nullptr && pen->facts.breedingAllowed;
            in.adultMaleInPen = std::binary_search(males.begin(), males.end(), PenSpecies{ r.pen, r.species });
            in.penHeadcount = pen != nullptr ? pen->headcount : 0;
            in.reservedYoung = pen != nullptr ? pen->reservedYoung : 0;
            in.capacity = pen != nullptr ? PenCapacity(pen->facts.tiles, life.spacePerAnimal) : 0;
            if (!CanConceive(params, in) || rng(kConceptionRollRange) >= params.conceptionChance)
                continue;

            const uint32_t litterRange = uint32_t{ params.litterMax } - params.litterMin + 1;
            r.litter = static_cast<uint8_t>(params.litterMin + (litterRange > 1 ? rng(litterRange) : 0));
            r.pregnancyDays = 0;
            pen->reservedYoung += r.litter;
            day.conceptions++;
        }
        return day;
    }
} // namespace OpenRCT2::Zoo
