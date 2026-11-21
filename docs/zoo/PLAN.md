# Zoo Fork — Design & Implementation Plan

Status: draft for owner review (2026-11-16). Companion docs: `docs/zoo/ARCHITECTURE.md` (codebase map),
`docs/zoo/DECISIONS.md` (decision log, `D-1xx` entries referenced below).

Scope: turn this OpenRCT2 hard fork into a zoo tycoon game in which animals live in fenced enclosures,
guests on adjacent paths view them, and zookeepers care for them, while keeping a reusable
park-sim core for later forks (water park, ski resort).

---

## 0. Facts verified in source that this plan depends on

Read from source on 2026-11-16, at `b15d6b8d0c`:

| Claim | Where | Consequence |
|---|---|---|
| `union Entity_t { uint8_t pad00[0x200]; EntityBase base; }`, `kMaxEntities = 65535`, `kMaxMiscEntities = 6400` | `entity/EntityRegistry.h:25-39` | Animal struct ≤ 512 B, POD-style. Each `EntityType` has its own list. "Misc" only describes which types count toward the 6400 cap. |
| `EntityType` ends `…, balloon, duck, count` | `entity/EntityBase.h:11` | Append `animal` before `count`. |
| `Guest` and `Staff` have `static_assert(sizeof(...) <= 512)` | `Guest.h:454`, `Staff.h:142` | Any new `Guest` field must stay under the limit. D-106 avoids adding one. |
| Ride-watching is triggered from `Guest::updateWalking` after `PATHING_DESTINATION_REACHED` and **gated by `happiness >= 120`, `nausea <= 140`, `toilet <= 140`**, with a 2849/65536 (≈4 %) chance per waypoint | `Guest.cpp:~5496-5615` | The zoo hook goes *before* the happiness gate (D-107). |
| `GuestFindRideToLookAt` returns false if a wall on the viewing edge (on either tile) is **not** `WallSceneryFlag2::isTransparent` at guest eye height | `Guest.cpp:6414-6480` | Zoo fences must be `"isTransparent": true` to be seen through (D-120). |
| `Guest::updateWatching` plays animations and returns the guest to walking. **It never changes happiness.** (ARCHITECTURE.md §2 says it "nudges happiness"; that is wrong.) | `Guest.cpp:5815-5903` | We add the happiness effect ourselves when a guest finishes watching an enclosure. |
| Watching state packs `edge \| position<<2` into `var37` and sets `currentRide` / `currentSeat` (bit0 = new ride, bit1 = tall). Positions come from `kWatchingPositionOffsets` | `Guest.cpp:153, 5596-5612` | We reuse the edge/position machinery and mark an attraction view with a spare `currentSeat` bit. |
| Tick order: `DateUpdate, ScenarioUpdate, Weather, MapUpdateTiles, MapUpdatePathWideFlags, PeepUpdateAll, VehicleUpdateAll, updateAllMiscEntities, Ride::updateAll, Park::Update, ResearchUpdate, RideRating::UpdateAll, …` | `GameState.cpp:307-335` | The module tick hook goes after `updateAllMiscEntities()`. |
| `kTicksPerMonth = 0x10000` and month ticks advance by 4 per tick, so one month is 16384 ticks; day = `(monthTicks * daysInMonth) >> 16` | `Date.h:15`, `Date.cpp:18,62` | A day is about 528 to 546 ticks. The harness counts day boundaries, not a fixed tick count. |
| `kParkFileCurrentVersion = 63`, `kParkFileMinVersion = 57`. Chunk ids 0x01…0x39 and 0x80 are used, so 0x40 is free | `park/ParkFile.h:22-25`, `ParkFile.cpp:79-104` | Add the zoo chunk at 0x40 and bump the version (D-112). |
| Entities chunk uses the explicit type lists `ReadEntitiesOfTypes<Vehicle, …, Duck>` / `WriteEntitiesOfTypes<…>` | `ParkFile.cpp:2829-2843` | Append `Animal`. |
| `StaffType { handyman, mechanic, security, entertainer, count }`, and `AnimationPeepType` = `guest` + the staff types | `Staff.h:31`, `PeepAnimations.h:28-35` | Append `zookeeper` to both. |
| Peep image index = `baseImage + direction + frame*4`, where direction = imageDirection>>3 (0–3). Duck uses the same layout (`SPR_DUCK + offset*4 + direction/8`) | `Paint.Peep.cpp:33-39`, `Duck.cpp:285` | Animal image tables use **frame-major, direction-minor** ordering. |
| Sprite bounds are inferred by drawing all frames into a 200×200 bitmap centred on the anchor (`inferMaxAnimationDimensions`), and bounds are `uint8_t` | `PeepAnimations.cpp:284` | Single-image animal sprites must fit within ±100 px of the anchor. Larger animals need a composite (M5). |
| Projection `screen = (ry − rx, ((rx + ry) >> 1) − z)` | `Viewport.cpp:1919-1924` | One world unit is 1 px horizontally per axis and 1 px vertically per z unit. A tile (32 units) is 64 px wide. `kCoordsZStep = 8`. |
| PNG image-table entries accept `path, x, y, srcX, srcY, srcWidth, srcHeight, palette, format, zoom` | `drawing/ImageImporter.cpp:443-460` | The art pipeline writes `x` and `y` = −anchor pixel. |
| `EntityTweener` only tweens `Guest`, `Staff` and `Vehicle` | `EntityTweener.cpp:83-91` | Add `Animal`, otherwise animals visibly step at 40 Hz. |
| `simulate <park> <ticks>` exists and the root sub-command table is `kRootCommands` | `command_line/SimulateCommands.cpp`, `RootCommands.cpp:143-149` | Add `zoo-sim` as a sibling sub-command. |
| Wall JSON flags2 has `isTransparent` and `isAnimated`. Bits 5–7 of `WallSceneryFlag2` are free, while `WallSceneryFlag` (8 bits) is full | `WallSceneryEntry.h:20-40`, `WallObject.cpp:121-144` | A future `isAnimalBarrier` flag goes in flags2 (M5). |
| Blender 5.2.1 LTS installed at `/Applications/Blender.app` | local | Art pipeline target. |

---

## 1. Core design

### 1.1 Module layout

```
src/openrct2/sim/            generic park-sim seams (no zoo knowledge)
  SimModule.h                ISimModule, SimModuleRegistry, ModuleStateStore
  Attraction.h               AttractionKind, AttractionRef, IAttractionProvider, AttractionRegistry
src/openrct2/peep/GuestViewing.{h,cpp}   core: guest "view an attraction from a path" behaviour
src/openrct2/zoo/            all zoo-specific code
  ZooModule.{h,cpp}          implements ISimModule; owns ZooState; registers providers/listeners/chunk
  ZooIdentifiers.h           EnclosureId (TIdentifier<uint16_t, …>)
  ZooState.{h,cpp}           EnclosureRegistry + zoo-level counters (lives in ModuleStateStore)
  enclosure/                 EnclosureDetector (pure), EnclosureMapView (adapter), EnclosureRegistry
  entity/Animal.{h,cpp}      Animal entity (EntityType::animal)
  object/AnimalObject.{h,cpp}
  staff/ZookeeperBehaviour.{h,cpp}
  guest/EnclosureAttractionProvider.{h,cpp}
  paint/Paint.Animal.{h,cpp}
  actions/Animal{Place,Remove}Action.{h,cpp}
  park/ZooParkChunk.{h,cpp}
  harness/{ScriptedParkBuilder,ZooSim,ZooSimStats}.{h,cpp}
src/openrct2/command_line/ZooSimCommands.cpp
test/tests/zoo/*.cpp
data/zoo/objects/<id>/object.json + images/   repo-committed open objects (no $RCT2/$G1)
tools/zoo-art/               Blender + verification + packaging scripts
art/zoo/                     .blend sources, concept art, licences
```

Rule: `zoo/` may include core headers, and core may include only `sim/` headers. M1 had three
exceptions, removed in M3: the switch-site cases that name `Animal`/zookeeper now go through registries
(D-1300..D-1304). The enum appends stay as reserved slots because their values are saved (D-1307), and
`Context.cpp` includes `zoo/ZooModule.h` to register the module.

### 1.2 Enclosures (first-class, not a fake Ride; D-101)

- An **enclosure** is a set of tiles closed off by barrier edges, plus metadata:
  `EnclosureId id; std::vector<TileCoordsXY> tiles (sorted); std::vector<ViewEdge> viewEdges;
  ViewEdge feedPoint; uint16_t foodStock; stats {views, satisfactionSum}; std::string name`.
  It is an ordinary C++ object inside `ZooState::enclosures` and is not an entity, so the 512 B
  limit does not apply.
- `ViewEdge = {TileCoordsXYZ pathTile; Direction edge}`: a footpath tile outside the enclosure whose
  `edge` touches an enclosure tile across a barrier. These are both the guest viewing spots and the
  keeper feeding spots.
- **Existence (D-102):** enclosures are not auto-created for every fenced region. One is created when
  `AnimalPlaceAction` puts the first animal into an enclosed region, and is dissolved by a recompute
  that finds its region open or empty of animals. This avoids phantom enclosures around fenced
  gardens.
- **Detector (D-103):** `DetectRegion(const IEnclosureMapView&, TileCoordsXY seed, DetectorOptions)
  → RegionResult{bool enclosed; Reason reason; tiles; viewEdges}`. It does a BFS over tiles. A step
  from tile A to neighbour B in direction d is **blocked** iff `view.edgeBlocked(A, d)`, which is true
  when A has a barrier wall with direction d, **or** B has one with direction `DirectionReverse(d)`,
  and that wall's `[baseZ, clearanceZ)` overlaps the ground band
  `[min(surfA, surfB), max(surfA, surfB) + kAnimalClearance)`. The barrier predicate is injected:
  in M1 any non-door wall is a barrier, and in M5 it becomes per-species fence strength. The region
  is **not enclosed** if the BFS reaches a map edge or a tile outside the park, a tile with a
  footpath, track or entrance element (`Reason::pathInside` etc.), or exceeds
  `DetectorOptions::maxTiles` (default 1024). The map view is an interface, so the detector is a
  pure function that unit tests drive with a fake grid and no game context.
- **Recompute:** the `ZooModule` subscribes to a new core post-execute action listener
  (`GameActions::addExecuteListener`), which runs on every peer for every successful `Execute`, so it
  is deterministic. Wall, footpath, land, scenery, entrance or track actions mark the zoo dirty.
  Recompute happens at the start of the next zoo tick and again after load. **Identity (D-104):**
  each existing enclosure re-seeds the detector from its first tile still holding an animal. On a
  split, the largest region keeps the id. On a merge, the lowest id survives and absorbs the others'
  animals. An animal whose region opens becomes `unhoused`. In M1 it idles in place; escape
  behaviour comes in M4.

