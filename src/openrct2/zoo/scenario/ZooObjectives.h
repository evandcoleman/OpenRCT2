/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../scenario/ScenarioObjective.h"
#include "../../sim/ObjectiveOption.h"

#include "../enclosure/ExhibitKind.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    class Formatter;
    struct GameState_t;
} // namespace OpenRCT2

/**
 * The zoo's scenario objectives (D-1706, D-1707), stored as ObjectiveType::module: the kind and
 * a small argument in the low bytes of Currency, the target count in NumGuests, the deadline year
 * in Year. Timing copies upstream's "guests by": decided at the end of October of `Year`, or as soon
 * as it is met when early completion is allowed.
 */
namespace OpenRCT2::Zoo
{
    enum class ZooObjectiveKind : uint8_t
    {
        none = 0,
        // At least `target` animals living in enclosures.
        animalsBy = 1,
        // At least `target` species with an animal living in an enclosure.
        speciesCount = 2,
        // At least `target` animals living in enclosures, and mean welfare over every animal at least
        // `welfare` (escaped animals count as 0).
        avgWelfareBy = 3,
        // M12 (D-2204): at least `target` animals born in the zoo, with at least `housed` (the argument byte, 0-255)
        // animals living in enclosures.
        birthsBy = 4,
    };

    struct ZooObjectiveSpec
    {
        ZooObjectiveKind kind{};
        uint8_t year{};
        uint16_t target{};
        uint8_t welfare{}; // avgWelfareBy: mean welfare, 0-255; birthsBy: housed animals, 0-255
        // M21 (D-3111): speciesCount and birthsBy: at least one of the species lives in an exhibit of this kind (an
        // aviary, a tank). It rides in the argument byte of speciesCount (0 none, else the kind + 1) and in Currency bits
        // 16-23 of birthsBy, whose argument byte is its housed floor (D-3455).
        std::optional<ExhibitKind> requiredKind{};

        bool operator==(const ZooObjectiveSpec&) const = default;
    };

    // What the objectives look at, taken from the animals.
    struct ZooObjectiveFacts
    {
        uint32_t animals{};
        uint32_t housedAnimals{};
        uint32_t speciesHoused{};
        // Housed animals' welfare; escaped ones add 0.
        uint64_t welfareSum{};
        // M12: animals born in the zoo (ZooState::lifecycleTotals.births).
        uint32_t births{};
        // M21: species with an animal housed in an exhibit of each kind (indexed by ExhibitKind).
        std::array<uint32_t, static_cast<size_t>(ExhibitKind::count)> speciesInKind{};

        bool operator==(const ZooObjectiveFacts&) const = default;
    };

    // The kind's name in stats ("animalsBy", ...); "none" for none.
    [[nodiscard]] std::string_view ZooObjectiveKindName(ZooObjectiveKind kind);

    [[nodiscard]] Scenario::Objective MakeZooObjective(const ZooObjectiveSpec& spec);
    // nullopt when the objective is not one of the zoo's.
    [[nodiscard]] std::optional<ZooObjectiveSpec> ZooObjectiveFromObjective(const Scenario::Objective& objective);

    [[nodiscard]] ZooObjectiveFacts CollectZooObjectiveFacts(const GameState_t& gameState);

    [[nodiscard]] bool IsZooObjectiveMet(const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts);

    // M12 (D-2202): how far `facts` are towards the objective, per mille, capped at 1000; 0 for none. Kinds with two
    // conditions take the lower part (avgWelfareBy: housed animals against the target, mean welfare against the bar).
    [[nodiscard]] uint32_t ZooObjectiveProgress(const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts);

    // Pure: no state, no RNG.
    [[nodiscard]] Scenario::ObjectiveStatus EvaluateZooObjective(
        const ZooObjectiveSpec& spec, const ZooObjectiveFacts& facts, uint32_t monthsElapsed, bool allowEarlyCompletion);

    // Adds the objective's description string and its arguments; false when it is not the zoo's.
    bool FormatZooObjective(const Scenario::Objective& objective, Formatter& ft);

    // The scenario editor's options for the four kinds (D-1809, M12 D-2204): animals and births 1-500, species 1-32,
    // years 1-25, welfare 0-255 in steps of 8 and the births kind's housed floor 0-255.
    [[nodiscard]] std::vector<Sim::ModuleObjectiveOption> ZooObjectiveOptions();
} // namespace OpenRCT2::Zoo
