# Plan: M30 Wild Asia Monorail in the replica

Spec: `docs/zoo/specs/2026-11-29-m30-wild-asia-monorail.md`. If this plan disagrees with the spec, the spec wins. Base: `zoo/foundation` @ 7d1bb4f533. Heights are in land-height units (1 unit = 8 z), the same as `paths[].bridge.height` (`ParkLayout.h:30,88`).

## Settled questions (code evidence)
- **Rides with `ridesEnabled` off (D-3785): no engine change is needed.**
  - `RideCreateAction.cpp:104` calls `Sim::IsRideTypeAllowed` (`RideGate.cpp:55-61`), then `rideTypeAllowed` (`SimModule.cpp:101-113`), then `ZooModule::allowsRideType` (`ZooModule.cpp:448-454`), then `IsZooRideAllowed` (`ZooRideSet.cpp:60-67`). `RIDE_TYPE_MONORAIL` is on that list (`:38`), and `rct2.ride.mono1` is not superseded (`:69-72`). There is no invention gate.
  - Simulation is never gated: `ZooRidesOffTests.cpp:146-174` (`RidesKeepRunning`).
  - `ZooRideThrough` already builds mono1 in a zoo park without setting `ridesEnabled` (`RideThroughExhibit.h:151-202`).
  - Mechanics become hireable once any ride can break down (`RideGate.cpp:279-285`).
  - So S1 adds a test that pins this behaviour, not a code change.
- **Minimum station length.**
  - The 2-tile check only runs in station-to-station mode (`Ride.cpp:5725-5735`). The monorail runs `continuousCircuit` (`Monorail.h:28`).
  - The real limit is cars per train: station tiles × 0x44180 must be at least cars × 313776 (mono1 car spacing), and mono1 needs at least 2 cars (`Ride.cpp:4849-4889`, `rct2.ride.mono1.json`).
  - 3 tiles gives 2 cars (as in the harness). **Plan on 6 tiles** (begin, 4 × middle, end), which gives 5 cars.
  - The station has to be straight and flat. The entrance and exit each go beside a station tile (`ScriptedParkBuilderRides.cpp:180-190`).
- **Pieces.** Enabled groups: straight, stationEnd, slope, sBend, curveSmall, curve, curveLarge, diagSlope (`Monorail.h:21`). There is no sloped-curve or steep group, so **curves are flat and slopes are straight**. `trackRun` refuses diagonals (`ScriptedParkBuilderRides.cpp:159-163`).

  | piece | footprint | exit (local) | Δz units | supports |
  |---|---|---|---|---|
  | `flat` | 1 tile | 1 forward | 0 | centre, alternates by parity (`TrackData` kFlatSeq0) |
  | `beginStation` / `middleStation` / `endStation` | 1 tile | 1 forward | 0 | none in the sequence data (station paint) |
  | `flatToUp25`, `up25`, `up25ToFlat` | 1 tile | 1 forward | +1, +2, +1 | alternate by parity |
  | `flatToDown25`, `down25`, `down25ToFlat` | 1 tile | 1 forward | −1, −2, −1 | alternate by parity |
  | `left`/`rightQuarterTurn3Tiles` | 2×2 (4 sequences) | {−32, ∓32}, then a step; turn ±1 | 0 | sequences 0 and 3, every tile (`TrackData.cpp:833-860, 7182-7199`) |
  | `left`/`rightQuarterTurn5Tiles` | 3×3 (7 sequences) | {−64, ±64}, then a step | 0 | unverified; S3's table plus S4's gtest settle it |

  A climb of 48 z is 4 pieces (`RideThroughExhibit.h:30`).
