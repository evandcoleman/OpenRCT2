# Zoo Fork — Codebase Architecture Map

Audience: engineers planning the zoo-tycoon conversion (animals as a new entity type, enclosures
that guests "view" like rides, zookeepers as a new staff type) and, longer term, a reusable
park-sim core. This is a map of the OpenRCT2 `develop` snapshot this fork branched from. All paths
are relative to the repo root; `src/openrct2` is the engine library (`libopenrct2`), `src/openrct2-ui`
the windowed UI, `test/tests` the gtest suite.

Method note: facts below were read from source. Statements about *how something could be done*
are recommendations, not existing behaviour. Anything marked **(unverified)** was not traced end
to end.

Legend for each "Zoo relevance": **Reuse** (as-is), **Extend** (add cases/data), **Replace**
(zoo-specific substitute needed).

---

## 0. Orientation

| Layer | Location | Notes |
|---|---|---|
| Sim core | `src/openrct2/{entity,peep,ride,world,management,scenario,park}` | Deterministic, tick-based (40 Hz game tick). Uses a global `GameState_t` via `getGameState()` — many "TODO: don't use global game state" comments. |
| Actions | `src/openrct2/actions/**` | Every player-driven state change. Network + replay depend on it. |
| Objects | `src/openrct2/object/**` | JSON/.parkobj/legacy `.DAT` asset loading. |
| Paint | `src/openrct2/paint/**` | Isometric paint-session system. |
| Scripting | `src/openrct2/scripting/**` | QuickJS plugin API (`ENABLE_SCRIPTING`). |
| UI | `src/openrct2-ui/**` | Windows, tools. Hiring etc. lives in `openrct2-ui/windows/`. |
| CLI | `src/openrct2/command_line/**` | `--headless`, `simulate`, `convert`, screenshots. |

Main loop per tick: `GameState::tick` (`src/openrct2/GameState.cpp`, ~l.295–345) runs, in order:
`DateUpdate`, `ScenarioUpdate`, `Weather::update`, `MapUpdateTiles`, `MapUpdatePathWideFlags`,
`PeepUpdateAll` (guests then staff), `VehicleUpdateAll`, `entities.updateAllMiscEntities()`,
`Ride::updateAll`, `Park::Update`, `ResearchUpdate`, `RideRating::UpdateAll`, `MapAnimations`.
A zoo "animal update" would slot in next to `updateAllMiscEntities()` / `PeepUpdateAll()`.

---

## 1. Entity system

**Files:** `src/openrct2/entity/EntityBase.{h,cpp}`, `EntityRegistry.{h,cpp}`, `EntityList.h`,
`EntityTweener.{h,cpp}`, concrete types `Guest/Staff/Peep/Litter/Balloon/Duck/Particle/MoneyEffect/JumpingFountain`.

**Model**
- `enum class EntityType : uint8_t` (`EntityBase.h`): `vehicle, guest, staff, litter, steamParticle,
  moneyEffect, crashedVehicleParticle, explosionCloud, crashSplash, explosionFlare, jumpingFountain,
  balloon, duck, count`. `count` sizes `_entityLists`.
- `struct EntityBase` = `{type, id (EntityId), x,y,z, spriteData (width/heightMin/heightMax/spriteRect),
  orientation (uint8), spatialIndex}` plus `moveTo`, `moveToAndUpdateSpatialIndex`, `invalidate`,
  `is<T>()/as<T>()` (template specialised per type, e.g. `Guest::is` in `Guest.cpp`), virtual-less
  `serialise`/`paint` dispatchers.
- `EntityRegistry` (`EntityRegistry.h`) owns `Entity_t entities[kMaxEntities]` where
  `kMaxEntities = 65535` and `union Entity_t { uint8_t pad00[0x200]; EntityBase base; }` —
  **every entity struct must fit in 512 bytes** and be trivially placed in that union (no
  non-trivial members; note `Staff::patrolInfo` is a raw pointer, names are `char*`-style).
- Per-type intrusive id lists: `std::array<std::list<EntityId>, EntityType::count> _entityLists`;
  free-id list `_freeIdList`; spatial index `_entitySpatialIndex` (one `vector<EntityId>` per
  map tile, `kSpatialIndexSize`).
- API: `createEntity<T>()` (uses `T::kEntityType`), `createEntityAt<T>(id)` (imports),
  `tryGetEntity<T>(id)`, `getEntityList(type)`, `getEntityTileList(pos)`, `entityRemove`,
  `resetAllEntities`, `updateAllMiscEntities`, `getNumFreeEntities`. Iteration: `EntityList<T>`
  and `EntityTileIterator<T>` in `EntityList.h`.
- `kMaxMiscEntities = 6400` caps "misc" (non-peep, non-vehicle) entities; the check lives in
  `EntityRegistry.cpp` (~l.60–78, the `case EntityType::duck: return true` switch) and in
  `getMiscEntityCount` (~l.261: list of misc types).

**Adding a new entity type — touch list** (verified by grepping every file that mentions `Duck`,
the simplest entity: `entity/Duck.{h,cpp}`):
1. `entity/EntityBase.h`: add enum value *before* `count`. **Park-file note:** the enum value is
   serialised by position in some paths (network/snapshots) — append, never reorder.
2. New `entity/Animal.{h,cpp}`: `struct Animal : EntityBase { static constexpr auto kEntityType = ...; update(); serialise(DataSerialiser&); paint() }`; add `template<> bool EntityBase::is<Animal>()`.
3. `entity/EntityBase.cpp`: `invalidate()` switch (per-type max zoom) and the `paint`/`serialise` dispatch.
4. `entity/EntityRegistry.cpp`: misc-vs-not classification switch; `updateAllMiscEntities()`
   (`miscUpdateAllTypes<..., Duck>()`, ~l.350) — or give animals their own update call from
   `GameState::tick` (recommended: animals are not "misc" and should not share the 6400 cap).
5. `park/ParkFile.cpp`: add `ReadWriteEntity(OrcaStream&, ChunkStream&, Animal&)` (Duck's at ~l.2746
   is 4 `cs.readWrite` calls + `ReadWriteEntityCommon`), and add the type to the
   `ReadEntitiesOfTypes<...>` and `WriteEntitiesOfTypes<...>` lists in `ReadWriteEntitiesChunk`
   (~l.2830–2843).
6. `GameStateSnapshots.cpp`: `EntitiesSizeCheck<...>` list (~l.103), serialise switch (~l.150),
   compare function + switch (~l.509, ~l.618), name switch (~l.717). Needed for network desync
   diagnostics; skipping it breaks `gameStateCompare` tooling only.
7. `paint/Paint.Entity.cpp` switch (~l.134–174) + new `paint/entity/Paint.Animal.{h,cpp}`.
8. Scripting: `scripting/bindings/entity/ScEntity.cpp` type-name switch (~l.50) and factory
   switch (~l.173); optionally a new `ScAnimal.{hpp,cpp}` and registration in
   `scripting/ScriptEngine.cpp::RegisterClasses` (~l.557).
9. Misc: `world/Map.cpp` (~l.2240, entity shifting on map resize), `scenario/Scenario.cpp`
   (reset/removeAll on scenario init, ~l.124), RCT1/RCT2 importers only if importing legacy
   saves (skip for zoo), `libopenrct2.vcxproj` + CMake source lists, `openrct2-ui/interface/ViewportInteraction.cpp`
   (click/hover picking).

**Tick dispatch:** peeps are iterated by `PeepUpdateAll` (`entity/Peep.cpp` ~l.190), which also
staggers `tick128UpdateGuest/Staff(index)` so slow-changing logic runs every 128 ticks per peep.
Misc entities by `updateAllMiscEntities` (`miscUpdateAllTypes<T...>`). Order is deterministic
(list order) — required for network/replay.

