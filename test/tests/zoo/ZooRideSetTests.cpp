/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M18 step 2 (D-2801, D-2808): the zoo ride allow-list. A zoo park builds the zoo's transport and family rides and
// every shop; every other coaster and thrill ride stays refused. Outside a zoo park, or with rides switched on,
// nothing changes. In open graphics mode ride types are refused and only stalls with open art pass.
//
// The ride objects come from OpenRCT2's objects package (build/data/object, JSON descriptors). The tests run
// headless with no graphics, so no RCT2 image data is read; they skip when the package is not installed.

#include "ScopedOpenMode.h"
#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectFactory.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/rides/ZooRideSet.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kMonorail = "rct2.ride.mono1";
    constexpr std::string_view kJuniorCoaster = "rct2.ride.zldb";
    constexpr std::string_view kBurgerBar = "rct2.ride.burgb";
    constexpr std::string_view kCorkscrewCoaster = "rct2.ride.arrt1";
    constexpr std::string_view kTwist = "rct2.ride.twist1";
    constexpr std::string_view kOpenStall = "zoo.test.open_stall";
} // namespace

class ZooRideSet : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        if (context->GetObjectRepository().FindObject(kMonorail) == nullptr)
            GTEST_SKIP() << "OpenRCT2's objects package (rct2.ride.*) is not installed in build/data/object";
    }

    // A fresh zoo park with the given ride objects loaded; rides switched on or off.
    void buildZooPark(bool ridesEnabled, bool zoo = true)
    {
        ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        if (zoo)
            builder.loadObject(ScriptedParkBuilder::kDefaultSpecies).ridesEnabled(ridesEnabled);
        else
            builder.unloadSpecies(ScriptedParkBuilder::kEverySpeciesObject);
        for (auto id : { kMonorail, kJuniorCoaster, kBurgerBar, kCorkscrewCoaster, kTwist })
            builder.loadObject(id);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    GameActions::Status queryCreate(std::string_view objectId)
    {
        auto& objectManager = context->GetObjectManager();
        const auto entry = objectManager.GetLoadedObjectEntryIndex(objectId);
        EXPECT_NE(entry, kObjectEntryIndexNull) << objectId;
        const auto* rideEntry = GetRideEntryByIndex(entry);
        EXPECT_NE(rideEntry, nullptr) << objectId;
        if (rideEntry == nullptr)
            return GameActions::Status::unknown;
        auto action = GameActions::RideCreateAction(
            rideEntry->GetFirstNonNullRideType(), entry, 0, 0, 0, RideInspection::every30Minutes);
        return GameActions::Query(&action, gameState()).error;
    }
};

TEST_F(ZooRideSet, AllowListIsTheZooRideTypes)
{
    for (auto type : { RIDE_TYPE_MINIATURE_RAILWAY, RIDE_TYPE_MONORAIL, RIDE_TYPE_SUSPENDED_MONORAIL, RIDE_TYPE_CHAIRLIFT,
                       RIDE_TYPE_MERRY_GO_ROUND, RIDE_TYPE_OBSERVATION_TOWER, RIDE_TYPE_BOAT_HIRE,
                       RIDE_TYPE_JUNIOR_ROLLER_COASTER, RIDE_TYPE_FOOD_STALL, RIDE_TYPE_TOILETS, RIDE_TYPE_FIRST_AID,
                       RIDE_TYPE_INFORMATION_KIOSK, RIDE_TYPE_SHOP, RIDE_TYPE_DRINK_STALL, RIDE_TYPE_CASH_MACHINE })
    {
        EXPECT_TRUE(IsZooRideType(type)) << GetRideTypeDescriptor(type).Name;
    }
    for (auto type : { RIDE_TYPE_CORKSCREW_ROLLER_COASTER, RIDE_TYPE_LOOPING_ROLLER_COASTER, RIDE_TYPE_TWIST,
                       RIDE_TYPE_GO_KARTS, RIDE_TYPE_LOG_FLUME, RIDE_TYPE_HAUNTED_HOUSE, RIDE_TYPE_SPIRAL_SLIDE })
    {
        EXPECT_FALSE(IsZooRideType(type)) << GetRideTypeDescriptor(type).Name;
    }
}

