# Plan: M31 scenario pack (generator and first 3)

Spec: `docs/zoo/specs/2026-11-30-m31-scenario-pack.md`. If they conflict, the spec wins. Base: `zoo/foundation` @ 954c2ae035. M32 is out of scope, but the generator must cover all 8 terrain styles and all 3 prebuilt levels.

## Settled questions (code evidence)
- **Shared code.** `replica/` stays the shared library; no package rename. `fictional/` imports from it. The parts that are already generic:
  - `paths.build_network` (`paths.py:406`), `pens.grow/separate` (`pens.py:48,107`), `queues.plan` (`queues.py:22`)
  - `terrain.resolve_terrain` (`terrain.py:104`), `water.rasterise` (`water.py:246`), `regions`, `vegetation.scatter_entries/pen_scatter`
  - `track`, `deadends.dead_ends` (it reads the emitted JSON), `validate.check`, `make_replica.png_bytes`
- **OSM- or Bronx-specific parts:**
  - `osm.py`, `paths.footway_polylines`, `outlines.ZONES`, `park.load_elevation` and all of `tables.py`
  - `emit.layout_json`, which hardcodes the name, objective, finances, fee and `category: "challenging"` (`emit.py:6`, ~24-112)
  - The `Park` methods that read `tables` directly: `place_houses` 441, `plan_house_access` 503, `plan_queue_beside` 513, `lay_shops` 818, `prune_stubs` 930
  - S3 moves the logic of those methods into module functions; `Park` delegates to them, so nothing is forked.
- **Layout schema** (`LayoutParse.cpp:618-712`):
  - `schemaVersion` must be 1. Unknown keys are errors at every level (`LayoutJson.cpp:188-197`).
  - The rest is already there: `finances{cash,loan,maxLoan}`, `research.steps[]`, `unloadSpecies`, `scenario{name,details,category,objective}`, `staff`, `startingGuests` (0..2000), `shops[]`.
  - Missing: animal health, illness, needs and dung. Debt is just `finances.loan` near `maxLoan` with low cash.
- **Engine state for a rundown zoo exists:**
  - `Animal.condition` (ill/injured), `health`, and needs such as `fullness`, `thirst` and `welfare` (`Animal.h:91-190`).
  - `ScriptedParkBuilder::animalCondition(AnimalNeeds)` (`ScriptedParkBuilder.h:247`).
  - Dung entities (`DungLevel.h`). Illness never heals without a vet (`Care.cpp:74-99`). There is no barrier wear.
- **Players:** `FindStarterScenarioPlayer` (`StarterScenarios.cpp:810`) only matches the 5 starters. For any other park, `player=N` fails with "no scripted player" (`ZooSim.cpp:358-369`).
  - Reusable blocks: `Step`, `Repeat`, `SurveyPens`, `CanAfford`, `RestockStep` (`ScenarioPlayers.h`).
  - The pen helpers `Pen/Aviary/WaterExhibit/CanAffordPen` sit in `StarterScenarios.cpp:172-257`.
- **Categories:** zoo parks fall into the Other tab (source `other`, `ScenarioSources.cpp:389`), with category headings drawn within it (`ScenarioSelect.cpp:714`). Category `real` renders as `STR_3067 "Real" Parks` (`en-GB.txt:2070`). Bronx is currently `challenging` (`bronx-v1.json:4013`).
- **Packaging:** `CMakeLists.txt:512` (`install(DIRECTORY …/scenario/zoo)`) and `src/openrct2-ui/CMakeLists.txt:259` (`file(COPY)`) only ever add files. `zoo-package-mac.sh:52-58` never clears the folder. The retired parks are still in `build-app/` and `dist/`.
- **Objectives:** `ZooObjectiveProgress` returns per mille (`ZooObjectives.cpp:181`), so 60% is 600. The deadline is `MONTH_COUNT × year` months (`:210`).
- **Costs:** 160×160 runs at about 0.15 s per sim day (D-3712). A Harebell run to its deadline takes about 2.5 s CPU (`DECISIONS.md:1887`).