### 1.3 Animals (new entity type; D-105)

- `EntityType::animal` is appended before `count`. It has its own entity list, is **not** classified
  as misc (so it doesn't count toward the 6400 cap), and is updated by `ZooModule::tick` iterating
  `EntityList<Animal>`. It is never touched by `updateAllMiscEntities`.
- `struct Animal : EntityBase` (POD, `static_assert(sizeof(Animal) <= 512)`). Fields:
  `ObjectEntryIndex speciesIndex; EnclosureId enclosure; AnimalState state; uint8_t subState;
  AnimalAnim anim; uint8_t frame, frameTimer; CoordsXY destination; uint16_t stateTimer;
  uint8_t fullness, thirst, space, enrichment, welfare; uint8_t flags; uint32_t birthDate;
  uint16_t nameIndex`. That is about 40 B on top of `EntityBase`, leaving room for M4/M9 fields.
- States (M1): `roaming` (walk to a random enclosure tile), `idle` (stand for `stateTimer` ticks),
  `goingToFood` (walk to the enclosure tile across `feedPoint.edge`), `eating`, `unhoused`. Animals
  move sub-tile at the species `walkSpeed`. Before every step they check that the next tile is in the
  enclosure and that the edge is not blocked. All randomness uses `ScenarioRand()`, and order is list
  order (determinism).
- Needs: M1 has **fullness** only (255 = sated). It decays by species `foodDecayPer128Ticks` in a
  per-animal staggered 128-tick update (same pattern as `tick128UpdateGuest`). In M1,
  `welfare = fullness`. In M4, welfare becomes a weighted composite of food, water, space,
  enrichment, health and social.
- Painting: `Paint.Animal.cpp` mirrors `Paint.Duck.cpp`:
  `image = baseImage(anim) + frameOffsets[frame]*4 + (imageDirection >> 3)`, drawn with
  `PaintAddImageAsParent` and a bounding box sized from the species footprint. Add `Animal` to
  `EntityTweener` so movement is interpolated (no-teleport rule).

### 1.4 Guest viewing (reuses `PeepState::watching`; D-106, D-107, D-108)

- New core file `peep/GuestViewing.cpp` with two entry points, called from two one-line hooks in
  `Guest.cpp`:
  1. `GuestTryViewAttraction(Guest&)` is called in `updateWalking` right after the
     `peepFlags::leavingPark` check and **before** the `happiness < 120` gate, because a zoo should be
     able to cheer up unhappy guests. Its own gates: not leaving the park, nausea ≤ 140,
     toilet ≤ 140, not on a level crossing, and a chance of `kViewAttemptChance` per waypoint
     (default 1/4, tunable in the harness). For each free edge of the current path tile, chosen in
     `ScenarioRand` rotation order, it asks `AttractionRegistry::findViewable(pathTile, edge)`. On a
     hit, it reuses the watching set-up: position slot search over `kWatchingPositionOffsets`,
     `var37 = edge | pos<<2`, `currentRide = RideId::GetNull()`,
     `currentSeat = kSeatFlagAttraction` (bit 2), `setState(watching)`. The existing scenery thought
     is **not** inserted. Line of sight across the edge is checked by the provider: the barrier must
     be transparent, or the edge must have no wall.
  2. `GuestFinishViewing(Guest&)` is called from `updateWatching` at the point where `timeToStand`
     reaches 0, if `currentSeat & kSeatFlagAttraction`. It re-resolves the attraction from
     `(tile, var37 & 3)`, so a fence or enclosure removed mid-view yields no effect, never a stale
     id. It computes `sat = provider.viewSatisfaction(ref, guest)`, applies
     `happinessTarget = clamp(happinessTarget + sat)` (the same field `onEnterRide` uses), and calls
     `provider.onViewed(ref, sat)` for stats.
- No new `Guest` field is needed. The enclosure is derived from tile+edge, and the marker bit lives
  in `currentSeat`, which watching already owns and the park file already saves.
- **Attraction seam:** `sim/Attraction.h`:
  ```cpp
  enum class AttractionKind : uint8_t { ride, enclosure /* future: pool, slope */ };
  struct AttractionRef { AttractionKind kind; uint16_t id; };
  class IAttractionProvider {
  public:
      virtual ~IAttractionProvider() = default;
      virtual std::optional<AttractionRef> findViewable(const TileCoordsXYZ& pathTile, Direction edge) const = 0;
      virtual int16_t viewSatisfaction(AttractionRef, const Guest&) const = 0;
      virtual void onViewed(AttractionRef, int16_t satisfaction) = 0;
      // M6 adds: appeal(), isOpen(), goalTile(), price() for goal-seeking/choice
  };
  ```
  `AttractionRegistry` holds non-owning providers in registration order and lives on the
  `SimModuleRegistry`. In M1 only the enclosure provider exists. In M6 a `RideAttractionProvider`
  adapts `Ride`, and `GuestFindBestRideToGoOn` is generalised to pick across kinds.
- M1 satisfaction formula (enclosure provider):
  `sat = animals == 0 ? 0 : (appeal * (welfare − kWelfareNeutral)) / kViewScale`, with
  `kWelfareNeutral = 64` and `kViewScale` chosen so that appeal 60 at welfare 255 gives +30, the
  same as a toilet visit (`Guest.cpp` shop interact). Welfare below 64 gives a small negative
  value, so sad animals upset guests. `welfare` is the enclosure mean.

### 1.5 Zookeepers (D-111)

- `StaffType::zookeeper` and `AnimationPeepType::zookeeper` are appended. Each gets a wage in
  `GetStaffWage`, a default colour, hire validation, and a `peep_animations` object
  (`zoo.peep_animations.zookeeper`, Blender placeholder).
- Behaviour in `zoo/staff/ZookeeperBehaviour.cpp`, called from the `Staff::doPathFinding` switch and a
  new appended `PeepState::feedingAnimals`:
  - When idle, every 128 ticks (staggered), the keeper picks the nearest enclosure in its patrol area
    with `foodStock < animalCount`, breaking ties by `EnclosureId`. It sets the pathfind goal to that
    enclosure's `feedPoint.pathTile`, following the mechanic "head to ride" pattern
    (`Staff::doMechanicPathFinding`, `Staff::updateAnswering`).
  - On arrival it faces `feedPoint.edge`, enters `feedingAnimals`, and plays the feed animation (the
    `staffWatering` animation slot with new sprites, so the fixed `PeepAnimations::animations[37]`
    table is unchanged) for `kFeedTicks`. Then it sets `foodStock += kRationsPerAnimal *
    animalCount` and returns to patrol.
  - **M1 feeds over the fence:** keepers never enter enclosures, so M1 needs no gates and no keeper
    walking off-path. Gates (door walls) and in-enclosure tasks (cleaning, vet) come in M5.
- Animals eat from the feed point: an animal with `fullness < kHungryThreshold` and `foodStock > 0`
  walks to the enclosure tile across `feedPoint.edge`, plays `eat`, then `fullness += kMealSize` and
  `foodStock -= 1`.

### 1.6 Generic core seams (what the park-sim core gains)

| Seam | When | Shape |
|---|---|---|
| Tick hook + module state | M1 | `ISimModule { id(); onTick(GameState_t&); onReset(GameState_t&); onPostLoad(GameState_t&); readWriteChunk(OrcaStream&, GameState_t&) }`. `SimModuleRegistry` is passed into `Context` (DI) and called from `GameState::tick` after `updateAllMiscEntities()`. `GameState_t::modules` is a `ModuleStateStore` (type-indexed `unique_ptr<IModuleState>`), reset by `gameStateInitAll` and load. |
| Post-execute action listener | M1 | `GameActions::addExecuteListener(std::function<void(const GameAction&, const Result&)>)`, invoked in `GameActionRunner` after a successful `Execute` on every peer. |
| Module park-file chunk | M1 | `ParkFile` iterates registered modules after the core chunks and calls `readWriteChunk` with the module's chunk id (zoo = 0x40). |
| Attraction interface | M1 (viewing), M6 (choice, done) | §1.4; goals, draws and rating points D-1501..D-1506. |
| Entity-type descriptor registry | M3 (done) | `entity/EntityTypeRegistry.h`; Duck is a core descriptor, the zoo registers Animal via `ISimModule::registerEntityTypes` (D-1300). |
| Staff-type descriptor table | M3 (done) | `entity/StaffTypeRegistry.h`; four upstream rows, the zookeeper row via `registerStaffTypes` (D-1301). |
| Module action registration | M3 (done) | `GameActions::ModuleActionRegistry` via `registerActions` (D-1302). |
| Module object types | M3 (done) | `ObjectFactory::ModuleObjectTypeRegistry` via `registerObjectTypes` (D-1303). |
| Script entity bindings | M3 (done) | `Scripting::ScriptEntityBindingRegistry` via `registerScriptBindings`; the zoo's `ScAnimal` (D-1304). |

---

## 2. Reuse vs replace

| Subsystem | Verdict | Notes |
|---|---|---|
| Guests (`Guest`, motives, thoughts, footpath pathfinding, spending) | **Reuse + hook** | Two hook lines in `Guest.cpp` and the new `peep/GuestViewing.cpp`. New `PeepThoughtType`s (e.g. "animals look happy/sad") come in M4. |
| Staff | **Extend** | Zookeeper type appended in M1. The staff-type table refactor comes in M3. Handyman, mechanic and security stay. Entertainers stay but can be hidden (§3). |
| Entity registry | **Extend** | `EntityType::animal` in M1, descriptor registry in M3. |
| Finances | **Reuse + extend** | Admission, loans, wages and marketing as-is. M4 appends `ExpenditureType::animalFeed` and `animalPurchase` and adds finance window columns. |
| Research | **Extend (M7, done)** | New `Research::EntryType::animal` plus categories. Ride categories are hidden in M8. |
| Scenarios / objectives / awards | **Extend (M7, done)** | New objectives (`animalsBy`, `speciesCount`, `avgWelfareBy`), zoo awards. Ride objectives are hidden in M8. |
| UI (`openrct2-ui`) | **Reuse framework, add windows (M2/M6)** | Animal placement tool, enclosure window, animal window, zookeeper in the staff list. Ride windows are hidden later. |
| Rides | **Keep code, hidden in zoo parks (M8, done)** | Not deleted. Saves with rides still load and run. Guests still ride them if present. |
| Objects | **Extend** | `ObjectType::animal` in M1. Zoo walls are plain `walls` objects with `isTransparent`. JSON/`.parkobj` only, no `$RCT2`/`$G1`. |
| Paint | **Extend** | `Paint.Animal.cpp`. Large animals need composite images in M5. |
| Save format | **Extend** | `Animal` in the entities chunk, new zoo chunk 0x40 with its own schema version, core `kParkFileCurrentVersion` 63 → 64 and `kParkFileMinVersion` → 64 (D-112). |
| Network / replays | **Keep deterministic** | Everything goes through actions and `ScenarioRand`. Tested as a feature in M8 (D-1810). `GameStateSnapshots` gets the Animal case in M1 so desync tooling keeps working. |
| Scripting | **Extend (M3)** | `ScAnimal`, zoo actions are scriptable for free via the action visitor, and the `"animal"` entity type name is added in M1. |
| Headless/CLI | **Extend** | `zoo-sim` sub-command (§4). |

---

## 3. Proposed removals / disablements (nothing deleted now)

Refreshed in M16 (2026-11-18) against the tree at HEAD. Nothing here is deleted; the brief forbids removing large
subsystems. "Bypassed" says what the zoo does today and where it is decided; "Removable later" is the part that
could go once the fork stops loading old saves and RCT2 data. Sizes are lines of `.cpp`/`.h`/`.hpp` at HEAD.

| Item | Bypassed today (evidence) | Removable later |
|---|---|---|
| Ride construction UI, ride/shop picker | Refused in zoo parks: `RideCreateAction` rejects non-shop ride types while `ZooFeatureFlags::ridesEnabled` is off, and the ride window hides construction (D-1802, D-1803, D-1806; `ZooRideGate`, `ZooRidesOff` tests). Shops and facilities reuse the ride entry. | The construction windows (`src/openrct2-ui/windows`, 72.6k lines in all, mostly ride windows) once no park can enable rides. |
| Ride research, objectives, awards | Filtered by the same flag: research skips ride categories (D-1805), the editor hides ride objectives (D-1809), eight awards are excluded after upstream's draw (D-1804). `ZooUpstreamParity.NotGatedOutsideZoo` keeps upstream behaviour outside zoo parks. | Ride items, objectives and awards, with the saves that need them. |
| Track designs, track designer/manager, `track` CLI | Hidden when legacy import is off: no designer or manager in the title toolbox, `.td4`/`.td6` skipped by the index, `track` and `set-rct2` refused (D-1811). | `rct2/T6*`, `rct1/T4*`, the track designer and manager windows. |
| Ride simulation and paint (`ride/` 102k lines, `paint/track/` 299k lines) | Compiled and linked; unused in a zoo park with rides off. Existing rides in loaded saves still run (D-1806). The M15 coverage audit scopes the track, station, ride-fence and support sprite ranges (g1 3124-3704, 14000-28882) out as unreachable in a zoo (`docs/zoo/audit/m15-out-of-scope.json`, ten entries). | The largest saving by far (about 400k lines), and the riskiest: shops, `Ride` as the shop host, and the vehicle code are entangled with `Guest` and `Park`. Needs its own milestone, a save-format decision and a replacement host for shops. |
| Mechanics | Hireable only while a ride can break down, or while one is on staff (D-1806). | With rides. |
| RCT1/RCT2 importers (S4/S6/SV4/SV6/TD4/TD6/SC4/SC6), `rct1/` 6.7k, `rct2/` 4.5k, `rct12/` 3.7k lines | `ZOO_LEGACY_IMPORT=OFF` (default) switches off user entry points: file browser, scenario and track indexes, startup files, `convert`. `Context::LoadParkFromFile` and the importers stay ungated because upstream's tests load `.sv6` fixtures (D-1811). | The importers and their fixtures, with the upstream tests that use them (`S6ImportExportTests`, `ReplayTests`, parts of `Pathfinding`, `RideRatings`). Has to go together with the test data; about 15k lines. |
| `$RCT2`/`$G1`/`$CSG` image refs, legacy `.DAT` objects, g1/g2 loading | Open mode (`ZOO_NO_RCT2`, or the GUI with no `game_path` and legacy import off) draws every sprite the zoo reaches from `data/zoo/g1-open`: 0 missing, 0 blank over the M15 walks (`docs/zoo/audit/m15-final.json`; baseline 808 missing). RCT2-data mode still works when `game_path` is set (BUILD.md). | The RCT2 path search, `GfxLoadG1` stub path and `$RCT2:` loader, once nobody needs RCT2-data mode. Not before: RCT2-data mode is the reference the open art is compared against. |
| RCT title sequences, scenario packs, intro | The zoo title (`zoo title`, D-1812) and `.park` scenarios (M7, M12) replace them in the UI; the macOS package leaves out the RCT2-park title sequence (D-2016). `openrct2 intro` was not exercised in this pass. | `openrct2.parkseq`, the RCT1/RCT2 scenario lists, the intro command. |
| Ride music objects, vehicle sounds | Not bypassed, only unused: the macOS package drops every ride music object but the title track and both music packs (D-2016, about 50 MB). | The music objects in `data/` and the audio code for ride channels. |
| Network (`network/` 9k lines) | Kept deliberately: multiplayer is tested as a feature (D-1810). | Nothing proposed. |
| Entertainers, ducks, jumping fountains | Kept as zoo mascots and park decor. | Nothing proposed. |

What the zoo bypasses is decided in one place per concern (`ISimModule::hidesRides`, `core/LegacyImport`,
`OpenDataRuntime`), so each removal above is a flag flip first and a deletion second. The order that costs least:
RCT music and title sequences, then the legacy importers with their fixtures, then the RCT2 loader, and the ride
subsystem last.

---

## 4. Test loop — headless zoo harness

### 4.1 Shape

- Library: `zoo/harness/ZooSim.{h,cpp}` provides
  `ZooSimResult RunZooSim(IContext&, const ZooSimConfig&)` and `json_t ZooSimStatsToJson(const ZooSimResult&)`.
  The CLI and gtest both call it in-process. No subprocess.
- `ZooSimConfig { ParkSource source; uint32_t days; uint64_t seed; uint32_t sampleEveryDays = 1;
  std::optional<fs::path> savePark; Overrides overrides /* e.g. viewAttemptChance */ }`, where
  `ParkSource` is either a `.park` path or `scripted:<name>`.
- CLI (new `command_line/ZooSimCommands.cpp`, registered in `kRootCommands` next to `simulate`):
  ```
  openrct2-cli zoo-sim <park.park | scripted:<name>> --days N [--seed S] [--sample-every D]
                       [--out stats.json] [--save-park out.park] [--set key=value]...
  openrct2-cli zoo-sim --list-scenarios
  ```
  Exit codes: 0 = ok, 1 = load/run error, 2 = invariant violation (when `--check` is set).
- **Scripted parks** (`zoo/harness/ScriptedParkBuilder`) build everything through game actions, so
  the same code paths as play are exercised. Steps: `gameStateInitAll(mapSize)`, flatten and own
  land, place a park entrance, footpaths, fences, animals, staff, set the entrance fee, open the park.
  Scenarios are named C++ functions in a registry, e.g. `m1-capybara` and `m1-control` (identical
  but with no animals). Builders use **only repo-committed open objects** from `data/zoo/objects/`
  plus whatever base objects the parallel no-RCT2 task commits (terrain, footpath, park entrance,
  guest animations, peep names). If that task is late, M1 step 1 commits stub base objects with
  1×1 transparent PNGs under `test/tests/testdata/zoo/objects/`. No RCT2 data is required at any
  point, and `.park` fixtures used in tests are themselves produced by `--save-park` from scripted
  builders.

### 4.2 Determinism

- After the park is built or loaded: `ScenarioRandSeed(splitmix(seed), splitmix(seed+1))`,
  `gGameSpeed = 1`, network mode `none`, headless + no graphics. Saved RNG state in a loaded park is
  overridden, so `--seed` fully determines the run.
- Days: tick `gameStateUpdateLogic()` until `N` day-boundary transitions (day index changes) have
  happened. `meta.ticks` is recorded.
- JSON is written with sorted keys and fixed formatting. Floats (`avgHappiness`, means) are rounded
  to 2 dp. Integer sim state is the source of truth.

### 4.3 Stats JSON (schema v1)

```json
{
  "schemaVersion": 1,
  "meta": { "park": "scripted:m1-capybara", "seed": 1, "days": 30, "ticks": 15856, "build": "<git sha>" },
  "final": {
    "date": { "year": 1, "month": 3, "day": 30 },
    "guestsInPark": 87, "avgHappiness": 171.4, "cash": 1234500, "parkRating": 612,
    "animals":    [ { "id": 12, "species": "zoo.animal.capybara", "enclosure": 0, "state": "idle",
                      "fullness": 201, "welfare": 201, "needs": { "food": 201 } } ],
    "enclosures": [ { "id": 0, "tiles": 25, "animals": 3, "foodStock": 4, "views": 412,
                      "avgViewSatisfaction": 27.8, "avgWelfare": 198.0 } ],
    "staff":      [ { "id": 40, "type": "zookeeper", "feedsCompleted": 18 } ]
  },
  "daily": [ { "day": 1, "guestsInPark": 3, "avgHappiness": 128.0, "cash": 1000000, "parkRating": 500,
               "minAnimalFullness": 255, "views": 0 } ]
}
```
Money is raw `money64` (no formatting). `needs` gains `water/space/enrichment` in M4 without a
schema bump, because readers must ignore unknown keys. Renames or removals bump `schemaVersion`.

### 4.4 gtest integration and golden policy (D-114)

`test/tests/zoo/ZooSimTests.cpp` (fixture creates a headless context, as `PlayTests.cpp` does):

1. **Determinism (exact):** run `m1-capybara` for 10 days twice with seed 1 → byte-identical JSON.
   Run once with seed 2 → different. This guards the network/replay property.
2. **Invariants (directional, the real acceptance):**
   - `avgHappiness(m1-capybara) − avgHappiness(m1-control) ≥ 8` at day 30 (seed 1).
   - With a keeper: `minAnimalFullness > 0` on every day. Without a keeper (`--set keepers=0`):
     fullness reaches 0 before day `ceil(255 / dailyDecay) + 1`.
   - `enclosures[0].views > 0`, and every animal position over the run was inside its enclosure
     (tracked by a per-tick trace hook in the harness, `ZooSimConfig::traceSink`).
3. **Golden envelope:** `test/tests/testdata/zoo/golden/m1-capybara-30d-seed1.json` compared with
   these tolerances: `guestsInPark` ±5 % (min ±2), `avgHappiness` ±4.0, `cash` ±2 %,
   `parkRating` ±25, per-animal `welfare` ±16, enclosure `views` ±10 %, `foodStock` ±2, and exact
   structural match (same ids, species, counts). Tolerances absorb harmless retuning. Anything
   outside fails with a per-field diff. Regenerate with
   `openrct2-cli zoo-sim scripted:m1-capybara --days 30 --seed 1 --out <golden>`. The commit must
   include the JSON diff and a reason line.
4. Runtime budget: each harness test under 3 s on Dionysus (tiny 32×32 map, ≤ 100 guests). Measure
   when it is added. A slow test is a defect.

---

## 5. Art pipeline (Blender → .parkobj)

### 5.1 Projection constants (verified against `Translate3DTo2DWithZ`)

- Game: ground axes project to `x → (−1, +½)` and `y → (+1, +½)` px per world unit, and `z → (0, −1)`.
  A tile (32 units) is a 64×32 px diamond, and one z unit is 1 px.
- Blender equivalent: **orthographic camera, elevation 30°** (`rotation_euler.x = 60°`), azimuth
  `45° + 90°·k` for view k ∈ 0..3. With 1 Blender unit (BU) = 1 tile, horizontal scale is
  `64/√2 ≈ 45.255 px/BU`, so `ortho_scale = W_px · √2 / 64` for a render W px wide. True ortho at
  30° gives vertical BU→px of `45.255·cos30° = 39.19`, but the game needs 32 px per tile of height.
  **Scale the model's Z by √(2/3) ≈ 0.8165** (on a parent empty) before rendering (D-115).
- Calibration test (pipeline step 0, must pass before any asset): render a 1×1×1-tile cube at the
  origin. Assert that its top face is a 64×32 diamond and its vertical edges are 32 px, with corners
  within 1 px of the analytic positions.

### 5.2 Scripts (`tools/zoo-art/`)

| Script | Runs as | Does |
|---|---|---|
| `render_sprites.py` | `/Applications/Blender.app/Contents/MacOS/Blender -b art/zoo/<asset>.blend -P tools/zoo-art/render_sprites.py -- --spec art/zoo/<asset>.sprite.json --out build/zoo-art/<asset>/` | Sets up the camera per §5.1, renders each animation × frame × view as RGBA PNG (Eevee, no AA on the alpha edge, flat/toon shading), plus a footprint-marker pass per view. Writes `manifest.json` with the analytic anchor pixel of world origin per image. |
| `verify_sprites.py` | `python3 -I tools/zoo-art/verify_sprites.py build/zoo-art/<asset>/manifest.json` | Absolute checks (§5.4). Exit 1 on failure. |
| `package_parkobj.py` | `python3 -I tools/zoo-art/package_parkobj.py build/zoo-art/<asset>/ --object art/zoo/<asset>.object.json --out data/zoo/objects/<id>/` | Crops each PNG to its opaque bbox, sets `x = −(anchorX − cropX)` and `y = −(anchorY − cropY)`, writes `images/*.png` and the `images` array in **frame-major, direction-minor** order, fails on any `$` image reference, and optionally zips to `<id>.parkobj` (`object.json` + `images/`). |
| `make_all.sh` | shell | Runs the three scripts for every asset in `art/zoo/assets.txt`. |

Sprite spec (`<asset>.sprite.json`): `{ "kind": "animal|peep|wall", "renderSize": [128,128],
"footprintTiles": [1,1], "animations": { "walk": {"action": "Walk", "frames": 8},
"idle": {"action": "Idle", "frames": 4}, "eat": {"action": "Eat", "frames": 6} } }`.

### 5.3 Sizes and frame counts

- **Animals (our format):** 4 views × (walk 8 + idle 4 + eat 6) = 72 images per species in M1.
  The M1 capybara fits in about 40×28 px at zoom 0. Bounds come from `inferMaxAnimationDimensions`
  semantics (200×200 canvas), so a single image must stay within ±100 px of the anchor. Larger
  species (M5) split into parts painted as child images.
- **Peeps (zookeeper):** must provide every animation the zookeeper type requires (the new
  `availableZookeeperAnimations`: `walking`, `watchRide`, `hanging`, `drowning`, `staffWatering`,
  the last used as "feed"). Frame counts are data-driven via `frameOffsets`. The M1 placeholder uses
  walk 8 frames, and 4 frames for the others, which may share images. Size should stay within the
  usual peep envelope (about 16 px wide, about 30 px tall). Before finalising, check the handyman
  object in the downloaded objects repo for exact peep conventions. It was not available locally.
- **Fences (walls objects):** M1 has flat ground only (`isAllowedOnSlope: false`), and the image set
  follows `WallObject`'s layout for flat walls (2 images: NE/SW-facing and NW/SE-facing). Slopes come
  in M5.
- Palette: the engine's `ImageImporter` quantises RGBA PNGs to the game palette at load. Blender
  output stays RGBA and `palette` is left unset. Recolour masks (remap colours) come in M10.
  **Updated in M10:** masked materials are packaged on the remap ramps (D-2012); the keeper's shirt and cap and the
  fence rails, paint and gate frame recolour, animals do not (D-2003).
- **Zoom levels (M10, D-2004):** animals, juveniles and the keeper carry their own zoom-1 and zoom-2 images, box-
  filtered from the zoom-0 render and appended after every existing index (D-2010). Each must stay readable at every
  zoom: at least 8, 4 and 2 px tall with 2 tone groups and a luma span of 64 (D-2008). Final zoom-0 heights: zebra
  15 px, flamingo 13, capybara 9, giant tortoise 8, meerkat 10 standing (8 walking), keeper 18.

### 5.4 Verification (absolute, not relative; D-116)

1. **Pipeline (`verify_sprites.py`)**, per image:
   (a) the footprint-marker pass's diamond corners match the analytic projection of the footprint
   tile corners at z = 0 relative to the recorded anchor, within 1 px;
   (b) the animal's lowest opaque pixel row equals the anchor row within 1 px (feet on ground, not
   floating or sunk), and contact pixels lie inside the projected footprint diamond;
   (c) per animation, the anchor-relative centroid drifts by ≤ 1 px between frames for idle/eat,
   and by monotone, bounded steps for walk (no jitter or teleport within a cycle).
