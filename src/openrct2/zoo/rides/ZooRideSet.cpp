/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooRideSet.h"

#include "../../localisation/StringIds.h"
#include "../../management/Research.h"
#include "../../object/Object.h"
#include "../../ride/Ride.h"
#include "../../ride/RideData.h"
#include "OpenTrackSet.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        bool IsShopOrFacility(ride_type_t rideType)
        {
            return GetRideTypeDescriptor(rideType).flags.has(RtdFlag::isShopOrFacility);
        }
    } // namespace

    bool IsZooRideType(ride_type_t rideType)
    {
        if (rideType >= RIDE_TYPE_COUNT)
            return false;
        if (IsShopOrFacility(rideType))
            return true;
        switch (rideType)
        {
            // Transport
            case RIDE_TYPE_MINIATURE_RAILWAY:
            case RIDE_TYPE_MONORAIL:
            case RIDE_TYPE_SUSPENDED_MONORAIL:
            case RIDE_TYPE_CHAIRLIFT:
            // Family rides
            case RIDE_TYPE_MERRY_GO_ROUND:
            case RIDE_TYPE_OBSERVATION_TOWER:
            case RIDE_TYPE_BOAT_HIRE:
            case RIDE_TYPE_JUNIOR_ROLLER_COASTER:
            // The aquarium house (M24, D-3414)
            case RIDE_TYPE_AQUARIUM:
                return true;
            default:
                return false;
        }
    }

    bool HasOpenArt(const Object& object)
    {
        return object.HasOwnImages();
    }

    bool IsZooRideAllowed(ride_type_t rideType, bool openMode, bool hasOpenArt)
    {
        if (!IsZooRideType(rideType))
            return false;
        if (!openMode)
            return true;
        // Open graphics (D-3204): the object's images must be its own, and a ride type's track art must be open too.
        return hasOpenArt && (IsShopOrFacility(rideType) || IsOpenTrackRideType(rideType));
    }

    bool IsSupersededByRct2Ride(std::string_view objectIdentifier)
    {
        return objectIdentifier == "zoo.ride.carousel" || objectIdentifier == "zoo.ride.monorail";
    }

    std::optional<ResearchCategory> ZooResearchCategory(ride_type_t rideType)
    {
        if (rideType == RIDE_TYPE_JUNIOR_ROLLER_COASTER || rideType == RIDE_TYPE_BOAT_HIRE)
            return ResearchCategory::gentle;
        // M24 (D-3415): the aquarium is researched with the animals.
        if (rideType == RIDE_TYPE_AQUARIUM)
            return ResearchCategory::module;
        return std::nullopt;
    }

    StringId ZooResearchCategoryLabel(ResearchCategory category)
    {
        switch (category)
        {
            case ResearchCategory::transport:
                return STR_ZOO_RESEARCH_TRANSPORT;
            case ResearchCategory::gentle:
                return STR_ZOO_RESEARCH_FAMILY_RIDES;
            case ResearchCategory::shop:
                return STR_ZOO_RESEARCH_GUEST_SERVICES;
            case ResearchCategory::sceneryGroup:
                return STR_ZOO_RESEARCH_HABITATS;
            default:
                return kStringIdNone;
        }
    }
} // namespace OpenRCT2::Zoo
