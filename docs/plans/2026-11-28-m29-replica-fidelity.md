# Plan: M29 replica fidelity

Spec: `docs/zoo/specs/2026-11-28-m29-replica-fidelity.md`. If this plan disagrees with the spec, the spec wins. Base: `zoo/foundation` @ a26bd7d553. A `plan` dispatch drafted this from 4 explore passes, and the file:line refs come from those passes.

## What exists today
- **Paths.** `ScriptedParkBuilder::layPath` (`harness/ScriptedParkBuilder.cpp:377-456`) takes z from `FootpathGetOnTerrainPlacement`, so every path lies on the ground. `LayoutPath {from,to,isQueue}` is at `ParkLayout.h:83`. Paths are validated in `LayoutValidate.cpp:293-406` and built in `BuildAccess` (`LayoutBuilder.cpp:88-118`). Phase order (`:345-348`): ground, access, scenario, water, pens.
- **Water.** `LayoutWater {level, rects}`. `ResolveLayoutTerrain` (`LayoutTerrain.cpp:53-84`) runs base, heightmap, regions, `MatchBorderToInterior`, `SettleSlopes`, `CutTrenches`. Only moats get `CutTrenches`. `builder.water` silently skips any tile whose base is ≥ level (`ScriptedParkBuilder.cpp:304`). `SettleSlopes` lifts a whole tile when all 4 corners are raised (`TerrainGrid.cpp:182`), so a 1-wide river bed rises to the level and leaves a hole.
- **Scenery.** `LayoutScenery` is one item per tile, and `scenery()` places it with `SmallSceneryPlaceAction`, quadrant 0 (`:514-536`). Pen foliage uses `zoo.scenery_small.{bush,tall_grass,tree}`, all `requiresFlatSurface` (`Scenarios.h:141`). The engine refuses them on slopes (`SmallSceneryPlaceAction.cpp:212-217`), so sloped pens lose foliage.
- **Generator.** `make_replica.py` is 1294 lines, stdlib only and deterministic. It writes `data/zoo/replica/bronx-v0.{json,-height.png,.todo.md}`. The river bed is carved in Python: bed at L−2, rim at L, valley rising one step per tile (`carve_water :315`). A Python port of the loader's terrain rules is at `check :981`.
- **Sources.** No OSM footway, water or landuse GeoJSON is in the repo. `osm-exhibit-tiles.tsv` has 85 rows of bboxes. Projection (REFERENCE §1): x = (lon+73.8830)/0.0001186, y = (40.8566−lat)/0.00008983, at 10 m per tile. `esri-world-imagery-bronx-zoo.png` is **tracked**.
- **Tests.** `ZooReplicaTests.cpp` has 2 TEST_F, both building bronx-v0 and neither long-gated. `build/OpenRCT2Tests` is stale: built 11-22, with no ZooLayout or ZooReplica tests. There are no TEST_P in the layout tests.

## Answers to the open questions
1. **Bridges.** `FootpathPlaceAction(CoordsXYZ, FootpathSlope{flat}, surface, railings, kInvalidDirection, flags)` accepts any z from 16 to 1984 coords (`FootpathPlaceAction.cpp:97-104`).
   - Clearance checks skip the surface, so a flat path above lower land is legal.
   - Water is refused only when `waterHeight > path baseZ` (`ConstructionClearance.cpp:243-246`).
   - Supports are drawn automatically by the painter from the railings' `supportType` (`Paint.Path.cpp:659-684,798-804`). They reach down to the bed through the water, so nothing needs to be placed.
   - Guests connect only when z values are equal, or through a one-step ramp of 16 coords = 2 layout units (`Footpath.cpp:1893-1917`).
   - The zoo's enclosure checks ignore height (`EnclosureDetector.cpp:90-98`), so a bridge over a pen tile reads as `pathInside`. That matches the spec's "refuse a bridge that crosses a pen".
   - **So an elevated GameAction path is enough.** Only landings need rules (D-3776).
