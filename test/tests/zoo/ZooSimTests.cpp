/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/command_line/CommandLine.hpp>
#include <openrct2/core/Json.hpp>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <map>
#include <openrct2/entity/EntityList.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/enclosure/EnclosureDetector.h>
#include <optional>
#include <set>
#include <sstream>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kCapybaraScenario = "scripted:m1-capybara";
    constexpr std::string_view kControlScenario = "scripted:m1-control";
    constexpr uint32_t kDeterminismDays = 10;
    constexpr uint32_t kAcceptanceDays = 30;
    // The M1-M4 acceptance runs measure feeding, welfare and escapes; M11's illness and injury (deaths, welfare dips)
    // would confound them, so they run without the care pass (D-2119). The golden keeps it.
    const std::vector<std::pair<std::string, std::string>> kWithoutCare{ { "care", "0" } };
    // PLAN 4.4: animals must lift mean guest happiness by at least this much at day 30.
    constexpr double kMinHappinessGain = 8.0;
    // A day is 528-546 ticks, so needs update at least this many times a day (every 128 ticks).
    constexpr uint32_t kMinNeedsUpdatesPerDay = 528 / 128;

    // M4 acceptance (PLAN 6 M4, D-1008). Below this welfare an animal is doing badly.
    constexpr uint8_t kPoorWelfare = 100;
    // Without water, the capybara's water need (2 per update) must have dragged welfare below
    // kPoorWelfare by this day; with the trough it never does.
    constexpr uint32_t kNoWaterDeadlineDay = 30;
    // At day 30, a log keeps enrichment up; without it the pen's mean welfare is at least this much lower.
    constexpr double kMinEnrichmentWelfareGain = 50.0;
    // At day 30, three capybaras in a 2x2 pen (4 tiles for 12 wanted) are this much worse off.
    constexpr double kMinCrowdingWelfareLoss = 30.0;
    constexpr double kMaxCrowdedSpace = 100.0;
    constexpr std::string_view kNoWaterScenario = "scripted:m4-no-water";
    constexpr std::string_view kNoEnrichmentScenario = "scripted:m4-no-enrichment";
    constexpr std::string_view kSmallPenScenario = "scripted:m4-small-pen";
    constexpr std::string_view kEscapeScenario = "scripted:m4-escape";
    constexpr size_t kSpaceNeed = 2; // AnimalNeed::space in avgAnimalNeeds
    // Rations per animal per keeper delivery (ZookeeperBehaviour kRationsPerAnimal).
    constexpr int64_t kRationsPerAnimal = 2;

    double MeanWelfare(const ZooSimResult& result)
    {
        return result.daily.empty() ? 0.0 : result.daily.back().avgAnimalWelfare.value_or(0.0);
    }

    std::string GoldenPath()
    {
        return std::string(ZOO_TEST_DATA_DIR) + "/golden/m1-capybara-30d-seed1.json";
    }

    // The 30-day seed-1 m1-capybara run several tests inspect; it is pure data, so it is run once.
    struct AcceptanceRun
    {
        ZooSimResult result;
        uint32_t ticksWithUnhousedViolations{};
    };

    // ---- Golden envelope (PLAN 4.4 item 3) ---------------------------------------------------

    class GoldenComparison
    {
    public:
        std::vector<std::string> failures;

        void exact(const std::string& field, const json_t& actual, const json_t& golden)
        {
            if (actual != golden)
                fail(field, actual, golden, "exact");
        }

        void within(const std::string& field, const json_t& actual, const json_t& golden, double tolerance)
        {
            const auto a = actual.get<double>();
            const auto g = golden.get<double>();
            if (std::abs(a - g) > tolerance)
            {
                std::ostringstream rule;
                rule << "+/-" << tolerance;
                fail(field, actual, golden, rule.str());
            }
        }

        void withinPercent(const std::string& field, const json_t& actual, const json_t& golden, double percent, double min = 0)
        {
            within(field, actual, golden, std::max(std::abs(golden.get<double>()) * percent / 100.0, min));
        }

    private:
        void fail(const std::string& field, const json_t& actual, const json_t& golden, const std::string& rule)
        {
            failures.push_back(field + ": got " + actual.dump() + ", golden " + golden.dump() + " (" + rule + ")");
        }
    };

    std::vector<std::string> CompareWithGolden(const json_t& actual, const json_t& golden)
    {
        GoldenComparison c;
        const auto& a = actual.at("final");
        const auto& g = golden.at("final");
        c.exact("schemaVersion", actual.at("schemaVersion"), golden.at("schemaVersion"));
        c.exact("final.date", a.at("date"), g.at("date"));
        c.withinPercent("final.guestsInPark", a.at("guestsInPark"), g.at("guestsInPark"), 5, 2);
        c.within("final.avgHappiness", a.at("avgHappiness"), g.at("avgHappiness"), 4.0);
        c.withinPercent("final.cash", a.at("cash"), g.at("cash"), 2);
        c.within("final.parkRating", a.at("parkRating"), g.at("parkRating"), 25);

        const auto& aAnimals = a.at("animals");
        const auto& gAnimals = g.at("animals");
        c.exact("final.animals.size", aAnimals.size(), gAnimals.size());
        for (size_t i = 0; i < std::min(aAnimals.size(), gAnimals.size()); i++)
        {
            const auto prefix = "final.animals[" + std::to_string(i) + "].";
            for (const auto* key : { "id", "species", "enclosure" })
                c.exact(prefix + key, aAnimals[i].at(key), gAnimals[i].at(key));
            c.within(prefix + "welfare", aAnimals[i].at("welfare"), gAnimals[i].at("welfare"), 16);
            for (const auto* need : { "food", "water", "space", "enrichment", "health" })
                c.within(prefix + "needs." + need, aAnimals[i].at("needs").at(need), gAnimals[i].at("needs").at(need), 24);
        }

        const auto& aPens = a.at("enclosures");
        const auto& gPens = g.at("enclosures");
        c.exact("final.enclosures.size", aPens.size(), gPens.size());
        for (size_t i = 0; i < std::min(aPens.size(), gPens.size()); i++)
        {
            const auto prefix = "final.enclosures[" + std::to_string(i) + "].";
            for (const auto* key : { "id", "tiles", "animals", "waterTiles", "troughs", "enrichmentItems" })
                c.exact(prefix + key, aPens[i].at(key), gPens[i].at(key));
            c.withinPercent(prefix + "views", aPens[i].at("views"), gPens[i].at("views"), 10);
            c.within(prefix + "foodStock", aPens[i].at("foodStock"), gPens[i].at("foodStock"), 2);
        }

        c.withinPercent("final.animalFeedCost", a.at("animalFeedCost"), g.at("animalFeedCost"), 50, 120);
        c.exact("final.guestsScared", a.at("guestsScared"), g.at("guestsScared"));

        const auto& aStaff = a.at("staff");
        const auto& gStaff = g.at("staff");
        c.exact("final.staff.size", aStaff.size(), gStaff.size());
        for (size_t i = 0; i < std::min(aStaff.size(), gStaff.size()); i++)
        {
            const auto prefix = "final.staff[" + std::to_string(i) + "].";
            for (const auto* key : { "id", "type" })
                c.exact(prefix + key, aStaff[i].at(key), gStaff[i].at(key));
        }
        return c.failures;
    }
} // namespace