## Decisions the spec didn't settle (orchestrator proposes, Evan can veto)
- **D-3802 Real Zoos heading.**
  - Bronx gets `category: real`.
  - In `ScenarioSelect`, the `real` heading reads a new `STR_ZOO_REAL_ZOOS` ("Real Zoos") only for entries under `scenario/zoo/`. RCT real parks are unchanged.
  - If vetoed: keep "Real Parks" and drop the string.
- **D-3803 Additive layout keys, schemaVersion stays 1.** Every new key is optional, and leaving it out changes nothing.
  - `pens[].animals[].state`: `{ill:0..count, health:1..255, needs:{<AnimalNeeds fields>}}`.
  - `pens[].dung`: 0..64 piles.
  - v0 pin: `ZooLayoutPin.PreM29LayoutsBuildUnchanged` (bronx-v0, scale-160, duckweed digests) and `ShippedParkMatchesTheBuilder` stay byte-identical.
- **D-3804 Rundown with no further keys:**
  - "Poorly sized" means pens at 60-75% of the species' space.
  - "Poor condition" means dung, low needs and ill animals.
  - "Dated stalls" means 1-2 basic `rct2.ride.*` stalls, picked by the generator. There is no `buildDate` key (YAGNI).
- **D-3805 Generic player is explicit:** `--set player=generic` (a new strategy). Starters keep their competent and medium players, and the lookup order is unchanged.
- **D-3806 The 30-day check is a gtest, not `--check`:**
  - It uses `RunZooSim` with the do-nothing player and the layout's own staff.
  - It asserts 0 deaths, every animal housed, and every pen gate, house and stall reachable (`LayoutReachability`).
  - The `zoo-sim --check` CLI is unchanged. Rundown recipes ship with ≥1 vet.
- **D-3807 Seeds:** "2 seeds" means 2 sim seeds (4, 9) on one recipe map. Expert scenarios also run both seeds at the ≥600‰ bar.
- **D-3808 Empty level:** the main path is the entrance spine plus a closed loop, so the no-dead-end rule holds. The generator leaves flat, owned expansion plots beside the loop for the player.
- **D-3809 Outputs:**
  - Layouts go to `data/zoo/fictional/<id>.json` plus `-height.png`. Parks go to `data/zoo/scenarios/<id>.park`.
  - Recipes carry `recipeVersion: 1`, and unknown keys are errors.

## Generator design (S4-S5)
- **Terrain:** stdlib only, `random.Random(seed)`, value-noise fBm in land-height units. Each style is a short list of operators, followed by `terrain.resolve_terrain` and `water.rasterise`.
  - meadow: low rolling ground.
  - valley-river: a valley profile with a river carved edge to edge (1-wide at crossing points).
  - forest: rolling ground plus dense RCT2 tree scatter outside pens.
  - coast: a gradient into the sea along one edge, with a beach band.
  - island: radial falloff, every edge wet, and a path causeway from the peep-spawn edge.
  - quarry: a stepped pit with a flat floor and terraces.
  - highland: high amplitude, ridges and plateaus, with relief kept under the build ceiling.
  - delta: 2 or more branching channels into the sea.
  - Every style asserts its invariant and a minimum share of flat, dry, buildable land.
- **Placement:**
  1. Entrance on the dry edge.
  2. Spine by least-cost search (slope + wet); loop around the buildable centre.
  3. Pens grown with `pens.grow` from seeds along the loop's outer side, with area = Σ species space × count from `zoo.animal.*` (S5 verifies the field).
  4. Every pen touches a walking path.
  5. Houses beside the path, queues via `queues.plan`, stalls (`rct2.ride.*` only) near the entrance.
  6. `prune_stubs`, then `deadends.dead_ends` must return empty.
- **Determinism:** never iterate over sets of strings. The tests run the generator in two subprocesses with different `PYTHONHASHSEED` and compare bytes.

## Steps
All C++ checks run from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user"` and `*Name*` filters (TEST_P). Builds: `heavy ninja -C build -j8 openrct2-cli OpenRCT2Tests`, in the background. Python: `python3 -m unittest discover -s tools/zoo-layout/tests`. RCT2 mode only.

