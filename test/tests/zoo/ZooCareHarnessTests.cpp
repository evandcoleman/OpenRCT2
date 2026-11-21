/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M11 acceptance (PLAN 6 M11, plan invariants C1-C7): the m11 harness scenarios run for three game years (735 days)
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
#include <openrct2/core/Json.hpp>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Staff.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/care/Care.h>
#include <openrct2/zoo/care/WaterSupply.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ZooSim.h>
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
    // D-1911's per-run budget, in CPU time.
    constexpr double kMaxRunSeconds = 5.0;
    constexpr size_t kMaxReported = 5;
    // C6: world units an animal may move per tick (no gait reaches 1; D-2701), and a staff member's z change per tick.
    constexpr int32_t kMaxAnimalStep = 4;
    constexpr int32_t kMaxStaffRise = 2;
    // C6: a led animal heads for the centre of the tile its keeper just left, and the keeper waits for it, so the two
    // are at most a tile and a half apart along the route (two half tiles at a corner).
    constexpr int32_t kLeadGap = 2 * kCoordsXYStep;
    // C3: no condition lasts longer than this with a vet on staff.
    constexpr uint32_t kMaxTreatedConditionDays = 5;
    // C5 (D-2116): an unkept trough runs dry by this day; a kept one is never empty longer than this.
    constexpr uint32_t kDryByDay = 40;
    // M12 (D-2205): three, not M11's two. With illness retuned m11-water's pen lives three years and holds up to six
    // capybaras on one trough of four drinks, which runs dry for three days at most before its keeper comes.
    constexpr uint32_t kMaxEmptyDaysKept = 3;
    // C5: an animal alive this long after the trough ran dry has gone thirsty.
    constexpr uint32_t kThirstyWithinDays = 10;

    constexpr std::string_view kWater = "m11-water";
    constexpr std::string_view kDry = "m11-dry";
    constexpr std::string_view kEscape = "m11-escape";
    constexpr std::string_view kEscapeUnmanned = "m11-escape-unmanned";
    constexpr std::string_view kSick = "m11-sick";
    constexpr std::string_view kSickNoVet = "m11-sick-novet";
    constexpr std::array kAllScenarios{ kWater, kDry, kEscape, kEscapeUnmanned, kSick, kSickNoVet };

    constexpr TileCoordsXY kStep[kNumOrthogonalDirections] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

    enum class EpisodeEnd : uint8_t
    {
        open,    // still going when the run ended
        housed,  // escape: back in a pen (led home, or the repair closed it round the animal)
        cleared, // condition: gone while the animal lived (a vet treated it)
        gone,    // the animal left the park: removed to a sanctuary, or died
    };

    struct EscapeEpisode
    {
        uint16_t animal{};
        uint32_t startDay{};
        uint32_t endDay{};
        EpisodeEnd end{ EpisodeEnd::open };
        bool led{}; // a keeper led it home
    };

    struct ConditionEpisode
    {
        uint16_t animal{};
        AnimalCondition condition{};
        uint32_t startDay{};
        uint32_t endDay{};
        EpisodeEnd end{ EpisodeEnd::open };
        bool healthRose{};     // health went up on some tick while ill
        uint8_t lastHealth{};  // when it ended
        bool diedOfAge{};      // gone at or past its lifespan
    };

    // An animal that left the park (D-3598): of old age, or not.
    struct Departure
    {
        uint16_t animal{};
        bool diedOfAge{};
    };

    // What the per-tick trace saw over a run.
    struct CareFacts
    {
        std::vector<std::string> violations; // the first kMaxReported
        uint32_t violationCount{};
        std::vector<EscapeEpisode> escapes;
        std::vector<ConditionEpisode> conditions;
        std::vector<Departure> departures;
        int32_t widestLead{};
        // C5: per animal, its lowest water need once the troughs were dry for kThirstyWithinDays, or none.
        std::map<uint16_t, uint8_t> lowestThirstWhenDry;
        uint8_t thirstyThreshold{};
    };

    // An animal as one tick saw it.
    struct Seen
    {
        uint16_t id{};
        CoordsXYZ position;
        AnimalState state{};
        AnimalCondition condition{};
        uint8_t health{};
        uint8_t thirst{};
        EntityId carer;
        uint16_t ageDays{};
        uint16_t lifespanDays{};
        bool housed{};
    };

    /**
     * Checks C6 on every tick: animals move at most kMaxAnimalStep and stay visible, cross a fence only through a
     * gate, and stay within the lead gap of the keeper leading them; staff stay visible and change height gently.
     * Checks C2's bound at each day start: no escapee out of a keeper's care is still loose at the deadline (D-2122).
     * Records each escape and condition episode (C2-C4) and the animals' thirst once the troughs are dry (C5).
     */
    class CareTracer
    {
    public:
        void operator()(GameState_t& gameState)
        {
            const auto dayKey = std::pair{ gameState.date.GetMonthsElapsed(), gameState.date.GetDay() };
            const bool isDayStart = _lastDayKey && *_lastDayKey != dayKey;
            if (isDayStart)
                endDay(gameState);
            _lastDayKey = dayKey;

            auto now = captureAnimals();
            compareAnimals(now);
            if (isDayStart)
                checkDeadline(now);
            traceStaff();
            _previous = std::move(now);
        }

        [[nodiscard]] const CareFacts& facts() const
        {
            return _facts;
        }

    private:
        void endDay(GameState_t& gameState)
        {
            _day++;
            const auto& troughs = GetZooState(gameState).troughLevels;
            const bool allDry = !troughs.empty()
                && std::all_of(troughs.begin(), troughs.end(), [](const TroughLevel& t) { return t.level == 0; });
            _dryDays = allDry ? _dryDays + 1 : 0;
        }

        std::vector<Seen> captureAnimals()
        {
            std::vector<Seen> seen;
            for (const auto* animal : EntityList<Animal>())
            {
                seen.push_back({ animal->id.ToUnderlying(), animal->getLocation(), animal->state, animal->condition,
                                 animal->health, animal->thirst, animal->carerId, animal->ageDays, animal->lifespanDays,
                                 animal->isHoused() });
                if (_facts.thirstyThreshold == 0)
                {
                    const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal->speciesIndex);
                    _facts.thirstyThreshold = species != nullptr ? species->getSpecies().thirstyThreshold : 0;
                }
            }
            return seen;
        }

        const Seen* previousOf(uint16_t id) const
        {
            const auto it = std::find_if(_previous.begin(), _previous.end(), [id](const Seen& s) { return s.id == id; });
            return it == _previous.end() ? nullptr : &*it;
        }

        void report(const std::string& what)
        {
            if (_facts.violations.size() < kMaxReported)
                _facts.violations.push_back("day " + std::to_string(_day) + ": " + what);
            _facts.violationCount++;
        }

        void compareAnimals(const std::vector<Seen>& now)
        {
            for (const auto& animal : now)
            {
                const auto name = "animal " + std::to_string(animal.id);
                if (animal.position.x == kLocationNull)
                    report(name + " is invisible");
                const auto* before = previousOf(animal.id);
                if (before != nullptr)
                    compareOne(name, *before, animal);
                else if (!animal.housed)
                    startEscape(animal);
                if (before == nullptr && animal.condition != AnimalCondition::none)
                    startCondition(animal);
                if (_dryDays >= kThirstyWithinDays)
                {
                    auto [it, isNew] = _facts.lowestThirstWhenDry.try_emplace(animal.id, animal.thirst);
                    it->second = std::min(it->second, animal.thirst);
                }
            }
            for (const auto& gone : _previous)
            {
                if (std::none_of(now.begin(), now.end(), [&gone](const Seen& s) { return s.id == gone.id; }))
                    leave(gone);
            }
        }

        void checkDeadline(const std::vector<Seen>& now)
        {
            for (const auto& animal : now)
            {
                const auto* episode = openEscape(animal.id);
                if (animal.state == AnimalState::unhoused && episode != nullptr && _day - episode->startDay >= kEscapeDeadlineDays)
                    report("animal " + std::to_string(animal.id) + " is still loose, from day " + std::to_string(episode->startDay));
            }
        }

        void compareOne(const std::string& name, const Seen& before, const Seen& animal)
        {
            const auto step = std::abs(animal.position.x - before.position.x) + std::abs(animal.position.y - before.position.y);
            if (step > kMaxAnimalStep)
                report(name + " moved " + std::to_string(step));
            if (crossedFence(TileCoordsXY{ CoordsXY{ before.position } }, TileCoordsXY{ CoordsXY{ animal.position } }))
                report(name + " crossed a fence away from a gate");
            if (animal.state == AnimalState::led)
                checkLead(name, animal);

            if (before.housed && !animal.housed)
                startEscape(animal);
            else if (!before.housed && animal.housed)
                endEscape(animal.id, EpisodeEnd::housed);
            if (animal.state == AnimalState::led)
                markLed(animal.id);

            if (before.condition == AnimalCondition::none && animal.condition != AnimalCondition::none)
                startCondition(animal);
            else if (before.condition != AnimalCondition::none && animal.condition == AnimalCondition::none)
                endCondition(animal.id, EpisodeEnd::cleared, before);
            else if (animal.condition != AnimalCondition::none && animal.health > before.health)
                if (auto* episode = openCondition(animal.id))
                    episode->healthRose = true;
        }

        // A fence edge between two neighbouring tiles that is not a gate. A diagonal step at a tile corner is fine
        // if either way round it is clear.
        bool blocked(const TileCoordsXY& from, Direction edge) const
        {
            const auto to = from + kStep[edge];
            const auto isWall = [this](const TileCoordsXY& tile, Direction d) {
                const auto walls = _map.barriers(tile);
                return std::any_of(walls.begin(), walls.end(), [d](const BarrierWall& w) { return w.edge == d && !w.isDoor; });
            };
            return isWall(from, edge) || isWall(to, DirectionReverse(edge));
        }

        bool crossedFence(const TileCoordsXY& from, const TileCoordsXY& to) const
        {
            const int32_t dx = to.x - from.x;
            const int32_t dy = to.y - from.y;
            if (dx == 0 && dy == 0)
                return false;
            const auto edgeX = dx < 0 ? Direction{ 0 } : Direction{ 2 };
            const auto edgeY = dy > 0 ? Direction{ 1 } : Direction{ 3 };
            if (dy == 0)
                return blocked(from, edgeX);
            if (dx == 0)
                return blocked(from, edgeY);
            const bool xFirst = !blocked(from, edgeX) && !blocked(from + kStep[edgeX], edgeY);
            const bool yFirst = !blocked(from, edgeY) && !blocked(from + kStep[edgeY], edgeX);
            return !xFirst && !yFirst;
        }

        void checkLead(const std::string& name, const Seen& animal)
        {
            const auto* keeper = getGameState().entities.getEntity<Staff>(animal.carer);
            if (keeper == nullptr)
            {
                report(name + " is led by nobody");
                return;
            }
            const auto gap = std::abs(keeper->x - animal.position.x) + std::abs(keeper->y - animal.position.y);
            _facts.widestLead = std::max(_facts.widestLead, gap);
            if (gap > kLeadGap + kMaxAnimalStep)
                report(name + " is " + std::to_string(gap) + " from the keeper leading it");
        }

        void traceStaff()
        {
            std::map<uint16_t, CoordsXYZ> now;
            for (const auto* staff : EntityList<Staff>())
            {
                const auto position = staff->getLocation();
                const auto id = staff->id.ToUnderlying();
                now[id] = position;
                if (position.x == kLocationNull)
                    report("staff " + std::to_string(id) + " is invisible");
                else if (const auto it = _staff.find(id); it != _staff.end() && std::abs(position.z - it->second.z) > kMaxStaffRise)
                    report("staff " + std::to_string(id) + " rose " + std::to_string(position.z - it->second.z));
            }
            _staff = std::move(now);
        }

        void startEscape(const Seen& animal)
        {
            _facts.escapes.push_back({ animal.id, _day });
        }

        EscapeEpisode* openEscape(uint16_t id)
        {
            for (auto& episode : _facts.escapes)
                if (episode.animal == id && episode.end == EpisodeEnd::open)
                    return &episode;
            return nullptr;
        }

        void markLed(uint16_t id)
        {
            if (auto* episode = openEscape(id))
                episode->led = true;
        }

        void endEscape(uint16_t id, EpisodeEnd end)
        {
            if (auto* episode = openEscape(id))
            {
                episode->end = end;
                episode->endDay = _day;
            }
        }

        void startCondition(const Seen& animal)
        {
            _facts.conditions.push_back({ animal.id, animal.condition, _day });
        }

        ConditionEpisode* openCondition(uint16_t id)
        {
            for (auto& episode : _facts.conditions)
                if (episode.animal == id && episode.end == EpisodeEnd::open)
                    return &episode;
            return nullptr;
        }

        void endCondition(uint16_t id, EpisodeEnd end, const Seen& last)
        {
            if (auto* episode = openCondition(id))
            {
                episode->end = end;
                episode->endDay = _day;
                episode->lastHealth = last.health;
                // The daily pass ages an animal and removes it in one go, so it was last seen a day short of its
                // lifespan.
                episode->diedOfAge = last.lifespanDays > 0 && last.ageDays + 1 >= last.lifespanDays;
            }
        }

        void leave(const Seen& gone)
        {
            _facts.departures.push_back({ gone.id, gone.lifespanDays > 0 && gone.ageDays + 1 >= gone.lifespanDays });
            endEscape(gone.id, EpisodeEnd::gone);
            endCondition(gone.id, EpisodeEnd::gone, gone);
        }

        const EnclosureMapView _map;
        CareFacts _facts;
        std::vector<Seen> _previous;
        std::map<uint16_t, CoordsXYZ> _staff;
        std::optional<std::pair<int32_t, int32_t>> _lastDayKey;
        uint32_t _day{ 1 };
        uint32_t _dryDays{};
    };

    struct CareRun
    {
        ZooSimResult result;
        json_t json;
        std::string text;
        CareFacts facts;
        double seconds{};
    };

    std::string RunKey(std::string_view scenario, uint64_t seed)
    {
        return std::string(scenario) + "#" + std::to_string(seed);
    }

    uint32_t CareTotal(const CareRun& run, const char* key)
    {
        return run.json["final"]["care"][key].get<uint32_t>();
    }
} // namespace