- **Supports, water and clearance.**
  - Track is refused only when its own span is below the water surface (`TrackPlaceAction.cpp:374-378`; `ConstructionClearance.cpp:243-246`). Track high over a river is legal.
  - Supports are painted, not placed. Outside pens every support paints where the sequence has one: hasSupport, plus `TrackPaintUtilShouldPaintSupports` when it alternates (`TrackPaint.cpp:172-181`, which paints when x and y parity match). Inside pens only footings paint (every 4th tile) (`Footings.cpp`, `IsFootingTile` / `TrackSupportStands`).
  - On a straight, two consecutive tiles always have different parity. **A 2-wide river or path can't be crossed on a straight without a support in it; a 1-wide one can, with the right parity.**
  - Pen headroom: the track base must be at least surface + max(barrier top, tallest *loaded* species) + 16 (`TrackClearance.cpp:19-23`, `kRideHeadroom` `TrackClearance.h:25`). It is enforced by `RefuseTrackPiece` (`ZooModule.cpp:472-483`). The tallest species is park-wide (`EnclosureMapView.cpp:83-96`); giraffe and zebra are 32, so that is **6 units over every pen**.
  - Over paths, the action's clearance check needs base ≥ path + 4 units (`kPathClearance`, `Footpath.h:37`).
  - Ceiling: (clearance − surface) / 16 ≤ MaxHeight 8 (`TrackPlaceAction.cpp:438-459`, `Monorail.h:35` with clearance 32). That leaves the base at most about 12 units above the surface.
  - Pen trees are **not** counted in the headroom: track over a tree fails the action's clearance check. S2 fixes that.
- **Builder sharing: already shared.** `LayoutBuilder` drives `ScriptedParkBuilder` (`LayoutBuilder.cpp:294-310`; houses use `ride/track/rideEntrance/openRide`). The one gap is per-piece JSON paths: `trackRun` lays every piece in one call (`ScriptedParkBuilderRides.cpp:144-167`). S1 moves its cursor step into a pure `NextTrackCursor`, which both `trackRun` and the layout use. Nothing is duplicated.
- **mono1 is in no zoo object list** (`bronx-v1.json` has `"objects": []`). The builder loads it on demand (`ScriptedParkBuilderRides.cpp:70-80`) from `build/data/object/rct2/ride/rct2.ride.mono1.json`, which is present. `CheckLayoutObjects` must still check it (`LayoutObjects.cpp:178-203`). It renders from RCT2 data only.
- **Unknown keys:** `ObjectReader::finish` (`LayoutJson.cpp:184-193`) needs a `rides` read added to `ReadDocument` (`LayoutParse.cpp:652-730`).

## Decision added by the orchestrator
- **D-3789 (approved by orchestrator, 2026-11-29): optional `staff.mechanics`, default 0.**
  - Without it, a monorail breakdown (`Monorail.h:34`) is never fixed in a 30-day run.
  - The default keeps old layouts unchanged; bronx-v1 hires 1.
  - If vetoed, S5 records breakdowns as an accepted risk.

## JSON shape (D-3784)
`"rides":[{"object":"rct2.ride.mono1","name":"Wild Asia Monorail","track":{"start":[x,y],"z":h,"direction":d,"pieces":["beginStation","middleStation",…,"flat","rightQuarterTurn3Tiles",…]},"entrance":[x,y],"exit":[x,y],"price":0,"open":true}]`
- Piece names come from a whitelist of the 16 names above. Anything else gets "expected one of".
- `z` is the start piece's base.

## Steps
All C++ verification runs from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user"` and `*Name*` filters. Builds go through `heavy ninja -C build -j8 openrct2-cli OpenRCT2Tests`, in the background.

**S1 · implement.hard: `rides[]` parse, validate and build (engine lane, worktree `zoo/m30-rides`)**
- Files:
  - `ParkLayout.h`: `LayoutTrack`, `LayoutRide`, `ParkLayout::rides`.
  - New `LayoutRideParse.cpp`, because `LayoutParse.cpp` is at 797 lines; it needs one line in `ReadDocument`.
  - `LayoutObjects.cpp`: object type is ride.
  - New `LayoutRideValidate.cpp`: start, footprint, entrance and exit on the map and owned; entrance and exit beside a station tile; no overlap with houses, shops, footprints, scenery or the entrance.
  - New `harness/TrackCursor.h`: `NextTrackCursor` plus `TrackPieceTiles(piece, cursor)`; `trackRun` uses it.
  - `LayoutBuilder.cpp`: `BuildRides` as phase 5c, after the pens and before the furnishings, so the pen refusal sees registered pens. Each piece runs in `steps.run("$.rides[i].track.pieces[k]")`, followed by entrance, exit, name, price, and open when `open` is set.
  - S1 also adds D-3789 if it is approved.
  - New sources go in CMake and the MSBuild lists (`tools/zoo/test_check_msbuild_sync.py` must not get worse).
