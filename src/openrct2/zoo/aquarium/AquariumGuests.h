/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M24 (D-3410..D-3413): what guests make of an aquarium. Inside they watch one tank at a time; leaving they take the
// visit's satisfaction, remember the species and, having paid nothing, donate. The building's excitement and the park
// rating follow the tanks. Everything is derived from the saved record and the species objects.

#include "../../sim/Attraction.h"
#include "../object/AnimalObject.h"
#include "AquariumState.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
    struct Ride;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    // What a guest sees of one stocked tank.
    struct TankView
    {
        int16_t satisfaction{};                           // ViewSatisfaction of the tank's animals
        uint8_t welfare{};                                // over its animals
        ObjectEntryIndex leader{ kObjectEntryIndexNull }; // the species with most animals, lowest index on a tie
    };

    // The stocked tanks' views, in tank order; empty tanks are skipped.
    [[nodiscard]] std::vector<TankView> StockedTankViews(const AquariumRecord& record, const SpeciesLookup& species);

    struct AquariumVisitOutcome
    {
        int32_t satisfaction{}; // VisitSatisfaction (D-3411)
        // The best tank's leader among those not sad (D-3450) when the visit pleased (animalsHappy), else null.
        ObjectEntryIndex happySubject{ kObjectEntryIndexNull };
        // The leader of the first tank whose welfare is below kGuestSadWelfare (animalsUnhappy), else null.
        ObjectEntryIndex unhappySubject{ kObjectEntryIndexNull };
        std::vector<ObjectEntryIndex> seen; // sorted, unique
    };

    [[nodiscard]] AquariumVisitOutcome VisitOutcome(const AquariumRecord& record, const SpeciesLookup& species);

    // The stocked tank a guest inside is watching (D-3410): ((cycle tick + seat x 97) x tanks / visit ticks) mod tanks,
    // so a visit walks past each in turn and seats start apart. nullopt with nothing stocked.
    [[nodiscard]] std::optional<size_t> WatchedTank(
        size_t stockedTanks, uint32_t cycleTick, uint8_t seat, uint16_t visitTicks);

    // Settles a guest's visit to an aquarium as it leaves (D-3411, D-3413): satisfaction to its happiness target, the
    // species to its view history, thoughts, a donation when it paid nothing, and the record's totals. Nothing for any
    // other ride.
    void EndAquariumVisit(GameState_t& gameState, const Ride& ride, Guest& guest, const SpeciesLookup& species);

    // "Watching the <species>" for a guest inside an aquarium, nullopt for any other ride or with nothing stocked.
    [[nodiscard]] std::optional<Sim::ViewingText> AquariumActionText(
        const GameState_t& gameState, const Guest& guest, const Ride& ride, const SpeciesLookup& species);

    // Excitement (hundredths) an aquarium has above its type's base (D-3412); 0 for any other ride.
    [[nodiscard]] int32_t AquariumExcitementBonus(const GameState_t& gameState, const Ride& ride, const SpeciesLookup& species);

    // Park rating points from every aquarium's stocked tanks: kRatingPerSatisfactionPoint per point of each tank's view
    // satisfaction (D-1506, D-3412), so neglected tanks take points away.
    [[nodiscard]] int32_t AquariumRatingPoints(const GameState_t& gameState, const SpeciesLookup& species);
} // namespace OpenRCT2::Zoo