TEST_F(ZooRideSet, ZooParkCreatesZooRidesAndRefusesTheRest)
{
    buildZooPark(false);
    ASSERT_TRUE(Sim::RidesHidden(gameState()));
    EXPECT_EQ(queryCreate(kMonorail), GameActions::Status::ok);
    EXPECT_EQ(queryCreate(kJuniorCoaster), GameActions::Status::ok);
    EXPECT_EQ(queryCreate(kBurgerBar), GameActions::Status::ok);
    EXPECT_EQ(queryCreate(kCorkscrewCoaster), GameActions::Status::disallowed);
    EXPECT_EQ(queryCreate(kTwist), GameActions::Status::disallowed);
}

TEST_F(ZooRideSet, UpstreamParkAndRidesEnabledAllowEverything)
{
    for (const bool zoo : { false, true })
    {
        buildZooPark(true, zoo);
        ASSERT_FALSE(Sim::RidesHidden(gameState())) << zoo;
        for (auto id : { kMonorail, kJuniorCoaster, kBurgerBar, kCorkscrewCoaster, kTwist })
            EXPECT_EQ(queryCreate(id), GameActions::Status::ok) << id << " zoo=" << zoo;
    }
}

// D-2808: open art is decided by where the images come from, not by the object's namespace.
TEST_F(ZooRideSet, OpenArtIsDecidedByImageSource)
{
    const auto burgerBar = ObjectFactory::CreateObjectFromJsonFile(
        std::string(context->GetObjectRepository().FindObject(kBurgerBar)->Path), false);
    ASSERT_NE(burgerBar, nullptr);
    EXPECT_FALSE(HasOpenArt(*burgerBar)) << "its images are $RCT2:OBJDATA references";

    const auto openStall = ObjectFactory::CreateObjectFromJsonFile(FixtureObjectJsonPath(kOpenStall), false);
    ASSERT_NE(openStall, nullptr);
    EXPECT_TRUE(HasOpenArt(*openStall)) << "its images are the object's own PNGs";
}

TEST_F(ZooRideSet, OpenModeRefusesRideTypesAndStallsWithoutOpenArt)
{
    // RCT2 graphics: the allow-list decides; art does not matter.
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_MONORAIL, false, false));
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_FOOD_STALL, false, false));
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_CORKSCREW_ROLLER_COASTER, false, true));
    // Open graphics: a ride type whose track has no open art is refused even with an open object (M22b: the miniature
    // railway); an open track type only with its own object's art (not RCT2's mono1); a stall only with open art.
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_MINIATURE_RAILWAY, true, true));
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_MONORAIL, true, false));
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_FOOD_STALL, true, false));
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_FOOD_STALL, true, true));
}

// D-3471, D-3571: only the zoo's carousel and monorail are hidden in RCT2 mode. Every other zoo ride object (the
// aquarium, the stalls and facilities) stays buildable there.
TEST_F(ZooRideSet, OnlyTheCarouselAndMonorailAreSupersededByRct2Rides)
{
    EXPECT_TRUE(IsSupersededByRct2Ride("zoo.ride.carousel"));
    EXPECT_TRUE(IsSupersededByRct2Ride("zoo.ride.monorail"));
    for (const auto* id : { "zoo.ride.aquarium", "zoo.ride.food_stall", "zoo.ride.drink_stall", "zoo.ride.gift_shop",
                            "zoo.ride.info_kiosk", "zoo.ride.first_aid", "zoo.ride.toilets", "rct2.ride.mgr1",
                            "rct2.ride.mono1" })
        EXPECT_FALSE(IsSupersededByRct2Ride(id)) << id;
}