class ZooCareHarness : public ZooTestFixture
{
protected:
    // The three-year closed-park run of `scenario`, run once per process.
    const CareRun& careRun(std::string_view scenario, uint64_t seed)
    {
        static std::map<std::string, std::unique_ptr<CareRun>> runs;
        const auto key = RunKey(scenario, seed);
        if (const auto it = runs.find(key); it != runs.end())
            return *it->second;
        return *runs.emplace(key, freshRun(scenario, seed)).first->second;
    }

    // The same run, not shared.
    std::unique_ptr<CareRun> freshRun(std::string_view scenario, uint64_t seed)
    {
        const auto key = RunKey(scenario, seed);
        auto tracer = std::make_shared<CareTracer>();
        ZooSimConfig config;
        config.source = std::string(kScriptedParkPrefix) + std::string(scenario);
        config.days = kThreeYears;
        config.seed = seed;
        config.check = true;
        config.overrides = { { "parkOpen", "0" } };
        config.traceSink = [tracer](GameState_t& gameState) { (*tracer)(gameState); };

        auto run = std::make_unique<CareRun>();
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

    // The housing rule and the tracer's C6 checks.
    static void ExpectClean(const CareRun& run, const std::string& label)
    {
        EXPECT_EQ(run.result.violationCount, 0u) << label << ": "
                                                 << (run.result.violations.empty() ? "" : run.result.violations[0]);
        EXPECT_EQ(run.facts.violationCount, 0u) << label << ": "
                                                << (run.facts.violations.empty() ? "" : run.facts.violations[0]);
    }
};

// C1: the same seed gives byte-identical stats; another seed differs.
TEST_F(ZooCareHarness, DeterministicPerSeed)
{
    const auto& first = careRun(kEscape, 1);
    EXPECT_EQ(first.text, freshRun(kEscape, 1)->text);
    EXPECT_NE(first.text, careRun(kEscape, 2).text);
}

// C6 on every run: no jumps, no flicker, fences crossed only at gates, led animals beside their keepers. C2's bound
// holds everywhere: no escapee out of care is loose at the sanctuary deadline (the tracer checks each day start).
TEST_F(ZooCareHarness, NoTeleportsAndEscapesBounded)
{
    for (const auto scenario : kAllScenarios)
        for (const auto seed : kSeeds)
        {
            const auto& run = careRun(scenario, seed);
            const auto label = RunKey(scenario, seed);
            ExpectClean(run, label);
            RecordProperty(label + "-widest-lead", run.facts.widestLead);
        }
}

// C2: with a keeper, every escapee outside at the repair is led home and none goes to a sanctuary; with no keeper
// and no repair, every escapee goes to a sanctuary on day 10 of its escape.
TEST_F(ZooCareHarness, EscapeesRecapturedOrRemoved)
{
    uint32_t recaptures = 0;
    for (const auto seed : kSeeds)
    {
        const auto& run = careRun(kEscape, seed);
        const auto label = RunKey(kEscape, seed);
        EXPECT_EQ(CareTotal(run, "escapeesRemoved"), 0u) << label;
        uint32_t led = 0;
        for (const auto& episode : run.facts.escapes)
        {
            EXPECT_EQ(episode.end, EpisodeEnd::housed) << label << ": animal " << episode.animal;
            led += episode.led ? 1 : 0;
        }
        EXPECT_EQ(led, CareTotal(run, "recaptures")) << label;
        recaptures += led;
        RecordProperty(label + "-recaptures", static_cast<int>(led));
    }
    EXPECT_GE(recaptures, 1u) << "some seed puts an escapee outside the pen when the breach is repaired";

    for (const auto seed : kSeeds)
    {
        const auto& run = careRun(kEscapeUnmanned, seed);
        const auto label = RunKey(kEscapeUnmanned, seed);
        EXPECT_EQ(CareTotal(run, "recaptures"), 0u) << label;
        EXPECT_FALSE(run.facts.escapes.empty()) << label;
        for (const auto& episode : run.facts.escapes)
        {
            EXPECT_EQ(episode.end, EpisodeEnd::gone) << label << ": animal " << episode.animal;
            EXPECT_EQ(episode.endDay - episode.startDay, kEscapeDeadlineDays) << label << ": animal " << episode.animal;
        }
        EXPECT_EQ(run.facts.escapes.size(), CareTotal(run, "escapeesRemoved")) << label;
    }
}

// C3: with a vet, every condition is treated within five days and illness kills nobody.
TEST_F(ZooCareHarness, VetTreatsEveryCondition)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = careRun(kSick, seed);
        const auto label = RunKey(kSick, seed);
        EXPECT_EQ(CareTotal(run, "illnessDeaths"), 0u) << label;
        EXPECT_GE(CareTotal(run, "illnesses"), 1u) << label;
        uint32_t cleared = 0;
        for (const auto& episode : run.facts.conditions)
        {
            const auto lastDay = episode.end == EpisodeEnd::open ? kThreeYears : episode.endDay;
            EXPECT_LE(lastDay - episode.startDay, kMaxTreatedConditionDays)
                << label << ": animal " << episode.animal << " from day " << episode.startDay;
            // Old age can take an animal the day after it falls ill, before any vet could; C4 allows for that too.
            if (!episode.diedOfAge)
                EXPECT_NE(episode.end, EpisodeEnd::gone) << label << ": animal " << episode.animal << " left while unwell";
            cleared += episode.end == EpisodeEnd::cleared ? 1 : 0;
        }
        EXPECT_EQ(cleared, CareTotal(run, "treatments")) << label;
    }
}

