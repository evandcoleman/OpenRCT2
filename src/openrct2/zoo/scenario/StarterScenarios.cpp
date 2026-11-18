/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "StarterScenarios.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/FileStream.h"
#include "../../core/Path.hpp"
#include "../../management/Research.h"
#include "../../object/ObjectManager.h"
#include "../../park/ParkFile.h"
#include "../../scenario/Scenario.h"
#include "../../scenario/ScenarioCategory.h"
#include "../harness/Scenarios.h"
#include "../research/AnimalResearch.h"
#include "../welfare/Welfare.h"

#include <algorithm>
#include <array>
#include <exception>
#include <functional>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // ---- Names and descriptions: planner placeholders, kept here and nowhere else. ----
        constexpr std::string_view kWillowMeadowName = "Willow Meadow";
        constexpr std::string_view kWillowMeadowDetails
            = "A small meadow zoo with one capybara pen. Build it up to ten animals in their enclosures by the end of "
              "October, Year 1.";
        constexpr std::string_view kBrambleHillName = "Bramble Hill";
        constexpr std::string_view kBrambleHillDetails
            = "Capybaras and meerkats already live here. Fund research to bring in new species and house four of them "
              "by the end of October, Year 2.";
        constexpr std::string_view kOldQuarryName = "Old Quarry";
        constexpr std::string_view kOldQuarryDetails
            = "You have inherited a neglected zoo in an old quarry: dry pens, bare ground, dung and a broken fence. "
              "Keep twelve animals well enough to average 75% welfare by the end of October, Year 2.";

        constexpr std::string_view kCapybara = "zoo.animal.capybara";
        constexpr std::string_view kMeerkat = "zoo.animal.meerkat";
        constexpr std::string_view kFlamingo = "zoo.animal.flamingo";
        constexpr std::string_view kZebra = "zoo.animal.zebra";
        constexpr std::string_view kTortoise = "zoo.animal.giant_tortoise";

        // ---- The shared spine park: the M6 layout, with six 4x4 pen slots off the spine. ----
        constexpr int32_t kMapSize = 32;
        constexpr uint8_t kLandHeight = 14;
        constexpr int32_t kSpineY = 16;
        constexpr int32_t kPenSide = 4;
        constexpr TileCoordsXY kSpineStart{ 4, kSpineY };
        constexpr TileCoordsXY kSpineEnd{ 25, kSpineY };
        // North slots sit above the spine, south slots below it, in three columns.
        constexpr std::array<TileCoordsXY, 6> kPenSlots{ {
            { 8, 12 },
            { 8, 17 },
            { 14, 12 },
            { 14, 17 },
            { 20, 12 },
            { 20, 17 },
        } };
        // The fixed RNG state a committed scenario is saved with (loading as a scenario reseeds it anyway).
        constexpr uint32_t kSaveSeed0 = 0x5EED0001;
        constexpr uint32_t kSaveSeed1 = 0x5EED0002;

        // A species' full habitat in a 4x4 pen (data/zoo/objects/zoo.animal.*: surface, foliage density, water,
        // enrichment), and the most animals its space allows there.
        PenSpec FullPen(std::string_view species, uint32_t animals)
        {
            if (species == kMeerkat)
                return { species, animals, 1, 2, 2, 0, kSandSurfaceObject };
            if (species == kFlamingo)
                return { species, animals, 0, 0, 2, 2, kSandSurfaceObject };
            if (species == kZebra)
                return { species, animals, 1, 1, 4, 0, {} };
            if (species == kTortoise)
                return { species, animals, 1, 1, 5, 0, {} };
            return { species, animals, 1, 1, 7, 1, {} }; // capybara
        }

        std::string_view FenceFor(std::string_view species)
        {
            return species == kZebra || species == kTortoise ? kSteelFenceObject : kWoodFenceObject;
        }

        void Pen(ScriptedParkBuilder& builder, size_t slot, const PenSpec& spec)
        {
            BuildSpinePen(builder, kPenSlots[slot], kPenSide, kSpineY, spec, FenceFor(spec.species));
        }

        PenLayout SlotLayout(size_t slot, const PenSpec& spec)
        {
            const auto& min = kPenSlots[slot];
            const bool isNorth = min.y < kSpineY;
            return LayOutPen(min, kPenSide, spec, TileCoordsXY{ min.x, isNorth ? min.y + kPenSide - 1 : min.y });
        }

        ObjectEntryIndex SpeciesIndex(std::string_view id)
        {
            return GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(id);
        }

        bool Researched(const GameState_t& gameState, std::string_view species)
        {
            const auto index = SpeciesIndex(species);
            return index != kObjectEntryIndexNull && IsSpeciesResearched(gameState, index);
        }

        PlayerStep Step(std::string name, std::function<void(ScriptedParkBuilder&)> act)
        {
            return PlayerStep{ std::move(name), nullptr, std::move(act) };
        }

        PlayerStep StepWhen(
            std::string name, std::function<bool(const GameState_t&)> ready, std::function<void(ScriptedParkBuilder&)> act)
        {
            return PlayerStep{ std::move(name), std::move(ready), std::move(act) };
        }

        // ---- S1 Willow Meadow (beginner) ----
        constexpr uint32_t kS1Capybaras = 3;
        constexpr uint32_t kS1Meerkats = 6;

        constexpr std::array kS1Invented{ kCapybara, kMeerkat };
        constexpr std::array kS1Uninvented{ kFlamingo, kTortoise, kZebra };

        void BuildWillowMeadow(ScriptedParkBuilder& builder)
        {
            Pen(builder, 0, FullPen(kCapybara, kS1Capybaras));
            builder.zookeeper();
        }

        // Each player hires a vet first: from M11 animals fall ill and die untreated before the objective's deadline
        // (D-2114).
        ScenarioPlayer WillowMeadowPlayer()
        {
            return {
                Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                Step("hire a second keeper", [](ScriptedParkBuilder& b) { b.zookeeper(); }),
                Step("build a meerkat pen", [](ScriptedParkBuilder& b) { Pen(b, 1, FullPen(kMeerkat, kS1Meerkats)); }),
                Step("add a capybara",
                     [](ScriptedParkBuilder& b) { PlaceAnimals(b, SlotLayout(0, FullPen(kCapybara, 0)), kS1Capybaras, 1, kCapybara); }),
            };
        }

        // ---- S2 Bramble Hill (challenging) ----
        constexpr std::array kS2Invented{ kCapybara, kMeerkat, kFlamingo };
        constexpr std::array kS2Uninvented{ kZebra, kTortoise };

        void BuildBrambleHill(ScriptedParkBuilder& builder)
        {
            Pen(builder, 0, FullPen(kCapybara, 3));
            Pen(builder, 1, FullPen(kMeerkat, 4));
            builder.zookeeper().zookeeper();
        }

        ScenarioPlayer BrambleHillPlayer()
        {
            return {
                Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                Step("fund research", [](ScriptedParkBuilder& b) { b.researchFunding(RESEARCH_FUNDING_MAXIMUM); }),
                Step("build a flamingo pen", [](ScriptedParkBuilder& b) { Pen(b, 2, FullPen(kFlamingo, 3)); }),
                Step("hire a third keeper", [](ScriptedParkBuilder& b) { b.zookeeper(); }),
                StepWhen(
                    "build a zebra pen", [](const GameState_t& gs) { return Researched(gs, kZebra); },
                    [](ScriptedParkBuilder& b) { Pen(b, 3, FullPen(kZebra, 2)); }),
            };
        }

        // ---- S3 Old Quarry (expert) ----
        // Three bare pens: grass, no water, no foliage or enrichment, dung lying about, and a wood panel in the
        // zebras' steel fence that they walk through.
        constexpr size_t kS3CapybaraSlot = 0;
        constexpr size_t kS3MeerkatSlot = 1;
        constexpr size_t kS3ZebraSlot = 2;
        constexpr uint32_t kS3Meerkats = 4;
        constexpr AnimalNeeds kS3Condition{ 90, 70, 255, 60, 180, 50, 255 };

        TileCoordsXY S3WeakPanelTile()
        {
            const auto& min = kPenSlots[kS3ZebraSlot];
            return { min.x, min.y + 1 }; // west column, second row: off the gate
        }

        constexpr std::array kS3Invented{ kCapybara, kMeerkat, kZebra };
        constexpr std::array kS3Uninvented{ kFlamingo, kTortoise };

        void BuildOldQuarry(ScriptedParkBuilder& builder)
        {
            Pen(builder, kS3CapybaraSlot, PenSpec{ kCapybara, 4 });
            Pen(builder, kS3MeerkatSlot, PenSpec{ kMeerkat, kS3Meerkats });
            Pen(builder, kS3ZebraSlot, PenSpec{ kZebra, 2 });
            const auto weak = S3WeakPanelTile();
            builder.removeFence(weak, 0).fence(weak, 0, kWoodFenceObject);
            const std::array<std::pair<size_t, std::string_view>, 3> pens{ {
                { kS3CapybaraSlot, kCapybara },
                { kS3MeerkatSlot, kMeerkat },
                { kS3ZebraSlot, kZebra },
            } };
            for (const auto& [slot, species] : pens)
            {
                const auto& min = kPenSlots[slot];
                builder.dung({ min.x + 1, min.y + 1 }, species).dung({ min.x + 2, min.y + 2 }, species);
            }
            // Hungry, thirsty, bored and out of place, though healthy enough.
            builder.animalCondition(kS3Condition).zookeeper();
        }

        // Puts a species' missing habitat into an existing bare pen (the fence and animals stay).
        void FurnishPen(ScriptedParkBuilder& builder, size_t slot, std::string_view species)
        {
            PlaceHabitat(builder, SlotLayout(slot, FullPen(species, 0)), FullPen(species, 0).surface);
        }

        ScenarioPlayer OldQuarryPlayer()
        {
            return {
                Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                Step("mend the zebra fence",
                     [](ScriptedParkBuilder& b) {
                         const auto weak = S3WeakPanelTile();
                         b.removeFence(weak, 0).fence(weak, 0, kSteelFenceObject);
                     }),
                Step("hire two keepers", [](ScriptedParkBuilder& b) { b.zookeeper().zookeeper(); }),
                Step("furnish the capybara pen", [](ScriptedParkBuilder& b) { FurnishPen(b, kS3CapybaraSlot, kCapybara); }),
                Step("furnish the meerkat pen", [](ScriptedParkBuilder& b) { FurnishPen(b, kS3MeerkatSlot, kMeerkat); }),
                Step("furnish the zebra pen", [](ScriptedParkBuilder& b) { FurnishPen(b, kS3ZebraSlot, kZebra); }),
                Step("add two meerkats",
                     [](ScriptedParkBuilder& b) {
                         PlaceAnimals(b, SlotLayout(kS3MeerkatSlot, FullPen(kMeerkat, 0)), kS3Meerkats, 2, kMeerkat);
                     }),
            };
        }

        // ---- The table ----
        constexpr uint8_t kS3Welfare = 192; // 75% of 255

        const std::array kStarterScenarios{
            StarterScenario{ "willow-meadow", kWillowMeadowName, kWillowMeadowDetails, Scenario::Category::beginner,
                             ZooObjectiveSpec{ ZooObjectiveKind::animalsBy, 1, 10, 0 }, 12000.00_GBP, 0.00_GBP,
                             10000.00_GBP, kS1Invented, kS1Uninvented, RESEARCH_FUNDING_NORMAL, BuildWillowMeadow,
                             WillowMeadowPlayer },
            StarterScenario{ "bramble-hill", kBrambleHillName, kBrambleHillDetails, Scenario::Category::challenging,
                             ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 2, 4, 0 }, 15000.00_GBP, 5000.00_GBP,
                             15000.00_GBP, kS2Invented, kS2Uninvented, RESEARCH_FUNDING_NORMAL, BuildBrambleHill,
                             BrambleHillPlayer },
            // Low cash and most of the loan already taken.
            StarterScenario{ "old-quarry", kOldQuarryName, kOldQuarryDetails, Scenario::Category::expert,
                             ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 2, 12, kS3Welfare }, 2500.00_GBP,
                             8000.00_GBP, 10000.00_GBP, kS3Invented, kS3Uninvented, RESEARCH_FUNDING_MINIMUM,
                             BuildOldQuarry, OldQuarryPlayer },
        };
    } // namespace

    std::span<const StarterScenario> StarterScenarios()
    {
        return kStarterScenarios;
    }

    const StarterScenario* FindStarterScenario(std::string_view id)
    {
        const auto it = std::find_if(
            kStarterScenarios.begin(), kStarterScenarios.end(), [id](const StarterScenario& s) { return s.id == id; });
        return it == kStarterScenarios.end() ? nullptr : &*it;
    }

    const StarterScenario* FindStarterScenarioFor(const GameState_t& gameState)
    {
        const auto& name = gameState.scenarioOptions.name;
        const auto it = std::find_if(kStarterScenarios.begin(), kStarterScenarios.end(), [&name](const StarterScenario& s) {
            return s.name == name;
        });
        return it == kStarterScenarios.end() ? nullptr : &*it;
    }

    std::optional<ScenarioPlayer> FindStarterScenarioPlayer(const GameState_t& gameState)
    {
        const auto* scenario = FindStarterScenarioFor(gameState);
        if (scenario == nullptr)
            return std::nullopt;
        return scenario->player();
    }

    ScriptedParkResult BuildStarterScenario(GameState_t& gameState, IContext& context, const StarterScenario& scenario)
    {
        // Hiring places keepers with ScenarioRand.
        ScenarioRandSeed(kSaveSeed0, kSaveSeed1);
        ScriptedParkBuilder builder(gameState, context);
        builder.map(kMapSize, kMapSize)
            .flatLand(kLandHeight)
            .ownAll()
            .unown({ 1, kSpineY }, { 2, kSpineY })
            .parkEntrance({ 3, kSpineY }, 2)
            .pathLine({ 1, kSpineY }, { 2, kSpineY })
            .peepSpawn({ 1, kSpineY }, 0)
            .pathLine(kSpineStart, kSpineEnd)
            .scenarioInfo(scenario.name, scenario.details, scenario.category)
            .objective(MakeZooObjective(scenario.objective));
        scenario.build(builder);
        return builder.researchAnimals(scenario.invented, scenario.uninvented)
            .researchFunding(scenario.researchFunding)
            .finances(scenario.cash, scenario.loan, scenario.maxLoan)
            .openPark()
            .finish();
    }

    void ExportStarterScenario(GameState_t& gameState, IStream& stream)
    {
        ScenarioRandSeed(kSaveSeed0, kSaveSeed1);
        ParkFileExporter exporter;
        exporter.Export(gameState, stream, kParkFileSaveCompressionLevel);
    }

    std::string WriteStarterScenarios(IContext& context, const std::string& dir)
    {
        for (const auto& scenario : kStarterScenarios)
        {
            const auto built = BuildStarterScenario(getGameState(), context, scenario);
            if (!built.success)
                return "building " + std::string(scenario.id) + " failed: " + built.error;
            const auto path = Path::Combine(dir, std::string(scenario.id) + ".park");
            try
            {
                FileStream fs(path, FileMode::write);
                ExportStarterScenario(getGameState(), fs);
            }
            catch (const std::exception& e)
            {
                return "could not write " + path + ": " + e.what();
            }
        }
        return {};
    }
} // namespace OpenRCT2::Zoo