**Serialisation, three formats (all must be updated for a new type):**
- Park file (`.park`): `ParkFile.cpp` `ParkFileChunkType::entities` (0x31) — see §10.
- Network/snapshot: `DataSerialiser` `serialise()` per type; `EntityRegistry::networkSerialseEntityType<T>`.
- Legacy S4/S6 import: `rct2/S6Importer.cpp`, `rct1/S4Importer.cpp` (irrelevant for zoo).

**Zoo relevance:** *Extend.* Animals as a new `EntityType` is the intended pattern and well
trodden (Duck is a 60-line template). Constraint to plan around: 512-byte POD, 65 535 shared
entity ids (guests + staff + vehicles + litter + particles + animals compete; `StaffHireNewAction`
rejects when `getNumFreeEntities() < 400`). For a park-sim core, `EntityType` as a closed enum +
six switch statements is the main friction; see §14.

---

## 2. Peeps / guests

**Files:** `entity/Peep.{h,cpp}` (base), `entity/Guest.{h,cpp}` (~7000 lines, the monolith),
`peep/GuestPathfinding.{h,cpp}`, `peep/PeepThoughts.{h,cpp}`, `peep/PeepAnimations.{h,cpp}`,
`peep/RideUseSystem.{h,cpp}`, `object/PeepAnimationsObject.{h,cpp}`, `object/PeepNamesObject.*`.

**State machine.** `enum class PeepState` (`Peep.h` ~l.46): `falling, one, queuingFront, onRide,
leavingRide, walking, queuing, enteringRide, sitting, picked, patrolling, mowing, sweeping,
enteringPark, leavingPark, answering, fixing, buying, watching, emptyingBin, usingBin, watering,
headingToInspection, inspecting`. Guests and staff share it (staff use patrolling…inspecting).
`Guest::update()` (`Guest.cpp` ~l.5205) is a `switch (state)` calling `updateWalking`,
`updateQueuing`, `updateRide` (sub-states via `PeepRideSubState`), `updateSitting`,
`updateBuying`, `updateWatching`, `updateUsingBin`, `updateEnteringPark`, `updateLeavingPark`, etc.
`PeepState::watching` + `Guest::updateWatching()` already exists for guests that stop to look at a
ride from a path (see "viewing" below).

**Needs / happiness / thoughts.** `Guest` fields: `happiness`, `happinessTarget` (0–255,
`kPeepMaxHappiness`), `nausea/nauseaTarget`, `hunger`, `thirst`, `toilet`, `energy`,
`intensity` (`IntensityRange` min/max preferred), `cashInPocket`, `cashSpent`, `guestNumRides`,
`favouriteRide`, `guestHeadingToRideId`, `timeInQueue`, items bitset (`ShopItem`), `thoughts[]`
(`PeepThought{type, rideId, ...}`, `PeepThoughtType` ~l.40 of `Guest.h`). Every-128-ticks
`tick128UpdateGuest` updates motives (`updateMotivesIdle`, `updateConsumptionMotives`,
`GuestUpdateHunger`); `happiness` eases toward `happinessTarget` by ±4/update (`Guest.cpp` ~l.790).
Thoughts are added with `insertNewThought(PeepThoughtType, RideId)`; text via
`peep/PeepThoughts.cpp`. Park-level surroundings: `GuestAssessSurroundings`.

**Pathfinding.** Guests path on **footpaths** (and queues), not free terrain.
`peep/GuestPathfinding.cpp`: `CalculateNextDestination(Guest&)` → `GuestSurfacePathFinding` (off
path) or the junction-based BFS `PathFindingState`/`pathfind history` (~l.715+). Goal is a
`TileCoordsXYZ`/`pathfindGoal`; `guestHeadingToRideId` makes the pathfinder target that ride's
entrance. Edge permissions come from `PathElement::getEdges()`; walls block path edges
(`WallInTheWay`). `GuestPathFindParkEntranceEntering/Leaving`, `GuestPathFindPeepSpawn` are the
special goals. Tests: `test/tests/Pathfinding.cpp`.

**How guests choose and ride rides**
- `GuestPickRideToGoOn` → `GuestFindBestRideToGoOn` (`Guest.cpp` ~l.1761, ~l.1846): candidate set
  from `GuestFindRidesToGoOn` (ride must not already be ridden — `Guest::hasRidden` via
  `RideUse::GetHistory()`), not `queueFull`, `shouldGoOnRide(..., thinking=true)` and
  `RideHasRatings`; **picks max `ride.ratings.excitement`**. Sets `guestHeadingToRideId`,
  `guestIsLostCountdown = 200`, `resetPathfindGoal()`.
- `Guest::shouldGoOnRide(Ride&, StationIndex, atQueue, thinking)` (~l.1883): the gating function
  (ride open and not broken, price vs `cashInPocket` and value, intensity/nausea vs preferences,
  queue length, weather, `peepFlags::leavingPark`). Also used for shops via `GuestShouldGoToShop`.
- Arrival: walking onto an entrance tile → `Guest::goToRideEntrance` (~l.2453) → state
  `queuing` → `queuingFront` → `enteringRide`/`PeepRideSubState` ladder (`atEntrance, inEntrance,
  freeVehicleCheck, leaveEntrance, approachVehicle, enterVehicle, onRide, leaveVehicle,
  approachExit, inExit, inQueue, atQueueFront, ... approachSpiralSlide, interactShop, leaveShop`).
  Pays at `updateRideFreeVehicleEnterRide` (~l.3815, `spendMoney(paidOnRides, ridePrice,
  ExpenditureType::parkRideTickets)`).

**How a ride visit changes stats** (this is the template for "viewing an enclosure"):
- `Guest::onEnterRide(Ride&)` (~l.1675): `satisfaction = GuestCalculateRideSatisfaction(...)`
  (range ≈ −140…+105 = `GuestCalculateRideValueSatisfaction` + `...IntensityNauseaSatisfaction` −
  queue-time penalties); maps to a 0–3 `ride.updateSatisfaction()`; bumps `guestNumRides`,
  `setHasRidden`, `GuestUpdateFavouriteRide`, **`happinessTarget += satisfaction`** (clamped),
  `GuestUpdateRideNauseaGrowth`.
- `Guest::onExitRide(Ride&)` (~l.1705): `happiness = happinessTarget`, `nausea = nauseaTarget`,
  maybe "ride again" (`GuestShouldGoOnRideAgain`), adjusts preferred intensity, `wasGreat` thought
  + laugh, `ride.totalCustomers++`.
- Shops/facilities (no vehicle): `updateRideShopApproach/Interact/Leave` (~l.5050) — guest walks to
  the shop tile, waits, then `happinessTarget += 30` for toilets / first aid etc. A fixed-duration
  interact state is the simplest "visit" model.

**"Viewing" already exists in a weak form:** `GuestFindRideToLookAt` + `Loc690FD0` (decl. ~l.461–463)
detect a ride visible from a path tile edge, and `PeepState::watching` + `updateWatching` plays the
watch animation and nudges happiness. This is the best existing hook for "guest lingers at a
fence and looks at animals".

**Zoo relevance:** *Extend.* Keep `Guest`, motives, thoughts, pathfinding, queue/path network
as-is. Add (a) an `enclosure` analogue of `GuestFindBestRideToGoOn` (rank by animal "excitement"),
(b) `PeepThoughtType` entries, (c) new visit sub-states or reuse `watching`. `Guest.cpp` is huge —
prefer new free functions in a new `peep/` file over adding to it. Ride-specific coupling:
`guestHeadingToRideId`/`RideId` is baked into goal-seeking; an `EnclosureId` goal needs either a
generalised "attraction id" or a parallel field. `RideUse::GetHistory()` is a global singleton
(`peep/RideUseSystem.cpp`) — extend for enclosure history.

---

## 3. Staff

**Files:** `entity/Staff.{h,cpp}`, `entity/PatrolArea.{h,cpp}`, `actions/peep/Staff*Action.*`,
`openrct2-ui/windows/{Staff.cpp,StaffList.cpp,StaffFirePrompt.cpp}`, `management/Finance.cpp`
(wages), `peep/PeepAnimations.cpp`, `object/PeepAnimationsObject.*`.