**S1 · implement (low): packaging fix, D-3801 (engine lane)**
- `tools/zoo-package-mac.sh`:
  - Before `cmake --install`, delete `$BUILD/OpenRCT2.app/Contents/Resources/scenario/zoo`.
  - After install, compare that folder's `.park` list with `data/zoo/scenarios/` and exit non-zero on any difference.
- Glue script, so the TDD exception applies (noted in the commit). Verify: run the script directly (it calls `heavy` itself; never wrap it in `heavy`). The bundle has 6 parks and no bramble-hill, willow-meadow or old-quarry.

**S2 · implement (medium): Real Zoos group (engine lane, after S1)**
- Files:
  - `emit.py`: `category` becomes `real`.
  - Regenerate `bronx-v1.json`, then `zoo buildpark` to produce `bronx-zoo.park`.
  - `ScenarioSelect.cpp`: the heading picks `STR_ZOO_REAL_ZOOS` via a pure `ScenarioCategoryHeading(category, isZooPath)`.
  - `en-GB.txt` and the string ids.
- Failing tests first:
  - `ZooReplicaScenario.ScenarioListShowsBronxZooAsReal`: category `real`.
  - `ZooScenarioSelect.RealHeadingIsRealZoosOnlyForZooParks`.
  - Python `test_replica_emit`: category is `real`.
- Verify: `*ZooReplica*:*ZooScenarioSelect*:*ZooStarterScenarios*`, plus the Python suite.

