/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M6 acceptance (docs/plans/2026-11-17-zoo-m6.md, invariants I1-I6): guests choose pens, pens they like draw
// more of them, novelty sends them on to new species, welfare moves the park rating, and donation boxes pay.

#include "ZooTestFixture.h"

#include <algorithm>
#include <array>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/ZooSim.h>
#include <optional>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr std::string_view kChoiceScenario = "scripted:m6-choice";
    constexpr std::string_view kVarietyScenario = "scripted:m6-variety";
    constexpr uint32_t kRunDays = 30;
    constexpr uint64_t kSeed = 1;
    // The plan's seeds; ratio invariants pool their counts over all three, as single runs see a handful of goals.
    constexpr std::array<uint64_t, 3> kSeeds{ 1, 2, 3 };
    // The welfare test compares goal counts: three seeds give a few dozen goals, where a keeper's route alone moves
    // the ratio across 2x either way (D-3522). Twelve seeds settle it (3.0x with the keepers spread, 2.4x before).
    constexpr std::array<uint64_t, 12> kWelfareSeeds{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    // BuildMultiPenPark: pen A north of the spine, B south of it, C north and further east.
    constexpr TileCoordsXY kPenATile{ 8, 12 };
    constexpr TileCoordsXY kPenBTile{ 8, 17 };
    constexpr TileCoordsXY kPenCTile{ 16, 12 };

    constexpr double kMinArrivalShare = 0.8;
    constexpr double kMinMeerkatShare = 0.6;
    // Plan said 60. D-1506 gives 4 x satisfaction: the full-habitat capybara pen holds welfare ~195 (satisfaction 13,
    // 52 points) and the dry pen settles just above neutral (0 points), so 52 is the whole gap; 40 leaves room.
    constexpr int32_t kMinRatingGain = 40;
    // A goal ends when its guest next walks after the timeout; a guest watching or sitting can hold it a little longer.
    constexpr uint32_t kMaxGoalAge = 2 * Sim::kAttractionGoalTimeoutTicks;
    constexpr size_t kMaxReported = 5;

    struct GuestSample
    {
        uint32_t peepId{};
        money64 cash{};
        bool watchingAttraction{};
    };

    // Per-tick record of goals, views and cash for one run (the I1, I3 and I5 traces).
    struct ChoiceTrace
    {
        uint32_t goalsChosen{};
        uint32_t goalsMoved{}; // sent on from a crowded edge to another spot of the same pen
        uint32_t arrivals{};
        uint32_t timeouts{};
        uint32_t otherEnds{};
        uint32_t ticksWithHeadingAndGoal{};
        uint32_t staleGoals{};
        std::vector<std::string> violations;
        // I3: goals chosen by a guest who has viewed a capybara pen but not the meerkat pen this visit.
        uint32_t goalsAfterCapybara{};
        uint32_t goalsAfterCapybaraToMeerkat{};
        // I5: cash a guest lost on the tick its view ended, and on any other tick.
        money64 viewEndPayments{};
        money64 otherPayments{};

        std::map<EntityId, GuestGoal> previousGoals;
        std::map<EntityId, GuestSample> previousGuests;

        void violation(std::string text)
        {
            if (violations.size() < kMaxReported)
                violations.push_back(std::move(text));
        }

        static bool IsWatchingAttraction(const Guest& guest)
        {
            return guest.state == PeepState::watching && (guest.currentSeat & kSeatFlagAttraction);
        }

        void goalEnded(GameState_t& gameState, EntityId id, const GuestGoal& ended)
        {
            const auto* guest = gameState.entities.getEntity<Guest>(id);
            const bool isSameGuest = guest != nullptr && guest->peepId == ended.peepId;
            if (isSameGuest && IsWatchingAttraction(*guest))
            {
                const TileCoordsXY at{ CoordsXY{ guest->x, guest->y } };
                const bool atGoal = at == TileCoordsXY{ ended.goal.tile.x, ended.goal.tile.y }
                    && (guest->var37 & 3) == ended.goal.edge;
                const bool timedOut = gameState.currentTicks - ended.goal.chosenTick > Sim::kAttractionGoalTimeoutTicks;
                if (atGoal)
                    arrivals++;
                else if (timedOut)
                    // Timed out while it stopped for a chance view on the way (M17, seed 3: from the next tile).
                    timeouts++;
                else
                    violation("guest " + std::to_string(id.ToUnderlying()) + " ended a goal watching away from its edge");
                return;
            }
            if (gameState.currentTicks - ended.goal.chosenTick > Sim::kAttractionGoalTimeoutTicks)
                timeouts++;
            else
                otherEnds++;
        }

        void goalChosen(GameState_t& gameState, EntityId id, const GuestGoal& chosen, const std::optional<EnclosureId>& c)
        {
            goalsChosen++;
            if (!c.has_value())
                return;
            const auto* record = GetZooState(gameState).viewHistory.find(id, chosen.peepId);
            if (record == nullptr || record->viewedPens.empty() || record->hasViewed(*c))
                return;
            goalsAfterCapybara++;
            if (chosen.goal.ref.id == c->ToUnderlying())
                goalsAfterCapybaraToMeerkat++;
        }

        // One goal from choice to end: a move to another spot keeps the guest, the pen and the choice time.
        static bool IsSameGoal(const GuestGoal& a, const GuestGoal& b)
        {
            return a.peepId == b.peepId && a.goal.ref == b.goal.ref && a.goal.chosenTick == b.goal.chosenTick;
        }

        void traceGoals(GameState_t& gameState, const std::optional<EnclosureId>& meerkatPen)
        {
            const auto& goals = GetZooState(gameState).attractionGoals.entries();
            for (const auto& [id, old] : previousGoals)
            {
                const auto now = goals.find(id);
                if (now == goals.end() || !IsSameGoal(now->second, old))
                    goalEnded(gameState, id, old);
                else if (!(now->second == old))
                    goalsMoved++;
            }
            for (const auto& [id, current] : goals)
            {
                const auto before = previousGoals.find(id);
                if (before == previousGoals.end() || !IsSameGoal(before->second, current))
                    goalChosen(gameState, id, current, meerkatPen);
                if (gameState.currentTicks - current.goal.chosenTick > kMaxGoalAge)
                    staleGoals++;
                const auto* guest = gameState.entities.getEntity<Guest>(id);
                if (guest != nullptr && guest->peepId == current.peepId && !guest->guestHeadingToRideId.IsNull())
                    ticksWithHeadingAndGoal++;
            }
            previousGoals = goals;
        }

        void tracePayments()
        {
            std::map<EntityId, GuestSample> current;
            for (const auto* guest : EntityList<Guest>())
            {
                const GuestSample sample{ guest->peepId, guest->cashInPocket, IsWatchingAttraction(*guest) };
                current[guest->id] = sample;
                const auto before = previousGuests.find(guest->id);
                if (before == previousGuests.end() || before->second.peepId != sample.peepId)
                    continue;
                const auto paid = before->second.cash - sample.cash;
                if (paid <= 0)
                    continue;
                if (before->second.watchingAttraction && !sample.watchingAttraction)
                    viewEndPayments += paid;
                else
                    otherPayments += paid;
            }
            previousGuests = std::move(current);
        }
    };

    struct TracedRun
    {
        ZooSimResult result;
        ChoiceTrace trace;
    };

    std::optional<EnclosureId> PenAt(GameState_t& gameState, const TileCoordsXY& tile)
    {
        return GetZooState(gameState).enclosures.findByTile(tile);
    }

    const ZooSimEnclosureRow* RowFor(const ZooSimResult& result, const std::optional<EnclosureId>& id)
    {
        if (!id.has_value())
            return nullptr;
        const auto& rows = result.final.enclosures;
        const auto it = std::find_if(
            rows.begin(), rows.end(), [&id](const ZooSimEnclosureRow& row) { return row.id == id->ToUnderlying(); });
        return it == rows.end() ? nullptr : &*it;
    }

    std::string Report(const std::vector<std::string>& violations)
    {
        std::string out;
        for (const auto& v : violations)
            out += "  " + v + "\n";
        return out;
    }
} // namespace