- `enum class StaffType : uint8_t { handyman, mechanic, security, entertainer, count }` (`Staff.h`).
  `struct Staff : Peep { PatrolArea* patrolInfo; StaffType assignedStaffType; staffOrders;
  hireDate; unions of per-type statistics; update(); tick128UpdateStaff(); isPatrolAreaSet(coords);
  doPathFinding(); ... }`. Per-type update logic is `switch (assignedStaffType)` (~`Staff.cpp`
  l.960–1020: `doHandymanPathFinding`, `doMechanicPathFinding`, `doSecurityPathFinding`,
  `doEntertainerPathFinding`) plus state handlers (`updateMowing`, `updateSweeping`,
  `updateEmptyingBin`, `updateWatering`, `updateAnswering`, `updateFixing`, `updatePatrolling`).
- **Patrol areas:** `PatrolArea` is a per-staff tile bitmap (`get/set(TileCoordsXY)`, `unify`);
  consolidated per-type maps via `UpdateConsolidatedPatrolAreas`/`IsPatrolAreaSetForStaffType`;
  editing action `StaffSetPatrolAreaAction`; staff only walk where `isLocationInPatrol` (default
  = whole park if empty). A keeper's "enclosure area" could reuse this directly.
- **Hiring:** `GameActions::StaffHireNewAction` (`actions/peep/StaffHireNewAction.{h,cpp}`):
  validates `StaffType` and entity-slot headroom, `createEntity<Staff>()`, assigns lowest unused
  `peepId` per type, animation object via `findPeepAnimationsIndexForType(AnimationPeepType)`
  (so each staff type needs a `peepAnimations` object — entertainer costumes are separate objects),
  colour from `StaffGetColour`, energy/speed cheats, either auto-positions at a staff spawn or
  enters `PeepState::picked` for the UI to place. Wages: `GetStaffWage(type)` charged every ~4
  ticks-of-month in `management/Finance.cpp` (~l.106–120, `ExpenditureType::wages`).
  UI: `openrct2-ui/windows/StaffList.cpp` (~l.546 builds the action), `Staff.cpp` (detail window,
  orders checkboxes, patrol tool). Fire: `StaffFireAction`.
- **Adding a staff type:** 14 files reference `StaffType::` (grep): `Staff.h/.cpp`,
  `PatrolArea.cpp`, `Guest.cpp` (guest reactions, e.g. security), `Paint.Entity.cpp`,
  `PeepAnimations.cpp` (`AnimationPeepType` mapping = `StaffType + 1`), `StaffHireNewAction.*`,
  `StaffSetOrdersAction.cpp`, `StaffSetColourAction.cpp`, `Award.cpp` (park awards),
  `ScStaff.cpp`/`ScMap.cpp` (scripting enums), `openrct2-ui/windows/{Staff,StaffList}.cpp`. Also
  the `staffOrders` bit-flags and the strings/language files, the park-file entity read/write
  (`ReadWriteEntity(Staff&)` writes type + orders), and `Staff` stat unions (4 slots only).

**Zoo relevance:** *Extend.* Add `StaffType::zookeeper` (and likely `vet`) as new enum values
**before `count`** and implement `doZookeeperPathFinding` + keeper states (feeding, cleaning,
treating) modelled on handyman/mechanic. The mechanic's "ride needs service → go to ride
entrance/exit" (`PeepState::answering/fixing`, `mechanicTimeSinceCall`) is the template for
"animal hungry → keeper goes to enclosure gate". The `switch (assignedStaffType)` pattern is the
friction for a core library; see §14.

---

## 4. Rides / attractions

**Files:** `ride/Ride.{h,cpp}`, `ride/RideData.{h,cpp}` (`RideTypeDescriptor`),
`ride/rtd/{coaster,gentle,shops,thrill,transport,water}/*.h` (one descriptor header per ride type),
`ride/RideEntry.h`, `ride/RideRatings.{h,cpp}`, `ride/Station.*`, `ride/RideManager.{hpp,cpp}`,
`object/RideObject.*`, `world/tile_element/EntranceElement.*`, `world/Entrance.*`,
`actions/ride/*`.

- `struct Ride` (`Ride.h` ~l.290): `id (RideId)`, `type`, `subtype` (object entry index), `status`
  (`RideStatus`), `mode`, `flags` (`RideFlag`: `brokenDown`, `queueFull`, …), stations
  (`numStations`, `Station.h`), vehicles `vehicles[]`, `ratings` (`RideRating::Tuple
  {excitement, intensity, nausea}`, 3×`RideRating_t`), `satisfaction`, `popularity`, `totalCustomers`,
  `price[]`, income/profit/upkeep, `value`, `totalProfit`, queue-line counters. Container:
  `RideManager` (`ride/RideManager.hpp`), iterated `for (auto& ride : RideManager(gameState))`;
  cap `Limits::kMaxRidesInPark = 1000`.
- `RideTypeDescriptor` (`RideData.h` ~l.495): `Category`, track paint fns, `flags` (`RtdFlag`: e.g.
  `hasSinglePieceStation` "set by flat rides, tower rides and shops", `isShopOrFacility`,
  `isFlatRide`, `isTransportRide`...), `RatingsData` (`RideRatingsDescriptor{Type, BaseRatings,
  Unreliability, Modifiers[32]}`), `OperatingSettings`, `UpkeepCosts`, `BuildCosts`,
  `DefaultPrices[]`, `Classification` (`ride`/shop…), `specialType` (`RtdSpecialType`: `maze,
  miniGolf, spiralSlide, toilet, cashMachine, firstAid, enterprise, motionSimulator, spaceRings,
  boatHire`), and **function-pointer hooks**: `RideUpdate`, `UpdateLeaveEntrance`,
  `GetGuestWaypointLocation`, `UpdateRideApproachVehicleWaypoints`, `MusicUpdateFunction`,
  `SpecialElementRatingAdjustment`. A new "ride type" is one header in `ride/rtd/**` plus
  registration in `RideData.cpp`'s `kRideTypeDescriptors` and the `ride_type_t` enum
  (`RideTypes.h`).
- **Entrance/exit/queue:** `EntranceElement` (`world/tile_element/EntranceElement.h`, fields
  `entranceType`, `getRideIndex()`, station index) placed by `RideEntranceExitPlaceAction`;
  queue is a `PathElement` flagged `isQueue` with `rideIndex` (queue tiles belong to a ride).
  Guests path to the entrance via `guestHeadingToRideId`.
- **Ratings:** `RideRating::UpdateAll` / `UpdateRide` (`RideRatings.cpp`) incrementally walks the
  ride (`ride_ratings_update_state_0…5`) and computes excitement/intensity/nausea from
  `RatingsData` + track statistics (shelter, scenery proximity, speed, drops). Result is the
  sort key in `GuestFindBestRideToGoOn` and feeds `GuestCalculateRideValueSatisfaction`.
- **Flat rides & shops as the closest analogue to an enclosure:** a flat ride or shop is a ride
  with `hasSinglePieceStation`, one footprint, an entrance tile guests walk into, and either a
  vehicle (flat ride) or a timed interact state (`updateRideShopInteract`, ~`Guest.cpp` l.5065).
  They already have price, ratings, status open/closed, breakdown, upkeep, customer stats, a
  ride window, a "ride list" window, ride-type research, and awards. `Classification` and
  `RtdFlag`s distinguish shops. Observation-style attractions don't exist (guests never see
  *into* a ride) — enclosures are a new construct, see below.