class ZooSim : public ZooTestFixture
{
protected:
    ZooSimResult run(
        std::string_view source, uint32_t days, uint64_t seed = 1,
        std::vector<std::pair<std::string, std::string>> overrides = {})
    {
        ZooSimConfig config;
        config.source = source;
        config.days = days;
        config.seed = seed;
        config.overrides = std::move(overrides);
        auto result = RunZooSim(*context, config);
        EXPECT_TRUE(result.success) << result.error;
        return result;
    }

    const AcceptanceRun& acceptanceRun()
    {
        static std::optional<AcceptanceRun> cached;
        if (!cached)
        {
            AcceptanceRun accepted;
            ZooSimConfig config;
            config.source = kCapybaraScenario;
            config.days = kAcceptanceDays;
            config.seed = 1;
            config.overrides = kWithoutCare;
            config.traceSink = [&accepted](GameState_t& gameState) {
                if (CheckAnimalsHoused(gameState).has_value())
                    accepted.ticksWithUnhousedViolations++;
            };
            accepted.result = RunZooSim(*context, config);
            cached = std::move(accepted);
        }
        EXPECT_TRUE(cached->result.success) << cached->result.error;
        return *cached;
    }

    const AnimalObject* capybara()
    {
        auto& objects = context->GetObjectManager();
        objects.LoadObject(kCapybaraObjectId);
        const auto index = objects.GetLoadedObjectEntryIndex(kCapybaraObjectId);
        const auto* species = objects.GetLoadedObject<AnimalObject>(index);
        EXPECT_NE(species, nullptr);
        return species;
    }