class ZooSimChoice : public ZooTestFixture
{
protected:
    struct PenIds
    {
        std::optional<EnclosureId> a, b, c;
    };

    ZooSimResult run(
        std::string_view source, uint32_t days, std::vector<std::pair<std::string, std::string>> overrides = {},
        uint64_t seed = kSeed)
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

    // One traced 30-day run per scenario and seed, shared by the invariants that read it (D-804). Pen ids are
    // looked up after the run, from tiles that stay inside their pen.
    const TracedRun& traced(std::string_view source, PenIds& pens, uint64_t seed = kSeed)
    {
        static std::map<std::string, std::pair<TracedRun, PenIds>> cache;
        const std::string key = std::string(source) + "#" + std::to_string(seed);
        if (const auto it = cache.find(key); it != cache.end())
        {
            pens = it->second.second;
            return it->second.first;
        }
        TracedRun traced;
        std::optional<EnclosureId> meerkatPen;
        ZooSimConfig config;
        config.source = source;
        config.days = kRunDays;
        config.seed = seed;
        config.traceSink = [&traced, &meerkatPen, source](GameState_t& gameState) {
            if (source == kVarietyScenario && !meerkatPen.has_value())
                meerkatPen = PenAt(gameState, kPenCTile);
            traced.trace.traceGoals(gameState, meerkatPen);
            traced.trace.tracePayments();
        };
        traced.result = RunZooSim(*context, config);
        EXPECT_TRUE(traced.result.success) << traced.result.error;
        const PenIds ids{ PenAt(gameState(), kPenATile), PenAt(gameState(), kPenBTile), PenAt(gameState(), kPenCTile) };
        pens = ids;
        return cache.emplace(key, std::make_pair(std::move(traced), ids)).first->second.first;
    }
};

