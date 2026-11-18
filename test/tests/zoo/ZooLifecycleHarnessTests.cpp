/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M9 acceptance (PLAN 6 M9, plan invariants L1-L6): the m9 harness scenarios run for three game years (735 days)
// with the park closed, on seeds 1-3, traced every tick. Each run is pure data, so it runs once and is shared.

#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <map>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/zoo/ZooModule.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <openrct2/zoo/lifecycle/Lifecycle.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr uint32_t kOneYear = 245; // March to October
    constexpr uint32_t kThreeYears = 3 * kOneYear;
    constexpr std::array<uint64_t, 3> kSeeds{ 1, 2, 3 };
    // D-1911: each three-year closed-park run fits the harness's per-run budget (M7's kMaxRunSeconds), measured
    // in CPU time: the run is single-threaded, and a loaded host stretches wall-clock time several-fold.
    constexpr double kMaxRunSeconds = 5.0;
    // L2: the savanna runs inject a small park cap so the cap binds before the meerkats' pen is full.
    constexpr PopulationLimits kSavannaLimits{ 12, kMinFreeEntitiesForAnimal };
    constexpr size_t kMaxReported = 5;
    constexpr uint32_t kCapybaraPenCapacity = 9; // the m9 6x6 pen at 4 tiles per capybara
    constexpr uint32_t kCapybaraMinWelfare = 160; // zoo.animal.capybara lifecycle.minBreedingWelfare
    constexpr uint32_t kNoWaterDeadlineDay = 30;  // ZooSim.NoWater's deadline for welfare to fall

    constexpr std::string_view kBreeding = "m9-breeding";
    constexpr std::string_view kCrowded = "m9-crowded";
    constexpr std::string_view kNoMale = "m9-no-male";
    constexpr std::string_view kSavanna = "m9-savanna";
    constexpr std::string_view kNoWater = "m4-no-water";

    using Overrides = std::vector<std::pair<std::string, std::string>>;

    // What the per-tick trace saw over a run.
    struct LifeFacts
    {
        std::vector<std::string> violations; // the first kMaxReported
        uint32_t violationCount{};
        uint32_t newborns{};
        uint32_t newbornsGrown{}; // newborns later seen as adults
        uint32_t stageChanges{};
        uint32_t conceptions{};
        uint32_t deaths{};
        std::map<std::string, uint32_t> birthsBySpecies;
        std::map<std::string, uint32_t> deathsBySpecies;
        std::optional<uint32_t> firstBirthDay;
        std::optional<uint32_t> firstDeathDay;
        std::optional<uint32_t> lastConceptionDay;
        uint32_t maxAnimals{};
    };

    struct SpeciesFacts
    {
        std::string name;
        int32_t walkSpeed{ 1 };
        uint8_t spacePerAnimal{};
        uint8_t minBreedingWelfare{};
    };

    /**
     * Checks L2, L4, L5 and L6 on every tick: animals move at most their walk speed, never vanish without dying
     * of old age, never turn invisible; a newborn appears where its pregnant mother stands; a birth never takes a
     * pen past max(its headcount before, the newborn species' capacity); no female conceives below her species'
     * welfare minimum (the daily pass runs after the tick's welfare update, so the traced welfare is the one it
     * read); the park cap and entity reserve hold.
     */
    class LifeTracer
    {
    public:
        explicit LifeTracer(PopulationLimits limits)
            : _limits(limits)
        {
        }

        void operator()(GameState_t& gameState)
        {
            const auto dayKey = std::pair{ gameState.date.GetMonthsElapsed(), gameState.date.GetDay() };
            if (_lastDayKey && *_lastDayKey != dayKey)
                _day++;
            _lastDayKey = dayKey;

            auto now = capture();
            if (_seenFirstTick)
                compare(gameState, now);
            else
                _seenFirstTick = true; // the founders
            _facts.maxAnimals = std::max(_facts.maxAnimals, static_cast<uint32_t>(now.size()));
            if (now.size() > _limits.maxAnimals)
                report("park holds " + std::to_string(now.size()) + " animals, over the cap");
            if (gameState.entities.getNumFreeEntities() < _limits.minFreeEntities)
                report("free entities fell under the reserve");
            _previous = std::move(now);
        }

        [[nodiscard]] const LifeFacts& facts() const
        {
            return _facts;
        }

    private:
        struct Seen
        {
            uint16_t id{};
            ObjectEntryIndex species{};
            AnimalSex sex{};
            uint16_t age{};
            uint16_t lifespan{};
            uint8_t litter{};
            uint8_t welfare{};
            LifeStage stage{};
            EnclosureId pen{ EnclosureId::GetNull() };
            CoordsXYZ position;
            bool isNewborn{};
        };

        const SpeciesFacts& species(ObjectEntryIndex index)
        {
            auto it = _species.find(index);
            if (it == _species.end())
            {
                SpeciesFacts facts;
                if (const auto* object = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index))
                {
                    facts.name = std::string(object->GetIdentifier());
                    facts.walkSpeed = std::max<int32_t>(1, object->getSpecies().gaits.maxStepPerTick());
                    facts.spacePerAnimal = object->getSpecies().spacePerAnimal;
                    if (const auto& lifecycle = object->getSpecies().lifecycle)
                        facts.minBreedingWelfare = lifecycle->minBreedingWelfare;
                }
                it = _species.emplace(index, std::move(facts)).first;
            }
            return it->second;
        }

        std::vector<Seen> capture()
        {
            std::vector<Seen> now;
            auto& objects = GetContext()->GetObjectManager();
            for (const auto* animal : EntityList<Animal>())
            {
                const auto* object = objects.GetLoadedObject<AnimalObject>(animal->speciesIndex);
                now.push_back({ animal->id.ToUnderlying(), animal->speciesIndex, animal->sex, animal->ageDays,
                                animal->lifespanDays, animal->litter, animal->welfare, animal->lifeStage(object),
                                animal->enclosure,
                                animal->getLocation(), false });
            }
            std::sort(now.begin(), now.end(), [](const Seen& a, const Seen& b) { return a.id < b.id; });
            return now;
        }

        static bool IsSameAnimal(const Seen& before, const Seen& after)
        {
            return before.id == after.id && before.species == after.species && before.sex == after.sex
                && before.lifespan == after.lifespan && (after.age == before.age || after.age == before.age + 1);
        }

        const Seen* previousOf(const Seen& animal) const
        {
            const auto it = std::lower_bound(
                _previous.begin(), _previous.end(), animal.id, [](const Seen& s, uint16_t id) { return s.id < id; });
            return it != _previous.end() && IsSameAnimal(*it, animal) ? &*it : nullptr;
        }

        void report(const std::string& what)
        {
            if (_facts.violations.size() < kMaxReported)
                _facts.violations.push_back("day " + std::to_string(_day) + ": " + what);
            _facts.violationCount++;
        }

        void compare(GameState_t& gameState, std::vector<Seen>& now)
        {
            std::vector<const Seen*> continuing(_previous.size(), nullptr);
            std::vector<size_t> born;
            for (size_t i = 0; i < now.size(); i++)
            {
                auto& animal = now[i];
                const auto name = "animal " + std::to_string(animal.id);
                if (animal.position.x == kLocationNull)
                    report(name + " is invisible");
                const auto* before = previousOf(animal);
                if (before == nullptr)
                {
                    born.push_back(i);
                    continue;
                }
                continuing[before - _previous.data()] = &animal;
                animal.isNewborn = before->isNewborn;
                const auto step = std::abs(animal.position.x - before->position.x)
                    + std::abs(animal.position.y - before->position.y);
                if (step > species(animal.species).walkSpeed)
                    report(name + " moved " + std::to_string(step) + " units in one tick");
                if (before->litter == 0 && animal.litter > 0)
                {
                    _facts.conceptions++;
                    _facts.lastConceptionDay = _day;
                    if (animal.welfare < species(animal.species).minBreedingWelfare)
                        report(name + " conceived at welfare " + std::to_string(animal.welfare));
                }
                if (before->stage != animal.stage)
                {
                    _facts.stageChanges++;
                    if (animal.isNewborn && animal.stage == LifeStage::adult)
                        _facts.newbornsGrown++;
                }
            }
            for (size_t i = 0; i < _previous.size(); i++)
            {
                if (continuing[i] == nullptr)
                    recordDeath(_previous[i]);
            }
            for (const auto i : born)
                recordBirth(gameState, now, now[i]);
        }

        void recordDeath(const Seen& animal)
        {
            // Old age only (D-1906): the pass ages the animal a day and it dies on reaching its lifespan.
            if (animal.age + 1 != animal.lifespan)
                report(
                    "animal " + std::to_string(animal.id) + " vanished at age " + std::to_string(animal.age) + " of "
                    + std::to_string(animal.lifespan));
            _facts.deaths++;
            _facts.deathsBySpecies[species(animal.species).name]++;
            if (!_facts.firstDeathDay)
                _facts.firstDeathDay = _day;
        }

        uint32_t headcount(const std::vector<Seen>& animals, EnclosureId pen) const
        {
            return static_cast<uint32_t>(
                std::count_if(animals.begin(), animals.end(), [pen](const Seen& s) { return s.pen == pen; }));
        }

        void recordBirth(GameState_t& gameState, const std::vector<Seen>& now, Seen& young)
        {
            young.isNewborn = true;
            const auto name = "newborn " + std::to_string(young.id);
            _facts.newborns++;
            _facts.birthsBySpecies[species(young.species).name]++;
            if (!_facts.firstBirthDay)
                _facts.firstBirthDay = _day;
            if (young.age != 0)
                report(name + " appeared aged " + std::to_string(young.age));

            // L6: its first position is its mother's, a female of its species who was pregnant a tick ago.
            const auto isMother = [&](const Seen& s) {
                const auto* before = previousOf(s);
                return s.species == young.species && s.sex == AnimalSex::female && s.position == young.position
                    && s.pen == young.pen && before != nullptr && before->litter > 0 && s.litter == 0;
            };
            if (std::none_of(now.begin(), now.end(), isMother))
                report(name + " did not appear at a mother's position");

            // L2: never past max(the pen's headcount before, the newborn species' capacity).
            const auto* pen = GetZooState(gameState).enclosures.get(young.pen);
            if (pen == nullptr)
            {
                report(name + " was born outside a pen");
                return;
            }
            const auto capacity = PenCapacity(
                static_cast<uint32_t>(pen->tiles.size()), species(young.species).spacePerAnimal);
            const auto after = headcount(now, young.pen);
            if (after > std::max(headcount(_previous, young.pen), capacity))
                report(name + " took its pen to " + std::to_string(after) + " (capacity " + std::to_string(capacity) + ")");
        }

        PopulationLimits _limits;
        LifeFacts _facts;
        std::vector<Seen> _previous;
        std::map<ObjectEntryIndex, SpeciesFacts> _species;
        std::optional<std::pair<int32_t, int32_t>> _lastDayKey;
        uint32_t _day{ 1 };
        bool _seenFirstTick{};
    };

    struct LifeRun
    {
        ZooSimResult result;
        json_t json;
        std::string text;
        LifeFacts facts;
        double seconds{};
    };

    std::string RunKey(std::string_view scenario, uint64_t seed, const Overrides& overrides)
    {
        auto key = std::string(scenario) + "#" + std::to_string(seed);
        for (const auto& [k, v] : overrides)
            key += "," + k + "=" + v;
        return key;
    }

    PopulationLimits LimitsFor(std::string_view scenario)
    {
        return scenario == kSavanna ? kSavannaLimits : PopulationLimits{};
    }

    uint32_t DailyMax(const json_t& json, std::string_view key)
    {
        uint32_t most = 0;
        for (const auto& day : json["daily"])
            most = std::max(most, day[std::string(key)].get<uint32_t>());
        return most;
    }
} // namespace