**Zoo relevance:** *Extend + partially replace.* Cheapest prototype: model an enclosure as a
**Ride of a new `ride_type_t`** (shop-like, `hasSinglePieceStation`, `RideUpdate` hook ticks
animals' effects, `RatingsData` replaced by a custom rating function computed from animal
species/welfare) so all of guest choice, pricing, finance, stats, windows, saves and scripting
come free; the entrance is the viewing gate. Costs: `Ride` is a ride-shaped struct (vehicles,
stations, track) and `kMaxRidesInPark`; a clean design makes an `Enclosure` first-class (own
manager + id type) while implementing the same "attraction" surface the guest code consumes
(rating, price, status, entrance location). Recommend a shared `IAttraction`-like seam (§14).

---

## 5. Walls, fences, scenery, tile elements — fenced-area detection

**Files:** `world/tile_element/*` (`TileElementType.h`: `surface, path, track, smallScenery,
entrance, wall, largeScenery, banner`), `WallElement.*`, `SmallSceneryElement.*`,
`LargeSceneryElement.*`, `world/Wall.{h,cpp}`, `world/Scenery.*`, `world/Map.*`,
`world/TileElementsView.h`, `world/MapRangeView.*`, `world/QuarterTile.*`, `object/WallSceneryEntry.h`,
`object/WallObject.*`, `actions/scenery/Wall*Action.*`.

- Tiles are stacks of 16-byte `TileElement`s (type tag + base height/clearance + union). Lookup
  `MapGetFirstElementAt(CoordsXY)`, typed views via `TileElementsView<T>`.
- `WallElement`: `entryIndex`, 3 colours, `bannerIndex` (signs/doors), `animation` byte whose
  top bits hold the **edge direction** (`0b_dfff_fta0`, d = direction), slope
  (`getSlope/setSlope`), `getEntry()` → `WallSceneryEntry` (height, price, `WallSceneryFlag`s:
  `isDoor`, `isDoubleSided`, `hasGlass`, `cannotBuildOnSlope`, …). A wall sits **on a tile edge**
  (4 edges) between base and clearance height. Place/remove actions: `WallPlaceAction`,
  `WallRemoveAction`; helpers `WallInTheWay(CoordsXYRangedZ, Direction)`, `WallRemoveAt*`,
  `WallRemoveIntersectingWalls`, `GetWallSlopeFromEdgeSlope` (`world/Wall.h`).
- Guest/staff pathing treats walls as edge blockers via `WallInTheWay` and path edge bitmasks
  (see `Peep::getValidPatrolDirections`/`GuestPathfinding.cpp`). Doors (`isDoor`) are animated
  walls that open for peeps via `WallElement::setAnimationFrame` + `Vehicle.SceneryDoors.cpp`
  (vehicle-triggered only).
- **Flood-fill helpers:** grep for `floodFill/FloodFill/flood fill` across `src/` found **none**.
  There is no existing "enclosed region" detector. The closest existing BFS is the path
  junction search in `GuestPathfinding.cpp` and ownership/`MapOwnership.*` (rights per tile),
  and `TileElementsView`/`MapRangeView` for iteration. **A new enclosure detector is required**:
  flood-fill over tile coords where movement between adjacent tiles is blocked iff a `WallElement`
  (whose entry has an "animal-proof fence" flag) occupies the shared edge at overlapping Z, or
  an `entrance` (gate) element exists; terminate at map edge/budget → "not enclosed".
  Edge-aware (not tile-aware) fill matters because walls are on edges; two tiles' wall elements
  may both be needed for the same edge (each tile stores its own edge walls).
- Scenery: small scenery (quadrant-based, `SmallSceneryElement`), large scenery (multi-tile,
  `LargeSceneryElement`), banners/signs. Scenery proximity feeds ride ratings
  (`ride_ratings_*` scenery scoring) and guest surroundings (`GuestAssessSurroundings`) — reusable
  for habitat quality (trees, water, rocks).
- Terrain: `SurfaceElement` (slope, terrain surface object, water height, ownership, grass length —
  grass length used by handyman mowing, an analogue for animal-habitat/vegetation state).

**Zoo relevance:** *Reuse + one new module.* Fences/walls as-is (add new `wall` objects =
fences, with a custom JSON flag if needed — flags are an enum in `WallSceneryEntry.h`, a new
flag means touching `WallObject::ReadJson`). Write `world/EnclosureDetector` (flood-fill) as
new zoo code; re-run on `WallPlace/Remove`, `Footpath*`, `LargeScenery*` actions and on gate
changes (actions are the single mutation choke point, §10). Plan around the 4-edge-per-tile
storage and Z-ranged walls.

---

## 6. Object / asset loading

**Files:** `object/ObjectManager.{h,cpp}` (`IObjectManager`, `CreateObjectManager`),
`ObjectRepository.{h,cpp}` (indexes installed objects, patterns `*.dat;*.pob;*.json;*.parkobj`),
`ObjectFactory.{h,cpp}` (`CreateObject(ObjectType)`, `CreateObjectFromFile/Json/ZipFile/LegacyData`),
`ObjectList.*`, `Object.h` (`class Object`, `IReadObjectContext`), `ObjectTypes.h`,
`ObjectLimits.h`, `ImageTable.{h,cpp}`, `ObjectAsset.*`, `ObjectEntryManager.*`, per-type
`*Object.{h,cpp}`.

- `enum class ObjectType` (`ObjectTypes.h`): `ride, smallScenery, largeScenery, walls, banners,
  paths, pathAdditions, sceneryGroup, parkEntrance, water, scenarioMeta, terrainSurface,
  terrainEdge, station, music, footpathSurface, footpathRailings, audio, peepNames,
  peepAnimations, climate`. Per-type entry-index limits in `ObjectLimits.h`
  (e.g. `kMaxRideObjects = 2047`, `kMaxWallSceneryObjects = 2047`).
- Object lifecycle: `ReadJson`/`ReadLegacy` → `Load()` (allocates image range in the global image
  list) / `Unload()`. `ObjectManager::LoadObjects(ObjectList)` maps entry indices; park files
  record required objects (`ParkFileChunkType::objects`, and `packedObjects` embeds them).
- **JSON objects:** `object.json` with `id`, `authors`, `version`, `objectType`, `properties`,
  `images`, `strings`, optional `sourceGame`. Loaded from a loose `.json` dir, or a `.parkobj` zip
  (`ObjectFactory.cpp` `CreateObjectFromZipFile`, ~l.448; `.parkobj` zip with `object.json` +
  `images/` + `sound/`). Export of `.parkobj` is in `ObjectRepository.cpp` (~l.588).
- **Image tables** (`ImageTable.cpp`): `images` entries are strings with prefixes handled in
  `ReadJson` (~l.91–150): `$CSG...` (Chris Sawyer's Gallery/ extra g1), `$G1:n` (g1.dat sprite
  index), `$RCT2:OBJDATA/name.dat[...]` (legacy object images from RCT2 data), `$LGX:file.lgx[n]`
  (LGX sprite archives), otherwise a **relative file path** (PNG) with optional
  `x/y/offset/palette/srcX/...` fields; PNGs are imported through `ImageImporter` into the
  engine's indexed palette. Base game currently *requires RCT2 assets* (`g1.dat`, `.DAT`
  objects, `Data/`): `$G1`/`$RCT2` references and legacy `ride` objects are the dependency to cut.
- **New asset type for animals:** the closest existing model is `PeepAnimationsObject`
  (`object/PeepAnimationsObject.{h,cpp}`): JSON-declared animation groups × animation types ×
  4-direction frame lists, `SpriteBounds` per group, `IsSlowWalking`, `GetPeepType`
  (`AnimationPeepType`). An `AnimalObject` could be a sibling: species stats (diet, habitat
  needs, price, excitement), `PeepAnimations`-style frames. Adding an `ObjectType` requires: enum +
  `kNumTransientObjectTypes` bump (`ObjectTypes.h`), `ObjectFactory::CreateObject` case, limits,
  `ObjectManager` slot handling (**unverified**: scan `ObjectManager.cpp` for per-type tables),
  research/scenery-group integration if it should be unlockable, UI object selection window,
  `ObjectType` string table in `ObjectTypes.cpp`/`ObjectRepository` JSON names.

