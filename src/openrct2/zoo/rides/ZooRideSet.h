/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../localisation/StringIdType.h"
#include "../../ride/RideTypes.h"

#include <cstdint>
#include <optional>

enum class ResearchCategory : uint8_t;

#include <string_view>

namespace OpenRCT2
{
    class Object;
}

/**
 * The zoo's ride set (M18, D-2801). A zoo park with rides off still builds the rides a real zoo runs: transport
 * (miniature railway, monorail, suspended monorail, chairlift), family rides (merry-go-round, observation tower,
 * boat hire, junior coaster) and every shop and facility. Every other ride type stays refused.
 */
namespace OpenRCT2::Zoo
{
    // Whether a zoo park may build this ride type with RCT2 graphics.
    [[nodiscard]] bool IsZooRideType(ride_type_t rideType);

    // Whether an object's images are its own (D-2808): none come from RCT1/RCT2 data files.
    [[nodiscard]] bool HasOpenArt(const Object& object);

    // The zoo's rule for one ride object. With RCT2 graphics, the allow-list decides. In open graphics mode an object
    // must have open art, and a ride type must also be a shop or facility or one whose track art is open
    // (OpenTrackSet, M22, D-3204).
    [[nodiscard]] bool IsZooRideAllowed(ride_type_t rideType, bool openMode, bool hasOpenArt);

    // The zoo's own ride objects that duplicate an RCT2 ride (carousel vs mgr1, monorail vs mono1, D-3471). Hidden from
    // construction and research in RCT2 mode; open mode keeps them.
    [[nodiscard]] bool IsSupersededByRct2Ride(std::string_view objectIdentifier);

    // The research category a zoo park files a ride type under (D-2802): the junior coaster and boat hire are Family
    // rides (gentle). nullopt keeps the ride's own category.
    [[nodiscard]] std::optional<ResearchCategory> ZooResearchCategory(ride_type_t rideType);

    // The zoo's label for a research category (D-2802): Transport, Family rides, Guest services and Habitats & scenery.
    // kStringIdNone for Animals (the animal research provider names it) and for the categories a zoo park folds away.
    [[nodiscard]] StringId ZooResearchCategoryLabel(ResearchCategory category);
} // namespace OpenRCT2::Zoo
