/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../object/ObjectTypes.h"
#include "../localisation/StringIdType.h"
#include "../ride/RideTypes.h"
#include "SimModule.h"
#include "../world/Location.hpp"

#include <cstdint>
#include <optional>
#include <vector>

enum class AwardType : uint16_t;
enum class ResearchCategory : uint8_t;
struct ResearchItem;

namespace OpenRCT2
{
    struct GameState_t;
    struct TileElement;
    struct Ride;
    enum class StaffType : uint8_t;
} // namespace OpenRCT2

namespace OpenRCT2::Scenario
{
    enum class ObjectiveType : uint8_t;
}

/**
 * Ride gates (PLAN 3, M8, D-1803). A sim module may hide rides in a park it owns: ride construction,
 * ride research and ride objectives are then bypassed, while existing rides keep running. Each gate is a
 * pure predicate here so it can be tested without a UI; with no module, or in a park no module owns,
 * every gate returns upstream's answer.
 */
namespace OpenRCT2::Sim
{
    // Whether the context's sim modules hide rides in this park. False with no context.
    [[nodiscard]] bool RidesHidden(const GameState_t& gameState);

    // Upstream awards judged on rides, value for money included (D-1804): not granted while rides are hidden.
    [[nodiscard]] bool IsRideAward(AwardType type);
    // Transport, gentle, roller coaster, thrill and water: research skips them while rides are hidden (D-1805).
    [[nodiscard]] bool IsRideResearchCategory(ResearchCategory category);
    // Whether this park may build a ride of this type from the loaded ride object `rideEntry` (M18, D-2801). True
    // with no context, in a park no module owns, or with rides switched on.
    [[nodiscard]] bool IsRideTypeAllowed(const GameState_t& gameState, ride_type_t rideType, ObjectEntryIndex rideEntry);
    // Whether research may pick this item: anything but a ride item, or a ride the park may build (D-2801).
    [[nodiscard]] bool IsResearchItemOffered(const GameState_t& gameState, const ResearchItem& item);
    // Whether support painting draws the supports of `element` on the tile at `position` (M18, D-2804). True for
    // anything but track, with no context, and in a park no module owns. Read-only: support painting calls it.
    [[nodiscard]] bool IsTrackSupportPainted(const GameState_t& gameState, const TileElement* element, const CoordsXY& position);
    // The message refusing this build in a park a module owns (M19, D-2901), or kStringIdNone. kStringIdNone with no
    // context and in a park no module owns. Game actions' Query call it, so the server decides for every peer.
    // Whether the construction window offers this track piece of this ride type; false hides its button (M22b, D-3205).
    [[nodiscard]] bool IsTrackPieceOffered(const GameState_t& gameState, ride_type_t rideType, TrackElemType piece);
    [[nodiscard]] StringId BuildRefusal(const GameState_t& gameState, const BuildAttempt& attempt);
    // Excitement (hundredths) the sim modules add to this ride's ratings (M18, D-2806); 0 with no context.
    [[nodiscard]] int32_t RideExcitementBonus(const GameState_t& gameState, const Ride& ride);
    // How long a Crooked House style cycle of this ride lasts (M24, D-3403): a module's visit length, else `fallback`.
    [[nodiscard]] uint16_t RideVisitTicks(const GameState_t& gameState, const Ride& ride, uint16_t fallback);
    // Tells the sim modules a ride is about to be deleted (M24, D-3417). Nothing with no context.
    void NotifyRideRemoved(GameState_t& gameState, RideId ride);
    // Tells the sim modules a guest is leaving a ride (M24, D-3432). Nothing with no context.
    void NotifyRideVisitEnded(GameState_t& gameState, const Ride& ride, Guest& guest);
    // A module's words for a guest on this ride (M24, D-3410); nullopt with no context or when no module has any.
    [[nodiscard]] std::optional<ViewingText> RideActionText(const GameState_t& gameState, const Guest& guest, const Ride& ride);

