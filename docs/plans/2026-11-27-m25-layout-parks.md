# Plan: M25 data-driven park layouts

Spec: `docs/zoo/specs/2026-11-27-m25-layout-parks.md` (the source of truth if this plan disagrees with it). Base: `zoo/foundation` @ 75a8f9aabf. Drafted by a `plan` dispatch from 3 explore passes. The file:line refs come from those passes.

## What exists today
- **JSON.** nlohmann via `json_t` (`core/Json.hpp:22`), with helpers `Json::ReadFromFile`/`GetString`/`GetNumber`/`AsArray`. Zoo code and the tests already link it. No new dependency.
- **Builder.** `ScriptedParkBuilder` makes every change through a GameAction, and the first failure wins. `flatLand` calls `LandSetHeightAction(tile, h, 0)` on interior tiles in row-major order and skips tiles already flat at `h` (`ScriptedParkBuilder.cpp:239`). Paths are always laid flat (`:366`). There is no public water call: `pool()` digs and floods internally.
- **Pen helpers.** `LayOutPen` takes any width and depth. `kMaxPenSize = 9` only clamps `BuildPenPark`/`PenWestMiddle` (`Scenarios.cpp:74,85`) and bounds `zoo-sim --set` (`ZooSim.cpp:136-156`). The constants derived from it are `kMaxPonds` and `kMaxFoliageItems`.
- **Detector.** BFS over any tile set, so L-shaped and multi-rect pens already work. The cap test is `region.size() >= maxTiles` before each insert (`EnclosureDetector.cpp:289`), so **exactly 1024 tiles (32×32) passes and 1025 fails** with `tooLarge`. The cap applies only with `requireEmptyTiles`. The detector reruns only when `enclosuresDirty` is set, never per tick.
- **PNG.** `PngTerrainGenerator` decodes into a file-static global and calls `ContextShowError`. It writes `SurfaceElement`s directly and smooths with `smoothMap`, which bypasses GameActions. Its height mapping wraps a `uint8_t` when `(high-low)*2 ≥ 256` (`.cpp:203`). Pixel (x,y) becomes tile (y+1,x+1).
- **Parity.** `CommittedParksMatchTheBuilder` (`ZooStarterScenarioTests.cpp:230`) compares per-chunk payloads from `ParkChunks` (`ZooParkChunks.cpp`) after erasing `kAuthoringChunkId`. `BuildIgnoresThePreviousPark` already applies the same comparison to two in-memory builds.
- **Starter to port.** Duckweed Common is the simplest: shared spine, 3 `BuildSpinePen` pens, 1 keeper, plus research, scenery groups, objective and finances (`StarterScenarios.cpp:299,813-848`).

## Where the spec doesn't work as written, and what I'd change
1. **"Slopes handled by the engine's own actions."** `LandRaise`, `LandLower` and `LandSmooth` are mountain-tool range actions. None of them sets an arbitrary per-tile height field with consistent neighbours. The engine's own smoothing (`smoothMap`/`smoothTileWeak`) writes the map directly. **Change:** compute each tile's slope in a pure, tested function and apply every tile through `LandSetHeightAction(tile, h, slope)`. Every change still goes through a GameAction. (D-3701)
2. **"Reuse PngTerrainGenerator, don't fork."** Only its pixel decode is reusable. **Change:** extract the pixel-to-`HeightMap` decode into a free function that the generator and the loader both call. No change to generator behaviour. Do not reuse its height mapping (it has the wrap bug), its direct writes or its UI errors. (D-3702)
3. **The schema must grow beyond the spec's list for parity.** A starter also sets the RNG seed, scenario info, `unloadSpecies`, object loads, scenery groups, research steps and funding, staff and open. Without these the chunk comparison cannot match. (D-3700, D-3709)
4. **32 per side is a hard ceiling, not a floor.** 32×32 equals the detector cap exactly. Going past it means raising `kDefaultMaxEnclosureTiles`, which costs every flood in the game. That is out of scope. Pens are capped at ≤32 per side **and** ≤1024 tiles in total. (D-3704)
5. **"zoo-sim --check" in the test** runs in-process (`RunZooSim` with `check = true`, as `ZooStarterScenarioTests::runScenario` does). The CLI binary is checked at the gate.
6. **Validating object ids needs the object repository.** Validation therefore runs in two passes before any builder call: a pure schema pass, then an object pass.

