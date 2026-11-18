/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../care/Care.h"
#include "../welfare/Welfare.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
}

namespace OpenRCT2::Zoo
{
    // Integer sim state is the source of truth; the doubles are means, rounded to 2 dp.
    struct ZooSimMeta
    {
        std::string park;
        uint64_t seed{};
        uint32_t days{};
        uint32_t ticks{};
        std::string build;
    };

    struct ZooSimAnimalRow
    {
        uint16_t id{};
        std::string species;
        std::optional<uint16_t> enclosure; // nullopt when unhoused
        std::string state;
        uint8_t fullness{};
        uint8_t welfare{};
        AnimalNeeds needs;
        WelfareBreakdown breakdown;
        std::vector<std::string> thoughts;
        // M9: sex and age are nullopt without a lifecycle; pregnancyDays is nullopt unless pregnant.
        std::optional<std::string> sex;
        std::optional<uint16_t> ageDays;
        std::string stage;
        std::optional<uint16_t> pregnancyDays;
        // M11: "none"/"ill"/"injured", days loose (0 while housed), and the staff id of the keeper or vet caring for it.
        std::string condition;
        uint16_t escapedDays{};
        std::optional<uint16_t> carer;
    };

    struct ZooSimSpeciesHabitatRow
    {
        std::string species; // object identifier
        uint32_t animals{};
        uint8_t habitat{}; // overall score
        uint8_t surface{};
        uint8_t foliage{};
        uint8_t water{};
        uint8_t social{};
    };

    struct ZooSimEnclosureRow
    {
        uint16_t id{};
        uint32_t tiles{};
        uint32_t animals{};
        uint16_t foodStock{};
        uint32_t views{};
        double avgViewSatisfaction{};
        double avgWelfare{};
        // What the enclosure offers (M4).
        uint16_t waterTiles{};
        uint16_t troughs{};
        uint16_t enrichmentItems{};
        double tilesPerAnimal{};
        // M5: foliage tiles, and per resident species its habitat score and social target.
        uint16_t foliageTiles{};
        std::vector<ZooSimSpeciesHabitatRow> species;
        uint16_t dung{}; // piles lying in the pen (D-1408)
        // M6: guests who chose the pen as their goal and arrived at its view edge (D-1504), and guests in the
        // park whose favourite species lives here (D-1505).
        uint32_t goalsChosen{};
        uint32_t goalArrivals{};
        uint32_t guestsFavourite{};
        // M9, as the enclosure window shows them: animals the pen holds for its most space-hungry resident,
        // its juveniles, and its breeding switch.
        uint32_t capacity{};
        uint32_t juveniles{};
        bool breeding{ true };
        // M11 (D-2105): each trough's water in drinks, in (x, y, z) order.
        std::vector<uint16_t> troughLevels;
    };

    struct ZooSimStaffRow
    {
        uint16_t id{};
        std::string type;
        std::optional<uint32_t> feedsCompleted; // zookeepers only
    };

    // M7 (D-1711): the scenario objective as the run saw it.
    struct ZooSimObjective
    {
        uint8_t type{};                       // Scenario::ObjectiveType
        std::optional<std::string> kind;      // zoo objectives only (ZooObjectiveKindName)
        std::string status{ "undecided" };    // undecided, success or failure
        std::optional<uint32_t> completedDay; // run day on which it was decided; set by RunZooSim
        // M12 (D-2202): per mille towards a zoo objective (1000 once it succeeded); nullopt for any other objective.
        std::optional<uint32_t> progress;
    };

    struct ZooSimAwardRow
    {
        uint16_t type{}; // AwardType: upstream 0-16, zoo 17-21 (D-1709)
        uint16_t monthsLeft{};
    };

    // Species object identifiers, sorted.
    struct ZooSimResearch
    {
        std::vector<std::string> inventedAnimals;
        std::vector<std::string> uninventedAnimals;
    };

    struct ZooSimSnapshot
    {
        // Calendar date: year from 1, month 3 (March) to 10 (October), day from 1.
        int32_t year{};
        int32_t month{};
        int32_t day{};
        uint32_t guestsInPark{};
        double avgHappiness{};
        money64 cash{};
        uint16_t parkRating{};
        std::vector<ZooSimAnimalRow> animals;
        std::vector<ZooSimEnclosureRow> enclosures;
        std::vector<ZooSimStaffRow> staff;
        // Positive: what keepers' deliveries have cost over the expenditure table's months.
        money64 animalFeedCost{};
        uint32_t guestsScared{};
        // M6: donation-box income over the expenditure table's months (D-1507), the rating points the zoo
        // adds to the park rating (D-1506, clamped as the rating clamps them), and goals guests hold now.
        money64 donations{};
        int32_t zooRatingPoints{};
        uint32_t activeGoals{};
        ZooSimObjective objective;
        std::vector<ZooSimAwardRow> awards;
        ZooSimResearch research;
        // M9: lifecycle totals over the park's life (ZooState::lifecycleTotals).
        uint32_t births{};
        uint32_t deaths{};
        uint32_t sales{};
        // M11: care totals over the park's life (ZooState::careTotals).
        CareTotals care;
    };

    struct ZooSimDaySample
    {
        uint32_t day{};
        uint32_t guestsInPark{};
        double avgHappiness{};
        money64 cash{};
        uint16_t parkRating{};
        std::optional<uint8_t> minAnimalFullness; // nullopt with no animals
        uint32_t views{};                         // all enclosures, cumulative
        std::optional<uint8_t> minAnimalWelfare;  // nullopt with no animals
        std::optional<double> avgAnimalWelfare;
        // Mean of each need over all animals, in AnimalNeed order; empty with no animals.
        std::vector<double> avgAnimalNeeds;
        uint32_t unhousedAnimals{};
        uint32_t guestsScared{}; // cumulative
        money64 donations{};     // over the expenditure table's months
        int32_t zooRatingPoints{};
        std::string objectiveStatus{ "undecided" };
        std::vector<uint16_t> awards; // active award types
        // M9: the population today, and births and deaths so far (cumulative).
        uint32_t animals{};
        uint32_t juveniles{};
        uint32_t pregnant{};
        uint32_t births{};
        uint32_t deaths{};
        // M11: animals ill or injured today, and troughs in pens with no water left.
        uint32_t ill{};
        uint32_t injured{};
        uint32_t emptyTroughs{};
        // M12 (D-2202): per mille towards a zoo objective from today's animals; nullopt for any other objective.
        std::optional<uint32_t> objectiveProgress;
    };

    // Rounds to 2 decimal places, the precision the stats JSON promises.
    double RoundStat(double value);

    // "undecided", "success" or "failure", from the scenario's completed company value.
    std::string_view ZooSimObjectiveStatus(const GameState_t& gameState);
    ZooSimSnapshot CaptureZooSimSnapshot(GameState_t& gameState);
    ZooSimDaySample CaptureZooSimDaySample(GameState_t& gameState, uint32_t day);
} // namespace OpenRCT2::Zoo
