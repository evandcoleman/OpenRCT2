/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M8 ride gates (PLAN 3, D-1801..D-1806): what a zoo park with rides off hides, and that nothing is
// hidden outside a zoo park.

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/management/Award.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectLimits.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/ZooPark.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <optional>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooRideGate : public ZooTestFixture
{
protected:
    // EverythingPark: an upstream park with every ride type and no species (run from build/).
    bool loadEverythingPark()
    {
        return context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park"));
    }

    // Turns the loaded park into a zoo park, as a player selecting a species would, with rides on or off.
    void makeZooPark(bool ridesEnabled)
    {
        auto result = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                          .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                          .ridesEnabled(ridesEnabled)
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    bool saveAndReload()
    {
        MemoryStream ms;
        ParkFileExporter().Export(gameState(), ms, kParkFileNetCompressionLevel);
        ms.SetPosition(0);
        return context->LoadParkFromStream(&ms, "");
    }

    // The first loaded ride object whose ride type is (or is not) a shop or facility.
    struct RideChoice
    {
        ride_type_t type{ kRideTypeNull };
        ObjectEntryIndex entry{ kObjectEntryIndexNull };
    };

    static std::optional<RideChoice> findRide(bool shop)
    {
        for (ObjectEntryIndex i = 0; i < kMaxRideObjects; i++)
        {
            const auto* entry = GetRideEntryByIndex(i);
            if (entry == nullptr)
                continue;
            const auto type = entry->GetFirstNonNullRideType();
            if (type < RIDE_TYPE_COUNT && GetRideTypeDescriptor(type).flags.has(RtdFlag::isShopOrFacility) == shop)
                return RideChoice{ type, i };
        }
        return std::nullopt;
    }

    GameActions::Status queryCreate(const RideChoice& ride)
    {
        auto action = GameActions::RideCreateAction(ride.type, ride.entry, 0, 0, 0, RideInspection::every30Minutes);
        return GameActions::Query(&action, gameState()).error;
    }

    // The first research item, invented or not, in `category`.
    std::optional<ResearchItem> findResearchItem(ResearchCategory category)
    {
        auto& gs = gameState();
        for (const auto* list : { &gs.researchItemsInvented, &gs.researchItemsUninvented })
        {
            for (const auto& item : *list)
            {
                if (item.type == Research::EntryType::ride && item.category == category)
                    return item;
            }
        }
        return std::nullopt;
    }
};

namespace
{
    bool Contains(const std::vector<ResearchItem>& list, const ResearchItem& item)
    {
        return std::find(list.begin(), list.end(), item) != list.end();
    }

    std::vector<uint32_t> RawValues(const std::vector<ResearchItem>& list)
    {
        std::vector<uint32_t> out;
        for (const auto& item : list)
            out.push_back(item.rawValue);
        return out;
    }
} // namespace

TEST_F(ZooRideGate, HiddenOnlyInZooParkWithRidesOff)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    EXPECT_FALSE(IsZooPark());
    EXPECT_FALSE(Sim::RidesHidden(gameState()));

    makeZooPark(false);
    EXPECT_TRUE(IsZooPark());
    EXPECT_TRUE(Sim::RidesHidden(gameState()));

    makeZooPark(true);
    EXPECT_TRUE(IsZooPark());
    EXPECT_FALSE(Sim::RidesHidden(gameState()));
}

TEST_F(ZooRideGate, RideAwardListIsTheRideAwards)
{
    const std::vector<AwardType> rideAwards = {
        AwardType::bestRollerCoasters,      AwardType::bestValue,         AwardType::worstValue,
        AwardType::bestWaterRides,          AwardType::bestCustomDesignedRides, AwardType::mostDazzlingRideColours,
        AwardType::mostDisappointing,       AwardType::bestGentleRides,
    };
    for (auto type = 0; type < 32; type++)
    {
        const auto award = static_cast<AwardType>(type);
        const bool expected = std::find(rideAwards.begin(), rideAwards.end(), award) != rideAwards.end();
        EXPECT_EQ(Sim::IsRideAward(award), expected) << "award " << type;
    }
}