TEST_F(ZooRideSet, RCT2ModeAllowsTheAquarium)
{
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_AQUARIUM, false, false));
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_AQUARIUM, false, true));
}

// M22 (D-3204): in open graphics a ride type is allowed when its track art is open (OpenTrackSet) and its object's
// images are its own. M22a opens the carousel, M22b the monorail.
TEST_F(ZooRideSet, OpenModeAllowsOpenTrackTypesWithOpenArt)
{
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_MERRY_GO_ROUND, true, true));
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_MERRY_GO_ROUND, true, false)) << "RCT2's carousel object";
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_MONORAIL, true, true)) << "open track art since M22b";
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_MONORAIL, true, false)) << "RCT2's mono1 object";
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_MINIATURE_RAILWAY, true, true)) << "no open track art until M22c";
    EXPECT_FALSE(IsZooRideAllowed(RIDE_TYPE_CHAIRLIFT, true, true)) << "no open art planned before M24";
    EXPECT_TRUE(IsZooRideAllowed(RIDE_TYPE_MERRY_GO_ROUND, false, false)) << "RCT2 graphics: the allow-list decides";
}

// Research skips only the ride items a zoo park may not build (D-1805 narrowed by D-2801).
TEST_F(ZooRideSet, ResearchOffersZooRidesOnly)
{
    buildZooPark(false);
    auto& gs = gameState();
    const auto itemFor = [this](std::string_view id) {
        const auto entry = context->GetObjectManager().GetLoadedObjectEntryIndex(id);
        const auto* rideEntry = GetRideEntryByIndex(entry);
        const auto type = rideEntry->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, GetRideTypeDescriptor(type).GetResearchCategory(), 0);
    };
    EXPECT_TRUE(Sim::IsResearchItemOffered(gs, itemFor(kMonorail)));
    EXPECT_TRUE(Sim::IsResearchItemOffered(gs, itemFor(kJuniorCoaster)));
    EXPECT_TRUE(Sim::IsResearchItemOffered(gs, itemFor(kBurgerBar)));
    EXPECT_FALSE(Sim::IsResearchItemOffered(gs, itemFor(kCorkscrewCoaster)));
    EXPECT_FALSE(Sim::IsResearchItemOffered(gs, itemFor(kTwist)));
}

// A zoo park that builds a monorail can hire a mechanic to maintain it (D-1806 still holds).
TEST_F(ZooRideSet, MechanicHireableOnceAZooRideExists)
{
    buildZooPark(false);
    EXPECT_FALSE(Sim::IsStaffHireable(StaffType::mechanic, true, gameState()));
    auto& objectManager = context->GetObjectManager();
    const auto entry = objectManager.GetLoadedObjectEntryIndex(kMonorail);
    auto action = GameActions::RideCreateAction(RIDE_TYPE_MONORAIL, entry, 0, 0, 0, RideInspection::every30Minutes);
    ASSERT_EQ(GameActions::Execute(&action, gameState()).error, GameActions::Status::ok);
    tick(1); // a top-level action outside the update loop is queued for the next tick
    EXPECT_TRUE(Sim::IsStaffHireable(StaffType::mechanic, true, gameState()));
}

// M18 review P1-B: the gate feeds RideCreateAction and research, so it reads only synced state. A server with RCT2
// data and a client without it, or a replay played in either mode, must decide the same.
namespace
{
    struct GateDecisions
    {
        std::vector<GameActions::Status> creates;
        std::vector<bool> offered;
        uint8_t uncompletedCategories{};

        bool operator==(const GateDecisions&) const = default;
    };
} // namespace

class ZooRideGateSync : public ZooRideSet
{
protected:
    void SetUp() override
    {
        ZooRideSet::SetUp();
        if (IsSkipped())
            return;
        if (std::getenv("ZOO_NO_RCT2") != nullptr)
            GTEST_SKIP() << "the test sets ZOO_NO_RCT2 itself";
    }

