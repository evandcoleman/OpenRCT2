/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AquariumGuests.h"

#include "../../GameState.h"
#include "../../entity/Guest.h"
#include "../../localisation/StringIds.h"
#include "../../peep/GuestViewing.h"
#include "../../ride/Ride.h"
#include "../../ride/Vehicle.h"
#include "../ZooState.h"
#include "../guest/EnclosureAttractionProvider.h"
#include "../guest/EnclosureChoice.h"
#include "../guest/GuestViewHistory.h"
#include "../welfare/Welfare.h"
#include "AquariumCare.h"
#include "AquariumRide.h"
#include "AquariumRules.h"

#include <algorithm>
#include <functional>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Spreads the seats of one visit across the tanks (D-3410).
        constexpr uint32_t kSeatTickSpread = 97;

        const AquariumRecord* FindRecord(const GameState_t& gameState, RideId ride)
        {
            const auto* zoo = gameState.modules.find<ZooState>();
            return zoo == nullptr ? nullptr : zoo->aquariums.find(ride);
        }

        uint8_t AppealOf(const SpeciesLookup& species, ObjectEntryIndex index)
        {
            const auto* object = species ? species(index) : nullptr;
            return object == nullptr ? 0 : object->getSpecies().appeal;
        }

        TankView ViewOf(const AquariumTank& tank, const SpeciesLookup& species, const TankSpeciesLookup& traits)
        {
            EnclosureAudience audience;
            TankView view;
            uint16_t leaderCount = 0;
            for (const auto& row : tank.stock)
            {
                audience.animals += row.count;
                audience.appealSum += static_cast<uint32_t>(AppealOf(species, row.species)) * row.count;
                audience.welfareSum += static_cast<uint32_t>(RowWelfare(tank, row, traits)) * row.count;
                // Rows are sorted by species, so the first of the largest is the lowest index.
                if (row.count > leaderCount)
                {
                    leaderCount = row.count;
                    view.leader = row.species;
                }
            }
            view.satisfaction = ViewSatisfaction(audience);
            view.welfare = static_cast<uint8_t>(audience.welfareSum / audience.animals);
            return view;
        }

        // Mean welfare over every stocked animal, kNeutralTankWelfare with none.
        uint8_t MeanAnimalWelfare(const AquariumRecord& record, const TankSpeciesLookup& traits)
        {
            uint32_t animals = 0;
            uint32_t welfareSum = 0;
            for (const auto& tank : record.tanks)
            {
                for (const auto& row : tank.stock)
                {
                    animals += row.count;
                    welfareSum += static_cast<uint32_t>(RowWelfare(tank, row, traits)) * row.count;
                }
            }
            return animals == 0 ? kNeutralTankWelfare : static_cast<uint8_t>(welfareSum / animals);
        }

        bool HasStockedShark(const AquariumRecord& record)
        {
            return std::ranges::any_of(record.tanks, [](const AquariumTank& tank) {
                return tank.kind == DisplayKind::sharkTunnel && !tank.stock.empty();
            });
        }

        ObjectEntryIndex MostAppealing(const std::vector<ObjectEntryIndex>& seen, const SpeciesLookup& species)
        {
            ObjectEntryIndex best = kObjectEntryIndexNull;
            int32_t bestAppeal = -1;
            for (const auto s : seen)
            {
                if (const int32_t appeal = AppealOf(species, s); appeal > bestAppeal)
                {
                    bestAppeal = appeal;
                    best = s;
                }
            }
            return best;
        }

        // As a pen view (D-1505): the species go into the guest's history, and a visit that pleased a happy guest
        // enough makes the most appealing of them its favourite.
        void RecordInHistory(
            GuestViewRecord& history, const AquariumVisitOutcome& outcome, const Guest& guest, const SpeciesLookup& species)
        {
            const bool seenAll = std::ranges::all_of(outcome.seen, [&history](ObjectEntryIndex s) { return history.hasSeen(s); });
            const auto satisfaction = static_cast<int16_t>(std::clamp<int32_t>(outcome.satisfaction, INT16_MIN, INT16_MAX));
            const auto draw = EnclosureDraw(satisfaction, seenAll);
            const auto rating = static_cast<uint8_t>(std::clamp<int32_t>(draw / 4 + outcome.satisfaction, 0, kPeepMaxHappiness));
            if (outcome.satisfaction > 0 && !outcome.seen.empty() && rating >= history.favouriteRating
                && guest.happiness >= kFavouriteHappiness && guest.happinessTarget >= kFavouriteHappiness)
            {
                history.favouriteRating = rating;
                history.favouriteSpecies = MostAppealing(outcome.seen, species);
            }
            for (const auto s : outcome.seen)
                history.addSeenSpecies(s);
        }

        // D-1507, D-3413: a guest who paid nothing gives satisfaction x 10p, capped at its cash; nothing without money.
        money64 TakeDonation(GameState_t& gameState, const Ride& ride, Guest& guest, int32_t satisfaction)
        {
            if (satisfaction <= 0 || gameState.park.flags.has(ParkFlag::noMoney) || RideGetPrice(ride) != 0)
                return 0;
            const auto donation = std::min<money64>(guest.cashInPocket, satisfaction * kDonationPerSatisfactionPoint);
            if (donation <= 0)
                return 0;
            guest.spendMoney(donation, ExpenditureType::donations);
            return donation;
        }
    } // namespace

    std::vector<TankView> StockedTankViews(const AquariumRecord& record, const SpeciesLookup& species)
    {
        const auto traits = TankSpeciesFrom(species);
        std::vector<TankView> views;
        for (const auto& tank : record.tanks)
        {
            if (!tank.stock.empty())
                views.push_back(ViewOf(tank, species, traits));
        }
        return views;
    }

    AquariumVisitOutcome VisitOutcome(const AquariumRecord& record, const SpeciesLookup& species)
    {
        const auto views = StockedTankViews(record, species);
        std::vector<int16_t> satisfactions;
        std::ranges::transform(views, std::back_inserter(satisfactions), &TankView::satisfaction);

        AquariumVisitOutcome outcome;
        outcome.satisfaction = VisitSatisfaction(satisfactions, DistinctSpecies(record));
        const auto isSad = [](const TankView& v) { return v.welfare < kGuestSadWelfare; };
        // the happy thought is about the best tank that is not sad (D-3450): never miserable and happy about one tank
        std::vector<TankView> fit;
        std::ranges::copy_if(views, std::back_inserter(fit), std::not_fn(isSad));
        if (outcome.satisfaction > 0 && !fit.empty())
            outcome.happySubject = std::ranges::max_element(fit, std::less{}, &TankView::satisfaction)->leader;
        const auto sad = std::ranges::find_if(views, isSad);
        if (sad != views.end())
            outcome.unhappySubject = sad->leader;
        for (const auto& tank : record.tanks)
        {
            for (const auto& row : tank.stock)
                outcome.seen.push_back(row.species);
        }
        std::ranges::sort(outcome.seen);
        outcome.seen.erase(std::unique(outcome.seen.begin(), outcome.seen.end()), outcome.seen.end());
        return outcome;
    }

    std::optional<size_t> WatchedTank(size_t stockedTanks, uint32_t cycleTick, uint8_t seat, uint16_t visitTicks)
    {
        if (stockedTanks == 0)
            return std::nullopt;
        const uint64_t along = static_cast<uint64_t>(cycleTick) + static_cast<uint64_t>(seat) * kSeatTickSpread;
        return static_cast<size_t>(along * stockedTanks / std::max<uint16_t>(visitTicks, 1) % stockedTanks);
    }

    void EndAquariumVisit(GameState_t& gameState, const Ride& ride, Guest& guest, const SpeciesLookup& species)
    {
        auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr || ride.type != RIDE_TYPE_AQUARIUM)
            return;
        const auto* found = zoo->aquariums.find(ride.id);
        auto record = found == nullptr ? AquariumRecord{ .ride = ride.id } : *found;
        const auto outcome = VisitOutcome(record, species);

        guest.happinessTarget = static_cast<uint8_t>(
            std::clamp<int32_t>(guest.happinessTarget + outcome.satisfaction, 0, kPeepMaxHappiness));
        RecordInHistory(zoo->viewHistory.recordFor(guest.id, guest.peepId), outcome, guest, species);
        if (outcome.happySubject != kObjectEntryIndexNull)
            guest.insertNewThought(PeepThoughtType::animalsHappy, static_cast<uint16_t>(outcome.happySubject));
        if (outcome.unhappySubject != kObjectEntryIndexNull)
            guest.insertNewThought(PeepThoughtType::animalsUnhappy, static_cast<uint16_t>(outcome.unhappySubject));

        record.totals.donations += TakeDonation(gameState, ride, guest, outcome.satisfaction);
        record.totals.visits++;
        zoo->aquariums = WithRecord(std::move(zoo->aquariums), std::move(record));
    }

    std::optional<Sim::ViewingText> AquariumActionText(
        const GameState_t& gameState, const Guest& guest, const Ride& ride, const SpeciesLookup& species)
    {
        if (ride.type != RIDE_TYPE_AQUARIUM)
            return std::nullopt;
        const auto* record = FindRecord(gameState, ride.id);
        if (record == nullptr)
            return std::nullopt;
        const auto views = StockedTankViews(*record, species);
        // The registry has no const lookup; this only reads the vehicle.
        const auto* vehicle = guest.currentTrain < std::size(ride.vehicles)
            ? const_cast<GameState_t&>(gameState).entities.getEntity<Vehicle>(ride.vehicles[guest.currentTrain])
            : nullptr;
        const auto cycleTick = vehicle == nullptr ? 0u : static_cast<uint32_t>(std::max<int16_t>(vehicle->current_time, 0));
        const auto visitTicks = VisitTicks(static_cast<uint32_t>(record->tanks.size()), DistinctSpecies(*record));
        const auto tank = WatchedTank(views.size(), cycleTick, guest.currentSeat, visitTicks);
        if (!tank.has_value())
            return std::nullopt;
        const auto* leader = species ? species(views[*tank].leader) : nullptr;
        if (leader == nullptr || leader->getPluralStringId() == kStringIdNone)
            return Sim::ViewingText{ STR_ZOO_WATCHING_ANIMALS, STR_ZOO_GUESTS_WATCHING_ANIMALS };
        return Sim::ViewingText{ STR_ZOO_WATCHING_SPECIES, STR_ZOO_GUESTS_WATCHING_SPECIES, leader->getPluralStringId() };
    }

    int32_t AquariumExcitementBonus(const GameState_t& gameState, const Ride& ride, const SpeciesLookup& species)
    {
        if (ride.type != RIDE_TYPE_AQUARIUM)
            return 0;
        const auto* record = FindRecord(gameState, ride.id);
        if (record == nullptr)
            return 0;
        const auto welfare = MeanAnimalWelfare(*record, TankSpeciesFrom(species));
        const auto excitement = Excitement(
            static_cast<uint32_t>(record->tanks.size()), DistinctSpecies(*record), HasStockedShark(*record), welfare);
        // The ride type's base excitement is an empty aquarium's.
        return excitement - Excitement(0, 0, false, kNeutralTankWelfare);
    }

    int32_t AquariumRatingPoints(const GameState_t& gameState, const SpeciesLookup& species)
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return 0;
        int32_t points = 0;
        for (const auto& record : zoo->aquariums.aquariums)
        {
            for (const auto& view : StockedTankViews(record, species))
                points += kRatingPerSatisfactionPoint * view.satisfaction;
        }
        return points;
    }
} // namespace OpenRCT2::Zoo