**Zoo relevance:** *Extend.* The JSON + `.parkobj` path is exactly what a zoo asset pipeline
should use; image tables already support plain PNG files, so zoo art can ship with **zero
`$RCT2`/`$G1` references**. Replacing RCT2-derived defaults (path/terrain/ride base objects,
`DefaultObjects.cpp`, the g1.dat UI sprites referenced via `SpriteIds.h`) is separate, larger work.

---

## 7. Sprite rendering / paint

**Files:** `paint/Paint.{h,cpp}` (`PaintSession`, quadrant sorting), `Paint.Entity.cpp` (entity
walker), `paint/entity/Paint.*.cpp` (per-entity painters), `paint/tile_element/*`,
`paint/support/*`, `paint/track*`, `drawing/*`, `SpriteIds.h`, `entity/Yaw.hpp`.

- Isometric 2:1 projection; 4 camera rotations. `Translate3DTo2DWithZ(rotation, coords)` converts
  world→screen. Entities are painted per 32×32 tile "sprite quadrant": `PaintEntities`
  (`Paint.Entity.cpp` ~l.60–180) iterates `getEntityTileList(pos)`, culls using
  `entity->spriteData` (`width`, `heightMin`, `heightMax` → screen rect at zoom), computes
  `image_direction = ((rotation << 3) + entity->orientation) & 0x1F` (**32 directions**: 8 per
  rotation × 4), sets `session.CurrentlyDrawnEntity`, then dispatches by `EntityType` to
  `PaintGuest/PaintStaff/PaintDuck/...`. Painters call `PaintAddImageAsParent(session, ImageId,
  {x,y,z}, {bbSizeX,bbSizeY,bbSizeZ})` (see `Paint.Duck.cpp`, 3 lines). Z-order is by bounding box
  within the quadrant; entities are drawn *after* tile elements of the same quadrant, sorted by
  paint-struct bounds.
- `ImageId` = image index + palette/remap colours; image indices are runtime-allocated by
  `Object::Load` (object image ranges) and fixed ranges for g1/g2 (`SpriteIds.h`
  `SPR_G2_*`). Entities hold the *object entry index* and ask the object for the image
  (`PeepAnimationsObject::GetPeepAnimation(group, type)` → frame/offset arrays).
- Peep sprite sizes: `spriteData.width/heightMin/heightMax` come from the animation object's
  `SpriteBounds` (set in `StaffHireNewAction` ~l.157 and in guest spawn); typical peep ≈
  ±8 px wide, ~24 px tall at zoom 0. Painters bail at higher zoom (`rt.zoom_level > ZoomLevel{1}`
  for ducks); `EntityBase::invalidate` has a per-type max zoom switch.
- Scenery/walls painters in `paint/tile_element/Paint.Wall.cpp`, `Paint.SmallScenery.cpp`,
  etc.; large objects need multi-tile bounding boxes (vehicles use 3D bounds in
  `paint/vehicle`). Large animals (elephant, giraffe) need either bigger `spriteData` and
  multi-image compositions, or `Vehicle`-style bounding-box sorting care to avoid z-fighting
  with fences.

**Zoo relevance:** *Extend.* Add `Paint.Animal.cpp` and the `Paint.Entity.cpp` case; reuse
`PaintAddImageAsParent`. Absolute-vs-relative pitfalls from `game-presentation.md` apply: verify
sprite anchors against footprint tile and terrain height, and add a per-frame trace for animals
crossing fences/gates (no teleports, rider/carrier pose from one source). Note ride vehicles'
`EntityTweener` (`entity/EntityTweener.*`) interpolates positions between 40 Hz ticks for smooth
rendering; new entities should register with it or inherit the same snapshot logic
(**unverified** which types the tweener includes — check before relying on it).

---

## 8. Finances

**Files:** `management/Finance.{h,cpp}`, `management/Marketing.*`, `world/ParkData.h`,
`world/Park.{h,cpp}`, `actions/park/Park{SetEntranceFee,Marketing,SetLoan}Action.*`,
`actions/ride/RideSetPriceAction.*`, `ride/ShopItem.*`, `entity/Guest.cpp` (`spendMoney`).

- `enum class ExpenditureType` (`Finance.h`): `rideConstruction, rideRunningCosts, landPurchase,
  landscaping, parkEntranceTickets, parkRideTickets, shopSales, shopStock, foodDrinkSales,
  foodDrinkStock, wages, marketing, research, interest`. Per-month tables
  (`kExpenditureTableMonthCount = 16`); `FinancePayment(amount, type)`,
  `FinanceCheckAffordability`. Monthly: wages, interest, running costs paid in `Finance.cpp`
  (~l.106: `FinancePayment(GetStaffWage(type) / 4, wages)` per staff).
- Money is `money64` (fixed-point GBP×10, literals like `20.00_GBP`).
- Prices: park entrance `ParkData::entranceFee` via `ParkSetEntranceFeeAction`; per-ride
  `Ride::price[]` via `RideSetPriceAction` (range `kRideMinPrice..kRideMaxPrice` = 0–20); shop
  items sold with `ShopItem` + `ride.price[1]`. Guests: `cashInPocket`, `spendMoney(...)`
  (`Guest.cpp` ~l.2247), `guestsInPark`, park value, company value, `bankLoan`, `maxBankLoan`.
- Marketing: `ParkMarketingAction` + `management/Marketing.cpp` (campaign types: shop-item
  free/vouchers, ride, park entry, food/drink…), generating extra guests (`Park.cpp`
  `generateGuests`, ~l.215, probability from `guestGenerationProbability` via park rating).
- Park rating: `Park::CalculateParkRating` (`Park.h` ~l.30).

**Zoo relevance:** *Extend.* Add `ExpenditureType` entries (animal purchase, animal feed/vet, enclosure
construction) — appended before `count`, update the table in `Finance.cpp` and the finances window
column strings. Admission and per-attraction prices are reusable as-is. Feed stock is a close
analogue of `shopStock`.

---

## 9. Scenario objectives & research

**Files:** `scenario/ScenarioObjective.{h,cpp}`, `scenario/Scenario.{h,cpp}`,
`management/Research.{h,cpp}`, `management/Award.*`, `management/NewsItem.*`, `actions/park/ParkSetResearchFundingAction.*`.

- `enum class ObjectiveType` (`ScenarioObjective.h` ~l.28): `none, guestsBy, parkValueBy, haveFun,
  buildTheBest, tenRollercoasters, guestsAndRating, monthlyRideIncome, tenRollercoastersLength,
  finishFiveRollercoasters, repayLoanAndParkValue, monthlyFoodIncome` (the zoo fork adds `module`, D-1706).
  `ScenarioCheckObjective` in `Scenario.cpp` calls `Objective::Check`, which dispatches to the
  per-objective `Objective::Check*` members in `ScenarioObjective.cpp` (`CheckGuestsBy`, … `CheckModule`);
  stored in the `scenario`/`general` chunks of the park file. Adding objectives needs enum +
  check function + (de)serialisation + UI strings + objective selection window.
- Research: `struct ResearchItem { entryIndex, baseRideType, type (Research::EntryType: scenery
  or ride), flags, category (ResearchCategory) }` with list lists (`uninvented`, `invented`),
  funding level, `ResearchUpdate()` called per tick. Items are populated from loaded objects'
  `sceneryGroup`/`RideObject` research metadata. Animals-as-research would be a new
  `EntryType` + new `ResearchCategory`.
- Awards (`management/Award.cpp`) reference `StaffType` (best-staff awards) and ride counts —
  needs zoo awards.

**Zoo relevance:** *Extend.* Objective framework and research queue are generic enough; add
`animalsBy`/`speciesCount`/`zooRating`-type objectives and an `Animal` research entry.

---

## 10. Game actions, park save/load, headless/CLI, scripting