## Decisions (D-3700..D-3712, written to `docs/zoo/DECISIONS.md` at each merge point)
Heading: `## M25 data-driven park layouts (D-3700..D-3712) (plan docs/plans/2026-11-27-m25-layout-parks.md, 2026-11-27)`. Each entry uses the existing `- **D-37xx: title.** …` form. D-3674..D-3699 stay unused because the spec reserves the 37xx block.

- **D-3700, schema v1.** Strict keys: an unknown key is an error.
  - Tiles are `[x,y]`. Rects are `[x0,y0,x1,y1]`, inclusive. Usable tiles are 1..size-2.
  - Heights and water levels use land-height units, as `flatLand(14)` does. They must be even and within the engine's min/max land height.
  - Money is in pounds, converted exactly as the `_GBP` literal converts.
  - Directions are named `west|south|east|north` = `Direction 0|1|2|3`, matching the existing comments: west fence 0, spine-ward 1 (+y), east gate 2, glass north 3 (-y).
- **D-3701, terrain.** All terrain inputs fold into one height grid, in this order: `baseHeight`, then `heightmap`, then `regions` (absolute `height` or relative `raise`, which may be negative).
  - `SettleSlopes` raises a corner when any of its 3 corner neighbours is at least one step higher.
  - A tile with all 4 corners raised becomes one step higher and flat. This repeats until nothing changes.
  - Larger drops stay cliffs on the high side. No direct writes, no mountain tool.
- **D-3702, PNG.** The PNG path is relative to the layout file and must stay inside its directory (no absolute paths, no escaping `..`). Orientation is the generator's. Mapping is linear from `low` to `high`, floored to even, so v=0 gives `low` and v=255 gives `high`. No blur in v1; it is logged as a follow-up.
- **D-3703, water bodies.** Each body is `{level, rects}`. Only tiles whose surface is below the level flood. Bodies may not touch pen tiles, paths, the entrance or shops. Pen pools stay a separate per-pen feature.
- **D-3704, pen cap.** `kMaxPenSize = 32`, with `static_assert(kMaxPenSize*kMaxPenSize <= kDefaultMaxEnclosureTiles)`. `BuildPenPark`'s map becomes `max(32, side + 16)`, so every pen of 9 or less keeps its 32×32 map and its pins.
- **D-3705, shaped pens.** A pen is a union of 1..n rects, at most 1024 tiles in total.
  - A single rect fences with `fenceRect`. A multi-rect pen fences the union's outer boundary edges.
  - Troughs, enrichment and ponds are laid out on `rects[0]` exactly as `LayOutPen` does. Foliage spreads over the union's free tiles in row-major order.
  - A single-rect pen goes through `LayOutPen` itself, unchanged.
- **D-3706, pens on terrain.** Sloped pens are allowed. After building, every pen must be detected as one enclosure whose tiles equal its own, or the build fails with the pen's path.
- **D-3707, paths follow terrain.** Path segments are straight runs. A tile on a one-side ramp along the run gets a sloped path. A corner or valley slope under a path, entrance or shop is a validation error.
- **D-3708, rides deferred.** Rides wait: track pieces have no declarative form yet. Shops and kiosks use `builder.shop`.
- **D-3709, loader phase order** (fixed, mirrors `BuildStarterScenario`):
  1. seed, map, terrain
  2. ownership, entrance, paths, spawns
  3. scenario info and objective, `unloadSpecies`, objects, scenery groups
  4. water
  5. pens, in file order. Within a pen: pool, fence or glass, habitat, animals, gate.
  6. scenery, path additions, shops
  7. staff (zookeepers, then vets)
  8. entrance fee, uninvented groups, research steps, funding
  9. finances, open, finish
- **D-3710, validation and output.** Every error is collected, capped at 50, as `<file>: <json-path>: <message>`. Build failures carry the path of the element being built. The CLI writes `<out>.tmp` and renames it only on success, so a failed build saves nothing.
- **D-3711, fixtures.** Layout fixtures live in `test/tests/testdata/zoo/layouts/`. The scale fixture comes from a deterministic stdlib script. The parity starter is Duckweed Common.
- **D-3712, measured runtimes and gate results**, filled in at the end: build ms, sim ms per day at 160×160, and the 32-pen cost.