// C4: without a vet, an ill animal's health never rises, and illness kills, always at health 0.
TEST_F(ZooCareHarness, IllnessDeclinesWithoutVet)
{
    for (const auto seed : kSeeds)
    {
        const auto& run = careRun(kSickNoVet, seed);
        const auto label = RunKey(kSickNoVet, seed);
        EXPECT_EQ(CareTotal(run, "treatments"), 0u) << label;
        EXPECT_GE(CareTotal(run, "illnessDeaths"), 1u) << label;
        uint32_t illnessDeaths = 0;
        for (const auto& episode : run.facts.conditions)
        {
            if (episode.condition == AnimalCondition::ill)
                EXPECT_FALSE(episode.healthRose) << label << ": animal " << episode.animal;
            if (episode.end != EpisodeEnd::gone || episode.diedOfAge)
                continue;
            illnessDeaths++;
            EXPECT_EQ(episode.lastHealth, 0) << label << ": animal " << episode.animal;
        }
        EXPECT_EQ(illnessDeaths, CareTotal(run, "illnessDeaths")) << label;
    }
}

// M12 (D-2205), restated by D-3598: with the care values retuned, illness without a vet does not wipe a pen out.
// Illness happens (a vet matters) but kills at most two animals a seed, nothing else but old age takes an animal, and
// the pen is never left with no animal that illness did not take. Whether founders outlive the run is the species'
// lifespan (the capybara's is 700 days, the run 735), so old age is counted apart and never against the pen.
TEST_F(ZooCareHarness, NoVetPenSurvivesThreeYears)
{
    constexpr uint32_t kMaxIllnessDeaths = 2;
    uint32_t illnesses = 0;
    for (const auto seed : kSeeds)
    {
        const auto& run = careRun(kWater, seed);
        const auto label = RunKey(kWater, seed);
        EXPECT_EQ(CareTotal(run, "treatments"), 0u) << label << ": no vet";
        EXPECT_LE(CareTotal(run, "illnessDeaths"), kMaxIllnessDeaths) << label;
        illnesses += CareTotal(run, "illnesses");
        uint32_t housed = 0;
        for (const auto& animal : run.result.final.animals)
            housed += animal.enclosure.has_value() ? 1 : 0;
        const auto& departures = run.facts.departures;
        const auto oldAge = static_cast<uint32_t>(
            std::count_if(departures.begin(), departures.end(), [](const Departure& d) { return d.diedOfAge; }));
        const auto otherCauses = static_cast<uint32_t>(departures.size()) - oldAge;
        EXPECT_EQ(otherCauses, CareTotal(run, "illnessDeaths")) << label << ": only illness and old age take an animal";
        EXPECT_GT(housed + oldAge, 0u) << label << ": illness left no animal alive or aged out";
        RecordProperty(label + "-illnesses", static_cast<int>(CareTotal(run, "illnesses")));
        RecordProperty(label + "-illnessDeaths", static_cast<int>(CareTotal(run, "illnessDeaths")));
    }
    EXPECT_GE(illnesses, 1u) << "no illness at all: a vet would never matter";
}