**Game actions** (`src/openrct2/actions/`):
- `GameCommand` enum (`GameCommand.h`) identifies each action; `GameActionBase<GameCommand::x>`
  subclass implements `AcceptParameters(visitor)`, `GetActionFlags()`, `Serialise(DataSerialiser&)`,
  `Query(GameState_t&, ParkData&)` (validate + cost, no mutation) and `Execute(...)` (mutate +
  `FinancePayment`). Result type `GameActions::Result` (`GameActionResult.h`) with `Status`,
  error strings, `expenditure`, `cost`, typed `setData`.
- Registration: `GameActionRegistry.cpp` `REGISTER_ACTION(Type)` list (~l.176) — a new action
  needs enum value, class, include and registration line. `GameActionRunner.cpp` executes locally
  or queues over the network (`Network::...`) — all clients replay the same actions at the same
  tick; **all sim mutation from player input must go through actions** or multiplayer/replays
  desync. Flags: `AllowWhilePaused, ClientOnly, EditorOnly, IgnoreForReplays`. Folders:
  `actions/{cheats,footpath,general,network,park,peep,ride,scenery,terraform,track}`.
- New zoo actions: `AnimalPurchase/Place/Remove`, `EnclosureCreate/Rename/SetPrice`,
  `ZookeeperHire` (or extend `StaffHireNewAction`), `AnimalSetDiet`, etc.

**Park save/load** (`park/ParkFile.{h,cpp}`, `docs/save-format.md`): `.park` = `OrcaStream`
(chunked, compressed). `kParkFileCurrentVersion = 63` (`ParkFile.h`), header `targetVersion`/
`minVersion`. Chunks (`enum class ParkFileChunkType`, `ParkFile.cpp` ~l.79): `authoring 0x01, objects 0x02,
scenario 0x03, general 0x04, climate 0x05, park 0x06, research 0x08, notifications 0x09,
interface 0x20, titles 0x30, entities 0x31, rides 0x32, banners 0x33, cheats 0x36,
restrictedObjects 0x37, pluginStorage 0x38, preview 0x39, packedObjects 0x80` (0x07 history and
0x35 staff are retired). Add a zoo chunk (e.g. `0x40 enclosures`) with `os.readWriteChunk(...)`
and bump `kParkFileCurrentVersion`; older readers ignore unknown chunks only if `minVersion` is
unchanged — set `minVersion` deliberately. Entities chunk uses `ReadEntitiesOfTypes<...>` as in §1.
Tile elements and rides are in `general`/`rides`.

**Headless / CLI** (`command_line/`): `RootCommands.cpp` defines `--headless` (sets
`gOpenRCT2Headless` and `gOpenRCT2NoGraphics`), `host`/`join`, `simulate <park> <ticks>`
(`SimulateCommands.cpp`), `convert`, `sprite`, `screenshot` (`ScreenshotCommands.cpp`),
`scan-objects`, `parkinfo` (`ParkInfoCommands.cpp`), `replay` options. Entry: `OpenRCT2.cpp`
`OpenRCT2::main`, `Context.cpp` (`CreateContext`, `IContext::Initialise`, `RunGameLoop`),
`scenes/` for title/game/editor scenes. Add zoo-specific commands by extending
`kRootCommands` tables.

**Scripting** (`scripting/`): QuickJS (`ScriptEngine.cpp`, `RegisterClasses` ~l.557) with bindings
under `scripting/bindings/{entity,game,network,object,ride,world}`. Entity bindings:
`ScEntity` (base, type-name switch), `ScGuest`, `ScStaff`, `ScPeep`, `ScVehicle`, `ScLitter`,
`ScBalloon`, `ScParticle`, `ScMoneyEffect`; world: `ScMap`, `ScTile`, `ScTileElement`; ride:
`ScRide`, `ScRideObject`; game: `ScPark`, `ScContext`, `ScCheats`, `ScDate`, …. `HookEngine`
exposes events (`interval.tick`, `guest.generation`, `action.query/execute`...). Actions are
exposed to JS through `GameActionParameterVisitor`, so new actions are scriptable for free.
Plugin storage persists in the park file (`pluginStorage` chunk). A `ScAnimal` binding follows
`ScBalloon`/`ScLitter`.

**Zoo relevance:** *Reuse the pattern; add per-feature code.* Actions, park chunks, CLI and
scripting are all additive. Scripting is the cheapest way to prototype zoo logic and test
scenarios (spawn animals via script) before committing to C++.

---

## 11. Test infrastructure

**Location:** `test/tests/` (CMake `test/tests/CMakeLists.txt`: `target_link_libraries(
OpenRCT2Tests GTest::gtest GTest::gtest_main libopenrct2)`, `gtest_discover_tests`), data in
`test/tests/testdata/{parks,ratings,sprites,images,keys}`, helper `TestData.{h,cpp}`
(`TestData::GetParkPath("pathfinding-tests.sv6")`).

- Headless harness pattern: set `gOpenRCT2Headless = true; gOpenRCT2NoGraphics = true;
  CreateContext(); context->Initialise(); LoadParkFromFile(path); GameLoadInit();`
  (see `Pathfinding.cpp`, `PlayTests.cpp`, `RideRatings.cpp`). Deterministic RNG:
  `ScenarioRandSeed(0x12345678, 0x87654321)` in `SetUp()`.
- Suites: `PlayTests.cpp` (loads a park, issues `RideSetStatusAction`, ticks `GameState::tick`
  and checks results — template for sim-level zoo tests), `ReplayTests.cpp` (replays `.parkrep`
  via `IReplayManager`, `ReplayManager.{h,cpp}` — deterministic sim regression), `S6ImportExportTests.cpp`,
  `EntityImportTests.cpp` (entity (de)serialisation incl. corrupted duplicate indices),
  `TileElements*.cpp`, `RideRatings.cpp`, `Pathfinding.cpp`, `NetworkTests.cpp`, `ScriptingTests.cpp`,
  `CLITests.cpp`, plus unit tests (strings, formatting, enum map, bitset, crypt, ini, language packs).
- Gotcha: tests drive a **global** `GameState` (`getGameState()`) and global object manager;
  tests are serial within a binary and need game assets (`g1.dat`, objects) for park loads. A
  zoo core should be testable with a minimal synthetic park + tiny object set to keep tests
  fast (see project test rules). Replays (`.parkrep`) record actions; they will need regenerating
  when zoo actions/entities change sim determinism.

**Zoo relevance:** *Reuse harness; replace fixtures.* Build a small `test/tests/Zoo*.cpp` set on
the `PlayTests` pattern with a synthetic `.park` fixture (no RCT2 data).

---

## 12. Summary table — reuse / extend / replace

| Area | Verdict | Biggest work item |
|---|---|---|
| Entity registry | Extend | New `EntityType::animal` (≈9 files); 512-byte POD limit; shared 65 535 id pool |
| Guest AI | Extend | New enclosure-visit goal + happiness effect; keep `Guest.cpp` untouched where possible |
| Pathfinding | Reuse | Footpath graph unchanged; animals need their own free-roam movement bounded to enclosure |
| Staff | Extend | `StaffType::zookeeper`; `switch(assignedStaffType)` sites; new animation object |
| Rides | Extend/replace | Enclosure as ride-type prototype vs first-class `Enclosure` |
| Walls/fences | Reuse | New flood-fill enclosure detector (none exists) |
| Objects | Extend | New `ObjectType::animal` (+ fence wall objects); keep JSON/`.parkobj`, avoid `$RCT2`/`$G1` |
| Paint | Extend | `Paint.Animal.cpp`, large-sprite bounds handling |
| Finance | Extend | New `ExpenditureType`s, wage for keepers |
| Objectives/research | Extend | New objective types, `Research::EntryType::animal` |
| Actions/saves | Extend | New actions; new park chunk + version bump |
| Scripting | Extend | `ScAnimal` binding; hook events |
| Tests | Reuse | Synthetic fixtures |