class ZooLifecycleHarness : public ZooTestFixture
{
protected:
    // The three-year closed-park run of `scenario`, run once per process.
    const LifeRun& lifeRun(std::string_view scenario, uint64_t seed, const Overrides& overrides = {})
    {
        static std::map<std::string, std::unique_ptr<LifeRun>> runs;
        const auto key = RunKey(scenario, seed, overrides);
        if (const auto it = runs.find(key); it != runs.end())
            return *it->second;
        return *runs.emplace(key, freshRun(scenario, seed, overrides)).first->second;
    }

    // The same run, not shared.
    std::unique_ptr<LifeRun> freshRun(std::string_view scenario, uint64_t seed, const Overrides& overrides = {})
    {
        const auto key = RunKey(scenario, seed, overrides);
        const auto limits = LimitsFor(scenario);
        useLimits(limits);
        auto tracer = std::make_shared<LifeTracer>(limits);
        ZooSimConfig config;
        config.source = std::string(kScriptedParkPrefix) + std::string(scenario);
        config.days = kThreeYears;
        config.seed = seed;
        config.check = true;
        config.overrides = overrides;
        config.overrides.emplace_back("parkOpen", "0");
        // M9's acceptance measures the lifecycle alone: M11's illness and injury would add deaths and welfare dips
        // its invariants do not model (D-2119).
        config.overrides.emplace_back("care", "0");
        config.traceSink = [tracer](GameState_t& gameState) { (*tracer)(gameState); };

        auto run = std::make_unique<LifeRun>();
        const auto start = std::clock();
        run->result = RunZooSim(*context, config);
        run->seconds = static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC;
        run->facts = tracer->facts();
        if (run->result.success)
        {
            run->json = ZooSimStatsToJson(run->result);
            run->text = ZooSimStatsToString(run->result);
        }
        EXPECT_TRUE(run->result.success) << key << ": " << run->result.error;
        EXPECT_LE(run->seconds, kMaxRunSeconds) << key;
        RecordProperty(key + "-seconds", std::to_string(run->seconds));
        return run;
    }