2. **Shore.** Water must stay out of `SettleSlopes`' whole-tile lift, and banks must come down one step per tile. Pre-settle: wet tiles go to L−2 and ring k to `min(h, L+2k)`. Settling then slopes the wet edge tiles up toward the bank: their base stays at L−2, so they stay wet. After settling, wet tiles are pinned with the existing moat `CutTrenches`, generalised to a tile list. Every change is still a `LandSetHeightAction(tile,h,slope)` (D-3775).
3. **Sources.** Not present. S6 fetches them first.
4. **bronx-v1.** Add it as a new file. bronx-v0 freezes and moves to testdata as the old-layout parity fixture (D-3780).
5. **Runtime budget.**
   - Pure planners (raster, shore, scatter, footprint): each test ≤20 ms, no context; ≤200 ms per file.
   - Builder tests on maps ≤48²: ≤1 s each.
   - The non-long replica suite builds bronx-v1 once in `SetUpTestSuite`: ≤8 s total on Dionysus, against a v0 baseline that S1 measures.
   - Python unittests: ≤2 s.
   - If a test runs over budget, fix the cause; never cut assertions.

## Decisions (D-3773..D-3782, written by the orchestrator at each merge)
Heading: `## M29 replica fidelity (D-3770..D-3782) (plan docs/plans/2026-11-28-m29-replica-fidelity.md, 2026-11-28)`.

- **D-3773: schema stays v1.**
  - Every new key is optional, so a pre-M29 file builds chunk-identical (pinned in S1).
  - New top-level `credits` (string) is parsed and kept, and is not written into the park.
- **D-3774: polygon raster.**
  - `water[].polygons` is a list of rings. Each ring is integer vertices `[[x,y],…]` with at least 3 vertices, all on the map.
  - A tile is wet when its centre is inside by even-odd crossing. Coordinates are doubled so the arithmetic is exact integers: centre = (2x+1, 2y+1).
  - The y-interval is half-open, so results do not depend on ring orientation or the start vertex.
  - A body's tiles are its rects ∪ its polygons.
- **D-3775: shore.** Opt-in per body: `water[].shore: true` (default false, which keeps parity).
  - Before settling: wet tiles go to `L−2`, and land at Chebyshev ring k goes to `min(h, L+2k)`, for k ≥ 1 until it stops binding.
  - After settling, wet tiles are pinned at `L−2` through `CutTrenches`.
  - `CheckWater` gains an error when a body tile's resolved base is ≥ its level, which today is a silent skip in the builder.
- **D-3776: bridges.**
  - Syntax: `paths[].bridge: {"height": h}`, where h is absolute, even, and in land units. Every tile from `from` to `to` inclusive is a flat deck at z = h×8, and no deck tile is on the ground.
  - Per deck tile: the surface's highest corner is ≤ h−2, and any water level is ≤ h−2.
  - Landings: the tile one step past each end must be on another layout path, either flat at h or a ramp whose high end (h) faces the deck. A missing landing is the error `$.paths[i].bridge: no landing at the <from|to> end (tile x,y)`.
  - A deck tile on a pen, house, footprint, shop or entrance is refused, and the error names that element.
  - Bridges are built in a new phase 4b, after water and before pens, with the default railings. Supports are left to the painter.
- **D-3777: scatter.**
  - Syntax: `scatter[]: {region: {rects}|{polygon}, objects: [{id, weight}], density (0<d≤1), seed (u32), avoid: {paths, pens, houses, footprints, water, shops, margin}}`.
  - Placement walks the tiles in row-major order with a local splitmix64; it never touches the game RNG. A tile gets an item when its draw is < density. The object is picked by weight, and facing (and quadrant for ¼-tile objects) comes from the same stream.
  - Flat-only objects (`requiresFlatSurface`) skip non-flat tiles.
  - The avoid set is computed from the layout structs, not the live map, and expanded by a Chebyshev `margin`. Explicit `scenery[]` tiles are always avoided.
  - `pens[].scatter` takes `{objects, density, seed}` over the pen's free tiles after `LayOutShapedPen`'s keep-clear set. It is placed after the habitat.
  - Scatter is built last in phase 6.