// I1: goals end, mostly in arrival at the goal edge, and never alongside a ride heading.
TEST_F(ZooSimChoice, GoalsReachViewEdges)
{
    uint32_t arrivals = 0;
    uint32_t ended = 0;
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        PenIds pens;
        const auto& [result, trace] = traced(kChoiceScenario, pens, seed);
        RecordProperty("seed" + std::to_string(seed),
                       std::to_string(trace.goalsChosen) + " chosen, " + std::to_string(trace.arrivals) + " arrived, "
                           + std::to_string(trace.timeouts) + " timed out, " + std::to_string(trace.otherEnds)
                           + " other, " + std::to_string(trace.goalsMoved) + " moved");
        EXPECT_TRUE(trace.violations.empty()) << Report(trace.violations);
        EXPECT_EQ(trace.ticksWithHeadingAndGoal, 0u);
        EXPECT_EQ(trace.staleGoals, 0u);
        EXPECT_EQ(result.final.activeGoals, static_cast<uint32_t>(trace.previousGoals.size()));
        arrivals += trace.arrivals;
        ended += trace.arrivals + trace.timeouts + trace.otherEnds;
    }
    ASSERT_GT(ended, 0u) << "no goal ended in " << kRunDays << " days";
    EXPECT_GE(static_cast<double>(arrivals) / ended, kMinArrivalShare) << arrivals << " of " << ended << " goals arrived";
}

// I2: the pen in full habitat draws at least twice the goals of the neglected one, and more guests arrive there.
// Views are not compared: most are chance views from spine tiles that face both pens, split about evenly whatever
// the welfare (seed 1: 104 at A, 108 at B). Welfare acts through choice (D-1503).
TEST_F(ZooSimChoice, WelfareDrawsGuests)
{
    uint32_t goalsA = 0;
    uint32_t goalsB = 0;
    uint32_t arrivalsA = 0;
    uint32_t arrivalsB = 0;
    for (const auto seed : kWelfareSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        PenIds pens;
        const auto& result = traced(kChoiceScenario, pens, seed).result;
        const auto* a = RowFor(result, pens.a);
        const auto* b = RowFor(result, pens.b);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        RecordProperty("seed" + std::to_string(seed),
                       "goals " + std::to_string(a->goalsChosen) + "/" + std::to_string(b->goalsChosen) + ", arrivals "
                           + std::to_string(a->goalArrivals) + "/" + std::to_string(b->goalArrivals) + ", views "
                           + std::to_string(a->views) + "/" + std::to_string(b->views));
        EXPECT_EQ(a->troughs, 1);
        EXPECT_EQ(b->troughs, 0);
        EXPECT_LE(a->goalArrivals, a->goalsChosen);
        EXPECT_LE(b->goalArrivals, b->goalsChosen);
        goalsA += a->goalsChosen;
        goalsB += b->goalsChosen;
        arrivalsA += a->goalArrivals;
        arrivalsB += b->goalArrivals;
    }
    EXPECT_GT(goalsA, 0u);
    EXPECT_GE(goalsA, 2 * goalsB) << goalsA << " goals at A, " << goalsB << " at B";
    EXPECT_GT(arrivalsA, arrivalsB);
}

// I3: after a capybara, a guest who has not seen the meerkats mostly heads for them.
TEST_F(ZooSimChoice, NoveltySendsGuestsToNewSpecies)
{
    uint32_t afterCapybara = 0;
    uint32_t toMeerkat = 0;
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        PenIds pens;
        const auto& trace = traced(kVarietyScenario, pens, seed).trace;
        ASSERT_TRUE(pens.c.has_value());
        RecordProperty("seed" + std::to_string(seed),
                       std::to_string(trace.goalsAfterCapybaraToMeerkat) + " of " + std::to_string(trace.goalsAfterCapybara));
        afterCapybara += trace.goalsAfterCapybara;
        toMeerkat += trace.goalsAfterCapybaraToMeerkat;
    }
    ASSERT_GT(afterCapybara, 0u);
    EXPECT_GE(static_cast<double>(toMeerkat) / afterCapybara, kMinMeerkatShare) << toMeerkat << " of " << afterCapybara;
}