    // Every run checks the housing rule and the tracer's invariants (L2, L4, L6).
    static void ExpectClean(const LifeRun& run, std::string_view label)
    {
        EXPECT_EQ(run.result.violationCount, 0u) << label << ": "
                                                 << (run.result.violations.empty() ? "" : run.result.violations[0]);
        EXPECT_EQ(run.facts.violationCount, 0u) << label << ": "
                                                << (run.facts.violations.empty() ? "" : run.facts.violations[0]);
    }

private:
    std::optional<PopulationLimits> _contextLimits;

    // Recreates the context with a zoo module holding `limits` (the fixture's own context has the defaults).
    void useLimits(const PopulationLimits& limits)
    {
        if (limits == _contextLimits.value_or(PopulationLimits{}))
            return;
        context.reset();
        auto modules = std::make_unique<Sim::SimModuleRegistry>();
        modules->add(std::make_unique<ZooModule>(limits));
        context = CreateContext(
            CreatePlatformEnvironment(), Audio::CreateDummyAudioContext(), Ui::CreateDummyUiContext(), std::move(modules));
        ASSERT_TRUE(context->Initialise());
        _contextLimits = limits;
    }
};

// L1: the same seed gives byte-identical stats; another seed differs.
TEST_F(ZooLifecycleHarness, DeterministicPerSeed)
{
    const auto& first = lifeRun(kBreeding, 1);
    EXPECT_EQ(first.text, freshRun(kBreeding, 1)->text);
    EXPECT_NE(first.text, lifeRun(kBreeding, 2).text);
}