- **D-3778: footprints.**
  - Syntax: `footprints[]: {rect, pieces: [large scenery ids], wall?: wall id, facing}`.
  - The rect must be flat in the settled terrain. It may not hold paths, pens, water or shops. A house inside it is carved out, and the house's entrance and exit must lie outside it.
  - Fill rule: scan row-major and place the largest piece first, using each piece's tile list from its loaded object, not a hand table.
  - Leftover tiles get `wall` on the footprint's outer boundary edges.
  - Built in phase 5b, after houses.
- **D-3779: palette** (all stock RCT2; checked by explore in `build/install/share/openrct2/object/rct2/`; S7 confirms the final picks).
  - Trees, all slope-safe: `rct2.scenery_small.{tcf,tco,tel,tmp,tmc,tic,tlc,tac}`.
  - Shrubs, slope-safe: `rct2.scenery_small.{ts0,ts1,ts2,ts3,tbr,tsh0..tsh5}`.
  - Plaza beds, flat-only: `rct2.scenery_small.tg1..tg21`.
  - Footprint pieces: `rct2.scenery_large.{scol,sah,sob,sth,sps,shs1,shs2,smb}`.
  - Walls: `rct2.scenery_wall.{wallbrwn,wallcbwn,wallcfwn}`.
  - Groups: `rct2.scenery_group.{scgtrees,scgshrub,scggardn,scgurban,scgclass,scgmart,scgwalls}`.
- **D-3780: bronx-v1 is new.**
  - `data/zoo/replica/bronx-v1.{json,-height.png,.todo.md}`, where the todo file is `git mv` of `bronx-v0.todo.md`.
  - `bronx-v0.json` and its PNG move to `test/tests/testdata/zoo/layouts/` as a frozen pre-M29 fixture.
  - The generator writes v1 only.
- **D-3781: OSM.**
  - A one-off fetch script writes committed GeoJSON with an ODbL notice. The generator then runs offline.
  - Fetch UA: `zoo-layout/1.0 (bots@blackpaw.studio)`.
  - Footways: `highway~footway|path|pedestrian|steps`. Water: `natural=water`, `waterway=river|stream`, `water=*`. Landuse: `natural~wood|scrub|grassland`, `landuse~forest|grass|meadow`, `leisure~garden|park`, `place=square`, `area:highway`. Exhibits: `zoo=enclosure`, `barrier~fence|wall` inside the zoo.
  - Bbox: S 40.8422, W −73.8830, N 40.8566, E −73.8640.
- **D-3782: measured runtimes and gate results**, filled in at the end.

## Steps
Each step starts test-first, and every new test must be seen failing (S1 is the one exception, stated there).
- Each step commits on its branch and reports the hash.
- Run from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user"` and `*Name*` filters.
- Builds run in the background: `heavy ninja -C build -j8 openrct2-cli OpenRCT2Tests`.
- New test files go into both `test/tests/CMakeLists.txt` and `tests.vcxproj`.
- New C++ files go into the openrct2 lib's CMake source list and `libopenrct2.vcxproj`.

**S1 · implement, medium (`zoo/m29-pin`): old-layout pin and v0 move** (D-3773, D-3780)
- Rebuild first; the binary is stale. Time `*ZooReplica*`, `*ZooLayoutScale.*` and `*ZooLayoutBuild*` and record the ms.
- `git mv` `data/zoo/replica/bronx-v0.json` and `bronx-v0-height.png` to `test/tests/testdata/zoo/layouts/`, and repoint `ZooReplicaTests.cpp:49,56`.
- New `ZooLayoutPinTests.cpp`: `ZooLayoutPin.PreM29LayoutsBuildUnchanged`.
  - It builds bronx-v0, scale-160 and duckweed-common.
  - It digests the `ParkChunks` payloads (authoring chunk erased) with a small stable FNV-1a.
  - It compares against constants recorded at this base.
- This is a characterisation test: green at the base by design, so it does not start failing. Prove it bites by perturbing one fixture tile locally, seeing the digest change, then reverting.
- Verify: `--gtest_filter='*ZooLayoutPin*:*ZooReplica*'`.