    // The category research files this item under (M18, D-2802): a module may remap a ride item in a park it owns
    // (the zoo files its junior coaster and boat hire under gentle). Computed when read; the saved byte never moves.
    [[nodiscard]] ResearchCategory EffectiveResearchCategory(const GameState_t& gameState, const ResearchItem& item);
    // The New Ride window tab a ride type is listed under, or nullopt for a type with no ride category. The tab is the
    // ride's research category when that is a tab (the zoo files its junior coaster and boat hire under Family rides,
    // D-2802); a category with no tab of its own (the zoo's Animals, D-3436) falls back to the ride type's own category,
    // so a ride researched there is still offered to build (D-3570).
    [[nodiscard]] std::optional<ResearchCategory> NewRideTab(const GameState_t& gameState, ride_type_t rideType);
    // Whether the New Ride window lists this ride object under its Animal Houses tab instead of the tab NewRideTab
    // names for its ride type (the zoo's exhibit houses, D-3821). Presentation only: research and the saved category
    // are untouched, and a park no module owns never has the tab.
    [[nodiscard]] bool ListsAsAnimalHouse(const GameState_t& gameState, ObjectEntryIndex rideEntry);
    // The research item the owning module says comes with `item` when it is invented (an animal house brings the
    // first species it can hold, D-3832); empty when none, or in a park no module owns.
    [[nodiscard]] std::optional<ResearchItem> ModuleBundledResearch(const GameState_t& gameState, const ResearchItem& item);
    // The owning module's label for a research category (the zoo's labels, D-2802); kStringIdNone keeps upstream's.
    [[nodiscard]] StringId ModuleResearchCategoryLabel(const GameState_t& gameState, ResearchCategory category);
    // The owning module's label for one research item, over its category's (D-3821); kStringIdNone keeps the category's.
    [[nodiscard]] StringId ModuleResearchItemCategoryLabel(const GameState_t& gameState, const ResearchItem& item);
    // The research priority checkbox label for a category: the module's, else upstream's.
    [[nodiscard]] StringId ResearchCategoryLabel(const GameState_t& gameState, ResearchCategory category);
    // The research window's priority checkboxes, in order (D-2803): the shown categories, then the module's Animals
    // row when the park researches module items.
    [[nodiscard]] std::vector<ResearchCategory> ResearchPriorityRows(bool ridesHidden, bool hasModuleResearch);
    [[nodiscard]] std::vector<ResearchCategory> ResearchPriorityRows(const GameState_t& gameState, bool hasModuleResearch);

    // UI gates (D-1803). Each takes whether rides are hidden; with false it returns upstream's answer.

    // The ride categories the New Ride window has tabs for, in tab order; its research tab is always shown.
    [[nodiscard]] std::vector<ResearchCategory> VisibleNewRideTabs(bool ridesHidden);
    // Research priority checkboxes and New Ride tabs: while rides are hidden, the roller coaster, thrill and water
    // categories are folded away (D-1803, D-2802); transport and gentle stay for the module's ride set.
    [[nodiscard]] bool IsResearchCategoryShown(ResearchCategory category, bool ridesHidden);
    // Objectives judged on rides (PLAN 3): old scenarios still evaluate them, the editor stops offering them.
    [[nodiscard]] bool IsRideObjective(Scenario::ObjectiveType type);
    // Listed in the scenario editor's objective dropdown.
    [[nodiscard]] bool IsObjectiveOffered(
        Scenario::ObjectiveType type, bool ridesHidden, bool noMoney, bool ridePricesUnlocked);
    // Kept by the scenario editor; anything else is reset to the default objective.
    [[nodiscard]] bool IsObjectiveAllowed(
        Scenario::ObjectiveType type, bool ridesHidden, bool noMoney, bool ridePricesUnlocked);
    // Mechanics stay hireable while any ride that can break down exists (PLAN 3, D-1806).
    [[nodiscard]] bool IsStaffHireable(StaffType type, bool ridesHidden, const GameState_t& gameState);
} // namespace OpenRCT2::Sim