    uint8_t capybaraFoodDecay()
    {
        const auto* species = capybara();
        return species == nullptr ? 1 : species->getSpecies().foodDecayPer128Ticks;
    }
};

TEST_F(ZooSim, Deterministic)
{
    const auto first = ZooSimStatsToString(run(kCapybaraScenario, kDeterminismDays, 1));
    const auto second = ZooSimStatsToString(run(kCapybaraScenario, kDeterminismDays, 1));
    const auto otherSeed = ZooSimStatsToString(run(kCapybaraScenario, kDeterminismDays, 2));

    EXPECT_EQ(first, second);
    EXPECT_NE(first, otherSeed);
}

TEST_F(ZooSim, AnimalsRaiseHappinessVsControl)
{
    const auto zoo = acceptanceRun().result.final.avgHappiness;
    const auto controlRun = run(kControlScenario, kAcceptanceDays, 1);
    // With no guests the control's mean is 0 and the comparison would pass vacuously (D-802).
    ASSERT_GT(controlRun.final.guestsInPark, 0u);
    const auto control = controlRun.final.avgHappiness;
    RecordProperty("zooHappiness", std::to_string(zoo));
    RecordProperty("controlHappiness", std::to_string(control));

    EXPECT_GE(zoo - control, kMinHappinessGain) << "zoo " << zoo << " vs control " << control;
}

TEST_F(ZooSim, KeeperPreventsStarvation)
{
    const auto& result = acceptanceRun().result;
    ASSERT_EQ(result.daily.size(), kAcceptanceDays);
    for (const auto& day : result.daily)
    {
        ASSERT_TRUE(day.minAnimalFullness.has_value()) << "day " << day.day;
        EXPECT_GT(*day.minAnimalFullness, 0) << "day " << day.day;
    }
}

TEST_F(ZooSim, AnimalsStayHousedAndAreViewed)
{
    const auto& accepted = acceptanceRun();
    ASSERT_EQ(accepted.result.final.enclosures.size(), 1u);
    EXPECT_GT(accepted.result.final.enclosures[0].views, 0u);
    EXPECT_EQ(accepted.ticksWithUnhousedViolations, 0u);
}

TEST_F(ZooSim, NoKeeperStarves)
{
    // Fullness 255 drops by at least `decay` every 128 ticks, so it must hit 0 by this day.
    const auto decayPerDay = capybaraFoodDecay() * kMinNeedsUpdatesPerDay;
    const auto deadline = (255 + decayPerDay - 1) / decayPerDay + 1;
    const auto result = run(kCapybaraScenario, deadline, 1, { { "keepers", "0" } });

    ASSERT_TRUE(result.final.staff.empty());
    const auto starved = std::find_if(result.daily.begin(), result.daily.end(), [](const ZooSimDaySample& day) {
        return day.minAnimalFullness == 0;
    });
    EXPECT_NE(starved, result.daily.end()) << "no animal starved within " << deadline << " days";
}

