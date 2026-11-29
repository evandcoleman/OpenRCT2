/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 5: ScriptedParkBuilder's rides, shops and riders. Every change is a game action, as a player's would be.

#include "ScriptedParkBuilder.h"

#include "../../Context.h"
#include "../../Game.h"
#include "../../GameState.h"
#include "../../OpenRCT2.h"
#include "../../actions/GameActionRunner.h"
#include "../../actions/ride/RideCreateAction.h"
#include "../../actions/ride/RideEntranceExitPlaceAction.h"
#include "../../actions/ride/RideSetNameAction.h"
#include "../../actions/ride/RideSetPriceAction.h"
#include "../../actions/ride/RideSetStatusAction.h"
#include "../../actions/track/TrackPlaceAction.h"
#include "../../entity/Guest.h"
#include "../../management/Research.h"
#include "../../object/ObjectManager.h"
#include "../../ride/Ride.h"
#include "../../ride/RideData.h"
#include "../../ride/Track.h"
#include "../../ride/TrackData.h"
#include "../../ride/ted/TrackElementDescriptor.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/TrackElement.h"
#include "../actions/AquariumStockAction.h"
#include "../actions/AquariumTankAddAction.h"
#include "TrackCursor.h"

#include <algorithm>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr money64 kRiderCash = 100.00_GBP;
        constexpr uint8_t kRiderLostCountdown = 200;
        constexpr uint8_t kMaxIntensity = 15;

        std::string Tile(const TileCoordsXY& tile)
        {
            return std::to_string(tile.x) + "," + std::to_string(tile.y);
        }

        // Runs an action as the update loop would, so it applies now instead of being queued for the next tick.
        GameActions::Result RunNow(const GameActions::GameAction& action, GameState_t& gameState)
        {
            const bool previous = gInUpdateCode;
            gInUpdateCode = true;
            auto result = GameActions::Execute(&action, gameState);
            gInUpdateCode = previous;
            return result;
        }

        struct RideObjectInfo
        {
            ObjectEntryIndex entry{ kObjectEntryIndexNull };
            ride_type_t type{ kRideTypeNull };
        };

        std::optional<RideObjectInfo> LoadRideObject(IContext& context, std::string_view objectId)
        {
            auto& objects = context.GetObjectManager();
            auto entry = objects.GetLoadedObjectEntryIndex(objectId);
            if (entry == kObjectEntryIndexNull && objects.LoadObject(objectId) != nullptr)
                entry = objects.GetLoadedObjectEntryIndex(objectId);
            const auto* rideEntry = entry == kObjectEntryIndexNull ? nullptr : GetRideEntryByIndex(entry);
            if (rideEntry == nullptr)
                return std::nullopt;
            return RideObjectInfo{ entry, rideEntry->GetFirstNonNullRideType() };
        }

        // The track element of `ride` on `tile` at a station, if any. Every tile of a flat ride is its station (M22a:
        // the carousel's entrance stands beside any of its 9 tiles).
        const TrackElement* StationTrackAt(const TileCoordsXY& tile, RideId ride)
        {
            if (!MapIsLocationValid(tile.toCoordsXY()))
                return nullptr;
            const auto* owner = GetRide(ride);
            // Flat rides and tower rides (the observation tower) have no station piece: their base is the station.
            const bool singlePiece = owner != nullptr
                && (owner->getRideTypeDescriptor().flags.has(RtdFlag::isFlatRide)
                    || owner->getRideTypeDescriptor().flags.has(RtdFlag::hasSinglePieceStation));
            for (const auto* el : TileElementsView<TrackElement>(tile))
            {
                if (el->getRideIndex() == ride && (el->isStation() || singlePiece))
                    return el;
            }
            return nullptr;
        }
    } // namespace

    ScriptedParkBuilder& ScriptedParkBuilder::ride(std::string_view objectId)
    {
        if (!canContinue())
            return *this;
        const auto info = LoadRideObject(_context, objectId);
        if (!info.has_value())
        {
            fail("ride object " + std::string(objectId) + " is not available");
            return *this;
        }
        const GameActions::RideCreateAction create(info->type, info->entry, 0, 0, 0, RideInspection::every30Minutes);
        auto result = RunNow(create, _gameState);
        if (result.error != GameActions::Status::ok)
        {
            fail("create ride " + std::string(objectId) + " failed: " + result.getErrorTitle() + " / " + result.getErrorMessage());
            return *this;
        }
        _rides.push_back(result.getData<RideId>());
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::track(TrackElemType piece, const TileCoordsXY& tile, Direction direction, int32_t z)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("track() needs a ride()");
            return *this;
        }
        const auto* current = GetRide(_rides.back());
        if (current == nullptr)
        {
            fail("the current ride is gone");
            return *this;
        }
        const GameActions::TrackPlaceAction place(
            current->id, piece, current->type, { tile.toCoordsXY(), z, direction }, 0, 0, 0, {}, false);
        execute(place, "track piece " + std::to_string(EnumValue(piece)) + " at " + Tile(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::trackRun(
        std::span<const TrackElemType> pieces, const TileCoordsXY& tile, Direction direction, int32_t z)
    {
        // As TrackDesignPlaceRide lays a design out: each piece starts where the last one ended.
        TrackCursor cursor{ { tile.toCoordsXY(), z }, direction };
        for (const auto piece : pieces)
        {
            if (!canContinue())
                return *this;
            track(piece, TileCoordsXY(cursor.position), cursor.direction, TrackPieceBaseZ(piece, cursor));
            const auto next = NextTrackCursor(piece, cursor);
            if (!next.has_value())
            {
                fail("trackRun() does not lay diagonal pieces");
                return *this;
            }
            cursor = *next;
        }
        return *this;
    }

    bool ScriptedParkBuilder::rideEntranceOrExit(const TileCoordsXY& tile, bool isExit)
    {
        if (!canContinue())
            return false;
        if (_rides.empty())
        {
            fail("rideEntrance() and rideExit() need a ride()");
            return false;
        }
        const auto rideId = _rides.back();
        // As the construction window places one: the action faces it toward the station tile beside it.
        for (Direction toStation = 0; toStation < kNumOrthogonalDirections; toStation++)
        {
            const auto stationTile = TileCoordsXY(tile.toCoordsXY() + CoordsDirectionDelta[toStation]);
            const auto* station = StationTrackAt(stationTile, rideId);
            if (station == nullptr)
                continue;
            const GameActions::RideEntranceExitPlaceAction place(
                tile.toCoordsXY(), toStation, rideId, station->getStationIndex(), isExit);
            return execute(place, std::string(isExit ? "ride exit" : "ride entrance") + " at " + Tile(tile));
        }
        fail(std::string(isExit ? "ride exit" : "ride entrance") + " at " + Tile(tile) + " is not beside a station");
        return false;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::rideEntrance(const TileCoordsXY& tile)
    {
        rideEntranceOrExit(tile, false);
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::rideExit(const TileCoordsXY& tile)
    {
        rideEntranceOrExit(tile, true);
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::openRide(money64 price)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("openRide() needs a ride()");
            return *this;
        }
        ridePrice(price);
        if (canContinue())
            execute(GameActions::RideSetStatusAction(_rides.back(), RideStatus::open), "open ride");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::ridePrice(money64 price)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("ridePrice() needs a ride()");
            return *this;
        }
        const auto rideId = _rides.back();
        const auto* current = GetRide(rideId);
        if (current != nullptr && current->price[0] != price)
            execute(GameActions::RideSetPriceAction(rideId, price, true), "set ride price");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::rideName(const std::string& name)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("rideName() needs a ride()");
            return *this;
        }
        execute(GameActions::RideSetNameAction(_rides.back(), name), "name ride " + name);
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::shop(std::string_view objectId, const TileCoordsXY& tile, Direction direction)
    {
        ride(objectId);
        if (!canContinue())
            return *this;
        const auto* current = GetRide(_rides.back());
        if (current == nullptr || !current->getRideTypeDescriptor().flags.has(RtdFlag::isShopOrFacility))
        {
            fail(std::string(objectId) + " is not a shop or facility");
            return *this;
        }
        track(TrackElemType::flatTrack1x1A, tile, direction, surfaceZ(tile));
        if (!canContinue())
            return *this;
        execute(GameActions::RideSetStatusAction(current->id, RideStatus::open), "open shop " + std::string(objectId));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::researchRides(
        std::span<const std::string_view> invented, std::span<const std::string_view> uninvented)
    {
        const auto place = [this](std::string_view objectId, bool researched) {
            if (!canContinue())
                return;
            const auto info = LoadRideObject(_context, objectId);
            if (!info.has_value())
            {
                fail("ride object " + std::string(objectId) + " is not available");
                return;
            }
            const auto isThisObject = [&info](const ResearchItem& item) {
                return item.type == Research::EntryType::ride && item.entryIndex == info->entry;
            };
            std::erase_if(_gameState.researchItemsInvented, isThisObject);
            std::erase_if(_gameState.researchItemsUninvented, isThisObject);
            const auto category = GetRideTypeDescriptor(info->type).GetResearchCategory();
            ResearchInsertRideEntry(info->type, info->entry, category, researched);
        };
        for (auto id : invented)
            place(id, true);
        for (auto id : uninvented)
            place(id, false);
        ResearchUpdateUncompletedTypes();
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::currentRide(RideId rideId)
    {
        if (!canContinue())
            return *this;
        if (GetRide(rideId) == nullptr)
        {
            fail("currentRide(): no ride " + std::to_string(rideId.ToUnderlying()));
            return *this;
        }
        _rides.push_back(rideId);
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::aquariumTank(DisplayKind kind)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("aquariumTank() needs a ride()");
            return *this;
        }
        execute(AquariumTankAddAction(_rides.back(), kind), "add aquarium tank");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::stockTank(uint8_t tank, std::string_view species, int16_t count)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("stockTank() needs a ride()");
            return *this;
        }
        auto& objects = _context.GetObjectManager();
        if (objects.GetLoadedObjectEntryIndex(species) == kObjectEntryIndexNull && objects.LoadObject(species) == nullptr)
        {
            fail("missing object: " + std::string(species));
            return *this;
        }
        const auto index = objects.GetLoadedObjectEntryIndex(species);
        execute(AquariumStockAction(_rides.back(), tank, index, count), "stock " + std::string(species));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::startingGuests(std::span<const CoordsXYZ> positions)
    {
        if (!canContinue())
            return *this;
        if (positions.empty())
        {
            fail("no footpath for the starting guests to stand on");
            return *this;
        }
        for (const auto& position : positions)
        {
            auto* guest = Guest::generate(position);
            if (guest == nullptr)
            {
                fail("no room for a starting guest");
                return *this;
            }
            // Guest::generate counts the guest as heading for the park; it is already in it.
            guest->outsideOfPark = false;
            guest->parkEntryTime = _gameState.currentTicks;
            DecrementGuestsHeadingForPark();
            IncrementGuestsInPark();
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::boardRiders(const TileCoordsXY& from, uint32_t count)
    {
        if (!canContinue())
            return *this;
        if (_rides.empty())
        {
            fail("boardRiders() needs a ride() or shop()");
            return *this;
        }
        const auto rideId = _rides.back();
        const CoordsXYZ start{ from.toCoordsXY().toTileCentre(), TileElementHeight(from.toCoordsXY().toTileCentre()) };
        for (uint32_t i = 0; i < count; i++)
        {
            auto* guest = Guest::generate(start);
            if (guest == nullptr)
            {
                fail("no room for rider " + std::to_string(i));
                return *this;
            }
            guest->outsideOfPark = false;
            guest->cashInPocket = kRiderCash;
            guest->intensity = IntensityRange(0, kMaxIntensity);
            guest->nauseaTolerance = PeepNauseaTolerance::high;
            guest->hunger = 0;
            guest->thirst = 0;
            guest->guestHeadingToRideId = rideId;
            guest->guestIsLostCountdown = kRiderLostCountdown;
            guest->resetPathfindGoal();
            _riders.push_back(guest->id);
        }
        return *this;
    }
} // namespace OpenRCT2::Zoo