// L3, L4, L6: a pair breeds in its first year, the young grow up, the founders die of old age, and the pen ends
// the third year neither empty nor over capacity.
TEST_F(ZooLifecycleHarness, BreedingPairRaisesYoungAndTurnsOver)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = lifeRun(kBreeding, seed);
        const auto label = "seed " + std::to_string(seed);
        ExpectClean(run, label);
        ASSERT_EQ(run.json["daily"].size(), kThreeYears) << label;
        EXPECT_GE(run.json["daily"][kOneYear - 1]["births"].get<uint32_t>(), 1u) << label;
        EXPECT_GE(run.facts.newbornsGrown, 1u) << label;
        EXPECT_GE(run.json["final"]["deaths"].get<uint32_t>(), 1u) << label;
        EXPECT_EQ(run.facts.deaths, run.json["final"]["deaths"].get<uint32_t>()) << label;
        EXPECT_EQ(run.facts.newborns, run.json["final"]["births"].get<uint32_t>()) << label;

        const auto& final = run.json["final"];
        ASSERT_EQ(final["enclosures"].size(), 1u) << label;
        const auto capacity = final["enclosures"][0]["capacity"].get<uint32_t>();
        EXPECT_EQ(capacity, kCapybaraPenCapacity) << label;
        EXPECT_GE(final["animals"].size(), 2u) << label;
        EXPECT_LE(final["animals"].size(), capacity) << label;
        EXPECT_TRUE(final["enclosures"][0]["breeding"].get<bool>()) << label;
        RecordProperty(label + "-final-animals", static_cast<int>(final["animals"].size()));
    }
}