- Fixture: `test/tests/testdata/zoo/layouts/m30-monorail.json`, the `MonorailLoopPieces(2,6)` loop over a zebra pen on 36×36.
- Failing tests first, in the new file `test/tests/zoo/ZooLayoutRideTests.cpp`:
  - `ZooLayoutRides.FixtureLoopBuildsAndOpens`: open status, `RidesHidden` true.
  - `.GuestsRideWithRidesOff`: after the build, `currentRide().boardRiders()`, 4800 ticks, `totalCustomers > 0`.
  - `.BlockedPieceNamesItsJsonPath`: the low flats over the pen give `$.rides[0].track.pieces[N]`.
  - `.UnknownPieceIsAParseError`.
  - `.EntranceNotBesideStationIsRejected`.
  - `.TrackRunMatchesNextTrackCursor`: the harness loop's tiles are unchanged.
- Verify: `--gtest_filter='*ZooLayoutRide*:*ZooRideThrough*:*ScriptedParkBuilderRide*:*ZooLayoutPin*:*ZooFormatPin*'`.

**S2 · implement (high): obstacles and the support rule (engine lane, after S1)**
- Ride tiles (`TrackPieceTiles` plus entrance and exit) join `Obstacles` (`LayoutScatter.cpp:40-75`, `AlwaysBlocked`), `HabitatAvoidTiles` (foliage, troughs, enrichment, ponds) and `PlanPenScatter`'s blocked set.
- A post-build check fails with the piece path when `TrackSupportStands` is true on a wet tile or a path tile. To support it, split `SupportPaints(type, seq, tile)` out of `IsFootingTile` with no behaviour change.
- Failing tests:
  - `ZooLayoutRides.PenFoliageAndScatterAvoidTrackTiles`.
  - `.SupportOnARiverTileIsRejected`.
  - `.SupportOnAPathTileIsRejected`.
  - `.OneWideRiverCrossedOnOffParityBuilds`.
- Verify: S1's filter plus `*ZooLayoutScatter*:*ZooLayoutPen*:*Footing*`, then gate 6.

**S3 · implement (high): Python track planner (Python lane, worktree `zoo/m30-track`, in parallel with S1 and S2)**
- `tools/zoo-layout/replica/monorail_pieces.json`: per piece, the sequence tiles, exit offset, rotation, zBegin, zEnd and per-sequence support (place, alternates).
- New `replica/track.py` (stdlib, pure). It does three things:
  - `pieces_for(route, station_len=6)`: turns a closed orthogonal tile loop into pieces.
  - `solve_z(…)`: a DP over the pieces. Every tile keeps base ≥ max corner, and base ≥ path + 4 over paths. Over pens it keeps base ≥ surface + max(barrier top − surface, 4) + 2. The base stays ≤ surface + 12. Slopes go on straights only.
  - `check(…)`: no support on wet or path tiles (parity); no curve, slope or station over wet or path tiles; the station on flat dry ground; the loop closes at its start z and direction.
- Failing tests in `tests/test_replica_track.py`:
  - `test_harness_loop_tiles_match` (`MonorailLoopPieces(2,6)` from (6,30), direction 2: its tiles and z).
  - `test_loop_closes`.
  - `test_pen_headroom_raises_track`.
  - `test_two_wide_river_rejected`.
  - `test_one_wide_crossing_picks_parity`.
  - `test_ceiling_forces_failure_not_clamp`.
- Verify: `python3 -m unittest discover -s tools/zoo-layout/tests`.

**S4 · implement.hard: the replica monorail (after S1, S2 and S3 are merged to `zoo/m30-monorail`, and after `zoo/m29b-followups` lands on foundation and is merged in)**
- `fetch_osm.py`:
  - Add a `"railway"` query: `way[railway~"^(monorail|light_rail|narrow_gauge|miniature)$"];`.
  - Run it once (UA `bots@blackpaw.studio`, D-3781) and commit the GeoJSON.
  - If it is empty, record that in REFERENCE.
- New `replica/monorail.py` (`park.py` is at 942 lines, so it stays out of there):
  - The route comes from OSM, else from an L polyline in `tables.py`. It is a single loop through Wild Asia (≈ x55–84, y49–140) beside the river and the Jungleworld road, and as long as the footprint allows.
  - The station is on flat dry ground beside the Asia Gate spine; the entrance and exit are on path-adjacent tiles at station z.