---

## 13. Risks / gotchas found while mapping

1. **Closed enums + switch statements** (`EntityType`, `StaffType`, `ObjectType`,
   `ExpenditureType`, `ObjectiveType`) are the extension mechanism; no registry. Each addition is
   ~5–15 files of mechanical edits and miss-one-site bugs (e.g. forgetting `GameStateSnapshots`).
2. **Global game state** (`getGameState()`, `RideUse::GetHistory()` singleton, global object
   manager via `GetContext()`) conflicts with dependency-injection goals; the sim cannot yet run
   two parks in one process.
3. **Guest.cpp is ~7000 lines** with ride logic interleaved with generic guest logic.
4. **RCT2 asset dependency**: g1.dat sprites for UI, base objects, `$RCT2`/`$G1` references,
   `RCT12` constants in `Limits.h` (`kMaxAwards`, `kMaxWaitingTime` come from `RCT12::Limits`).
5. **No enclosure/zone concept** and no flood fill.
6. **Determinism**: all RNG via `ScenarioRand()`; any animal behaviour must use it and run in
   list order or network/replays desync.
7. **Entity cap**: `kMaxMiscEntities = 6400` applies to misc types only; animals in the misc list
   would compete with litter/particles.

---

## 14. Extension seams for a park-sim core

> **Status (M3, 2026-11-17):** seams 1 (entity types), 3 (staff types), 5 (object types, module part), 6 (actions)
> and 10 (scripting, entity classes) exist as registries a sim module fills from `ISimModule`; seams 7 and 8 exist
> since M1 (`readWriteChunk`, `onTick`). See `src/openrct2/sim/SimModule.h` and DECISIONS D-1300..D-1307.

Ordered by payoff for isolating zoo-specific code. "Seam" = a place where a small interface
change lets zoo code live in its own directory (e.g. `src/openrct2/zoo/` or `src/zoo/`) instead
of scattering through core files.

1. **Entity-type registry replacing the switches** (`entity/EntityBase.cpp`, `EntityRegistry.cpp`,
   `Paint.Entity.cpp`, `ParkFile.cpp` entity lists, `GameStateSnapshots.cpp`, `ScEntity.cpp`).
   Introduce a per-type descriptor `{kind, update(), invalidateZoom, paint(), serialise(),
   parkFileRW(), snapshotCompare(), scriptName}` registered once. Biggest single de-scattering
   win; `Duck` is the smallest entity to port first as proof. Keep the `Entity_t` union.
2. **"Attraction" interface consumed by Guest AI.** `GuestFindBestRideToGoOn`/`shouldGoOnRide`/
   `onEnterRide`/`onExitRide` read: id, status, excitement/intensity/nausea ratings, price,
   entrance tile, queue-full, break-down. Extract these into an `IAttraction` view
   (rides adapt to it; enclosures implement it) and make `guestHeadingToRideId` an
   `AttractionId`. Zoo visits then reuse queueing, pricing, thoughts and stats.
3. **Staff-type descriptor table** replacing `switch(assignedStaffType)` in `Staff.cpp`,
   `PatrolArea.cpp`, `Award.cpp`, hire/fire actions and the UI lists: `{name, animationPeepType,
   wage, defaultColour, patrolDefault, doPathFinding(), orders, stats}`. Zookeeper/vet become table
   rows plus a behaviour file.
4. **`RideTypeDescriptor` hook pattern** (`RideUpdate`, `UpdateLeaveEntrance`,
   `GetGuestWaypointLocation`, `specialType`) — already a data-driven seam; use it if
   enclosures start life as a shop-like ride type. A new `rtd/zoo/Enclosure.h` is zero-core-edit
   except `RideTypes.h`/`RideData.cpp` registration.
5. **Object loader (`ObjectFactory::CreateObject` + `ObjectType`)**: JSON objects are already
   data-driven; add `AnimalObject` + `EnclosureObject` as sibling object types. Making the
   factory a registry (type → constructor, limits, name) removes the enum-switch edits and lets a
   core consumer register its own object kinds.
6. **GameAction registry** (`GameActionRegistry.cpp`, macro-based) — already an extension point:
   zoo actions live in `actions/zoo/` with one registration block. Make registration pluggable
   (a module `registerActions(registry)` hook) so the core doesn't include zoo headers.
7. **Park file chunks** (`ParkFileChunkType`, `readWriteChunk`): a module-owned chunk
   (`enclosures`, `animals-meta`) with its own version number; add a module chunk registry so
   unknown module chunks round-trip.
8. **Tick pipeline** (`GameState::tick`): turn the hardcoded sequence into an ordered list of
   system callbacks (`PeepUpdateAll`, `Ride::updateAll`, …, `Zoo::update`). Zoo systems
   (animals, enclosure detector refresh, welfare) register into it; order stays deterministic.
9. **Finance/Research/Objective enums**: same descriptor-table treatment; lowest priority
   because additive edits are small.
10. **Scripting bindings**: `RegisterClasses` list — zoo bindings in a separate registration
    function; hook names are strings so zoo hooks need no core change.