// L2: a pen already at capacity has no room for a litter, so nothing is born while the founders live (a year at
// least); deaths later free room.
TEST_F(ZooLifecycleHarness, CrowdedPenHasNoBirthsUntilRoomFrees)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = lifeRun(kCrowded, seed);
        const auto label = "seed " + std::to_string(seed);
        ExpectClean(run, label);
        EXPECT_EQ(run.json["daily"][0]["animals"].get<uint32_t>(), kCapybaraPenCapacity) << label;
        ASSERT_TRUE(run.facts.firstDeathDay.has_value()) << label;
        EXPECT_GT(*run.facts.firstDeathDay, kOneYear) << label;
        EXPECT_EQ(run.json["daily"][kOneYear - 1]["births"].get<uint32_t>(), 0u) << label;
        if (run.facts.firstBirthDay)
            EXPECT_GT(*run.facts.firstBirthDay, *run.facts.firstDeathDay) << label;
    }
}

// L2, L4: meerkats and zebras share a pen; each birth respects the newborn species' capacity (the meerkats keep
// the pen at or over the zebras' 4, so no zebra is born), the injected park cap of 12 binds, and meerkats die of
// old age.
TEST_F(ZooLifecycleHarness, SavannaSharesCapacityUnderTheParkCap)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = lifeRun(kSavanna, seed);
        const auto label = "seed " + std::to_string(seed);
        ExpectClean(run, label);
        const auto count = [](const std::map<std::string, uint32_t>& bySpecies, const std::string& id) {
            const auto it = bySpecies.find(id);
            return it == bySpecies.end() ? 0u : it->second;
        };
        EXPECT_GE(count(run.facts.birthsBySpecies, "zoo.animal.meerkat"), 1u) << label;
        EXPECT_EQ(count(run.facts.birthsBySpecies, "zoo.animal.zebra"), 0u) << label;
        EXPECT_GE(count(run.facts.deathsBySpecies, "zoo.animal.meerkat"), 1u) << label;
        EXPECT_EQ(run.facts.maxAnimals, kSavannaLimits.maxAnimals) << label;
        EXPECT_EQ(DailyMax(run.json, "animals"), kSavannaLimits.maxAnimals) << label;
    }
}

// L5: no conception without an adult male or with breeding switched off. Every run's tracer also checks that no
// female conceives below her welfare minimum.
TEST_F(ZooLifecycleHarness, ControlsNeverConceive)
{
    const std::array<std::pair<std::string_view, Overrides>, 2> controls{ {
        { kNoMale, {} },
        { kBreeding, { { "breeding", "0" } } },
    } };
    for (const auto& [scenario, overrides] : controls)
    {
        for (const auto seed : kSeeds)
        {
            const auto& run = lifeRun(scenario, seed, overrides);
            const auto label = RunKey(scenario, seed, overrides);
            ExpectClean(run, label);
            EXPECT_EQ(run.facts.conceptions, 0u) << label;
            EXPECT_EQ(DailyMax(run.json, "pregnant"), 0u) << label;
            EXPECT_EQ(run.json["final"]["births"].get<uint32_t>(), 0u) << label;
        }
    }
}

