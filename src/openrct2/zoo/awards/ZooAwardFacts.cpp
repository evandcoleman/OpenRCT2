/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAwardFacts.h"

#include "../../GameState.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../ride/Ride.h"
#include "../ZooState.h"
#include "../aquarium/AquariumState.h"
#include "../encounter/EncounterRules.h"
#include "../encounter/EncounterSession.h"
#include "../entity/Animal.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <vector>

namespace OpenRCT2::Zoo
{
    using namespace ZooAwardThreshold;

    namespace
    {
        // Aviaries and water exhibits are the walk-through kinds: guests go in or look through glass (M21).
        bool IsWalkThroughKind(ExhibitKind kind)
        {
            return kind == ExhibitKind::aviary || kind == ExhibitKind::water;
        }

        struct ExhibitFacts
        {
            uint64_t welfareSum{};
            uint32_t animals{};
            uint32_t viewers{};

            [[nodiscard]] uint8_t meanWelfare() const
            {
                return animals == 0 ? 0 : static_cast<uint8_t>(welfareSum / animals);
            }
            [[nodiscard]] bool earns() const
            {
                return animals > 0 && meanWelfare() >= kWalkThroughWelfare && viewers >= kWalkThroughViewers;
            }
        };

        AquariumAwardFacts AquariumOf(const AquariumRecord& record)
        {
            AquariumAwardFacts facts;
            std::set<DisplayKind> kinds;
            for (const auto& tank : record.tanks)
            {
                if (tank.stock.empty())
                    continue;
                facts.stockedTanks++;
                kinds.insert(tank.kind);
                // The den's security is the escape risk, so a lax den counts against the aquarium like a foul tank.
                facts.minCondition = std::min({ facts.minCondition, tank.water, tank.food, tank.denSecurity });
            }
            facts.tankKinds = static_cast<uint32_t>(kinds.size());
            facts.species = DistinctSpecies(record);
            return facts;
        }

        bool IsOpenAquarium(const AquariumRecord& record)
        {
            const auto* ride = GetRide(record.ride);
            return ride != nullptr && ride->status == RideStatus::open && !ride->flags.has(RideFlag::crashed);
        }

        // The pens that show animals to guests: those with a hatch that is selling.
        std::set<EnclosureId> PensWithOpenKiosk(const ZooState& zoo)
        {
            std::set<EnclosureId> pens;
            for (const auto& enclosure : zoo.enclosures.all())
            {
                if (HasOpenKiosk(zoo, enclosure.id))
                    pens.insert(enclosure.id);
            }
            return pens;
        }

        // Guests in the park who have viewed each pen this visit.
        std::map<EnclosureId, uint32_t> ViewersByPen(const ZooState& zoo)
        {
            std::map<EnclosureId, uint32_t> viewers;
            for (const auto* guest : EntityList<Guest>())
            {
                if (guest->outsideOfPark)
                    continue;
                const auto* record = zoo.viewHistory.find(guest->id, guest->peepId);
                if (record == nullptr)
                    continue;
                for (const auto pen : record->viewedPens)
                    viewers[pen]++;
            }
            return viewers;
        }
    } // namespace

    bool AquariumEarnsAward(const AquariumAwardFacts& aquarium)
    {
        return aquarium.stockedTanks >= kAquariumTanks && aquarium.tankKinds >= kAquariumTankKinds
            && aquarium.species >= kAquariumSpecies && aquarium.minCondition >= kAquariumMinCondition;
    }

    AquariumAwardFacts BestAquarium(std::span<const AquariumAwardFacts> aquariums)
    {
        const auto earning = std::find_if(aquariums.begin(), aquariums.end(), AquariumEarnsAward);
        if (earning != aquariums.end())
            return *earning;
        const auto fullest = std::max_element(aquariums.begin(), aquariums.end(), [](const auto& a, const auto& b) {
            return std::tie(a.stockedTanks, a.species) < std::tie(b.stockedTanks, b.species);
        });
        return fullest == aquariums.end() ? AquariumAwardFacts{} : *fullest;
    }

    ZooAwardFacts WithBirthFacts(ZooAwardFacts facts, const GameState_t& gameState)
    {
        const auto now = gameState.date.GetMonthsElapsed();
        std::set<ObjectEntryIndex> species;
        for (const auto* animal : EntityList<Animal>())
        {
            const auto ageMonths = now >= animal->birthDate ? now - animal->birthDate : 0;
            if (!animal->isBornHere() || ageMonths >= kBreedingWindowMonths)
                continue;
            facts.zooBornRecent++;
            species.insert(animal->speciesIndex);
        }
        facts.zooBornRecentSpecies = static_cast<uint32_t>(species.size());
        return facts;
    }

    ZooAwardFacts WithAquariumFacts(ZooAwardFacts facts, const GameState_t& gameState)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return facts;
        std::vector<AquariumAwardFacts> open;
        for (const auto& record : zoo->aquariums.aquariums)
        {
            if (IsOpenAquarium(record))
                open.push_back(AquariumOf(record));
        }
        const auto best = BestAquarium(open);
        facts.aquariumStockedTanks = best.stockedTanks;
        facts.aquariumTankKinds = best.tankKinds;
        facts.aquariumSpecies = best.species;
        facts.aquariumMinCondition = best.minCondition;
        return facts;
    }

    ZooAwardFacts WithEncounterFacts(ZooAwardFacts facts, const GameState_t& gameState)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return facts;
        const auto pens = PensWithOpenKiosk(*zoo);
        facts.encountersSold = zoo->encounters.totals.sold;
        facts.encounterKiosksOpen = static_cast<uint32_t>(pens.size());
        // The cap: no animal on show worn out (at kMaxStress) or below the welfare floor guests are shielded from.
        facts.encounterCapBreached = false;
        for (const auto* animal : EntityList<Animal>())
        {
            if (!animal->isHoused() || !pens.contains(animal->enclosure))
                continue;
            facts.encounterCapBreached = facts.encounterCapBreached || animal->stress >= kMaxStress
                || animal->welfare < kServerMinWelfare;
        }
        return facts;
    }

    ZooAwardFacts WithWalkThroughFacts(ZooAwardFacts facts, const GameState_t& gameState)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return facts;
        std::map<EnclosureId, ExhibitFacts> exhibits;
        for (const auto& enclosure : zoo->enclosures.all())
        {
            if (IsWalkThroughKind(enclosure.kind))
                exhibits[enclosure.id] = ExhibitFacts{};
        }
        for (const auto* animal : EntityList<Animal>())
        {
            const auto it = animal->isHoused() ? exhibits.find(animal->enclosure) : exhibits.end();
            if (it == exhibits.end())
                continue;
            it->second.welfareSum += animal->welfare;
            it->second.animals++;
        }
        for (const auto& [pen, viewers] : ViewersByPen(*zoo))
        {
            if (const auto it = exhibits.find(pen); it != exhibits.end())
                it->second.viewers = viewers;
        }

        // The exhibit that earns the award if any does, else the one most viewed.
        const ExhibitFacts* best = nullptr;
        for (const auto& [pen, exhibit] : exhibits)
        {
            if (exhibit.animals == 0)
                continue;
            if (best == nullptr || (exhibit.earns() && !best->earns()) || (exhibit.earns() == best->earns() && exhibit.viewers > best->viewers))
                best = &exhibit;
        }
        if (best != nullptr)
        {
            facts.walkThroughMeanWelfare = best->meanWelfare();
            facts.walkThroughViewers = best->viewers;
        }
        return facts;
    }
} // namespace OpenRCT2::Zoo