**S2 · implement, high (`zoo/m29-water`, after S1): polygon water, shore, credits** (D-3774, D-3775)
- Files:
  - new `zoo/layout/Raster.{h,cpp}`: `RasterisePolygon(span<const TileCoordsXY>, int w, int h) → vector<TileCoordsXY>`, pure
  - `TerrainGrid.{h,cpp}`: `TrenchCut` takes a tile list; `ShoreRings(grid, wetTiles, level)`
  - `LayoutTerrain.cpp`: shore runs before `SettleSlopes`, wet tiles are pinned after
  - `ParkLayout.h`: `LayoutWater.polygons`, `.shore`, `ParkLayout.credits`
  - `LayoutParse.cpp`, `LayoutValidate.cpp` (`CheckWater` checks the body's tile union and errors on beds at or above the level)
  - `LayoutBuilder.cpp` water loop
- Failing tests:
  - `ZooLayoutRaster.ATileIsWetWhenItsCentreIsInside`: square, concave L, triangle with exact diagonals.
  - `.RingOrderAndStartVertexDoNotChangeTheTiles`.
  - `ZooLayoutParse.APolygonOffTheMapOrWithUnder3VerticesNamesItsPath`.
  - `ZooLayoutTerrain.AShoreFallsAtMostOneStepPerTileToTheWater`: every land tile 8-adjacent to a wet tile has all corners within L..L+2.
  - `.EveryWetTileStaysBelowItsLevel`, including a 1-wide channel.
  - `.WithoutShoreTheGridIsUnchanged`.
  - `ZooLayoutBuild.APolygonLakeFloodsExactlyItsRasterisedTiles`: absolute check of each map tile's water height against the raster.
  - `.ShoreTilesMeetTheirNeighboursAtEveryCorner`.
  - `ZooLayoutParse.CreditsAreKept`.
- Verify: `--gtest_filter='*ZooLayoutRaster*:*ZooLayoutTerrain*:*ZooLayoutParse*:*ZooLayoutBuild*:*ZooLayoutPin*'`.

**S3 · implement, high (same branch, after S2): bridges** (D-3776)
- Files:
  - `ScriptedParkBuilder.{h,cpp}`: `bridgeLine(from, to, uint8_t deckHeight)`, using `FootpathPlaceAction` with flat slope at z = h×8 and the default railings
  - `ParkLayout.h`: `LayoutPath.bridge` as `optional<LayoutBridge{int32_t height}>`
  - `LayoutParse.cpp`, `LayoutValidate.cpp`: landing, deck and pen checks; `CheckPathGround` skips bridge runs
  - `LayoutBuilder.cpp`: phase 4b
  - test helper `test/tests/zoo/LayoutReachability.{h,cpp}`: a z-aware BFS over real path elements (edges plus z or ramp match, as in `Footpath.cpp:1893-1917`)
- Failing tests:
  - `ZooLayoutBridge.ABridgeOverARiverIsADeckAtItsHeight`: each span tile has a path element at z = h×8, the surface is below, and the river's water is intact.
  - `.GuestsCanWalkFromLandingToLanding`: the new BFS, plus one 1-day check `RunZooSim`.
  - `.ABridgeWithoutALandingNamesItsPathAndEnd`.
  - `.ABridgeOverAPenNamesThePen`.
  - `.ADeckWithoutOneStepClearanceIsRefused`.
  - `.ABridgeThatNeverLeavesTheGroundIsRefused`.
- Repoint the existing replica reachability test to the z-aware helper. It must still pass on v0.
- Verify: `--gtest_filter='*ZooLayoutBridge*:*ZooLayoutParse*:*ZooReplica*:*ZooLayoutPin*'`.

**S4 · implement, high (`zoo/m29-scatter`, after S1, parallel with S2/S3): scatter** (D-3777)
- Files:
  - new `zoo/layout/Scatter.{h,cpp}`: `PlanScatter(tiles, objects, density, seed, blocked, isTileFlat, isFlatOnly) → vector<ScatterItem{tile, object, facing, quadrant}>`, pure
  - `ParkLayout.h`: `LayoutScatter`, `LayoutPen.scatter`
  - `LayoutParse.cpp`; `LayoutValidate.cpp` object pass: scatter ids must be small scenery, and their flat-only flag is read here
  - `ScriptedParkBuilder::scenery(…, quadrant = 0)`
  - `LayoutBuilder.cpp` phase 6 and the pen phase
  - The scatter objects load the same way `scenery[]` ids load today (`LayoutObjects.cpp`). If scenery ids must be listed in `objects`, scatter follows the same rule.
- Failing tests:
  - `ZooLayoutScatter.TheSameSeedPlacesTheSameItems`.
  - `.AnotherSeedPlacesDifferentItems`.
  - `.NothingLandsOnAnAvoidedTileOrWithinItsMargin`.
  - `.FlatOnlyObjectsSkipUnevenTiles`.
  - `.AZeroWeightObjectIsNeverPlaced`.
  - `.DensityOneFillsEveryEligibleTile`.
  - `ZooLayoutBuild.ScatterBuildsExactlyThePlannedItems`: the map matches the plan tile for tile.
  - `.APenScatterFurnishesASlopedPen`: items stand on sloped tiles, and the pen is still one enclosure of exactly its tiles.
- Before writing the pen test, find out how habitat scoring counts foliage (by object or by flag), and assert what the player sees, i.e. the habitat score. If rct2 trees do not count, stop and raise.
- Verify: `--gtest_filter='*ZooLayoutScatter*:*ZooLayoutBuild*:*ZooLayoutParse*:*ZooLayoutPin*'`.

**S5 · implement, high (same branch, after S4): footprints** (D-3778)
- Files:
  - new `zoo/layout/Footprint.{h,cpp}`: `PlanFootprint(rect, carved, pieceShapes, facing) → {pieces, wallEdges}`, pure
  - `ParkLayout.h`; `LayoutParse.cpp`; `LayoutValidate.cpp`: flat, clear, house doors outside, pieces are large scenery, wall is a wall
  - builder: `largeScenery(tile, object, facing)` via `LargeSceneryPlaceAction`; walls via the existing wall-edge helper
  - footprint tiles join the scatter avoid set
- Failing tests:
  - `ZooLayoutFootprint.PiecesTileTheRectWithoutOverlapOrOverhang`.
  - `.AHouseInsideIsLeftClear`.
  - `.LeftoverTilesAreWalledOnTheOuterEdge`.
  - `ZooLayoutParse.ASlopedOrBlockedFootprintNamesItsPath`.
  - `.AHouseDoorInsideAFootprintIsRefused`.
  - `ZooLayoutBuild.AFootprintBuildsItsPiecesOnTheMap`.
- Verify: `--gtest_filter='*ZooLayoutFootprint*:*ZooLayoutBuild*:*ZooLayoutParse*:*ZooLayoutPin*'`.

**S6 · implement, medium (`zoo/m29-osm`, parallel with everything from the start): OSM sources** (D-3770, D-3781)
- New `tools/zoo-layout/fetch_osm.py`: stdlib `urllib`; Overpass `out geom`, converted to GeoJSON with sorted keys and features ordered by id.
- Writes `docs/zoo/replica/sources/osm-{footways,water,landuse,exhibits}.geojson`, each with `fetched` and a query hash.
- Rate: 4 sequential queries, ≥10 s apart. No retry loop: on a 429 or a timeout, stop and report.
- REFERENCE.md: a §Sources entry with the ODbL notice, the date and feature counts.
- `git rm --cached` the Esri PNG, keep it locally, and add `docs/zoo/replica/sources/*.png` to `.gitignore`.
- There is no failing test: this is a glue script plus data (a TDD exception, noted). Done when the 4 files parse, counts are > 0, and the footways number about 350 (spec).
- Return the counts.

**S7 · implement.design, medium (parallel from the start): palette pick** (D-3779)
- In RCT2 mode, build a contact-sheet park:
  - each D-3779 tree and shrub on flat and on sloped tiles
  - each footprint piece and wall
- Capture at native pixels.
- Pick per landuse class (woods, lawn, plaza, pen-woods, pen-scrub), with weights, plus the footprint piece and wall set that reads as Bronx Zoo brick and limestone.
- Write `tools/zoo-layout/replica/palette.py` (constants only).
- Return the capture paths for the orchestrator to post. Captures go to scratch, never committed.

**S8a · implement, high (`zoo/m29-osm`, after S6): generator geometry** (D-3771, D-3772). Pure Python, with no schema dependency.
- Split modules out of `make_replica.py` (each ≤800 lines): `tools/zoo-layout/replica/{osm.py, paths.py, outlines.py, regions.py}`.
- `paths.py`:
  - project; Douglas-Peucker at 0.75 tile
  - each segment becomes one axis run, or an L, with the corner on the side away from water and pens
  - union into a tile graph, thin 2×2 blocks outside plaza polygons, prune dead ends < 4 tiles that are not at a target
  - A* only to join components; decompose into straight runs
  - mark runs over water or dips as bridge candidates, with deck height = max(level, dip rim) + 2
- `outlines.py`:
  - rasterise the zone polygon (OSM, or the REFERENCE box scaled to the published acreage at 40.5 tiles per acre)
  - cover it with a greedy maximal-rect set
  - split any zone > 1024 tiles along the internal OSM barrier lines nearest to equal halves
  - each region stays ≤ 1024 tiles, ≤ 32 per side per rect
- New `tools/zoo-layout/tests/test_replica_geometry.py` (unittest), failing first:
  - `test_no_staircase_runs`: no path tile chain of ≥ 3 alternating single steps
  - `test_network_is_one_component_reaching_every_target`
  - `test_no_dead_end_shorter_than_four`
  - `test_every_pen_region_at_most_1024_tiles`
  - `test_outline_area_within_15pct_of_source`
  - `test_bridge_candidates_cross_the_bronx_river`
  - `test_projection_matches_reference_points` (3 REFERENCE landmarks)
- Verify: `python3 -m unittest discover -s tools/zoo-layout/tests` (≤ 2 s).

**MA (merge point):**
- Review S2+S3 and S4+S5 separately.
- Merge into `zoo/foundation` in that order; the second merge resolves the `ParkLayout.h`/`LayoutParse.cpp`/`LayoutBuilder.cpp` conflicts.
- Run gates 1, 3 and 6. The S1 pin must be unchanged.
- Cut `zoo/m29-replica`, then merge S6, S7 and S8a into it.

**S8b · implement, high (`zoo/m29-replica`): emit bronx-v1** (D-3770..D-3772, D-3780)
- `make_replica.py` builds on the S8a modules:
  - water from OSM polygons with `shore: true`; drop the Python valley carve; port shore ring + pin into `check`
  - `paths[]` with `bridge`: at least the Bronx River crossings on the main paths and the Wild Asia approach
  - `pens` from `outlines.py`: every v0 pen keeps its species, its enclosure and its gate facing a path
  - `scatter[]` from landuse via `regions.py` + `palette.py`
  - `pens[].scatter` for sloped and wooded pens
  - `footprints[]` from RESERVED plus OSM buildings
  - `credits`
- Output is `bronx-v1.*`.
- `REPLICA_DEBUG=<dir>` writes a per-area OSM overlay PNG (footways, water, landuse, pens) at tile scale. These are the "OSM render" the captures are checked against.
- `bronx-v1.todo.md` lists what is still guessed (L outlines) and the pens that were split.
- Python failing test first: `test_emitted_layout_round_trips_check` (the generator's own `check` passes, and the output is deterministic over 2 runs).
- Verify: `python3 -m unittest discover -s tools/zoo-layout/tests`, then `build/openrct2-cli zoo buildpark data/zoo/replica/bronx-v1.json "$SCRATCH/b1.park"`, which exits 0.

**S9 · implement, high (after S8b): replica tests, long run, captures**
- `ZooReplicaTests.cpp` moves to v1 and builds once in `SetUpTestSuite`. Failing tests:
  - `ZooReplica.BronxV1EveryPenKeepsItsSpeciesAndIsOneEnclosure`: the species set per pen equals v0's.
  - `.BronxV1EveryGateHouseAndShopIsReachableFromTheEntrance` (z-aware).
  - `.BronxV1BridgesCrossTheBronxRiver`: ≥ 2 decks over wet tiles, both landings reachable.
  - `.BronxV1WildAsiaAndBisonReachTheirPublishedArea`: tiles ≥ 85% of acreage × 40.5.
  - `.BronxV1HasWoodsAndNoBareSlopedPens`.
  - The existing slope/gate/fence test, renamed to V1.
- `ZooReplicaLong.BronxV1ThirtyDaysNoDeaths`, gated by `ZOO_LONG_TESTS`: 30-day `RunZooSim` with check, 0 deaths. It prints build ms and sim ms per day.
- CLI: `build/openrct2-cli zoo-sim "$SCRATCH/b1.park" --days 30 --seed 4 --check` exits 0.
- RCT2-mode captures (no `ZOO_NO_RCT2`): `screenshot "$SCRATCH/b1.park" "$SCRATCH/b1.png" giant 1 0`, plus native-pixel crops of a Bronx River bridge, Wild Asia and a wooded path. Each is paired with its S8b OSM overlay.
- Return the paths. The orchestrator posts them and copies them to `~/.leo/agents/zoo-screenshots/m29/`. They are never committed.
- Update `docs/zoo/BUILD.md` (schema additions, units) and `REPORT.md:61`.
- Verify: `--gtest_filter='*ZooReplica*'` (≤ 8 s), then the long run in the background with `heavy`.

## Order and parallelism
1. **Wave 0:** S1. Then 4 lanes in parallel:
   - A: S2→S3
   - B: S4→S5
   - C: S6→S8a
   - D: S7
   Heavy builds queue at 2 slots; lanes C and D need no C++ build.
2. **MA:** reviews, merges, gates 1/3/6.
3. **Wave 2:** S8b→S9 on `zoo/m29-replica`. Review after S8b and again after S9. Final merge, all gates, DECISIONS written.

Review bar: P0/P1, plus anything a realistic layout file or a player can hit. At most 2 rounds per review. Pure-planner diffs (Raster, Scatter, Footprint) get one round unless P0/P1.

## Gates (at MA and the final merge, from `build/`)
1. `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background), then `heavy ninja -C build install` and `build/openrct2 scan-objects`.
2. Python: `python3 -m unittest discover -s tools/zoo-layout/tests`.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long tests: `ZOO_LONG_TESTS=1 … heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`. `ZooReplicaLong` is added. No seed edits; on failure, stop and raise.
5. RCT2 audit tours: `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"`, then the `sprite_audit.py --widget-strict --world-strict` line from BUILD.md.
6. Determinism: `ZooLayoutPin`, ReplayTests, ZooUpstreamParity, ZooFormatPin, `CommittedParksMatchTheBuilder` and the scenario pins stay unchanged. Any change means stop.
7. CLI: `time` on `buildpark` for v1 and the 30-day `zoo-sim --check`. The numbers go into D-3782.

## Risks and unverified points
- **Esri PNG in history.** S6 untracks it, but the commit that added it still carries it. Before any push, the orchestrator checks `git branch -r --contains $(git log --format=%h -1 -- docs/zoo/replica/sources/esri-world-imagery-bronx-zoo.png)`. Any history rewrite is Evan's call, never a dispatch's.
- **Shore port drift.** The Python `check` must mirror `ShoreRings` + pin exactly. S8b's round-trip test plus the C++ build catch drift.
- **Habitat scoring** may count only the zoo foliage objects. S4 checks this, and stops if rct2 trees don't count.
- **Large scenery on terrain.** `LargeSceneryPlaceAction`'s height and clearance rules were not read. The flat-footprint rule is the hedge, and the S5 build test proves it.
- **Supports in water** are drawn down to the bed. This is a visual call checked in the S9 capture; the alternative is a `drawPathOverSupports` railings choice.
- **Narrow river.** At 10 m per tile, the Bronx River is 1–2 tiles wide. Pinned 1-wide beds are cliffs on the bank side; accepted and logged if visible.
- **Object licensing.** The `rct2.*` JSONs list original authors. They are already used by the zoo (stalls, path furniture) and render from RCT2 data, which is the primary mode. Blank under `ZOO_NO_RCT2` (accepted, per RCT2-mode-only).
- **Unverified:**
  - Overpass footway count of about 350
  - OSM coverage of `zoo=enclosure` at the Bronx Zoo; where it is missing, REFERENCE boxes apply, marked L
  - Scatter build cost at about 3k items (measured in S9)