// L5: without water the founders conceive only in their first days, while still well watered; once the pen's
// welfare has fallen under the minimum, never again in three years.
TEST_F(ZooLifecycleHarness, NoWaterStopsConception)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = lifeRun(kNoWater, seed);
        const auto label = "seed " + std::to_string(seed);
        ExpectClean(run, label);
        std::optional<uint32_t> underMinimum;
        for (const auto& day : run.json["daily"])
        {
            if (!day["minAnimalWelfare"].is_null() && day["minAnimalWelfare"].get<uint32_t>() < kCapybaraMinWelfare)
            {
                underMinimum = day["day"].get<uint32_t>();
                break;
            }
        }
        ASSERT_TRUE(underMinimum.has_value()) << label;
        EXPECT_LT(*underMinimum, kNoWaterDeadlineDay) << label;
        if (run.facts.lastConceptionDay)
            EXPECT_LE(*run.facts.lastConceptionDay, *underMinimum) << label;
    }
}

// The breeding key sets every pen's switch, and the stats show it.
TEST_F(ZooLifecycleHarness, BreedingKeyShowsInStats)
{
    for (const auto& [value, expected] : { std::pair{ "0", false }, std::pair{ "1", true } })
    {
        ZooSimConfig config;
        config.source = std::string(kScriptedParkPrefix) + std::string(kBreeding);
        config.days = 1;
        config.overrides = { { "parkOpen", "0" }, { "breeding", value } };
        const auto result = RunZooSim(*context, config);
        ASSERT_TRUE(result.success) << result.error;
        ASSERT_EQ(result.final.enclosures.size(), 1u);
        EXPECT_EQ(result.final.enclosures[0].breeding, expected) << value;
        EXPECT_EQ(ZooSimStatsToJson(result)["final"]["enclosures"][0]["breeding"].get<bool>(), expected) << value;
    }
}

// The per-animal stats rows carry the lifecycle (sex, age, stage, pregnancy days or null) and agree with the daily
// totals.
TEST_F(ZooLifecycleHarness, StatsCarryTheLifecycle)
{
    const auto& run = lifeRun(kBreeding, 1);
    const auto& final = run.json["final"];
    uint32_t juveniles = 0;
    uint32_t pregnant = 0;
    for (const auto& animal : final["animals"])
    {
        const auto sex = animal["sex"].get<std::string>();
        EXPECT_TRUE(sex == "female" || sex == "male") << sex;
        const auto stage = animal["stage"].get<std::string>();
        EXPECT_TRUE(stage == "juvenile" || stage == "adult" || stage == "elder") << stage;
        EXPECT_TRUE(animal["ageDays"].is_number_unsigned());
        juveniles += stage == "juvenile" ? 1 : 0;
        pregnant += animal["pregnancyDays"].is_null() ? 0 : 1;
    }
    const auto& last = run.json["daily"].back();
    EXPECT_EQ(last["animals"].get<size_t>(), final["animals"].size());
    EXPECT_EQ(last["juveniles"].get<uint32_t>(), juveniles);
    EXPECT_EQ(final["enclosures"][0]["juveniles"].get<uint32_t>(), juveniles);
    EXPECT_EQ(last["pregnant"].get<uint32_t>(), pregnant);
    EXPECT_EQ(last["births"].get<uint32_t>(), final["births"].get<uint32_t>());
    EXPECT_EQ(last["deaths"].get<uint32_t>(), final["deaths"].get<uint32_t>());
    EXPECT_EQ(final["sales"].get<uint32_t>(), 0u);
}
