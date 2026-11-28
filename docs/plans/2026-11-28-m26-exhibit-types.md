# M26 plan: exhibit houses, moats, walk-through aviaries in layouts

Spec (source of truth): `docs/zoo/specs/2026-11-28-m26-exhibit-types.md`. Base: `zoo/foundation` @ 010c1f173e. RCT2 data mode only.

## Where the spec doesn't fit the engine, and what changes
1. **No climb data exists.** `AnimalGaits` has amble/walk/run/swim/fly, and the escape climb is the species-blind `kEscapeMaxClimb` = 16 (one land step, `entity/EscapeTerrain.h:20`). So no species crosses a ≥2-step dry moat. Per-species climb moves to Later (D-3738).
2. **Water-moat width doesn't decide containment. Depth does.** Escapees refuse depth >16 (`EscapeTerrain.cpp:18-29`). Housed walkers refuse water through `WaterRefuses` and never leave their region tiles (`Animal::canStep`, `TileInEnclosure`). So N = 1. The real cap is viewing: view edges exist only for a path *adjacent* to the region (`CollectViewEdges`), so a moat needs a view reach. This plan sets it to 2 tiles (D-3736, D-3740).
3. **"Swimmers ignore water moats" conflicts with escape.** `CanEscapeeStep` refuses deep water for every species. Escape changes for swimmers (D-3739), which changes behaviour for existing escapee swimmers. Gate F6 watches for it.
4. **The engine can't cheaply tell a trench from a cliff.** The edge rule is one-sided (the pen-side drop). Only the layout checks the far side. Cliff pens stay out of scope (D-3737).
5. **Ratings, costs, clearance and the Crooked House mode are fixed per RTD.** All themes share the aquarium's numbers, which matches "follow the aquarium model". Per-theme numbers go to Later.
6. **Moat polylines:** rects only. Polylines go to Later.
7. **African Plains isn't a zone in `make_replica.py`.** It is the Z25 pens `lions`, `giraffe-yard` and `zebra-yard`.
8. **M25 refuses paths inside pens and water touching pens or paths** (D-3703). Net pens and `moats` get explicit exceptions.
9. **Saves:** no new saved field is needed, because the theme derives from the ride object. The bump to 13 exists so pre-M26 builds refuse saves holding non-tank display kinds instead of misreading them (D-3734).

## Decisions (append to `docs/zoo/DECISIONS.md`, new M26 section)
- **D-3731** One ride type. Themes are ride objects of `RIDE_TYPE_AQUARIUM` (RTD name stays `"aquarium"`) with a `properties.zooHouse {theme, displays[]}` block. An object without the block is the aquarium theme. Code keeps the `Aquarium*` identifiers. Player-facing text says house/displays.
- **D-3732** `TankKind` becomes `DisplayKind` (`zoo/aquarium/TankKind.h`). Values 0–3 are unchanged (reef, jellyfish, sharkTunnel, octopusDen). New: terrarium=4, habitatCase=5, nocturnalCase=6, aviaryRoom=7. Theme → allowed kinds:
  - aquarium: the 4 tank kinds
  - reptile: terrarium, habitatCase
  - bird: aviaryRoom, habitatCase
  - nocturnal: nocturnalCase, terrarium
  - smallMammal: habitatCase, nocturnalCase
  - jungle: habitatCase, terrarium, aviaryRoom
- **D-3733** Display block `display {kinds, size, temperature, groupMin, maxPerDisplay, escapeArtist, icon}`.
  - `aquarium` stays a legacy key, restricted to tank kinds. Both keys present is an error.
  - Humidity and light are dropped because welfare reads neither. Each new kind gets a fixed temperature alongside the tank kinds'.
- **D-3734** Zoo chunk schema 13 (`kZooSchemaHouses`). The record bytes are unchanged.
  - v≤12 kinds must be <4. v13 kinds must be <`kDisplayKindCount` and allowed by the ride's theme. Anything else is corrupt, following the existing corrupt-data path.
  - The theme is never saved.