## Schema (concise example)
```json
{ "schemaVersion": 1, "seed": [1592590337, 1592590338],
  "map": { "width": 160, "height": 160 },
  "terrain": { "baseHeight": 14,
    "heightmap": { "png": "scale-160-height.png", "origin": [1, 1], "low": 14, "high": 26 },
    "regions": [ { "rect": [40, 10, 60, 30], "raise": 2 }, { "rect": [70, 1, 73, 158], "height": 12 } ] },
  "water": [ { "level": 14, "rects": [[70, 1, 73, 158]] } ],
  "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
  "entrance": { "tile": [3, 16], "facing": "east" },
  "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16], "queue": false } ],
  "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
  "scenario": { "name": "Duckweed Common", "details": "…", "category": "beginner",
                "objective": { "kind": "animalsBy", "year": 2, "target": 18 } },
  "unloadSpecies": [], "objects": ["rct2.footpath_surface.queue_blue"],
  "sceneryGroups": ["rct2.scenery_group.scgpathx", "rct2.scenery_group.scgwater"],
  "pens": [ { "rects": [[8, 10, 11, 15], [12, 13, 14, 15]], "barrier": "zoo.wall.fence_steel",
      "gate": { "tile": [8, 15], "edge": "south", "object": "zoo.wall.fence_gate" },
      "surface": "rct2.terrain_surface.sand",
      "habitat": { "troughs": 1, "enrichment": 1, "foliage": 6, "ponds": 0 },
      "pool": { "rects": [[9, 11, 10, 14]], "depth": 2, "glass": "north" },
      "animals": [ { "species": "zoo.animal.zebra", "count": 2, "sex": "female" } ] } ],
  "scenery": [ { "tile": [30, 20], "object": "zoo.scenery_small.tree", "facing": "north" } ],
  "pathAdditions": [ { "tile": [10, 16], "object": "zoo.footpath_addition.donation_box" } ],
  "shops": [ { "object": "rct2.ride.burgb", "tile": [12, 18], "facing": "north" } ],
  "staff": { "zookeepers": 1, "vets": 0 },
  "research": { "funding": "normal", "uninventedSceneryGroups": ["rct2.scenery_group.scgwater"],
    "steps": [ { "animals": { "invented": ["zoo.animal.flamingo"], "uninvented": [] } },
               { "rides": { "invented": ["rct2.ride.mgr1"], "uninvented": [] } } ] },
  "finances": { "cash": 500.00, "loan": 4000.00, "maxLoan": 4000.00, "entranceFee": 3.80 },
  "open": true }
```
- The objective's other fields mirror `ZooObjectiveSpec` (`ZooObjectives.h`).
- `glass` is allowed only on a single-rect pen.
- Per pen: `troughs` and `enrichment` ≤ `kMaxPenItems`, `ponds` ≤ width-2, and `foliage` ≤ the pen's free tiles. Over a limit is an error, never a silent clamp.

**Error format:**
- `scale-160.json: $.pens[3].rects[0]: overlaps $.pens[1] at tile 40,52`
- `scale-160.json: $.pens[4].animals[0]: animal at 41,60 failed: <action title> / <message>`

`LayoutError { std::string path; std::string message; }`

## Steps
Every step starts test-first. Watch each new test fail before implementing. Each step commits on its branch. Targeted runs go from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user"` and `*Name*` filters, because the TEST_P prefixes skip plain names. Builds run in the background as `heavy ninja -C build -j8 openrct2-cli OpenRCT2Tests`. New test files are added to both `test/tests/CMakeLists.txt` and `tests.vcxproj`.

**S1 · implement, high (worktree `zoo/m25-terrain`): pure terrain model** (D-3701, D-3702).
- Files:
  - new `src/openrct2/zoo/layout/TerrainGrid.{h,cpp}`: `HeightGrid`, `ApplyRegion`, `SettleSlopes → TerrainGrid{height, slope}` using the engine's `kTileSlope*` constants, `HeightsFromImage`
  - `world/map_generator/PngTerrainGenerator.{h,cpp}`: extract `HeightMapFromImage(const Image&)`; the generator calls it with no behaviour change
  - PNG fixtures in `test/tests/testdata/zoo/layouts/` from a stdlib script `tools/zoo-layout/make_fixtures.py`