// C5: unkept troughs run dry by day 40 and stay dry, and the animals go thirsty; a keeper never lets one stay empty
// more than two days running.
TEST_F(ZooCareHarness, TroughsDrainUnlessKept)
{
    for (const auto seed : kSeeds)
    {
        const auto& dry = careRun(kDry, seed);
        const auto label = RunKey(kDry, seed);
        std::optional<uint32_t> dryFrom;
        for (const auto& day : dry.json["daily"])
        {
            const auto empty = day["emptyTroughs"].get<uint32_t>();
            const auto dayNumber = day["day"].get<uint32_t>();
            if (!dryFrom && empty > 0)
                dryFrom = dayNumber;
            if (dryFrom && day["animals"].get<uint32_t>() > 0)
                EXPECT_GE(empty, 1u) << label << ": refilled on day " << dayNumber;
        }
        ASSERT_TRUE(dryFrom.has_value()) << label;
        EXPECT_LE(*dryFrom, kDryByDay) << label;
        EXPECT_FALSE(dry.facts.lowestThirstWhenDry.empty()) << label;
        for (const auto& [animal, thirst] : dry.facts.lowestThirstWhenDry)
            EXPECT_LT(thirst, dry.facts.thirstyThreshold) << label << ": animal " << animal;
        RecordProperty(label + "-dry-from", static_cast<int>(*dryFrom));

        const auto& kept = careRun(kWater, seed);
        uint32_t run = 0;
        uint32_t longest = 0;
        for (const auto& day : kept.json["daily"])
        {
            run = day["emptyTroughs"].get<uint32_t>() > 0 ? run + 1 : 0;
            longest = std::max(longest, run);
        }
        EXPECT_LE(longest, kMaxEmptyDaysKept) << RunKey(kWater, seed);
    }
}