// D-1804: a ride award is excluded after upstream's draw, so each month draws exactly as with rides on. (Later
// months may still differ from a rides-on run, because a granted award changes which slots and types are free.)
TEST_F(ZooRideGate, RideAwardsNotGrantedWhenHidden)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    makeZooPark(false);
    seed();
    auto& gs = gameState();
    auto& features = GetZooState(gs).features;
    gs.park.flags.set(ParkFlag::parkOpen);
    constexpr int32_t kMonths = 24;
    bool anyRideAwardShown = false;
    for (int32_t month = 0; month < kMonths; month++)
    {
        gs.date.monthsElapsed++;
        const auto awardsBefore = gs.park.currentAwards;
        const auto rngBefore = ScenarioRandState();

        features.ridesEnabled = true;
        AwardUpdateAll();
        const auto rngShown = ScenarioRandState();
        for (const auto& award : gs.park.currentAwards)
            anyRideAwardShown |= Sim::IsRideAward(award.type);

        gs.park.currentAwards = awardsBefore;
        ScenarioRandSeed(rngBefore.s0, rngBefore.s1);
        features.ridesEnabled = false;
        AwardUpdateAll();
        EXPECT_EQ(ScenarioRandState().s0, rngShown.s0) << "month " << month;
        EXPECT_EQ(ScenarioRandState().s1, rngShown.s1) << "month " << month;
        for (const auto& award : gs.park.currentAwards)
            EXPECT_FALSE(Sim::IsRideAward(award.type)) << "month " << month << ": award " << EnumValue(award.type);
    }
    EXPECT_TRUE(anyRideAwardShown) << "the fixture should earn a ride award with rides on, or the test proves little";
}

// D-1805: research skips ride categories without removing them; shops and species are still invented.
TEST_F(ZooRideGate, ResearchSkipsRideCategories)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    makeZooPark(false);
    // A load adds ride objects missing from research (upstream ResearchFix); start from a park that has had one.
    ASSERT_TRUE(saveAndReload());
    auto& gs = gameState();
    const auto coaster = findResearchItem(ResearchCategory::rollercoaster);
    const auto stall = findResearchItem(ResearchCategory::shop);
    ASSERT_TRUE(coaster.has_value() && stall.has_value());
    const auto species = AnimalResearchItem(
        context->GetObjectManager().GetLoadedObjectEntryIndex(ScriptedParkBuilder::kDefaultSpecies));
    for (const auto& item : { *coaster, *stall, species })
    {
        std::erase(gs.researchItemsInvented, item);
        std::erase(gs.researchItemsUninvented, item);
    }
    // Upstream would research the coaster first: it leads the list and every category has priority. The park's own
    // uninvented items follow.
    gs.researchItemsUninvented.insert(gs.researchItemsUninvented.begin(), { *coaster, *stall, species });
    gs.researchPriorities = 0xFF;
    gs.researchFundingLevel = RESEARCH_FUNDING_MAXIMUM;
    gs.researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
    gs.researchProgress = 0;
    seed();
    constexpr int32_t kMaxSteps = 20000;
    for (int32_t i = 1; i <= kMaxSteps && gs.researchProgressStage != RESEARCH_STAGE_FINISHED_ALL; i++)
    {
        gs.currentTicks = static_cast<uint32_t>(i) * 32;
        ResearchUpdate();
    }

    EXPECT_EQ(gs.researchProgressStage, RESEARCH_STAGE_FINISHED_ALL);
    EXPECT_TRUE(Contains(gs.researchItemsInvented, *stall));
    EXPECT_TRUE(Contains(gs.researchItemsInvented, species));
    EXPECT_FALSE(Contains(gs.researchItemsInvented, *coaster));
    EXPECT_TRUE(Contains(gs.researchItemsUninvented, *coaster)) << "skipped, not removed";
    for (const auto& item : gs.researchItemsUninvented)
        EXPECT_TRUE(Sim::IsRideResearchCategory(item.category)) << "only ride items are left";

    const auto invented = RawValues(gs.researchItemsInvented);
    const auto uninvented = RawValues(gs.researchItemsUninvented);
    ASSERT_TRUE(saveAndReload());
    EXPECT_EQ(RawValues(gameState().researchItemsInvented), invented);
    EXPECT_EQ(RawValues(gameState().researchItemsUninvented), uninvented);
    EXPECT_TRUE(Sim::RidesHidden(gameState()));
}

// D-1806: in a zoo park with rides off a script or shortcut can still build a stall, never a coaster.
TEST_F(ZooRideGate, RideCreateRefusesCoasterAllowsStall)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    const auto coaster = findRide(false);
    const auto stall = findRide(true);
    ASSERT_TRUE(coaster.has_value() && stall.has_value());

    makeZooPark(false);
    EXPECT_EQ(queryCreate(*coaster), GameActions::Status::disallowed);
    EXPECT_EQ(queryCreate(*stall), GameActions::Status::ok);

    makeZooPark(true);
    EXPECT_EQ(queryCreate(*coaster), GameActions::Status::ok);
    EXPECT_EQ(queryCreate(*stall), GameActions::Status::ok);
}