- Failing tests (new `ZooLayoutTerrainTests.cpp`):
  - `ZooLayoutTerrain.APlateauGetsARingOfOneStepSlopes`
  - `.APitTileIsFilledFlat`
  - `.ACliffKeepsItsLowSideOneStepSloped`
  - `.GreyscaleMapsLowToHighInEvenSteps` (v=0 gives low, v=255 gives high, monotone)
  - `.ImageOrientationMatchesTheMapGenerator` (4×2 PNG with distinct pixels)
- Verify: `./OpenRCT2Tests --gtest_filter='*ZooLayoutTerrain*'`.

**S2 · implement, high (same branch): builder terrain, water and slope-following paths** (D-3701, D-3703, D-3707).
- `ScriptedParkBuilder.{h,cpp}`:
  - `terrain(const TerrainGrid&)`: same tile order and skip rule as `flatLand`
  - `water(tile, level)`: `WaterSetHeightAction`
  - `layPath` derives `FootpathSlope` from the surface and refuses uneven tiles
  - `bool failed() const`
- Failing tests (`ScriptedParkBuilderTests.cpp`):
  - `TerrainGridSetsEveryTilesHeightAndSlope`: absolute check of each tile's surface against the grid
  - `NeighbouringTilesMeetAtEveryCorner`: shared-corner world z is equal except across grid cliffs
  - `AFlatGridMatchesFlatLand`: chunk-equal to `flatLand(14)`
  - `WaterFloodsOnlyTilesBelowTheLevel`
  - `APathUpARampFollowsTheSlope`
  - `APathOnACornerSlopeIsRefused`
- Verify: `--gtest_filter='*ScriptedParkBuilder*:*ZooLayoutTerrain*'`, plus `*CommittedParksMatchTheBuilder*` (flat paths must stay byte-identical).

**S3 · implement, high (worktree `zoo/m25-pens`, parallel with S1/S2): pen cap and shaped pens** (D-3704, D-3705).
- Files:
  - `Scenarios.{h,cpp}`: `kMaxPenSize` 32 plus the static_assert, the `BuildPenPark` map size, and `LayOutShapedPen(rects, spec, keepClear, avoid)`, which delegates to `LayOutPen` for one rect; also `PenBoundaryEdges(tiles)`
  - `ZooSim.cpp` bounds
  - any test that pins penSize, pond or foliage bounds (grep `penSize`), updated to 33 / the new maximums
- Failing tests:
  - `ZooEnclosureDetector.A32By32PenIsEnclosedAndA33By32IsTooLarge` (FakeEnclosureMapView)
  - `ZooLayoutPen.ASingleRectShapedPenLaysOutExactlyAsLayOutPen`
  - `ZooLayoutPen.AnLShapedPenFencesOnlyItsOuterBoundary`
  - `ZooLayoutPen.AnLShapedPenIsOneEnclosure`
  - `ZooScriptedScenario.APenParkTakesA32TilePen`: m1-capybara with penSize=32 builds; the pen detects at 1024 tiles; a 1-day `RunZooSim` check passes
- Measure the ms per sim day of the 32-pen park against penSize=9, and record it for D-3712. **Stop and raise if it is more than 3×.** Unaudited cost sites: animal routing, keeper `PenVisit`, habitat scoring.
- Verify: `--gtest_filter='*EnclosureDetector*:*ZooLayoutPen*:*ZooScriptedScenario*:*ZooSim*'`. All scenario pins must be unchanged.

**Merge point MA:** review S1+S2 and S3 separately, merge both into `zoo/foundation`, then cut `zoo/m25-layouts` from it.