2. **In-engine (`test/tests/zoo/ZooSpriteAnchorTests.cpp`)** loads the committed object, draws each
   frame with `GfxDrawSpriteSoftware` at a known screen anchor (the same technique as
   `inferMaxAnimationDimensions`), and asserts (b) against ground truth computed from
   `Translate3DTo2DWithZ` of the footprint corners. This checks the packaged object as the game reads
   it, offsets included.
3. **Rebuild means reimport:** after packaging, `openrct2-cli scan-objects` (or a test-context
   restart) must run before screenshots, and the object repository index must be newer than the
   PNGs.

### 5.5 Concept art & textures

Codex produces species concept sheets (side, front, top) and tileable textures (fur, hide, foliage)
into `art/zoo/concepts/<species>/`. Each file gets a provenance line in `art/zoo/LICENSES.md`. Models
are built low-poly in Blender against the sheets. Textures are baked to simple albedo, because the
game palette flattens fine detail. Placeholder art (M1) is primitive geometry (capsules, boxes)
with flat colours and no Codex step.

**Updated in M10 (D-2001, D-2002):** Codex made SVG orthographic sheets with game-unit dimensions
(`art/zoo/concepts/<asset>/sheet.svg`, provenance in `art/zoo/LICENSES.md`) instead of painted textures, since the
palette flattens texture. Models stay flat-shaded: three tones per material from the fixed light, a warm savanna
palette, saturated identity colours.

