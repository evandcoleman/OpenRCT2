/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooSim.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../Version.h"
#include "../../config/Config.h"
#include "../../core/Json.hpp"
#include "../../entity/EntityList.h"
#include "../../object/ObjectManager.h"
#include "../../park/ParkFile.h"
#include "../../scenario/Scenario.h"
#include "../../sim/SimModule.h"
#include "../ZooModule.h"
#include "../ZooState.h"
#include "../entity/Animal.h"
#include "ScriptedParkBuilder.h"
#include "Scenarios.h"

#include <charconv>
#include <exception>
#include <limits>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr int32_t kSchemaVersion = 1;
        // A day is 528-546 ticks; the cap only guards against a stalled date.
        constexpr uint32_t kMaxTicksPerDay = 1024;
        constexpr size_t kMaxReportedViolations = 10;

        // What the --set overrides resolve to.
        struct ResolvedOverrides
        {
            ScenarioOptions scenario;
            std::optional<uint32_t> viewAttemptChance;
            std::optional<bool> viewGoals;
            PlayerStrategy player{ PlayerStrategy::doNothing };
            std::optional<bool> earlyCompletion;
            bool breeding{ true }; // false holds every pen's breeding switch off for the whole run
            std::optional<bool> care; // M11: false skips the daily care pass for the run (D-2119)
        };

        constexpr uint8_t kMaxIllnessBoost = 64;

        // splitmix64: spreads small consecutive seeds over the whole RNG state space.
        uint32_t SplitMix(uint64_t value)
        {
            value += 0x9E3779B97F4A7C15ull;
            value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
            value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
            return static_cast<uint32_t>(value ^ (value >> 31));
        }

        void SeedRandom(uint64_t seed)
        {
            ScenarioRandSeed(SplitMix(seed), SplitMix(seed + 1));
        }

        template<typename T>
        std::optional<T> ParseNumber(std::string_view text, T max = std::numeric_limits<T>::max())
        {
            T value{};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size() || value > max)
                return std::nullopt;
            return value;
        }

        // Applies one key=value; returns an error message, empty on success.
        std::string ApplyOverride(ResolvedOverrides& out, std::string_view key, std::string_view value, bool isScripted)
        {
            const bool isScenarioKey = key == "animals" || key == "keepers" || key == "entranceFee" || key == "troughs"
                || key == "enrichment" || key == "penSize" || key == "openPen" || key == "foliage" || key == "ponds"
                || key == "weakPanel" || key == "gate" || key == "donationBoxes" || key == "parkOpen" || key == "vets"
                || key == "breach";
            if (isScenarioKey && !isScripted)
                return "--set " + std::string(key) + " only applies to scripted parks";

            constexpr uint32_t kMaxAnimals = 100;
            constexpr uint32_t kMaxKeepers = 20;
            if (key == "animals")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxAnimals);
                out.scenario.animals = n.value_or(0);
                return n ? "" : "animals must be 0-" + std::to_string(kMaxAnimals);
            }
            if (key == "keepers")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxKeepers);
                out.scenario.keepers = n.value_or(0);
                return n ? "" : "keepers must be 0-" + std::to_string(kMaxKeepers);
            }
            if (key == "vets")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxKeepers);
                out.scenario.vets = n.value_or(0);
                return n ? "" : "vets must be 0-" + std::to_string(kMaxKeepers);
            }
            if (key == "breach")
            {
                // "from..to": the panel comes out at the start of run day `from` and goes back at the start of `to`;
                // "from.." leaves it out.
                const auto dots = value.find("..");
                const auto from = dots == std::string_view::npos ? std::nullopt : ParseNumber<uint32_t>(value.substr(0, dots));
                const auto toText = dots == std::string_view::npos ? std::string_view{} : value.substr(dots + 2);
                const auto to = toText.empty() ? std::optional<uint32_t>(0) : ParseNumber<uint32_t>(toText);
                const bool valid = from && to && *from >= 1 && (*to == 0 || *to > *from);
                out.scenario.breachFromDay = valid ? *from : 0;
                out.scenario.breachToDay = valid ? *to : 0;
                return valid ? "" : "breach must be from..to or from.., run days with 1 <= from < to";
            }
            if (key == "illnessBoost")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxIllnessBoost);
                out.scenario.illnessBoost = static_cast<uint8_t>(n.value_or(1));
                return n && *n >= 1 ? "" : "illnessBoost must be 1-" + std::to_string(kMaxIllnessBoost);
            }
            if (key == "entranceFee")
            {
                const auto n = ParseNumber<int64_t>(value, 999.00_GBP);
                out.scenario.entranceFee = n.value_or(0);
                return n && *n >= 0 ? "" : "entranceFee must be raw money (10 = £1), 0-9990";
            }
            if (key == "troughs" || key == "enrichment")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxPenItems);
                (key == "troughs" ? out.scenario.troughs : out.scenario.enrichmentItems) = n.value_or(0);
                return n ? "" : std::string(key) + " must be 0-" + std::to_string(kMaxPenItems);
            }
            if (key == "penSize")
            {
                const auto n = ParseNumber<uint32_t>(value, kMaxPenSize);
                out.scenario.penSize = n.value_or(kMaxPenSize);
                return n && *n >= kMinPenSize ? ""
                                              : "penSize must be " + std::to_string(kMinPenSize) + "-" + std::to_string(kMaxPenSize);
            }
            if (key == "openPen")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                out.scenario.openPen = n.value_or(0) == 1;
                return n ? "" : "openPen must be 0 or 1";
            }
            if (key == "foliage" || key == "ponds")
            {
                const auto max = key == "foliage" ? kMaxFoliageItems : kMaxPonds;
                const auto n = ParseNumber<uint32_t>(value, max);
                (key == "foliage" ? out.scenario.foliageItems : out.scenario.ponds) = n.value_or(0);
                return n ? "" : std::string(key) + " must be 0-" + std::to_string(max);
            }
            if (key == "care")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                out.care = n.value_or(1) == 1;
                return n ? "" : "care must be 0 or 1";
            }
            if (key == "parkOpen" || key == "breeding")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                (key == "parkOpen" ? out.scenario.parkOpen : out.breeding) = n.value_or(1) == 1;
                return n ? "" : std::string(key) + " must be 0 or 1";
            }
            if (key == "weakPanel" || key == "gate" || key == "donationBoxes")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                auto& flag = key == "gate" ? out.scenario.gate
                                           : (key == "weakPanel" ? out.scenario.weakPanel : out.scenario.donationBoxes);
                flag = n.value_or(0) == 1;
                return n ? "" : std::string(key) + " must be 0 or 1";
            }
            if (key == "goals")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                out.viewGoals = n.value_or(1) == 1;
                return n ? "" : "goals must be 0 or 1";
            }
            if (key == "player")
            {
                if (value == "generic")
                {
                    out.player = PlayerStrategy::generic;
                    return "";
                }
                const auto n = ParseNumber<uint8_t>(value, static_cast<uint8_t>(PlayerStrategy::medium));
                out.player = static_cast<PlayerStrategy>(n.value_or(0));
                return n ? "" : "player must be 0 (do nothing), 1 (competent), 2 (medium) or generic";
            }
            if (key == "earlyCompletion")
            {
                const auto n = ParseNumber<uint32_t>(value, 1);
                out.earlyCompletion = n.value_or(0) == 1;
                return n ? "" : "earlyCompletion must be 0 or 1";
            }
            if (key == "viewAttemptChance")
            {
                const auto n = ParseNumber<uint32_t>(value, Sim::AttractionRegistry::kViewAttemptAlways);
                out.viewAttemptChance = n;
                return n ? "" : "viewAttemptChance must be 0-65536 (out of 65536)";
            }
            return "unknown --set key: " + std::string(key);
        }

        // Builds the scripted park or loads the .park file into the context's game state.
        std::string PreparePark(IContext& context, const ZooSimConfig& config, const ScenarioOptions& options)
        {
            const std::string_view source = config.source;
            if (!source.starts_with(kScriptedParkPrefix))
            {
                if (!context.LoadParkFromFile(config.source, false, config.asScenario))
                    return "could not load park: " + config.source;
                return {};
            }
            if (config.asScenario)
                return "--scenario only applies to .park files";
            const auto* scenario = FindScriptedScenario(source.substr(kScriptedParkPrefix.size()));
            if (scenario == nullptr)
                return "unknown scripted park: " + config.source;
            // Seed before building too: hiring auto-positions staff with ScenarioRand.
            SeedRandom(config.seed);
            const auto built = scenario->build(getGameState(), context, options);
            return built.success ? std::string{} : "building " + config.source + " failed: " + built.error;
        }

        // `breeding=0`: every pen's switch off, as a player would set it (a pen found later starts on, D-1910).
        void HoldBreedingOff(GameState_t& gameState)
        {
            auto& registry = GetZooState(gameState).enclosures;
            for (const auto& enclosure : registry.all())
            {
                if (enclosure.breedingAllowed)
                    registry.setBreedingAllowed(enclosure.id, false);
            }
        }

        // Ticks until the date's day changes; returns the ticks run, 0 if the date stalled.
        uint32_t TickOneDay(GameState_t& gameState, const ZooSimConfig& config, bool breeding, ZooSimResult& result)
        {
            const auto startDay = gameState.date.GetDay();
            const auto startMonth = gameState.date.GetMonthsElapsed();
            uint32_t ticks = 0;
            while (gameState.date.GetDay() == startDay && gameState.date.GetMonthsElapsed() == startMonth)
            {
                if (++ticks > kMaxTicksPerDay)
                    return 0;
                gameStateUpdateLogic();
                if (!breeding)
                    HoldBreedingOff(gameState);
                if (config.traceSink)
                    config.traceSink(gameState);
                if (!config.check)
                    continue;
                if (auto violation = CheckAnimalsHoused(gameState))
                {
                    if (result.violations.size() < kMaxReportedViolations)
                        result.violations.push_back("tick " + std::to_string(gameState.currentTicks) + ": " + *violation);
                    result.violationCount++;
                }
            }
            return ticks;
        }

        std::string SavePark(GameState_t& gameState, const std::string& path)
        {
            try
            {
                // Like an ordinary save, objects are referenced by id, not embedded (zoo objects are
                // folders, not .parkobj files, and embedding logs a warning per object to stdout).
                ParkFileExporter exporter;
                exporter.Export(gameState, path, kParkFileSaveCompressionLevel);
                return {};
            }
            catch (const std::exception& e)
            {
                return "could not save park to " + path + ": " + e.what();
            }
        }

        // Restores the registry's view chance and goal switch when a run that overrode them ends.
        class AttractionSettingsScope
        {
        public:
            AttractionSettingsScope(Sim::AttractionRegistry& attractions, const ResolvedOverrides& overrides)
                : _attractions(attractions)
                , _previousChance(attractions.viewAttemptChance())
                , _previousGoals(attractions.viewGoalsEnabled())
            {
                if (overrides.viewAttemptChance)
                    _attractions.setViewAttemptChance(*overrides.viewAttemptChance);
                if (overrides.viewGoals)
                    _attractions.setViewGoalsEnabled(*overrides.viewGoals);
            }
            ~AttractionSettingsScope()
            {
                _attractions.setViewAttemptChance(_previousChance);
                _attractions.setViewGoalsEnabled(_previousGoals);
            }
            AttractionSettingsScope(const AttractionSettingsScope&) = delete;
            AttractionSettingsScope& operator=(const AttractionSettingsScope&) = delete;

        private:
            Sim::AttractionRegistry& _attractions;
            uint32_t _previousChance;
            bool _previousGoals;
        };

        // Sets the zoo module's care settings for one run (`--set care=0`, `illnessBoost=8`), then restores them. No
        // zoo module, no-op.
        class CareSettingsScope
        {
        public:
            CareSettingsScope(Sim::SimModuleRegistry& modules, std::optional<bool> enabled, uint8_t illnessBoost)
                : _module(dynamic_cast<ZooModule*>(modules.find(ZooModule::kId)))
            {
                if (_module == nullptr)
                    return;
                _previous = _module->careSettings();
                _module->setCareSettings({ .enabled = enabled.value_or(_previous.enabled), .illnessBoost = illnessBoost });
            }
            ~CareSettingsScope()
            {
                if (_module != nullptr)
                    _module->setCareSettings(_previous);
            }
            CareSettingsScope(const CareSettingsScope&) = delete;
            CareSettingsScope& operator=(const CareSettingsScope&) = delete;

        private:
            ZooModule* _module;
            ZooModule::CareSettings _previous;
        };

        // Sets the early-completion option for one run (`--set earlyCompletion=1`), then restores it.
        class EarlyCompletionScope
        {
        public:
            explicit EarlyCompletionScope(std::optional<bool> value)
                : _previous(Config::Get().general.allowEarlyCompletion)
            {
                if (value)
                    Config::Get().general.allowEarlyCompletion = *value;
            }
            ~EarlyCompletionScope()
            {
                Config::Get().general.allowEarlyCompletion = _previous;
            }
            EarlyCompletionScope(const EarlyCompletionScope&) = delete;
            EarlyCompletionScope& operator=(const EarlyCompletionScope&) = delete;

        private:
            bool _previous;
        };

        // The steps to play: the config's own, else the park's player for the strategy `player=1|2|generic` asks for.
        std::optional<ScenarioPlayer> ResolvePlayer(
            const ZooSimConfig& config, PlayerStrategy strategy, const GameState_t& gameState, std::string& error)
        {
            if (!config.player.empty())
                return config.player;
            if (strategy == PlayerStrategy::doNothing)
                return ScenarioPlayer{};
            auto found = config.playerLookup ? config.playerLookup(gameState, strategy) : std::nullopt;
            if (!found)
                error = "player="
                    + (strategy == PlayerStrategy::generic ? std::string("generic") : std::to_string(static_cast<int>(strategy)))
                    + ": no scripted player for " + config.source;
            return found;
        }

        // Plays every step that is ready, in order, on `day`; returns an error naming a failed step.
        std::string PlayReadySteps(
            IContext& context, GameState_t& gameState, const ScenarioPlayer& player, size_t& next, uint32_t day,
            std::vector<ZooSimPlayerStepRun>& runs)
        {
            for (; next < player.size(); next++)
            {
                const auto& step = player[next];
                if (step.ready && !step.ready(gameState))
                    break;
                ScriptedParkBuilder builder(gameState, context, ScriptedParkBuilder::Mode::attach);
                if (step.act)
                    step.act(builder);
                if (const auto played = builder.finish(); !played.success)
                    return "player step '" + step.name + "' failed on day " + std::to_string(day) + ": " + played.error;
                runs.push_back({ step.name, day });
                if (step.repeats)
                    break; // again on a later day; the steps after it never play
            }
            return {};
        }

        // The scenario events due on `day` (M11's breach and repair), through game actions.
        std::string PlayScenarioEvents(
            IContext& context, GameState_t& gameState, const std::vector<ScenarioEvent>& events, uint32_t day)
        {
            for (const auto& event : events)
            {
                if (event.day != day)
                    continue;
                ScriptedParkBuilder builder(gameState, context, ScriptedParkBuilder::Mode::attach);
                event.act(builder);
                if (const auto played = builder.finish(); !played.success)
                    return "scenario event '" + event.name + "' failed on day " + std::to_string(day) + ": " + played.error;
            }
            return {};
        }

        json_t OptionalToJson(const auto& value)
        {
            return value ? json_t(*value) : json_t(nullptr);
        }
    } // namespace

    namespace
    {
        json_t SpeciesHabitatToJson(const std::vector<ZooSimSpeciesHabitatRow>& rows)
        {
            auto out = json_t::array();
            for (const auto& row : rows)
            {
                out.push_back({ { "species", row.species },
                                { "animals", row.animals },
                                { "habitat", row.habitat },
                                { "surface", row.surface },
                                { "foliage", row.foliage },
                                { "water", row.water },
                                { "social", row.social } });
            }
            return out;
        }
    } // namespace

    const std::vector<std::pair<std::string_view, std::string_view>>& ZooSimOverrideKeys()
    {
        static const std::vector<std::pair<std::string_view, std::string_view>> keys{
            { "animals", "scripted parks: number of animals placed" },
            { "keepers", "scripted parks: number of zookeepers hired" },
            { "vets", "scripted parks: number of vets hired" },
            { "breach", "scripted single-pen parks: from..to (or from.. for good), the west middle panel is out from run day from to day to" },
            { "illnessBoost", "multiplies every illness chance for the run (1-64, default 1; the m11-sick parks use 8)" },
            { "entranceFee", "scripted parks: entrance fee, raw money (10 = £1)" },
            { "troughs", "scripted parks: water troughs in the pen (0-2)" },
            { "enrichment", "scripted parks: enrichment logs in the pen (0-2)" },
            { "penSize", "scripted parks: pen side length in tiles (2-32)" },
            { "openPen", "scripted parks: 1 removes a fence panel after the animals are in" },
            { "foliage", "scripted parks: foliage scenery items spread over the pen (0-81)" },
            { "ponds", "scripted parks: flooded tiles inside the pen (0-7)" },
            { "weakPanel", "scripted parks: 1 swaps a fence panel for wood (strength 1) after the animals are in" },
            { "gate", "scripted parks: 1 makes the east middle fence panel a gate onto the path" },
            { "donationBoxes", "scripted parks: 1 puts a donation box on every path tile facing a pen (m6 parks)" },
            { "parkOpen", "scripted parks: 0 keeps the park closed to guests (default 1)" },
            { "breeding", "0 switches breeding off in every pen for the whole run (default 1)" },
            { "care", "0 skips the daily care pass (no illness or injury) for the whole run (default 1)" },
            { "viewAttemptChance", "chance a guest at a view edge stops to look, out of 65536" },
            { "goals", "0: guests never choose a pen to visit and see pens only by chance (default 1)" },
            { "player", "0 does nothing (default); starter scenarios: 1 plays the competent player, 2 the medium one; generic: the auto-player, any zoo park" },
            { "earlyCompletion", "1 decides the objective as soon as it is met (the game option)" },
        };
        return keys;
    }

    ZooSimResult RunZooSim(IContext& context, const ZooSimConfig& config)
    {
        ZooSimResult result;
        result.meta = { config.source, config.seed, config.days, 0, gVersionInfoFull };
        const auto fail = [&result](std::string error) {
            result.error = std::move(error);
            return result;
        };
        if (config.sampleEveryDays == 0)
            return fail("sample interval must be at least one day");

        const bool isScripted = std::string_view(config.source).starts_with(kScriptedParkPrefix);
        ResolvedOverrides overrides;
        if (isScripted)
        {
            const auto* scenario = FindScriptedScenario(std::string_view(config.source).substr(kScriptedParkPrefix.size()));
            if (scenario == nullptr)
                return fail("unknown scripted park: " + config.source);
            overrides.scenario = scenario->defaults;
        }
        for (const auto& [key, value] : config.overrides)
        {
            if (auto error = ApplyOverride(overrides, key, value, isScripted); !error.empty())
                return fail(error);
        }

        AttractionSettingsScope attractionSettings(context.GetSimModules().attractions(), overrides);
        const EarlyCompletionScope earlyCompletion(overrides.earlyCompletion);
        const CareSettingsScope careSettings(context.GetSimModules(), overrides.care, overrides.scenario.illnessBoost);
        std::vector<ScenarioEvent> events;
        if (isScripted)
        {
            const auto* scenario = FindScriptedScenario(std::string_view(config.source).substr(kScriptedParkPrefix.size()));
            events = ScriptedScenarioEvents(*scenario, overrides.scenario);
            if (overrides.scenario.breachFromDay != 0 && events.empty())
                return fail("--set breach only applies to single-pen parks");
        }
        if (auto error = PreparePark(context, config, overrides.scenario); !error.empty())
            return fail(error);
        // The seed fully determines the run: a loaded park's saved RNG state is overridden.
        SeedRandom(config.seed);

        auto& gameState = getGameState();
        if (!overrides.breeding)
            HoldBreedingOff(gameState);
        std::string playerError;
        const auto player = ResolvePlayer(config, overrides.player, gameState, playerError);
        if (!player)
            return fail(playerError);
        size_t nextStep = 0;
        std::optional<uint32_t> completedDay;
        for (uint32_t day = 1; day <= config.days; day++)
        {
            // The scenario's own events, then the player's steps, play at the start of the day.
            if (auto error = PlayScenarioEvents(context, gameState, events, day); !error.empty())
                return fail(error);
            // Steps play at the start of the day, seeing the state the previous day left.
            if (auto error = PlayReadySteps(context, gameState, *player, nextStep, day, result.playerSteps); !error.empty())
                return fail(error);
            const auto ticks = TickOneDay(gameState, config, overrides.breeding, result);
            if (ticks == 0)
                return fail("the date did not advance on day " + std::to_string(day));
            result.meta.ticks += ticks;
            if (!completedDay && ZooSimObjectiveStatus(gameState) != "undecided")
                completedDay = day;
            if (day % config.sampleEveryDays == 0)
                result.daily.push_back(CaptureZooSimDaySample(gameState, day));
            if (config.stopWhenObjectiveMet && completedDay)
                break;
        }
        result.final = CaptureZooSimSnapshot(gameState);
        result.final.objective.completedDay = completedDay;

        if (config.savePark)
        {
            if (auto error = SavePark(gameState, *config.savePark); !error.empty())
                return fail(error);
        }
        result.success = true;
        return result;
    }

    std::optional<std::string> CheckAnimalsHoused(GameState_t& gameState)
    {
        const auto& registry = GetZooState(gameState).enclosures;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure.IsNull())
                continue;
            const TileCoordsXY tile{ CoordsXY{ animal->x, animal->y } };
            if (registry.findByTile(tile) != animal->enclosure)
            {
                return "animal " + std::to_string(animal->id.ToUnderlying()) + " at tile (" + std::to_string(tile.x) + ", "
                    + std::to_string(tile.y) + ") is outside enclosure " + std::to_string(animal->enclosure.ToUnderlying());
            }
        }
        return std::nullopt;
    }

    namespace
    {
        json_t NeedsToJson(const AnimalNeeds& needs)
        {
            json_t out = json_t::object();
            for (size_t i = 0; i < kAnimalNeedCount; i++)
            {
                const auto need = static_cast<AnimalNeed>(i);
                out[std::string(AnimalNeedName(need))] = needs.get(need);
            }
            return out;
        }

        json_t BreakdownToJson(const WelfareBreakdown& breakdown)
        {
            json_t contributions = json_t::object();
            for (size_t i = 0; i < kAnimalNeedCount; i++)
                contributions[std::string(AnimalNeedName(static_cast<AnimalNeed>(i)))] = breakdown.contributions[i];
            return { { "weightedMean", breakdown.weightedMean },
                     { "cap", breakdown.cap },
                     { "limitingNeed", std::string(AnimalNeedName(breakdown.limitingNeed)) },
                     { "contributions", std::move(contributions) } };
        }

        // null with no animals.
        json_t AverageNeedsToJson(const std::vector<double>& averages)
        {
            if (averages.size() != kAnimalNeedCount)
                return nullptr;
            json_t out = json_t::object();
            for (size_t i = 0; i < kAnimalNeedCount; i++)
                out[std::string(AnimalNeedName(static_cast<AnimalNeed>(i)))] = averages[i];
            return out;
        }
    } // namespace

    json_t ZooSimStatsToJson(const ZooSimResult& result)
    {
        const auto& f = result.final;
        auto animals = json_t::array();
        for (const auto& a : f.animals)
        {
            animals.push_back({ { "id", a.id },
                                { "species", a.species },
                                { "enclosure", OptionalToJson(a.enclosure) },
                                { "state", a.state },
                                { "fullness", a.fullness },
                                { "welfare", a.welfare },
                                { "needs", NeedsToJson(a.needs) },
                                { "welfareBreakdown", BreakdownToJson(a.breakdown) },
                                { "thoughts", a.thoughts },
                                { "sex", OptionalToJson(a.sex) },
                                { "ageDays", OptionalToJson(a.ageDays) },
                                { "stage", a.stage },
                                { "pregnancyDays", OptionalToJson(a.pregnancyDays) },
                                { "condition", a.condition },
                                { "escapedDays", a.escapedDays },
                                { "carer", OptionalToJson(a.carer) } });
        }
        auto enclosures = json_t::array();
        for (const auto& e : f.enclosures)
        {
            enclosures.push_back({ { "id", e.id },
                                   { "tiles", e.tiles },
                                   { "animals", e.animals },
                                   { "foodStock", e.foodStock },
                                   { "views", e.views },
                                   { "avgViewSatisfaction", e.avgViewSatisfaction },
                                   { "avgWelfare", e.avgWelfare },
                                   { "waterTiles", e.waterTiles },
                                   { "troughs", e.troughs },
                                   { "enrichmentItems", e.enrichmentItems },
                                   { "tilesPerAnimal", e.tilesPerAnimal },
                                   { "foliageTiles", e.foliageTiles },
                                   { "species", SpeciesHabitatToJson(e.species) },
                                   { "dung", e.dung },
                                   { "goalsChosen", e.goalsChosen },
                                   { "goalArrivals", e.goalArrivals },
                                   { "guestsFavourite", e.guestsFavourite },
                                   { "capacity", e.capacity },
                                   { "juveniles", e.juveniles },
                                   { "breeding", e.breeding },
                                   { "troughLevels", e.troughLevels } });
        }
        auto staff = json_t::array();
        for (const auto& s : f.staff)
        {
            json_t row{ { "id", s.id }, { "type", s.type } };
            if (s.feedsCompleted)
                row["feedsCompleted"] = *s.feedsCompleted;
            staff.push_back(std::move(row));
        }
        auto awards = json_t::array();
        for (const auto& a : f.awards)
            awards.push_back({ { "type", a.type }, { "monthsLeft", a.monthsLeft } });
        auto playerSteps = json_t::array();
        for (const auto& step : result.playerSteps)
            playerSteps.push_back({ { "step", step.name }, { "day", step.day } });
        auto daily = json_t::array();
        for (const auto& d : result.daily)
        {
            daily.push_back({ { "day", d.day },
                              { "guestsInPark", d.guestsInPark },
                              { "avgHappiness", d.avgHappiness },
                              { "cash", d.cash },
                              { "parkRating", d.parkRating },
                              { "minAnimalFullness", OptionalToJson(d.minAnimalFullness) },
                              { "minAnimalWelfare", OptionalToJson(d.minAnimalWelfare) },
                              { "avgAnimalWelfare", OptionalToJson(d.avgAnimalWelfare) },
                              { "avgAnimalNeeds", AverageNeedsToJson(d.avgAnimalNeeds) },
                              { "unhousedAnimals", d.unhousedAnimals },
                              { "guestsScared", d.guestsScared },
                              { "views", d.views },
                              { "donations", d.donations },
                              { "zooRatingPoints", d.zooRatingPoints },
                              { "objectiveStatus", d.objectiveStatus },
                              { "awards", d.awards },
                              { "animals", d.animals },
                              { "juveniles", d.juveniles },
                              { "pregnant", d.pregnant },
                              { "births", d.births },
                              { "deaths", d.deaths },
                              { "ill", d.ill },
                              { "injured", d.injured },
                              { "emptyTroughs", d.emptyTroughs },
                              { "objectiveProgress", OptionalToJson(d.objectiveProgress) } });
        }
        const auto& m = result.meta;
        return json_t{
            { "schemaVersion", kSchemaVersion },
            { "meta", { { "park", m.park }, { "seed", m.seed }, { "days", m.days }, { "ticks", m.ticks }, { "build", m.build } } },
            { "final",
              { { "date", { { "year", f.year }, { "month", f.month }, { "day", f.day } } },
                { "guestsInPark", f.guestsInPark },
                { "avgHappiness", f.avgHappiness },
                { "cash", f.cash },
                { "parkRating", f.parkRating },
                { "animals", std::move(animals) },
                { "enclosures", std::move(enclosures) },
                { "staff", std::move(staff) },
                { "animalFeedCost", f.animalFeedCost },
                { "guestsScared", f.guestsScared },
                { "donations", f.donations },
                { "zooRatingPoints", f.zooRatingPoints },
                { "activeGoals", f.activeGoals },
                { "objective",
                  { { "type", f.objective.type },
                    { "kind", OptionalToJson(f.objective.kind) },
                    { "status", f.objective.status },
                    { "completedDay", OptionalToJson(f.objective.completedDay) },
                    { "progress", OptionalToJson(f.objective.progress) } } },
                { "awards", std::move(awards) },
                { "research",
                  { { "inventedAnimals", f.research.inventedAnimals },
                    { "uninventedAnimals", f.research.uninventedAnimals } } },
                { "births", f.births },
                { "deaths", f.deaths },
                { "sales", f.sales },
                { "care",
                  { { "illnesses", f.care.illnesses },
                    { "injuries", f.care.injuries },
                    { "treatments", f.care.treatments },
                    { "illnessDeaths", f.care.illnessDeaths },
                    { "recaptures", f.care.recaptures },
                    { "escapeesRemoved", f.care.escapeesRemoved } } } } },
            { "daily", std::move(daily) },
            { "player", std::move(playerSteps) },
        };
    }

    std::string ZooSimStatsToString(const ZooSimResult& result)
    {
        // nlohmann's default object is a std::map, so keys come out sorted.
        return ZooSimStatsToJson(result).dump(2) + "\n";
    }
} // namespace OpenRCT2::Zoo