- **D-3735** Display blocks go on ring-tailed lemur (habitatCase), Nile crocodile (terrarium), Humboldt penguin (habitatCase), scarlet macaw (aviaryRoom), gorilla (habitatCase) and giant tortoise (terrarium). Flamingo gets none because it is shown outdoors (Z14).
- **D-3736** Moat geometry.
  - **Dry edge:** min(pen-side edge corners) − max(far-side edge corners) ≥ 32 z (2 land steps), and the far tile's water depth is <32.
  - **Water edge:** the far tile's depth is ≥ `kDeepWaterDepthZ` (32), and the pen tile's depth is <32.
  - Width ≥1. View reach `kMoatViewReach` = 2.
- **D-3737** Moat edges block only in a second "moat pass", which runs when the walls-only flood doesn't close. Every wall-closed region stays byte-identical. The rule is one-sided.
- **D-3738** Crossing:
  - Swimmers cross water moats.
  - No species crosses a dry moat (the climb is species-blind).
  - Fliers are already unhoused outside aviaries (`UnhouseFliersOutsideAviaries`).
  - Waders refuse depth ≥32, so they are held.
- **D-3739** Swimming escapees may enter deep water. `CanEscapeeStep` takes the species' water access, and so does the recapture route.
- **D-3740** A path tile reached by a straight line of ≤2 moat tiles from a region boundary moat edge is a view edge. It scores `kShowcaseViewPercent` (×1.25, D-3111) and is never a gate.
- **D-3741** A moat edge is `EdgeClass::moat`. A region with any moat edge is never an aviary. Otherwise the existing pen/water rule applies.
- **D-3742** The layout stays `schemaVersion` 1, and the new keys are additive (older builds name them as unknown).
  - `houses[i] {object, tile (NW corner), facing 0..3, displays[{kind, species[{id,count}]}]}`, ≤6 displays.
  - Entrance and exit sit just outside the front-left and front-right tiles. Each needs a path in front of it.
- **D-3743** `moats[i] {kind: dry|water, rects, depth (dry, land steps, ≥2, default 2), level (water)}`.
  - Pens get no fence on an edge facing a moat tile.
  - A moat wider than the view reach between a pen and its path is an error.
- **D-3744** Paths may cross a pen whose barrier is a net (`zooBarrier == net`). The pen names `door {object}` (the D-3129 net door), and the builder places it at every crossing edge. Fenced pens still refuse paths.
- **D-3745** Replica placements (Step E1). Stand-ins follow the existing † convention. Displays may be empty.
- **D-3746** Art: one 3×3 shell per theme, with signage and colour. Larger footprints are filled with the shell plus scenery.