**S4 · implement, high (`zoo/m25-layouts`): parse and validate** (D-3700, D-3710).
- Files: new `zoo/layout/ParkLayout.h` (plain structs), `LayoutParse.{h,cpp}` (`ParseLayout(const json_t&, layoutDir) → {ParkLayout, vector<LayoutError>}`, pure), `LayoutValidate.{h,cpp}` (`CheckLayoutObjects(layout, IObjectRepository&)`; species must be a `zoo.animal.*` animal object; small scenery, wall, surface and ride types are checked).
- Failing tests (`ZooLayoutParseTests.cpp`):
  - `AMinimalLayoutParses`
  - `UnknownKeyNamesItsPath`
  - `WrongSchemaVersionIsRefused`
  - `OutOfMapCoordinateNamesItsPath`
  - `OddOrOutOfRangeHeightIsRefused`
  - `OverlappingPensNameBothPens`
  - `APenOver32ASideOr1024TilesIsRefused`
  - `PathOrWaterInsideAPenIsRefused`
  - `PathOnUnevenGroundIsRefused` (uses `SettleSlopes`)
  - `HeightmapOutsideTheLayoutDirIsRefused`
  - `UnknownObjectIdNamesItsPath`
  - `UnknownSpeciesNamesItsPath`
  - `EveryErrorIsReportedNotJustTheFirst`
- Verify: `--gtest_filter='*ZooLayoutParse*'`.

**S5 · implement, high: loader** (D-3706, D-3709).
- Files: new `zoo/layout/LayoutBuilder.{h,cpp}`:
  - `BuildLayoutPark(GameState_t&, IContext&, const ParkLayout&) → LayoutBuildResult{ScriptedParkResult, errorPath}`, which runs the D-3709 phases and records the JSON path of the first failure via `failed()`
  - an `EnclosureDetector` post-check per pen
  - `WriteLayoutPark(IContext&, layoutPath, outPath) → vector<LayoutError>`: parse, validate, build, then `ExportStarterScenario` to `.tmp` and rename
- Failing tests (`ZooLayoutBuildTests.cpp`):
  - `AMinimalLayoutBuildsAnOpenPark`
  - `EveryPenIsOneEnclosureOfItsTiles`
  - `AWaterExhibitPenGetsItsPoolAndGlass`
  - `ABuildFailureNamesTheElementBeingBuilt` (a pool species in a dry pen)
  - `NoFileIsWrittenWhenValidationOrTheBuildFails`
- Verify: `--gtest_filter='*ZooLayout*'`.

**S6 · implement, high: parity proof** (D-3709, D-3711).
- `test/tests/testdata/zoo/layouts/duckweed-common.json` holds the exact call sequence of `BuildStarterScenario` plus `BuildDuckweedCommon`:
  - the 3 spine pens as rects with explicit gates, the `FullPen` counts and `FenceFor` barriers
  - research steps that include the aquarium and `kTankSpeciesResearchOrder`
  - the encounters group in `uninventedSceneryGroups`
- Extract `ExpectSameParkChunks(a, b)` (erase authoring, compare count and per id) into `ZooParkChunks.{h,cpp}`. `CommittedParksMatchTheBuilder` uses it unchanged.
- Failing test: `ZooLayoutParity.DuckweedLayoutMatchesTheStarterBuilder`. It builds C++, exports and splits into chunks, does the same from the file, and expects equal chunks. On failure it names the chunk ids that differ.
- A mismatch is fixed in the loader's order or the fixture, **never in the C++ starter**. The deferred `uninventedSceneryGroup` ordering is the likeliest cause.
- Verify: `--gtest_filter='*ZooLayoutParity*:*CommittedParksMatchTheBuilder*'`.

**S7 · implement, medium: CLI.**
- `ZooCommands.cpp` gets `buildpark <layout.json> <out.park>`: a headless context, then `WriteLayoutPark`. Each error is printed to stderr; exit 1 on error, 0 on success. Add a usage line.
- The logic is tested in S5. Manual check:
  - `build/openrct2-cli zoo buildpark test/tests/testdata/zoo/layouts/duckweed-common.json "$SCRATCH/dw.park"` exits 0, and `build/openrct2-cli zoo-sim "$SCRATCH/dw.park" --days 5 --seed 4 --check` exits 0.
  - A broken copy exits 1, names the JSON path, and leaves no `.park` and no `.tmp`.
- Add a short `docs/zoo/BUILD.md` section: CLI, schema example, units.

**S8 · implement, high: scale proof** (D-3711, D-3712).
- `tools/zoo-layout/make_fixtures.py` writes `scale-160.json` and `scale-160-height.png` deterministically:
  - a heightmap with hills and a carved river, and a water body on the river
  - ~20 pens from 6×6 up to two at 32×32, one L-shaped, two on slopes, two pool exhibits (hippo, crocodile) behind glass, the rest compatible ground species behind barriers they cannot break
  - a connected path grid with a gate facing a path for every pen, 6 keepers, 2 vets
