/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../Identifiers.h"
#include "../ZooIdentifiers.h"
#include "../lifecycle/Lifecycle.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace OpenRCT2::Zoo
{
    class AnimalObject;
    class EnclosureRegistry;

    // The stat the rides-and-stalls list's Animals tab shows in its right-hand column and sorts by (D-3500).
    enum class AnimalListStat : uint8_t
    {
        welfare,
        health,
        hunger, // fullness: the food need
        age,
        sex,
        status,
        count,
    };

    // The status stat. An elder is an adult here: the list has no fourth word for it (D-3501).
    enum class AnimalListStatus : uint8_t
    {
        pregnant,
        juvenile,
        adult,
    };

    // One animal of the list (D-3500). Needs are 0-255 like the entity's: 255 is fully met.
    struct AnimalListRow
    {
        EntityId id{ EntityId::GetNull() };
        ObjectEntryIndex species{ kObjectEntryIndexNull };
        EnclosureId pen{ EnclosureId::GetNull() }; // null when it is not in a pen: loose, or an escapee with no home
        uint8_t welfare{};
        uint8_t health{};
        uint8_t fullness{};
        bool hasLifecycle{}; // false: the species neither ages nor breeds, so age and sex mean nothing
        uint16_t ageDays{};
        AnimalSex sex{ AnimalSex::female };
        AnimalListStatus status{ AnimalListStatus::adult };

        bool operator==(const AnimalListRow&) const = default;
    };

    // `species` may return null for a species that is not loaded: that animal has no lifecycle.
    using AnimalSpeciesLookup = std::function<const AnimalObject*(ObjectEntryIndex)>;

    // One row per animal in the park, in entity id order. A pure function of the game state (the animal entities and
    // the zoo state's enclosure registry): it changes nothing. Aquarium tank species are not animals and have no rows.
    [[nodiscard]] std::vector<AnimalListRow> BuildAnimalList(
        const EnclosureRegistry& enclosures, const AnimalSpeciesLookup& species);

    // Worst first, ties in entity id order (the sort is stable, so a list built in id order stays so within ties):
    //   welfare, health, hunger: lowest first.
    //   age: oldest first; animals with no lifecycle last.
    //   sex: females first, then males; animals with no lifecycle last. (There is no worse sex: females can be
    //        pregnant, so they come first.)
    //   status: pregnant, juvenile, adult.
    void SortAnimalList(std::vector<AnimalListRow>& rows, AnimalListStat stat);
} // namespace OpenRCT2::Zoo