- `laid_out_foliage` and the scatter port avoid ride tiles, mirroring S2. `validate.check` runs `track.check`, and `emit.py` writes `rides[]`.
- Update REFERENCE.md row 28 and the route section (L), plus `bronx-v1.todo.md` (seasonality gap per D-3788, route L). Regenerate bronx-v1.
- New gtest `ZooLayoutRides.PythonPieceTableMatchesTrackData`, which reads the JSON against `GetTrackElementDescriptor`.
- Python failing test first: `test_v1_has_open_monorail_through_wild_asia` (deterministic over 2 runs; the generator's own `check` passes).
- Verify:
  - Python suite.
  - `build/openrct2-cli zoo buildpark data/zoo/replica/bronx-v1.json "$SCRATCH/b1.park"` exits 0.
  - `*ZooLayoutRide*:*ZooReplica*`.

**S5 · implement (medium): replica tests, long run, docs, captures (after S4)**
- `ZooReplicaTests.cpp`:
  - `ZooReplica.BronxV1MonorailOpenOverWildAsia`: open; at least 1 high-flat run over a Wild Asia pen.
  - `.BronxV1MonorailEntranceAndExitReachable`: `LayoutReachability`, z-aware.
- Long tests, gated by `ZOO_LONG_TESTS`:
  - `ZooReplicaLong.BronxV1GuestsRideMonorailWithinTenDays`: `totalCustomers > 0` by day 10.
  - The existing 30-day no-deaths test stays.
- Update `docs/zoo/BUILD.md` with the `rides[]` schema.
- RCT2-mode captures (giant zoom 1 plus native-pixel crops): the loop over Wild Asia, the station, and a train with riders. Return the paths. The orchestrator copies them to `~/.leo/agents/zoo-screenshots/m30/`; they are never committed.

## Order and parallelism
1. Wave 1, two lanes:
   - **E:** S1 → S2 (C++ builds).
   - **P:** S3 (no C++ build).
2. Review each lane, then merge both into `zoo/m30-monorail`.
3. S4 waits for m29b-followups, then S5. Review after S4 and after S5.

Review bar: P0/P1, plus anything a realistic layout or a player can hit; at most 2 rounds. S3 is a pure planner and gets 1 round unless P0/P1.

## Gates (at the S2/S3 merge and at the final merge)
1. `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background), then `heavy ninja -C build install` and `build/openrct2 scan-objects`.
2. Python: `python3 -m unittest discover -s tools/zoo-layout/tests`.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long tests: `ZOO_LONG_TESTS=1 … heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`. No seed edits; on failure, stop.
5. RCT2 audit tours: `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"`, then `sprite_audit.py --widget-strict --world-strict`.
6. Pre-M29 pins unchanged: `ZooLayoutPin`, ReplayTests, ZooUpstreamParity, ZooFormatPin, `CommittedParksMatchTheBuilder`, the scenario pins and ZooTitle. Any change means stop.
7. bronx-v1: `buildpark`, then `zoo-sim "$SCRATCH/b1.park" --days 30 --seed 4 --check` exits 0 with 0 deaths and all guest paths connected; guests ride by day 10 (S5 long test). Timings go into DECISIONS.
8. Captures are posted, and DECISIONS.md gets D-3784..D-3789 plus the gate results.

## Risks
- **Guests may not pick the ride** within 10 days, because attraction goals win (`Guest.cpp:944,1704`, D-1502). Mitigations: price 0 and the station on the main spine. If it still fails, stop and raise; don't tune guest AI.
- **Bronx River crossings:** the river is 2 wide (D-3782), so parity forbids a straight crossing. The route crosses only at a 1-wide tile, or stays on one bank (logged).
- **Ceiling vs valley walls:** the base can be at most about 12 units above the surface, and banks rise 5–15 m. The planner fails loudly; it never clamps.
- **Breakdowns** without a mechanic (D-3789). **Capacity:** one default train on a loop of 200+ tiles means long queues. Measured in S5; a `trains` field is a follow-up.
- **Merge conflicts** with m29b-followups in `tables.py`, `emit.py` and the tests. S4 starts only after it lands.
- Pin drift if S1 or S2 touch the build order or RNG for layouts without rides. Every ride-only path must be skipped when `rides` is empty; gate 6 catches drift.
- Python/C++ drift in the piece table: S4's gtest. In the foliage avoid set: S4's round trip plus the C++ build.
- **Unverified:** the 5-tile turn's support sequences, ratings and testing time on a long loop, and whether OSM maps the monorail.
- mono1 renders blank under `ZOO_NO_RCT2` (accepted: RCT2 mode only).