11. **Enclosure detection as a read-only world service** (`world/` or `zoo/`): inputs are
    `TileElementsView` + `WallElement` entries + `EntranceElement` gates; outputs are enclosure
    tile sets with a version stamp. Invalidate from the existing place/remove actions via a
    post-execute listener on `GameActionRunner` (a seam to add: "after action executed" callback;
    today scripting's `action.execute` hook is the nearest equivalent).

Recommended order of work (smallest verified-by-test step first): (a) synthetic-park test
fixture and a no-op `Zoo::update` in the tick pipeline (seam 8); (b) animal entity via
seam 1 starting from the Duck template; (c) flood-fill enclosure detector with unit tests
(seam 11); (d) enclosure-as-shop-ride-type prototype (seam 4) to get guests viewing end-to-end;
(e) zookeeper staff row (seam 3); (f) decide shop-ride vs first-class `Enclosure` once the
prototype exposes real friction.

---

## 15. Zoo gates: rides off and legacy import (M8)

**Rides off** (D-1801..D-1807). One seam: `ISimModule::hidesRides` → `SimModuleRegistry::ridesHidden` →
`Sim::RidesHidden(gameState)`. The zoo module answers true in a zoo park (any `animal` object loaded,
`Zoo::IsZooPark`) unless `ZooFeatureFlags::ridesEnabled` (zoo chunk 0x40, schema 6) is set. Callers ask pure
predicates in `sim/RideGate.{h,cpp}`, each upstream's answer when rides are shown:

| Predicate | Caller |
|---|---|
| `IsRideAward` | `management/Award.cpp`, after the monthly draw (RNG unchanged) |
| `IsRideResearchCategory`, `IsResearchCategoryShown` | `management/Research.cpp` (skip, not remove), `windows/Research.cpp` priorities |
| `VisibleNewRideTabs` | `windows/NewRide.cpp` (toolbar button and F5 both open it) |
| `IsRideConstructionShown` | `windows/Ride.cpp` construction button (shops keep it) |
| `IsStaffHireable` | `windows/StaffList.cpp` mechanics tab |
| `IsRideObjective`, `IsObjectiveOffered`, `IsObjectiveAllowed` | `windows/EditorScenarioOptions.cpp`, objective checks |
| — | `RideCreateAction` refuses non-shop types; existing rides keep running |

Module objectives in the editor come from `ISimModule::objectiveOptions` (`sim/ObjectiveOption.h`), listed after
upstream's with dropdown values from 0x100 (D-1809).

**Legacy import** (D-1811). `core/LegacyImport.{h,cpp}` holds `enum class LegacyImport { off, on }`,
`DefaultLegacyImport()` (from CMake `ZOO_LEGACY_IMPORT`, default OFF) and the predicates for each entry point:
`IsLegacyFileAllowed`, `ScenarioScanSpec`, `TrackScanPattern`, `IsRootCommandShown`, `TitleToolboxEntries`,
`MaySearchForRCT2`, `ShouldRunWithoutRCT2`, `ShouldCopyOriginalUserFiles`, `DefaultTitleSequencePreset`. The
context owns the policy (`CreateContext(..., LegacyImport)`, `IContext::GetLegacyImport`) and passes it to the
scenario and track repositories; startup files, the file browser, the title sequence player, `convert` and the
command line ask the predicates. The importers (`S4Importer`, `S6Importer`, TD4/TD6) and
`Context::LoadParkFromFile` are deliberately not gated: upstream's tests load `.sv6` fixtures through them.

**Network** (D-1810). `park/NetworkPark.{h,cpp}` holds the map save and load the server and client use, so tests
transfer a park exactly as multiplayer does.

## 16. Animal lifecycle (M9)

**Rules** (D-1901, D-1905). `zoo/lifecycle/Lifecycle.{h,cpp}` is pure: `LifecycleParams` (an object's optional
`properties.lifecycle`, D-1902), `StageFor`, `PenCapacity` (⌊tiles ÷ spacePerAnimal⌋), `CanConceive` (adult
female, housed, breeding allowed, an adult male of her species in the pen, welfare at or above the minimum, room
for her largest litter), `ClampLitter` (pen room, park cap, entity reserve from the injected `PopulationLimits`)
and `SaleValue` (D-1908). `AdvanceLifecycleDay` takes `LifeRecord`s and a `LifecycleRng` and returns the next
day's records, the deaths and the births, so it is tested without a park.

**Game side.** `zoo/lifecycle/AnimalLifecycle.{h,cpp}` reads and writes `Animal` entities. `RunLifecycleDay` runs
from `ZooModule::onTick` at each day start, after the animals have moved: every animal ages a day in entity list
order with `ScenarioRand`, the dead are removed with a news item (old age only, D-1906), and each litter is born
where its mother stands. A population change recomputes the enclosures at once. Placement gives a young adult of
the pen's rarer sex with a lifespan spread by entity id, so no RNG is drawn (D-1904). `SanitiseLifecycleOnLoad`
clamps loaded values and gives pre-M9 animals young-adult lifecycles.

**State** (D-1903). Lifecycle fields live on the entity (`Animal::serialise`, so the entity checksum covers
them); `Enclosure::breedingAllowed` and `ZooState::lifecycleTotals` (births, deaths, sales) are in zoo chunk
schema 7. The network stream version is 6.

**Actions.** `EnclosureSetBreedingAction` (D-1910) and `AnimalSellAction` (D-1908), whose refund and the purchase
price both book to `ExpenditureType::animalTrade`.

**Presentation.** Juveniles use a second image set in the same object, `properties.juvenileAnimations`, rendered
by `tools/zoo-art` at a per-species scale (D-1907); `AnimalObject::getImage(..., LifeStage)` falls back to the
adult set. `zoo/presentation/AnimalLifeSummary` feeds the animal window's life, expecting and sell lines;
`EnclosureSummary` adds capacity, juveniles and the breeding switch. `ZooAnimalWindowText` and
`ZooEnclosureWindowText` return what those windows draw, for the M9 walk (D-1912).

**Harness** (D-1911). `m9-*` scripted scenarios, `--set parkOpen=0|1,breeding=0|1`, lifecycle stats keys, and
`ZooLifecycleHarness.*` (three years, seeds 1-3, traced every tick).

## 17. Animal care (M11)

**Rules** (D-2101). `zoo/care/Care.{h,cpp}` is pure integer maths with no game context: `AnimalCondition` (none,
ill, injured), `RollCondition`, `ConditionHealth` (what a condition does to M4's health update), `DiesOfCondition`,
the escape deadline (`kEscapeDeadlineDays`, 10) and `AdvanceCareDay`, which takes one `CareRecord` and returns it a
day on. The only randomness is an injected `CareRng`, drawn once per animal of a species with a `care` block each
day, so one animal falling ill never shifts another's draws. An escapee a keeper has (`CareRecord::inCare`) is not
removed at the deadline (D-2122). Per-species values are `properties.care` on the animal object, optional and
sanitised (D-2103); retuning them is M12's (D-2123).

**Game side.** `zoo/care/AnimalCare.{h,cpp}` reads and writes `Animal` entities. `RunCareDay` runs from
`ZooModule::onTick` at each day start, just before `RunLifecycleDay` (D-2118): it rolls conditions with
`ScenarioRand`; an ill animal at health 0 dies through the lifecycle's removal path, and an escapee past the deadline
goes to a sanctuary (removed, not a death), each with a news item and counted in `ZooState::careTotals`.
`ReleaseAbandonedCare` lets an animal go where it stands each tick when its carer is gone or off its visit. `ZooModule::CareSettings`
(not saved) turns the pass off or boosts illness for one harness run (D-2119).

**Water** (D-2105, D-2116). `zoo/care/WaterSupply.{h,cpp}`: `ZooState::troughLevels` holds a `TroughLevel` per
trough, keyed by tile and base height, 4 drinks full. Each drink takes one; flooded tiles never run dry and have no
record. A dry trough drops out of the drink points and the habitat water score. Keepers refill a trough below half,
free, through the pen's gate (D-2106).

**Staff.** Every job inside a pen is a `PenVisit` (`zoo/staff/PenVisit.{h,cpp}`) in `PeepState::tendingEnclosure`
(D-2102): clean, refill, treat and recapture share the walk to the gate, the walk in, the work animation and the
walk out. Keeper priority is recapture > feed > refill > clean (D-2107). The vet is a second module staff row in
`StaffTypeRegistry` (`zoo/staff/VetStaffType`, `VetBehaviour`, D-2110): it claims one patient at a time
(`Animal::carerId`), goes in through the gate, and treats it with three `staffWatering` loops while the animal holds
still (`AnimalState::beingTreated`). Staff walking to a gate, feed spot, kiosk or service door take the shortest
footpath route (`zoo/staff/FootpathRoute.{h,cpp}`, M29c): a breadth-first search over the path graph walked backwards
from the goal, re-run on every tile, so an edited path is routed round and nothing extra is saved. Vets and patients are
paired nearest on foot first (one search from every free vet at once, each vet's wave on its own), urgent patients (ill
at half health or under) before the rest; need only breaks ties, because under overload the walking limits treatments.
A vet takes a patient only by a gate its patrol holds, gates no free vet may visit are not looked for, and the pairing is
worked out once a tick and shared by every vet choosing on it (`ZooState::patientAssignments`, never saved). Recapture (`zoo/staff/ZookeeperRecapture.cpp`, `zoo/care/RecaptureRoute.{h,cpp}`,
D-2111, D-2112): a keeper on a ground-level path walks to the escapee, darts it (`sedated`), and leads it home
(`led`) at the animal's walking pace along a route that walls, deep water, track and steep ground close, through the gate of the
closed region round its `homeTile`, then lets it go. Sedated and led animals frighten nobody.

**State** (D-2104). Condition, condition days, escaped days, carer and home tile live on the entity, so the entity
checksum covers them; trough levels and care totals are in zoo chunk schema 8. The network stream version is 7.

**Presentation.** The vet's sprite comes from the art pipeline (`tools/zoo-art/models/vet.py`, D-2113). The staff
list builds a tab for each module staff row from the registry (D-2115). `AnimalLifeSummary` adds `CareStatus` and
`EscapeStatus` (the animal window's condition and escape rows); `EnclosureSummary` adds the troughs and the lowest
level (red when one is dry). The plugin API's `Animal` has `condition` and `escapedDays`.

**Harness** (D-2121). `m11-*` scripted scenarios, `--set vets,breach,illnessBoost,care`, care stats keys, and
`ZooCareHarness.*` (three years, seeds 1-3, traced every tick for C1-C7). `ZOO_UI_SHOWCASE_TOUR=m11` walks the care
windows, a treatment and a recapture (BUILD.md).
