/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../../localisation/StringIds.h"
#include "../../RideData.h"
#include "../../RideStringIds.h"

// clang-format off
namespace OpenRCT2
{
// Zoo fork (M24, D-3402): the aquarium house. A 3x3 walk-in flat ride run in the Crooked House operating mode, whose
// batch visit length the zoo module sets (D-3403); no breakdowns, no music, free entry by default (D-3413). Listed with
// the shops and stalls (D-3414). M24c paints it as a building (D-3420, paint/track/zoo/Aquarium.cpp): each of the nine
// tiles draws its own column of the house from Cars[0].baseImageId (= the object's images offset + 3 preview slots).
constexpr RideTypeDescriptor kAquariumRTD =
{
    .Category = RideCategory::shop,
    .StartTrackPiece = TrackElemType::flatTrack3x3,
    .TrackPaintFunctions = TrackDrawerDescriptor({
        .trackStyle = TrackStyle::aquarium,
        .enabledTrackGroups = {},
        .extraTrackGroups = {},
    }),
    .InvertedTrackPaintFunctions = {},
    .flags = RtdFlags(RtdFlag::hasSinglePieceStation, RtdFlag::cannotHaveGaps,
                     RtdFlag::hasLoadOptions, RtdFlag::vehicleIsIntegral, RtdFlag::noWallsAroundTrack,
                     RtdFlag::isFlatRide, RtdFlag::describeAsInside,
                     RtdFlag::hasEntranceAndExit, RtdFlag::singleSession,
                     RtdFlag::listVehiclesSeparately),
    .rideModes = { RideMode::crookedHouse },
    .DefaultMode = RideMode::crookedHouse,
    .Naming = { STR_ZOO_RIDE_NAME_AQUARIUM, STR_ZOO_RIDE_DESCRIPTION_AQUARIUM },
    .NameConvention = { RideComponentType::building, RideComponentType::structure, RideComponentType::station },
    .availableBreakdowns = {},
    .Heights = { 16, 96, 3, 2, },
    .MaxMass = 255,
    .LiftData = { Audio::SoundId::null, 5, 5 },
    .RatingsMultipliers = { 15, 8, 0 },
    .UpkeepCosts = { 30, 1, 0, 0, 0, 0 },
    .BuildCosts = { 250.00_GBP, 1.00_GBP, 1, },
    .DefaultPrices = { 0, 0 },
    .DefaultMusic = {},
    .PhotoItem = ShopItem::photo,
    .BonusValue = 22,
    .ColourPresets = TRACK_COLOUR_PRESETS(
        { Drawing::Colour::lightBlue, Drawing::Colour::white, Drawing::Colour::grey },
    ),
    .ColourPreview = { 0, 0 },
    .ColourKey = RideColourKey::ride,
    .Name = "aquarium",
    .RatingsData =
    {
        RatingsCalculationType::flatRide,
        { RideRating::make(1, 50), RideRating::make(0, 30), RideRating::make(0, 0) },
        0,
        7,
        false,
        { { RatingsModifierType::noModifier, 0, 0, 0, 0 } }
    },
    .UpdateRotating = UpdateRotatingDefault,
    .LightFXAddLightsMagicVehicle = nullptr,
    .StartRideMusic = RideAudio::DefaultStartRideMusicChannel,
    .DesignCreateMode = TrackDesignCreateMode::standard,
    .MusicUpdateFunction = DefaultMusicUpdate,
    .Classification = RideClassification::ride,
    .UpdateLeaveEntrance = PeepUpdateRideLeaveEntranceDefault,
    .SpecialElementRatingAdjustment = SpecialTrackElementRatingsAdjustment_Default,
    .GetGuestWaypointLocation = GetGuestWaypointLocationDefault,
    .ConstructionWindowContext = RideConstructionWindowContext::standard,
    .RideUpdate = nullptr,
    .UpdateMeasurementsSpecialElements = RideUpdateMeasurementsSpecialElements_Default,
    .specialType = RtdSpecialType::walkIn,
};
} // namespace OpenRCT2
// clang-format on