    ResearchItem itemFor(std::string_view id)
    {
        const auto entry = context->GetObjectManager().GetLoadedObjectEntryIndex(id);
        const auto type = GetRideEntryByIndex(entry)->GetFirstNonNullRideType();
        return ResearchItem(Research::EntryType::ride, entry, type, GetRideTypeDescriptor(type).GetResearchCategory(), 0);
    }

    GateDecisions decide()
    {
        GateDecisions d;
        for (auto id : { kMonorail, kJuniorCoaster, kBurgerBar, kCorkscrewCoaster })
        {
            d.creates.push_back(queryCreate(id));
            d.offered.push_back(Sim::IsResearchItemOffered(gameState(), itemFor(id)));
        }
        ResearchUpdateUncompletedTypes();
        d.uncompletedCategories = gameState().researchUncompletedCategories;
        return d;
    }

    void researchAll()
    {
        std::vector<std::string_view> ids{ kMonorail, kJuniorCoaster, kBurgerBar, kCorkscrewCoaster };
        ScriptedParkBuilder builder(gameState(), *context, ScriptedParkBuilder::Mode::attach);
        ASSERT_TRUE(builder.researchRides({}, ids).finish().success);
    }
};

TEST_F(ZooRideGateSync, MachineModeDoesNotChangeTheGate)
{
    buildZooPark(false);
    researchAll();
    const auto rct2Machine = decide();
    GateDecisions openMachine;
    {
        ScopedOpenMode openMode;
        openMachine = decide();
    }
    EXPECT_TRUE(rct2Machine == openMachine) << "create/research decisions differ with ZOO_NO_RCT2 on this machine";
    EXPECT_EQ(rct2Machine.creates.front(), GameActions::Status::ok) << "an RCT2-art park builds the monorail";
}

// A park whose scenario started on a machine without RCT2 graphics refuses ride types and art-less stalls on every
// machine, this one included while it has RCT2 data.
TEST_F(ZooRideGateSync, OpenArtOnlyParkRefusesOnEveryMachine)
{
    buildZooPark(false);
    researchAll();
    GetZooState(gameState()).features.openArtOnly = true;
    const auto rct2Machine = decide();
    GateDecisions openMachine;
    {
        ScopedOpenMode openMode;
        openMachine = decide();
    }
    EXPECT_TRUE(rct2Machine == openMachine);
    EXPECT_EQ(rct2Machine.creates.front(), GameActions::Status::disallowed) << "monorail";
    EXPECT_EQ(rct2Machine.creates[2], GameActions::Status::disallowed) << "burger bar (RCT2 art)";
}

// The flag is captured from the machine that starts the scenario, and only then.
TEST_F(ZooRideGateSync, ScenarioStartCapturesTheMachinesArt)
{
    buildZooPark(false);
    for (const bool lacksArt : { true, false })
    {
        ZooModule module(
            [](ObjectEntryIndex) -> const AnimalObject* { return nullptr; }, {}, [lacksArt] { return lacksArt; });
        module.onScenarioReset(gameState());
        EXPECT_EQ(GetZooState(gameState()).features.openArtOnly, lacksArt);
        module.onPostLoad(gameState());
        EXPECT_EQ(GetZooState(gameState()).features.openArtOnly, lacksArt) << "a load does not recapture";
    }
}

// D-3471: in RCT2 mode the zoo's own carousel and monorail objects would sit beside RCT2's mgr1 and mono1.
TEST_F(ZooRideSet, ZooCarouselAndMonorailAreSupersededByRct2Rides)
{
    EXPECT_TRUE(IsSupersededByRct2Ride("zoo.ride.carousel"));
    EXPECT_TRUE(IsSupersededByRct2Ride("zoo.ride.monorail"));
    for (const auto* id : { "rct2.ride.mgr1", "rct2.ride.mono1", "zoo.ride.aquarium", "zoo.ride.food_stall", "" })
        EXPECT_FALSE(IsSupersededByRct2Ride(id)) << id;
}