## Conventions (every step)
- Test-first: watch each new test fail, then make it pass. A1 is a characterization pin and is green at base.
- Add new test files to both `test/tests/CMakeLists.txt` and `tests.vcxproj`.
- Run targeted tests from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_filter='<*Name*>'`. Plain names miss the TEST_P prefixes.
- Build with `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` in the background.
- Commit per step and report the hash. Each wave runs in its own worktree branch.

## Wave 1 (parallel): A houses · B moats · C art

### A: house generalisation (`implement`, effort high, branch `zoo/m26-houses`)
- **A1 Pin first.** At base, build a v12 park from the `ZooAquariumScenarioTests` setup (1 aquarium, 4 stocked tanks, a guest mid-visit). Commit it as `test/tests/testdata/zoo/saves/aquarium-v12.park`, plus a day-30 digest of zoo state, guests, ride ratings and ride name.
  - Test: `ZooAquariumSave.SchemaTwelveParkLoadsAndSimulatesIdentically`. It must stay green through A5.
- **A2 Display block.**
  - Files: `TankKind.h` (the `DisplayKind` rename, mechanical); `AquariumRules.h:34` (`TankSpeciesTraits` becomes `DisplaySpeciesTraits`); `object/AnimalObject.{h,cpp}` (`ReadAquarium` becomes `ReadDisplay`, `:351-383`); the D-3735 blocks in `data/zoo/objects/zoo.animal.<six>/object.json`, with `icon` temporarily image 0.
  - Tests: `ZooDisplaySpecies.ADisplayBlockReads`, `TheAquariumKeyStillReads`, `BothKeysAreRefused`, `AnUnknownKindIsRefused`, `AnEntitySpeciesKeepsItsExhibitKinds`.
- **A3 Theme objects.**
  - `object/RideObject.cpp` parses `zooHouse`.
  - New `data/zoo/objects/zoo.ride.house_{reptile,bird,nocturnal,small_mammal,jungle}/object.json` reuse the aquarium images as placeholders.
  - Add `HouseThemeOf(const Ride&)` via `ride.getRideEntry()`. Paint already draws from the entry's images (`paint/track/zoo/Aquarium.cpp:54-67`).
  - Check how OpenRCT2 names and lists several objects of one flat type (`GetRideNaming`, `listVehiclesSeparately`). Each theme must list and name itself without renaming existing aquariums.
  - Tests: `ZooExhibitHouse.TheThemeComesFromTheRideObject`, `AnAquariumObjectWithoutABlockIsTheAquariumTheme`, `EveryThemeIsAnAquariumRideType`, `AHouseIsNamedAndListedAfterItsObject`.
- **A4 Rules and actions.**
  - Files: `zoo/aquarium/*` (actions, `AquariumCare.h:47` welfare, `AquariumRules.cpp:83` `VisitTicks` per display with the numbers unchanged, `AquariumGuests.cpp`).
  - The add-display and stock actions refuse kinds outside the theme and species without the kind.
  - Tests: `ZooExhibitHouse.AddingADisplayTheThemeRefusesIsRefused`, `StockingASpeciesWithoutTheKindIsRefused`, `AReptileHouseRunsADayLikeAnAquarium` (visits, donations, welfare and cycle = `VisitTicks`).
- **A5 Save (D-3734).**
  - Files: `zoo/park/ZooParkChunk.{h,cpp}` (the constant and note at `.h:46-57`, the read at `.cpp:501-520`).
  - Tests: `ZooAquariumSave.AHouseRoundTrips`, `ASchemaTwelveKindAboveTheTankRangeIsCorrupt`, `AKindTheThemeDoesNotAllowIsCorrupt`.
  - If a `ZooFormatPin*` test moves only by the version field, update it in the same commit and name it in the report.
- **A6 Window.**
  - Files: `openrct2-ui/windows/Ride.cpp:445-450,672,879-966`, `ZooAquariumTanks.cpp`, and the string file where "Tanks" lives.
  - The page becomes "Displays". Icons are the object's last N images, in the theme's display order.
  - TDD exception (UI). Verified by capture at gate F8.
- **Verify:** `*ZooAquarium*:*ZooExhibitHouse*:*ZooDisplaySpecies*:*ZooFormatPin*:*ZooRideSet*:*ZooResearchCategory*`.

### B: moats (`implement`, effort high, branch `zoo/m26-moats`)
- **B1 Edge predicate.**
  - New `zoo/enclosure/MoatEdge.{h,cpp}`: `std::optional<MoatKind> MoatOnEdge(view, from, dir)` per D-3736, plus `kMoatViewReach`.
  - Expose the edge corner heights through `IEnclosureMapView` if `BandOf` keeps them private.
  - Tests: `ZooMoatEdge.ATwoStepDropIsADryMoat`, `AOneStepDropIsNot`, `ASlopedPenEdgeUsesItsLowerCorner`, `DeepWaterIsAWaterMoat`, `ShallowWaterIsNot`, `DeepWaterBesideDeepWaterIsNot`.
- **B2 Detector pass (D-3737, D-3741).**
  - `DetectorOptions.moats` takes `off`, `blockAll` or `blockDryOnly`.
  - `DetectRegion` (`EnclosureDetector.cpp:251`) re-floods with moat edges only when the walls-only result isn't enclosed. It keeps the aviary pass.
  - `ProvablyOpen` uses the same edge predicate as the pass it short-circuits.
  - `PerimeterClasses` and `ClassifyKind` gain `EdgeClass::moat`.
  - The default recompute and `PlacementCheck` use `blockAll`. Swimmers use `blockDryOnly`.
  - Tests: `ZooEnclosureDetector.AFenceHorseshoeClosedByADryMoat`, `…ByAWaterMoat`, `AWallClosedPenIgnoresAnInteriorCliff`, `ASwimmerLeaksThroughAWaterMoat`, `AMoatPenIsNotAnAviary`, `ProvablyOpenAgreesWithTheMoatPass`.
- **B3 Containment.**
  - `enclosure/BarrierSecurity.cpp` gets `UnhouseWhereMoatsDoNotHold` (one re-flood per enclosure), wired beside `UnhouseWhereBarriersAreTooWeak` in `ZooModule.cpp` around line 110.
  - `PlacementCheck.cpp:60` sets the crossing from `canSwim()`.
  - Tests: `ZooMoatContainment.ASwimmerBehindAWaterMoatIsUnhoused`, `ANonSwimmerStaysHoused`, `ASwimmerBehindADryMoatStaysHoused`, `PlacingASwimmerBehindAWaterMoatIsRefused`.
- **B4 Escape (D-3739).**
  - Files: `EscapeTerrain.{h,cpp}`, `Animal.cpp:794-800`, `care/RecaptureRoute.cpp:68,89`.
  - Tests: `ZooEscapeTerrain.ASwimmingEscapeeCrossesDeepWater`, `AWalkingEscapeeStillRefusesDeepWater`, `ATwoStepDropStopsAnEscapee`.
  - Motion fixture: `ZooMoatScenario.ASwimmerCrossesAWaterMoatWithoutTeleporting`.
    - Script: a tiger behind fences; the guest-side fence is replaced by a water moat.
    - Record per tick: position, z, visibility and state, until the tiger reaches the far bank.
    - Invariants: the per-tick jump is at most the gait step, there is no visibility flicker, and z follows the water surface. Write the invariants first and watch them fail on a scripted bad trace.
- **B5 Viewing (D-3740).**
  - Files: `CollectViewEdges` (`EnclosureDetector.cpp:172`) and `guest/EnclosureAttractionProvider.cpp` (`ViewPercentFor`). A view edge whose inner neighbour isn't an enclosure tile is a moat view.
  - Tests: `ZooExhibitViewing.AViewAcrossADryMoatIsAShowcase`, `…AWaterMoat…`, `AMoatWiderThanTheReachHasNoView`, `AMoatViewIsNeverAGate`.
- **Verify:**
  - `*ZooMoat*:*ZooEnclosureDetector*:*ZooEscapeTerrain*:*ZooBarrierStrength*:*ZooExhibit*:*ZooGuestViewing*:*Recapture*:*AnimalMotion*:*ZooWaterWalk*`
  - then `*Replay*:*ZooUpstreamParity*:*ZooFormatPin*:*CommittedParksMatchTheBuilder*`, which must not move.

### C: art (`implement.design`, effort high, branch `zoo/m26-art`, starts now; merges after A)
Its inputs are the A3 object ids and the D-3732/D-3735 tables in this plan. C changes only `images` arrays and `display.icon` indices in object JSON.
- **C1 Shells.**
  - New `tools/zoo-art/models/house.py` and `house_parts.py` on the `aquarium*.py` pattern: one 3×3 shell in all four rotations, with signage and colour per theme (reptile, bird, nocturnal, small mammal, jungle), in the RCT2 palette.
  - Guards: `house_guards.py` with tests, and sign truth `test/tests/testdata/zoo/sign-truth/zoo.ride.house_<theme>.json`.
  - Wire into `tools/zoo-art/make_all.sh`.
- **C2 Icons.**
  - Four kind icons in the tank-icon style (`aquarium_icon_parts.py`), appended to each theme object in display order.
  - Six species display icons appended to the D-3735 objects, with `display.icon` set.
- **Verify:** `make_all.sh`, the guard tests, and an RCT2 audit-tour pass over the new objects. Return contact-sheet PNG paths; the orchestrator posts them.

**Wave 1 review:**
- A goes to `review.concurrency` (save and data integrity).
- B goes to `review`.
- C goes to `review` (pipeline code).
- Bar: P0/P1, plus anything a player or the replica can hit.
- Merge order: A, C (rebased on A), B.

## Wave 2: layout schema (`implement`, effort high, branch `zoo/m26-layout`, after Wave 1 merges)
- **D1 Parse and validate.**
  - Files: `zoo/layout/ParkLayout.h`, `LayoutParse.cpp` (`ReadDocument :508`), `LayoutValidate.cpp` (`CheckWater :417`, the pen path refusal).
  - Errors keep naming JSON paths (`$.houses[2].displays[0].kind`).
  - Tests:
    - `ZooLayoutParse.AHouseNeedsAnAquariumTypeRideObject`, `AHouseDisplayKindTheThemeRefusesNamesItsPath`, `AHouseOverAPenIsRefused`, `AHouseWithoutAPathAtItsEntranceIsRefused`
    - `ADryMoatShallowerThanTwoStepsIsRefused`, `ATrenchWithALowFarSideIsRefused`, `AWaterMoatTooShallowIsRefused`, `AMoatInsideAPenIsRefused`, `AMoatWiderThanTheViewReachIsRefused`
    - `APathInsideANetPenIsAllowed`, `ANetPenPathWithoutADoorIsRefused`
    - `PathOrWaterInsideAPenIsRefused` stays green.
- **D2 Terrain and builder.**
  - Files: `LayoutTerrain.cpp` and `TerrainGrid.*` (the trench is cut after settling as a hard constraint, so settling never slopes into it); `LayoutBuilder.cpp`, where `Fence()` at `:146` skips moat edges, water moats use the water builder, houses are built through game actions (create, place facing, entrance and exit, open) and the A4 display and stock actions, and net doors go in at path crossings.
  - Fixture: `test/tests/testdata/zoo/layouts/m26-exhibits.json`, with one house per theme, a dry-moat tiger pen, a water-moat zebra pen and a walk-through kookaburra aviary.
  - Tests: `ZooLayoutBuild.EveryHouseThemeBuildsOpenWithItsDisplays`, `AMoatPenIsHousedAndViewedAcrossTheMoat`, `TheWalkThroughAviaryHoldsItsPath`, `TheExhibitFixtureSavesReloadsAndStaysHoused` (`SaveReloadCheck.h`), `ZooLayoutTerrain.ADryMoatKeepsItsDepthAfterSettle`.
- **D3 Docs.** `docs/zoo/BUILD.md:211-262` gets the three keys with units.
- **Verify:**
  - `*ZooLayout*:*CommittedParksMatchTheBuilder*`
  - `build/openrct2-cli zoo buildpark test/tests/testdata/zoo/layouts/m26-exhibits.json "$SCRATCH/m26.park"`
  - `build/openrct2-cli zoo-sim "$SCRATCH/m26.park" --days 30 --seed 4 --check` (exit 0)
- **Review:** `review`, same bar.

## Wave 3: replica, then gates

### E: replica (`implement`, effort medium, on `zoo/m26-layout` after D)
- **E1** `tools/zoo-layout/make_replica.py` (`RESERVED :89-110`, `PENS`, `layout_json :859`, `todo_text :913`). Houses (D-3745), with † marking a stand-in:

  | Footprint | Theme | Displays |
  |---|---|---|
  | madagascar | jungle | lemur, Nile croc |
  | world-of-birds | bird | macaw† |
  | aquatic-bird-house | bird | penguin† |
  | world-of-reptiles | reptile | Nile croc† |
  | zoo-center | reptile | tortoise† for Komodo |
  | gorilla-hall | jungle | gorilla |
  | jungleworld | jungle | Nile croc† for gharial |
  | mouse-house | small mammal | empty |
  | world-of-darkness | nocturnal | empty |

  - Stay reserved: monkey-house (closed in the real zoo), giraffe-house, back of house, budgie-landing.
  - Footprints larger than 3×3 are filled with scenery.
  - Moats on the guest-facing edges: dry for `tiger-mountain` and `lions`, water for `giraffe-yard` and `zebra-yard`.
  - `sea-bird-aviary` becomes a net pen with a through path and kookaburras. If placement refuses for space, log it in the todo; don't grow the footprint without a new D-number.
  - Rewrite `bronx-v0.todo.md`: placed houses move out of Reserved, "Moats" leaves Not modelled, and the todo lists stand-ins and empty displays.
  - TDD exception (generator glue). The C++ validator is the check.
- **Verify:**
  - `python3 -I tools/zoo-layout/make_replica.py`
  - `build/openrct2-cli zoo buildpark data/zoo/replica/bronx-v0.json "$SCRATCH/bronx.park"`
  - `build/openrct2-cli zoo-sim "$SCRATCH/bronx.park" --days 30 --seed 4 --check` (exit 0)
  - If a committed-park test covers the replica, regenerate deliberately and say so.

### F: final gates (orchestrator, from `build/`, load-aware)
1. `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background).
2. `heavy ninja -C build install`, then `build/openrct2 scan-objects`.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long tests: `ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`. Still 8/8. No seed edits; on failure, stop and raise.
5. RCT2 audit tours: `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"` (background), then the strict `sprite_audit.py --widget-strict --world-strict …` line from `docs/zoo/BUILD.md`.
6. Determinism must not move: ReplayTests, ZooUpstreamParity, ZooFormatPin (except the A5 pin, if it moved and was named), `CommittedParksMatchTheBuilder`, and the A1 pin.
7. Replica: 30 days of `--check` (E verify), re-run on the merged build.
8. Captures in RCT2 mode with `build/openrct2-cli screenshot <park> <png> <w> <h> <x> <y> <z> <zoom> <rot>` (signature from `BUILD.md:309`):
   - moat plains (lions and zebra across their moats) and Tiger Mountain
   - each of the five new themes, plus the aquarium unchanged
   - the walk-through aviary with a guest inside
   - the Displays page
   - a windowed capture of the B4 swimmer crossing, inspected at native pixels

   Save them to `~/.leo/agents/zoo-screenshots/m26/` (never committed) and post them with `leo_chat_post`.
9. Log D-3730..D-3746 in `docs/zoo/DECISIONS.md`.

## Accepted risks (record in the merge commits)
- In the moat pass, a one-sided drop of ≥2 steps also closes a half-fenced plateau, so a player can build a cliff pen by accident (D-3737).
- In a moat-closed pen, deep interior pools are cut out of the region for non-swimmers. The layout validator refuses this; hand-built parks can still do it.
- The swimmer-escape change (D-3739) can move a replay in which an escaped swimmer reaches deep water. Gate F6 is the check.

## Later (not needed for the replica)
- Per-species `habitat.climb`, and climbers crossing dry moats.
- Moat polylines.
- Per-theme ratings and costs (new RTD rows).
- Multi-tile house shells.
- Humidity and light care.
- Renaming `Aquarium*` code to `House*`.
- Budgie Landing (needs budgerigars).
- Cliff pens.
- The display-only species batches (the next milestone).