// I4: a pen in full habitat rates higher than one left without water.
TEST_F(ZooSimChoice, RatingFollowsWelfare)
{
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        const auto good = run("scripted:m5-capybara", kRunDays, {}, seed);
        const auto dry = run("scripted:m4-no-water", kRunDays, {}, seed);
        RecordProperty("seed" + std::to_string(seed),
                       "points " + std::to_string(good.final.zooRatingPoints) + "/" + std::to_string(dry.final.zooRatingPoints)
                           + ", rating " + std::to_string(good.final.parkRating) + "/" + std::to_string(dry.final.parkRating));
        EXPECT_GE(good.final.zooRatingPoints, dry.final.zooRatingPoints + kMinRatingGain);
        EXPECT_GT(good.final.parkRating, dry.final.parkRating);
        ASSERT_FALSE(good.daily.empty());
        EXPECT_EQ(good.daily.back().zooRatingPoints, good.final.zooRatingPoints);
    }
}

// I5: donations are exactly what viewers paid as their views ended, and nothing without boxes.
TEST_F(ZooSimChoice, DonationsMatchViewPayments)
{
    for (const auto seed : kSeeds)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        PenIds pens;
        const auto& [result, trace] = traced(kChoiceScenario, pens, seed);
        RecordProperty("seed" + std::to_string(seed), std::to_string(result.final.donations));
        EXPECT_GT(result.final.donations, 0);
        EXPECT_EQ(result.final.donations, trace.viewEndPayments);
        EXPECT_EQ(trace.otherPayments, 0);
        ASSERT_FALSE(result.daily.empty());
        EXPECT_EQ(result.daily.back().donations, result.final.donations);
    }
    const auto noBoxes = run(kChoiceScenario, 10, { { "donationBoxes", "0" } });
    EXPECT_EQ(noBoxes.final.donations, 0);
}

// goals=0 turns choice off: nobody picks a pen, but guests still see them by chance.
TEST_F(ZooSimChoice, GoalsOffMeansNoGoals)
{
    const auto result = run(kChoiceScenario, 10, { { "goals", "0" } });
    uint32_t chosen = 0;
    uint32_t views = 0;
    for (const auto& pen : result.final.enclosures)
    {
        chosen += pen.goalsChosen;
        views += pen.views;
    }
    EXPECT_EQ(chosen, 0u);
    EXPECT_EQ(result.final.activeGoals, 0u);
    EXPECT_GT(views, 0u);
    EXPECT_TRUE(context->GetSimModules().attractions().viewGoalsEnabled()) << "the run restores the setting";
}

// I6: the same seed gives the same bytes, and a reload mid-run continues with goals and history intact.
TEST_F(ZooSimChoice, DeterministicAndReloadable)
{
    PenIds pens;
    const auto first = ZooSimStatsToString(traced(kChoiceScenario, pens).result);
    const auto second = ZooSimStatsToString(run(kChoiceScenario, kRunDays));
    EXPECT_EQ(first, second);

    run(kChoiceScenario, 10);
    auto& zoo = GetZooState(gameState());
    for (uint32_t i = 0; i < Sim::kAttractionGoalTimeoutTicks && zoo.attractionGoals.entries().empty(); i++)
        tick(1);
    ASSERT_FALSE(zoo.attractionGoals.entries().empty());
    ASSERT_FALSE(zoo.viewHistory.records().empty());

    MemoryStream saved;
    ParkFileExporter().Export(gameState(), saved, kParkFileNetCompressionLevel);
    constexpr uint32_t kTicksAfterSave = 2048;
    tick(kTicksAfterSave);
    const auto straightEntities = gameState().entities.getAllEntitiesChecksum().raw;
    const auto straightGoals = zoo.attractionGoals;
    const auto straightHistory = zoo.viewHistory;
    const auto straightCash = gameState().park.cash;

    saved.SetPosition(0);
    ASSERT_TRUE(context->LoadParkFromStream(&saved, ""));
    tick(kTicksAfterSave);

    auto& reloaded = GetZooState(gameState());
    EXPECT_EQ(gameState().entities.getAllEntitiesChecksum().raw, straightEntities);
    EXPECT_EQ(reloaded.attractionGoals, straightGoals);
    EXPECT_EQ(reloaded.viewHistory, straightHistory);
    EXPECT_EQ(gameState().park.cash, straightCash);
}