TEST_F(ZooSim, HungryAnimalsEatWhatTheKeeperDelivers)
{
    // The 30-day run never gets hungry (fullness starts at 255). By day 45 every capybara has
    // crossed the hunger threshold, so the food loop must have closed at least once.
    // Young may be born by then (M9); the check follows the three founders, which were there from the first tick.
    constexpr uint32_t kDays = 45;
    std::set<uint16_t> founders;
    ZooSimConfig config;
    config.source = kCapybaraScenario;
    config.days = kDays;
    config.seed = 1;
    config.overrides = kWithoutCare;
    config.traceSink = [&](GameState_t&) {
        if (!founders.empty())
            return;
        for (const auto* animal : EntityList<Animal>())
            founders.insert(animal->id.ToUnderlying());
    };
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;

    // Uneaten, fullness would be at most 255 - decay * kMinNeedsUpdatesPerDay * kDays.
    const auto unfedCeiling = 255 - static_cast<int32_t>(capybaraFoodDecay() * kMinNeedsUpdatesPerDay * kDays);
    ASSERT_EQ(founders.size(), 3u);
    size_t foundersSeen = 0;
    for (const auto& animal : result.final.animals)
    {
        if (!founders.contains(animal.id))
            continue;
        foundersSeen++;
        EXPECT_GT(animal.fullness, unfedCeiling) << "animal " << animal.id << " never ate";
    }
    EXPECT_EQ(foundersSeen, founders.size());
    ASSERT_EQ(result.final.staff.size(), 1u);
    EXPECT_GE(result.final.staff[0].feedsCompleted.value_or(0), 1u) << "the pen starts empty; food comes from the keeper";
}

TEST_F(ZooSim, AnimalMotionIsContinuousThroughAMeal)
{
    // Per-tick trace of every animal, through roaming, the walk to the feed point and eating
    // (the first meal is around day 38, later at the M17 walk gait). ZooAnimal.NoTeleport only covers a roaming animal.
    constexpr uint32_t kDays = 60;
    const auto* species = capybara();
    ASSERT_NE(species, nullptr);
    const int32_t walkSpeed = std::max<int32_t>(1, species->getSpecies().gaits.maxStepPerTick());

    struct Previous
    {
        CoordsXYZ position;
        AnimalState state;
    };
    std::map<EntityId, Previous> previous;
    std::set<AnimalState> statesSeen;
    std::vector<std::string> violations;
    uint64_t tick = 0;
    ZooSimConfig config;
    config.source = kCapybaraScenario;
    config.days = kDays;
    config.seed = 1;
    config.overrides = kWithoutCare;
    config.traceSink = [&](GameState_t& gameState) {
        tick++;
        auto report = [&](const Animal& animal, const std::string& what) {
            if (violations.size() < 10)
                violations.push_back("tick " + std::to_string(tick) + " animal " + std::to_string(animal.id.ToUnderlying()) + ": " + what);
        };
        if (auto unhoused = CheckAnimalsHoused(gameState))
            violations.push_back("tick " + std::to_string(tick) + ": " + *unhoused);
        std::set<EntityId> present;
        for (const auto* animal : EntityList<Animal>())
        {
            present.insert(animal->id);
            statesSeen.insert(animal->state);
            const auto position = animal->getLocation();
            if (animal->x == kLocationNull)
                report(*animal, "invisible");
            if (const auto it = previous.find(animal->id); it != previous.end())
            {
                const auto& before = it->second.position;
                const auto step = std::abs(position.x - before.x) + std::abs(position.y - before.y);
                if (step > walkSpeed)
                    report(*animal, "moved " + std::to_string(step) + " units in one tick");
                if (position.z != before.z)
                    report(*animal, "changed height on flat ground");
            }
            previous[animal->id] = { position, animal->state };
        }
        // Births may add animals (M9; BreedingTests trace a newborn's first tick), but none may vanish: lifespans
        // are far beyond this run.
        if (present.size() < 3)
            violations.push_back("tick " + std::to_string(tick) + ": " + std::to_string(present.size()) + " animals");
        for (const auto& [id, before] : previous)
        {
            if (!present.contains(id) && violations.size() < 10)
                violations.push_back("tick " + std::to_string(tick) + " animal " + std::to_string(id.ToUnderlying()) + ": vanished");
        }
    };
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;

    std::string report;
    for (const auto& violation : violations)
        report += "  " + violation + "\n";
    EXPECT_TRUE(violations.empty()) << report;
    // Not vacuous: the trace covers the feeding transitions too.
    EXPECT_TRUE(statesSeen.contains(AnimalState::roaming));
    EXPECT_TRUE(statesSeen.contains(AnimalState::goingToFood));
    EXPECT_TRUE(statesSeen.contains(AnimalState::eating));
    EXPECT_TRUE(statesSeen.contains(AnimalState::goingToWater));
    EXPECT_TRUE(statesSeen.contains(AnimalState::drinking));
}

