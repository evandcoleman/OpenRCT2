/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Scenarios.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // D-802: free entry instead of PLAN's £10. £10 is above one capybara pen's value for money
        // (B-301 note), so no guests come; at £5 the zoo fills but the animal-less control gets 0-1
        // guests, which makes the happiness comparison against it meaningless. Balance is M2.
        constexpr money64 kM1EntranceFee = 0;
        constexpr uint32_t kM1Animals = 3;
        constexpr uint32_t kM1Keepers = 1;

        // The pen's north-west corner is fixed at (11, 14), inside the path loop (10..16, 13..19), so
        // its north and west fences always face a path (view edges and the feed point). At the full
        // 5x5 size every inner loop tile is a view edge. Animals start on the pen's middle row.
        constexpr TileCoordsXY kPenMin{ 11, 14 };
        constexpr int32_t kBaseMapSide = 32;
        constexpr int32_t kMapMargin = 16;
        // M4: the M1 pen gains one trough and one log (D-1008).
        constexpr uint32_t kM1Troughs = 1;
        constexpr uint32_t kM1EnrichmentItems = 1;

        bool Contains(const std::vector<TileCoordsXY>& tiles, const TileCoordsXY& tile)
        {
            return std::find(tiles.begin(), tiles.end(), tile) != tiles.end();
        }

        bool RowMajorBefore(const TileCoordsXY& a, const TileCoordsXY& b)
        {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        }

        // The tiles of the rectangles' union, row-major, each once.
        std::vector<TileCoordsXY> RectUnion(std::span<const PenRect> rects)
        {
            std::vector<TileCoordsXY> tiles;
            for (const auto& rect : rects)
                for (int32_t y = rect.min.y; y <= rect.max.y; y++)
                    for (int32_t x = rect.min.x; x <= rect.max.x; x++)
                        tiles.emplace_back(x, y);
            std::sort(tiles.begin(), tiles.end(), RowMajorBefore);
            tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
            return tiles;
        }

        ScriptedParkBuilder& OpenIfAsked(ScriptedParkBuilder& builder, const ScenarioOptions& options)
        {
            return options.parkOpen ? builder.openPark() : builder;
        }

        PenSpec PenOf(const ScenarioOptions& options)
        {
            return { options.species, options.animals, options.troughs, options.enrichmentItems,
                     options.foliageItems, options.ponds, options.surface };
        }

        // A water exhibit's pool starts this many columns in from the west rim; the glass is the north side (-y, direction 3).
        constexpr int32_t kPoolWestMargin = 2;
        constexpr Direction kGlassSideTowardsPath = 3;
        constexpr std::string_view kGlassObject = "zoo.wall.glass";

        // The pool keeps off the rim and the two west columns, where the animals start.
        std::vector<TileCoordsXY> PoolTiles(const TileCoordsXY& min, int32_t side, uint8_t poolSteps)
        {
            std::vector<TileCoordsXY> tiles;
            for (int32_t y = min.y + 1; poolSteps > 0 && y <= min.y + side - 2; y++)
                for (int32_t x = min.x + kPoolWestMargin; x <= min.x + side - 2; x++)
                    tiles.push_back({ x, y });
            return tiles;
        }

        // The loop's far corner: (16, 19) round a pen of up to 5x5, a tile further for a 6x6 one.
        constexpr int32_t kLoopMinSide = 5;

        // The single-pen park's west fence panel on the middle row (openPen, weakPanel and the M11 breach).
        TileCoordsXY PenWestMiddle(const ScenarioOptions& options)
        {
            const auto side = static_cast<int32_t>(std::clamp(options.penSize, kMinPenSize, kMaxPenSize));
            return { kPenMin.x, kPenMin.y + side / 2 };
        }

        /**
         * PLAN 7 step 13: a 32x32 flat park. Guests spawn at (1,16) outside the park, enter at
         * (3,16) and walk a stub to a path loop around one fenced pen (5x5 unless penSize says
         * otherwise). M5 options choose the species, fence, terrain, foliage and ponds.
         */
        ScriptedParkResult BuildPenPark(GameState_t& gameState, IContext& context, const ScenarioOptions& options)
        {
            const auto side = static_cast<int32_t>(std::clamp(options.penSize, kMinPenSize, kMaxPenSize));
            // D-3704: the loop is at most kPenMin + side + 1 on a side and the map's outer ring is unusable, so a pen of 16
            // or less keeps the 32x32 map (and every pin) and a bigger one grows it.
            const auto mapSide = std::max(kBaseMapSide, side + kMapMargin);
            const auto poolTiles = PoolTiles(kPenMin, side, options.poolSteps);
            const auto pen = LayOutPen(kPenMin, side, side, PenOf(options), std::nullopt, poolTiles);
            const TileCoordsXY loopMin{ kPenMin.x - 1, kPenMin.y - 1 };
            const TileCoordsXY loopMax{ kPenMin.x + std::max(side, kLoopMinSide), kPenMin.y + std::max(side, kLoopMinSide) };
            const auto sex = options.allFemale ? std::optional{ AnimalSex::female } : std::nullopt;
            ScriptedParkBuilder builder(gameState, context);
            builder.map(mapSide, mapSide)
                .flatLand(14)
                .ownAll()
                .unown({ 1, 16 }, { 2, 16 })
                .parkEntrance({ 3, 16 }, 2)
                .pathLine({ 1, 16 }, { 2, 16 })
                .peepSpawn({ 1, 16 }, 0)
                .pathLine({ 4, 16 }, { loopMin.x, 16 })
                .pathLine(loopMin, { loopMax.x, loopMin.y })
                .pathLine({ loopMax.x, loopMin.y }, loopMax)
                .pathLine(loopMax, { loopMin.x, loopMax.y })
                .pathLine({ loopMin.x, loopMax.y }, loopMin);
            // Digging clears walls, so the pool goes in before the fence.
            if (options.poolSteps > 0)
            {
                for (const auto& tile : poolTiles)
                    builder.pool(tile, options.poolSteps);
                builder.exhibitRect(kPenMin, pen.max, options.fence, kGlassObject, kGlassSideTowardsPath);
            }
            else
                builder.fenceRect(kPenMin, pen.max, options.fence);
            PlaceHabitat(builder, pen, options.surface);
            PlaceAnimals(builder, pen, 0, options.animals, options.species, sex);
            if (!options.secondSpecies.empty())
                PlaceAnimals(builder, pen, options.animals, options.secondAnimals, options.secondSpecies, sex);
            const auto westMiddle = PenWestMiddle(options);
            // An escape: the west fence panel on the middle row opens onto the path loop.
            if (options.openPen)
                builder.removeFence(westMiddle, 0);
            // A weak spot: the same panel becomes a wood fence, which strong animals walk through.
            if (options.weakPanel)
                builder.removeFence(westMiddle, 0).fence(westMiddle, 0, kWoodFenceObject);
            if (options.gate)
            {
                const TileCoordsXY eastMiddle{ pen.max.x, kPenMin.y + side / 2 };
                builder.removeFence(eastMiddle, 2).fence(eastMiddle, 2, kGateObject);
            }
            for (uint32_t i = 0; i < options.keepers; i++)
                builder.zookeeper();
            for (uint32_t i = 0; i < options.vets; i++)
                builder.vet();
            return OpenIfAsked(builder.entranceFee(options.entranceFee), options).finish();
        }

        // M6: guests enter at the west end of an east-west spine path (y 16). 4x4 pens sit off it: pen A north
        // of the spine at x 8-11, pen B opposite A to the south (the same walk from the entrance), pen C north at
        // x 16-19. Each pen's gate is the spine-facing panel of its west column, so the spine is every pen's
        // viewing side and holds its feed point.
        constexpr int32_t kSpineY = 16;
        constexpr int32_t kMultiPenSide = 4;
        constexpr std::array<TileCoordsXY, 1 + kMaxExtraPens> kMultiPenMins{ { { 8, 12 }, { 8, 17 }, { 16, 12 } } };

        void PlaceDonationBoxes(ScriptedParkBuilder& builder, const std::vector<PenLayout>& pens)
        {
            std::vector<int32_t> columns;
            for (const auto& pen : pens)
                for (int32_t x = pen.min.x; x <= pen.max.x; x++)
                    columns.push_back(x);
            std::sort(columns.begin(), columns.end());
            columns.erase(std::unique(columns.begin(), columns.end()), columns.end());
            for (const auto x : columns)
                builder.pathAddition({ x, kSpineY }, kDonationBoxObject);
        }

        // Pen-shape keys (penSize, openPen, weakPanel, gate) and a second species do not apply here.
        ScriptedParkResult BuildMultiPenPark(GameState_t& gameState, IContext& context, const ScenarioOptions& options)
        {
            ScriptedParkBuilder builder(gameState, context);
            builder.map(32, 32)
                .flatLand(14)
                .ownAll()
                .unown({ 1, 16 }, { 2, 16 })
                .parkEntrance({ 3, 16 }, 2)
                .pathLine({ 1, 16 }, { 2, 16 })
                .peepSpawn({ 1, 16 }, 0)
                .pathLine({ 4, kSpineY }, { 27, kSpineY });
            std::vector<PenSpec> specs{ PenOf(options) };
            for (uint32_t i = 0; i < std::min<uint32_t>(options.extraPenCount, kMaxExtraPens); i++)
                specs.push_back(options.extraPens[i]);
            std::vector<PenLayout> pens;
            for (size_t i = 0; i < specs.size(); i++)
                pens.push_back(BuildSpinePen(builder, kMultiPenMins[i], kMultiPenSide, kSpineY, specs[i], options.fence));
            if (options.donationBoxes)
                PlaceDonationBoxes(builder, pens);
            for (uint32_t i = 0; i < options.keepers; i++)
                builder.zookeeper();
            for (uint32_t i = 0; i < options.vets; i++)
                builder.vet();
            return OpenIfAsked(builder.entranceFee(options.entranceFee), options).finish();
        }

        constexpr ScenarioOptions With(ScenarioOptions options, auto&& change)
        {
            change(options);
            return options;
        }

        // Every pen has a gate on its east panel so keepers can go in and clean (D-1409).
        constexpr ScenarioOptions kM1Defaults = With(
            ScenarioOptions{ kM1Animals, kM1Keepers, kM1EntranceFee, kM1Troughs, kM1EnrichmentItems, 5, false },
            [](ScenarioOptions& o) { o.gate = true; });

        // M5 species pens: each species' habitat (data/zoo/objects/zoo.animal.*/object.json) met in full.
        // Foliage covers the species' foliageDensity of the 25 tiles, rounded up.
        constexpr ScenarioOptions kM5Capybara = With(kM1Defaults, [](ScenarioOptions& o) {
            o.foliageItems = 10;
            o.ponds = 1;
        });
        constexpr ScenarioOptions kM5Flamingo = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.flamingo";
            o.surface = kSandSurfaceObject;
            o.troughs = 0;
            o.enrichmentItems = 0;
            o.foliageItems = 3;
            o.ponds = 2;
        });
        constexpr ScenarioOptions kM5Tortoise = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.giant_tortoise";
            o.animals = 2;
            o.fence = kSteelFenceObject;
            o.foliageItems = 8;
        });
        constexpr ScenarioOptions kM5Meerkat = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.meerkat";
            o.animals = 4;
            o.surface = kSandSurfaceObject;
            o.enrichmentItems = 2;
            o.foliageItems = 3;
        });
        constexpr ScenarioOptions kM5Zebra = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.zebra";
            o.fence = kSteelFenceObject;
            o.foliageItems = 7;
        });
        // I1 (D-3620, D-3624): the lemur (60% foliage of 25 tiles, a group of 4) and the red panda (70%, a pair) behind
        // steel, which holds their barrierStrength 2. Both want 2 enrichment items and a trough.
        constexpr ScenarioOptions kM5Lemur = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.ring_tailed_lemur";
            o.animals = 4;
            o.fence = kSteelFenceObject;
            o.enrichmentItems = 2;
            o.foliageItems = 15;
        });
        constexpr ScenarioOptions kM5RedPanda = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.red_panda";
            o.animals = 2;
            o.fence = kSteelFenceObject;
            o.enrichmentItems = 2;
            o.foliageItems = 18;
        });
        // I2 (D-3620, D-3624): the giraffe (25% foliage of a 6x6 pen's 36 tiles, which its space need of 10 gives 3
        // animals) and the red kangaroo (15% of 25 tiles, a mob of 3) behind steel, which holds their barrierStrength 2.
        // Both want an enrichment item and a trough, the defaults.
        constexpr ScenarioOptions kM5Giraffe = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.giraffe";
            o.penSize = 6;
            o.fence = kSteelFenceObject;
            o.foliageItems = 9;
        });
        constexpr ScenarioOptions kM5RedKangaroo = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.red_kangaroo";
            o.fence = kSteelFenceObject;
            o.foliageItems = 4;
        });
        // I3 (D-3620, D-3624, D-3628): the lion (25% foliage of a 5x5 pen's 25 tiles, a pride of 2 that its space need of
        // 10 just fits) and the elephant (25% of a 6x6 pen's 36 tiles, a pair at 16 each) behind steel, which holds their
        // barrierStrength 3. The elephant drinks from a shallow pond, not a trough.
        constexpr ScenarioOptions kM5Lion = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.lion";
            o.animals = 2;
            o.fence = kSteelFenceObject;
            o.foliageItems = 7;
        });
        constexpr ScenarioOptions kM5Elephant = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.elephant";
            o.animals = 2;
            o.penSize = 6;
            o.fence = kSteelFenceObject;
            o.troughs = 0;
            o.ponds = 1;
            o.foliageItems = 9;
        });
        // Round 2 pair 1 (D-3655): the gorilla (60% foliage of a 5x5 pen's 25 tiles, a troop of 3 at 8 tiles each) and the
        // white rhino (15% of a 6x6 pen's 36 tiles, a pair at 14 each) behind steel, which holds their barrierStrength 3.
        constexpr ScenarioOptions kM5Gorilla = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.gorilla";
            o.animals = 3;
            o.fence = kSteelFenceObject;
            o.foliageItems = 15;
        });
        constexpr ScenarioOptions kM5WhiteRhino = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.white_rhino";
            o.animals = 2;
            o.penSize = 6;
            o.fence = kSteelFenceObject;
            o.foliageItems = 6;
        });

        // Round 2 pair 2 (D-3655): the Bengal tiger (40% foliage of a 6x6 pen's 36 tiles is 15 items, a pair at 10 each) behind steel,
        // which holds its barrierStrength 3, drinking from a pond it also swims in; and the polar bear in a glass-fronted
        // water exhibit, a 3x4 pool in a 6x6 pen (12 of 36 tiles deep, land 67%), on sand with no foliage.
        constexpr ScenarioOptions kM5Tiger = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.tiger";
            o.animals = 2;
            o.penSize = 6;
            o.fence = kSteelFenceObject;
            o.troughs = 0;
            o.ponds = 1;
            o.foliageItems = 15;
        });
        constexpr ScenarioOptions kM5PolarBear = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.polar_bear";
            o.animals = 2;
            o.penSize = 6;
            o.fence = kSteelFenceObject;
            o.surface = "rct2.terrain_surface.sand";
            o.troughs = 0;
            o.poolSteps = 2;
        });

        // Round 2 pair 3 (D-3655): the hippopotamus and the Nile crocodile in glass-fronted water exhibits. Their land
        // shares (hippo 25 to 50%, crocodile 30 to 60%) need more pool than a 6x6 pen's 12 tiles: the hippo's 9x9 pen digs
        // 42 of 81 (48% land) and carries 17 foliage items (20%, none in the pool); the crocodile's 8x8 digs 30 of 64
        // (53% land) on sand with 7 items (10%).
        constexpr ScenarioOptions kM5Hippo = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.hippo";
            o.animals = 2;
            o.penSize = 9;
            o.fence = kSteelFenceObject;
            o.troughs = 0;
            o.poolSteps = 2;
            o.foliageItems = 17;
        });
        constexpr ScenarioOptions kM5NileCrocodile = With(kM1Defaults, [](ScenarioOptions& o) {
            o.species = "zoo.animal.nile_crocodile";
            o.animals = 2;
            o.penSize = 8;
            o.fence = kSteelFenceObject;
            o.surface = "rct2.terrain_surface.sand";
            o.troughs = 0;
            o.poolSteps = 2;
            o.foliageItems = 7;
        });

        // M6 pens are 4x4: a capybara's full habitat there is 7 foliage items (40% of 16 tiles), a pond and a
        // trough; a meerkat's is sand, 2 foliage items (10%), a trough and 2 logs.
        constexpr PenSpec kM6CapybaraPen{ ScriptedParkBuilder::kDefaultSpecies, kM1Animals, 1, 1, 7, 1, {} };
        constexpr PenSpec kM6DryCapybaraPen{ ScriptedParkBuilder::kDefaultSpecies, kM1Animals, 0, 0, 0, 0, {} };
        constexpr PenSpec kM6MeerkatPen{ "zoo.animal.meerkat", 4, 1, 2, 2, 0, kSandSurfaceObject };

        constexpr ScenarioOptions WithPens(ScenarioOptions options, std::initializer_list<PenSpec> extra)
        {
            const auto& a = *extra.begin();
            options.species = a.species;
            options.animals = a.animals;
            options.troughs = a.troughs;
            options.enrichmentItems = a.enrichmentItems;
            options.foliageItems = a.foliageItems;
            options.ponds = a.ponds;
            options.surface = a.surface;
            options.extraPenCount = 0;
            for (auto it = extra.begin() + 1; it != extra.end(); ++it)
                options.extraPens[options.extraPenCount++] = *it;
            options.keepers = static_cast<uint32_t>(extra.size());
            options.donationBoxes = true;
            return options;
        }

        // M9 (D-1911): 6x6 pens, the park closed by the lifecycle tests (parkOpen=0). The capybara pen holds 9
        // (36 tiles at 4 each); its pond, trough and log stay, foliage covers 40% (15 tiles).
        constexpr ScenarioOptions kM9Capybara = With(kM5Capybara, [](ScenarioOptions& o) {
            o.penSize = 6;
            o.animals = 2;
            o.foliageItems = 15;
        });
        // Zebras' 25% foliage of 36 tiles; 2 logs for the meerkats.
        constexpr ScenarioOptions kM9Savanna = With(kM5Zebra, [](ScenarioOptions& o) {
            o.penSize = 6;
            o.animals = 2;
            o.secondSpecies = "zoo.animal.meerkat";
            o.secondAnimals = 2;
            o.enrichmentItems = 2;
            o.foliageItems = 9;
        });

        // M11 (D-2121): the m1 pen for the care runs. The breach takes the west middle panel out on day 2 and puts it
        // back on day 4; the sick runs make illness 8 times as likely.
        constexpr uint32_t kM11BreachFrom = 2;
        constexpr uint32_t kM11BreachTo = 4;
        constexpr uint8_t kM11IllnessBoost = 8;
        constexpr ScenarioOptions kM11Escape = With(kM1Defaults, [](ScenarioOptions& o) {
            o.breachFromDay = kM11BreachFrom;
            o.breachToDay = kM11BreachTo;
        });
        constexpr ScenarioOptions kM11SickNoVet = With(
            kM1Defaults, [](ScenarioOptions& o) { o.illnessBoost = kM11IllnessBoost; });

        constexpr ScenarioOptions kM6Choice = WithPens(kM1Defaults, { kM6CapybaraPen, kM6DryCapybaraPen });
        constexpr ScenarioOptions kM6Variety = WithPens(kM1Defaults, { kM6CapybaraPen, kM6CapybaraPen, kM6MeerkatPen });

        constexpr std::array kScenarios{
            ScriptedScenario{ "m1-capybara",
                              "32x32 loop park, one 5x5 pen with 3 capybaras, a trough and a log, 1 zookeeper, free entry",
                              kM1Defaults, BuildPenPark },
            ScriptedScenario{ "m1-control", "m1-capybara without the animals (the happiness baseline)",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.animals = 0; }), BuildPenPark },
            ScriptedScenario{ "m4-no-water", "m1-capybara without the trough",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.troughs = 0; }), BuildPenPark },
            ScriptedScenario{ "m4-no-enrichment", "m1-capybara without the log",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.enrichmentItems = 0; }), BuildPenPark },
            ScriptedScenario{ "m4-small-pen", "m1-capybara with the 3 capybaras in a 2x2 pen",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.penSize = 2; }), BuildPenPark },
            ScriptedScenario{ "m4-escape", "m1-capybara with a west fence panel removed after the animals are in",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.openPen = true; }), BuildPenPark },
            ScriptedScenario{ "m5-capybara", "m1-capybara with a pond and foliage on 40% of the pen (its full habitat)",
                              kM5Capybara, BuildPenPark },
            ScriptedScenario{ "m5-flamingo", "3 flamingos in a sand pen with 2 ponds and 3 foliage items", kM5Flamingo,
                              BuildPenPark },
            ScriptedScenario{ "m5-giant-tortoise",
                              "2 giant tortoises behind a steel fence, a trough, a log and 8 foliage items", kM5Tortoise,
                              BuildPenPark },
            ScriptedScenario{ "m5-meerkat", "4 meerkats in a sand pen with a trough, 2 logs and 3 foliage items", kM5Meerkat,
                              BuildPenPark },
            ScriptedScenario{ "m5-zebra", "3 zebras behind a steel fence with a trough, a log and 7 foliage items", kM5Zebra,
                              BuildPenPark },
            ScriptedScenario{ "m5-ring-tailed-lemur",
                              "4 ring-tailed lemurs behind a steel fence with a trough, 2 logs and 15 foliage items", kM5Lemur,
                              BuildPenPark },
            ScriptedScenario{ "m5-red-panda", "2 red pandas behind a steel fence with a trough, 2 logs and 18 foliage items",
                              kM5RedPanda, BuildPenPark },
            ScriptedScenario{ "m5-giraffe",
                              "3 giraffes in a 6x6 pen behind a steel fence with a trough, a log and 9 foliage items",
                              kM5Giraffe, BuildPenPark },
            ScriptedScenario{ "m5-red-kangaroo",
                              "3 red kangaroos behind a steel fence with a trough, a log and 4 foliage items",
                              kM5RedKangaroo, BuildPenPark },
            ScriptedScenario{ "m5-lion", "2 lions behind a steel fence with a trough, a log and 7 foliage items", kM5Lion,
                              BuildPenPark },
            ScriptedScenario{ "m5-elephant",
                              "2 elephants in a 6x6 pen behind a steel fence with a pond, a log and 9 foliage items",
                              kM5Elephant, BuildPenPark },
            ScriptedScenario{ "m5-gorilla", "3 gorillas in a 5x5 pen behind a steel fence with a trough, a log and 15 foliage items",
                              kM5Gorilla, BuildPenPark },
            ScriptedScenario{ "m5-white-rhino",
                              "2 white rhinos in a 6x6 pen behind a steel fence with a trough, a log and 6 foliage items",
                              kM5WhiteRhino, BuildPenPark },
            ScriptedScenario{ "m5-tiger",
                              "2 tigers in a 6x6 pen behind a steel fence with a pond, a log and 15 foliage items", kM5Tiger,
                              BuildPenPark },
            ScriptedScenario{ "m5-polar-bear",
                              "2 polar bears in a 6x6 sand water exhibit, steel with a glass front, a 3x4 pool and a log",
                              kM5PolarBear, BuildPenPark },
            ScriptedScenario{ "m5-hippo",
                              "2 hippos in a 9x9 water exhibit, steel with a glass front, a 6x7 pool, a log and 17 foliage items",
                              kM5Hippo, BuildPenPark },
            ScriptedScenario{ "m5-nile-crocodile",
                              "2 Nile crocodiles in an 8x8 sand water exhibit, steel with a glass front, a 5x6 pool, a log and 7 foliage items",
                              kM5NileCrocodile, BuildPenPark },
            ScriptedScenario{ "m5-savanna", "2 zebras and 2 meerkats (both african_savanna) behind a steel fence",
                              With(kM5Zebra, [](ScenarioOptions& o) {
                                  o.animals = 2;
                                  o.secondSpecies = "zoo.animal.meerkat";
                                  o.secondAnimals = 2;
                                  o.enrichmentItems = 2;
                              }),
                              BuildPenPark },
            ScriptedScenario{ "m5-incompatible", "2 flamingos and 2 giant tortoises (no shared group) behind a steel fence",
                              With(kM5Tortoise, [](ScenarioOptions& o) {
                                  o.species = "zoo.animal.flamingo";
                                  o.secondSpecies = "zoo.animal.giant_tortoise";
                                  o.secondAnimals = 2;
                                  o.ponds = 1;
                              }),
                              BuildPenPark },
            ScriptedScenario{ "m5-weak-fence", "m5-zebra with one west panel swapped for wood after the zebras are in",
                              With(kM5Zebra, [](ScenarioOptions& o) { o.weakPanel = true; }), BuildPenPark },
            ScriptedScenario{ "m6-choice",
                              "spine park: capybara pen A in full habitat, pen B opposite with no water, donation boxes",
                              kM6Choice, BuildMultiPenPark },
            ScriptedScenario{ "m6-variety", "spine park: capybara pens A and B and meerkat pen C, all in full habitat",
                              kM6Variety, BuildMultiPenPark },
            ScriptedScenario{ "m9-breeding", "a capybara pair (one of each sex) in a 6x6 pen in full habitat", kM9Capybara,
                              BuildPenPark },
            ScriptedScenario{ "m9-crowded", "m9-breeding with the pen at its capacity of 9 capybaras",
                              With(kM9Capybara, [](ScenarioOptions& o) { o.animals = 9; }), BuildPenPark },
            ScriptedScenario{ "m9-no-male", "m9-breeding with both capybaras female",
                              With(kM9Capybara, [](ScenarioOptions& o) { o.allFemale = true; }), BuildPenPark },
            ScriptedScenario{ "m9-savanna", "2 zebras and 2 meerkats (one of each sex per species) in a 6x6 steel pen",
                              kM9Savanna, BuildPenPark },
            ScriptedScenario{ "m11-water", "m1-capybara for the care runs: its keeper keeps the trough filled",
                              kM1Defaults, BuildPenPark },
            ScriptedScenario{ "m11-dry", "m11-water with no keeper, so the trough runs dry",
                              With(kM1Defaults, [](ScenarioOptions& o) { o.keepers = 0; }), BuildPenPark },
            ScriptedScenario{ "m11-escape", "m11-water with the west middle panel out from day 2 to day 4 (breach=2..4)",
                              kM11Escape, BuildPenPark },
            ScriptedScenario{ "m11-escape-unmanned", "m11-water with no keeper and the panel out from day 2 for good (breach=2..)",
                              With(kM11Escape, [](ScenarioOptions& o) {
                                  o.keepers = 0;
                                  o.breachToDay = 0;
                              }),
                              BuildPenPark },
            ScriptedScenario{ "m11-sick", "m11-water with illness 8 times as likely (illnessBoost=8) and a vet",
                              With(kM11SickNoVet, [](ScenarioOptions& o) { o.vets = 1; }), BuildPenPark },
            ScriptedScenario{ "m11-sick-novet", "m11-sick without the vet", kM11SickNoVet, BuildPenPark },
        };
    } // namespace

    // Troughs fill the south row from the east, enrichment the north row from the east (away from the
    // feed point on the north-west fences), ponds the row above the troughs from one tile in from the west. Foliage is
    // spread evenly over the tiles left, in row-major order, skipping `keepClear` (a gate's tile).
    PenLayout LayOutPen(
        const TileCoordsXY& min, int32_t side, const PenSpec& spec, std::optional<TileCoordsXY> keepClear)
    {
        return LayOutPen(min, side, side, spec, keepClear);
    }

    PenLayout LayOutPen(
        const TileCoordsXY& min, int32_t width, int32_t depth, const PenSpec& spec, std::optional<TileCoordsXY> keepClear,
        std::span<const TileCoordsXY> avoid)
    {
        PenLayout pen;
        pen.min = min;
        pen.max = { min.x + width - 1, min.y + depth - 1 };
        // Flooding a tile removes the walls on it (WaterSetHeightAction), so ponds keep off the fenced rim.
        const auto pondRow = pen.max.y - 1;
        for (uint32_t i = 0; width > 2 && i < std::min<uint32_t>(spec.ponds, width - 2); i++)
            pen.ponds.push_back({ min.x + 1 + static_cast<int32_t>(i), pondRow });
        // Troughs along the middle row from the east (M17): at a slow walk, a trough in a corner costs the far
        // animals most of a drink's worth of water on the way.
        const auto troughRow = min.y + depth / 2;
        for (uint32_t i = 0; i < std::min(spec.troughs, kMaxPenItems); i++)
        {
            const TileCoordsXY tile{ pen.max.x - 1 - static_cast<int32_t>(i), troughRow };
            pen.troughs.push_back(Contains(pen.ponds, tile) ? TileCoordsXY{ pen.max.x - static_cast<int32_t>(i), pen.max.y } : tile);
        }
        for (uint32_t i = 0; i < std::min(spec.enrichmentItems, kMaxPenItems); i++)
            pen.enrichment.push_back({ pen.max.x - static_cast<int32_t>(i), min.y });

        std::vector<TileCoordsXY> free;
        for (int32_t y = min.y; y <= pen.max.y; y++)
            for (int32_t x = min.x; x <= pen.max.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                if (!Contains(pen.troughs, tile) && !Contains(pen.enrichment, tile) && !Contains(pen.ponds, tile)
                    && tile != keepClear && std::find(avoid.begin(), avoid.end(), tile) == avoid.end())
                    free.push_back(tile);
            }
        const auto count = std::min<size_t>(spec.foliageItems, free.size());
        for (size_t i = 0; i < count; i++)
            pen.foliage.push_back(free[i * free.size() / count]);
        return pen;
    }

    PenLayout LayOutShapedPen(
        std::span<const PenRect> rects, const PenSpec& spec, std::optional<TileCoordsXY> keepClear,
        std::span<const TileCoordsXY> avoid)
    {
        if (rects.empty())
            return {};
        const auto& first = rects.front();
        const auto width = first.max.x - first.min.x + 1;
        const auto depth = first.max.y - first.min.y + 1;
        if (rects.size() == 1)
            return LayOutPen(first.min, width, depth, spec, keepClear, avoid);

        // Fixtures go on the first rectangle exactly as for a plain pen; only the foliage spreads over the union.
        auto fixtureSpec = spec;
        fixtureSpec.foliageItems = 0;
        auto pen = LayOutPen(first.min, width, depth, fixtureSpec, keepClear, avoid);
        pen.tiles = RectUnion(rects);

        std::vector<TileCoordsXY> free;
        for (const auto& tile : pen.tiles)
            if (!Contains(pen.troughs, tile) && !Contains(pen.enrichment, tile) && !Contains(pen.ponds, tile)
                && tile != keepClear && std::find(avoid.begin(), avoid.end(), tile) == avoid.end())
                free.push_back(tile);
        const auto count = std::min<size_t>(spec.foliageItems, free.size());
        for (size_t i = 0; i < count; i++)
            pen.foliage.push_back(free[i * free.size() / count]);
        return pen;
    }

    std::vector<PenEdge> PenBoundaryEdges(std::span<const TileCoordsXY> tiles)
    {
        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        constexpr std::array<TileCoordsXY, 4> kStep{ TileCoordsXY{ -1, 0 }, TileCoordsXY{ 0, 1 }, TileCoordsXY{ 1, 0 },
                                                     TileCoordsXY{ 0, -1 } };
        std::vector<TileCoordsXY> sorted(tiles.begin(), tiles.end());
        std::sort(sorted.begin(), sorted.end(), RowMajorBefore);
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
        std::vector<PenEdge> edges;
        for (const auto& tile : sorted)
            for (Direction edge = 0; edge < kStep.size(); edge++)
            {
                const TileCoordsXY across{ tile.x + kStep[edge].x, tile.y + kStep[edge].y };
                if (!std::binary_search(sorted.begin(), sorted.end(), across, RowMajorBefore))
                    edges.push_back({ tile, edge });
            }
        return edges;
    }

    void PlaceAnimals(
        ScriptedParkBuilder& builder, const PenLayout& pen, uint32_t first, uint32_t count, std::string_view species,
        std::optional<AnimalSex> sex)
    {
        // Row by row from the middle row, wrapping round the pen (tiles may hold several animals).
        const auto penWidth = pen.max.x - pen.min.x + 1;
        const auto penHeight = pen.max.y - pen.min.y + 1;
        const auto startRow = penHeight / 2;
        for (int32_t i = static_cast<int32_t>(first); i < static_cast<int32_t>(first + count); i++)
        {
            const auto row = (startRow + i / penWidth) % penHeight;
            builder.animal({ pen.min.x + i % penWidth, pen.min.y + row }, species, sex);
        }
    }

    void PlaceHabitat(ScriptedParkBuilder& builder, const PenLayout& pen, std::string_view surface)
    {
        if (!surface.empty() && pen.tiles.empty())
            builder.surface(pen.min, pen.max, surface);
        else if (!surface.empty())
            for (const auto& tile : pen.tiles)
                builder.surface(tile, tile, surface);
        for (const auto& tile : pen.ponds)
            builder.pond(tile);
        for (const auto& tile : pen.troughs)
            builder.scenery(tile, kTroughObject);
        for (const auto& tile : pen.enrichment)
            builder.scenery(tile, kEnrichmentLogObject);
        for (size_t i = 0; i < pen.foliage.size(); i++)
            builder.scenery(pen.foliage[i], kFoliageObjects[i % kFoliageObjects.size()], static_cast<Direction>(i % 4));
    }

    PenLayout BuildSpinePen(
        ScriptedParkBuilder& builder, const TileCoordsXY& min, int32_t side, int32_t spineY, const PenSpec& spec,
        std::string_view fence, int32_t depth)
    {
        const auto rows = depth > 0 ? depth : side;
        const auto pen = LayOutPen(min, side, rows, spec, SpineGate(min, rows, spineY));
        BuildLaidOutSpinePen(builder, pen, spineY, spec, fence);
        return pen;
    }

    TileCoordsXY SpineGate(const TileCoordsXY& min, int32_t depth, int32_t spineY)
    {
        return { min.x, min.y < spineY ? min.y + depth - 1 : min.y };
    }

    void BuildLaidOutSpinePen(
        ScriptedParkBuilder& builder, const PenLayout& pen, int32_t spineY, const PenSpec& spec, std::string_view fence)
    {
        const bool isNorth = pen.min.y < spineY;
        const auto gate = SpineGate(pen.min, pen.max.y - pen.min.y + 1, spineY);
        const Direction towardsSpine = isNorth ? 1 : 3;
        builder.fenceRect(pen.min, pen.max, fence);
        PlaceHabitat(builder, pen, spec.surface);
        PlaceAnimals(builder, pen, 0, spec.animals, spec.species);
        builder.removeFence(gate, towardsSpine).fence(gate, towardsSpine, kGateObject);
    }

    std::span<const ScriptedScenario> ScriptedScenarios()
    {
        return kScenarios;
    }

    const ScriptedScenario* FindScriptedScenario(std::string_view name)
    {
        const auto it = std::find_if(
            kScenarios.begin(), kScenarios.end(), [name](const ScriptedScenario& s) { return s.name == name; });
        return it == kScenarios.end() ? nullptr : &*it;
    }

    std::vector<ScenarioEvent> ScriptedScenarioEvents(const ScriptedScenario& scenario, const ScenarioOptions& options)
    {
        const bool repaired = options.breachToDay != 0;
        if (scenario.build != BuildPenPark || options.breachFromDay == 0
            || (repaired && options.breachToDay <= options.breachFromDay))
            return {};
        const auto panel = PenWestMiddle(options);
        const auto fence = options.fence;
        std::vector<ScenarioEvent> events{
            { options.breachFromDay, "breach", [panel](ScriptedParkBuilder& b) { b.removeFence(panel, 0); } },
        };
        if (repaired)
            events.push_back({ options.breachToDay, "repair", [panel, fence](ScriptedParkBuilder& b) { b.fence(panel, 0, fence); } });
        return events;
    }
} // namespace OpenRCT2::Zoo