---

## 6. Milestones

Prerequisite **M0 (parallel task, not ours):** headless run without RCT2 data, plus open base objects.
M1 steps 1 and 13 depend on it, and each has a stub fallback.

### M1 — Vertical slice
- **Scope:** one species (capybara, placeholder art), fence-built enclosure, enclosure detector and
  registry, Animal entity that roams and has a fullness need, AnimalPlace/Remove actions, zookeeper
  who feeds over the fence, guests who view from paths and get happier, zoo park-file chunk, the
  `zoo-sim` harness with golden, and a screenshot.
- **Files:** §7.
- **Acceptance:** all `Zoo*` gtests green (determinism, invariants, golden). `zoo-sim
  scripted:m1-capybara --days 30` shows `avgHappiness` ≥ control + 8 and minimum fullness > 0. A
  screenshot of the saved park shows animals inside the fence, a keeper at the feed point and
  guests watching, inspected at native pixels. A windowed or `--save-park` capture over consecutive
  days shows animals moving without jumps.

### M2 — Playable slice (UI)
- **Scope:** "Zoo" toolbar button, animal placement tool (species picker, enclosure highlight, error
  "Area not enclosed"), enclosure window (name, animals, food stock, views, welfare), animal window
  (needs bars, follow camera), zookeeper in hire list, viewport picking for animals.
- **Files:** `openrct2-ui/windows/{ZooAnimalPlace,Enclosure,Animal}.cpp`,
  `openrct2-ui/interface/ViewportInteraction.cpp`, `openrct2-ui/windows/StaffList.cpp`, string
  entries in `data/language/en-GB.txt`.
- **Acceptance:** scripted UI-free tests for any new actions. A manual run builds the M1 scenario by
  hand from a blank park (recorded capture). Screenshots of each window.

### M3 — Core seams
- **Scope:** entity-type descriptor registry (port Duck, then Animal), staff-type descriptor table
  (zookeeper becomes a row), module action registration, `ScAnimal` scripting binding. This removes
  the M1 "core names zoo types" exceptions.
- **Files:** `entity/EntityBase.cpp`, `EntityRegistry.cpp`, `paint/Paint.Entity.cpp`,
  `park/ParkFile.cpp`, `GameStateSnapshots.cpp`, `scripting/bindings/entity/*`, `entity/Staff.cpp`,
  `PatrolArea.cpp`, `management/Award.cpp`, `actions/GameActionRegistry.cpp`.
- **Acceptance:** zero behaviour change. M1 golden passes unchanged, the full upstream suite passes
  (including `ReplayTests`), and `grep -r "zoo/" src/openrct2 --include=*.cpp` outside `zoo/`
  returns only module registration in `Context.cpp`.

