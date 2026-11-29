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
#include "../../ride/ted/TrackElemType.h"
#include "../../scenario/ScenarioCategory.h"
#include "../aquarium/AquariumRide.h"
#include "../aquarium/TankKind.h"
#include "../harness/Scenarios.h"
#include "../care/Care.h"
#include "../encounter/EncounterResearch.h"
#include "../research/AnimalResearch.h"
#include "../ZooState.h"
#include "../welfare/Welfare.h"
#include "ScenarioPlayers.h"

#include <algorithm>
#include <array>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <span>
#include <tuple>
#include <utility>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // ---- Names and descriptions (D-2207: original names, web-checked). ----
        constexpr std::string_view kDuckweedCommonName = "Duckweed Common";
        constexpr std::string_view kDuckweedCommonDetails
            = "Two flamingo flocks and a pair of zebras live on the village green, and money is tight. Buy stock as the "
              "gate takings allow and house 18 animals by the end of October, Year 2.";
        constexpr std::string_view kHarebellHeightsName = "Harebell Heights";
        constexpr std::string_view kHarebellHeightsDetails
            = "Capybaras and meerkats live on the hill. Fund research to bring in zebras and scarlet macaws, and house "
              "five species, one of them in an aviary, by the end of October, Year 2.";
        constexpr std::string_view kSlatefallQuarryName = "Slatefall Quarry";
        constexpr std::string_view kSlatefallQuarryDetails
            = "An old quarry zoo, deep in debt, whose pens were laid on the wrong ground and are short of logs. Put them "
              "right and keep 22 animals at an average welfare of 69% by the end of October, Year 3.";

        constexpr std::string_view kFernleyName = "Fernley Breeding Programme";
        constexpr std::string_view kFernleyDetails
            = "A rare-breeds centre with a pair of zebras and a pair of flamingos. Breed 24 young, keep 18 animals housed "
              "and open an aquarium with a species in it by the end of October, Year 3.";

        constexpr std::string_view kMarshlightName = "Marshlight Sanctuary";
        constexpr std::string_view kMarshlightDetails
            = "A rescue centre in a bad way: its pens stand on bare mud, a trough has run dry, a capybara is out "
              "through a broken fence and three animals are ill or hurt. Keep 14 animals at an average welfare of 69% "
              "by the end of October, Year 2.";

        constexpr std::string_view kCapybara = "zoo.animal.capybara";
        constexpr std::string_view kMeerkat = "zoo.animal.meerkat";
        constexpr std::string_view kFlamingo = "zoo.animal.flamingo";
        constexpr std::string_view kZebra = "zoo.animal.zebra";
        constexpr std::string_view kTortoise = "zoo.animal.giant_tortoise";
        constexpr std::string_view kMacaw = "zoo.animal.scarlet_macaw";
        constexpr std::string_view kOtter = "zoo.animal.otter";
        constexpr std::string_view kLemur = "zoo.animal.ring_tailed_lemur";
        constexpr std::string_view kRedPanda = "zoo.animal.red_panda";
        constexpr std::string_view kGiraffe = "zoo.animal.giraffe";
        constexpr std::string_view kKangaroo = "zoo.animal.red_kangaroo";
        constexpr std::string_view kLion = "zoo.animal.lion";
        constexpr std::string_view kElephant = "zoo.animal.elephant";
        constexpr std::string_view kGorilla = "zoo.animal.gorilla";
        constexpr std::string_view kWhiteRhino = "zoo.animal.white_rhino";
        constexpr std::string_view kTiger = "zoo.animal.tiger";
        constexpr std::string_view kPolarBear = "zoo.animal.polar_bear";
        constexpr std::string_view kHippo = "zoo.animal.hippo";
        constexpr std::string_view kNileCrocodile = "zoo.animal.nile_crocodile";
        // M23a (D-3315, D-3319): the species that give encounters, and the scenery group their hatch is researched with.
        constexpr std::array kEncounterSpecies{ kZebra, kFlamingo, kCapybara, kTortoise, kLemur, kGiraffe, kWhiteRhino, kHippo };
        constexpr std::string_view kGlassWallObject = "zoo.wall.glass";
        constexpr std::string_view kNetWallObject = "zoo.wall.net";
        constexpr std::string_view kNetDoorObject = "zoo.wall.net_door";
        constexpr std::string_view kPerchPostObject = "zoo.scenery_small.perch_post";
        constexpr std::string_view kPerchBranchObject = "zoo.scenery_small.perch_branch";

        // ---- The shared spine park: the M6 layout, with six 4x6 pen slots off the spine (M12, D-2206). ----
        constexpr int32_t kMapSize = 32;
        constexpr uint8_t kLandHeight = 14;
        constexpr int32_t kSpineY = 16;
        constexpr int32_t kPenSide = 4;  // east-west, along the spine
        constexpr int32_t kPenDepth = 6; // north-south, away from it
        constexpr uint32_t kPenTiles = kPenSide * kPenDepth;
        constexpr TileCoordsXY kSpineStart{ 4, kSpineY };
        constexpr TileCoordsXY kSpineEnd{ 25, kSpineY };
        // North slots sit above the spine, south slots below it, in three columns.
        constexpr std::array<TileCoordsXY, 6> kPenSlots{ {
            { 8, kSpineY - kPenDepth },
            { 8, kSpineY + 1 },
            { 14, kSpineY - kPenDepth },
            { 14, kSpineY + 1 },
            { 20, kSpineY - kPenDepth },
            { 20, kSpineY + 1 },
        } };
        // The fixed RNG state a committed scenario is saved with (loading as a scenario reseeds it anyway).
        constexpr uint32_t kSaveSeed0 = 0x5EED0001;
        constexpr uint32_t kSaveSeed1 = 0x5EED0002;

        // A species' full habitat in a 4x6 pen (data/zoo/objects/zoo.animal.*: surface, water, enrichment, and
        // foliage covering its foliageDensity of the 24 tiles, rounded up).
        PenSpec FullPen(std::string_view species, uint32_t animals)
        {
            static_assert(kPenTiles == 24, "foliage counts are for 24 tiles");
            if (species == kMeerkat)
                return { species, animals, 1, 2, 3, 0, kSandSurfaceObject };
            if (species == kFlamingo)
                return { species, animals, 0, 0, 3, 2, kSandSurfaceObject };
            if (species == kZebra)
                return { species, animals, 1, 1, 6, 0, {} };
            if (species == kTortoise)
                return { species, animals, 1, 1, 8, 0, {} };
            if (species == kMacaw)
                return { species, animals, 1, 0, 10, 0, {} }; // foliageDensity 0.4, as the capybara (D-3611)
            if (species == kOtter)
                return { species, animals, 0, 2, 0, 0, {} };
            return { species, animals, 1, 1, 10, 1, {} }; // capybara
        }

        std::string_view FenceFor(std::string_view species)
        {
            if (species == kMacaw)
                return kNetWallObject;
            return species == kZebra || species == kTortoise ? kSteelFenceObject : kWoodFenceObject;
        }

        // The pen's foliage kept off `keep` (D-3611): an item laid out on one of those tiles moves to the first tile of
        // the pen (row by row) that no item, pond or the gate uses.
        PenLayout FoliageClearOf(PenLayout pen, const std::vector<TileCoordsXY>& keep, const TileCoordsXY& gate)
        {
            const auto Contains = [](const std::vector<TileCoordsXY>& tiles, const TileCoordsXY& tile) {
                return std::find(tiles.begin(), tiles.end(), tile) != tiles.end();
            };
            const auto used = [&pen, &keep, &gate, &Contains](const TileCoordsXY& tile) {
                return tile == gate || Contains(keep, tile) || Contains(pen.foliage, tile) || Contains(pen.troughs, tile)
                    || Contains(pen.enrichment, tile) || Contains(pen.ponds, tile);
            };
            for (auto& tile : pen.foliage)
            {
                if (!Contains(keep, tile))
                    continue;
                for (int32_t y = pen.min.y; y <= pen.max.y && Contains(keep, tile); y++)
                    for (int32_t x = pen.min.x; x <= pen.max.x && Contains(keep, tile); x++)
                        if (!used({ x, y }))
                            tile = { x, y };
            }
            return pen;
        }

        // An aviary (M21, D-3112): the pen netted on every side, a net door on the spine, a trough, the macaws' foliage
        // (D-3611) and two perches for the birds, a tall post and a low branch.
        void Aviary(ScriptedParkBuilder& builder, size_t slot, const PenSpec& spec)
        {
            const auto& min = kPenSlots[slot];
            const auto gate = SpineGate(min, kPenDepth, kSpineY);
            const TileCoordsXY post{ min.x + 1, min.y + 2 };
            const TileCoordsXY branch{ min.x + 2, min.y + 4 };
            const auto pen = FoliageClearOf(LayOutPen(min, kPenSide, kPenDepth, spec, gate), { post, branch }, gate);
            const bool isNorth = min.y < kSpineY;
            const Direction towardsSpine = isNorth ? 1 : 3;
            builder.fenceRect(pen.min, pen.max, kNetWallObject);
            PlaceHabitat(builder, pen, spec.surface);
            PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
            builder.removeFence(gate, towardsSpine).fence(gate, towardsSpine, kNetDoorObject);
            builder.scenery(post, kPerchPostObject).scenery(branch, kPerchBranchObject);
        }

        // A water exhibit (M21, D-3112): the pen with a glass pane on the spine side and an eight-tile pool, two steps
        // deep, in the middle (flooding strips a tile's walls, so the pool keeps off the rim).
        void WaterExhibit(ScriptedParkBuilder& builder, size_t slot, const PenSpec& spec)
        {
            constexpr uint8_t kPoolDepthSteps = 2;
            const auto& min = kPenSlots[slot];
            const auto gate = SpineGate(min, kPenDepth, kSpineY);
            const bool isNorth = min.y < kSpineY;
            const Direction towardsSpine = isNorth ? 1 : 3;
            const auto pen = LayOutPen(min, kPenSide, kPenDepth, spec, gate);
            for (int32_t y = min.y + 1; y <= pen.max.y - 1; y++)
                for (int32_t x = min.x + 1; x <= min.x + 2; x++)
                    builder.pool({ x, y }, kPoolDepthSteps);
            builder.exhibitRect(pen.min, pen.max, kWoodFenceObject, kGlassWallObject, towardsSpine);
            for (const auto& tile : pen.enrichment)
                builder.scenery(tile, kEnrichmentLogObject);
            PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
            builder.removeFence(gate, towardsSpine).fence(gate, towardsSpine, kGateObject);
        }

        void Pen(ScriptedParkBuilder& builder, size_t slot, const PenSpec& spec)
        {
            if (spec.species == kOtter)
                WaterExhibit(builder, slot, spec);
            else if (spec.species == kMacaw)
                Aviary(builder, slot, spec);
            else
                BuildSpinePen(builder, kPenSlots[slot], kPenSide, kSpineY, spec, FenceFor(spec.species), kPenDepth);
        }

        PenLayout SlotLayout(size_t slot, const PenSpec& spec)
        {
            const auto& min = kPenSlots[slot];
            const bool isNorth = min.y < kSpineY;
            return LayOutPen(
                min, kPenSide, kPenDepth, spec, TileCoordsXY{ min.x, isNorth ? min.y + kPenDepth - 1 : min.y });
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

        // M24: the aquarium is loaded and no longer waits in the research list.
        bool AquariumResearched(const GameState_t& gameState)
        {
            const auto entry = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(kAquariumRideObject);
            return entry != kObjectEntryIndexNull
                && std::none_of(
                       gameState.researchItemsUninvented.begin(), gameState.researchItemsUninvented.end(),
                       [entry](const ResearchItem& item) {
                           return item.type == Research::EntryType::ride && item.entryIndex == entry;
                       });
        }

        // ---- Shared by the scenarios and their players ----
        // Founders are breeding pairs (D-2206): placed one after another they alternate female, male (D-1904).
        constexpr uint32_t kPair = 2;
        constexpr uint32_t kTwoPairs = 4;
        constexpr std::string_view kGrassSurfaceObject = "rct2.terrain_surface.grass";
        // What a player keeps in hand for a new 4x6 pen's fence and habitat before starting one (M12, D-2208).
        constexpr money64 kPenBudget = 1000.00_GBP;

        bool CanAffordPen(const GameState_t& gameState, std::string_view species, uint32_t animals)
        {
            const auto price = SpeciesPrice(species);
            return price.has_value() && CanAfford(gameState, kPenBudget + *price * animals);
        }

        // Builds a full pen in `slot` with `animals` of `species` once `ready` holds and the park can pay for both.
        PlayerStep BuildPenWhenAffordable(
            std::string name, size_t slot, std::string_view species, uint32_t animals,
            std::function<bool(const GameState_t&)> ready = nullptr)
        {
            return StepWhen(
                std::move(name),
                [species, animals, ready](const GameState_t& gs) {
                    return (!ready || ready(gs)) && CanAffordPen(gs, species, animals);
                },
                [slot, species, animals](ScriptedParkBuilder& b) { Pen(b, slot, FullPen(species, animals)); });
        }

        // Surveys the pens once and then keeps them stocked, as the medium player does (D-2202).
        std::vector<PlayerStep> SurveyAndRestock(money64 reserve = 0)
        {
            auto pens = std::make_shared<std::vector<StockedPen>>();
            return {
                Step("survey the pens", [pens](ScriptedParkBuilder&) { *pens = SurveyPens(getGameState()); }),
                RestockStep([pens] { return *pens; }, reserve),
            };
        }

        ScenarioPlayer Concat(ScenarioPlayer first, std::vector<PlayerStep> then)
        {
            first.insert(first.end(), std::make_move_iterator(then.begin()), std::make_move_iterator(then.end()));
            return first;
        }

        // ---- S1 Duckweed Common (beginner) ----
        // Slow breeders on little money (D-2208): left alone the flocks grow too slowly to reach the target, and
        // bought stock waits on the gate takings, so even good play takes most of the two years.
        constexpr uint32_t kS1Target = 18;
        constexpr std::array kS1Invented{ kFlamingo, kZebra };
        constexpr std::array kS1Uninvented{ kCapybara, kMeerkat, kTortoise, kLemur, kRedPanda, kGiraffe, kKangaroo, kLion, kElephant, kGorilla, kWhiteRhino, kTiger, kPolarBear, kHippo, kNileCrocodile };

        void BuildDuckweedCommon(ScriptedParkBuilder& builder)
        {
            Pen(builder, 0, FullPen(kFlamingo, kPair));
            Pen(builder, 1, FullPen(kZebra, kPair));
            Pen(builder, 2, FullPen(kFlamingo, kPair));
            builder.zookeeper();
        }

        // Each player hires a vet first: from M11 untreated illness kills (D-2114).
        ScenarioPlayer DuckweedCommonPlayer()
        {
            return Concat({ Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }) }, SurveyAndRestock());
        }

        // ---- S2 Harebell Heights (challenging) ----
        // Five species: three to buy now, two to research on a small budget, and a pen for each to pay for.
        constexpr uint32_t kS2Species = 5;
        constexpr std::array kS2Invented{ kCapybara, kMeerkat, kFlamingo };
        constexpr std::array kS2Uninvented{ kZebra, kMacaw, kLemur, kRedPanda, kGiraffe, kKangaroo, kLion, kElephant, kGorilla, kWhiteRhino, kTiger, kPolarBear, kHippo, kNileCrocodile };

        void BuildHarebellHeights(ScriptedParkBuilder& builder)
        {
            Pen(builder, 0, FullPen(kCapybara, kPair));
            Pen(builder, 1, FullPen(kMeerkat, kTwoPairs));
            builder.zookeeper().zookeeper();
        }

        ScenarioPlayer HarebellHeightsPlayer()
        {
            return {
                Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                Step("fund research", [](ScriptedParkBuilder& b) { b.researchFunding(RESEARCH_FUNDING_MAXIMUM); }),
                // M18 (D-2811): with both species found only the services are left, which this player has no use for: stop.
                StepWhen(
                    "stop research", [](const GameState_t& gs) { return Researched(gs, kZebra) && Researched(gs, kMacaw); },
                    [](ScriptedParkBuilder& b) { b.researchFunding(RESEARCH_FUNDING_NONE); }),
                BuildPenWhenAffordable("build a flamingo pen", 2, kFlamingo, kPair),
                BuildPenWhenAffordable(
                    "build a zebra pen", 3, kZebra, kPair, [](const GameState_t& gs) { return Researched(gs, kZebra); }),
                BuildPenWhenAffordable(
                    "build an aviary", 4, kMacaw, kPair, [](const GameState_t& gs) { return Researched(gs, kMacaw); }),
            };
        }

        // ---- S3 Slatefall Quarry (expert) ----
        // Each pen falls short of its species' habitat in one way that caps welfare near 69% but leaves it high
        // enough to breed (160, D-1905): the capybaras' on quarry sand with no pond, the meerkats' a log short, the
        // zebras' on sand. Dung lies about and the zoo starts deep in debt (D-2208).
        constexpr size_t kS3CapybaraSlot = 0;
        constexpr size_t kS3MeerkatSlot = 1;
        constexpr size_t kS3ZebraSlot = 2;
        constexpr size_t kS3NewPenSlot = 3;
        constexpr uint32_t kS3Target = 22;
        constexpr uint8_t kS3Welfare = 176; // 69% of 255

        constexpr std::array kS3Invented{ kCapybara, kMeerkat, kZebra };
        constexpr std::array kS3Uninvented{ kFlamingo, kTortoise, kLemur, kRedPanda, kGiraffe, kKangaroo, kLion, kElephant, kGorilla, kWhiteRhino, kTiger, kPolarBear, kHippo, kNileCrocodile };

        // What a quarry pen lacks against its species' full habitat: the last enrichment items and ponds of the full
        // layout, and its ground when that is not the species' own.
        struct Shortfall
        {
            uint32_t enrichment{};
            uint32_t ponds{};
            std::string_view surface{};
        };

        Shortfall S3Shortfall(std::string_view species)
        {
            if (species == kCapybara)
                return { 0, 1, kSandSurfaceObject };
            if (species == kMeerkat)
                return { 1, 0, {} };
            return { 0, 0, kSandSurfaceObject }; // zebra
        }

        PenLayout S3FullLayout(size_t slot, std::string_view species)
        {
            return SlotLayout(slot, FullPen(species, 0));
        }

        void S3Pen(ScriptedParkBuilder& builder, size_t slot, std::string_view species, uint32_t animals)
        {
            const auto shortfall = S3Shortfall(species);
            auto layout = S3FullLayout(slot, species);
            layout.enrichment.resize(layout.enrichment.size() - shortfall.enrichment);
            layout.ponds.resize(layout.ponds.size() - shortfall.ponds);
            auto spec = FullPen(species, animals);
            if (!shortfall.surface.empty())
                spec.surface = shortfall.surface;
            BuildLaidOutSpinePen(builder, layout, kSpineY, spec, FenceFor(species));
        }

        void BuildSlatefallQuarry(ScriptedParkBuilder& builder)
        {
            const std::array<std::tuple<size_t, std::string_view, uint32_t>, 3> pens{ {
                { kS3CapybaraSlot, kCapybara, kPair },
                { kS3MeerkatSlot, kMeerkat, kTwoPairs },
                { kS3ZebraSlot, kZebra, kPair },
            } };
            for (const auto& [slot, species, animals] : pens)
            {
                S3Pen(builder, slot, species, animals);
                const auto& min = kPenSlots[slot];
                builder.dung({ min.x + 1, min.y + 1 }, species).dung({ min.x + 2, min.y + 2 }, species);
            }
            builder.zookeeper().zookeeper();
        }

        // Puts right what S3Pen left out: the missing items at their full-pen places, and the species' own ground.
        void RepairS3Pen(ScriptedParkBuilder& builder, size_t slot, std::string_view species)
        {
            const auto shortfall = S3Shortfall(species);
            const auto full = S3FullLayout(slot, species);
            PenLayout missing{ full.min, full.max, {}, {}, {}, {} };
            missing.enrichment.assign(full.enrichment.end() - shortfall.enrichment, full.enrichment.end());
            missing.ponds.assign(full.ponds.end() - shortfall.ponds, full.ponds.end());
            const auto own = FullPen(species, 0).surface;
            PlaceHabitat(builder, missing, shortfall.surface.empty() ? std::string_view{} : own.empty() ? kGrassSurfaceObject : own);
        }

        // Relaying a 4x6 pen's ground costs about £720 (24 tiles); a pond on top.
        constexpr money64 kRepairBudget = 800.00_GBP;

        bool CanAffordRepair(const GameState_t& gameState)
        {
            return CanAfford(gameState, kRepairBudget);
        }

        ScenarioPlayer SlatefallQuarryPlayer()
        {
            return Concat(
                {
                    Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                    Step("repair the meerkat pen", [](ScriptedParkBuilder& b) { RepairS3Pen(b, kS3MeerkatSlot, kMeerkat); }),
                    StepWhen(
                        "repair the capybara pen", CanAffordRepair,
                        [](ScriptedParkBuilder& b) { RepairS3Pen(b, kS3CapybaraSlot, kCapybara); }),
                    StepWhen(
                        "repair the zebra pen", CanAffordRepair,
                        [](ScriptedParkBuilder& b) { RepairS3Pen(b, kS3ZebraSlot, kZebra); }),
                    // M24 (D-3439): once its species are found, the quarry stops paying for research. The aquarium
                    // items behind them would keep the funding going into Year 3, where it ran out on its own before.
                    StepWhen(
                        "stop research",
                        [](const GameState_t& gs) { return Researched(gs, kFlamingo) && Researched(gs, kTortoise); },
                        [](ScriptedParkBuilder& b) { b.researchFunding(RESEARCH_FUNDING_NONE); }),
                    BuildPenWhenAffordable("build a second meerkat pen", kS3NewPenSlot, kMeerkat, kPair),
                    // Four pens are more than two keepers can feed well.
                    Step("hire two more keepers", [](ScriptedParkBuilder& b) { b.zookeeper().zookeeper(); }),
                },
                SurveyAndRestock());
        }

        // ---- A1 Fernley Breeding Programme (expert, advanced) ----
        // Only the slow breeders (D-2209): flamingos and zebras raise one young at a time. M24 (D-3416, D-3437): the
        // goal is the aquarium, three species with one in a tank, which no other starter can pay for in its window;
        // the flocks and the sales of their young are what pay for it. Capybaras and meerkats are left out.
        constexpr size_t kA1ZebraSlot = 0;
        constexpr size_t kA1FlamingoSlot = 1;
        constexpr size_t kA1FirstFlockSlot = 2;
        // The last south slot is kept for the aquarium.
        constexpr size_t kA1AquariumSlot = 5;
        constexpr uint16_t kA1Births = 24;
        constexpr uint8_t kA1Housed = 18;
        constexpr uint32_t kA1FlockHens = 3;
        constexpr uint32_t kA1FlockMales = 1;
        constexpr std::array kA1Invented{ kFlamingo, kZebra };
        constexpr std::array kA1Uninvented{ kTortoise, kLemur, kRedPanda };
        // I2 (D-3637): the giraffe and the kangaroo are left out as well. Queued behind the tortoise, lemur and red panda,
        // the giraffe alone pushes the aquarium's research past the deadline (the competent player finishes on day 735 and
        // fails, against day 664 without it), and Fernley's whole budget is the aquarium.
        // I3 (D-3637): the lion and the elephant as well; queued behind the giraffe-less list they still fail every seed.
        // Round 2 pair 1 (D-3636, D-3659 revised): the gorilla and the white rhino as well, so neither is researched from day 0.
        // Round 2 pair 2 (D-3662): the tiger and the polar bear as well. Pair 3: the hippo and the Nile crocodile.
        constexpr std::array kA1Absent{ kCapybara, kMeerkat, kGiraffe, kKangaroo, kLion, kElephant, kGorilla, kWhiteRhino, kTiger, kPolarBear, kHippo, kNileCrocodile };

        void BuildFernley(ScriptedParkBuilder& builder)
        {
            Pen(builder, kA1ZebraSlot, FullPen(kZebra, kPair));
            Pen(builder, kA1FlamingoSlot, FullPen(kFlamingo, kPair));
            builder.zookeeper();
        }

        // A flamingo flock of three hens and a male (bought one by one they would come two of each, D-1904), and a
        // keeper to look after it.
        void FlockPen(ScriptedParkBuilder& builder, size_t slot)
        {
            const auto spec = FullPen(kFlamingo, 0);
            Pen(builder, slot, spec);
            const auto layout = SlotLayout(slot, spec);
            PlaceAnimals(builder, layout, 0, kA1FlockHens, kFlamingo, AnimalSex::female);
            PlaceAnimals(builder, layout, kA1FlockHens, kA1FlockMales, kFlamingo, AnimalSex::male);
            builder.zookeeper();
        }

        std::optional<size_t> FreeFlockSlot(const GameState_t& gameState)
        {
            for (size_t slot = kA1FirstFlockSlot; slot < kA1AquariumSlot; slot++)
            {
                if (PenHeadcount(gameState, kPenSlots[slot]) == 0)
                    return slot;
            }
            return std::nullopt;
        }

        std::optional<EntityId> AnySurplusAnimal(const GameState_t& gameState)
        {
            for (const auto& pen : SurveyPens(gameState))
            {
                if (const auto animal = SurplusAnimal(gameState, pen))
                    return animal;
            }
            return std::nullopt;
        }

        bool CanStartFlock(const GameState_t& gameState)
        {
            return FreeFlockSlot(gameState).has_value()
                && CanAffordPen(gameState, kFlamingo, kA1FlockHens + kA1FlockMales);
        }

        // M24 (D-3437): the aquarium on the kept slot, a reef of clownfish. D-3794: its doors face east, onto a queue line
        // and an exit path that both reach the spine's end, as an RCT2 ride has; doors on the spine itself would leave it
        // no queue, and a ride without one turns most walk-ups away (it holds a single waiting guest).
        constexpr std::string_view kClownfish = "zoo.animal.clownfish";
        constexpr TileCoordsXY kA1AquariumCentre{ kPenSlots[kA1AquariumSlot].x + 1, kPenSlots[kA1AquariumSlot].y + 2 };
        constexpr int32_t kA1AquariumDoorX = kPenSlots[kA1AquariumSlot].x + 3;
        constexpr int32_t kA1AquariumFrontX = kA1AquariumDoorX + 1;
        constexpr TileCoordsXY kA1AquariumEntrance{ kA1AquariumDoorX, kPenSlots[kA1AquariumSlot].y + 3 };
        constexpr TileCoordsXY kA1AquariumExit{ kA1AquariumDoorX, kPenSlots[kA1AquariumSlot].y + 1 };
        // The queue runs from the entrance's front tile east to the spine's last column and up it to the spine's last tile (five
        // tiles). The exit path runs straight up the column beside the doors to the spine, with one empty tile between them.
        constexpr TileCoordsXY kA1QueueStart{ kA1AquariumFrontX, kA1AquariumEntrance.y };
        constexpr TileCoordsXY kA1QueueBend{ kSpineEnd.x, kA1AquariumEntrance.y };
        constexpr TileCoordsXY kA1QueueEnd{ kSpineEnd.x, kSpineY + 1 };
        constexpr TileCoordsXY kA1ExitPathStart{ kA1AquariumFrontX, kA1AquariumExit.y };
        constexpr TileCoordsXY kA1ExitPathEnd{ kA1AquariumFrontX, kSpineY + 1 };
        constexpr int16_t kA1Clownfish = 4;
        // The building and its doors (£2,000 measured), a £2,000 reef and four clownfish, with something in hand.
        constexpr money64 kA1AquariumBudget = 4500.00_GBP;

        bool HasAquarium(const GameState_t& gameState)
        {
            const auto* zoo = gameState.modules.find<ZooState>();
            return zoo != nullptr && !zoo->aquariums.aquariums.empty();
        }

        bool CanOpenAquarium(const GameState_t& gameState)
        {
            return !HasAquarium(gameState) && AquariumResearched(gameState) && Researched(gameState, kClownfish)
                && CanAfford(gameState, kA1AquariumBudget);
        }

        void BuildAquarium(ScriptedParkBuilder& builder)
        {
            builder.ride(kAquariumRideObject)
                .track(TrackElemType::flatTrack3x3, kA1AquariumCentre, 0, kLandHeight * kCoordsZStep)
                .rideEntrance(kA1AquariumEntrance)
                .rideExit(kA1AquariumExit)
                .queueLine(kA1QueueStart, kA1QueueBend)
                .queueLine({ kA1QueueBend.x, kA1QueueBend.y - 1 }, kA1QueueEnd)
                .pathLine(kA1ExitPathStart, kA1ExitPathEnd)
                .openRide()
                .aquariumTank(DisplayKind::reef)
                .stockTank(0, kClownfish, kA1Clownfish);
        }

        // Each day: make room in a full pen by selling its youngest spare animal, else open the aquarium once it is
        // found and paid for, else start a flock when the park can pay for one.
        ScenarioPlayer FernleyPlayer()
        {
            return {
                Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                Repeat(
                    "run the breeding programme",
                    [](const GameState_t& gs) {
                        return AnySurplusAnimal(gs).has_value() || CanOpenAquarium(gs) || CanStartFlock(gs);
                    },
                    [](ScriptedParkBuilder& b) {
                        const auto& gs = getGameState();
                        if (const auto animal = AnySurplusAnimal(gs))
                            b.sellAnimal(*animal);
                        else if (CanOpenAquarium(gs))
                            BuildAquarium(b);
                        else if (const auto slot = FreeFlockSlot(gs); slot && CanStartFlock(gs))
                            FlockPen(b, *slot);
                    }),
            };
        }

        // ---- A2 Marshlight Sanctuary (expert, advanced) ----
        // A rescue centre in trouble (D-2209): pens on bare mud with no cover, the zebras' trough dry, a capybara out
        // through a broken panel, three animals ill or hurt, no vet and one keeper. Its pens hold 13, one short of the
        // target, so it needs a new pen as well, and the repairs and the pen cost more than it has.
        constexpr size_t kA2CapybaraSlot = 0;
        constexpr size_t kA2ZebraSlot = 1;
        constexpr size_t kA2TortoiseSlot = 2;
        constexpr size_t kA2NewPenSlot = 3;
        constexpr size_t kA2OtterSlot = 4;
        constexpr uint32_t kOtters = 3; // the otters' group minimum
        constexpr uint16_t kA2Target = 14;
        constexpr uint8_t kA2Welfare = 176; // 69%
        constexpr std::string_view kDirtSurfaceObject = "rct2.terrain_surface.dirt";
        constexpr std::array kA2Invented{ kCapybara, kZebra, kTortoise };
        constexpr std::array kA2Uninvented{ kMeerkat, kFlamingo, kOtter, kLemur, kRedPanda, kGiraffe, kKangaroo, kLion, kElephant, kGorilla, kWhiteRhino, kTiger, kPolarBear, kHippo, kNileCrocodile };
        // The broken panel, on the west side of the capybara pen's middle row, and where its escapee stands.
        constexpr TileCoordsXY kA2BrokenPanel{ 8, 12 };
        constexpr Direction kA2BrokenEdge = 0;
        constexpr TileCoordsXY kA2EscapeeTile{ 6, 12 };
        // How the animals have been kept: underfed, thirsty, bored and run down.
        constexpr AnimalNeeds kA2Neglect{ 140, 110, 255, 100, 150, 120, 200 };
        // What a player keeps in hand before relaying a pen's 24 tiles and planting its cover.
        constexpr money64 kA2RepairBudget = 1000.00_GBP;

        // A sanctuary pen: its species' full habitat but for the cover, on mud.
        PenSpec A2Pen(std::string_view species, uint32_t animals)
        {
            auto spec = FullPen(species, animals);
            spec.foliageItems = 0;
            spec.surface = kDirtSurfaceObject;
            return spec;
        }

        void BuildMarshlight(ScriptedParkBuilder& builder)
        {
            Pen(builder, kA2CapybaraSlot, A2Pen(kCapybara, kTwoPairs));
            Pen(builder, kA2ZebraSlot, A2Pen(kZebra, kPair));
            Pen(builder, kA2TortoiseSlot, A2Pen(kTortoise, kTwoPairs));
            const auto zebras = SlotLayout(kA2ZebraSlot, A2Pen(kZebra, 0));
            builder.animalCondition(kA2Neglect)
                .animalCare(kZebra, 1, AnimalCondition::ill)
                .animalCare(kTortoise, 1, AnimalCondition::ill)
                .animalCare(kCapybara, 1, AnimalCondition::injured)
                .dryTroughs(zebras.min, zebras.max)
                .escapee(kCapybara, kA2EscapeeTile)
                .removeFence(kA2BrokenPanel, kA2BrokenEdge)
                .zookeeper();
        }

        // Relays the pen with its species' own ground and plants the cover its full habitat has.
        void RestoreA2Pen(ScriptedParkBuilder& builder, size_t slot, std::string_view species)
        {
            const auto full = SlotLayout(slot, FullPen(species, 0));
            const PenLayout cover{ full.min, full.max, {}, {}, {}, full.foliage };
            const auto own = FullPen(species, 0).surface;
            PlaceHabitat(builder, cover, own.empty() ? kGrassSurfaceObject : own);
        }

        PlayerStep RestoreA2PenWhenAffordable(std::string name, size_t slot, std::string_view species)
        {
            return StepWhen(
                std::move(name), [](const GameState_t& gs) { return CanAfford(gs, kA2RepairBudget); },
                [slot, species](ScriptedParkBuilder& b) { RestoreA2Pen(b, slot, species); });
        }

        ScenarioPlayer MarshlightPlayer()
        {
            return Concat(
                {
                    Step("hire a vet", [](ScriptedParkBuilder& b) { b.vet(); }),
                    Step("mend the capybara fence",
                         [](ScriptedParkBuilder& b) { b.fence(kA2BrokenPanel, kA2BrokenEdge, FenceFor(kCapybara)); }),
                    Step("hire a keeper", [](ScriptedParkBuilder& b) { b.zookeeper(); }),
                    RestoreA2PenWhenAffordable("restore the tortoise pen", kA2TortoiseSlot, kTortoise),
                    RestoreA2PenWhenAffordable("restore the zebra pen", kA2ZebraSlot, kZebra),
                    RestoreA2PenWhenAffordable("restore the capybara pen", kA2CapybaraSlot, kCapybara),
                    // M18 (D-2811): once the species are found only the services are left, no use to a rescue.
                    StepWhen(
                        "stop research",
                        [](const GameState_t& gs) {
                            return Researched(gs, kMeerkat) && Researched(gs, kFlamingo) && Researched(gs, kOtter);
                        },
                        [](ScriptedParkBuilder& b) { b.researchFunding(RESEARCH_FUNDING_NONE); }),
                    BuildPenWhenAffordable("build a capybara pen", kA2NewPenSlot, kCapybara, kTwoPairs),
                    // M21 (D-3112): once the otters are found and the pen above is paid for, a glass exhibit for three. A
                    // sanctuary this poor cannot pay for it within the scenario's two years (the walls, pool and three
                    // otters cost more than it has left), so it is a later chapter, not part of the balance.
                    BuildPenWhenAffordable(
                        "build an otter exhibit", kA2OtterSlot, kOtter, kOtters,
                        [](const GameState_t& gs) { return Researched(gs, kOtter); }),
                },
                SurveyAndRestock());
        }

        // ---- Rides and services (M18, D-2809; D-3226; D-3459, D-3460) ----
        // A carousel, food, drink and toilets from the start where the scenario is about growing visitors. Every one is
        // RCT2's own (D-3226 restored the carousel over the M22a zoo carousel; D-3459 did the same for the stalls the
        // M20 art had replaced). The same ids in both modes keep every peer deterministic (D-2825).
        constexpr std::array<std::string_view, 4> kStartingServices{
            "rct2.ride.mgr1", "rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1"
        };
        // Research reaches RCT2's full run of services in two parts (D-3460). The essentials (information kiosk, first aid,
        // a souvenir stall) sit ahead of the aquarium on the list, exactly where the three RCT2 services stood before, so
        // the aquarium is found as early as it was. Everything else follows the aquarium and the tank species, in the
        // order a park finds it, a handful at a time; animals always come first because their category has the priority.
        constexpr std::array<std::string_view, 3> kEssentialServices{ "rct2.ride.infok", "rct2.ride.faid1", "rct2.ride.souvs" };
        // Fernley's grounds are big enough to want transport, which it researches with the essentials.
        constexpr std::array<std::string_view, 4> kFernleyEssentials{ "rct2.ride.infok", "rct2.ride.faid1", "rct2.ride.souvs",
                                                                      "rct2.ride.nrl" };
        // The stalls the starters open with come first, for a scenario that opens without them.
        constexpr size_t kStartingStalls = 3;
        constexpr std::array kStallsLater = std::to_array<std::string_view>({
            "rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1",
            // Fairground snacks and a cold drink.
            "rct2.ride.popcs", "rct2.ride.lemst", "rct2.ride.cndyf", "rct2.ride.icecr2", "rct2.ride.hotds",
            "rct2.ride.chpsh", "rct2.ride.dough", "rct2.ride.atm1",
            // Hot meals, warm drinks and the first gifts.
            "rct2.ride.pizzs", "rct2.ride.coffs", "rct2.ride.hchoc", "rct2.ride.chcks", "rct2.ride.icetst",
            "rct2.ride.balln", "rct2.ride.tshrt",
            // Treats and more gifts.
            "rct2.ride.toffs", "rct2.ride.cookst", "rct2.ride.funcake", "rct2.ride.pretst", "rct2.ride.icecr1",
            "rct2.ride.hatst", "rct2.ride.sungst", "rct2.ride.substl", "rct2.ride.rsaus",
            // The world kitchen.
            "rct2.ride.chpsh2", "rct2.ride.chknug", "rct2.ride.sqdst", "rct2.ride.bnoodles", "rct2.ride.frnood",
            "rct2.ride.mbsoup", "rct2.ride.wonton", "rct2.ride.cindr", "rct2.ride.soybean", "rct2.ride.starfrdr",
        });
        constexpr auto kServicedStallsLater = std::span<const std::string_view>(kStallsLater).subspan(kStartingStalls);

        // ---- Paths and scenery (D-3530..D-3533) ----
        // RCT2's four queue lines, so the path tool offers a queue beside the ordinary path.
        constexpr std::array<std::string_view, 4> kQueueSurfaces{
            "rct2.footpath_surface.queue_blue",
            "rct2.footpath_surface.queue_red",
            "rct2.footpath_surface.queue_green",
            "rct2.footpath_surface.queue_yellow",
        };
        // "Signs and Items for Footpaths" (the bench, bin, two lamps and the queue TV) opens from the start as RCT2's own
        // group: nothing of the zoo's shares its tab. Trees, shrubs, hedges, flower beds, fences and walls do not load as
        // RCT2's groups: the zoo's plants and fences groups list RCT2's members beside the zoo's own, so the scenery window
        // shows one plants tab and one fences tab (D-3600). Upstream doors are left out of them (see
        // ScriptedParkBuilder::loadSceneryGroup); the other walls are strength-1 barriers like the starters' own pens.
        constexpr std::array<std::string_view, 3> kSceneryFromStart{
            "rct2.scenery_group.scgpathx",
            "zoo.scenery_group.plants",
            "zoo.scenery_group.fences",
        };
        // Water features come by research, last on the list, behind every ride, stall and species (D-3533).
        constexpr std::array<std::string_view, 1> kRct2SceneryResearched{
            "rct2.scenery_group.scgwater",
        };

        void LoadRct2PathsAndScenery(ScriptedParkBuilder& builder)
        {
            for (const auto surface : kQueueSurfaces)
                builder.loadObject(surface);
            for (const auto group : kSceneryFromStart)
                builder.loadSceneryGroup(group);
            for (const auto group : kRct2SceneryResearched)
                builder.loadSceneryGroup(group).uninventedSceneryGroup(group);
        }

        bool HasEncounterSpecies(const StarterScenario& scenario)
        {
            const auto offers = [](std::span<const std::string_view> species) {
                return std::any_of(species.begin(), species.end(), [](std::string_view id) {
                    return std::find(kEncounterSpecies.begin(), kEncounterSpecies.end(), id) != kEncounterSpecies.end();
                });
            };
            return offers(scenario.invented) || offers(scenario.uninvented);
        }

        // ---- The table ----
        const std::array kStarterScenarios{
            StarterScenario{ "duckweed-common", kDuckweedCommonName, kDuckweedCommonDetails, Scenario::Category::beginner,
                             ZooObjectiveSpec{ ZooObjectiveKind::animalsBy, 2, kS1Target, 0 }, 500.00_GBP, 4000.00_GBP,
                             4000.00_GBP, kS1Invented, kS1Uninvented, RESEARCH_FUNDING_NORMAL, BuildDuckweedCommon,
                             DuckweedCommonPlayer, false, 3.80_GBP, {}, kStartingServices,
                             kEssentialServices, kServicedStallsLater },
            StarterScenario{ "harebell-heights", kHarebellHeightsName, kHarebellHeightsDetails,
                             Scenario::Category::challenging, ZooObjectiveSpec{ ZooObjectiveKind::speciesCount, 2, kS2Species, 0, ExhibitKind::aviary },
                             1500.00_GBP, 5000.00_GBP, 5000.00_GBP, kS2Invented, kS2Uninvented, RESEARCH_FUNDING_MINIMUM,
                             BuildHarebellHeights, HarebellHeightsPlayer, false, 5.00_GBP, {}, kStartingServices,
                             kEssentialServices, kServicedStallsLater },
            // Little cash and most of the loan already taken.
            StarterScenario{ "slatefall-quarry", kSlatefallQuarryName, kSlatefallQuarryDetails, Scenario::Category::expert,
                             ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 3, kS3Target, kS3Welfare }, 1250.00_GBP,
                             8000.00_GBP, 8000.00_GBP, kS3Invented, kS3Uninvented, RESEARCH_FUNDING_MINIMUM,
                             BuildSlatefallQuarry, SlatefallQuarryPlayer, false, 3.50_GBP, {}, {}, kEssentialServices, kStallsLater },
            StarterScenario{ "fernley", kFernleyName, kFernleyDetails, Scenario::Category::expert,
                             ZooObjectiveSpec{ ZooObjectiveKind::birthsBy, 3, kA1Births, kA1Housed, ExhibitKind::tank },
                             6000.00_GBP, 5000.00_GBP, 10000.00_GBP, kA1Invented, kA1Uninvented, RESEARCH_FUNDING_MINIMUM,
                             BuildFernley, FernleyPlayer, true, 4.00_GBP, kA1Absent, {}, kFernleyEssentials, kStallsLater },
            StarterScenario{ "marshlight", kMarshlightName, kMarshlightDetails, Scenario::Category::expert,
                             ZooObjectiveSpec{ ZooObjectiveKind::avgWelfareBy, 2, kA2Target, kA2Welfare }, 4000.00_GBP,
                             6000.00_GBP, 6000.00_GBP, kA2Invented, kA2Uninvented, RESEARCH_FUNDING_MINIMUM,
                             BuildMarshlight, MarshlightPlayer, true, 3.25_GBP, {}, {}, kEssentialServices, kStallsLater },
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

    std::optional<ScenarioPlayer> FindStarterScenarioPlayer(const GameState_t& gameState, PlayerStrategy strategy)
    {
        const auto* scenario = FindStarterScenarioFor(gameState);
        if (scenario == nullptr)
            return std::nullopt;
        switch (strategy)
        {
            case PlayerStrategy::competent:
                return scenario->player();
            case PlayerStrategy::medium:
                return MediumPlayer();
            case PlayerStrategy::doNothing:
            default:
                return ScenarioPlayer{};
        }
    }

    ScriptedParkResult BuildStarterScenario(GameState_t& gameState, IContext& context, const StarterScenario& scenario)
    {
        constexpr std::array kAquariumResearch{ kAquariumRideObject };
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
            .objective(MakeZooObjective(scenario.objective))
            .unloadSpecies(scenario.absent);
        LoadRct2PathsAndScenery(builder);
        scenario.build(builder);
        if (scenario.entranceFee != 0)
            builder.entranceFee(scenario.entranceFee);
        // Encounters have to be researched (last: scenery groups follow the animals and rides on the research list).
        if (HasEncounterSpecies(scenario))
            builder.uninventedSceneryGroup(kEncountersGroupId);
        builder.researchAnimals(scenario.invented, scenario.uninvented)
            .researchRides(scenario.ridesInvented, scenario.ridesUninvented)
            // M24 (D-3415): every starter researches the aquarium and then its species, after its own items.
            .researchRides({}, kAquariumResearch)
            .researchAnimals({}, kTankSpeciesResearchOrder)
            // D-3460: the rest of RCT2's stalls, once the zoo's own research is in the queue.
            .researchRides({}, scenario.ridesLater);
        // M27 (D-3751): last of all, each house theme and then its display species, so nothing earlier moves.
        for (const auto& step : kHouseResearchOrder)
        {
            const std::array<std::string_view, 1> house{ step.house };
            builder.researchRides({}, house).researchAnimals({}, step.species);
        }
        return builder.researchFunding(scenario.researchFunding)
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
