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
    };

    struct ZooSimStaffRow
    {
        uint16_t id{};
        std::string type;
        std::optional<uint32_t> feedsCompleted; // zookeepers only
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
    };

    // Rounds to 2 decimal places, the precision the stats JSON promises.
    double RoundStat(double value);

    ZooSimSnapshot CaptureZooSimSnapshot(GameState_t& gameState);
    ZooSimDaySample CaptureZooSimDaySample(GameState_t& gameState, uint32_t day);
} // namespace OpenRCT2::Zoo
