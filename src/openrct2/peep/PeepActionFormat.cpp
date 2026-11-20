/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "PeepActionFormat.h"

#include "../entity/Guest.h"
#include "../entity/Peep.h"
#include "../entity/Staff.h"
#include "../entity/StaffTypeRegistry.h"
#include "../localisation/StringIds.h"
#include "../Context.h"
#include "../GameState.h"
#include "../peep/GuestViewing.h"
#include "../ride/Ride.h"
#include "../sim/Attraction.h"
#include "../sim/RideGate.h"
#include "../sim/SimModule.h"

namespace OpenRCT2
{
    struct MappingStrings
    {
        StringId singular;
        StringId group;
    };

    constexpr auto kPeepActionToStringMapping = std::to_array<MappingStrings>({
        { STR_WALKING, STR_GUESTS_WALKING },                                   // walking
        { STR_SITTING, STR_GUESTS_SITTING },                                   // sitting
        { STR_LOOKING_AT_SCENERY, STR_GUESTS_LOOKING_AT_SCENERY },             // watchingScenery
        { STR_DROWNING, STR_GUESTS_DROWNING },                                 // drowning
        { STR_SELECT_LOCATION, STR_GUESTS_PICKED_UP },                         // pickedUp
        { STR_HEADING_FOR, STR_GUESTS_HEADING_FOR },                           // headingFor
        { STR_WATCHING_RIDE, STR_GUESTS_WATCHING_RIDE },                       // watchingRide
        { STR_WATCHING_CONSTRUCTION_OF, STR_GUESTS_WATCHING_CONSTRUCTION_OF }, // watchingRideConstruction
        { STR_WATCHING_NEW_RIDE_BEING_CONSTRUCTED,
          STR_GUESTS_WATCHING_NEW_RIDE_BEING_CONSTRUCTED },        // watchingRideConstructionUnspecific
        { STR_QUEUING_FOR, STR_GUESTS_QUEUING_FOR },               // queuingFor
        { STR_ON_RIDE, STR_GUESTS_ON_RIDE },                       // onRide
        { STR_IN_RIDE, STR_GUESTS_IN_RIDE },                       // inRide
        { STR_AT_RIDE, STR_GUESTS_AT_RIDE },                       // atShop
        { STR_LEAVING_PARK, STR_GUESTS_LEAVING_PARK },             // leavingPark
        { STR_SWEEPING_FOOTPATH, kStringIdEmpty },                 // sweepingFootpath
        { STR_EMPTYING_LITTER_BIN, kStringIdEmpty },               // emptyingBin
        { STR_WATERING_GARDENS, kStringIdEmpty },                  // wateringGardens
        { STR_MOWING_GRASS, kStringIdEmpty },                      // mowingGrass
        { STR_HEADING_TO_RIDE_FOR_INSPECTION, kStringIdEmpty },    // headingToInspectRide
        { STR_INSPECTING_RIDE, kStringIdEmpty },                   // inspectingRide
        { STR_FIXING_RIDE, kStringIdEmpty },                       // fixingRide
        { STR_ANSWERING_RADIO_CALL, kStringIdEmpty },              // answeringRadioCall
        { STR_RESPONDING_TO_RIDE_BREAKDOWN_CALL, kStringIdEmpty }, // respondingToBreakdownCall
        { STR_LOOKING_AT_SCENERY, STR_GUESTS_LOOKING_AT_SCENERY }, // watchingAttraction, when its provider has no words
    });
    static_assert(std::size(kPeepActionToStringMapping) == kNumPeepActionDescriptionTypes);

    namespace
    {
        void AddText(const Sim::ViewingText& text, Formatter& ft, bool asGroup)
        {
            ft.Add<StringId>(asGroup ? text.group : text.singular);
            if (text.subject != kStringIdNone)
                ft.Add<StringId>(text.subject);
        }

        // A viewing guest's words come from the provider of what it faces (D-2704); false when it has none.
        bool formatViewingTo(const Peep& peep, Formatter& ft, bool asGroup)
        {
            auto* context = GetContext();
            if (context == nullptr)
                return false;
            const auto& attractions = context->GetSimModules().attractions();
            // A guest waiting in an attraction's queue says so (M23, D-3312); otherwise what it faces words it.
            const auto* guest = peep.as<Guest>();
            auto text = guest != nullptr && (guest->currentSeat & kSeatFlagEncounter)
                ? attractions.queueingText(getGameState(), *guest)
                : std::nullopt;
            if (!text.has_value())
                text = attractions.viewingText(getGameState(), TileCoordsXYZ{ peep.nextLoc }, static_cast<Direction>(peep.var37 & 3));
            if (!text.has_value())
                return false;
            AddText(*text, ft, asGroup);
            return true;
        }

        // A module words what a guest does on a ride it runs (M24, D-3410): the aquarium tank it is watching.
        bool formatRideActionTo(const Peep& peep, RideId rideId, Formatter& ft, bool asGroup)
        {
            const auto* guest = peep.as<Guest>();
            const auto* ride = rideId.IsNull() ? nullptr : GetRide(rideId);
            if (guest == nullptr || ride == nullptr)
                return false;
            const auto text = Sim::RideActionText(getGameState(), *guest, *ride);
            if (!text.has_value())
                return false;
            AddText(*text, ft, asGroup);
            return true;
        }
    } // namespace

    void formatPeepActionTo(const Peep& peep, Formatter& ft, bool asGroup)
    {
        // A module's staff type words its own tasks (M13, D-2305).
        if (const auto* staff = peep.as<Staff>(); staff != nullptr)
        {
            const auto* row = FindStaffTypeDescriptor(staff->assignedStaffType);
            if (row != nullptr && row->describeAction != nullptr)
            {
                if (const auto text = row->describeAction(*staff); text.has_value())
                {
                    ft.Add<StringId>(*text);
                    return;
                }
            }
        }

        auto description = peep.getActionDescription();
        if (description.type == PeepActionDescriptionType::watchingAttraction && formatViewingTo(peep, ft, asGroup))
            return;
        const bool isOnRide = description.type == PeepActionDescriptionType::onRide
            || description.type == PeepActionDescriptionType::inRide;
        if (isOnRide && formatRideActionTo(peep, description.rideId, ft, asGroup))
            return;
        auto stringIds = kPeepActionToStringMapping[EnumValue(description.type)];
        ft.Add<StringId>(asGroup ? stringIds.group : stringIds.singular);

        if (!description.rideId.IsNull())
        {
            const auto* ride = GetRide(description.rideId);
            if (ride != nullptr)
            {
                ride->formatNameTo(ft);
            }
        }
    }
} // namespace OpenRCT2