// ---- M4 needs & welfare (PLAN 6 M4) ---------------------------------------------------------

TEST_F(ZooSim, RemovingWaterDropsWelfareBelowThreshold)
{
    const auto dry = run(kNoWaterScenario, kNoWaterDeadlineDay, 1, kWithoutCare);
    ASSERT_EQ(dry.final.enclosures.size(), 1u);
    EXPECT_EQ(dry.final.enclosures[0].troughs, 0);
    const auto poor = std::find_if(dry.daily.begin(), dry.daily.end(), [](const ZooSimDaySample& day) {
        return day.minAnimalWelfare.value_or(255) < kPoorWelfare;
    });
    ASSERT_NE(poor, dry.daily.end()) << "welfare never fell below " << int{ kPoorWelfare } << " without water";
    RecordProperty("noWaterPoorWelfareDay", std::to_string(poor->day));

    // The same pen with its trough stays well.
    for (const auto& day : acceptanceRun().result.daily)
        EXPECT_GE(day.minAnimalWelfare.value_or(0), kPoorWelfare) << "day " << day.day;
}

TEST_F(ZooSim, EnrichmentRaisesWelfare)
{
    const auto withLog = MeanWelfare(acceptanceRun().result);
    const auto withoutLog = MeanWelfare(run(kNoEnrichmentScenario, kAcceptanceDays, 1, kWithoutCare));
    RecordProperty("welfareWithLog", std::to_string(withLog));
    RecordProperty("welfareWithoutLog", std::to_string(withoutLog));
    EXPECT_GE(withLog - withoutLog, kMinEnrichmentWelfareGain) << withLog << " vs " << withoutLog;
}

TEST_F(ZooSim, TooSmallEnclosureLowersWelfare)
{
    const auto& roomy = acceptanceRun().result;
    const auto crowded = run(kSmallPenScenario, kAcceptanceDays, 1, kWithoutCare);
    ASSERT_EQ(crowded.final.enclosures.size(), 1u);
    ASSERT_FALSE(roomy.daily.empty());
    EXPECT_EQ(crowded.final.enclosures[0].tiles, 4u);
    ASSERT_EQ(crowded.daily.back().avgAnimalNeeds.size(), kAnimalNeedCount);
    EXPECT_LE(crowded.daily.back().avgAnimalNeeds[kSpaceNeed], kMaxCrowdedSpace);
    EXPECT_EQ(roomy.daily.back().avgAnimalNeeds[kSpaceNeed], 255.0);
    RecordProperty("welfareRoomy", std::to_string(MeanWelfare(roomy)));
    RecordProperty("welfareCrowded", std::to_string(MeanWelfare(crowded)));
    EXPECT_GE(MeanWelfare(roomy) - MeanWelfare(crowded), kMinCrowdingWelfareLoss);
}

TEST_F(ZooSim, FeedCostShowsInFinances)
{
    const auto& result = acceptanceRun().result;
    ASSERT_EQ(result.final.staff.size(), 1u);
    const int64_t feeds = result.final.staff[0].feedsCompleted.value_or(0);
    ASSERT_GE(feeds, 1);
    const auto* species = capybara();
    ASSERT_NE(species, nullptr);
    const auto perFeed = static_cast<int64_t>(result.final.animals.size()) * kRationsPerAnimal
        * species->getSpecies().feedCostPerRation;
    EXPECT_GT(perFeed, 0);
    EXPECT_EQ(result.final.animalFeedCost, feeds * perFeed);

    const auto noKeeper = run(kCapybaraScenario, kDeterminismDays, 1, { { "keepers", "0" } });
    EXPECT_EQ(noKeeper.final.animalFeedCost, 0);
}

