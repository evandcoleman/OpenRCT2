/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M24: a zoo park with one aquarium (a 3x3 walk-in ride, D-3402) beside a path, entrance and exit on its north side.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/Track.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AquariumStockAction.h>
#include <openrct2/zoo/actions/AquariumTankAddAction.h>
#include <openrct2/zoo/aquarium/AquariumState.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

#include <algorithm>
#include <gtest/gtest.h>
#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2::ZooTest
{
    constexpr std::string_view kAquariumObjectId = "zoo.ride.aquarium";

    class ZooAquariumFixture : public ZooTestFixture
    {
    protected:
        static constexpr uint8_t kLandHeight = 14;
        static constexpr int32_t kGroundZ = kLandHeight * kCoordsZStep;
        // The building covers (7..9, 12..14); the path runs along y = 10, the entrance and exit stand on y = 11.
        static constexpr TileCoordsXY kCentre{ 8, 13 };
        static constexpr TileCoordsXY kEntrance{ 7, 11 };
        static constexpr TileCoordsXY kExit{ 9, 11 };
        static constexpr TileCoordsXY kPathFrom{ 2, 10 };
        static constexpr TileCoordsXY kPathTo{ 14, 10 };

        // M26: the ride object built (an exhibit house theme's, D-3731) and species loaded and researched beside the
        // tank species; set before build().
        std::string_view houseObject{ kAquariumObjectId };
        std::vector<std::string_view> extraSpecies;

        void SetUp() override
        {
            ZooTestFixture::SetUp();
            seed();
        }

        // A fresh zoo park (rides off) with the path; the caller adds the rest.
        Zoo::ScriptedParkBuilder& base(Zoo::ScriptedParkBuilder& builder)
        {
            return builder.map(24, 24).flatLand(kLandHeight).ownAll().pathLine(kPathFrom, kPathTo);
        }

        // The aquarium on the base park, opened at `price`; `riders` guests start at the path's west end heading for it.
        // The four tank species are loaded and researched, except those in `uninventedSpecies`.
        Zoo::ScriptedParkResult buildAquarium(
            money64 price = 0, uint32_t riders = 0, std::span<const std::string_view> uninventedSpecies = {})
        {
            std::vector<std::string_view> invented;
            std::ranges::copy_if(kTankSpeciesObjectIds, std::back_inserter(invented), [&](std::string_view id) {
                return std::ranges::find(uninventedSpecies, id) == uninventedSpecies.end();
            });
            invented.insert(invented.end(), extraSpecies.begin(), extraSpecies.end());
            Zoo::ScriptedParkBuilder builder(gameState(), *context);
            base(builder)
                .ride(houseObject)
                .track(TrackElemType::flatTrack3x3, kCentre, 0, kGroundZ)
                .rideEntrance(kEntrance)
                .rideExit(kExit)
                .openRide(price)
                .researchAnimals(invented, uninventedSpecies);
            if (riders > 0)
                builder.boardRiders(kPathFrom, riders);
            return builder.finish();
        }

        Ride* aquarium(const Zoo::ScriptedParkResult& result)
        {
            return result.rides.empty() ? nullptr : GetRide(result.rides.front());
        }

        // M24 step 6 on: the built aquarium's id, set by build().
        RideId ride{ RideId::GetNull() };
        // £100,000: six shark tunnels and their sharks.
        static constexpr money64 kTestCash = 1'000'000;

        // The aquarium (as buildAquarium) with cash for any tanks and stock a test buys.
        void build(std::span<const std::string_view> uninventedSpecies = {})
        {
            const auto result = buildAquarium(0, 0, uninventedSpecies);
            ASSERT_TRUE(result.success) << result.error;
            ASSERT_NE(aquarium(result), nullptr);
            ride = aquarium(result)->id;
            gameState().park.cash = kTestCash;
        }

        // Runs now, as the builder does, rather than queueing the action for the next tick.
        GameActions::Result run(const GameActions::GameAction& action)
        {
            const bool wasInUpdateCode = gInUpdateCode;
            gInUpdateCode = true;
            auto result = GameActions::Execute(&action, gameState());
            gInUpdateCode = wasInUpdateCode;
            return result;
        }

        GameActions::Result addTank(Zoo::DisplayKind kind)
        {
            return run(Zoo::AquariumTankAddAction(ride, kind));
        }

        GameActions::Result stock(uint8_t tank, std::string_view species, int16_t delta)
        {
            return run(Zoo::AquariumStockAction(ride, tank, loadedIndex(species), delta));
        }

        const Zoo::AquariumRecord* record()
        {
            return Zoo::GetZooState(gameState()).aquariums.find(ride);
        }

        uint16_t countIn(uint8_t tank, std::string_view species)
        {
            const auto* found = record();
            return found == nullptr || tank >= found->tanks.size() ? 0 : Zoo::CountOf(found->tanks[tank], loadedIndex(species));
        }

        // A loaded object's index, kObjectEntryIndexNull when it is not loaded.
        ObjectEntryIndex loadedIndex(std::string_view objectId)
        {
            return context->GetObjectManager().GetLoadedObjectEntryIndex(objectId);
        }
    };
} // namespace OpenRCT2::ZooTest