- Failing tests:
  - `ZooLayoutScale.The160ParkBuildsSavesReloadsAndStaysHoused` (fast):
    - the build succeeds
    - every pen is enclosed with its tiles
    - the path network reaches the entrance and every gate
    - `ExpectReloadMatchesUnbroken(context, <few> ticks)`
    - 1 sim day with `check = true`
    - **Budget: ≤5 s on Dionysus.** If it runs over, fix the cause; never cut assertions.
  - `ZooLayoutScaleLong.ThirtyDaysStayHoused`: gated by `ZOO_LONG_TESTS`, prints build ms and sim ms per day.
- Verify: `--gtest_filter='*ZooLayoutScale*'`, then `ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*ZooLayoutScaleLong*'` in the background.
- **Decision point:** if the sloped pens fail to enclose, stop and raise. The alternative is to flatten pen footprints and log it.
- RCT2-mode capture (do not set `ZOO_NO_RCT2`; use the RCT2 install):
  - `build/openrct2-cli zoo buildpark test/tests/testdata/zoo/layouts/scale-160.json "$SCRATCH/s160.park"`
  - `build/openrct2-cli screenshot "$SCRATCH/s160.park" "$SCRATCH/s160.png" giant 1 0`
  - Plus one native-pixel crop of the river and a 32×32 pen.
  - Return the paths. The orchestrator posts them and copies them to `~/.leo/agents/zoo-screenshots/`; they are never committed.

## Order and merge points
1. **Wave 1:** S1→S2 ∥ S3. **MA:** review each, merge, gates 1–3.
2. **Wave 2:** S4→S5→S6→S7 on `zoo/m25-layouts`. Review after S6 (loader plus parity) and after S7.
3. **Wave 3:** S8. Final review, merge, full gates, DECISIONS written.

Review bar: P0/P1 plus anything a realistic layout file or player can hit. At most 2 rounds per review. The orchestrator writes the DECISIONS entries at MA and at the final merge.

## Gates (at MA and the final merge, from `build/`)
1. Build: `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background).
2. Install: `heavy ninja -C build install`; `build/openrct2 scan-objects`.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long tests: `ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`. That is now 8/8 with `ZooLayoutScaleLong`. No seed edits; on failure, stop and raise.
5. RCT2 audit tours (gate 6): `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"` (background), then the `sprite_audit.py --widget-strict --world-strict …` line from `docs/zoo/BUILD.md`.
6. Determinism: ReplayTests, ZooUpstreamParity, ZooFormatPin, `CommittedParksMatchTheBuilder` and the scenario pins stay unchanged. Nothing in M25 should move them, so any change means stop.
7. CLI: the S7 manual check plus `time` for both commands on `scale-160.json`. The numbers go into D-3712.

## Risks and unverified points
- **Pen-cap knock-ons.**
  - Tests that pin the `--set` bounds need updating.
  - `kMaxFoliageItems` becomes 1024 and `kMaxPonds` becomes 30, so `zoo-sim` accepts more.
  - `PlacementCheck` floods the pen once per animal placed: about 1k set inserts per placement at 32×32. That is fine for the builder; measure it in S3.
  - Routing and keeper grids were not audited.
- **Zero slack at 32×32.** Exactly 1024 tiles sit at the cap: one stray tile at a gate and the pen reads `tooLarge`. The S5 post-check turns that into a clear build error.
- **Fences on slopes** may leave gaps that the detector sees (S8 decision point). Water floods strip walls, so water and pools always go in before fences, as now.
- **Parity order.** The C++ builder places the peep spawn between the two path lines; the loader places all spawns after the paths. Spawns are not tile elements, so this should not matter, and S6 will show whether it does. `uninventedSceneryGroup` is assumed to be deferred until `finish()`.
- **Unverified:**
  - the engine's min/max land-height constants
  - `FootpathSlope` derivation on ramps, and `giant` screenshot support in this CLI
  - whether encounter kiosks are plain `shop()` stalls
  - the cost of 25k `LandSetHeightAction`s at 160×160 (expected around 1 s; measured in S8)
  - `ContextShowError` safety once the generator refactor is in