**S3 · implement.hard: replica core API, no behaviour change (Python lane, rebases on S2's emit.py line)**
- `emit.layout_json(..., meta)`, with `tables.BRONX_META` holding the name, details, category, objective, finances, fee, guests, staff, credits and seed.
- New `replica/access.py` (house access and queue-beside) and `replica/stubs.py` (prune). They take plain tile sets and callbacks; `Park` delegates to them.
- Failing test: `tests/test_replica_core.py` runs prune, house access and emit on a hand-built 20×20 grid with non-Bronx meta.
- The existing committed-file check in `test_replica_emit.py:113` must pass with no regeneration.
- Stop line: if bronx-v1 changes by even one byte, stop and raise; don't regenerate.

**S4 · implement.hard: recipe schema and procedural terrain (Python lane, after S3)**
- `tools/zoo-layout/fictional/recipe.py`:
  - `load(path) -> Recipe`, a frozen dataclass.
  - Errors name the JSON path and say "expected one of".
  - It validates tier, size ∈ {64, 96, 128}, style, level, money (loan ≤ maxLoan), species ids against `data/zoo/objects`, and objective kind and fields.
- `fictional/terrain.py`: `generate(style, size, seed) -> (heights, water, plots)`.
- Failing tests:
  - `tests/test_fictional_recipe.py`: rejection cases and a round trip.
  - `tests/test_fictional_terrain.py`:
    - one invariant test per style;
    - every style resolves under `terrain.resolve_terrain`;
    - deterministic across hash seeds;
    - buildable share ≥ the style's floor;
    - highland stays within the ceiling.

**S5 · implement.hard: placement, levels, emit, CLI (Python lane, after S4; the D-3803 emit needs S6's keys)**
- `fictional/layout.py`: `build(recipe) -> layout dict`, using the placement described above.
- Prebuilt levels: `empty` per D-3808; `rundown` per D-3804 using the `state`/`dung` keys; `working` adds pens, stalls and `startingGuests`.
- New `tools/zoo-layout/make_fictional.py <recipe…|--all> [out_dir]`.
- Fixtures: 8 test recipes at 64×64 in `tools/zoo-layout/tests/fixtures/recipes/`, one per style. They rotate levels so that each level appears at least twice. Their layouts are committed to `test/tests/testdata/zoo/layouts/pack/`.
- Failing tests in `tests/test_fictional_layout.py`, run for every fixture:
  - no non-queue dead ends;
  - every pen reachable and touching a walking path;
  - every shop an `rct2.ride.*` object;
  - pen area within the level's band;
  - committed fixtures match a fresh build.

**S6 · implement.hard: D-3803 keys in C++ (engine lane, after S2; parallel with S3-S5)**
- Files:
  - `ParkLayout.h`: `LayoutAnimalState`, `LayoutPen::dung`.
  - Parse in a new `LayoutPrebuiltParse.cpp` (`LayoutParse.cpp` is ~800 lines); one line in `ReadDocument`.
  - Validation: `ill` ≤ count, `health` > 0.
  - `LayoutBuilder`: after animals spawn, apply needs via `animalCondition`, plus a new `ScriptedParkBuilder::animalHealth/illness` setter. Dung piles go on seeded pen tiles.
  - Add the new sources to CMake and MSBuild (`test_check_msbuild_sync.py`).
- Failing tests in `ZooLayoutPrebuiltTests.cpp`:
  - `IllAnimalsLoadIll`
  - `NeedsApplyAfterSpawn`
  - `DungPilesPlaced`
  - `IllAboveCountIsRejected`
  - `AbsentKeysBuildUnchanged`
- Verify: `*ZooLayoutPrebuilt*:*ZooLayoutPin*:*ZooFormatPin*:*ZooReplicaScenario*`.

**S7 · implement.hard: generic auto-player (engine lane, after S6)**
- Step 1, a pure move: `Pen/Aviary/WaterExhibit/CanAffordPen` go from `StarterScenarios.cpp` to `ScenarioPlayers`. These must stay green: `CommittedParksMatchTheBuilder` and `PlayerRunIsDeterministicAndSurvivesReload`.
- Step 2, new `scenario/GenericPlayer.{h,cpp}`. It builds `Steps` from the park state and the objective:
  - Hire a vet on day 1, then keepers at 1 per N animals.
  - Hire a vet whenever an animal is ill.
  - `RestockStep` as it exists.
  - When `CanAffordPen` passes with a reserve, place a new pen on a flat owned rectangle that touches a footpath (`FindPenSite`), sized from the species' space.
  - Species choice by objective: `animalsBy` → cheapest per head; `speciesCount` → a new species; `avgWelfareBy` → fewer animals in bigger pens; `birthsBy` → a male and female pair of one breeder.
  - Keep cash ≥ 0, and never take a loan beyond `maxLoan`.
  - Register `player=generic` in `ZooSimCommands`/`ResolvePlayer`.
- Failing tests:
  - `ZooGenericPlayer.BuildsAPenBesidePathWhenAffordable`
  - `.NeverGoesBelowZeroCash`
  - `.HiresVetForIllAnimal`
  - `.BuysABreedingPairForBirthsBy`
  - `.RunIsDeterministicAndSurvivesReload`
  - `ZooGenericPlayerLong.WinsDuckweedCommon`, which shows the generalisation matches a competent player.

**S8 · implement (high): the 3 recipes and their pins (after S5, S6 and S7 are merged to `zoo/m31-pack`)**
- Recipes in `data/zoo/recipes/`:
  - `cobble-green.json`: beginner, meadow, empty, 64.
  - `ironworks-wildlife-park.json`: challenging, quarry, rundown, 96.
  - `frostfell-ridge.json`: expert, highland, empty, birthsBy, 96.
- Generate with `make_fictional.py`, then `zoo buildpark` into `data/zoo/scenarios/`. New `tools/zoo-layout/build_pack.sh` chains the two for `--all`.
- Failing tests in new `ZooScenarioPackTests.cpp`, TEST_P over `data/zoo/recipes`:
  - `ZooScenarioPack.ShippedParkMatchesTheBuilder`
  - `.ListedWithItsTier`: scenario repository scan for name and category.
  - `.EveryFixtureLayoutBuilds`: the 8 S5 fixtures.
  - `.LoadsWithItsFinancesAndObjective`.
- Initial tuning uses only `zoo-sim … --set player=generic`.

**S9 · implement.hard: winnability (after S8; recipe edits only, never the engine)**
- `ZooScenarioPackLong`, gated by `ZOO_LONG_TESTS`, one TEST_P case per (scenario, seed):
  - `WinsUnderGenericPlayer`: beginner and challenging. The run stops as soon as `IsZooObjectiveMet`.
  - `ReachesSixtyPercentByDeadline`: expert, ≥600‰.
  - `ThirtyDaysNoDeathsAndConnected`: D-3806, for scenarios that start with animals (Ironworks).
- Each case prints build ms and sim ms per day.
- CPU budget: ≤120 s per case, and the M31 pack ≤8 min CPU in total.
  - Stop line: any case over 180 s, or a scenario that needs engine tuning to win, means stop and raise.
  - M32 adds 20 cases, about 30 min worst case, so early exit is mandatory and timings go into DECISIONS.

**S10 · implement (medium): docs and captures (after S9)**
- `BUILD.md`: a new `###` recipe-schema section under §7, after the layout-park sections (~l.430), plus `state`/`dung` added to the layout keys.
- DECISIONS: D-3795..D-3809 with the gate results and timings.
- RCT2-mode captures of each scenario's opening view and of the Other tab showing the Beginner, Challenging, Expert and Real Zoos headings. Return the paths; the orchestrator copies them to `~/.leo/agents/zoo-screenshots/m31/`. They are never committed.

## Order and parallelism
1. Engine lane: S1 → S2 → S6 → S7. Python lane: S3 (rebased on S2) → S4 → S5. S5's rundown emit can land before S6, but its buildpark check waits for S6.
2. Review each step, then merge into `zoo/m31-pack`. Then S8 → S9 → S10.
3. Review bar: P0/P1, plus anything a realistic recipe or a player can hit; at most 2 rounds. S1 and S10 get 1 round.

## Gates (at the lane merge and at the final merge)
1. `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background), then `heavy ninja -C build install` and `build/openrct2 scan-objects`.
2. The Python suite, including the hash-seed determinism tests.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long tests: `ZOO_LONG_TESTS=1 … heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`. This includes the pack and `WinsDuckweedCommon`. No seed edits; on failure, stop.
5. RCT2 audit tours and `sprite_audit.py --widget-strict --world-strict`.
6. Pins unchanged: `ZooLayoutPin`, ReplayTests, ZooUpstreamParity, ZooFormatPin, `CommittedParksMatchTheBuilder`, the scenario pins and ZooTitle. The only allowed drift is bronx-zoo.park's category from S2; anything else means stop.
7. `tools/zoo-package-mac.sh` (not under `heavy`) passes its self-check, and the Mac build is posted to Evan.
8. Captures are posted, and DECISIONS is updated.

## Risks and open questions
- **The S3 refactor may not stay byte-identical** (`park.py` is 942 lines). Stop line as in S3. The fallback is `fictional/` calling only the module-level functions plus copies of the 3 small helpers, which needs Evan's OK because it is a fork.
- **Pen sites on slopes (highland, quarry).** If `FindPenSite` finds no flat land, the generic player is stuck. The mitigation is the generator's flat expansion plots (D-3808). The player never levels land unless S7 shows it's needed (logged).
- **Ill animals die without a vet**, which breaks D-3806. Rundown recipes ship a vet and health ≥ 150. Measured in S9.
- **CPU on 96 and 128 maps** with `startingGuests` (guests dominate the cost). Grand Delta at 128×128 in M32 is the worst case; S9 timings decide its budget.
- **Unverified:**
  - the space-per-animal field in `zoo.animal.*/object.json` (S5 checks it);
  - whether `install(DIRECTORY)` writes into the app bundle on Mac, or only `file(COPY)` does (S1's self-check settles it);
  - `MONTH_COUNT` and the exact days to each deadline (S9 reads them).
- **Spec text vs the engine.** D-3800 says "`zoo-sim --check` with 0 deaths and every path connected", but `--check` only checks housing. D-3806 covers this. D-3795 says Bronx "uses the engine's `real` category": that is kept, plus the heading override in D-3802.
- **Island causeway:** a path bridge from the map edge. If `paths[].bridge` can't span the strait, the island keeps a 1-tile land neck (logged).
- **Every pack park needs RCT2 data** (stalls and trees are `rct2.*`). The pack tests skip without it, as `ZooStarterScenariosRides` does.