TEST_F(ZooSim, EscapedAnimalsFrightenGuests)
{
    const auto result = run(kEscapeScenario, kAcceptanceDays, 1, kWithoutCare);
    ASSERT_EQ(result.final.animals.size(), 3u);
    for (const auto& animal : result.final.animals)
        EXPECT_FALSE(animal.enclosure.has_value()) << "animal " << animal.id;
    ASSERT_FALSE(result.daily.empty());
    EXPECT_EQ(result.daily.back().unhousedAnimals, 3u);
    EXPECT_GT(result.final.guestsScared, 0u);
    RecordProperty("guestsScared", std::to_string(result.final.guestsScared));
    RecordProperty("escapeHappiness", std::to_string(result.final.avgHappiness));
}

TEST_F(ZooSim, EscapedAnimalsMoveWithoutTeleporting)
{
    const auto* species = capybara();
    ASSERT_NE(species, nullptr);
    const int32_t walkSpeed = std::max<int32_t>(1, species->getSpecies().gaits.maxStepPerTick());
    std::map<EntityId, CoordsXYZ> previous;
    std::set<TileCoordsXY, TileOrder> tilesVisited;
    std::vector<std::string> violations;
    ZooSimConfig config;
    config.source = kEscapeScenario;
    config.days = 5;
    config.seed = 1;
    config.traceSink = [&](GameState_t&) {
        for (const auto* animal : EntityList<Animal>())
        {
            const auto position = animal->getLocation();
            tilesVisited.insert(TileCoordsXY{ CoordsXY{ position } });
            if (const auto it = previous.find(animal->id); it != previous.end())
            {
                const auto step = std::abs(position.x - it->second.x) + std::abs(position.y - it->second.y);
                if (step > walkSpeed && violations.size() < 10)
                    violations.push_back("animal " + std::to_string(animal->id.ToUnderlying()) + " moved " + std::to_string(step));
            }
            previous[animal->id] = position;
        }
    };
    const auto result = RunZooSim(*context, config);
    ASSERT_TRUE(result.success) << result.error;
    EXPECT_TRUE(violations.empty()) << (violations.empty() ? "" : violations.front());
    // Not vacuous: they wandered beyond the 5x5 pen (11..15, 14..18).
    const bool leftPen = std::any_of(tilesVisited.begin(), tilesVisited.end(), [](const TileCoordsXY& t) {
        return t.x < 11 || t.x > 15 || t.y < 14 || t.y > 18;
    });
    EXPECT_TRUE(leftPen);
}

TEST_F(ZooSim, MatchesGoldenWithinTolerance)
{
    // The golden is the CLI run as documented, care pass included (unlike the acceptance run, D-2119).
    const auto actual = ZooSimStatsToJson(run(kCapybaraScenario, kAcceptanceDays, 1));
    const auto golden = Json::ReadFromFile(GoldenPath());

    const auto failures = CompareWithGolden(actual, golden);
    std::string report;
    for (const auto& failure : failures)
        report += "  " + failure + "\n";
    EXPECT_TRUE(failures.empty()) << "outside the golden envelope (regenerate with `openrct2-cli zoo-sim "
                                  << kCapybaraScenario << " --days 30 --seed 1 --out " << GoldenPath()
                                  << "` and give a reason in the commit):\n"
                                  << report;
}

TEST(ZooSimCli, WritesStatsJson)
{
    const auto out = (std::filesystem::path(testing::TempDir()) / "zoo-sim-smoke.json").string();
    std::filesystem::remove(out);
    const char* argv[] = { "openrct2", "zoo-sim", kCapybaraScenario.data(), "--days", "1", "--seed", "3", "--out", out.c_str() };

    ASSERT_EQ(CommandLineRun(argv, std::size(argv)), CommandLine::ExitCode::ok);

    const auto stats = Json::ReadFromFile(out);
    EXPECT_EQ(stats.at("schemaVersion"), 1);
    EXPECT_EQ(stats.at("meta").at("park"), kCapybaraScenario);
    EXPECT_EQ(stats.at("meta").at("seed"), 3);
    EXPECT_EQ(stats.at("daily").size(), 1u);
    EXPECT_EQ(stats.at("final").at("animals").size(), 3u);
}

TEST(ZooSimCli, RejectsUnknownScenario)
{
    const char* argv[] = { "openrct2", "zoo-sim", "scripted:no-such-park", "--days", "1" };
    EXPECT_EQ(CommandLineRun(argv, std::size(argv)), CommandLine::ExitCode::fail);
}