### M4 — Needs & welfare
- **Scope:** water (trough scenery object or water tiles in enclosure), space (tiles per animal vs
  species requirement), enrichment (scenery tagged `enrichment` inside enclosure), health, a
  composite welfare score, guest thoughts (animals happy/sad), animal thoughts in the animal window,
  feed cost (`ExpenditureType::animalFeed`), unhoused animals escaping and guest fear.
- **Acceptance:** harness invariants per need (removing water → welfare falls below threshold by day
  N; adding enrichment raises welfare). Golden is re-baselined with a reviewed diff.

### M5 — Multiple species & habitat
- **Scope:** 4–6 species with habitat preferences (terrain surface, foliage density via small
  scenery, water), compatibility rules, per-species barrier strength (`WallSceneryFlag2` bit 5
  `isAnimalBarrier` plus strength property), gates (door walls) and keeper in-enclosure tasks
  (cleaning dung entities, vet), large-animal composite sprites, sloped fences.
- **Acceptance:** detector tests for gates. Habitat score tests. Sprite anchor tests for every
  species. Screenshot per species.

### M6 — Guest choice & zoo rating
- **Scope:** `RideAttractionProvider`, a generalised best-attraction choice (guests head to
  enclosures as goals), viewing history via `RideUse`-style per-guest history, favourite animal,
  zoo rating contribution to `CalculateParkRating`, donation boxes.
- **Acceptance:** guests with an enclosure goal reach a view edge (trace). Park rating rises with
  welfare × appeal in the harness.
- **Done 2026-11-17:** `ZooSimChoice.*` (invariants I1-I6 over seeds 1-3, `m6-choice` and `m6-variety`),
  `ZooDonation.*`, `ZooEnclosureChoice*` and the goal tests in `ZooGuestViewing.*` pass; plan
  `docs/plans/2026-11-17-zoo-m6.md`, decisions D-1501..D-1511, screenshots
  `docs/zoo/screenshots/m6-choice*.png`.

### M7 — Research, scenarios, awards
- **Scope:** `Research::EntryType::animal`, zoo objectives (`animalsBy`, `speciesCount`,
  `avgWelfareBy`), zoo awards, 3 starter scenarios built with `ScriptedParkBuilder` and saved as
  `.park`.
- **Acceptance:** each scenario is completable in the harness by a scripted "player" (sequence of
  actions), and objective evaluation tests pass.
- **Done 2026-11-17:** `ZooStarterScenarios.*` (each scenario completed by its player on seeds 1-3, none won by
  waiting, research gating, awards following care, deterministic across a reload), `ZooObjective*`, `ZooAward*`,
  `ZooSimPlayer.*` and the seam suites pass; full-length runs succeed at each deadline. Plan
  `docs/plans/2026-11-17-zoo-m7.md`, decisions D-1702..D-1714, screenshots `docs/zoo/screenshots/m7-*.png`.
  Ride-award exclusion moved to M8 (D-1710).

### M8 — Rides off, legacy off (done, 2026-11-17)
- **Status:** done. Decisions D-1801..D-1814; plan `docs/plans/2026-11-17-zoo-m8.md`; walk screenshots
  `docs/zoo/screenshots/m8-*.png`.
- **Scope:** `ZooFeatureFlags::ridesEnabled=false` hides ride UI, research and objectives;
  `ZOO_LEGACY_IMPORT=OFF` build option; zoo title screen.
- **Acceptance:** no ride construction is reachable in UI (screenshot walk), and rides in old saves
  still simulate (test).

### M9 — Breeding & lifecycle (done, 2026-11-17)
- **Status:** done. Decisions D-1901..D-1913; plan `docs/plans/2026-11-17-zoo-m9.md`; screenshots
  `docs/zoo/screenshots/m9-*.png`. Approved calls: a compressed life pace, deaths from old age only, trading as
  selling, a breeding switch per enclosure. Three-year harness runs (`ZooLifecycleHarness.*`, seeds 1-3) hold
  invariants L1-L6.
- **Scope:** age, sex, maturity, pregnancy, juveniles (scaled sprites), old age/death, trading
  animals.
- **Acceptance:** harness population trajectories within bounds over 3 in-game years, and
  determinism holds.

### M10 — Art pass (done, 2026-11-17)
- **Status:** done. Decisions D-2001..D-2014; plan `docs/plans/2026-11-17-zoo-m10.md`; screenshots
  `docs/zoo/screenshots/m10-*.png` (pen, fences and keeper at zoom 0-2, 4x crops, 8-frame walks). Final models for
  the five species and the keeper, zoom-1/2 sprites, a readability check, recolour masks, a keeper uniform in the
  staff colour, and rope, stone and bamboo fences. Not in M10: final scenery models, extended colours.
- **Scope:** final models for all species, recolour masks, zoom-level sprites, zookeeper uniforms,
  fence variety.
- **Acceptance:** pipeline verification is green for every asset, plus a native-pixel review of
  in-game screenshots.

### M11 — Animal care (done, 2026-11-17)
- **Status:** done. Decisions D-2101..D-2123; plan `docs/plans/2026-11-17-zoo-m11.md`; screenshots
  `docs/zoo/screenshots/m11-*.png` (the vet at zoom 0-2 with 4x crops, the staff list's vet tab, a dry trough, the
  animal window ill, treated, escaped, sedated and led home, and frame sheets across a whole treatment and a whole
  recapture). Illness and injury with a vet who treats them through the gate, finite trough water with keeper
  refills, and recapture of escapees (dart, lead home, release) with a 10-day deadline. The starter scenarios' scripted
  players now hire a vet (D-2114). Not in M11: retuning care values (M12, D-2123).
- **Scope:**
  - Escaped animals can be recaptured: a keeper task tranquilises the animal and walks it back to its pen, which needs a valid, enclosed home pen.
  - A vet staff type and animal health: illness and injury lower welfare, a vet treats them, and untreated illness can kill (the first death cause besides old age).
  - Water is finite: troughs drain and keepers refill them.
- **Acceptance:** harness invariants show the following, all deterministic across seeds and save round-trips.
  - Every escapee is recaptured or removed within a bounded number of days.
  - Sick animals are treated when a vet is present and decline when none is.
  - Pens without upkeep run out of water.

### M12 — Scenario balance (done, 2026-11-18)
- **Status:** done. Decisions D-2201..D-2213; plan `docs/plans/2026-11-17-zoo-m12.md`; screenshots
  `docs/zoo/screenshots/m12-*.png` (each scenario's opening view and the scenario list). Three player strategies
  (`player=0|1|2`), `birthsBy`, illness retuned, breedable 4x6 starter pens, the starters renamed and retuned (Duckweed
  Common, Harebell Heights, Slatefall Quarry) and two advanced scenarios, Fernley Breeding Programme (breeding) and
  Marshlight Sanctuary (care). The balance gate is `ZooScenarioBalanceLong` (`ZOO_LONG_TESTS=1`, D-2210).
- **Scope:**
  - Starter pens can breed (adult pairs of both sexes).
  - Animals can be bought throughout the game, so players can restock.
  - Objectives are retuned so each starter scenario takes real play; placeholder names get proper ones.
  - Add two advanced scenarios that use M9 and M11 (breeding and care).
- **Acceptance:**
  - A do-nothing strategy loses every scenario.
  - A scripted competent strategy wins each scenario between day 300 and the deadline.
  - No scenario still ends with an empty zoo by year 3.

### M13 — UI loose ends (done, 2026-11-18)
- **Status:** done. Decisions D-2301..D-2320; plan `docs/plans/2026-11-18-zoo-m13.md`; screenshots `docs/zoo/screenshots/m13-*.png` and the gate frame sheet; audit in `docs/zoo/audit/`. The park gate is the pen gate door (D-2301). Viewport misses went to M15 (`m15-backlog.json`).
- **Scope:**
  - The park gate animates.
  - The staff window shows zoo task names (feeding, cleaning, recapturing, treating) instead of "Walking".
  - The title menu buttons get icons in open-graphics mode.
  - Any other blank widget found by a UI walk in open-graphics mode is fixed.
- **Acceptance:** a screenshot walk of every zoo window in both graphics modes shows no blank widget and no wrong status text.

### M14 — Art polish (done)
- **Status:** done (2026-11-18). Plan `docs/plans/2026-11-18-zoo-m14.md`; decisions D-2401–D-2419 (closed, with accepted risks). Guards: `tools/zoo-art/test_art_guards.py`, `test_gate_art.py`, `gate_check.py` on the m14 capture (all four camera rotations). Screenshots `screenshots/m14-*.png`.
- **Scope:**
  - Juveniles are distinct per species: the juvenile meerkat and tortoise can't be confused.
  - Bold zebra stripes.
  - A capybara silhouette that reads as a capybara.
  - Stone wall colours fixed.
  - Final models for the zoo scenery deferred from M10.
  - A pen gate swing that reads at 1×. The M13 door poses are indistinguishable from the fence panels (D-2322, `screenshots/m13-gate-zoom.png`).
- **Acceptance:**
  - A staged gate capture (no guests in front) shows the shut, half-open and open poses as clearly different shapes at zoom 0, and a native-pixel review agrees.
  - A pairwise distinctness check across all sprites at zoom 0 (juveniles included) is green.
  - The readability check is green.
  - A native-pixel review of the crops passes.

### M15 — Open base graphics
- **Status:** done (2026-11-18). Decisions D-2501..D-2519; plan `docs/plans/2026-11-18-zoo-m15.md`; gate
  `docs/zoo/audit/m15-final.json` (0 missing, 0 blank; baseline 808 missing); review `docs/zoo/audit/m15-review.md`;
  screenshots `docs/zoo/screenshots/m15-*.png`. Queues are not built: the zoo path tool does not offer them.
- **Scope:** complete, coherent open replacements for every RCT2 base sprite the zoo game uses: terrain and edges, paths and queues, water, UI frames and icons, cursors, and fonts. The style matches the M10 art.
- **Acceptance:**
  - A coverage audit of every g1 index reached by a UI walk and the scenarios finds no missing or blank sprite in open mode.
  - A native-pixel review compares open mode with RCT2 mode, screen by screen.

### M16 — Platform and cleanup (done, 2026-11-18)
- **Status:** done. Decisions D-2601, D-2602. The MSBuild projects pass `tools/zoo/check_msbuild_sync.py` (267 entries
  added). The macOS app is universal (`lipo -archs`: `x86_64 arm64` for the executable and every dylib, 55 MB zip) and
  launches clean on arm64; the x86_64 launch is untested because this host has no Rosetta (BLOCKERS, M16). §3 is
  refreshed; nothing was deleted. BUILD, README and REPORT updated.
- **Scope:**
  - The Windows MSBuild projects include every zoo file.
  - The macOS app is packaged as a universal binary.
  - Removals proposed in §3 stay proposals: the brief forbids deleting large subsystems. Refresh the list instead.
  - Docs pass: BUILD, REPORT and README.
- **Acceptance:**
  - The MSBuild project lists match CMake (scripted check).
  - The packaged app launches clean on both architectures.

### M17 — Playtest fixes (done, 2026-11-18)
- **Status:** done; reviewed, with the review follow-ups in D-2716. Decisions D-2701..D-2716; plan `docs/plans/2026-11-18-zoo-m17.md`.
  Gate: `Zoo*`, `*Zoo*` and `ReplayTests*` green (709), the `*Long.*` balance gate green, check_import and the
  MSBuild sync clean. `kChecksumAtLoad` unchanged; the 500-tick pin, the m1 golden, the starter parks and the title
  sequence re-recorded in step 9. Captures come from `ZOO_UI_SHOWCASE_TOUR=m17` in both graphics modes.
- **Scope:**
  - Animal motion: a gait per behaviour state (amble, walk, run), a walk cycle driven by distance so feet don't
    slide, and calmer wandering with short hops, pauses and grazing.
  - Guests at a pen say "Watching the zebras" (most numerous species, else "the animals"), not "Looking at scenery".
  - Ponds sit in the ground instead of on top of it.
  - The Staff window's entertainer tab draws its costume in RCT2 mode and is hidden in open mode; hiring an
    entertainer with no costume object is refused.
  - The scenery window groups zoo objects into zoo tabs, previews fences in their real colours and frames small
    scenery sensibly.
  - The ride window's tab icon draws one sprite.
- **Acceptance:**
  - Per-frame motion trace invariants (gait speed, foot slide, wander pacing, no teleports) hold for each species.
  - The guest window string for a guest at a pen is tested; upstream parks are unchanged.
  - The M12 balance gate (`*Long.*`) holds; `kChecksumAtLoad` and upstream `ReplayTests` don't move.
  - Native-pixel captures of each fix in both graphics modes where the fix is visual.

### M18 — Zoo rides, guest services and research (done, 2026-11-18)
- **Status:** done; two review rounds and a lane re-review passed (D-2824..D-2828). Spec `docs/zoo/specs/2026-11-18-m18-zoo-rides.md` (approved by Evan, 2026-11-18); plan
  `docs/plans/2026-11-18-zoo-m18.md`. Decisions D-2801..D-2828. Deferred to M19 (D-2828): open stall and ride art, refusing low
  track over a pen and animal placement on a footing tile at build time, and a fixture for the hanging drop on the
  suspended monorail and chairlift.
- **Scope:**
  - Ride set (zoo parks only): an allow-list of ride types. Transport: miniature railway, monorail, suspended
    monorail, chairlift. Family rides: carousel, observation tower, boat hire, one junior coaster. Every other
    coaster and thrill ride stays hidden. Upstream ride parks are unchanged.
  - Guest services: food stalls, drink stalls, toilets, information kiosk, first aid and a souvenir or gift shop
    are researchable and buildable.
  - Research: one budget, with zoo labels on the existing categories (Transport, Family rides, Guest services,
    Habitats & scenery, Animals) and no save-format change. Rollercoaster, thrill and water are folded or hidden;
    the junior coaster and boat hire file under Family rides. Animals get a visible priority checkbox.
  - Ride-through exhibits: elevated track may pass over a pen with clearance above the fence and the animals
    without breaking closure; support footings are obstacles animals path around; ground-level track in a pen stays
    refused. Pen tiles a ride passes over or alongside give it an excitement bonus scaled by attraction value, and
    passengers get the "Watching the zebras" effect.
  - Starter content: one or two scenarios start with a carousel, food and toilets researched; Fernley or Duckweed
    gets a transport ride in its research list.
- **Acceptance:**
  - In a zoo park the new-ride window shows only the allow-listed rides and services under the zoo tab labels, with
    one icon per tab in both graphics modes. Upstream parks are unchanged, and ReplayTests stay green.
  - A scripted monorail-over-zebra-pen fixture checks: the enclosure stays valid, no animal ever stands on a track or
    support tile (per-tick trace), excitement rises against the same track over grass, riders gain happiness over
    the pen, and a capture shows the train passing over the zebras.
  - Scenario balance (`*Long.*`) still holds.
  - Goldens and ZooFormatPin move only with a logged reason.

### M19 — Build rules and hanging rides (done, 2026-11-19)
- **Status:** done; review findings fixed (D-2912) or accepted (D-2913). Spec `docs/zoo/specs/2026-11-18-m19-m22-overnight.md` §M19; plan `docs/plans/2026-11-18-zoo-m19.md`. Decisions D-2901..D-2913. Hanging drops measured: suspended monorail 10, chairlift 3 (D-2906).
- **Scope:**
  - Refuse ground-level track, maze pieces and ride entrances or exits inside a pen at build time, in the game action's Query so the server validates it. Covers track place, track design place and maze actions. Supersedes D-2810.
  - Refuse a trough, food or animal on a footing tile inside a pen; old saves keep what they have and the load logs it.
  - Hanging rides: a hanging drop per ride type in the clearance rule, plus ride-through fixtures for the suspended monorail and chairlift.
  - Upstream parks behave exactly as before.
- **Acceptance:** each refusal has a red-first test and an RCT2-mode capture of the error window; both hanging rides pass the ride-through invariants and are captured over the zebra pen; `kChecksumAtLoad`, the park format, ZooFormatPin, ReplayTests and ZooUpstreamParity do not move.

### M20 — Open art for guest services (built, review pending)
- **Status:** built 2026-11-19; fresh-context review pending. Spec `docs/zoo/specs/2026-11-18-m19-m22-overnight.md` §M20; plan `docs/plans/2026-11-18-zoo-m20.md`. Decisions D-3001..D-3013. Tour `m20` (BUILD.md); concept sheet `art/zoo/concepts/stalls/sheet.svg`.
- **Scope:** original art in the M10 style for the food stall, drink stall, toilets, information kiosk, first aid and gift shop, each with four rotations and its own zoo id. Starter scenarios use them in open mode (D-2808 allows stalls with open art).
- **Acceptance:** art guards for readability and distinctness; sprite audit at 0 misses; a guest buys food and uses the toilets in open mode (scripted fixture); native-pixel review of the new-ride window and placed stalls.

### M21 — New exhibit types (M21a, M21b built)
- **Status:** M21a (simulation and content, placeholder art) built 2026-11-19, fresh-context review pending; decisions D-3101..D-3113, commits `ab7bb6d869..bc03d4d772`. M21b (water exhibit art: otter, Humboldt penguin, glass wall, shade rock; waterline-cut swim frames; the m21b swim tour; swimmers tread water in the deep) built 2026-11-19, decisions D-3117..D-3123, review passed after one P1 fix; shore drink points deferred (D-3122). M21c (aviary art: scarlet macaw and kookaburra with juvenile and fly frames, 112-unit net and net door, perches, flier ground shadow, the m21c fly / walk-through / escape tour; net doors walked through, D-3129) built 2026-11-19, decisions D-3124..D-3130, fresh-context review pending. Shore drink points for non-swimmers are a later milestone (D-3122). Spec §M21; plan `docs/plans/2026-11-18-zoo-m21.md`. Evan asked for it on 2026-11-18; it moves ahead of ride art and encounters.
- **Scope:**
  - Water exhibit: a deep-water pool with a glass viewing wall, land and water zones, habitat scoring for water depth and land-to-water ratio. Species: Asian small-clawed otter and Humboldt penguin.
  - Walk-through aviary: a netted enclosure guests walk inside, doors at each end, perching and flying birds that escape through a net gap. Species: scarlet macaw and kookaburra. Flamingos stay in pond pens.
  - Exhibit kind is a new enclosure kind over the pen detector, decided by the barrier type; each species states which kinds it accepts and a wrong-kind placement is refused with a message.
  - Original Blender art in the M10/M14 pipeline for the four species, glass walls, nets and perches. Research under Animals and Habitats. Marshlight gets otters; Harebell gets an aviary goal.
- **Acceptance:** per species, a fixture for placement in the right kind, welfare responding to needs, refusal in the wrong kind, swim or fly traces with no teleports, and guests viewing it; distinctness and readability guards; staged captures of an otter swimming and a macaw flying; sprite audit clean in both modes; balance gate 7/7.

### M22 — Open art for zoo rides, first set (M22a done; M22b parked; M22c dropped, D-3226)
- **Status:** plan `docs/plans/2026-11-19-zoo-m22.md` approved with every recommended option (D-3201..D-3216). Split into M22a (framework and carousel), M22b (monorail, acceptance) and M22c (miniature railway), each reviewed separately. M22a built and reviewed 2026-11-19. On 2026-11-19 Evan dropped open-art mode as a goal (D-3226): M22b is parked at its commits (monorail object, open track art and the m22b tour exist; the open-mode acceptance review was not run), M22c is dropped, and the starters and ride-through fixture use RCT2 objects again. Spec §M22.
- **Scope:** original art for the carousel (animated), miniature railway and monorail (track, supports, train, station). Draw track art only for the pieces the zoo track designer offers; hide the rest in open mode. These ride types become allowed in open mode once their objects have open art. Chairlift, suspended monorail, observation tower, boat hire and junior coaster art go to M24 unless M22 finishes early.
- **Acceptance:** the monorail-over-zebras fixture and capture work in open mode; audit clean; native-pixel review passes.

### M23 — Paid animal encounters (M23a and M23b built, M23b review pending)
- **Status:** M23a built and reviewed (D-3347); M23b built, review pending: original kiosk art `zoo.wall.encounter_kiosk` with its guards and the Encounters tab icon (D-3348..D-3350), `ZooKioskAnchor` (D-3351), the m23 tour in RCT2 mode (D-3352) and the sort fix for an animal beside a wall (D-3353). Plan `docs/plans/2026-11-19-zoo-m23.md` approved with every recommended option (D-3301..D-3320). Split into M23a (simulation and content, placeholder hatch) and M23b (kiosk art, m23 tour, native review). Work is in RCT2 mode (D-3226). Spec §M23.
- **Scope:** a pen add-on placed like a gate-side kiosk, sold as feeding or meeting encounters for zebra, flamingo and capybara (tortoise optional). Raises guest happiness and pen attraction, costs keeper time, stresses animals a little when overused (welfare cap). Researched under Care & enrichment, with its own income row in finances.
- **Acceptance:** a fixture where guests queue, pay, happiness rises and the finances row fills; overuse lowers welfare inside the cap; balance gate 7/7; kiosk art follows the M20 style.

### M24 — Aquarium house (M24a, M24b and M24c built, review pending)
- **Status:** plan `docs/plans/2026-11-19-zoo-m24.md` approved with every recommended option (D-3401..D-3422). Split into M24a (simulation and content, placeholder art), M24b (Tanks window page and icons) and M24c (exterior art, m24 tour, native review), each reviewed separately. Work is in RCT2 mode only (D-3226): the plan's open-mode items are dropped, the gate is the zoo allow-list plus the rides-off exemption, and the entrance and exit are RCT2's normal station entrance (D-3421). M24a built, review pending: the ride type, tank species, rules, actions, save schema 12, day pass, aquarist, guests, acceptance fixture, research, and Fernley's aquarium goal (D-3423..D-3439). The goal moved from Marshlight by D-3416's fallback (D-3437). M24b built, review pending: eight original tank and species icons through a new `icon` asset kind, the Tanks page on the ride window, tank species kept off the map placement list, and the m24 tour's first legs (D-3441..D-3447). M24c built, review pending: the house's original exterior as a `building` asset cut into per-view tile columns (no single-image fallback), its per-tile paint with an in-engine anchor and sort test, the full m24 tour in RCT2 mode with per-tick traces, and a fix for contradictory happy and unhappy thoughts (D-3448..D-3453). Spec §M24. Evan asked for it on 2026-11-18.
- **Scope:** a walk-in multi-tile building with a drawn exterior and a simulated interior. The player adds reef, jellyfish, shark tunnel and octopus den tanks from its window, each holding species with capacity, water quality and temperature needs. A new aquarist keeper task cleans and feeds; water quality decays and lowers welfare and guest rating. Guests walk through ("Watching the jellyfish"), with optional ticket price or donations. Species: clownfish, moon jelly, blacktip reef shark, giant Pacific octopus. Original exterior art and tank and species icons in the M10 style. One scenario gets an aquarium goal.
- **Acceptance:** a fixture builds an aquarium, adds tanks and species and runs guests through; ratings and income rise, neglected water quality lowers welfare, a wrong tank is refused; balance gate 7/7; sprite audit clean; native-pixel review of exterior and window.

### Habitat info (2026-11-20)
- **Status:** built on `zoo/habitat-info`, review pending (D-3490 to D-3492). Spec `docs/zoo/specs/2026-11-20-habitat-info.md`.
- **Scope:** the pen window gets an Overview and a Habitat tab; the Habitat tab shows, per housed species, what it wants
  of terrain, foliage or shade, water, group size, pen-mates and exhibit kind, against what the pen has, with a green
  tick or red cross. The animal-buying window shows the selected species' targets. RCT2 trees, shrubs and flowers now
  count toward foliage and shade (D-3491); before they counted for nothing.
- **Acceptance:** fixtures for the rows, their agreement with the welfare scoring and the RCT2 cover rule; RCT2-mode
  captures of both windows; balance gate 7/7.

### Animal moves (2026-11-20)
- **Status:** built, review pending (D-3480..D-3485). Spec `docs/zoo/specs/2026-11-20-animal-move.md`.
- **Scope:** a pick-up button in the animal window; the animal follows the cursor and drops on a tile or goes back on Esc or a right-click. One `AnimalMoveAction` (pickUp, place, cancel), the held state a flag on the animal, a drop checked as a purchase is, 8 welfare stress a move, refused during an encounter or care.
- **Acceptance:** fixtures for a move between pens (identity kept, stress up, counted in the new pen), a wrong-kind drop refused, a cancel restoring the animal exactly, a pickup refused in an encounter or care; a per-tick trace with the animal hidden once and jumping only at the drop; a native-pixel capture of the window with the button (`animalmove` tour).

---

### Animal list (2026-11-20)

The rides and stalls list gets an Animals tab in zoo parks (D-3500..D-3502): one row per animal with its name, its
enclosure and one chosen stat (welfare, health, hunger, age, sex or status), sorted worst first. A row opens the
animal's window. The row model and sorting are core and tested (`ZooAnimalList.*`); UI only, no save or replay change.
Spec: `docs/zoo/specs/2026-11-20-animal-list.md`.

## 7. M1 implementation steps (hand to implementers in order)

Common commands (CMake build dir `build/`):
- Build: `cmake --build build --target OpenRCT2Tests openrct2-cli -j` (wrap in `heavy` on Dionysus
  for full builds).
- Zoo tests: `build/OpenRCT2Tests --gtest_filter='Zoo*:*/Zoo*'` (or `ctest --test-dir build -R Zoo`); the `*/Zoo*` pattern takes the parameterised suites (`EverySpecies/ZooAnimal*`, D-3535).
- Each step: write the named test first, watch it fail, implement, and run the zoo filter. The full
  suite runs only at the M1 merge gate.

**Step 1 — Scripted park builder + zoo test fixture**
- Files: `src/openrct2/zoo/harness/ScriptedParkBuilder.{h,cpp}`, `test/tests/zoo/ZooTestFixture.{h,cpp}`,
  CMake source lists (`src/openrct2/CMakeLists.txt` glob check, `test/tests/CMakeLists.txt`),
  `test/tests/testdata/zoo/objects/` (stub base objects only if M0 hasn't landed).
- API: `ScriptedParkBuilder(GameState_t&, IContext&)` with fluent `.map(32,32).flatLand(height)
  .ownAll().parkEntrance(tile, dir).pathLine(a, b).fenceRect(rect, wallObj).entranceFee(money)
  .openPark()`. Every mutation goes through a `GameAction` executed via `GameActions::Execute`.
- Failing test: `ZooScriptedPark.BuildsOpenParkWithPathLoop`: after build, the map is 32×32, path
  tile count equals the expected count, the park is open, and after 2 in-game days `guestsInPark > 0`.
- Verify: `build/OpenRCT2Tests --gtest_filter='ZooScriptedPark.*'`.

**Step 2 — Sim module seam (tick hook + module state + action listener)**
- Files: `src/openrct2/sim/SimModule.{h,cpp}`, `src/openrct2/GameState.{h,cpp}` (call
  `modules.tick(gameState)` after `updateAllMiscEntities()`, plus `ModuleStateStore` member and
  reset in `gameStateInitAll`), `src/openrct2/Context.cpp` (owns `SimModuleRegistry`, registers
  `ZooModule`), `src/openrct2/actions/GameActionRunner.cpp` + `GameAction.h` (`addExecuteListener`),
  `src/openrct2/zoo/ZooModule.{h,cpp}`, `src/openrct2/zoo/ZooState.{h,cpp}` (stub).
- Failing tests: `ZooSimModule.TickCalledOncePerGameTickInRegistrationOrder` (two fake modules
  record call order), `ZooSimModule.StateResetOnNewGame`, `ZooSimModule.ExecuteListenerFiresOnlyOnSuccess`.
- Verify: `--gtest_filter='ZooSimModule.*'`.

**Step 3 — Enclosure detector (pure)**
- Files: `src/openrct2/zoo/enclosure/EnclosureDetector.{h,cpp}`, `IEnclosureMapView.h`,
  `test/tests/zoo/EnclosureDetectorTests.cpp` (fake grid map view, no context).
- Failing tests (one per behaviour): closed 3×3 ring → enclosed, 9 tiles; one missing edge →
  `Reason::leak`; wall stored only on the neighbour's reverse edge still blocks; wall above the
  ground band doesn't block; path tile inside → `Reason::pathInside`; region touching map edge or
  unowned land → not enclosed; `maxTiles` exceeded → `Reason::tooLarge`; L-shaped region; two
  regions sharing one fence line are distinct; `viewEdges` lists exactly the outside path tiles
  facing the fence, in deterministic order.
- Verify: `--gtest_filter='ZooEnclosureDetector.*'` (target < 50 ms total).

**Step 4 — Real map adapter + enclosure registry + recompute**
- Files: `zoo/enclosure/EnclosureMapView.{h,cpp}` (TileElement adapter: barrier predicate = non-door
  `WallElement`), `zoo/enclosure/EnclosureRegistry.{h,cpp}`, `zoo/ZooIdentifiers.h`,
  `zoo/ZooModule.cpp` (listener marks dirty; recompute on tick and post-load).
- Failing tests: `ZooEnclosureRegistry.CreateForRegionAssignsSequentialIds`,
  `.RemovingFenceDissolvesEnclosure` (built with step 1 builder, `WallRemoveAction`),
  `.SplitKeepsIdOnLargest`, `.MergeKeepsLowestId`, `.AdapterMatchesFakeForSameLayout` (same layout
  through fake and real map → same `RegionResult`).
- Verify: `--gtest_filter='ZooEnclosure*'`.

**Step 5 — Art pipeline + placeholder assets**
- Files: `tools/zoo-art/{render_sprites.py,verify_sprites.py,package_parkobj.py,make_all.sh,README.md}`,
  `art/zoo/{capybara,zookeeper,fence_wood}.blend`, `art/zoo/*.sprite.json`, `art/zoo/*.object.json`,
  outputs committed to `data/zoo/objects/{zoo.animal.capybara,zoo.peep_animations.zookeeper,zoo.wall.fence_wood}/`.
  The fence object sets `"isTransparent": true`.
- Failing test: calibration cube (§5.1) via `verify_sprites.py --calibrate` (exit 1 before the camera
  is right), then per-asset verification.
- Verify: `tools/zoo-art/make_all.sh && python3 -I tools/zoo-art/verify_sprites.py build/zoo-art/*/manifest.json`.
  Then `grep -r '"\$' data/zoo/objects` must find nothing.

**Step 6 — `AnimalObject` (`ObjectType::animal`)**
- Files: `src/openrct2/zoo/object/AnimalObject.{h,cpp}`, `object/ObjectTypes.{h,cpp}` (append
  `animal`, bump transient count, name string `"animal"`), `object/ObjectFactory.cpp`,
  `object/ObjectLimits.h` (`kMaxAnimalObjects = 255`), and the ObjectManager per-type table (check
  for per-type arrays as noted unverified in ARCHITECTURE §6).
- JSON properties: `appeal` (0–100), `price`, `walkSpeed`, `foodDecayPer128Ticks`, `mealSize`,
  `hungryThreshold`, `footprint`, `animations: { walk|idle|eat: { "offset": n, "frameOffsets": [...] } }`.
- Failing tests: `ZooAnimalObject.ParsesCommittedCapybara`, `.RejectsMissingRequiredAnimation`,
  `.ImageCountMatchesFramesTimesFourViews`.
- Verify: `--gtest_filter='ZooAnimalObject.*'`.

**Step 7 — Animal entity type + roaming**
- Files: `zoo/entity/Animal.{h,cpp}`, `zoo/paint/Paint.Animal.{h,cpp}`; core switch sites:
  `entity/EntityBase.{h,cpp}`, `entity/EntityRegistry.cpp` (not misc), `entity/EntityTweener.cpp`,
  `paint/Paint.Entity.cpp`, `GameStateSnapshots.cpp`, `scripting/bindings/entity/ScEntity.cpp`
  (`"animal"`), `world/Map.cpp` (resize shift), `scenario/Scenario.cpp` (reset),
  `openrct2-ui/interface/ViewportInteraction.cpp` (ignore for now; picking comes in M2).
  `ZooModule::tick` iterates `EntityList<Animal>`.
- Failing tests: `ZooAnimal.StaysInsideEnclosureFor20Days` (per-tick trace: tile ∈ enclosure every
  tick), `.NoTeleport` (per-tick displacement ≤ `walkSpeed` + 1, visibility continuous),
  `.NotCountedAsMisc` (`getMiscEntityCount()` unchanged after spawning 10),
  `static_assert(sizeof(Animal) <= 512)`.
- Verify: `--gtest_filter='ZooAnimal.*'`.

**Step 8 — `AnimalPlaceAction` / `AnimalRemoveAction`**
- Files: `zoo/actions/Animal{Place,Remove}Action.{h,cpp}`, `actions/GameCommand.h` (append),
  `actions/GameActionRegistry.cpp`, strings (`STR_ZOO_AREA_NOT_ENCLOSED`, …) in `data/language/en-GB.txt`.
- Query: in park, region enclosed (detector), species loaded, entity headroom (`getNumFreeEntities()
  >= 400`, matching staff hire), `kMaxAnimalsInPark = 1000`, affordability. Execute: create or attach
  an enclosure, spawn at the tile centre at surface z, charge the species price (existing
  `ExpenditureType::landscaping` until M4 adds `animalPurchase`).
- Failing tests: `ZooAnimalPlace.SucceedsInsideClosedFence`, `.FailsInOpenFence`, `.FailsOnPath`,
  `.ChargesPrice`, `.RemoveDissolvesEmptyEnclosure`.
- Verify: `--gtest_filter='ZooAnimalPlace.*'`.

**Step 9 — Food need + eating**
- Files: `zoo/entity/Animal.cpp` (staggered 128-tick needs update, `goingToFood`/`eating`),
  `zoo/enclosure/EnclosureRegistry.cpp` (`foodStock`, feed point = first `viewEdge` closest to the
  region centroid, ties by order).
- Failing tests: `ZooAnimalFood.FullnessDecaysAtSpeciesRate` (exact after K updates),
  `.StarvesWithoutFood`, `.EatsWhenStockAvailable` (fullness up, stock down),
  `.WalksToFeedTileWithoutTeleport` (trace).
- Verify: `--gtest_filter='ZooAnimalFood.*'`.

**Step 10 — Zookeeper staff type + feeding**
- Files: `entity/Staff.{h,cpp}` (append `zookeeper`, switch cases delegating to
  `zoo/staff/ZookeeperBehaviour`), `entity/Peep.h` (append `PeepState::feedingAnimals`),
  `peep/PeepAnimations.{h,cpp}` (`AnimationPeepType::zookeeper`, `availableZookeeperAnimations`),
  `actions/peep/StaffHireNewAction.cpp`, `management/Finance.cpp` (`GetStaffWage`),
  `entity/PatrolArea.cpp`, `management/Award.cpp` (ignore zookeeper), `scripting/bindings/entity/ScStaff.cpp`
  (`"zookeeper"`), `zoo/staff/ZookeeperBehaviour.{h,cpp}`.
- Failing tests: `ZooKeeper.HireSucceeds`, `.WalksToFeedPointWhenStockLow`, `.FeedingRaisesStock`,
  `.NeverLeavesFootpath` (trace: every tick has a path element at the keeper's tile),
  `.NoKeeperNoFeeding`.
- Verify: `--gtest_filter='ZooKeeper.*'`.

**Step 11 — Guest viewing via Attraction seam**
- Files: `src/openrct2/sim/Attraction.{h,cpp}`, `src/openrct2/peep/GuestViewing.{h,cpp}`,
  `entity/Guest.cpp` (two hook lines; `kSeatFlagAttraction`), `zoo/guest/EnclosureAttractionProvider.{h,cpp}`
  (registered by `ZooModule`; line-of-sight = no wall on edge or wall `isTransparent`).
- Failing tests: `ZooGuestViewing.GuestAdjacentToEnclosureEntersWatching` (scripted guest placed on
  view-edge tile, forced chance = 1), `.FinishingRaisesHappinessTargetBySatisfaction` (exact value
  from formula), `.NoAnimalsNoViewing`, `.OpaqueFenceBlocksViewing`,
  `.LowWelfareGivesNonPositiveSatisfaction`, `.EnclosureRemovedMidViewGivesNoEffect`,
  `.NoSceneryThoughtInserted`.
- Verify: `--gtest_filter='ZooGuestViewing.*'`.

**Step 12 — Park-file zoo chunk + version bump**
- Files: `park/ParkFile.{h,cpp}` (`kParkFileCurrentVersion = 64`, `kParkFileMinVersion = 64`,
  `ReadWriteEntity(…, Animal&)`, `Animal` in both entity type lists, module chunk iteration),
  `zoo/park/ZooParkChunk.{h,cpp}` (chunk 0x40: `zooSchemaVersion = 1`, enclosures with id, tiles,
  feed point, stock and stats, plus next id), `docs/save-format.md` (document chunk 0x40).
- Failing tests: `ZooParkFile.RoundTripPreservesAnimalsAndEnclosures` (save to memory stream, reload,
  compare every field and id), `.V63FileLoadsWithEmptyZoo` (use an existing test park if one is
  committed, otherwise a v63 file written by the pre-change builder fixture), `.FutureZooSchemaFailsCleanly`,
  `.SimulationContinuesIdenticallyAfterReload` (run 5 days, save, reload, run 5 more days, then compare
  JSON stats to a straight 10-day run: exact).
- Verify: `--gtest_filter='ZooParkFile.*'`.

**Step 13 — `zoo-sim` harness, CLI and golden**
- Files: `zoo/harness/ZooSim.{h,cpp}`, `zoo/harness/ZooSimStats.{h,cpp}`, `zoo/harness/Scenarios.cpp`
  (`m1-capybara`: 32×32, path loop, 5×5 enclosure, 3 capybaras, 1 keeper, entrance fee £10;
  `m1-control`: same without animals), `command_line/ZooSimCommands.cpp`, `command_line/CommandLine.hpp`,
  `command_line/RootCommands.cpp`, `test/tests/zoo/ZooSimTests.cpp`,
  `test/tests/testdata/zoo/golden/m1-capybara-30d-seed1.json`.
- Failing tests: §4.4 items 1–3 (`ZooSim.Deterministic`, `.AnimalsRaiseHappinessVsControl`,
  `.KeeperPreventsStarvation`, `.NoKeeperStarves`, `.MatchesGoldenWithinTolerance`).
- Verify: `build/openrct2-cli zoo-sim scripted:m1-capybara --days 30 --seed 1 --out "$SCRATCH/stats.json" && build/OpenRCT2Tests --gtest_filter='ZooSim.*'`.

**Step 14 — Screenshot + M1 sign-off**
- **Done 2026-11-17:** all items pass; results, 90-day food-loop numbers and screenshots in
  `docs/zoo/M1-SIGNOFF.md`.
- `build/openrct2-cli zoo-sim scripted:m1-capybara --days 10 --seed 1 --save-park "$SCRATCH/m1.park"`,
  then `build/openrct2-cli screenshot "$SCRATCH/m1.park" "$SCRATCH/m1.png" 800 600 <cx> <cy> 0 0`
  for zoom 0, with all 4 rotations, inspected at native pixels. Check: animals inside the fence,
  feet on terrain, keeper on path at the feed edge, guests at view edges, no z-fighting with fences.
  Repeat at days 10 and 11 to confirm movement.
- Depends on M0 for terrain/peep base graphics. If M0 hasn't landed, take the capture on a machine
  with RCT2 data and record that in the PR.
- Gate: full upstream test suite + all `Zoo*` tests (load-aware, `heavy`), then a fresh-context code
  review before merge.

---

## 8. Open questions for the owner (each with the answer this plan assumes)

1. **M1 species?** → Capybara: small, one tile, easy low-poly placeholder.
2. **Are enclosures auto-detected or player-designated?** → Implicit: one is created when the first
   animal is placed into a closed region (D-102). Explicit "designate habitat" can come with the M2 UI.
3. **Do guests pay per enclosure?** → No. Revenue is admission + shops, with donation boxes in M6
   (D-118).
4. **Does any wall count as an animal barrier?** → In M1, yes (any non-door wall). From M5,
   per-species barrier strength on zoo fence objects.
5. **Do keepers enter enclosures in M1?** → No, they feed over the fence. Gates come in M5 (D-111).
6. **Upstream save compatibility?** → Break it deliberately: `kParkFileMinVersion = 64`, so upstream
   builds refuse zoo saves instead of silently dropping animals. The fork owns its version line from
   here (D-112).
7. **Multiplayer?** → Keep the sim deterministic and route everything through actions. Don't
   feature-test multiplayer until M8.
8. **Where do base objects (terrain, paths, park entrance, guest sprites) come from without RCT2
   data?** → From the parallel no-RCT2 task. Stubs in test data are the fallback for headless tests.
   Screenshots need real base art, so the owner's machine with RCT2 data is the fallback there.
9. **Art direction?** → Low-poly, flat/toon-shaded 3D renders quantised to the game palette, close
   to the existing pixel look. Concepts come from Codex.
10. **Rides: remove or hide?** → Hide behind a feature flag in M8. Keep shops and stalls (D-119).
11. **Animal count cap?** → `kMaxAnimalsInPark = 1000` (performance budget; revisit after profiling).
12. **Should park rating reward the zoo before M6?** → No. M1 acceptance uses happiness, not rating.
    The harness reports rating for trend only.
13. **Order of M2 (UI) vs M3 (core seams)?** → UI first, so the slice is playable by hand early. The
    seams follow before species and staff types multiply switch sites (D-121).
