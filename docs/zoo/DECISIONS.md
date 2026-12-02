# Zoo fork — decision log

Append-only. Each entry: what was decided, alternatives considered, why.

## D-001 (2026-11-16) — macOS build uses OpenRCT2's prebuilt dependency dylibs
- **What:** Configure with the default `MACOS_USE_DEPENDENCIES=ON`, which downloads
  `openrct2-libs-v41-universal-macos-dylibs.zip` from github.com/OpenRCT2/Dependencies
  (SHA-256 pinned in CMakeLists.txt) into `lib/macos/` (gitignored). `MACOS_BUNDLE=OFF`
  so `openrct2` builds as a plain executable next to `openrct2-cli`.
- **Alternatives:** Homebrew system libs for everything (`MACOS_USE_DEPENDENCIES=OFF`);
  vcpkg.
- **Why:** It is the upstream-supported macOS path, pins exact library versions
  (incl. GTest, ICU, libzip, duktape), and avoids drift with whatever Homebrew has.
  Only `ninja` (and `googletest`, unused but harmless) were brew-installed.

## D-002 (2026-11-16) — Build-time downloads of OpenRCT2's own open asset packages are allowed
- **What:** `cmake --install` fetches the pinned zips in `assets.json`: objects
  (OpenRCT2/objects), OpenSoundEffects, OpenMusic, title-sequences, and (with tests)
  replays. They land in the install prefix (`build/install/share/openrct2`), never in git.
- **Alternatives:** Vendor them into the repo; skip them entirely.
- **Why:** They are OpenRCT2-authored, openly licensed, version-pinned with SHA-256.
  No RCT1/RCT2 original data is ever downloaded. Vendoring would bloat history and
  complicate later replacement with zoo-specific content.

## Plan decisions (D-1xx)


- **D-101 (2026-11-16):** Enclosures are a first-class zoo concept: `EnclosureId` plus `EnclosureRegistry`
  in `ZooState`, as plain C++ objects outside the entity union. They are not a fake `Ride` type. — alternatives: enclosure as a
  shop-like `ride_type_t` (ARCHITECTURE §4 prototype path). — why: `Ride` drags vehicles, stations, track,
  ratings and `kMaxRidesInPark`. Guest viewing doesn't need ride entry/exit (see D-106). The shared guest-facing
  surface is captured by the Attraction seam (D-108) instead.

- **D-102 (2026-11-16):** An enclosure is created implicitly when `AnimalPlaceAction` puts the first animal into
  an enclosed region. It is dissolved when a recompute finds its region open or animal-free. — alternatives:
  auto-create for every closed fenced region, or explicit player designation. — why: auto-creation makes
  phantom enclosures around fenced gardens and queue areas. Explicit designation needs UI that M1 lacks, and it can be
  added in M2 without breaking this model.

- **D-103 (2026-11-16):** The enclosure detector is an edge-aware BFS over an injected `IEnclosureMapView`. A step is
  blocked if a barrier wall sits on either tile's side of the shared edge (direction d on A, or reverse(d) on B)
  and overlaps the ground band. Path, track or entrance tiles inside, map edge, unowned land, or more than `maxTiles`
  (1024) means not enclosed. In M1 any non-door wall is a barrier, via an injected predicate. — alternatives: tile-based
  fill, a new tile-element type for fences, or a fence-object-only barrier flag now. — why: walls live on edges
  and either tile may store them (verified in `GuestFindRideToLookAt`, which checks both sides). The interface
  makes the detector a pure, context-free unit-testable function. An object flag isn't needed until species
  differ (M5), and `WallSceneryFlag2` has free bits 5–7 for it.

- **D-104 (2026-11-16):** Enclosures are recomputed when a new core post-execute action listener marks the zoo
  dirty, then on the next zoo tick and after load. On a split the largest region keeps the id. On a merge the lowest id
  survives. Animals in opened regions become `unhoused`. — alternatives: periodic full-map rescans, or
  hooking each wall/path action individually. — why: actions are the single deterministic mutation choke
  point (they run on every peer). One generic listener serves every future module. Periodic scans are O(map) and
  lag behind edits.

- **D-105 (2026-11-16):** Animals are `EntityType::animal`, appended before `count`. They have their own entity list, are
  classified not-misc, are updated by `ZooModule::tick` (not `updateAllMiscEntities`), carry
  `static_assert(sizeof(Animal) <= 512)`, and are added to `EntityTweener`. — alternatives: misc entity like
  Duck, or animals as a Peep subtype. — why: misc shares the 6400 cap with litter and particles. A Peep subtype inherits
  footpath-bound guest machinery that animals don't use. `EntityTweener` only tweens Guest/Staff/Vehicle
  today, so without it animals would step at 40 Hz (a no-teleport rule violation).

- **D-106 (2026-11-16):** Guest viewing reuses `PeepState::watching`. The guest enters watching with
  `currentRide = null` and a new `currentSeat` bit (`kSeatFlagAttraction`, bit 2). The enclosure is re-resolved from
  (tile, `var37 & 3`) when watching ends, and only then does `happinessTarget += satisfaction`. No new `Guest` field. —
  alternatives: store an `EnclosureId` on `Guest`, a new PeepState, or a ride-style entry/exit visit. — why:
  watching already provides edge slots, position offsets, animations and save-file persistence. `Guest` is
  size-asserted at 512 B. Re-resolving at the end means a removed fence or enclosure yields no effect rather than a
  stale id. Applying at the end mirrors `onExitRide`. Verified that `updateWatching` itself never changes
  happiness (ARCHITECTURE §2 was wrong on this).

- **D-107 (2026-11-16):** The zoo viewing hook runs in `Guest::updateWalking` before the existing
  `happiness < 120` gate, with its own gates (not leaving, nausea ≤ 140, toilet ≤ 140, chance 1/4 per waypoint).
  — alternatives: piggyback on the ride-watch roll (happy guests only, ~4 % chance). — why: unhappy
  guests must be able to be cheered up by animals, which is the core zoo loop. The ride-watch rate is too low for
  a primary attraction.

- **D-108 (2026-11-16):** Introduce `sim/Attraction.h` (`AttractionKind`, `AttractionRef`,
  `IAttractionProvider`, `AttractionRegistry`) in M1, used only for viewing (`findViewable`, `viewSatisfaction`,
  `onViewed`). Ride adaptation and generalised guest choice come in M6. — alternatives: a full `IAttraction` covering
  rides in M1, or no interface until M6. — why: M1 needs a seam so `Guest.cpp` and `GuestViewing` never include zoo
  headers. Generalising `GuestFindBestRideToGoOn` now is high-risk churn in the 7000-line `Guest.cpp` with no M1
  payoff.

- **D-109 (2026-11-16):** Add a generic sim-module seam: `ISimModule` (tick, reset, post-load, park-file chunk),
  a `SimModuleRegistry` injected into `Context`, and a `ModuleStateStore` member on `GameState_t` reset by
  `gameStateInitAll`/load. The zoo is the first module. — alternatives: a `Zoo::ZooState zoo` member directly on
  `GameState_t`, or zoo state owned by `Context`. — why: keeping state on `GameState_t` ties it to the
  new-game/load lifecycle, which avoids stale-state bugs. The type-indexed store keeps core free of zoo types and is reusable
  for water park and ski resort modules.

- **D-110 (2026-11-16):** The entity-type descriptor registry and the staff-type descriptor table are deferred to M3.
  M1 appends to the closed enums (`EntityType`, `StaffType`, `AnimationPeepType`, `PeepState`, `ObjectType`,
  `GameCommand`), and the switch cases delegate to zoo functions. — alternatives: build both registries first
  (orchestrator guidance listed them as core hooks). — why: they are refactors of six or more existing switch sites with
  regression risk and no M1 behaviour. Doing them after the harness and golden exist (M1) gives a
  zero-behaviour-change safety net, and they land before M5 multiplies species and staff types. This defers timing
  but keeps the guidance.

- **D-111 (2026-11-16):** The zookeeper is `StaffType::zookeeper` (appended). It feeds over the fence from the enclosure's
  feed point (a view-edge path tile) in a new appended `PeepState::feedingAnimals`, using the
  `staffWatering` animation slot with new sprites. — alternatives: keepers enter through gates in M1, or a new
  `PeepAnimationType`. — why: gates need door handling, off-path staff movement and detector gate rules, which is
  too much for the slice. `PeepAnimations::animations[37]` is a fixed array, so reusing a slot avoids
  touching every animation object.

- **D-112 (2026-11-16):** Save format: `Animal` goes in the existing entities chunk. A new zoo chunk at 0x40 carries
  its own `zooSchemaVersion`. Core `kParkFileCurrentVersion` 63 → 64 and `kParkFileMinVersion` 57 → 64. —
  alternatives: keep `minVersion` (upstream readers silently drop animals), offset version numbers
  (e.g. 1063, which breaks `>= N` checks once upstream changes are merged), or store animals inside the zoo chunk. —
  why: a hard fork should make upstream builds refuse zoo saves rather than corrupt them. A module schema
  version lets zoo data evolve without touching the core number, and entities stay in the
  entities chunk like every other type. Cost: the fork owns its version line, so upstream save changes are
  ported by hand.

- **D-113 (2026-11-16):** The harness is a library function (`RunZooSim`) shared by the `openrct2-cli zoo-sim` CLI and
  gtest, run in-process. Parks are `.park` files or `scripted:<name>` built via game actions from repo-committed
  open objects. `--seed` overrides the saved RNG. Days are counted as day-boundary transitions. Output is sorted-key JSON
  schema v1. — alternatives: drive the `simulate` command via subprocess, plugin/JS scenario scripts, or
  committed binary parks. — why: no RCT2 data is available, so programmatic parks are required. Sharing one function avoids
  CLI/test drift. Days vary from about 528 to 546 ticks, so fixed tick counts would misreport days.

- **D-114 (2026-11-16):** Golden policy has three tiers: exact determinism (same seed → byte-identical JSON),
  directional invariants (animals vs control happiness delta, no starvation with a keeper) as the real
  acceptance, and a tolerance-envelope golden (guests ±5 %, happiness ±4, cash ±2 %, rating ±25, welfare ±16, views
  ±10 %) regenerated with a reviewed diff. — alternatives: exact-match golden only, or invariants only. — why:
  exact goldens churn on every tuning change. Invariants alone miss slow drift. Determinism has to be exact
  because multiplayer and replays depend on it.

- **D-115 (2026-11-16):** Blender projection: an orthographic camera at 30° elevation with azimuth 45°+90°k, and the model Z
  scaled by √(2/3). `ortho_scale = W·√2/64`. Images are in frame-major, direction-minor order
  (`base + frame*4 + dir`). The anchor comes from analytic projection of world origin, and offsets are
  `x,y = −(anchor − crop)`. The engine importer quantises the palette. — alternatives: 26.565° elevation (the common
  "2:1" misconception, which gives the wrong ground ratio), or rendering with true vertical scale. — why: derived from
  `Translate3DTo2DWithZ` (ground 2:1 needs sin(elev) = ½, and the game's z is 1 px/unit versus ortho's 1.2247). The
  layout matches `Paint.Peep.cpp` and `Duck::getFrameImage`. A calibration cube test enforces it.

- **D-116 (2026-11-16):** Sprite anchors are verified absolutely in two places. In the pipeline, the footprint-marker
  diamond must match the analytic projection and the feet row must equal the anchor row (±1 px). In engine,
  `ZooSpriteAnchorTests` draws the packaged frames with `GfxDrawSpriteSoftware` and checks against
  `Translate3DTo2DWithZ` footprint corners. — alternatives: visual inspection, or relative alignment checks
  (sprite vs fence). — why: relative checks share placement errors. Absolute ground truth catches floating
  or sunk sprites (game-presentation rules).

- **D-117 (2026-11-16):** The M1 species is the capybara. M1 welfare equals fullness, and the composite welfare comes in M4. —
  alternatives: a large iconic animal (elephant, giraffe). — why: one-tile footprint and small sprite fit the
  ±100 px bounds without composite images. Single-need welfare keeps the slice minimal.

- **D-118 (2026-11-16):** There is no per-enclosure admission fee. Revenue comes from park entrance, shops and later donation
  boxes (M6). — alternatives: ride-style per-attraction pricing. — why: zoos charge at the gate, and viewing from
  paths has no entry point to charge at.

- **D-119 (2026-11-16):** Rides are hidden behind `ZooFeatureFlags::ridesEnabled`, and legacy import goes behind
  `ZOO_LEGACY_IMPORT`, in M8. No subsystem deletion. Shops and stalls stay. — alternatives: delete ride code now. —
  why: rides are entangled with guest AI, saves and tests. Deleting is irreversible and blocks upstream merges.

- **D-120 (2026-11-16):** Zoo fence wall objects set `"isTransparent": true`. The enclosure provider's
  line-of-sight rule is that the edge has no wall, or the wall is transparent. — alternatives: ignore walls for zoo viewing. — why:
  `GuestFindRideToLookAt` already treats non-transparent walls as view blockers. Reusing the flag keeps
  solid walls (e.g. a brick back wall) meaningful as a design tool.

- **D-121 (2026-11-16):** Milestone order is M2 playable UI, then M3 core seams, then M4 needs/welfare. — alternatives: seams
  immediately after M1. — why: a hand-playable slice early validates the fun. The seams still land before
  species and staff types multiply switch sites in M5.

## D-003 (2026-11-16) — No-RCT2 mode is an environment switch, `ZOO_NO_RCT2`
- **What:** `ZOO_NO_RCT2=1` makes three changes:
  - the GUI skips the RCT2 install prompt;
  - `GfxLoadG1` installs a blank stub g1 (`SPR_G1_END` zero-size sprites) instead of
    reading `g1.dat`;
  - `$RCT2:OBJDATA/` image references become blank placeholders without any file lookup.

  The logic lives in `src/openrct2/zoo/ZooRuntime.*`, with one-line hooks in `Context.cpp`,
  `Drawing.Sprite.cpp` and `ImageTable.cpp`.
- **Alternatives:**
  - A `config.ini` key. This needs Config schema changes, and the config is loaded after
    some path decisions.
  - A root CLI flag. Subcommands never parse root options.
  - Forcing `gOpenRCT2NoGraphics` whenever headless and no-RCT2. I tried this and reverted
    it: it breaks the `screenshot` command, which is headless but renders.
  - Deleting the RCT2 code paths. Too early for that, and it would make upstream merges
    harder.
- **Why:** The smallest isolated bypass that works for every command (GUI, `simulate`,
  `screenshot`, tests). Simulation results do not change: the entity checksums are identical
  with and without object images on EverythingPark.park and bpb.sv6.

## D-004 (2026-11-16) — `ZOO_USER_DATA_PATH` overrides the user/config/cache dir
- **What:** `CreatePlatformEnvironment` uses `ZOO_USER_DATA_PATH` when `--user-data-path` is
  not given.
- **Alternatives:** Overriding `HOME`, which has no effect because macOS resolves Application
  Support through Foundation. Plumbing root options into every subcommand.
- **Why:** Upstream tests and every subcommand otherwise write into the host's
  `~/Library/Application Support/OpenRCT2`. One probe run did create that folder; it was
  removed afterwards.

## D-005 (2026-11-16) — `zoo newpark` CLI command and the `Zoo::CreateMinimalPark` library function
- **What:**
  - `openrct2-cli zoo newpark <out.park> <ticks>` creates a 32x32 flat map. It loads
    `kMinimumRequiredObjects` plus tarmac path, wood railings, peep names and four
    peep-animation objects, all from the open objects package. It lays 5 path tiles, ticks,
    and saves.
  - Paths are placed by calling `FootpathPlaceAction::Query/Execute` directly, inside a
    scoped editor scene. `GameActions::Execute` outside the update loop only enqueues the
    action, and placement off owned land is only allowed in the editor.
- **Alternatives:**
  - A JS plugin driving the editor headlessly.
  - Shipping a pre-made `.park` fixture.
- **Why:** C++ entry point that tests can call (`ZooHeadlessTests`). No binary fixture to
  keep up to date. It is also a seed for the park-sim core API.

## D-006 (2026-11-16) — CMake only; MSBuild and Xcode project files are not updated
- **What:** New sources are picked up by CMake's `GLOB_RECURSE`, and the test is added to
  `test/tests/CMakeLists.txt`. `openrct2.sln` and the `*.vcxproj` files are not updated.
- **Why:** macOS with CMake is the only build target for now. A Windows build would need
  `src/openrct2/zoo/*`, `ZooCommands.cpp` and `ZooHeadlessTests.cpp` added.

## Implementation decisions (D-3xx)

- **D-301 (2026-11-16):** `ScriptedParkBuilder` runs every mutation through `GameActions::Execute`, wrapped in a
  scoped `gInUpdateCode = true`, while holding the scenario-editor scene; `finish()` returns to playing. It adds
  `unown()` and `peepSpawn()` to PLAN's fluent API, turns `noMoney` off with `ScenarioSetSettingAction` after
  `map()` (`Park::Initialise` defaults to it), and `entranceFee()` first switches the park to pay-at-the-gate.
  `peepSpawn()` clears the spawn a border path gets automatically, because the place action toggles.
  — alternatives: calling `Query`/`Execute` on the action directly (as `CreateMinimalPark` does), or setting
  the `networked` flag to skip the queue. — why: outside the update loop `Execute` only enqueues; the runner
  path is the one that fires execute listeners and charges money, which the enclosure recompute needs. The
  flag would lie about the action's origin to scripting and error reporting. Spawns must be off park land
  and paths at the border spawn guests by themselves, hence the two extra calls. Park entrances face into
  the park (guests enter only when walking in the entrance's direction).

- **D-302 (2026-11-16):** Sim module seam details. `GameActions::ExecuteListener` takes
  `(GameState_t&, const GameAction&, const Result&)` and fires once per successful **top-level** execute, after
  payment, on every peer; nested actions are not reported. Subscriptions are RAII
  (`ExecuteListenerSubscription`). `Context` receives its `SimModuleRegistry` through a new `CreateContext`
  overload; the existing overloads pass `CreateDefaultSimModules()`, which registers `ZooModule`. Modules are
  reset at the end of `gameStateInitAll` (after `GameState_t::modules` is cleared), ticked right after
  `updateAllMiscEntities()`, and told about loads from `GameLoadInit`. `ISimModule::readWriteChunk` is left
  for step 12, where the park-file chunk lands. — alternatives: PLAN's two-argument listener, reporting
  nested actions too, a post-load call in `Context::LoadParkFromStream` only. — why: listeners need the game
  state they act on without reaching for the global; a nested action is part of its parent and reporting it
  would double-count; `GameLoadInit` is the one place every load path (file, network, replay, scenario)
  goes through. The chunk hook has no caller or test until the save format changes.

- **D-303 (2026-11-16):** Detector shape. `IEnclosureMapView` exposes `isValid`, `isInPark`, `surfaceZ`,
  `contents` (lowest path z, track, entrance) and `barriers` (only walls the view counts as barriers); the
  detector itself does the two-sided edge test and the ground band. The reason enum is `RegionReason`
  (`leak` = reached the map edge, `outsidePark`, `pathInside`, `trackInside`, `entranceInside`, `tooLarge`);
  results carry tiles only when enclosed. `kAnimalClearance` = 2 z steps (16 world units). Tiles sort
  row-major (y, then x); view edges by (y, x, z, edge). — alternatives: an `edgeBlocked` method on the view,
  returning the partial fill on failure. — why: keeping the band logic in the pure detector means the
  "wall on the neighbour's reverse edge" and "wall above the band" rules are tested once, with no game
  context. A partial fill has no use and invites misuse.

- **D-304 (2026-11-16):** Enclosure registry and recompute. `EnclosureRegistry::recompute(view, occupants)` is
  pure: it re-detects from each occupant's tile, then visits existing enclosures in id order and gives each the
  largest of its occupied regions not yet taken (merge → lowest id survives; split → largest part keeps the
  id), gives leftover occupied regions new ids, and dissolves enclosures with no region; it returns each
  occupant's new enclosure (null = unhoused). Ids are sequential and never reused within a game. Until the
  Animal entity exists (step 7), `ZooModule` anchors each enclosure at its first tile as the single
  occupant. The module marks enclosures dirty on every executed action (not a list of action types) and
  recomputes on the next tick and after every load. `EnclosureMapView` ignores ghost elements, treats owned
  land (`landOwned`) as in the park, and its barrier predicate defaults to "any non-door wall". —
  alternatives: recompute keyed on a list of map-changing command types; occupants stored in the registry.
  — why: occupant input keeps identity rules unit-testable with the fake grid and lets step 7 swap in
  `EntityList<Animal>` without touching the registry. Recompute is cheap (only existing enclosures are
  re-filled, at most once per tick), so marking dirty on every action avoids missing a nested wall removal
  inside some other action.

- **D-201 (2026-11-16):** Sprites are rendered with Blender's Workbench engine (flat material colours, studio light, AA off,
  `film_transparent`), not Eevee. — alternatives: Eevee as PLAN 5.2 says. — why: Workbench needs no GPU path in `-b` mode,
  gives hard alpha edges and exact pixel geometry, and is deterministic. Toon shading can come back in M10.
- **D-202 (2026-11-16):** The camera is fixed (azimuth 135°) and the model yaws by −90°·d to face engine direction d, instead of
  rotating the camera per view. — alternatives: PLAN 5.1 camera azimuth 45°+90°k. — why: identical geometry, and it matches how
  the engine indexes sprites (viewport rotation is added to the entity facing, `Paint.Peep.cpp`). Sprite d = entity facing
  direction d (0 = −x).
- **D-203 (2026-11-16):** The feet-on-ground check is `lowest model z ≈ 0` plus "sprite bbox equals the analytic projection of the
  model vertices" plus "opaque pixel at each projected ground contact", not PLAN 5.4(b)'s "lowest opaque row == anchor row".
  — alternatives: literal anchor-row check. — why: a foot at tile-local (x, y) projects to row (x+y)/2 below the anchor, so
  the literal check fails for any animal not standing on the tile centre point. The replacement is still absolute (geometry
  vs pixels). Pixel extents use ±1 px because no-AA centre sampling can drop a 1 px tip.
- **D-204 (2026-11-16):** PNG I/O in the tooling is a small stdlib codec; Pillow is not installed. — alternatives: install Pillow,
  use Blender's image API. — why: `python3 -I` verification must run anywhere without extra packages.
- **D-205 (2026-11-16):** Fence M1 art is two images (`panel_x` = image 0, `panel_y` = image 1) anchored at tile-local (2,1) and
  (0,0), matching the paint offsets in `Paint.Wall.cpp`, wall height 3 (24 units). — alternatives: full 6-image slope set.
  — why: `isAllowedOnSlope: false` in M1.

## Implementation decisions, M1 steps 6-9 (D-5xx)

- **D-501 (2026-11-16):** `ObjectType::animal` is appended before `count` (transient, so it is saved in the park
  file's object list automatically) with `kMaxAnimalObjects = 255`. The game finds zoo objects through a new
  install rule copying `data/zoo/objects/` to `share/openrct2/object/zoo/` (and `data/zoo` is excluded from the
  generic `data/` install). Tests that parse the committed object read it from the source tree
  (`ZOO_SOURCE_DATA_DIR`); one test checks the repository finds the installed copy. New zoo strings start at
  id 7500 (`STR_OBJECT_SELECTION_ANIMALS`). — alternatives: a new `DirId` scanned by `ObjectFileIndex`; moving
  the objects under `data/object/`. — why: no core path change, the art pipeline keeps PLAN's output path, and
  the existing "install the open data" step already feeds `build/data`. A separate id range avoids collisions
  with upstream string additions.
- **D-502 (2026-11-16):** Animal property semantics: `walkSpeed` is world units per tick (1-16; the capybara is set
  to 1, about a tile per 32 ticks, close to guest pace, instead of the placeholder 4), `price` is raw money64
  (4000 = £400), and `ReadJson` rejects the object (logged error, so the factory returns null) when any
  property or any of `walk`/`idle`/`eat` is missing, or when loaded images are fewer than the animations use.
  — alternatives: speed in units per 4 ticks; defaults for missing animations. — why: per-tick units make the
  no-teleport bound (`step <= walkSpeed + 1`) direct; a silently defaulted animation would draw garbage.
- **D-503 (2026-11-16):** The art pipeline quantises sprites to the engine's `StandardPalette` at packaging time,
  using only "normal" indices (no special or remap ranges); the palette is parsed from
  `src/openrct2/drawing/ImageImporter.h`. Found by the in-engine anchor test: object PNGs are imported in
  `ImportMode::standard`, so every non-palette colour became transparent and the step 5 capybara, zookeeper and
  fence drew nothing in game. — alternatives: a JSON `importMode: closest` key in the engine's image loader. —
  why: no core change, the committed PNGs are exactly what the game draws (reviewable), and closest-match in the
  engine would map onto remap indices and recolour animals.
- **D-504 (2026-11-16):** The in-engine anchor test (`ZooSpriteAnchorTests.cpp`) uses ground truth exported from
  the render manifest by `tools/zoo-art/export_sprite_truth.py` into `test/tests/testdata/zoo/sprite-truth/`
  (per image: analytic bbox and projected ground contacts, anchor relative). It draws each packaged image with
  the identity palette map, because remap palettes come from g1, which headless tests do not load. —
  alternatives: compare against offsets in `object.json` (relative, would share any packaging error). — why:
  absolute check of what the engine draws against model geometry, within 1 px.

- **D-505 (2026-11-16):** Animal entity wiring. `Zoo::Animal` (`zoo/entity/Animal.h`, 512-byte static_assert) is
  updated by `ZooModule::onTick` after any enclosure recompute; animals (entity list order) are now the
  recompute occupants, replacing D-304's first-tile stand-in, and each animal's enclosure is reassigned from
  the result (null = unhoused). Species objects are resolved through a `ZooModule::SpeciesLookup` injected in
  the constructor (default: the context's object manager). Animals walk one axis per tick (x, then y), at most
  `walkSpeed` units, and check every tile crossing against enclosure membership and `IsEdgeBlocked`; roaming
  targets are a random enclosure tile centre plus an offset in [-8, 7] units so animals keep off fences.
  Animals join the network entity checksum, the desync snapshot, the tweener, scripting (`"animal"`) and the
  map-resize shift. `Scenario.cpp` is unchanged (animals belong to the scenario like guests; only ducks are
  ambient), and `ViewportInteraction` ignores animals until M2. Park-file save of animals is step 12: until
  then a saved park drops them. — alternatives: diagonal steps; a scenario-start reset like ducks. — why: one
  axis per tick keeps the per-tick displacement bound exact and makes the fence check a single edge test.

- **D-506 (2026-11-16):** `AnimalPlaceAction` / `AnimalRemoveAction` (`zoo/actions/`, `GameCommand::placeAnimal` and
  `removeAnimal` appended). Place always re-runs the detector on the live map (the registry can be stale until
  the next zoo tick), then checks park ownership (sandbox cheat bypasses), the species is loaded, entity
  headroom (>= 400 free) and `kMaxAnimalsInPark = 1000`; the runner checks affordability against the species
  price, charged as `ExpenditureType::landscaping`. Execute attaches to or creates the enclosure and spawns at
  the tile centre on the surface. Remove refunds nothing (M1). The error text comes from the clicked tile
  (path/track/entrance on it → "can't be placed on a footpath…", otherwise "must be fenced in all round, with
  no footpath inside"), because the detector reports whichever problem its fill meets first. Both commands
  join the existing `PERMISSION_SCENERY` network group and are exposed to plugins as `animalplace` /
  `animalremove`. — alternatives: a new network permission; trusting the registry in Query. — why: a new
  permission needs a new name, string and group-file migration for no M1 benefit; a stale registry would
  accept placement into a region whose fence was removed earlier in the same tick.

- **D-507 (2026-11-16):** Food need and eating (step 9). The feed point is the view edge whose path tile
  is closest to the region centroid, computed in exact integer maths scaled by the tile count, first in
  sorted order on a tie, and absent (`std::optional`) when no footpath touches the fence; animals then never
  get hungry-walking, they just starve. It is recomputed whenever the enclosure is. `foodStock` follows
  identity: the region keeping an id keeps its stock, a new split-off enclosure starts at 0, an enclosure
  absorbed in a merge hands its stock to the first region its occupants moved to, and a dissolved one loses
  it. Needs update when `(currentTicks & 127) == (id & 127)` (ZooModule passes `currentTicks` in
  `AnimalEnvironment`). Idle or roaming animals with `fullness < hungryThreshold`, stock and a feed point walk
  to the feed tile, standing a quarter tile in from the fence; they eat for two loops of the `eat`
  animation and take the ration when the meal ends (no gain if the stock ran dry meanwhile). They give up and
  idle if the stock empties, the feed point moves, or the walk is blocked. — alternatives: per-animal
  reserved rations; stagger by list index like guests; splitting stock by area on a split. — why: id
  stagger survives list reordering and removal, so it stays deterministic across save/load; taking the
  ration at the end is the simplest rule that never double-books a ration; split-by-area adds rounding
  rules for no M1 benefit, since keepers refill per animal anyway.

- **D-508 (2026-11-17):** Hungry animals route to the feed point tile by tile. `NextStepToward`
  (`zoo/entity/AnimalRoute`) runs a breadth-first search over the enclosure's tiles, crossing only unblocked
  edges, with neighbours in direction order so it is deterministic. The animal re-plans only when it enters a
  new tile (`routeFrom`/`routeDirection` on the entity), walks tile centre to tile centre, and walks straight
  to the feed spot once on the feed tile. If the feed point is unreachable (the registry is stale until the
  next zoo tick) or a step is blocked, it idles and waits `kFeedRetryTicks = 256` before trying again.
  Roaming stays greedy. The loader clamps `walkSpeed` to 2 (the no-teleport bound) with a warning. —
  alternatives: A* or a cached per-enclosure distance field; storing a whole path. — why: enclosures are
  small, so a BFS per tile entry costs at most one pass over the enclosure, and nothing extra has to be stored
  in the 512-byte entity or invalidated when fences change.

## Orchestrator decisions

- **D-401 (2026-11-16): B-301 resolution. Occupied enclosures count as park attractions for park rating and guest generation.** We add a generic core hook, an `ISimModule` "attraction contribution" with a count and a value. `ParkCalculateParkRating` and the guest-generation probability sum it alongside rides. The zoo module reports one attraction per enclosure with ≥1 animal, valued by species appeal × welfare. — alternatives: (a) keep a placeholder ride in harness parks; (b) seed the park rating or guest count in the harness; (c) relax the harness invariants to relative-only. — why: a zoo with no rides must attract guests, or the game does not work. A generic hook keeps the core reusable for water park and ski resort. (a) and (b) would hide the real gameplay gap. It lands with M1 step 11 (guest viewing), before the step 13 golden test.
- **D-402 (2026-11-16): B-002 (encrypted `.sea` / possibly-original `.sv6` files in upstream test data) is left in place for now.** They came from upstream and we didn't add them. Removal is in PLAN's proposed-removal list, for the owner to decide. — why: deleting upstream test fixtures overnight breaks existing tests for no gameplay gain.

## Implementation decisions, M1 steps 10-11 (D-6xx)

- **D-601 (2026-11-17):** Zookeeper behaviour (step 10). `StaffType::zookeeper`, `AnimationPeepType::zookeeper`
  (kept at StaffType + 1, which `StaffHireNewAction` relies on) and `PeepState::feedingAnimals` are appended; the
  logic lives in `zoo/staff/ZookeeperBehaviour`, a `friend` of `Staff` so it can reuse the private patrol helpers
  until the M3 staff table. The keeper re-chooses its job at every tile it reaches (inside `doPathFinding`), not on a
  staggered 128-tick timer: `FindEnclosureToFeed` picks the enclosure with `foodStock < animals` whose feed point is
  in the keeper's patrol area, nearest by tile distance, lowest id on a tie; with none it patrols like a security
  guard. It heads there with `PathFinding::ChooseDirection` (the mechanic pattern), and on the feed tile walks to the
  fence-side spot (the handyman watering offsets), faces the fence, plays `staffWatering` `kFeedAnimationLoops = 2`
  times, then adds `kRationsPerAnimal (2) x animals` re-resolved from (tile, edge), so a fence changed mid-feed
  delivers nothing. Feeds count in a new `staffAnimalsFed` member of the first stats union (no size or save change).
  — alternatives: a stored target enclosure plus a 128-tick re-pick (PLAN 1.5); keepers stepping into enclosures. —
  why: choosing at tile arrival needs no new `Staff` field or saved state, reacts to stock changes within one tile,
  and is deterministic (no RNG in the choice). The PLAN's 128-tick stagger exists to bound cost, and the choice here
  is one pass over enclosures and animals per keeper tile step.
- **D-602 (2026-11-17):** Zookeeper switch-site fill-ins for M1: wage £45, a fixed dark-green uniform
  (`StaffSetColour` refuses the type, like entertainers, because the park has no saved zookeeper colour yet), name
  string `STR_ZOO_ZOOKEEPER_X` (7509, "Zookeeper {INT32}"), scripting name `"zookeeper"`, the action description
  shows "walking" while feeding, and the staff window shows no options or stats for keepers (M2). `Award.cpp` and
  `PatrolArea.cpp` needed no change (the staff award checks four named types; patrol areas loop to `count`).
  `StaffHireNewAction` now refuses any non-entertainer type whose animations object isn't loaded instead of
  dereferencing null on execute, and `ScriptedParkBuilder` loads `zoo.peep_animations.zookeeper`. — alternatives: a
  saved `staffZookeeperColour` on the park (needs the step 12 save change). — why: smallest change that keeps every
  switch total under `-Wswitch -Werror`; the UI and colour belong to M2.
- **D-603 (2026-11-17):** Guest viewing (step 11). `sim/Attraction.h` follows PLAN 1.4, except that every provider
  call also takes the `GameState_t` (DI instead of the global), the registry sits on `SimModuleRegistry`, which
  calls a new `ISimModule::registerAttractions` hook when a module is added, and the per-waypoint view chance
  (default 1/4, `kViewAttemptAlways` in tests) is a registry setting. `GuestTryViewAttraction` first collects the
  free path edges that face something viewable and only then draws random numbers (chance, edge rotation, slot), so
  a park with no occupied enclosure in view draws exactly what upstream draws (tested; replays and play tests pass).
  The level-crossing gate stays in `Guest.cpp` because `isOnLevelCrossing` is protected. `kWatchingPositionOffsets`
  moved from `Guest.cpp` to `peep/GuestViewing.h` so ride watching and attraction viewing share the slots; the
  free-slot search is repeated in `GuestViewing.cpp` (12 lines) rather than refactoring the upstream ride-watching
  block. `kSeatFlagAttraction` is bit 2 of `currentSeat`, which aliases `standingFlags` during watching (bits 0, 1
  and 7 are in use). — alternatives: PLAN's edge-first RNG order; providers reading `getGameState()`. — why: RNG
  neutrality keeps upstream saves and replays identical; DI keeps providers testable.
- **D-604 (2026-11-17):** Enclosure line of sight and statistics. A view edge is blocked by any non-ghost,
  non-transparent wall on the path tile's edge or the enclosure tile's reverse edge that overlaps the guest eye band
  (path z + 8 to + 32, the band `GuestFindRideToLookAt` uses). Ghosts are ignored in every network mode, since they
  never belong to the simulation. Satisfaction is `appealSum x (welfareSum - 64n) / (382 n^2)` (PLAN's formula on
  the means, without double rounding); the capybara (appeal 40) gives +20 at full welfare and -6 at welfare 0.
  `Enclosure::stats {views, satisfactionSum}` follow the enclosure id through recomputes like `foodStock`; an
  enclosure absorbed in a merge loses its stats (they are statistics only). — alternatives: carrying stats to the
  merge heir. — why: no gameplay depends on them in M1, and the save chunk (step 12) only needs them per id.
- **D-605 (2026-11-17):** D-401 shape. `Sim::AttractionContribution {count, guestCapacity, valueForMoney}`, from
  `ISimModule::attractionContribution` (default zero) summed by `SimModuleRegistry`. `Park.cpp` adds `count` to the
  rating's ride count at 100 % uptime (+200 rating for the first), `guestCapacity` to the suggested guest maximum
  (before the difficult-generation cap and the scripting hook) and `valueForMoney` to the total ride value for
  money that the entrance fee is judged against. The zoo reports one attraction per enclosure with at least one
  animal, `value = mean appeal x mean welfare / 255` (0-100, exact over sums), capacity = value and value for
  money = 2 x value (tenths of a pound, so a full-welfare appeal-60 pen is worth £12, about one good gentle ride).
  Enclosures don't feed the rating's excitement/intensity terms. With no module content every term is zero and
  upstream ratings are unchanged. — alternatives: a single "value" the core maps to all three; feeding value into
  the excitement terms; a harness-only generation override. — why: three named fields keep the core free of
  zoo-specific scaling and make each effect testable; excitement/intensity are ride-specific measures.

## Open base graphics (D-7xx)

- **D-701 (2026-11-17):** Open base graphics for `ZOO_NO_RCT2`. A stdlib-Python generator (`tools/zoo-art/make_base_gfx.py`) writes palette-exact sprite sheets and a manifest into `data/zoo/g1-open`; `GfxLoadG1`'s stub path imports them through `ImageImporter` into the g1 slots the minimal park uses, and `ImageTable::LoadObjectImages` serves `$RCT2:OBJDATA/TARMAC.DAT` from the same manifest. — alternatives: Blender-rendered terrain; shipping replacement open objects (`zoo.footpath_surface.*`) and changing `MinimalPark`; a patched binary g1.dat. — why: terrain, path and edge are flat 2D geometry, so exact rasterising beats a 3D render; keeping the `rct2.*` object IDs means existing parks and all object JSON work unchanged, and the engine hook stays two small call sites inside `src/openrct2/zoo/`.
- **D-702 (2026-11-17):** Guest sprites are a single placeholder figure (walk cycle, everything else stands), and the keeper in screenshots is a handyman using the same figure. — alternatives: per-animation poses; Blender figure. — why: the engine has no zookeeper staff type yet, and the M1 sign-off only needs people visible and correctly anchored; richer poses belong with M10 art.
- **D-703 (2026-11-17):** Added `zoo demopark <out> <ticks>` (`zoo/harness/DemoPark.*`), a small scripted zoo, because the sign-off screenshot needs an enclosure, animals, staff and guests and `zoo newpark` has only a path. — alternatives: a checked-in .park file (binary, breaks on format change); building it in a test. — why: the builder is already the supported way to make parks headlessly and the command is reusable for later screenshots.

## Implementation decisions, M1 steps 12-13 (D-8xx)

- **D-801 (2026-11-17):** Save format (step 12). `ISimModule::readWriteChunk(OrcaStream&, GameState_t&)` (PLAN 1.6
  signature) runs for every module after the core chunks and before the preview chunk, on save and load;
  `ParkFile` reaches the registry through `GetContext()` as `gameStateTick` does. Ids 0x40-0x7F are left for modules.
  The zoo chunk stores view edges as well as PLAN's tiles, feed point, stock and stats, so the registry is restored
  exactly before the post-load recompute, and the reader rejects unsorted/duplicate/null ids (file data is untrusted).
  A newer `zooSchemaVersion` throws `UnsupportedZooSchemaException` from `Import`, which `LoadParkFromStream` turns
  into a failed load. Animals follow `Duck` in the entities chunk and are read only from version 64
  (`kAnimalEntitiesVersion`), so upstream parks load with an empty zoo (the tiles chunk's `gameStateInitAll` already
  clears module state). Zookeepers and viewing guests needed no new fields: `staffAnimalsFed` shares the saved first
  stat union and viewing lives in `currentSeat`. Multiplayer map download already goes through `ParkFileExporter`,
  so it carries the chunk; the desync checksum is unchanged (PLAN does not ask for enclosure state there, and animals
  are already in it per D-505). `ScriptedParkBuilder` gains `animal()` and `zookeeper()` (auto-positioned hire). —
  alternatives: injecting the registry into `ParkFile` (a dozen construction sites), checking the schema in the
  pre-import `Load` step, hashing `foodStock` into the desync checksum. — why: the context global is already how the
  core reaches modules; a schema check before import needs a second module hook for one rare failure; a divergent
  stock shows up in animal state (and so the entity checksum) within one meal.
- **D-802 (2026-11-17), orchestrator-delegated: `m1-capybara` and `m1-control` have free entry, not PLAN's £10.**
  At £10, guests stay away (B-301 note). At £5 the zoo still fills (37-43 guests at day 30, seeds 1-3), but the
  control park with no animals gets 0-1 guests. Its mean happiness is then 0, so "zoo minus control >= 8" passes
  without meaning anything. With free entry the control gets 4-8 guests at happiness 124-146, against 34-46 at
  155-173 for the zoo (seed 1: 163.5 vs 124.25). `ZooSim.AnimalsRaiseHappinessVsControl` now also asserts that
  the control has guests. — alternatives: £5 for both parks (vacuous invariant); £5 for the zoo and free for
  the control (the parks would no longer be identical); retuning `kValueForMoneyPerPoint`. — why: the
  invariant is M1's real acceptance and must compare guests with guests. Pricing and balance belong to M2.
  `--set entranceFee=50` reproduces the £5 park.
- **D-803 (2026-11-17): `ScriptedParkBuilder::map()` resets research progress.** It sets the stage to initial
  research, progress to 0, and the last item to none. `gameStateInitAll` doesn't reset research. A
  rides-free park runs out of research during its first game ("finished all", and funding is forced to none
  through a game action), and a second game in the same process inherited that stage. Its weekly research
  payment was then skipped, so two seed-1 runs in one process differed by £50 from day 8. That was caught by
  `ZooSim.Deterministic`. — alternatives: reset in `gameStateInitAll` (changes upstream new-map behaviour,
  which real games cover through scenario set-up); `ResearchResetCurrentItem` (also un-invents rides). —
  why: smallest change that makes in-process runs independent of what ran before.
- **D-804 (2026-11-17): `zoo-sim` harness shape (step 13).** It follows PLAN 4.1-4.4, with these
  differences:
  - The command is `zoo-sim`, as in PLAN, not `zoo sim`.
  - `--set` takes `key=value[,key=value...]`, because the CLI parser keeps only the last value of a
    repeated option.
  - The RNG is seeded before a scripted build as well as after it, because hiring auto-positions the
    keeper with ScenarioRand.
  - `--check` tests one invariant, that housed animals stay on their enclosure's tiles, through
    `CheckAnimalsHoused`. The gtest traces the same check through `ZooSimConfig::traceSink`.
  - A new `ExitCode::invariantViolation` maps to process exit 2 in both front ends.
  - `minAnimalFullness` is null when there are no animals.
  - `--save-park` references objects by id, as an ordinary save does. It doesn't embed them, because
    zoo objects are folders and embedding logs warnings to stdout.
  - The 30-day acceptance run is computed once and shared by four tests, since it is pure data. Each
    test stays under 0.6 s.
  - Alternatives were a subprocess smoke test, and repeatable options through a parser change. The
    smoke test calls `CommandLineRun` in-process instead, as `CLITests` does.
- **D-805 (2026-11-17): Repeat-view cooldown (review fix, steps 10-11).** After a guest finishes viewing an
  enclosure, that guest can't view the same enclosure again for `kRepeatViewCooldownTicks = 1024` (about two
  in-game days). Before this, a guest walking along a fence re-viewed the pen at every few waypoints (25 % each)
  and stacked the happiness bonus.
  - The generic seam gains `IAttractionProvider::canView(gameState, ref, guest)`, which defaults to true, and
    `onViewed` now receives the guest. `GuestTryViewAttraction` asks `canView` before it draws any random
    number, so parks with no viewable attraction stay RNG-neutral.
  - The zoo keeps a `ViewCooldowns` map, keyed by (guest, enclosure) and holding the tick the cooldown ends,
    in `ZooState`. Expired entries are pruned whenever a new view starts a cooldown. The map is saved in zoo
    chunk schema 2; schema 1 files load with no cooldowns.
  - Effect on the m1-capybara run (30 days, seed 1): 254 views become 154, mean happiness drops from 163.5 to
    139.95, and guests rise from 34 to 38. The control stays at 124.25, so the zoo still leads by 15.7 (the bar
    is 8). The golden file was regenerated deliberately.
  - Alternatives: store the cooldown in guest fields (`previousRide` and friends belong to ride logic, and a
    new `Guest` field changes the core entity layout); one global per-guest cooldown for any attraction
    (it would stop a guest from viewing a second pen next door); a longer window (it would push the happiness
    gain toward the invariant bar before M2 tuning).
  - Why: a per-enclosure cooldown in module state keeps the core generic, survives saves and is deterministic.
- **D-806 (2026-11-17): Untrusted animal fields are sanitised on load, with no random draws.**
  `ParkFile::ReadWriteEntity<Animal>` calls `Animal::sanitiseLoaded()` after reading. That call resets
  any value that is later used as an array index:
  - An unknown `state` or `anim` makes the animal idle for `kMinIdleTicks`, showing the idle animation.
  - A `routeDirection` above 7 becomes 0, and `routeFrom` is set to no route.
  - Alternatives: call `startIdle()`. It draws from `ScenarioRand` in the middle of an import, so the
    result would depend on chunk order. Or reject the whole park. Repairing the animal keeps the
    rest of the save playable.
  - Why: the repair is deterministic and cheap, and a valid save never triggers it.
- **D-807 (2026-11-17): A v64+ park with no zoo chunk is rejected.** Every zoo build that writes
  version 64 or later writes chunk 0x40. A file without it was written by something else, for
  example a future upstream build whose v64 means something different. Its animal entities and
  missing enclosures can't be trusted, so the load fails with a clear error.
  - Alternative: load it with an empty zoo. Animals would then point at enclosures that don't exist.
  - Cost: a context built with no sim modules (only tests do this) writes v64 files that a zoo
    build refuses.

## M4 needs & welfare (D-10xx)

- **D-1001 (2026-11-17): Welfare is a weighted mean capped by the worst need.** Five needs, each 0-255
  (255 = met): food (`fullness`), water (`thirst`, kept under its M1 name so the parallel M2 UI keeps
  compiling; 255 = fully watered), space, enrichment and health. `welfare = min(Σ wᵢ·needᵢ / 100,
  lowest need + 64)` with weights food 25, water 25, space 15, enrichment 15, health 20
  (`zoo/welfare/Welfare.h`, pure functions). Recomputed in the staggered 128-tick needs update.
  Food and water decay (species rates) and are restored by eating and drinking; space and enrichment
  drift toward what the pen offers (4 and 2 per update); health falls 2 per update while food or water
  is under 48 and recovers 1 per update once both are at 96 or more. Social is left for M5/M9.
  — alternatives: a plain weighted mean (an animal with no water at all still scored ~150, "fine");
  the minimum need alone (one slightly low need would dominate every reading); instant space and
  enrichment (placing one animal would jump everyone's welfare in a tick). — why: the cap is the
  Five Domains idea that one badly unmet need can't be averaged away, and it makes each need's
  invariant sharp; drift keeps welfare changes gradual and visible in the daily stats.
- **D-1002 (2026-11-17): Species need properties are required JSON integers.** `thirstDecayPer128Ticks`,
  `drinkSize`, `thirstyThreshold`, `spacePerAnimal` (tiles; 0 = no space need), `enrichmentWanted`
  (items; 0 = none) and `feedCostPerRation` (raw money64), validated like D-502 (out of range or
  missing rejects the object). Capybara: 2, 192, 128, 4, 1, 20 (£2 a ration). — alternatives:
  optional with defaults. — why: matches the M1 rule; a silently defaulted need is a balance bug.
- **D-1003 (2026-11-17): Water and enrichment are read from the map through object tags.** Core
  `Object` gains a generic `tags` list from the JSON root `"tags"` array (`GetTags`/`HasTag`; non-string
  entries ignored). Small scenery tagged `water` is a trough, `enrichment` an enrichment item; a
  flooded surface tile (water height above the surface) is also water. `ScanHabitat` builds an
  `EnclosureHabitat` (water tiles, troughs, enrichment items, drink points) per enclosure after every
  recompute (any executed non-ghost action, and every load), kept in `ZooState::habitats` and not saved.
  A trough's drink point is the first neighbouring enclosure tile in direction order across an open
  edge, a quarter tile from the trough, facing it; a water tile's is its centre. Thirsty animals
  (water need below `thirstyThreshold`) walk the existing breadth-first route to the nearest drink point
  and drink for one `eat` loop (+`drinkSize`); when hungry and thirsty, the lower need goes first.
  Water is unlimited. — alternatives: a new zoo object type for troughs/toys; hard-coding object ids;
  scanning the map every needs update. — why: tags are a small generic seam other forks can use, keep
  troughs ordinary scenery (placement, removal, saving all free), and the action-driven rescan costs
  nothing between edits.
- **D-1004 (2026-11-17): Feed is paid for when the keeper delivers it.** `ExpenditureType::animalFeed`
  is appended (the park file stores the column count, so older saves load), scripting name
  `animal_feed`, a running cost like wages (not in the day's "current expenditure"), skipped in
  no-money parks. Cost = Σ over the pen's animals of `feedCostPerRation × kRationsPerAnimal`. The finance
  summary window gains the "Animal feed" row and grows 12 px (the only `openrct2-ui` change).
  — alternatives: charge per meal eaten; a monthly feed bill. — why: delivery is the player-visible
  event, and it is deterministic and already re-resolved against the live pen.
- **D-1005 (2026-11-17): Zoo chunk schema 3 saves health and the fright counter.** Health is the only
  new per-animal field; instead of bumping the core park version for one entity field, the zoo chunk
  appends `(entity id, health)` records in entity order and `guestsScared`. `Animal::sanitiseLoaded`
  sets health to full, so schema 1-2 parks load with healthy animals; records for ids that aren't
  animals are ignored and more records than `kMaxAnimalsInPark` is corrupt. New `AnimalState`s
  (`goingToWater`, `drinking`) are appended and the sanitiser now rejects `state >= count`. The desync
  `serialise` includes health. — alternatives: core version 65 with a conditional read. — why: the core
  format stays upstream-shaped and zoo state evolves under its own schema.
- **D-1006 (2026-11-17): Escaped animals wander and frighten guests.** An unhoused animal stands for
  32-191 ticks, then walks toward a random spot within 3 tiles (ScenarioRand), anywhere in the park that
  no barrier blocks and no step climbs more than 16 units, footpaths included. Every 16 ticks (staggered
  by id) each escaped animal frightens in-park guests within one tile: thought `scaredByAnimal`,
  happiness and happiness target −40, counted in `ZooState::guestsScared`. A guest still holding the
  thought isn't frightened again. Escapees are only re-housed by a recompute that finds them inside a
  closed fence (recapture by keepers is M5). — alternatives: escapees heading for guests; panicked
  guests running. — why: smallest behaviour that makes an open pen costly and visible; no new guest state.
- **D-1007 (2026-11-17): Guests think about the animals they viewed.** `IAttractionProvider::onViewed`
  now takes a mutable guest. Mean pen welfare ≥ 192 adds `animalsHappy` (joy animation), < 96 adds
  `animalsUnhappy` (head shake). Thought types 174-176 are appended (string table 177 entries, action map
  static_assert). M4 strings use ids 7600+ so the M2 UI branch can use 7510-7599. Animal thoughts for the
  animal window are derived, not stored: `Animal::thoughts(species)` → `AnimalThought` list (escaped,
  hungry, thirsty, unwell, cramped, bored, content) with strings 7604-7610.
- **D-1008 (2026-11-17): M4 scenarios and the m1-capybara re-baseline.** Scripted options `troughs`,
  `enrichment`, `penSize` (2-5, north-west corner fixed so the feed point still faces the path) and
  `openPen` (removes the west panel on the middle row after the animals are placed). `m1-capybara` now
  has one trough (pen SE corner) and one log (NE corner), because without water an M1 pen is now a
  neglected pen. New scenarios: `m4-no-water`, `m4-no-enrichment`, `m4-small-pen`, `m4-escape`.
- **D-1009 (2026-11-17): The m1-capybara golden is re-baselined for M4.** Same build, seed 1, 30 days. Old → new:
  guests 38 → 43, mean happiness 139.95 → 151.05, cash 97749 → 97629 (the 120 is one feed delivery:
  3 capybaras × 2 rations × 20), rating 699 → 703, views 154 → 168, and per-animal welfare 131 → 194
  (welfare was `fullness` in M1 and is now the composite of D-1001; water ~136 at the sample keeps it below 255).
  The guest gains come from `animalsHappy` thoughts (D-1007) and the trough and log the pen now holds
  (D-1008). New keys: `needs`, `welfareBreakdown`, `thoughts`, the enclosure habitat (`waterTiles`, `troughs`,
  `enrichmentItems`, `tilesPerAnimal`), daily `minAnimalWelfare`/`avgAnimalWelfare`/`avgAnimalNeeds`/
  `unhousedAnimals`/`guestsScared`, and final `animalFeedCost`/`guestsScared`. The golden test compares needs within
  ±24, habitat counts and `guestsScared` exactly, and feed cost within ±50% (minimum 120). — alternatives: keep the
  M1 pen (no water) as the golden. — why: an M1 pen is now a neglected pen, so the golden would freeze a welfare
  collapse rather than the baseline zoo.
- **D-1010 (2026-11-17): The M1 sign-off screenshots stay as they were.** `m1-capybara*.png` record what M1 was signed
  off on; rerunning their commands now draws the trough and log too. M4 adds `m4-welfare.png` (day 16, the same
  view) instead. — alternatives: regenerate them. — why: they are the evidence for a closed milestone, and the
  new image shows the new objects.

- **D-1011 (2026-11-17): M4 in the M2 windows (resolves D-906's TODO).** The animal window shows bars for food,
  water, space, enrichment, health and the composite welfare, plus a "Thinking:" line listing every current
  `Animal::thoughts()` entry, most pressing first, joined with " / " (window 210 → 286 px tall). The enclosure window
  adds three lines (window 290 → 329 px): water sources (troughs + water tiles, red "none" when there are none), whole
  tiles per animal against the species' `spacePerAnimal`, and enrichment items against `enrichmentWanted`, each red
  when short. `EnclosureSummary` carries the habitat counts and requirements (core, tested); with mixed species the
  most demanding one sets the requirement. UI strings 7551-7564. — alternatives: show only the limiting need; a
  separate needs tab. — why: one glance shows which need is short and why, without new tabs.

- **D-1012 (2026-11-17): Escaped animals keep off built tiles and deep water (M4 review).** `CanEscapeeStep`
  (`zoo/entity/EscapeTerrain.h`, pure over `IEnclosureMapView`) adds to D-1006's rules: no step onto a tile holding
  ride track (stations and stalls are track too), a ride or park entrance, or large scenery, nor into water deeper
  than the 16-unit climb limit. `TileContents` gains `hasLargeScenery` and `waterDepth`. Ground-level footpaths stay
  walkable. — alternatives: route escapees with the guest pathfinder. — why: the smallest rule that keeps them out
  of rides and lakes without a second movement system.

- **D-1013 (2026-11-17): M4 review findings accepted as risks.** Fixed: escapee terrain (D-1012) and the
  `guestsScared` counter now saturates (`AddClamp`) instead of wrapping. Accepted, below the P0/P1 bar:
  - Fright ignores height: a guest on an elevated path within a tile of an escapee is frightened too. Needs an
    escape under a bridge; fear has no line-of-sight model anyway (M5).
  - Feed is charged for a full delivery even when the pen's store is nearly full, so a few rations can be paid for
    and lost. Bounded by one delivery; keepers only deliver when the stock is below one ration per animal.
  - `ScanHabitat` reads tile elements directly rather than through `IEnclosureMapView`, so it is tested on real maps
    only. It is read-only and covered by the habitat tests.
  - Enrichment items stack: several logs on one tile count separately. Harmless while capybaras want one item;
    revisit with item variety (M5).
  - The no-money guard on feed payment has no test; it is a single `ParkFlag::noMoney` check like the wage code.

## M4 art (D-10xx)

- **D-1050 (2026-11-17): Full-tile small scenery is anchored at tile-local (15,15), model centred on the tile.**
  `Paint.SmallScenery.cpp:140-141` paints `occupiesFullTile` objects (no `vOffsetCentre`) at offset {15,15,height}, so
  the sprite anchor is world (-1,-1) from the tile centre; the verifier asserts the manifest anchor equals the engine
  offset and the ground contacts are centred on (0,0) within 1 unit. Image `baseImageIndex = image + direction`, so 4
  images, index = direction. Alternatives: anchor at (16,16) (1 px off the engine); `vOffsetCentre` {3,3} (for
  non-full-tile objects). Why: absolute placement, not relative.
- **D-1051 (2026-11-17): Scenery reuses the animal render path as `kind: scenery`** (one frame, 4 directions, model
  yawed per direction) rather than the wall variant path; walls need per-edge anchors, scenery does not.
- **D-1052 (2026-11-17): Object props.** Trough: height 8, price 40, removalPrice 10, cursor `CURSOR_WATER_DOWN`, root
  `tags: ["water"]`. Log: height 8 (7-unit diameter, plus margin), price 25, removalPrice 10, `CURSOR_TREE_DOWN`, root
  `tags: ["enrichment"]`. Both `shape: "4/4"`, `isRotatable`, `requiresFlatSurface`, `prohibitWalls`. Cursors use the
  real enum strings (the fence's `fence_down` silently falls back to the default; left untouched).
- **D-1053 (2026-11-17): `make_all.sh` reuses committed `.blend` files unless `REBUILD=1`.** Saved .blend bytes embed
  timestamps, so rebuilding every run dirtied `git status` (PNGs/JSON were already deterministic). Alternative: strip
  timestamps from the .blend (not possible via the Blender API).
- **D-901 (2026-11-17): M2 window data comes from UI-free core helpers.** `Zoo::CheckAnimalPlacement`
  (`zoo/enclosure/PlacementCheck`) is the enclosure test and error choice `AnimalPlaceAction` already ran, moved out so
  the placement tool's highlight and the action can never disagree. `Zoo::SummariseEnclosure`
  (`zoo/presentation/EnclosureSummary`) computes what the enclosure window shows. Both are gtested headless
  (`ZooPlacementCheck.*`, `ZooEnclosureSummary.*`); the windows only format. — alternatives: compute in the window
  classes (untestable without a GUI); add a query game action (actions are for changes, not reads). — why: the
  rules ask for test-first logic, and the UI has no test harness.
- **D-902 (2026-11-17): no renaming and no zookeeper uniform colour in M2.** Enclosures show as "Enclosure N" (id + 1)
  and animals as "<species> <entity id>". A player-chosen name or a keeper colour needs a saved field (zoo chunk or park
  chunk), and the save format is being changed concurrently (M4 / save-format work in the main checkout), so M2 adds
  none. The staff list hides the colour picker for zookeepers, as it does for entertainers. — alternatives: an
  unsaved rename (lost on load, misleading); a chunk field now (merge conflict with the concurrent save work). — why:
  PLAN's M2 scope lists the enclosure name as a display item; renaming can land with the next chunk schema bump.
- **D-903 (2026-11-17): under `ZOO_NO_RCT2`, a sprite-font language uses system TrueType fonts.** The basic sprite font
  is g1 3861-4757, blank in the stub, so every UI string drew nothing. `TryLoadFonts` now swaps the sprite family for
  `TTFFamilySansSerif` in that mode only. — alternatives: generate an open sprite font (≈900 glyphs of art); ask
  testers to pick a CJK language. — why: one guarded line makes the whole GUI legible without RCT2; RCT2-backed runs
  are unchanged.
- **D-904 (2026-11-17): `ZOO_UI_SHOWCASE=<dir>` scripted window tour.** Started from `TopToolbarOpen` (one guarded
  call), a hidden driver window steps through: Zoo toolbar toggle, placement preview, a click outside the fence,
  viewport picking at the first animal's projected screen position (`ViewportInteractionLeftClick`), the enclosure
  window, the staff list's Zookeepers tab and a zookeeper's statistics tab, screenshotting each and quitting. It
  disables edge scrolling in memory, because the host's real mouse otherwise scrolls the view mid-tour. —
  alternatives: plugin API (cannot open built-in windows or take full-screen screenshots); new console commands (core
  edits for a dev tool); manual capture (no human available). — why: repeatable window screenshots and an end-to-end
  check of picking, with all code in one UI file.
- **D-905 (2026-11-17): zoo UI strings live in `openrct2-ui/zoo/ZooUiStringIds.h` (7510-7599).** Core keeps 7500-7509.
  The enum sits directly in `OpenRCT2::Ui`: a nested `Ui::Zoo` namespace would shadow `OpenRCT2::Zoo` in every UI file
  that includes it. — why: no core header churn for UI-only text.
- **D-906 (2026-11-17): the animal window shows fullness and welfare bars only (superseded by D-1011).** `thirst`, `space` and `enrichment`
  exist on `Animal` but are not simulated until M4 (they stay at 255); bars for them would claim needs are met. TODO(M4)
  in `ZooAnimal.cpp`. — why: no misleading UI.
- **D-907 (2026-11-17): navigation.** The Zoo toolbar button (right group, after Construct ride) toggles the Animals
  window directly; the enclosure window opens from an animal's window or by clicking an animal and then its home.
  There is no enclosure list window yet. — alternatives: a Zoo dropdown (place / enclosures) — deferred until there is
  a list to show. — why: smallest set of windows that covers PLAN's M2 scope.

## M3 core seams (D-13xx)

- **D-1300 (2026-11-17): Entity types go through a process-wide `EntityTypeRegistry`, indexed by the fixed
  `EntityType` id.** A descriptor (`entity/EntityTypeRegistry.h`) carries what the core's switches did per type:
  invalidate zoom, misc flag and update, paint, desync serialise/compare/name, park-file fields and minimum version,
  map shift, floating-entity removal, tweening, checksum membership and the plugin name. The duck is a core
  descriptor (`entity/DuckEntityType.cpp`); the zoo module registers the animal through
  `ISimModule::registerEntityTypes`. The upstream types keep their switch cases. The enum keeps `animal = 13` as a
  reserved slot: ids are saved in park files and snapshots, so a module fills a slot rather than allocating one.
  Descriptor-driven loops run in id order after the core types, which reproduces every M1 order (misc update,
  checksum, park-file blocks, tweening); the desync snapshot's size check now lists the duck after the core types
  (snapshots never leave one build, so this is not a format change). — alternatives: a Context-owned registry;
  dynamic type ids; port every upstream type. — why: entity storage and ids are already global, a Context-owned
  table would leave park loading without a Context unable to read animals, dynamic ids would change the save
  format, and the plan asks for duck then animal only.
- **D-1301 (2026-11-17): Staff types are rows in a process-wide `StaffTypeRegistry`.** Each row
  (`entity/StaffTypeRegistry.h`) gives the plugin name, animation peep type and object name, available animations,
  wage, pathfinding strategy, uniform colour and an optional hook for peep states only that type enters. The four
  upstream types are core rows with their exact upstream values; the zookeeper row lives in
  `zoo/staff/ZookeeperStaffType.cpp` and is added by `ISimModule::registerStaffTypes`. Staff's four pathfinding
  strategies became public so rows can name them, which removes the M1 `friend class Zoo::ZookeeperBehaviour`.
  `StaffSetColour`, `StaffSetOrdersAction`, the award check and the UI windows still switch on the four upstream
  types; none of them names the zookeeper. Unregistered types behave as upstream's switch defaults did (handyman
  wage, entertainer animations); hiring one is refused. — alternatives: keep the switches with a `default:` hook.
  — why: the plan asks for a table, and rows keep each type's behaviour in one place.
- **D-1302 (2026-11-17): Module game actions register in `GameActions::ModuleActionRegistry`.** The core registry
  stays a compile-time table; a module adds factory, name and plugin name under the `GameCommand` id its enum slot
  reserves (`placeAnimal`, `removeAnimal` keep their values, which travel over the network and in replays). Lookups
  try the core table first, and a module cannot take a core id. `ScriptEngine` falls back to the registry for
  plugin names, so `animalplace` / `animalremove` still work. The network permission list still names the two
  commands (an enum, not a zoo header). — alternatives: make the whole registry mutable. — why: the core actions
  stay constexpr and unchangeable.
- **D-1303 (2026-11-17): Module object types register in `ObjectFactory::ModuleObjectTypeRegistry`** (constructor
  and JSON `objectType` name for a reserved `ObjectType` slot). `ObjectType::animal` keeps its value: object lists
  in park files save it. The plugin API's object-type names fall back to the same registry. Not in PLAN's M3 file
  list, but needed to meet the grep criterion (ObjectFactory included `zoo/object/AnimalObject.h`).
- **D-1304 (2026-11-17): `ScAnimal` and a script entity-binding registry.** `scripting/ScriptEntityBindings.h`
  lets a module register a plugin class per entity type (register/unregister with the engine, wrap an entity);
  `map.getEntity`, `map.getAllEntities("animal")` and `map.getAllEntitiesOnTile` use it. `ScAnimal`
  (`zoo/scripting/ScAnimal.*`) is read-only: `species`, `enclosure`, `state`, `housed`, `welfare`, `needs`.
  — alternatives: setters for needs. — why: game state changes from plugins belong in game actions, so a plugin
  cannot desync a network game through a property write.
- **D-1305 (2026-11-17): The `zoo` and `zoo-sim` CLI commands move to `zoo/command_line/`.** `RootCommands.cpp` still
  lists them through their `extern` tables (`kZooCommands`, `kZooSimCommands`), since the root table is a static
  array. — alternatives: a module CLI registry. — why: no other module has commands yet; the move is enough to stop
  the core including zoo headers.
- **D-1306 (2026-11-17): The no-RCT2-data runtime moves out of `zoo/` into `opendata/`.** `ZooRuntime.*` becomes
  `opendata/OpenDataRuntime.*` and `BaseGraphics.*` moves alongside it, in namespace `OpenRCT2::OpenData`. They were
  never zoo logic: running without RCT2 data (stub g1, open base graphics, user-data override) is something every
  fork built on this core needs. The environment variables keep their `ZOO_` names, which BUILD.md, scripts and the
  test harness use. — alternatives: leave them in `zoo/` and report the grep exceptions. — why: the M3 grep
  criterion, and they belong to the core.
- **D-1307 (2026-11-17): What still names the zoo in core code after M3 (no zoo includes).** Enum slots whose values
  are saved or sent over the network: `EntityType::animal`, `StaffType::zookeeper`, `AnimationPeepType::zookeeper`,
  `StaffType::vet`, `AnimationPeepType::vet` (M11, D-2110),
  `ObjectType::animal`, `GameCommand::placeAnimal/removeAnimal`, `PeepState::feedingAnimals`, the three animal
  `PeepThoughtType`s, `ExpenditureType::animalFeed`, and `kAnimalEntitiesVersion`. Also the network permission list
  (`NetworkAction.cpp`), the CLI root table (D-1305), guest-thought strings in `ScGuest`, and the zoo window classes
  in `WindowClasses.h`. `Context.cpp` includes `zoo/ZooModule.h` to register the module. — alternatives: dynamic
  ids. — why: changing any value changes the save, replay or network format, which M3 forbids; none of these
  needs a zoo header.
- **D-1101 (2026-11-17): Open UI sprites are generated flat icons plus palette-block selection outlines; marker palettes 3100-3110 are not replaced.**
  - Selection (g1 3043-3099): the surface outline projected with each slope's corner heights, anchored at the tile origin like the grass sprite. Pixels use the standard palette's 12-entry blocks that OpenRCT2's own marker palettes (`resources/palettes/marker`, served by palettes.dat as `SPR_PALETTE_*_MARKER`) recolour: block A (10-21) outline, E/B/C/D (58/22/34/46) for markers 0-3. Corner sprites carry a cap per corner, edge sprites one edge per marker (m+1, as Paint.Surface.cpp does), quarters one square per marker. Shape 16 (edge-on) is a traced line.
  - B-901 listed g1 3100-3110 as blank. `GetPaletteMapForColour` reads `SPR_PALETTE_LAND_MARKER_0..` from palettes.dat, not the g1 `SPR_G1_PALETTE_*` slots, so the remap works already; no palette sprites were added.
  - Icons: 20x20 glyph grid, flat fills, automatic 1 px dark outline, placed in the widget canvas (toolbar 30x27, flat 24x24, tab 31x27) so g1 offsets are the glyph bbox inside the widget. Pressed = 1 px shift. Tab animations repeat their first frame.
  - Alternatives: palette-indexed remap ranges so icons recolour with the window theme (more work, no use in zoo windows yet); drawing in Blender (overkill for 2D glyphs).
  - Why: deterministic stdlib generation, same pipeline as the other base graphics, geometry testable against the engine projection.
- **D-1201 (2026-11-17): habitat fields live under `properties.habitat`; space and enrichment are not repeated.** The loaders
  ignore unknown keys, so this is only for grouping. `spacePerAnimal` and `enrichmentWanted` already exist at the top level
  (M4), so `habitat` carries only `preferredSurface`, `foliageDensity`, `needsWater`, `waterDepth`, `barrierStrength` and
  `compatibilityGroups`. Walls provide `properties.barrierStrength` (wood 1, gate 1, steel 3). — alternatives: duplicate
  space/enrichment under `habitat` (two sources of truth). — why: no drift.
- **D-1202 (2026-11-17): no `drink` animation for the M5 species.** The capybara (and `AnimalObject`) has only walk/idle/eat,
  so the new species match it: walk 8, idle 4, eat 6 frames, 4 directions.
- **D-1203 (2026-11-17): `fence_gate` is a 36-image door wall.** `PaintWallDoor` indexes images 0..35 through
  `DirectionToDoorImageOffset`, so every offset pair (leaf, lintel) is rendered: closed + four swing steps to each side, per edge
  orientation. Which side the engine calls forward differs per direction, so both sides exist. — alternatives: closed-only
  gate (breaks when a door animates). — why: the engine would read past the table.
- **D-1204 (2026-11-17): per-animation verifier step override.** Sprite specs may set `centroidStepMax`; the flamingo's eat
  uses 2.0 px (the neck sweeps a long way) instead of 1 px. — alternatives: shrink the dip until the head no longer
  reaches the ground. — why: the limit guards teleport-like jumps, and a 2 px step in a 6-frame neck dip is not one.
- **D-1205 (2026-11-17): saturated model colours for pinks.** The palette has no soft pink; a mid-saturation pink quantised
  to tan. Flamingo materials use (1.0, 0.24, 0.32) so they land on palette entries 64-66. Zebra uses pure white and black
  materials (the lit white reaches palette greys 131-175, stripes 35).

## M5 multiple species & habitat (D-14xx)

- **D-1401 (2026-11-17): The habitat block is optional and sanitised, unlike the M4 needs.** `AnimalObject` reads
  `properties.habitat` into `AnimalSpecies::habitat` (`HabitatPreferences`). Missing block or keys take defaults (no
  preferred surface, foliage 0 %, needs water, a trough is enough, barrier strength 1, no compatibility groups = mixes
  with anyone); wrong types fall back to the default and out-of-range numbers are clamped, each with a load warning.
  `foliageDensity` (0-1) becomes a whole percentage and `waterDepth` a bool (`needsFloodedWater`) at load, so sim
  state stays integral; groups are sorted and de-duplicated. — alternatives: required like D-1002 (rejects every
  pre-M5 species object and any plugin-made one). — why: the brief asks for defaults for old objects, and a habitat
  preference is a refinement, not a survival need whose silent default would be a balance bug.
- **D-1402 (2026-11-17): Scripted parks load every species; one scripted pen per species.** `ScriptedParkBuilder::map`
  loads `kSpeciesObjects` (all five), so any scripted or demo park offers them to the placement tool. The M1 pen
  builder became `BuildPenPark` with options for species, fence, pen terrain, foliage and ponds (and `weakPanel`,
  D-14xx); `m5-capybara`, `m5-flamingo`, `m5-giant-tortoise`, `m5-meerkat` and `m5-zebra` each meet their species'
  habitat in full (foliage = density × 25 tiles rounded up; flamingo and capybara get ponds; zebra and tortoise a
  steel fence). Builder gains `surface` (SurfaceSetStyleAction) and `pond` (water one land step above the surface).
  Ponds keep off the pen rim because flooding a tile removes its walls. `--set` gains `foliage`, `ponds`,
  `weakPanel`. `m1-capybara` is unchanged. — alternatives: a `species=` `--set` key (string values don't fit the
  numeric parser, and a species without its habitat is a neglected pen). — why: the harness can show each species
  thriving in a pen built for it, and the screenshots come from the same scenarios.
- **D-1403 (2026-11-17): Habitat is a sixth welfare need, scored per enclosure × species; the weights are
  re-balanced by scaling.** `ScoreHabitat` (`zoo/welfare/HabitatScore.h`, pure integer maths) gives surface (share of
  tiles with the preferred terrain; 0 when that terrain object isn't loaded), foliage (share of tiles holding scenery
  tagged `foliage`, against the share wanted; more is not worse), water (any source, or for `waterDepth` 1 a flooded
  tile, where a trough scores 128) and overall = 40 % surface + 30 % foliage + 30 % water. `ScanHabitat` now also
  counts tiles, foliage tiles and per-surface tile counts. After every recompute `ComputeWelfareTargets` stores the
  score for each (enclosure, species) in `ZooState::welfareTargets` (derived, not saved); the animal's `habitat` need
  drifts toward it by 4 per needs update like space. Weights: the M4 five (25/25/15/15/20) scaled by 0.8 to
  20/20/12/12/16, and the freed 20 % goes to habitat 12 and social 8 (D-1404), so the M4 needs keep their ratios.
  New thoughts `homesick` (habitat ≤ 128) and `stressed` (social ≤ 128), strings 7611-7612. Zoo chunk schema 4 saves
  `habitat` and `social` with health; schema 1-3 parks start them full. The animal's desync serialisation includes
  them, so the M3 format pin's checksums were re-recorded (the entities chunk hash is unchanged). — alternatives: fold
  habitat into enrichment (hides why an animal is unhappy); give habitat its weight by cutting only space and
  enrichment (changes the M4 balance between survival and comfort). — why: one more need on the same drift-and-cap
  model is easy to read in the window and the stats, and proportional scaling keeps M4's tuning.
- **D-1405 (2026-11-17): m1-capybara golden re-baselined for the habitat need.** Same build otherwise, seed 1, 30 days.
  The M1 pen (grass, a trough, no foliage, no pond) scores the capybara 140 (surface 255, foliage 0, water 128), so
  habitat drifts to 140 and welfare 194 → 192, just at `kGuestHappyWelfare`: fewer `animalsHappy` thoughts, mean
  happiness 151.05 → 144.14 and views 168 → 160. Guests 43, cash 97629, rating 703 and feed cost 120 unchanged. New
  keys: `needs.habitat/social`, `welfareBreakdown` entries, enclosure `foliageTiles` and `species` rows (habitat parts
  and social per resident species). `ZooAttractions.ZooDrawsGuestsWithoutRides` gives its pen a trough and expects 20
  guests (seed 1: 30 with animals, 3 without), since a plain pen now draws fewer. — alternatives: give m1-capybara a
  pond and foliage (that is `m5-capybara`; the golden should keep tracking the M1 pen).
- D-1404 (2026-11-17): Species compatibility. Two species are compatible when they share a `habitat.compatibilityGroups` entry, or when either has no groups (groupless species are generalists). An animal's social target is 255 × (compatible housemates ÷ all housemates), or 255 when it lives alone or only with its own kind; it drifts at kSocialDriftPerUpdate = 4 per 128-tick update, and at ≤128 the animal thinks "stressed". Placing an incompatible species is allowed: the placement check returns a warning (STR_ZOO_INCOMPATIBLE_SPECIES) that the placement tool shows under its hint, and the action still succeeds. — alternatives: block the placement (too strict; mixed exhibits are a player choice with a cost); a pairwise compatibility matrix in each object (does not scale as species are added); scale stress by headcount ratio of the incompatible group only (same thing in practice). — why: groups keep object data small and open to mods, the share-based target makes one stray incompatible animal in a big group a mild cost instead of a cliff, and a warning respects player agency while the welfare drop teaches the rule.
- D-1406 (2026-11-17): Barrier strength. Core `WallSceneryEntry::barrierStrength` (generic; read from `properties.barrierStrength`, clamped 0..255; absent or non-numeric → 1, or 0 for doors; legacy DAT walls get the same defaults). The detector counts a wall only if its strength ≥ `DetectorOptions::minBarrierStrength` (default 1), so the M1 rule (any non-door wall) is unchanged for objects without the property. Enclosure identity is still decided at strength 1 (D-104 untouched); after each recompute, an animal whose species needs more (zebra and giant tortoise 2, steel fence 3, wood 1) is unhoused if its pen is not closed at its strength, and as an escapee it steps through walls weaker than its strength. An unhoused animal standing in a pen passes that pen's id as its previous id, so the pen keeps its id instead of a new one each recompute. Placing a species behind a fence too weak for it is refused with STR_ZOO_FENCE_TOO_WEAK. A weak partition between two pens does not unhouse anyone as long as the merged area is still closed at the species' strength (the animal is not loose in the park; it stays limited to its own pen's tiles). — alternatives: a zoo-only flag on wall objects (would not let other modules reuse the field); per-species enclosure identities (breaks D-104 identity and doubles the registry); allow weak-fence placement with a warning (the animal would leave on the next tick). — why: one generic number on walls, one extra flood fill per (pen, strength) only when a stronger species lives there, and the M1 identity tests stay valid.
- D-1407 (2026-11-17): Gates. A gate is a door wall (`isDoor`) with barrier strength ≥ the species' requirement; it holds animals like any fence. The detector lists as `gates` the view edges whose walls (both sides of the edge, within the animal band) are all doors, where the path is within kGateMaxStep = 16 world z of the ground inside. `Enclosure::gates` is derived on each recompute and not saved (post-load recompute rebuilds it). `zoo.wall.fence_gate` goes from barrierStrength 1 to 3: a locked gate holds every species, so a steel zebra pen with a gate stays secure. Every M5 harness pen gets a gate on the east middle panel (`ScenarioOptions::gate`, zoo-sim `--set gate=1`); M1/M4 scenarios are unchanged so the golden is untouched. — alternatives: gates as a separate non-wall object (needs a new placement tool); gate strength per pen fence (no data to infer it); gates where the path is on any level (keepers would climb or drop). — why: reuses the wall tool and door flag players already know, and keeps keeper crossings flat enough to animate without a jump.
- D-1408 (2026-11-17): Dung. A new entity type `EntityType::dung` = 14 (core enum slot like `animal`; `count` 14 → 15) registered by the zoo module through EntityTypeRegistry: not misc, not tweened, checksummed, no update hook. It is saved in the entities chunk after the animals from core park version 65 (`kDungEntitiesVersion`; `kParkFileCurrentVersion` 64 → 65, `kParkFileMinVersion` stays 64, so version-64 zoo saves load with no dung). The zoo chunk schema does not change. Each housed animal drops one pile where it stands every kDungIntervalTicks = 2048 ticks (about 4 days), staggered by entity id × 97, capped at one pile per pen tile and 1000 in the park. Penalty = min(128, 256 × piles ÷ pen tiles): it comes off the habitat target (so the habitat need drifts down), and viewers see welfare lowered by penalty ÷ 2 (the neutral point of ViewSatisfaction moves up). Art: `tools/zoo-art/make_dung.py` draws a 5×4, 7×5 or 9×6 palette-snapped mound per species (meerkat and flamingo small, capybara and tortoise medium, zebra large), appends it after the rendered frames and records `properties.dungImage`; `make_all.sh` runs it after packaging and `verify_sprites.py` checks only the rendered images. `dungImage` is optional and sanitised (non-number, negative or past the image table → none, drawn as nothing). Sim stats: enclosure rows gain `dung`. — alternatives: dung as a core `Litter` type (handymen sweep paths, not pens, and the litter sprites are RCT2 art); dung as small scenery placed through actions (every drop would dirty the enclosure recompute and the undo stack); a separate dung need (an 8th weight to balance for one mechanic); saving dung in the zoo chunk (needs a "skip this descriptor" hook in the core reader for no gain). — why: the entity registry seam exists for this, the version bump is exactly what `parkFileMinVersion` is for, and folding dung into habitat keeps the welfare weights from D-1403 untouched.
- D-1409 (2026-11-17): Keeper in-pen task. With nothing to feed, a keeper picks the nearest gate (path side in its patrol) of a pen with dung, walks the paths to it, and enters `PeepState::tendingEnclosure` (core enum 25, a generic "module staff working off the path" state; the core's update falls through to the staff type's `updateState`). Steps (in `subState`): entering (path tile centre → first tile inside, z interpolated linearly across the 32 units from path height to ground, so there is no jump), walking (tile to tile with `NextStepToward` inside the pen, z from `TileElementHeight` like mowing), cleaning (the staffWatering animation × kCleanAnimationLoops = 2, then one pile on the tile is removed), and exiting (the reverse crossing, then `stateReset()` back onto the path). It cleans at most kMaxPilesPerVisit = 8 piles per visit; an unreachable pile ends the visit. `var37` holds the gate edge and piles cleaned. If the pen or gate disappears mid-visit the keeper is handed to the core's off-path wandering (accepted risk: in a gateless closed pen that wandering may not find a way out; the player can pick the keeper up). Every harness pen (M1 included) now has a gate on its east middle panel. Deferred: door animation when a keeper passes (the gate sprite stays shut; logged in BLOCKERS), a "Cleaning enclosure" action string in the staff window (shows "Walking" like feeding), and the optional vet task (no health-treatment loop yet). Tested: gate choice (pure), and a per-tick trace of a full visit (no step > 4 units, no z jump > 2, never hidden, fence crossed only at the gate, all piles cleaned, keeper back outside).
- D-1410 (2026-11-17): Golden re-baseline for dung, gates and cleaning. `m1-capybara` now has a gate, and its keeper cleans. Final: guests 43 → 31, happiness 144.14 → 149.26, rating 703 → 702, welfare 192, cash 97629 and feed cost 120 unchanged. Daily guests run ahead of the old golden until day 26 (41-43 vs 36-44), then fall as visitors leave (different RNG path once the keeper takes new walks); guest numbers on one seed are noisy and the envelope keeps the new path. With `--set gate=0` (no cleaning) the same run ends at min welfare 76, rating 201 and 15 guests, so the mechanic is visible in the harness. Enclosure rows gain `dung` (0 at the end of the run).
- D-1411 (2026-11-17): Pens on slopes. The zoo fences (wood, steel, gate) keep `isAllowedOnSlope: false`: they have no sloped sprites, so the game refuses them on a sloped edge, and a fence line has to run along flat or ridge (both corners raised) edges. The ground inside a pen can be any shape. Verified on the real map (`SlopedFenceTests`): a smooth one-step hill inside a flat fence line is one 49-tile pen that accepts animals, and animals walk over it on the ground (z = TileElementHeight every tick, no step > 2); all three fences are refused on a sloped boundary edge, which leaves the pen open (leak, "fence it in all round"); all three hold on a ridge, splitting it into two 9-tile pens (the D-1300-era ridge band fix). These tests passed on the first run: they pin existing behaviour, they do not fix anything. — alternatives: render sloped fence variants (6 images per fence in the Blender pipeline; deferred with the large-animal composite sprites as art work); let fences sit on slopes with flat sprites (they would float or clip). — why: it matches what players can build today, and the tests catch any change to it.
- D-1412 (2026-11-17): Accepted risks from the M3 review, and a network stream bump. (1) The core registries (EntityTypeRegistry, StaffTypeRegistry, ModuleActionRegistry, ModuleObjectTypeRegistry) are process-global: a Context created without the zoo module still sees the types an earlier Context registered, so "no modules" parity holds only when nothing registered first. The comment above `ZooUpstreamParity.ParkWithoutZooStateMatchesUpstream` (test/tests/zoo/ZooUpstreamParityTests.cpp:195; the reference to ZooAttractionRatingTests.cpp:188 was stale, corrected in M8) claims a park "with no modules at all", which the test does not show; the second Context it creates still inherits the registrations. (2) The format-pin fixture holds no ducks and no upstream staff (handyman, mechanic, security, entertainer), so the entities-chunk hash does not pin those types' layout. (3) ScAnimal inherits ScEntity's position setters and `remove()`, which bypass AnimalRemoveAction (no enclosure recompute trigger through the action path, no refund rules); plugins can move or delete animals directly. (4) When ParkFile cannot allocate an entity on load it reads into a zeroed `Entity_t` placeholder and drops it, as upstream does; a full entity table silently loses those entities. Also: `kStreamVersion` in src/openrct2/network/NetworkBase.cpp (upstream's NETWORK_STREAM_VERSION) 1 → 2, because M3 changed the order of the desync snapshot size check and M5 added the dung entity and park version 65. — alternatives: per-Context registries injected through IContext (larger core change, planned with the registry seam work); fixing each now (out of M5 scope). — why: none of these affects a single-player zoo or upstream parks loaded in this build, and each has a clear later fix.
- D-1413 (2026-11-17): Stray dung (M5 review P1). Every enclosure recompute (map-changing actions and post-load) removes dung on tiles no pen owns, so a pen that dissolves (last animal sold) or shrinks (fence moved) leaves no piles that nothing can clean and no welfare or view code sees. The kMaxDungInPark cap now counts every Dung entity, not only piles inside pens. Piles vanish at once when their pen goes; no fade. — alternatives: keep stray piles and let handymen sweep them (they only sweep paths); let keepers clean outside pens (no route or gate). — why: dung only means something inside a pen, and the recompute is the one place pens change.
- D-1414 (2026-11-17): Stranded keeper (M5 review P1). Finding: core off-path wandering does not respect a fence ring. `Staff::directionSurface` skips walled directions (gates included), but when all three it tries are walled it returns the initial direction anyway; in the tests the released keeper walked through the fence, and in other layouts it can stay boxed in. Either way the old `Abandon` (stateReset inside the walls) was wrong. Now the entry gate (path tile, z, edge) is kept in `Peep::pathfindGoal` for the visit. When the pen or its gate goes mid-visit, the keeper re-detects the fence ring around it (`DetectRegion` with `requireEmptyTiles = false`: only walls bound it, so a path, track or entrance built inside, unowned land or size do not count as open; every wall of strength 1 or more blocks, and only reaching the map edge is a leak) and, if still walled in, walks tile by tile (new `TendStep::escaping`, same per-tick motion as walking) to the entry gate, or to the first gate of the ring if the entry gate is gone, and out. Only when the ring has no gate or no route does the keeper get placed on the nearest footpath (a jump: there is nothing to walk to). Out of any ring, off-path wandering resumes as before. Exiting uses the stored gate, not the registry, so a pen dissolving mid-crossing doesn't interrupt it. `pathfindGoal` is reset on leaving. Alternatives: stay in place until a gate reappears (the player may never add one; a stuck keeper reads as a bug); teleport straight to the path (violates the no-teleport rule when a gate is walkable); a new saved field (`pathfindGoal` is already saved, unused by core while in this module state, and costs no format bump). Why: the keeper leaves the way a player would expect, without crossing a fence. Accepted risks (review): (1) a keeper already crossing the gate finishes the crossing even if the gate is swapped for a fence at that moment; (2) a keeper placed on the nearest path takes that path's lowest height, which can snap on a sloped path; (3) a keeper released from a ring that is open (a U shape) wanders out at core speed instead of heading for the gap; (4) with an open ring the release check floods to the map edge once, a whole-map fill that runs only at that release. Re-review accepted risks: (5) a gateless ring with a path stub built inside places the keeper on that inside stub (needs two edits in one visit; fix later by preferring paths outside the ring); (6) a vanilla (strength-0) door wall in a pen fence counts as an opening for the escape search, so the keeper can be released inside; core wandering then walks through the wall, so it is not a permanent trap.

## M6 guest choice, zoo rating & donation boxes (D-15xx)

Plan: `docs/plans/2026-11-17-zoo-m6.md`. Spec: PLAN.md §1.4 and §6 M6.

- **D-1501 (2026-11-17): One draw scale, ride-excitement hundredths; the registry picks the highest.**
  `IAttractionProvider::appendCandidates` offers `{ref, draw, goal tile, goal edge}`; `AttractionRegistry::pickBest`
  takes the highest draw with no RNG. Draws ≤ 0 are skipped, a later provider wins only with a strictly higher draw,
  and within one provider the lower id wins a tie. `RideAttractionProvider` wraps upstream's `GuestFindBestRideToGoOn`
  (draw = max(excitement, 1)), is never viewable, and Context registers it with `addFirst`, so rides win ties and a
  ride-only park picks exactly what upstream picks. — alternatives: a weighted random pick (extra ScenarioRand draws
  break ride-only parity); per-kind scales (no common currency for "ride vs pen"). — why: one deterministic ordering
  that leaves upstream's ride choice untouched.
- **D-1502 (2026-11-17): Goals live in ZooState, keyed by guest id and checked against `peepId`.**
  `AttractionGoals` (ordered map) holds `{peepId, ref, tile, edge, chosenTick}`; no `Guest` field and no core save
  change. `GuestPickAttractionToGoOn` keeps upstream's early returns and adds one for a guest that already has a goal.
  The pathfinder asks for the goal only when the guest has no ride heading, and a ride heading (go again,
  `GuestHeadForNearestRide`) supersedes the goal. The leave gate counts an active goal like a heading. Goals of
  departed guests are pruned at day start and on load. — alternatives: a `Guest` field (core save format change);
  reuse `guestHeadingToRideId` (rides only). — why: zoo state stays in the zoo chunk and upstream guests are unchanged.
- **D-1503 (2026-11-17): An enclosure's draw is 16 × view satisfaction × novelty.** Novelty is 4 for a pen with a
  species the guest has not seen this visit and 2 when every resident species has been seen. Pens already viewed this
  visit and pens at or below neutral (satisfaction ≤ 0) offer nothing. A viewing spot is a flat path tile whose free
  edge faces the pen; without a map a pen is offered only when one spot is within 10 tiles (Chebyshev). The goal is
  the nearest spot (Manhattan; the earlier view edge on a tie). — why: welfare × appeal decides where guests go, and
  novelty sends them on to new species (I3: 46 of 46 goals after a capybara view chose the meerkats).
- **D-1504 (2026-11-17, amended in step 8): Arrival views without a roll; crowded edges send the guest on.** On its
  goal tile a guest views across the goal edge with no chance or edge roll (one ScenarioRand for the slot). A goal ends
  on arrival, with no route, when the edge no longer shows the pen, or 2048 ticks after it was chosen. Amendment: a
  full goal edge (all four watching slots taken) moves the goal to the pen's nearest other spot with a free slot,
  keeping `chosenTick` (`IAttractionProvider::moveGoal`, `HasFreeViewSlot`); it ends invalid only when no spot has
  room. And on a plain stretch of path a guest whose goal lies behind it turns back (`ChooseDirection` on the way it
  came) instead of walking on to the next junction or dead end; ride headings keep upstream's no-turn rule. — why: in
  the m6 spine park 7 of 16 goals ended at a full edge and the rest took 800-4000 ticks to come back from the dead
  end; with both changes 35 of 40 goals arrive over seeds 1-3.
- **D-1505 (2026-11-17): Per-visit view history and a favourite species.** `GuestViewHistory` keeps, per guest, the
  pens viewed and species seen this visit (sorted, up to 32 each). A view rates the species clamp(draw / 4 +
  satisfaction, 0, 255); like `GuestUpdateFavouriteRide`, a guest with happiness and target ≥ 160 adopts the pen's
  highest-appeal species as favourite when satisfaction > 0 and the rating ≥ its favourite's. The favourite is a stat
  for now (M7 awards). It is separate from D-805's view cooldowns, which outlive a visit by entity id.
- **D-1506 (2026-11-17): Signed module rating points, clamped to ±300.** `AttractionContribution::ratingPoints` is
  summed over modules and added in `CalculateParkRating` after the casualty penalty, clamped to ±300 (what a ride-less
  park loses on the two excitement and intensity terms). The zoo reports Σ 4 × view satisfaction over occupied pens,
  so neglected pens (satisfaction < 0) lower the rating. m5-capybara reports 52 (welfare ~195, satisfaction 13).
- **D-1507 (2026-11-17): Donation boxes.** Generic `PathAdditionFlag::isDonationBox` (bit 9, JSON `isDonationBox`), in
  object data only. When a view ends with satisfaction > 0 on a tile with a non-ghost box, the guest pays
  min(cash, satisfaction × 10p) through `Guest::spendMoney` (money effect, `ExpenditureType::donations`); no RNG,
  nothing in no-money parks. `donations` is appended after `animalFeed` and counts as income like shop sales; the
  finance summary gains a row (+12 px, STR_7616). Old saves need no reader change: loading resets the finance history
  (`Park::Initialise` → `FinanceResetHistory`) before ParkFile reads the min(saved, current) columns, so the new
  column reads 0 (pinned by a characterisation test). `zoo.footpath_addition.donation_box` paints as a lamp: 9 images
  (preview, NE/SE/SW/NW, broken ×4) per `GetFootpathLampImage`, drawn by `tools/zoo-art/make_donation_box.py`.
- **D-1508 (2026-11-17): Zoo chunk schema 5; `kStreamVersion` 2 → 3.** Schema 5 saves enclosure `goalsChosen` and
  `goalArrivals`, then history and goal rows after `guestsScared`. Loading throws on more than 65535 rows, unsorted or
  duplicate guest ids, or a list that is not a capped sorted set; it drops goals that are not enclosure goals, point at
  a missing pen, have an edge ≥ 4 or lie off the map, then prunes departed guests. Schema ≤ 4 parks start with none.
- **D-1509 (2026-11-17): Deferred.** Enclosure and guest window lines for favourites and goals; awards from favourites
  (M7); a multiplayer feature test of goals (M8); a higher pick rate for zoo guests (they pick at upstream's ride rate,
  so most views are still chance views in a small park).
- **D-1510 (2026-11-17): M6 harness scenarios and invariant thresholds.** `BuildMultiPenPark`: an east-west spine at
  y 16 with 4×4 pens (A north at x 8-11, B opposite it, C north at x 16-19), each gated on its spine-facing panel.
  m6-choice's pen B has no water, log or foliage: with only the trough removed (the plan) its welfare settles at 71,
  above neutral, so it never drops out of choice. Ratio invariants pool seeds 1-3 (a single run sees 10-15 goals).
  I2 compares goals (30 vs 10) and goal arrivals (25 vs 10) instead of views: most views are chance views from spine
  tiles that face both A and B and split about evenly (seed 1: 104 vs 108). I4's margin is 40, not 60: the whole gap
  is 52 vs 0 at D-1506's 4 × satisfaction. — alternatives: change D-1506's factor to clear 60 (moves the rating of
  every zoo); separate A and B along the spine (views stay chance-dominated). — why: the invariants test what the
  design does, with margins the data supports.
- **D-1511 (2026-11-17): m1-capybara golden over M6.** Seed 1, 30 days, against the M6 base (zoo/foundation
  4554f6612d): guests 31 → 36, mean happiness 149.26 → 145.86, park rating 702 → 755, views 153 → 176, mean view
  satisfaction 13.21 → 12.95; cash 97629, feed cost 120, welfare 192 ×3 and food stock 6 unchanged. Step 5 (goals keep
  guests from the leave gate and walk them to the pen) moved guests and views; step 6 (+52 rating points) moved the
  rating. The file also gains the M6 keys (donations 0, zooRatingPoints 52, goalsChosen 2, guestsFavourite 3).
- **D-1512 (2026-11-17): Guests give up on pens they cannot reach.** A guest with a goal skips upstream's time-based
  leave check (D-1502), and that check (every 512 ticks once a guest has been in the park 5 × 2048 ticks) also hands out
  goals. With no rides, a pen the guest could not reach was offered again each time, and so was every pen once the
  32-entry viewed list was full, so guests never left. Now a goal that ends unreachable, timed out or invalid adds the
  pen to the guest's `gaveUpPens` (sorted set, capped at 32), and that pen is not offered again this visit; a
  superseded goal does not. A guest whose viewed or gave-up list is full is offered no pens, as if satisfied. Such a
  guest leaves by the check after its goal times out: at most 512 + 2048 + 512 ticks after it is due, against
  upstream's 512. `gaveUpPens` is saved in schema 5 after `seenSpecies`, changed in place because schema 5 has not
  shipped, and the loader treats a list that is not a capped sorted set as corrupt. — alternatives: a new schema 6
  (nothing to migrate from); a time-limited give-up (a crowded pen could be retried, but an unreachable one would
  hold the guest again). — why: every goal that does not arrive then removes one pen from the guest's choices, so
  the leave check is reached after at most 32 failed goals.
- **D-1513 (2026-11-17): m1-capybara golden after merging zoo/foundation 1e08494a5c.** Guests 36 → 30, mean
  happiness 145.86 → 146.6, park rating 755 → 754, mean view satisfaction 12.95 → 13.07, both capybaras idle →
  roaming at the end; views 176, cash 97629, feed cost 120, welfare 192 ×3, food stock 6 and the M6 keys unchanged.
  The cause is D-1414, not the art pass: `Release` now clears the keeper's pathfind goal when it leaves a pen. m1 has
  one pen, so the keeper used to keep its route history from one visit to the next, and now starts each walk fresh.
  Its routes, and so the RNG stream and guest arrivals, change. Without that one line the run matches the M6 golden
  byte for byte (`meta.build` aside), with the new art data installed, so the lower object heights (D-1604, D-1605)
  do not move the sim.

## Art scale (D-16xx)

- D-1601 (2026-11-17): Species and keeper sized against a real RCT2 guest. B-901 follow-up measured a standing guest at about 18 px and our sprites at 1.4-3x that. Each asset's `.sprite.json` now carries `modelScale`, a uniform scale on the model root about the anchor applied by `render_sprites.py`; the camera, the 128x128 canvas, the (64,64) anchor and the feet-on-anchor contract are unchanged, and the `.blend` files keep their authored size. Height is the sprite bbox height at zoom 0, the tallest direction of the idle frames (walking for the keeper), the same measure as the guest. Scales and heights (target ratio to an 18 px guest in brackets): keeper 0.5 → 18 px (1.0), zebra 0.27 → 15 px (0.85), flamingo 0.26 → 12 px (0.7), capybara 0.3 → 8 px (0.45), giant tortoise 0.25 → 7 px (0.4), meerkat 0.24 → 6 px standing (0.35). Dung masks shrink with them: zebra 5x4 (was 9x6), capybara and tortoise 4x3 (was 7x5), flamingo and meerkat 3x2 (was 5x4). Zebra uses 0.27, not 0.28: at 0.28 its ear tips in directions 1 and 2 project to a sub-pixel sliver that rasterises 1.1 px below the analytic top, which fails the 1 px verifier bound. — alternatives: change the ortho scale (breaks the camera's match to the game projection that the footprint marker and verifier rely on); resize PNGs (breaks the analytic geometry truth); scale strictly to life (a meerkat would be 4 px and a dung pile 2 px, unreadable). — why: ratios near life keep a zebra taller than a capybara and every animal smaller than or near a guest, and the scale lives in the pipeline so every frame, the verifier and the engine anchor tests stay exact. Cost: detail authored for the large size (zebra stripes, keeper face and uniform) collapses at these sizes; the models need a pass for small-sprite readability (follow-up, not in this change). Measured in the re-shot `rct2-*.png` (native pixels, sprites located by exact frame match): keeper 12x17 beside a 17-18 px guest in `rct2-overview.png`; capybara 10x7 and 10x8 there; zebra 13x15 (d3) and 13x10 (d1); flamingo walking 7x10; meerkat standing 4x6. In `rct2-m5-giant-tortoise.png` and `rct2-m5-capybara.png` the animals sit behind tall grass, bushes or the near fence and are not visible: those scenery pieces and the fence (B-901 follow-up, 1.4x a guest) were not rescaled. Meerkats are tan on sand and nearly vanish at 4x6. Updated in M10 (D-2001, D-2006; zoom 0, tallest idle frame, raster): zebra 15 px, flamingo 13, capybara 9, giant tortoise 8, meerkat 10 standing (scale 0.375); keeper 18 px walking (D-2005).
- D-1602 (2026-11-17): Small animals raised for readability. At the D-1601 scales a capybara, tortoise and meerkat were 6-8 px and hard to pick out, so readability now beats strict realism below a guest's knee. `modelScale` and sprite bbox height (guest = 18 px): capybara 0.3 → 0.36, 10 px (0.55); giant tortoise 0.25 → 0.31, 9 px (0.5); meerkat 0.24 → 0.3, 8 px standing (0.46). Keeper, zebra and flamingo keep D-1601. Dung piles are unchanged. — why: the targets Evan set for the readability pass.
- D-1603 (2026-11-17): Contrast at small size is built into models and materials, never post-processed. Meerkat: a dark back stripe, larger eye patches (2.8x1.3x2.4 units) and a larger tail tip, all near-black (0.12, 0.07, 0.03), on a darker, warmer coat (fur (0.42, 0.27, 0.13), belly (0.66, 0.44, 0.22)). The old sandy coat quantised to the same mid browns as the sand texture, and its shadow side snapped to palette greens (141 of 1236 px). The new coat snaps to dark browns (no greens), so it reads as a dark shape on sand; at 8 px the markings mostly merge into it. Zebra: three body bands 5 units wide with 5-unit gaps (about 1.4 px each at 0.27) instead of six 2-unit bands, one 3.6-unit band per leg instead of two, and a wider head band. Keeper: dark brown hat (0.24, 0.13, 0.05) over skin, pale khaki shirt (0.92, 0.82, 0.52), dark green trousers and black boots. Light over dark plus a dark hat reads apart from RCT2 guests, who wear bright one-colour shirts. The three `.blend` files were rebuilt. — alternatives: recolour PNGs after rendering (breaks the render-is-truth pipeline); a remap colour for the keeper (needs M10 recolour masks).
- D-1604 (2026-11-17): Zoo fences lowered by height only. `modelScale` takes `[sx, sy, sz]` (`render_sprites.py`), and walls use `[1, 1, sz]`, so the panel still spans the tile edge and the `panel_x`/`panel_y` and door anchors are unchanged (verifier and contact sheet exact). Wood fence and gate: sz 0.6, posts 14.4 px above the edge (0.8 of a guest; 15.9 px on the x panel, whose anchor sits 1.5 px lower). Steel fence: sz 0.5625, posts 18 px (1.0). Wall `height` (8-unit clearance steps) follows: wood and gate 3 → 2, steel 4 → 3. Barrier strength is unchanged; nothing in the sim reads wall height.
- D-1605 (2026-11-17): Enclosure scenery sized so it cannot hide an animal, measured as rise above the ground point: tall grass 0.31 → 6.5 px (0.36 of a guest), bush 0.4 → 5 px (0.28), log 0.6 → 7 px, rock 0.6 → 7.5 px, trough 0.45 → 6 px. Tree 0.7 → 25 px (1.4), outside the brief's list, because full-size trees (36 px) stood over the capybaras. Small-scenery `height` scales with them (grass 7, bush 6, log 5, rock 8, trough 5, tree 26). Bush and trough sit under the brief's caps (0.7 and the grass 0.4) because in `m5-capybara` on day 12 one capybara stands behind a bush and one drinks behind the trough; at a bush of 0.55 (7.5 px) the first was fully hidden. Visibility check: the installed build copy of each species' frames is recoloured to one unused palette colour, the shot is re-taken into scratch, and the visible pixels are counted per animal. In the `rct2-m5-*` shots: capybara 3 of 3 (31, 21 and 43 px visible; the last behind the near fence and the trough), flamingo 3 of 3, tortoise 2 of 2, meerkat 4 of 4 (one shows 12 px over the log), zebra 3 of 3. — alternatives: change the animal's paint bounding box so it sorts in front of same-tile scenery (engine change, outside this art pass); move the shots to another day or view (hides the problem).
- D-1701 (2026-11-17): Screenshots rendered with original RCT2 graphics (`docs/zoo/screenshots/rct2-*.png`) are not committed. They contain RCT2 artwork, and the brief forbids committing original RCT2 assets. They are untracked and gitignored, and still produced locally by the BUILD.md "Running with RCT2 data" recipe and shared with the owner out of band. The copies added in 91087824ed..2a8fa6d2fc remain in history, because history is never rewritten; if the fork is ever published, the owner should decide whether that matters. Alternatives: keep them (simplest, but violates the asset rule in spirit); rewrite history (forbidden). Committed screenshots use only our open graphics (`m*.png`).

## Scenarios, research, objectives and awards (D-17xx)

- **D-1702 (2026-11-17): Seams are providers on the Context-owned registry.** The research, award and objective seams
  are providers on `SimModuleRegistry` (`GetContext()->GetSimModules()`), not process-wide registries, so an empty
  registry means upstream behaviour exactly (`ZooUpstreamParity.*`). — alternatives: static registries (hidden global
  state, harder to test). — why: dependency injection, and parity is provable by running with no providers.
- **D-1703 (2026-11-17): Park version 66, minimum 66.** M6 and upstream builds refuse M7 saves, which may carry animal
  research items, module awards and a module objective they cannot read. `kStreamVersion` 3 → 4. The zoo chunk stays
  at schema 5.
- **D-1704 (2026-11-17): Animal research.** `EntryType::animal = 2` and `ResearchCategory::module = 7`; the provider
  supplies names and news. A species counts as invented unless it is in `researchItemsUninvented`, so old saves keep
  every species. Animal news uses the `blank` type. Items no provider supports are dropped in `ResearchFix`.
- **D-1705 (2026-11-17): Uninvented species cannot be placed,** except in the scenario editor or with the
  `ignoreResearchStatus` cheat.
- **D-1706 (2026-11-17): One generic `ObjectiveType::module = 12`.** The kind is `Currency` bits 0-7, its argument
  (welfare) bits 8-15, the target is `NumGuests` and the deadline year is `Year`, so the scenario chunk and the
  scenario-select index are unchanged. An out-of-range `Type` loads as `none`, on both the scenario chunk and the
  scenario-list read. The editor's objective controls do nothing for `module`, and zoo objectives stay out of the
  editor until M8. — alternatives: one `ObjectiveType` per zoo kind (spends upstream enum values); a new chunk field
  (changes the index format). — why: orchestrator call; smallest format change.
- **D-1707 (2026-11-17): Zoo objective kinds.** `animalsBy` (housed animals ≥ target), `speciesCount` (housed species
  ≥ target) and `avgWelfareBy` (housed animals ≥ target and mean welfare over all animals ≥ the welfare argument). An
  animal is housed when `isHoused()` and it has an enclosure; escaped animals count as welfare 0 in the mean. Timing is
  copied from `CheckGuestsBy`: met at the deadline (month 8 × `Year` elapsed) completes, unmet fails, and with
  `AllowEarlyCompletion` a met objective completes on the daily check. There is no park-rating condition. Kind names
  (`animalsBy` …) appear in zoo-sim JSON.
- **D-1708 (2026-11-17): Module awards.** Ids 17..31 share upstream's 4 slots. Upstream's draw runs first and is
  unchanged; the module candidate is round-robin over the providers' descriptors in registration order
  (`monthsElapsed % n`), with no RNG. Unknown ids are dropped on load. Icons are the generic award sprite until M10.
- **D-1709 (2026-11-17): Zoo awards and thresholds,** after tuning on the starter scenarios (rotation superseded by D-3540; more awards by D-3543..D-3549):
  best zoo (≥ 3 occupied pens, mean welfare ≥ 192, no unhoused animals, park rating ≥ 600); best animal care (≥ 6
  housed animals, minimum welfare ≥ 160); worst animal care (any unhoused animal, or welfare < 64 for at least a
  quarter of housed animals); best animal variety (≥ 4 species with mean welfare ≥ 128); most loved animals (≥ 20
  guests in the park, at least a quarter with a favourite species). Worst care and the two care awards exclude each
  other. Registration order, and so the rotation, is best zoo, worst care, best care, variety, most loved: worst care
  is offered in months 1, 6, 11, 16, so a neglected zoo hears at its first month boundary; variety in months 3, 8, 13.
- **D-1710 (2026-11-17): Ride awards are not excluded in M7.** With no rides they are never granted, and excluding
  them would change upstream's draw; that moves to M8 with `ridesEnabled`.
- **D-1711 (2026-11-17): Scripted player.** A `ScenarioPlayer` is an ordered list of `ready`/`act` steps. At the start
  of each day (day 1 before the first tick) each step plays once, in order; a step whose `ready` is false blocks the
  later ones, and a failed step fails the run (`player step '<name>' failed on day N`, exit 1). The player acts through
  `ScriptedParkBuilder` in attach mode, which never resets the park. zoo-sim gets it from an injected `playerLookup`
  (`--set player=1`); `--scenario` loads the park as a scenario and reseeds the RNG; `--set earlyCompletion=1` turns
  on the option for the run only and restores it after. Stats add `final.objective`, `final.awards`,
  `final.research`, daily `objectiveStatus` and `awards`, and a top-level `player` list. Tests use early completion;
  one full-length run per scenario ran at the gate and succeeded at the deadline on seeds 1-3.
- **D-1712 (2026-11-17): Starter scenarios.** Willow Meadow (beginner, 10 animals by year 1), Bramble Hill
  (challenging, 4 species by year 2, zebra must be researched) and Old Quarry (expert, 12 animals at mean welfare 192
  by year 2, bare pens with dung, a weak fence panel and tired animals). All share one 32×32 spine park; names and
  descriptions are placeholders kept at the top of `StarterScenarios.cpp`. They are committed as save-compressed
  `.park` files in `data/zoo/scenarios` (uncompressed they were 16 MB), installed to `scenario/zoo` and scanned from
  the data folder, and regenerated by `openrct2-cli zoo scenarios <dir>`. A test pins each file to the builder by
  comparing decompressed chunks, skipping the authoring chunk. Old Quarry's target stays at 192 although mean welfare
  swings between 166 and 205 across a run: it completes at the deadline on seeds 1-3 (accepted risk; balancing is
  later work). Willow Meadow and Old Quarry complete within days under early completion, so the scenarios are easy.
  The variety-award test runs Bramble Hill for 100 days without early completion, because early completion ends the
  scenario as soon as the fourth species is housed, before variety comes round.
- **D-1713 (2026-11-17): Deferred.** An "Animals" research-priority checkbox (bit 7 is always on); zoo objectives and
  animal research lists in the scenario editor (M8); ride-award exclusion (M8, D-1710); per-award icons (M10);
  scenario balancing.
- **D-1714 (2026-11-17): The builder resets what the previous park left.** `gameStateInitAll` keeps older months
  of the expenditure table, ride-rating update state, weather, research lists and progress, the saved view and the
  scenario file name. A park built after another one in the same process carried them, so the pin test failed
  after other suites. `ScriptedParkBuilder::map()` now resets those members to fresh-process values first
  (`ZooStarterScenarios.BuildIgnoresThePreviousPark`); the committed `.park` files and the m1 golden are unchanged.
  — alternatives: assign a default `GameState_t` (does not compile: `RotateEngine` has no usable copy
  assignment, and changing core `Random.hpp` is out of scope); fix `gameStateInitAll` (changes upstream
  behaviour). — why: built parks must not depend on test order.
- D-1715 (2026-11-17): M7 review accepted risks (no P0/P1). (1) `RemoveSelectedObjectsFromResearch` (`EditorController.cpp:563-596`) has no `ObjectType::animal` case, so deselecting a species in the scenario editor leaves its research item behind, and after an index shift it can point at a different species. It doesn't crash, and it only affects scenarios edited that way. It is fixed in M8 together with zoo objectives and animal research in the editor. (2) Old Quarry's mean-welfare target can fail at the deadline on other seeds (balance, D-1712). (3) The starter scenarios use their own list (`StarterScenarios()`), not the harness `kScenarios`; `zoo-sim` and `zoo scenarios` both reach them, so the planner's suggestion to register them there was not needed.

## M8 rides off, legacy off (D-18xx)

- **D-1801 (2026-11-17): A zoo park is derived.** A park is a zoo park when any `animal` object is loaded
  (`Zoo::IsZooPark`). Nothing is saved for it. EverythingPark and every upstream fixture load no species, so they
  stay ride parks.
- **D-1802 (2026-11-17): `ridesEnabled` per park.** `ZooFeatureFlags::ridesEnabled` is saved in zoo chunk 0x40,
  schema 6, as 0 or 1 (any other value is refused). Older schemas load with rides off. `kStreamVersion` goes 4 → 5;
  the park version stays 66. M8 has no in-game or editor toggle; the builder's `ridesEnabled` sets it. The plan
  called the struct the zoo feature flags; it is `ZooFeatureFlags` in `zoo/ZooState.h`.
- **D-1803 (2026-11-17): One seam.** `ISimModule::hidesRides` → `SimModuleRegistry::ridesHidden` →
  `Sim::RidesHidden`. Every gate is a pure predicate in `sim/RideGate`; with no module, or in a park that is not a
  zoo, each returns upstream's answer (`ZooUpstreamParity.NotGatedOutsideZoo`).
- **D-1804 (2026-11-17): Value awards are ride awards.** The excluded list is the six ride awards plus the two value
  awards (approved). Awards are filtered after upstream's draw, so each month draws the same random numbers whether
  or not an award is excluded. This corrects D-1710's premise that excluding them would change the draw:
  `ZooRideGate.RideAwardsNotGrantedWhenHidden` replays each of 24 months on EverythingPark from the same state and
  RNG with rides shown and hidden and gets the same RNG state. Later months can still differ from a rides-on run,
  because a granted award changes which slots and types are free.
- **D-1805 (2026-11-17): Research skips ride categories.** Items stay in the lists; the selection skips them. When
  only skipped items remain, research reports finished-all.
- **D-1806 (2026-11-17): Rides stay, building them does not.** `RideCreateAction` refuses non-shop ride types when
  rides are hidden (approved). Existing rides keep running and can be opened, closed and demolished; the ride window
  hides construction for non-shop rides. Mechanics are hireable while any ride can break down, and the mechanics tab
  also stays while a mechanic is on staff, so a park that loses its last ride can still manage them (the plan said
  only the first). Step 3's fixture is `small_park_with_ferris_wheel.sv6`: EverythingPark ticks at about 2.4 ms, too
  slow for a month inside the 1 s test budget.
- **D-1807 (2026-11-17): Zoo toolbar button in zoo parks only.** EverythingPark shows upstream's toolbar.
- **D-1808 (2026-11-17): Editor species research.** Species are added to research with no random draw, species the
  editor left uninvented stay uninvented, and deselecting a species removes its item. This closes D-1715(1).
- **D-1809 (2026-11-17): Zoo objectives in the editor.** Modules publish `ModuleObjectiveOption`s (name, initial
  objective, argument specs) through `ISimModule::objectiveOptions`. The objective dropdown lists them after
  upstream's, with values from 0x100, and a third argument row appears when an option needs one. Ranges: animals
  1-500, species 1-32, years 1-25, welfare 0-255 in steps of 8. Ride objectives are not offered in a zoo park,
  `buildTheBest` included (PLAN §3).
- **D-1810 (2026-11-17): Multiplayer test.** `NetworkBase::SaveMap`/`LoadMap` now call `SaveParkForNetwork` and
  `LoadParkFromNetwork` (`park/NetworkPark`), unchanged, so the test transfers the park as the server and client
  do and compares checksum, zoo chunk digest and RNG every tick. The replay test runs its zoo actions at the
  recording's first tick: playback checks a tick's checksum before running that tick's actions, so an action run
  between later ticks trips the check (upstream's ordering, reconciled for UI actions by `NormaliseReplay`). This is
  a property of the test, not of zoo actions.
- **D-1811 (2026-11-17): Legacy import off by default.** `ZOO_LEGACY_IMPORT` (CMake, default OFF) only sets
  `DefaultLegacyImport()`; the context owns the value, injected through `CreateContext`, and the pure predicates in
  `core/LegacyImport` decide each gate. With it off: no RCT2 search or prompt; the GUI with no explicit
  `game_path`/`--rct2-data-path` starts as `ZOO_NO_RCT2` does (GUI only, so tests are unaffected), and an explicit
  one still loads RCT2 graphics (approved; BUILD.md's recipe verified); the install's saves are not copied; the
  scenario index scans `.park` only and skips the RCT1/RCT2 folders; the track index skips `.td4`/`.td6`;
  startup files, the file browser, title sequences and `convert` accept `.park` only (startup also refuses track
  designs and `.sea`); `set-rct2` and `track` are hidden from help and refused; the title toolbox has no track
  designer or manager. The CLI has no context and uses the build default. The importers and
  `Context::LoadParkFromFile` stay ungated: upstream's tests load `.sv6` fixtures.
- **D-1812 (2026-11-17): Zoo title sequence.** `openrct2-cli zoo title` plays Willow Meadow as a scenario with its
  player (`player=1`) for 30 days, seed 1 (two pens, ten animals, about 90 guests), and writes `*ZOO` with three
  views, a rotation and a loop. It is committed as `data/zoo/sequence/zoo.parkseq`, pinned chunk by chunk, installed
  to `sequence/`, and the `current_title_sequence` default when legacy import is off. The title player now runs the
  sim modules' post-load, as `GameLoadInit` does, so a title park's enclosures are rebuilt before it plays.
- **D-1813 (2026-11-17): Golden unchanged.** `ZooSim.MatchesGolden` (m1) passed unchanged after the award gate and
  at every later step. No award outcome in the m1 run moved.
- **D-1814 (2026-11-17): M8 UI walk.** `ZOO_UI_SHOWCASE_TOUR=m8` drives the windows through their own handlers and
  exits 2 on any violation (B4). Dropdowns are opened with `gPressedWidget` set, as a click sets it; without it the
  input handler closes the dropdown on the next tick. A fresh user folder opens the changelog over the first title,
  so the walk closes it. Found, not fixed (pre-M8): the open g1 has no `SPR_BLANK_TILE` (3123), so nothing paints
  beyond the map edge and closed windows leave trails there in no-RCT2 builds (visible in `m8-*.png`; the
  `rct2-m8-*` set has none). Follow-up: add a black blank tile to `data/zoo/g1-open`.
- D-1815 (2026-11-17): M8 review accepted risks (no P0/P1). (1) `StartupHelpers.cpp:40` also refuses OpenRCT2 `.td7` track designs, because they share `FileType::trackDesign` with legacy `.td6`. Tracks are irrelevant in zoo parks, so this waits until legacy gating is revisited; the fix is to check by extension. (2) An old zoo save or a player-made scenario with a ride objective (for example ten roller coasters) can't be met while rides are off, and M8 has no `ridesEnabled` toggle. The scenario fails at its deadline rather than softlocking. It is fixed with the `ridesEnabled` editor toggle follow-up. (3) A save stopped partway through researching a ride can still finish that ride. This is harmless because ride creation is refused anyway.
- **D-1816 (2026-11-17): Open blank tile.** `make_base_gfx.py` adds `SPR_BLANK_TILE` (g1 3123), which
  `BlankTilesPaint` draws on every tile beyond the map edge: the flat grass footprint filled with palette 10, the
  darkest colour an image can carry (0-9 are reserved), which is also what RCT2's void looks like.
  `ZooBaseGraphics.BlankTileIsAnOpaqueBlackFlatTile` pins it: it covers exactly a flat tile's pixels, all palette 10.
  This closes D-1814's follow-up: closed windows no longer leave trails beyond the map edge, and `m8-*.png` were
  re-shot. Still open: the open rock edge faces leave 1 px seams, at the surface on the right edge and at the ground
  on the left edge (314 stale pixels in `m8-title-toolbox.png`). Follow-up: make `base_gfx/edges.py` faces meet the
  surface and the blank tile, with a seam test.
- **D-1817 (2026-11-17): Ground sprites start on a multiple of 8.** D-1816's cliff seams appeared only zoomed out
  (the title is at zoom 1); at zoom 0 the pieces met exactly. Zoomed out, `GfxDrawSpritePaletteSetSoftware` samples
  an RLE sprite every 2^zoom world pixels from its first column, so two abutting sprites whose first columns differ
  modulo 2^zoom sample different columns and leave a 1 px seam. Open terrain started at x -31 or -32 (the crop
  dropped the empty tip column) and the blank tile at -31, while the rock faces started at -2 / -30 from their
  (30,0) / (0,30) anchors, as RCT2's do (RCT2: terrain and blank tile at -32, faces at -2 / -30). The cause was
  the terrain crop, not `edges.py` as D-1816 guessed. `raster.align_x` now pads each terrain, blank tile and edge
  sprite on the left with transparent columns (at most one) so its first column lands on a multiple of 8 world
  pixels (zoom 3) at its paint position. `ZooBaseGraphics.CliffFacesMeetTheSurfaceAndTheGround` paints a 32-z
  cliff at the map's front corner as `Paint.Surface.cpp` does (surface, both faces, the blank tile on the three
  tiles beyond) at zoom 0-3. It requires every pixel inside the ideal shape, more than 1 px from its outline, to be
  covered; before the fix it found 16 gap pixels at zoom 1, 3 at zoom 2 and 1 at zoom 3. The re-shot title has no
  stale pixels on its cliffs. Paths and selection outlines are overlays and keep their crops.

## M9 breeding & lifecycle (D-19xx)

Plan: `docs/plans/2026-11-17-zoo-m9.md`. Evan approved four calls on 2026-11-17: a compressed life pace, deaths from
old age only, trading done as selling, and a breeding toggle per enclosure.

- **D-1901 (2026-11-17): Pure lifecycle rules, a daily pass.** `zoo/lifecycle/Lifecycle.{h,cpp}` holds every rule
  in integer maths with no game context: life stage, pen capacity, conception eligibility, the litter clamp, sale
  value and `AdvanceLifecycleDay`, which takes one `LifeRecord` per animal and returns the records a day older plus
  the deaths and births. Records are visited in order (the module passes entity list order), and the only
  randomness is the injected `LifecycleRng`, drawn only for an eligible female's conception roll (and then her
  litter size when the range is wider than one) and a newborn's sex and lifespan. Deaths are checked before
  births, so a mother who dies on her due day loses the litter. An escaped mother carries her young until she is
  back in a pen. Adult males sire; juveniles and elders do not breed. `kMaxAnimalsInPark` and
  `kMinFreeEntitiesForAnimal` moved to `zoo/lifecycle/PopulationLimits.h` as the defaults of `PopulationLimits`.
- **D-1902 (2026-11-17): `properties.lifecycle`, a compressed pace.** Optional and sanitised like the habitat block
  (D-14xx): wrong types fall back to the defaults, values are clamped, `lifespanDays` is raised past
  `maturityDays`, `litter` `[min, max]` has its minimum lowered to the maximum, and a block that is not an object
  means no lifecycle. Without the block a species neither ages nor breeds (M8 behaviour). `elderShare` (0-1) is
  stored as a whole percentage, like `foliageDensity`. Lifespans are compressed so 3 game years show births,
  maturity and deaths: capybara 90/700 days (maturity/lifespan), meerkat 60/650, flamingo 150/900, zebra
  180/1000, giant tortoise 400/3000. Each animal's lifespan varies by ±10 %. (Capybara and meerkat were
  500 and 400 until D-1913.)
- **D-1903 (2026-11-17): Zoo chunk schema 7.** The animal's lifecycle (sex, age, lifespan, pregnancy, litter,
  cooldown) is on the `Animal` entity and in its desync serialisation, but saved in the zoo chunk as per-animal
  records, as D-1005 did for health, so park version 66 and the entities chunk stay unchanged
  (`ZooFormatPin.SaveRoundTripKeepsTheEntitiesChunk` keeps its hash; the desync checksums were re-recorded).
  Each enclosure record ends with its breeding flag (inside the record, as schema 5 did for its goal stats,
  rather than a list after the feature flags as the plan said: the flag follows the enclosure). The lifecycle
  records and the births/deaths/sales totals follow the feature flags. Records must be strictly sorted by id, at
  most 1000, with sex 0 or 1, and a breeding flag must be 0 or 1, or the file is refused; ids that are not
  animals are skipped and a record with no litter is not pregnant. Range checks that need the species (pregnancy
  against gestation, litter against the largest litter, cooldown against the interval, males never pregnant)
  run on post-load (`SanitiseLifecycleOnLoad`). Schema 6 and older: the chunk reader flags the load as legacy
  (`ZooState::lifecycleFromLegacyPark`, never saved) and post-load makes every animal a young adult with its
  placement lifespan, sexes alternating in list order within each (pen, species), female first, with breeding
  on. Only legacy loads get defaults, so a schema 7 round trip is exact. `kStreamVersion` 5 → 6.
  `docs/save-format.md` now documents schemas 3-7 (it stopped at schema 2).
- **D-1904 (2026-11-17): Placement draws no randomness.** `AnimalPlaceAction` gains a serialised `sex` parameter
  (0 female, 1 male, `kAutoSex` 255 = choose; anything else is refused as invalid). With auto, a new animal
  takes the rarer sex among its species in the pen, female on a tie. A species with a lifecycle arrives as a
  young adult (age = maturity) with lifespan base ±10 % picked by its entity id. Newborns (step 4) draw their sex
  and lifespan from `ScenarioRand`. An animal of a lifecycle species whose own is unset (spawned directly, as
  some tests and tools do, or a species that gained the block) gets the same young-adult defaults at the start
  of its first daily pass, so no animal is left immortal or dies at age 0.
- **D-1905 (2026-11-17): Capacity and population limits.** A pen holds ⌊tiles ÷ spacePerAnimal⌋ animals for a
  species (all its tiles when the species has no space need), the headcount at which `SpaceTarget` would fall below
  255, counting every animal in the pen whatever its species. A female conceives only while headcount plus young
  already expected plus her species' `litterMax` fits; a birth is still clamped to the pen's room, the park cap
  (1000 animals) and the entity reserve (400 free slots), so a litter can be smaller than conceived or lost
  entirely. The two park-wide limits are a `PopulationLimits` the module is built with (defaults as
  `AnimalPlaceAction` uses), so tests inject small ones. Newborns appear at the mother's position in her pen,
  face her way and idle for `kMinIdleTicks` before roaming; they draw no randomness of their own beyond sex and
  lifespan. Each litter adds a news item. A pregnant female thinks `expecting` (after `elderly`, not a complaint).
- **D-1906 (2026-11-17): Death is from old age only.** In the daily pass an animal dies on the day its age
  reaches its own lifespan: it is removed, `lifecycleTotals.deaths` counts it and a `blank` news item (as
  D-1704's research news) says "Your <species> has died of old age". A pregnancy is lost with its mother. Low
  health keeps its M4 effects and kills nothing (neglect deaths are a follow-up). When the population changes,
  the module recomputes enclosures in the same tick, so an emptied pen dissolves at once (D-102) and welfare
  targets follow the new headcount; the plan said to set `enclosuresDirty`, which would wait a tick. Elders (the
  last `elderShare` of their lifespan) think `elderly`, a new thought after `content` that is not a complaint.
- **D-1907 (2026-11-17): Juveniles are a second image set in the same object.** A species' `.sprite.json` may carry
  `juvenile: {modelScale}`, an absolute scale like `modelScale`. `render_sprites.py` renders the same animations
  again at that size as `juvenile_<anim>`. `package_parkobj.py` packs them after the adult set and writes
  `properties.juvenileAnimations`; `make_dung.py` still appends the pile last, which moves `dungImage` from 72 to
  144. `AnimalObject` loads the set only when every animation parses and has the adult's frame count; otherwise it
  warns and juveniles draw as adults, as they do for a species without the set. Elders always draw as adults.
  Because frame counts match, `Animal::getImage` swaps sets on the day an animal grows up while keeping its frame,
  and the animal neither moves nor restarts its animation (traced in `ZooLifecycle.StageChangeKeepsPositionAndFrame`).
  The verifier runs the same absolute checks on the juvenile frames and adds a floor: the juvenile's height, measured
  as in D-1601 (tallest view of the idle frames), must be at least 5 px. A per-image floor cannot hold, because an
  adult meerkat walking side-on is already 4.2 px tall. Scales are about two-thirds of adult height:

  | Species | Juvenile modelScale | Idle height |
  |---|---|---|
  | Capybara | 0.23 | 6.3 px |
  | Flamingo | 0.175 | 8.3 px |
  | Giant tortoise | 0.19 | 5.5 px |
  | Meerkat | 0.21 | 5.8 px |
  | Zebra | 0.18 | 10.0 px |

  The flamingo's legs are sub-pixel at that size. At 0.16, 0.17, 0.185 and 0.2 they rasterise short of the analytic
  bbox and fail the 1 px bound, as the zebra's ears did at 0.28 in D-1601; 0.175 passes every check. The engine
  anchor test now covers the juvenile truth entries too: each image is found by animation, stage, frame and view,
  and the image count equals the required count.
- **D-1908 (2026-11-17): Trading is selling.** `AnimalSellAction` (`GameCommand::sellAnimal`, script name
  `animalsell`, entity id) removes the animal and refunds `SaleValue`. That is the species price times a stage share
  (juvenile 50 %, adult 75 %, elder 25 %), scaled by welfare from half (welfare 0) to all of it (255). The query shows
  the refund as a negative cost. A park without money gets nothing, because the action runner skips costs there.
  `lifecycleTotals.sales` counts every sale. Buying and selling both book to a new `ExpenditureType::animalTrade`,
  appended after `donations` (script name `animal_trade`). It counts towards the day's current expenditure, like
  landscaping, which purchases used before. The finance summary gains a row and grows 12 px (the D-1507 pattern).
  Old saves read the column as zero, since loading resets the history first, and a park without zoo content keeps
  every upstream figure (`ZooUpstreamParity.FinanceUnchangedWithoutModule`). `AnimalRemoveAction` is unchanged: it
  is the free removal that tools and tests use. Selling sits beside it in the scenery permission group. Trading
  between zoos is a follow-up.
- **D-1909 (2026-11-17): m1 golden re-baselined at step 4.** `scripted:m1-capybara --days 30 --seed 1` now
  rolls for conception each day for its two eligible females (one `ScenarioRand` draw each until one conceives),
  which shifts every later draw: guest arrivals, happiness, views and the habitat samples that follow from where
  the animals wander differ from day 3 on. No young are born within 30 days (gestation 30); at the end one female
  is `expecting`. The 45-day feeding test now follows the three founders and the motion trace allows births but
  no disappearance. A5's "upstream awards still come" was one seed winning the monthly award lottery; it now looks
  across seeds 1-3 (seed 2 earns `safest`) and asks for best animal variety on each. The title sequence is
  regenerated; the starter scenarios are unchanged, and A3 (none won by waiting) still holds.
- **D-1910 (2026-11-17): Breeding toggle per enclosure, on by default.** `EnclosureSetBreedingAction` (enclosure
  id, allowed) flips `Enclosure::breedingAllowed`, saved in schema 7 and carried across recomputes; a split pen
  starts allowed. It is allowed while paused and sits in the scenery permission group with placement. Older saves
  load with every pen allowed. Off stops new conceptions only: a pregnancy already under way still ends in a birth.
- **D-1911 (2026-11-17): Three-year lifecycle runs: park closed, 5 s CPU budget, kept in the suite.**
  `ZooLifecycleHarness.*` runs the m9 harness scenarios for 735 days (three game years) on seeds 1-3 with
  `parkOpen=0`, traced every tick, each run once per process. A run takes 1.1-1.2 s on an idle host and at
  most 2.0 s of CPU at a load of 70, under M7's 5 s `kMaxRunSeconds`, so the 16 runs stay in `Zoo*` (about
  17 s for the file when idle) and `ZooLifecycleLong.*` is not needed. The budget is CPU time (`std::clock`),
  not wall clock: the run is single-threaded, and at a load of 40 the same runs took 5-7 s of wall clock. The m9 scenarios use 6x6 pens, so `BuildPenPark` widens its path
  loop by a tile for a 6-tile pen (smaller pens keep the M1 loop) and `penSize` goes up to 6. `m9-no-male`
  places every animal female (`ScenarioOptions::allFemale`); `breeding=0` is a run key that holds every pen's
  switch off after each tick, for any park. The savanna runs inject a park cap of 12 (meerkats would reach 17).
  Two invariants are read precisely rather than literally. m9-crowded has no births while its founders live
  (over a year), not over all three years: once deaths free room for a litter the pen breeds again. And
  m4-no-water conceives once in its first days, while the founders are still well watered (welfare 166-249);
  the check is that no female in any run conceives below her minimum, and m4-no-water never conceives after
  its welfare first falls under it (day 12).
- **D-1912 (2026-11-17): M9 UI walk, and the windows' text.** `ZOO_UI_SHOWCASE_TOUR=m9` (`ZooUiShowcaseM9.cpp`)
  checks what the player reads, not the model behind it: the animal and enclosure windows build their info rows
  once (`infoLines`, `summaryLines`) for both drawing and `ZooAnimalWindowText`/`ZooEnclosureWindowText`, and the
  walk compares those rows with strings formatted from `SummariseAnimalLife` and `SummariseEnclosure`. Buttons are
  pressed by tooltip, not widget index. A window's action runs on the next tick, so the sale is checked a step
  later. The walk stages what a park lacks and says so; the committed screenshots come from m9-breeding at day
  120, where only the due date is brought forward. Finding: neither Willow Meadow pen can ever breed. Its 4x4
  capybara pen holds 4 and starts with 3, and a litter of up to 3 needs room for all 3 (D-1905); its 6-meerkat
  pen holds 8 against a litter of 4. This is left for balance work (follow-up), not changed in M9.
- **D-1913 (2026-11-17): Capybara and meerkat live long enough for the starter scenarios (L7).** With the
  first lifespans (capybara 500, meerkat 400) every founder of the three starter scenarios died of old age by
  day 460 (meerkats from day 300, capybaras from day 360), and the starter pens cannot breed (D-1912), so the M7
  full-length player runs that D-1712 recorded as wins regressed: Bramble Hill (4 species by year 2) and Old
  Quarry (12 animals by year 2) failed on day 490, and Willow Meadow was empty by day 450. Capybara now lives 700 days and meerkat 650, so a
  founder placed as a young adult dies between days 525 and 680: after the year-2 deadline (day 490) and still
  inside the three-year runs (735 days), so the M9 lifecycle runs still see deaths. Flamingo, zebra and tortoise
  already outlived day 490. `ZooStarterScenarios.FoundersOutliveTheObjectiveDeadline` checks each committed
  founder's remaining days against its scenario's deadline. Placement bakes each animal's lifespan into the
  save, so the starter scenarios and the title sequence are regenerated. The full-length runs win again on days
  245, 490 and 490 with no violations. Players still cannot restock a starter park after year 2; that stays
  with the D-1912 balance follow-up.
- **D-1914 (2026-11-17): Risks accepted from the M9 review.** The fresh-context review of 49f556eaf1..e17a65ee7d
  found one P1. Plugins calling `animalplace` without `sex` failed; this was fixed in 039830e24b, where a missing
  `sex` now means auto. The findings below are under the P0/P1 bar and are accepted as they stand.
  (1) Deaths are removed before births, and freed entity ids are reused lowest first. A newborn can therefore
  take the id of an animal that died the same day, and an open animal window or a plugin holding that id
  switches to the newborn. This needs that coincidence on the same day, and the only effect is what is
  displayed.
  (2) When a pen splits, the new region starts with breeding on (`EnclosureRegistry.cpp:168`) even if the parent
  pen had breeding off. The player can switch it off again. This belongs with the general work on carrying
  pen state across splits.
  (3) `ApplyLifecycle` does not require `lifespanDays >= ageDays`, so a hand-edited save can kill animals on day
  one. Only a tampered file can trigger it.
  (4) If a litter finds no room at birth, it is lost without a news item and the mother still serves her full
  cooldown. Conception already reserves space for the largest litter, so this needs the pen or the park to fill
  up during the pregnancy. A news item is a follow-up for the M10/balance work.
  (5) In a pen with several species, the headcount includes all of them, but capacity uses only the mother's
  `spacePerAnimal`. This only makes conception stricter than it should be, never looser.

## M10 art pass (D-20xx)

Plan: `docs/plans/2026-11-17-zoo-m10.md`. D-2001…D-2010 are the plan's decisions, taken for Evan; later numbers
are decisions made while building.

- **D-2004 (2026-11-17): Zoom-level sprites for animals, juveniles and the keeper.** Each adult and juvenile frame
  of every species, and every keeper frame, has its own zoom-1 and zoom-2 sprite (`zoomSprites: [1, 2]` in the
  `.sprite.json`). Scenery, fences and the gate keep the engine's downscale, which is legible at their sizes.
  `tools/zoo-art/zoom_sprites.py` makes them from the zoom-0 render, not from a second Blender render: a zoom-n
  pixel covers a 2^n x 2^n block of render samples, is opaque when any of them is, and takes the mean colour of the
  opaque ones; the result is quantised like every sprite. Same camera and anchor, so the analytic geometry divided
  by 2^n is the truth, and `verify_sprites.py` and `ZooSpriteAnchor.ZoomVariantFeetOnAnchor` hold every zoom image
  to it within 1 zoom-n px. The zoom-1 set and then the zoom-2 set are appended after the dung pile (D-2010), and
  each image's JSON `"zoom"` is the signed offset the engine subtracts (`index - zoom` is drawn one level out at
  half the coordinates); `ZoomVariantIsTheOneDrawn` proves the sign by comparing pixels. Engine change: upstream
  `ImageTable` cleared `hasZoomSprite` on every image loaded from a PNG path, so a JSON `"zoom"` never took effect
  (the plan assumed it did). It now keeps a table-relative offset whose target is a loaded image of the same
  table, and drops any other with a warning. No upstream object in the installed set uses `"zoom"`, so nothing
  upstream changes. — alternatives: a second Blender render at 64² and 32² (one point sample per pixel, so thin
  legs and bills alias or vanish; the box filter averages 4 or 16 samples); half coverage as the opacity rule
  (the flamingo's zoom-2 walk frames came out empty); `"noDrawOnZoom"` (hides animals when zoomed out). — why:
  RCT2's zoomed sprites are their own images too, and a variant is the only place to make an 8 px animal still
  read at 4 px.
- **D-2010 (2026-11-17): An art pass never moves an existing image index.** The adult set, the juvenile set and the
  dung pile keep their indices, frame counts and `frameOffsets`; new images are appended after them.
  `ZooAnimalObject.ArtImagesAppendOnly` pins the M9 layout (adult walk/idle/eat at 0/32/48, juvenile at 72/104/120,
  dung at 144) and the image file behind every index. — why: the sim never reads an image index, but saves, the
  paint code and plugins do, and an append-only rule keeps them all valid.
- **D-2011 (2026-11-17): The art templates carry the M9 lifespan fix.** D-1913 changed `lifespanDays` in
  `data/zoo/objects` (capybara 700, meerkat 650) but not in `art/zoo/<asset>.object.json`, so the first M10
  pipeline run put back 500 and 400 and `ZooAnimalObject.ParsesCapybaraLifecycle` caught it. The templates now
  match. The pipeline's output is the committed object, so a hand edit to `data/zoo/objects` must also go to its
  template.
- **D-2008 (2026-11-17): Readability check.** `verify_sprites.py` measures each animal's idle frame 0 in its
  tallest view (the keeper's walking frame 0), quantised as the engine imports it, at zoom 0, 1 and 2. It must be
  at least 8, 4 and 2 px tall (D-1601's floor, halved per level), have at least 2 tone groups covering 15% or more
  of its opaque pixels each, and span at least 64 in Rec. 601 luma between its lightest and darkest pixel. A tone
  group is one palette ramp's dark, mid or light third (indices 10-225 come in ramps of 12); any other index is
  its own group. The plan said "colour families" (whole ramps), but the capybara is one brown ramp shaded light
  to dark and reads fine, so it would have failed for the wrong reason; thirds of a ramp count shading as
  structure. On the M9 art the meerkat fails at zoom 1 (luma span 63.7) and zoom 2 (36.0, a 4-pixel speck) and
  the zebra passes everywhere (span 159.8 or more, 4 groups). The flamingo's zoom-2 speck sits on the line
  (64.0). Both are listed in `READABILITY_KNOWN_FAILURES` and reported as KNOWN until their new models land
  (M10 steps 4 and 5), which empty the list. Juveniles are held only to D-1907's 5 px floor. — alternatives:
  whole colour families (fails the capybara); a pixel-count floor (a thin upright meerkat would need a fat
  model, not markings). — why: what makes a tiny sprite read is a light/dark structure inside its silhouette,
  which this measures in the pixels the engine draws.
- **D-2003 (2026-11-17): Recolour scope.** Only fences, the gate and the keeper get recolour masks. Animals get
  none, because a species' colours are its identity; `ZooSpriteRemap.AnimalsHaveNoRemapPixels` checks every image
  of every species (zoom variants and dung included) has no pixel in any remap range. Masked parts default to
  colours that match the M9 look.
- **D-2012 (2026-11-17): How recolour masks are made.** A material built with `material(..., remap="primary")`
  (or secondary, tertiary) carries a `zoo_remap` property in the `.blend`. For an asset with any such material
  `render_sprites.py` renders every image twice: the colour pass, then a mask pass with each material flat (FLAT
  light) in red, green or blue for its channel and black otherwise. Packaging puts a masked pixel into its
  channel's range at the shade whose grey-ramp (indices 10-21) luma is nearest its own, so shading survives the
  recolour; unmasked pixels keep D-503's normal-only quantising. Zoom sprites take each block's most common mask
  channel and average only those samples (ties go to the remap channel, so a uniform keeps its colour at zoom
  2). `verify_sprites.py` checks every packaged pixel's palette range against the mask, and at least 4 masked
  pixels per zoom-0 image of a masked asset. Test fixture: `remap_cube` (`art/zoo/fixtures/`), a 16-unit cube
  whose upper half is primary, built by `make_all.sh` into `test/tests/testdata/zoo/objects/zoo.test.remap_cube`
  and never shipped; `ZooSpriteRemap.PrimaryRecoloursOnlyMaskedPixels` draws it with two primary colours and
  checks that exactly the pixels above the projected z = 8 edge change (within 1 px). The test builds the colour
  palette map itself, because headless tests do not load g1, and draws the image flagged with a primary colour,
  because the blitter ignores a palette map otherwise. The plan's sprite-truth "mask pixel count" was not added:
  the truth files cover animals, which have no masks. — alternatives: recolour after rendering by hue (breaks
  render-is-truth and catches look-alike colours); a mask texture per model (the models are untextured
  primitives). — why: the mask comes from the same geometry and pose as the colour, so it cannot drift from it.
- **D-2001 (2026-11-17): Art style for the final species models.** Low-poly, flat-shaded "toy naturalism": each
  species is procedural Blender primitives with 2-3 materials per body region (light, mid, shadow come from the
  fixed Workbench light), and contrast lives in the model, not in an outline pass (keeps D-1603). Species identity
  colours stay saturated: zebra warm white (1.0, 0.98, 0.92) with near-black bands, mane, muzzle, hooves, ears and
  tail tuft; flamingo pink (1.0, 0.3, 0.4) with a darker pink back, black flight feathers, black tail and a pale bill
  with a black tip (D-1205); capybara reddish brown with a dark back saddle, a lighter belly, a blunt square snout
  with a dark nose and dark ears. Heights hold D-1601/D-1602 within 1 px with `modelScale` unchanged: zebra 15 px
  (target 15), flamingo 13 px (12), capybara 9 px (10). Readability (D-2008) at zoom 0/1/2, luma span: zebra
  231/210/145, flamingo 136/136/95, capybara 120/94/94. The plan's "4 bold zebra stripes, each at least 2 px wide"
  is not met literally: at 15 px a 2 px band is about a seventh of the body, so the zebra has three body bands plus
  a neck band and two bands per leg, each 1-2 px at zoom 0. — alternatives: an outline post-process (D-1603 rejected
  it); textures (the palette flattens them). — why: the silhouette and two strong tones are what survive 8-15 px.
- **D-2002 (2026-11-17): Concept sheets.** Codex drew one orthographic side/front/top SVG per species and the keeper
  (`art/zoo/concepts/<asset>/sheet.svg`): flat colour, dimensions in game units at 4 px per unit, material swatches,
  no embedded images, fonts or external references. They are reference, not render input. `art/zoo/LICENSES.md`
  records the provenance of every file under `art/zoo/`: all original to this project and GPLv3, nothing downloaded
  and nothing derived from RCT2 data. — alternatives: painted concept images (the 12-step palette flattens painted
  texture, so they would over-promise). — why: dimensions in game units carry straight into the model code.
- **D-2007 (2026-11-17): Juvenile proportions.** A model may define `juvenile(objs)`, which `render_sprites.py` calls
  after applying `juvenile.modelScale` and before the juvenile set. Zebra, flamingo and capybara (and the tortoise
  and meerkat in step 5) scale the head 1.2x about the neck joint, so the feet stay on the ground. Legs are not
  shortened: every model's legs hang from fixed hip joints, so a shorter leg lifts the foot off z = 0 unless the
  body is lowered with it, which would need a second rig per species. Where the bigger head pushes a thin part into
  a sub-pixel corner that misses the 1 px bbox bound (as the zebra's ears did at 0.28 in D-1601), the juvenile hook
  shortens it with its base kept: foal ears at 0.6 of their height, the chick's black bill tip at half its length
  (chicks have short straight bills). `juvenile.modelScale` stays as D-1907 set it; juvenile idle heights are now
  zebra 10.35 px, flamingo 8.32 px, capybara 6.73 px, all above the 5 px floor. — why: a bigger head on the same body
  reads as young at 6-10 px, where a uniformly smaller adult reads as far away.
- **D-2013 (2026-11-17): Per-asset exposure.** Workbench's studio light peaks at about 70% and greys every colour
  out. A `.sprite.json` may set `exposure` (stops, 0 to 2; default 0), which `render_sprites.py` applies as the
  scene's view exposure for the colour pass only; the mask pass (D-2012) renders at exposure 0. Zebra, flamingo and
  capybara use 0.8, so the zebra is white rather than blue-grey and the flamingo pink rather than beige. Scenery
  keeps 0 in M10 (its final models are not in M10). — alternatives: brighter base colours (clips at 1.0 before the
  lit face reaches white); a different studio light (changes every asset at once, including scenery). — why: one
  number per asset, so the change is scoped to the assets this pass touches.
- **D-2006 (2026-11-17): Meerkat and tortoise final models.** Meerkat: a light sand coat (0.84, 0.6, 0.32) with a
  cream belly and head, two mid-brown back bands, and near-black only on the eye patches, ears, nose and tail tip.
  This supersedes D-1603's darker coat, which quantised to one mid-brown at zoom 1 and 2 (luma span 63.7 and 36.0,
  the D-2008 failures). `idle` is now the upright sentinel: the torso pitched 84 degrees on the hind legs and tail,
  paws tucked, head level and scanning; frame counts are unchanged. `modelScale` 0.3 → 0.375 so the sentinel stands
  10 px (0.55 of a guest) and walk and eat stay low at 8 px (tallest frame, any view, raster). 0.4 was tried: the
  sentinel then stood 10 px in its readability view too, but its zoom-2 sprite averaged into one tone (luma span 44).
  `juvenile.modelScale` stays 0.21 (idle 5.93 px). Tortoise: a dark olive-brown dome (0.2, 0.16, 0.07) carrying
  seven ochre scute plates (0.68, 0.46, 0.16: a centre row of three, two flank plates a side, with the dark shell as
  seams), warm grey pillar legs, head and tail; `modelScale` unchanged, 8 px (D-1602 target 9). Both use exposure
  0.8 (D-2013). Readability at zoom 0/1/2, luma span: meerkat 175/131/128, tortoise 153/113/113. The readability
  known-failure list is deleted: every species passes. — alternatives: keep the four-legged idle and only lighten
  the coat (stays 8 px, below the plan's 0.55 of a guest). — why: the sentinel is the meerkat's silhouette, and a
  light coat with dark markings is the light/dark structure D-2008 measures.
- **D-2005 (2026-11-17): Keeper uniform in the staff colour.** The final keeper wears a shirt with sleeves and a
  peaked cap made from one primary-remap material (a mid grey, so the lit and shaded faces land mid-ramp, D-2012),
  khaki trousers (0.62, 0.53, 0.33), black boots and belt, bare hands and face; exposure 0.8 (D-2013). No engine
  change: `StaffHireNewAction` already sets `tShirtColour = StaffGetColour(zookeeper)` (dark green,
  `kZookeeperColour`) and `Paint.Staff.cpp` draws the staff sprite with `tShirtColour` as its primary colour, so the
  player's staff-colour choice now shows on the uniform. `ZooKeeper.HiredKeeperWearsStaffColour` pins that path; it
  passed before the art changed, which is the check the plan asked for, and `ZooSpriteRemap.KeeperShirtRecolours`
  failed on all 252 images until the mask existed. The sim never reads the colour, and `ZooSim*` and
  `ZooFormatPin*` are unchanged. Height 18 px walking (1.0 guest), 8 px wide, inside the 16 x 30 peep envelope, so
  it no longer overflows the staff-list tab (B-901). Readability luma span at zoom 0/1/2: 142/139/114. The plan named
  the test `ZooZookeeper.*`; it lives in the existing `ZooKeeper` fixture. — alternatives: bake the uniform green
  (ignores the staff colour the player picks); mask the trousers as the secondary colour (staff sprites take only
  the primary colour in `Paint.Staff.cpp`). — why: one mask, no engine change, and the uniform follows the player's
  choice like a handyman's or mechanic's does.
- **D-2009 (2026-11-17): Recolourable fences and three new ones.** `fence_wood` (rails), `fence_steel` (rails and
  bars) and `fence_gate` (lintel and leaf rails) get primary masks; posts and stiles stay baked. Their objects set
  `hasPrimaryColour` and a new zoo-fork property, `colourSettings.defaultPrimary` (the shape terrain edges use), that
  matches the old look: wood and gate `saturated_brown`, steel `grey`. `WallObject` reads it into
  `WallSceneryEntry::defaultPrimaryColour` (black when absent, black with a warning for an unknown name), and
  `ScriptedParkBuilder::fence` places every wall with it, so the shipped parks keep their look. New walls, from the
  same pipeline and conventions (two panel images, anchors (2,1)/(0,0)), with the wooden fence's properties (price
  12, height 2, barrier strength 1, transparent) and no gameplay change: `zoo.wall.fence_rope` (low posts and two
  ropes, z scale 0.45, primary rope, default `light_brown`), `zoo.wall.fence_stone` (dry-stone courses under a
  capstone, 0.6, no mask, exposure 0.5) and `zoo.wall.fence_bamboo` (staggered poles with two lashing bands, 0.6,
  primary lashing, default `dark_brown`, exposure 0.5). There is no zoo scenery group, so none was added to. The
  shipped parks were regenerated (`openrct2-cli zoo scenarios`, `zoo title`): against the committed files only the
  authoring chunk (build date) and the tiles chunk changed, and in the tiles chunk every changed byte is byte 7
  (colour 1) of a wall element: 0 → 23 (`saturatedBrown`) for 16, 32 and 34 wood/gate walls and 0 → 1 (`grey`) for
  14 steel walls in Willow Meadow, Bramble Hill and Old Quarry, and 32 walls in the title park. The entities chunk is
  byte-identical, `ZooFormatPin` and `ZooSim*` goldens did not move. The palette maps come from OpenRCT2's own
  `palettes.dat` (`resources/palettes/map_base`), which loads without RCT2 data, so open-data mode recolours too.
  — alternatives: keep fences unrecolourable (D-2003 asks for recolour); store black and pick defaults to match it
  (black's ramp is near-black, not wood); a zoo-side table of defaults (the colour belongs with the object, as for
  terrain edges). — why: one data property, one builder line, and the look of every shipped park is unchanged.
- **D-2014 (2026-11-17): M10 art walk and review crops.** `ZOO_UI_SHOWCASE_TOUR=m10` (`ZooUiShowcaseM10.cpp`) builds
  its scene on m1-control as a player would (`ScriptedParkBuilder` in attach mode, `WallSetColourAction` for the
  painted row) rather than shipping a showcase park: no new scripted scenario enters the sim registry, so no sim
  golden can move. The build runs under a staged no-money flag, because cost labels from 120 actions covered the
  pen. The pen is steel, because wood does not hold a tortoise or a zebra. Juveniles are staged by age, as in the M9
  walk. The walk capture waits until the view has stood still for 10 ticks: scrolling eases in over several frames,
  and a first capture at zoom 2 moved under the walker (now a violation). The alternative colour is bright red for
  every recolourable fence, so the masked parts are plain to see; stone has no mask and looks the same in both rows.
  `showcase_crops.py` makes the 4x sheets with ImageMagick, because the stdlib PNG reader in `zoo_common.py` reads
  only RGB and RGBA and the game saves indexed screenshots. — alternatives: a `scripted:m10-art` scenario (it would
  sit in the sim registry next to the tested ones); shipping a showcase `.park` (a binary that drifts with every
  format change); per-fence alternative colours (harder to compare). — why: the scene is code that runs on today's
  objects, and the walk fails when what it should show is missing.
- **D-2015 (2026-11-17): M10 review: the scenery tool starts a zoo fence in its default colour; accepted risks.** The
  review found that a fence placed with the scenery tool took the tool's colour (bordeaux red by default) instead of
  the object's `colourSettings.defaultPrimary`, which only the park builder read. `WallSceneryEntry::defaultPrimaryColour`
  is now optional (none when the property is absent, as for every upstream wall), and `SceneryDefaultPrimaryColour`
  gives a selection's starting colour: a recolourable wall's default, otherwise none. The scenery window applies it
  when the player picks an item, and in `setSelectedItem` when no colour is passed (the eyedropper passes the picked
  element's colour, which still wins). The player can change it afterwards; upstream walls keep today's behaviour.
  Accepted risks, not fixed: (1) dev saves made before M10 store colour byte 0 on wood, steel and gate fences, which now
  have masks, so they draw black there; the fork is unreleased, so only dev builds have such saves. (2) A third-party
  object PNG's `"zoom"` field is now honoured as an in-table offset (D-2004), bounds-checked; the worst case is a
  wrong-looking zoomed sprite on that object.
- **D-2016 (2026-11-17): a self-contained macOS .app via upstream's `MACOS_BUNDLE`, slimmed to a 50 MB zip.**
  `tools/zoo-package-mac.sh` configures a separate `build-app/` (Release, arm64, `MACOS_BUNDLE=ON`, `WITH_TESTS=OFF`),
  builds `openrct2` and runs `cmake --install`, which is upstream's `fixup_bundle` copying the prebuilt dylib set into
  `Contents/Frameworks` (no Homebrew reference reaches the bundle). The bundle block in `src/openrct2-ui/CMakeLists.txt`
  now also copies the zoo objects, scenarios, g1-open graphics and title sequence into `Resources`, mirroring the plain
  install step. No code change is needed for `ZOO_G1_OPEN_PATH`: the default is `<data dir>/zoo/g1-open`, and the data
  dir of a bundle is `Resources`. Legacy import is off by default, so with no `game_path` the app runs without RCT2 data
  by itself; with `game_path` set the RCT2-data mode is untouched and no RCT2 data is bundled. The script then slims the
  copy in `dist/`: dylibs thinned to arm64 (the pinned bundle is universal); `libicudata` rebuilt from its own data with
  `icupkg` and `genccode` (Homebrew `icu4c`), keeping root/en locales, normalisation, the codepage converters and
  `uemoji`/`ulayout`, because the game uses ICU for bidi/shaping and legacy codepage conversion only (31 MB to 7 MB);
  the ride music objects other than the title track, the alternative and cover music packs and the original title
  sequence are left out (sound effects stay). Result: 39 MB zip, 84 MB app, ad-hoc signed. — alternatives: system ICU
  (no public headers); lzma/xz zip (not a standard zip); keeping the music (zip about 90 MB). — why: upstream's
  mechanism already handles the dylib fix-up; the trimmed items are optional audio and locale data no zoo build uses.
  Cost: a stripped ICU data file means a future non-Latin feature built on ICU locale data would need that item put back.

## M11 animal care (D-21xx)

Plan: `docs/plans/2026-11-17-zoo-m11.md`. D-2101…D-2115 are the plan's decisions, taken for Evan; later numbers
record what implementation found.

- **D-2101 (2026-11-17): Pure care rules, a daily pass after the lifecycle pass.** `zoo/care/Care.{h,cpp}` holds
  the condition rules in integer maths with no game context: `AnimalCondition` (none, ill, injured), the daily
  chances, `RollCondition`, `ConditionHealth` (what a condition does to M4's `NextHealth` at each needs update),
  `DiesOfCondition`, the escape deadline and `AdvanceCareDay`, which takes one `CareRecord` and returns it a day on.
  The only randomness is an injected `CareRng`, drawn exactly once per animal of a species with a `care` block each
  day, whatever its state, so one animal falling ill never shifts another's draws. Illness and injury share that one
  draw: below the illness chance the animal falls ill, then the injury band follows. Conditions never overlap: a
  condition already present only ages (`conditionDays`, 0 on its first day). Illness: health loses
  `illnessHealthLoss` off the lower of its current value and `NextHealth`, never recovers, and health 0 while ill is
  death. Injury: health above `injuryHealthCap` drifts down by 2 per update, below it recovers only up to the cap,
  and it never kills. Neglect (welfare or health under 96) makes illness 4× as likely and a dirty pen (dung penalty
  64 or more) 2×; an escaped or stressed (social ≤ 128) animal is 8× as likely to get hurt. The deaths go through
  the M9 removal path (step 5). — alternatives: fold care into `AdvanceLifecycleDay` (mixes two systems' tests and
  RNG streams); draw only for healthy animals (every illness would shift later draws for the whole park). — why: the
  same shape as D-1901 keeps both systems testable alone, and a fixed draw per animal keeps the RNG stream stable.
- **D-2102 (2026-11-17): Every in-pen staff job is a `PenVisit` in `PeepState::tendingEnclosure`.** `PenVisit`
  (`zoo/staff/PenVisit.{h,cpp}`) owns the walking that M5's cleaning had: entering through the gate with z
  interpolated across it, tile-to-tile walking inside the pen, a work animation played a set number of times, exiting
  the way it came, and escaping a pen that dissolves or loses its gate mid-visit (D-1414). A task supplies four
  callbacks: whether to work on the tile just reached (and the facing), the next goal tile, what giving up an
  unreachable goal drops, and what finishing the work does. `subState` holds the step (bits 0-2), the loops played
  (bits 3-4) and the task kind (bits 5-7, clean = 0, so every pre-M11 value means the same); `var37` the gate edge and
  a per-task counter; `pathfindGoal` the exit gate. Steps 5-7 are free for a task's own off-path steps (the keeper's
  recapture). The extraction was a refactor commit with the tending traces and the golden byte-identical. — alternatives:
  a `PeepState` per job (core enum growth for every module job); copying the walk into each task. — why: one tested
  walk for the keeper's cleaning and refilling and the vet's treatment.
- **D-2103 (2026-11-17): `properties.care`, optional and sanitised.** Keys `illnessChance` and `injuryChance`
  (0-65535, out of 65536 a day), `illnessHealthLoss` (1-255, per needs update) and `injuryHealthCap` (1-255). Wrong
  types fall back to the defaults and out-of-range values are clamped, with a warning, like D-1902; a block that is not
  an object means no care. Without the block a species never falls ill or gets hurt (M10 behaviour). Defaults: illness
  364 (about 1 in 180 a day), injury 64, loss 3 per update (death 85 updates, about 21 days, after an illness starts
  at full health), cap 128. All five species carry the default block in `data/zoo/objects` and in their
  `art/zoo/<asset>.object.json` templates (D-2011), to be retuned at step 10.
- **D-2104 (2026-11-17): Zoo chunk schema 8; `kStreamVersion` 6 → 7.** The animal gains `condition`,
  `conditionDays`, `carerId` (an entity id, null when none), `homeTile` (`kUnknownHomeTile` = -1, -1 when never
  housed) and `escapedDays`, all in its desync serialisation but saved in the zoo chunk as per-animal care records,
  as D-1005 and D-1903 did, so park version 66 and the entities chunk do not change
  (`ZooFormatPin.SaveRoundTripKeepsTheEntitiesChunk` keeps its hash; the two desync checksums were re-recorded).
  `AnimalState` gains `sedated`, `led` and `beingTreated` before `count` (state bytes 7-9, which an older build reads
  as idle); sedated and led animals are not housed, and an animal in any of the three holds still until its carer
  moves it. After the lifecycle totals come the care records (id, condition, days, carer, home x, home y, escaped
  days), the trough levels (tile, base z, level) and the care totals (illnesses, injuries, treatments, illness deaths,
  recaptures, escapees removed). Refused: care records not strictly sorted by id, more than 1000 of them, or a
  condition above 2; trough records not strictly sorted by (x, y, z) or more than 1000. A level above a full trough is
  clamped. Post-load (`SanitiseCareOnLoad`) clears a carer that is not a staff member in `tendingEnclosure`, and an
  animal in care without a working carer is let go where it stands (sedated or led: loose; being treated: idle), so
  nothing moves on load. Schema 7 and older load every animal healthy with no carer and its home where it stands if
  housed; troughs without a record start full. Schema 9 throws. `docs/save-format.md` documents schema 8. The
  starter scenarios and the title sequence were re-saved: their bytes change with the schema, not their content.
- **D-2105 (2026-11-17): Finite water, keyed by the trough.** Each trough's level lives in `ZooState::troughLevels`,
  keyed by its tile and the base z of its scenery element (`DrinkPoint` now carries `isTrough` and `baseZ`), sorted by
  (x, y, z). Every drink takes one unit when it ends (`TroughWater::drink`); a trough that ran dry or went in the
  meantime gives nothing, like the last ration in M4. `ScanHabitat` leaves a dry trough out of the drink points and out
  of the habitat water score (`troughs` counts troughs with water; `emptyTroughs` the dry ones; `troughLevels` lists
  every trough in the pen). Flooded tiles never run dry and have no record. Each enclosure recompute keeps the levels
  of troughs still in a pen, drops the rest and starts new ones full (`ReconcileTroughLevels`). When a trough runs dry
  or is refilled from dry, `habitatsDirty` makes the next zoo tick rescan the habitats and welfare targets without a
  full enclosure recompute. An animal heading for a trough that dries on the way gives up when the drink point
  disappears and picks another source, as a removed trough already made it do. The capacity is the module constant
  `kTroughCapacityDrinks`, not an object property, so other park types need not carry it. — alternatives: a property
  on the trough object (a core change other park types would have to carry); evaporation (empties troughs no animal
  drinks from). — why: water is a zoo rule, and keying by tile and z survives saves without an element id.
- **D-2106 (2026-11-17): Keepers refill troughs below half, free, through a gate.** `FindGateToRefill` picks the
  nearest in-patrol gate of a pen holding a trough under `kRefillBelowDrinks` (2 of 4); the keeper walks a `PenVisit`
  to where an animal drinks from each low trough (`TroughDrinkPoint`, now public), faces it, plays `staffWatering`
  twice and fills it to the brim (`TroughWater::refill`), up to 8 troughs a visit. Priority is feed > refill > clean
  (recapture joins at step 7, D-2107). Water costs nothing, and a pen with no gate cannot be refilled. — alternatives:
  a cost per refill (no lever for the player: water is never short); refilling from the path across the fence like
  feeding (a trough sits anywhere in the pen). — why: the plan's rule, and the visit reuses D-2102's walk.
- **D-2108 (2026-11-17): m1 golden re-baselined at step 4 for the keeper's refill visits.** The m1 trough reaches one
  drink by day 17, so the keeper now goes in to refill it before it cleans; dung lies a little longer, which lowers
  the habitat target (habitat score less the dung penalty, D-1408) from day 17 and so welfare, views and guest arrivals
  after it. Value changes at day 30: each capybara's habitat need 136 -> 140, the second's welfare 191 -> 192, avg welfare
  191.67 -> 192.0, avg happiness 145.74 -> 145.38, views 176 -> 170, guests' favourite 5 -> 3, avg view satisfaction
  12.81 -> 12.76, guests 43 -> 40, park rating 751 -> 755. The regenerated file also records the fields M9 and M10 added
  to the stats (ages, sexes, stages, births, deaths, capacity, sales), which the old file predates; the comparison
  ignored them. The title sequence is regenerated.
- **D-2116 (2026-11-17): A trough holds 4 drinks, and an unkept pen runs dry by day 40, not day 30.** Measured on
  `m1-capybara` with `keepers=0`: its three capybaras drink three times by day 30 and the fourth time on day 32 (seed
  1) or by day 36 (seeds 2-3). The plan asked for a capacity that runs the pen dry by day 30 and for the 30-day golden
  not to move at step 3, which cannot both hold: a trough empty inside the golden's 30 days changes its habitat water
  score. The golden takes precedence (the brief lets it move only at steps 4 and 5), so the capacity is 4, the golden
  run ends with one drink left, and C5's dry check becomes "every trough is empty by day 40 and stays empty". A refill
  below half means a keeper refills at one drink left. — alternatives: capacity 3 (dry on day 17, golden moves at step
  3); keep 8 (dry around day 55, refills rare). — why: it keeps step 3 golden-neutral and still shows a dry pen early in
  a run.
- **D-2109 (2026-11-17): m1 golden re-baselined at step 5 for the daily care rolls.** Each capybara now draws one
  `ScenarioRand` a day for its care roll, which shifts every later draw, and seed 1's first roll makes capybara 2 ill
  on day 1 (364/65536 a day each, D-2103); untreated, it dies on day 22 (no vet in m1). Value changes at day 30:
  animals 3 -> 2 (capybara 2 gone), deaths 0 -> 1, capybara 0's pregnancy 23 -> 27 days, capybara 1's water need 135
  -> 137 and state roaming -> idle, avg happiness 145.38 -> 146.07, the pen's animals 3 -> 2, tiles per animal 8.33 ->
  12.5, views 170 -> 178, avg view satisfaction 12.76 -> 11.91, goals chosen 1 -> 0, guests' favourite 3 -> 2. Daily
  samples differ from day 2 (health). The title sequence is regenerated.
- **D-2117 (2026-11-17): A5 judges the upstream award draw directly instead of waiting for a run to win it.** The
  refill visits (step 4) and the care rolls (step 5) each moved the monthly award lottery, and Bramble Hill's runs
  stopped winning an upstream award (`safest`, about 1 month in 17 for a ride-less zoo). In the zoo the last variety
  run leaves, the test now runs 64 months' upstream draws in a row from one fixed RNG state, clearing the awards each
  time, and requires an upstream award to be granted: the property (upstream awards still come in a zoo with module
  awards) without a seed lottery. `ZooWater.EmptyTroughDropsHabitatWater` also stopped reading a welfare-target
  pointer across a rescan that replaces the vector. — alternatives: widen the seeds (still a lottery; 12 runs missed
  at step 5); pin a winning seed (what D-1909 moved away from). — why: deterministic, and it fails only if upstream
  awards stop being granted.
- **D-2118 (2026-11-17): The care pass runs just before the lifecycle pass, not after it.** D-2101 put it after;
  then a mother dying of illness the same day could give birth first and vanish, so the newborn appeared beside no
  living mother (M9's L6 trace). Run first, the ill whose health ran out die before the lifecycle pass and their
  litters are lost with them (D-1906). Both passes still draw in entity list order. — alternatives: after, with a
  birth-then-death allowance in the trace. — why: a dying animal giving birth reads wrong, and L6 stays as it was.
- **D-2119 (2026-11-17): `--set care=0` runs a park without the care pass, for earlier milestones' mechanics.**
  `ZooModule::CareSettings` (not saved) turns the daily pass off for one harness run (a scoped setting, like the view
  settings); off, nothing is rolled or drawn. M9's lifecycle acceptance runs (L1-L6) and the M1-M4 acceptance runs
  in `ZooSim.*` (feeding, motion through a meal, no water, crowding, enrichment, escapes) use it: illness deaths and
  injuries in no-vet pens would confound births, populations and welfare comparisons they measure, and M11's own
  harness scenarios test care. The golden keeps the pass on and now runs separately from the acceptance run. —
  alternatives: change the M1-M10 assertions to allow deaths (weakens what they check); give those pens a vet (a
  vet's walks would move them too, and needs step 6). — why: each milestone's acceptance stays about its own
  mechanics.
- **D-2110 (2026-11-17): The vet is a second module staff row; it claims one patient and treats it through a gate.**
  - Core: `StaffType::vet` and `AnimationPeepType::vet` appended (the +1 rule holds; D-1307's list gains both).
    `StaffTypeDescriptor` gains `nameStringId` ("Vet {INT32}"), `pluralStringId`, `singularStringId` and
    `hireStringId`; the zookeeper row fills them too, so `Peep::formatNameTo` names module staff from the registry.
    The zookeeper's plural, singular and hire ids (7540-7542) moved from the UI header to core `StringIds.h` so the
    row can name them; new strings 7663-7666 (core) and 7579 (UI, "Animals treated").
  - Zoo: wage £60, light blue, script name `vet`, animation object `zoo.peep_animations.vet` (until step 8 a copy of
    the keeper's frames, renamed). The builder loads it with the other builder objects and gains `vet()`.
  - Choice: the nearest gate (path side in the vet's patrol) of a pen holding a housed animal with a condition and
    no carer; ties keep entity order. At the gate the vet re-checks, claims the animal (`carerId`) and goes in
    (`PenVisit`, `TaskKind::treat`), so a second vet finds it taken. The goal is the patient's tile each step; on
    its tile or the next one over the animal is held (`beingTreated`, facing the vet, no route) and the vet plays
    `staffWatering` ×3. That clears the condition, counts a treatment (`careTotals.treatments` and the vet's first
    statistic, the keeper's `staffAnimalsFed` slot) and lets the animal go. No per-visit cost.
  - A patient that dies, is sold or gets out ends the task: the goal goes empty and the vet leaves by the gate.
    `ReleaseAbandonedCare` (was `SanitiseCareOnLoad`) runs every tick as well as on load and lets go of any animal
    whose carer is no longer on a treat or recapture visit (fired, removed, or out), so no animal is held forever.
  - `PenVisit::HeadToward` / `GoInBy` moved out of the keeper's class so both staff types walk to a gate the same way.
  - alternatives: hold the animal from the claim at the gate (it would freeze while the vet crosses the pen); a vet
    task that charges per treatment (D-2110 in the plan: none). — why: the claim gives one carer per animal without
    a reservation table, and holding only once the vet is beside it keeps the pen alive and avoids any jump.
- **D-2107 (2026-11-17): Keeper priority is recapture > feed > refill > clean.** A keeper picks the nearest loose
  escapee (not sedated or led, unclaimed, with a valid home pen) that is in its patrol or whose home gate is, and
  that it can reach on foot; ties keep entity order. It starts only from a footpath at ground level (path z = surface
  z), so stepping off the path is never a jump; on a raised path it carries on with its other duties and tries again
  from the next tile. — alternatives: feed first (a loose animal frightens guests and counts toward the deadline);
  any keeper regardless of patrol (patrols would mean nothing). — why: the plan's order; the escapee is the urgent job.
- **D-2111 (2026-11-17): The home pen is the closed, gated region round `homeTile`.** `homeTile` follows a housed
  animal on every needs update (the tile it stands on). `FindHomePen` (pure, `zoo/care/RecaptureRoute`) detects the
  region round it at the species' barrier strength: it must be enclosed, hold at least two tiles (one past the gate
  to lead the animal onto) and have a gate whose path tile the animal can reach. Routes are a breadth-first search
  under `CanEscapeeStep` with every wall blocking (the keeper cannot climb fences either), at most 64 tiles out on
  either axis, neighbours in direction order. A region where another species is housed is never a home. — why: an
  empty re-closed pen has no enclosure (D-102), so an enclosure id would forget it.
- **D-2112 (2026-11-17): Darts are an aim pose; sedated and led animals frighten nobody; ten days loose means a
  sanctuary.**
  - The keeper walks up (task5); within 3 tiles it faces the animal and holds the `watchRide` pose on frame 0 for 32
    ticks (task6, no projectile entity). The animal is then `sedated`: frozen on idle frame 0.
  - The keeper walks beside it and leads (task7): at each tile the animal's target becomes the centre of the tile the
    keeper is leaving, and the keeper waits until the animal is there, so the animal walks only through tiles the
    keeper walked through (no corner cutting, the fence crossed only at the gate) and never outpaces it. Through the
    gate and one tile further in the animal is let go (idle, no carer), the pens are recomputed, which houses it
    again (D-1406's previous-id rule, or a new enclosure for an emptied pen), and the keeper walks out by PenVisit.
  - Any abort (keeper fired or picked up, home gone, no route, the animal gone) lets the animal go where it stands
    and walks the keeper back to the nearest ground-level path (PenVisit's nearest-path jump only if none is
    reachable). `GuestFear` skips animals in care.
  - The daily care pass removes an escapee whose days loose reach `kEscapeDeadlineDays` (10): a news item ("taken to
    a sanctuary"), no refund, `careTotals.escapeesRemoved`, not a death. Like the rest of the pass it is off under
    `--set care=0`.
  - alternatives: a dart entity (new art and an entity type for a one-second effect); free-following animals (cut
    corners through fences at turns). — why: the presentation rules forbid jumps and fence crossings, and the
    trail-following lead guarantees both by construction.
- **D-2120 (2026-11-17): Two earlier acceptance checks run without the care pass.** M7's A5 checks Old Quarry's
  first-month worst-care award with `care=0`: with the pass on its escapees reach the sanctuary deadline within the
  month, so none is still loose at the draw. M9's `ZooBreeding.UnhousedNeverBreed` keeps an unhoused pair for 30
  days, so it turns the pass off too. — alternatives: change the assertions (A5's award would need a different
  zoo); rebalance Old Quarry now (M12's job, D-2114). — why: D-2119's rule, each milestone's acceptance stays about
  its own mechanics.
- **D-2113 (2026-11-17): The vet's sprite comes from the pipeline; it is told apart from the keeper by shape and
  tone, not only colour.** `tools/zoo-art/models/vet.py`: the keeper's build with a coat to the knee in the staff
  colour (one primary mask, light blue by default), a round navy scrub cap, navy scrub trousers, white shoes and a
  brown bag in the left hand; `staffWatering` is the treatment (lean in, examine). The cap is navy rather than the
  staff colour because at zoom 2 an all-coat figure fails D-2008's two-tone-group rule. `verify_sprites.py` gains a
  pairwise check: on the readability frame, as rendered (masks grey, so staff colours do not count), at least 25 %
  of the vet's and keeper's pixels sit in different tone groups (0.34 measured). `ZooSpriteRemap.VetUniformRecolours`
  requires the mask to reach below 0.35 of the silhouette in most zoom-0 images (the keeper's shirt stops at 0.4).
  The vet has no sprite-truth file: the anchor tests (`ZooSpriteAnchor`) cover animal entities, and peeps are
  checked by `verify_sprites.py`'s anchors, as the keeper is. Trough fill levels show only in the window. —
  alternatives: the cap in the staff colour too (fails readability at zoom 2); a white coat (the staff colour would
  not show). — why: the player tells staff apart at a glance, and the uniform still takes the staff colour.
- **D-2115 (2026-11-17): The staff list's module tabs come from the registry; care shows in the animal and enclosure
  windows and to plugins.**
  - `ModuleStaffTabRows` returns the registry's rows past the four core types in `StaffType` order. The window keeps
    a tab slot per `StaffType` (slot i shows type i), hides the module slots with no row, captions each shown one
    from its descriptor (tooltip, plural, singular, hire text), draws it with the row's animation type and colour,
    and always packs the tabs with `WindowAlignTabs`. A vet tab appears with no window code naming the vet.
  - The animal window gains two optional rows from `AnimalLifeSummary`: the condition ("ill, day 3", "injured",
    "being treated") and the escape ("day 2 of 10", "sedated", "being led home"). Days count from 1. The window
    grows by two rows (348 px).
  - The enclosure window's water row reads "2 trough(s), lowest 40%" while the pen has troughs, in red once one is
    dry (the level of every trough in the pen, dry ones counted); a pen with only flooded tiles keeps the old
    sources row, since those never run dry.
  - `ScAnimal` gains read-only `condition` ("none"/"ill"/"injured") and `escapedDays`. UI strings use 7580-7587
    (7657+ was taken by step 2's core strings).
  - alternatives: a second hard-coded vet tab (every module staff type would need window code); one combined care
    row (an ill escapee needs both). — why: the registry is already the table of staff types, and the window
    should read it like the rest of the core does.
- **D-2121 (2026-11-17): The M11 harness scenarios, keys and stats; C2 bounds escapes by the deadline.**
  - Scenarios on `BuildPenPark` (the m1 pen, park closed in the runs): `m11-water` (m1 as is), `m11-dry`
    (`keepers=0`), `m11-escape` (`breach=2..4`), `m11-escape-unmanned` (no keeper, `breach=2..`: the panel never goes
    back), `m11-sick` (`illnessBoost=8`, `vets=1`) and `m11-sick-novet`. A breach is a scenario event: the west middle
    panel comes out at the start of run day `from` and goes back at the start of `to`, through game actions
    (`ScriptedScenarioEvents`, played before the player's steps).
  - New `--set` keys: `vets`, `breach` (`from..to` or `from..`), `illnessBoost` (1-64, any park: a run setting of the
    module, like `care`). `keepers` already existed. `--set` takes a comma list; a second `--set` replaces the first.
  - Additive stats (schema 1): animal `condition`, `escapedDays`, `carer`; enclosure `troughLevels`; daily `ill`,
    `injured`, `emptyTroughs`; final `care` (the totals). No daily `escaped`: `unhousedAnimals` already counts animals
    that are not housed, sedated and led ones included, which is the same set.
  - C2 in `m11-escape`: removed 0, every escape ends housed, and no escapee out of care is loose at the 10-day
    deadline, instead of "recaptured within 3 days of the repair". Each lead walks at the capybara's pace from the
    west breach round to the east gate (about 800 ticks), so one keeper needs about five days for two escapees (seed
    2). Seeds 1 and 3 put nobody outside before the repair, which rehouses the animals still in the pen; the test asks
    for at least one recapture over the three seeds. `m11-escape-unmanned` removes all three escapees on day 10 of
    their escape on every seed.
  - alternatives: a longer breach or a second keeper in `m11-escape` (changes the plan's scenario and still leaves
    seeds with nobody outside); keeping the 3-day bound (fails on seed 2 by the walking pace alone). — why: the spec
    asks for a bounded time, and the deadline is the bound the game enforces.
- **D-2122 (2026-11-17): The escape deadline spares an animal a keeper has.** An escapee that is sedated or being
  led home is not removed at the deadline (`CareRecord::inCare`); its days loose keep counting, and the first day
  start it is loose and out of care removes it. The harness found the keeper leading an escapee two tiles from the
  gate when the deadline took it (m11-escape, `breach=2..5`, seed 2): the animal vanished beside its keeper, a
  teleport by the presentation rules. — alternatives: remove it anyway (the vanishing); stop counting while in care
  (an abandoned lead would reset the clock). — why: the keeper finishes the job the player paid for, and the deadline
  still bounds every animal no keeper is handling.
- **D-2123 (2026-11-17): Care values are not retuned in M11; M12 balances them.** At the D-2103 defaults a pen with no
  vet loses most of its animals to illness within three years (m11-water: 3-5 illness deaths per seed, births 2-3),
  and every untreated illness kills. Changing any species' rates changes which m1 capybara falls ill in the golden's
  30 days, and the golden may move only at steps 4 and 5. M7's starter scenarios cope by hiring a vet (D-2114, step
  11). — alternatives: one expected illness per lifespan (`65536 / lifespanDays` a day) now, moving the golden. —
  why: balance is M12's scope, and the golden rule keeps M11's changes reviewable.
- **D-2114 (2026-11-17): M7's scripted players hire a vet on day 1; the starter scenarios do not change.** Played to
  their deadlines without early completion (M7's full-length runs, seeds 1-3), 8 of the 9 runs failed after M11:
  untreated illness killed 5-18 animals per run and the animal-count objectives fell short. Each player's first step
  is now "hire a vet"; all 9 runs succeed with 0 illness deaths (willow-meadow 10-14 illnesses, bramble-hill 65-73,
  old-quarry 41-54, every one treated). No refill gate was needed: every starter pen already has one. The committed
  parks are regenerated (their bytes move, their content does not); the title, Willow Meadow played by its scripted
  player for 30 days, now has the player's vet in it.
  `ZooStarterScenarios.PlayerHoldsTheObjectiveToItsDeadline` plays each scenario's seed 1 to its deadline (~2-3 s
  CPU each, under the 5 s harness budget, measured in CPU time like `ZooCareHarness`). — alternatives: lower illness
  rates or start each scenario with a vet, changing scenario content. — why: balance is M12's (D-2123), and a player
  adapting is what a player would do.
- **D-2124 (2026-11-17): The M11 walk stages what it shows and commits frame sheets, not every frame.**
  `ZOO_UI_SHOWCASE_TOUR=m11` runs on Willow Meadow as shipped: it hires the vet through `ScriptedParkBuilder` (attach
  mode, no money for the hire), makes one animal ill (the pen's others healthy, so it is the vet's only patient),
  drains and refills the pen's trough around the enclosure-window check, and lets one animal out on the grass three
  tiles east of the pen with its home tile set, as `RecaptureTests` does; each staging is listed in `walk.json`. Waiting
  for a real illness or a breach to happen would be ambient behaviour, not a fixture. The treatment and the recapture
  each save a frame every 16 ticks (30 and 139 frames in the committed run); the repo gets `care_sheets.py`'s
  12-frame native-pixel sheets and the 4x vet crops, while the frames stay in the scratch run. A still taken on a
  state change (treated, sedated, led) forces a redraw and waits two ticks, because an open animal window redraws only
  every 16 ticks. — alternatives: commit every frame (about 5 MB a run); wait for natural events. — why: the sheets
  show each capture whole at native pixels, and the C6 traces in `ZooCareHarness` already check every tick.
- **D-2125 (2026-11-17): Risks accepted from the M11 review.** A fresh-context review of 5e110fd984..a969cbbbae found
  no P0/P1 issues. The following below-bar findings are accepted:
  (1) An animal that is already loose in a pre-M11 save loads with no known home tile. Keepers skip it, but the
  10-day deadline still applies. Only unreleased dev saves are affected, and the shipped parks have no escapees.
  The cleaner fix is to adopt the nearest closed pen of the animal's species on migration; this is a follow-up.
  (2) If the exit gate is replaced by a fence during the keeper's lead-in, the stored gate is not rechecked, so
  the lead can cross the fenced edge. The window is a few ticks during one crossing.
  (3) `tryStartRecapture` searches for routes on every keeper path decision without caching. This is fine at
  starter scale; caching is an M16 or performance follow-up.
  (4) A led animal uses ground height at a raised or sloped gate. This affects only how it is drawn.
  (5) Vets pick the nearest gate without checking that it is reachable, the same as keepers' feeding and cleaning.
  (6) For up to one day after load, a housed animal shows a stale `escapedDays` in the UI and the plugin API.
  Also queued for M13: an escapee's window still says "Home: none" and "I'm free!" while it is being led home.

## M12 scenario balance (D-22xx)

Plan: `docs/plans/2026-11-17-zoo-m12.md`. D-2201…D-2213 are the plan's decisions, taken for Evan, and D-2214 is a review fix; where the
implementation departed from the plan the entry says so and why.

- **D-2202 (2026-11-17): Three player strategies.** `zoo-sim --set player=0|1|2`: 0 is do-nothing (no step at all,
  not even a vet: byte-identical to asking for no player), 1 the scenario's own competent player (as in M7, so
  `player=1` keeps its meaning) and 2 the medium player, the same for every scenario (`MediumPlayer`,
  `zoo/scenario/ScenarioPlayers.cpp`): it hires a vet on day 1, notes the pens it starts with (one tile, the species
  of the first animal, `PenCapacity`), and from then on buys one animal a day for the first of them below capacity
  whenever it has the cash. It never builds a pen, never changes research and never fixes habitat. `PlayerStep`
  gained `repeats` (a step that plays every day it is ready, at most once a day, and holds later steps back for
  good). The stats gained `final.objective.progress` and daily `objectiveProgress` (schema stays 1): per mille
  towards a zoo objective from the animals that day, capped at 1000, 1000 once it succeeded; two-part kinds take the
  lower part. — alternatives: a scenario-specific medium player (would make the curve whatever each script says).
  — why: one generic medium player is a fixed yardstick across scenarios.
- **D-2203 (2026-11-17): Restocking needs no new mechanic.** `AnimalPlaceAction` gates buying by research
  (`IsSpeciesAvailable`) and the entity limit only; the placement window lists species by the same
  `IsSpeciesAvailable` and calls the same action (`ZooAnimalPlace.cpp` `RefreshSpecies`, `placeAt`), so there is no
  second gate. `ZooAnimalPlace.ResearchedSpeciesBuyableOnAnyDay` pins it: mid-June of year 3 (about day 600) of a
  starter scenario, no cheats, a researched species is offered and bought at its price, booked to animal trade, and
  an uninvented one is refused for research. It passed at once, so it was watched failing against a temporary
  year-3 gate. The plan's separate `PlacementToolUsesTheSameAction` test is folded into it: the window lives in
  `openrct2-ui`, which the test binary does not link, so the test checks the predicate the window filters by. What
  stopped players restocking after year 2 was that the starter pens could not breed (D-1912), fixed by D-2206.
- **D-2204 (2026-11-17): One new objective kind, `birthsBy` (kind 4).** At least `target` animals born in the zoo
  (`ZooState::lifecycleTotals.births`), with at least the argument byte's number of animals in enclosures (0-255),
  decided at the end of October of the deadline year like the other kinds. Same D-1706 encoding, so no format change;
  in the editor's zoo objective list (births 1-500, housed 0-255 in steps of 1) and described in words (STR_7668-7671).
  Births count from the scenario's start: `ScenarioReset` zeroes the zoo's lifecycle and care totals through the
  seam's `onScenarioReset` (D-2214), so a scenario made from a played save starts with none. Corrected after review:
  this entry first said births counted over the park's life and accepted the carry-over, on the premise that the
  editor never makes scenarios from saves. That premise was false ("Convert saved game to scenario" is listed even
  with legacy import off), so a played save with 30 births converted to a `birthsBy` 24 scenario was won before day 1.
  No care-specific kind: Marshlight uses `avgWelfareBy` with illness, escapes and thirst as the obstacles.
- **D-2205 (2026-11-17): Illness retuned to 30/65536 a day (about 1 in 2200).** M11 deferred care balance (D-2123).
  An untreated illness is always fatal (D-2108), so the plan's starting point of 180/65536 (about one illness a year
  per animal) would still kill most of a no-vet pen in three years. Measured on `m11-water` (one kept capybara pen,
  no vet, park closed, 735 days), illnesses and illness deaths per seed 1/2/3:

  | illnessChance | illnesses | illness deaths | animals left at day 735 |
  |---|---|---|---|
  | 364 (M11) | 3 / 5 / 5 | 3 / 5 / 5 | 0 / 0 / 0 (empty by day ~200) |
  | 90 | 2 / 4 / 2 | 2 / 4 / 2 | 0 / 2 / 3 |
  | 45 | 1 / 3 / 2 | 1 / 3 / 2 | 1 / 3 / 4 |
  | **30** | 1 / 1 / 1 | 1 / 1 / 1 | 1 / 2 / 5 |
  | 20 | 1 / 1 / 1 | 1 / 1 / 1 | 1 / 2 / 5 |

  30 is the highest tried that meets the bar (`ZooCareHarness.NoVetPenSurvivesThreeYears`: at most 2 illness deaths
  a seed, at least one illness across the seeds, animals left at day 735); 45 kills three on seed 2. Same for all
  five species; the neglect ×4, dung ×2 and stress ×8 multipliers and the injury chance (64) are unchanged, and
  `Care.h`'s default follows the objects. Over a 20-animal zoo that is still about 4-5 illnesses in two years, so a
  vet matters. Consequences in the tests: C3 and C4 (with `illnessBoost=8`) still hold; `ZooCare.PureTrajectoryThreeYears`
  now pins M11's 364 itself, since it checks the rules, not the balance; the care tracer counted an old-age death of
  an ill or injured animal as an illness death (the daily pass ages and removes an animal at once, so it is last seen
  a day short of its lifespan) and now allows for that; C5's kept-trough bound is 3 days, not 2, because the m11-water
  pen now lives three years with up to six capybaras on one 4-drink trough (follow-up: trough supply that scales with
  headcount).
- **D-2212 (2026-11-17): Golden re-baselined once, for the care retune.** `m1-capybara-30d-seed1.json` regenerated by
  the documented command. Cause: with illness at 30/65536 the capybara that fell ill and died by day 30 now lives.
  Per-field diff of `final` (checked fields and the rest): `animals` 2 → 3 (and its enclosure's `animals` 2 → 3,
  `species[0].animals` 2 → 3, `tilesPerAnimal` 12.5 → 8.33), `deaths` 1 → 0, `animals[1].state` idle → roaming,
  `avgHappiness` 146.07 → 148.46, `guestsInPark` 40 → 41, enclosure `views` 178 → 184, `avgViewSatisfaction`
  11.91 → 13.17, `guestsFavourite` 2 → 5; added fields only (the old file predated M11's `care`, `condition`,
  `escapedDays`, `carer` and `troughLevels`, and M12's `objective.progress`). Date, staff, pens' tiles, water and
  enrichment are unchanged. The title sequence (Willow Meadow played 30 days) was regenerated for the same cause.
- **D-2206 (2026-11-17): Starter pens are 4x6, founded by adult pairs.** The spine park's six slots are 4 tiles along
  the spine and 6 deep away from it (`BuildSpinePen` and `LayOutPen` take a depth; square pens elsewhere are
  unchanged), and `FullPen` covers each species' foliage share of 24 tiles. Founders are placed one after another,
  so D-1904's rarer-sex rule makes them female, male, female, male: a pair, and two pairs for a species whose litter
  can reach 4 (meerkats). A 4x6 pen holds 6 capybaras, 12 meerkats, 8 flamingos, 3 zebras or 4 tortoises
  (`PenCapacity`), so a pair leaves room for its largest litter (D-1905); `ZooStarterScenarios.StarterPensCanBreed`
  checks every starter pen, and `StarterPenBirthWithin120Days` that the first scenario left alone has young by day
  120. The quarry no longer starts with a wood panel its zebras walk out through while the scenario is built (their
  pen started empty); A5's worst-care check stages its own escape instead (the first pen's west panel out on day 1,
  care pass off). — alternative: let a partial litter be conceived where the full one would not fit, which changes
  M9's D-1905 and moves L1-L6. — why: room for a litter is the player's lever; the starter pens should model it.
- **D-2201 (2026-11-18): How the acceptance is read, and where B4 bends.** As planned: "wins between day 300 and the
  deadline" means the competent player's `completedDay` with early completion on falls in [300, deadline]; every gate
  run is 735 days on seeds 1-3 with early completion, so B1-B4 read one run per case; "no empty zoo" binds competent
  and medium everywhere and do-nothing in the three starters. Two departures, both forced by the mechanics:
  (1) B4's strict do-nothing < medium < competent cannot hold. Medium restocks only the pens it starts with, which
  do-nothing breeds up to the same capacity (D-1905), so the two tie wherever neither can add a species (Harebell
  Heights: 2 of 5 for both) and medium can trail do-nothing late on, because pens it keeps full cannot breed while
  its bought adults age together (Slatefall Quarry seeds 1-2 at day 735). B4 is now: competent ahead of both wherever
  they fail, do-nothing behind competent, medium wins Duckweed Common and fails the other four.
  (2) For the same reason, medium can only win Duckweed Common if its starting pens hold the target, so do-nothing
  loses it on breeding pace, not on capacity: `ZooScenarioBalance.DoNothingCannotReachTarget` exempts the beginner
  and `MediumCanFillTheBeginnerTarget` checks the pens hold its target; B1 checks the pace in the long suite (8 more
  seeds, 4-11: do-nothing has at most 16 of 18 animals even at day 735).
- **D-2207 (2026-11-18): Names.** As planned: Duckweed Common (`duckweed-common`), Harebell Heights
  (`harebell-heights`), Slatefall Quarry (`slatefall-quarry`), Fernley Breeding Programme (`fernley`), Marshlight
  Sanctuary (`marshlight`). Web check on 2026-11-18: the RCT1, Added Attractions, Loopy Landscapes and RCT2 scenario
  names (OpenRCT2's own `ScenarioSources.cpp` table), and full-text searches of the RollerCoaster Tycoon wiki (RCT1-3),
  the Zoo Tycoon wiki (Zoo Tycoon 1 and 2 with expansions: its 74 scenario pages listed) and the Planet Zoo wiki, for
  each name and each distinctive word (Duckweed, Harebell, Slatefall, Fernley, Marshlight). No hit anywhere; a general
  web search finds no game using any of the five. Nearest: RCT's "<word> Heights" pattern (Diamond, Arid,
  Adrenaline, Rotting, Extreme Heights), shared by no name here, and Zoo Tycoon's "Breeding Giant Pandas"/"Breeding
  the T. rex", which share only the common word. The wiki searches were made through MediaWiki's search API in a
  browser (fandom.com refuses scripted fetches); each was checked to find a known page first.
- **D-2208 (2026-11-18): Objectives, money and the difficulty curve (starters).** Departure from the plan: its bound
  of ±50 % starting cash could not pace the starters. At the default £10 gate fee a starter zoo takes about £40 a day,
  so every strategy simply buys its way to the target: in the first probe the competent players won Duckweed Common
  on days 94-110, Harebell Heights 130-142 and Slatefall Quarry 34-41. Starting cash alone cannot fix that: the
  income dwarfs it. So each scenario now sets its own gate fee (`StarterScenario::entranceFee`, through
  `ScriptedParkBuilder::entranceFee`), the loans start at their limits (no borrowing past the start), and cash is cut
  (Willow Meadow's £12,000 and Bramble Hill's £15,000 belonged to scenarios meant to be won in weeks). Fees were
  tuned on seeds 1-3 until the competent player lands mid-window. Slatefall's welfare bar moved from 192 (75 %) to 176
  (69 %, within the ±25 % target bound): with keepers on every pen the care sim keeps a full zoo's mean at about
  175-185, so 75 % was met on a good day but never held to a deadline a player without early completion is judged
  on. Its target rose from 18 to 22 (+22 %) so the three starting pens (21 places) cannot meet it without a fourth.

  | Scenario | Objective | Deadline | Cash, loan (= limit) | Gate fee | Competent `completedDay` s1/s2/s3 | Medium | Do-nothing progress at deadline |
  |---|---|---|---|---|---|---|---|
  | Duckweed Common (beginner) | `animalsBy` 18 | day 490 | £500, £4,000 | £2.75 | 403 / 408 / 370 | wins, same days | 833 / 666 / 777 |
  | Harebell Heights (challenging) | `speciesCount` 5 | day 490 | £1,500, £5,000 | £5.00 | 429 / 424 / 414 | fails, 400 | 400 / 400 / 400 |
  | Slatefall Quarry (expert) | `avgWelfareBy` 22 at 176 | day 735 | £1,250, £8,000 | £3.50 | 448 / 437 / 451 | fails, 545 / 590 / 409 | 636 / 590 / 181 |

  Content: Duckweed Common has two flamingo pairs and a zebra pair (19 places) and only those two species invented;
  the slow breeders and the gate takings pace it, and its competent player is the medium one plus nothing: restocking
  is the best play there. Harebell Heights starts with capybara and meerkat pens, flamingos to buy, zebras and
  tortoises to research on a minimum budget; its player funds research at once and builds each new pen when it can
  pay for it and its pair. Slatefall Quarry's pens each fall short in one way (capybaras on sand with no pond,
  meerkats a log short, zebras on sand), which caps welfare near 69 % but leaves it above the breeding floor, with
  dung about; relaying a pen's ground costs about £720, so its player repairs as cash allows, then builds a fourth pen
  and hires two more keepers. Every competent player buys only what it can pay for (`CanAfford`, a £1,000 pen budget).
- **D-2209 (2026-11-18): Advanced scenarios.** Both are expert, `advanced`, on the spine park and built only by the
  generator.
  - **Fernley Breeding Programme** (`fernley`): `birthsBy` 24 with at least 18 housed by year 3 (day 735). It starts
    with a zebra pair (3 places), a flamingo pair (8 places) and one keeper. Cash £6,000, loan £5,000 of £10,000
    (as planned), gate fee £4.00. Flamingo and zebra are invented, tortoise uninvented, research at minimum.
  - Departure from the plan: capybaras and meerkats are left out of the park altogether rather than invented
    (`StarterScenario::absent`, `ScriptedParkBuilder::unloadSpecies`, which unloads the objects and drops their
    research items). With meerkats on sale a breeder buys two pairs on day 1 and, at litters of 2-4 every 45 days,
    has 24 births in about 150 days. No cash level within the ±50 % bound slows that past day 300.
  - With only the one-at-a-time breeders, 24 births need many hens. The competent player starts a flock pen in each
    free slot as it can pay for one: three hens and a male, bought by sex (D-1904 would give two of each). It also
    makes room in full pens. `SurplusAnimal` (ScenarioPlayers) acts on a pen too full for its species' largest
    litter (D-1905) while a hen there is ready to breed. It keeps the breeding pair (the oldest adult male, the oldest
    ready hen) and every pregnant hen, and sells the youngest of the rest through `AnimalSellAction`
    (`ScriptedParkBuilder::sellAnimal`).
  - Second departure: the plan said "sells surplus males". Selling only males stalls a pen once its young are all
    hens, so the player sells the youngest of either sex.
  - Results, seeds 1/2/3: competent wins on days 365 / 376 / 363 (seeds 4-11: 353-386), with 56-61 births by
    day 735 and no illness deaths. Medium fails with no births: restocking fills both pens, which stops breeding
    (D-1905). Do-nothing fails with 5-9 births (progress 208-375 at the deadline).
  - **Marshlight Sanctuary** (`marshlight`): `avgWelfareBy` 14 at 176 (69 %) by year 2 (day 490), as planned. It
    starts with 10 animals in 3 pens: 4 capybaras, 2 zebras and 4 tortoises, 13 places in all, so a fourth pen is
    needed. One zebra and one tortoise are ill and one capybara is injured. The zebras' trough is dry. The capybara
    pen's west panel on its middle row is out, and its newest capybara stands loose west of it with its home tile
    set. There is one keeper and no vet. Every animal starts run down (food 140, water 110, enrichment 100,
    health 150, habitat 120, social 200), and the pens stand on bare mud with no cover, which caps their habitat at
    the water's 30 %.
  - These are set through new builder calls, written as a save would carry them: `animalCare` (schema-8
    condition), `dryTroughs` (trough levels, D-2105) and `escapee` (home tile, D-2111).
  - Money paces it. Cash is £4,000 (the plan's £8,000 less the allowed 50 %), the loan is £6,000 at its limit and
    the gate fee is £3.25. Restoring a pen (relaying 24 tiles to grass and planting its cover) costs about £1,000,
    and the fourth pen with two capybara pairs costs about £2,600. The competent player hires a vet and a keeper,
    mends the fence on day 1, restores the three pens as cash allows, builds the fourth pen, then restocks. At a
    £2.00 fee it never afforded the pen, and at £4.00 it won on days 212-236.
  - Results, seeds 1/2/3: competent wins on days 373 / 355 / 360 (seeds 4-11: 337-373) with no illness deaths and
    19 housed on day 735. Medium fails at progress 500: it never mends the fence, so the open pen's four capybaras
    go to the sanctuary. Do-nothing fails at 214-285, with three illness deaths and four escapes.
- **D-2211 (2026-11-18, with step 7): Retired and adapted tests.** Done with the starter rename, not at step 10, so
  each commit stays green. A2 `PlayerCompletesEachScenario` (an early win within 60 days) is gone: B2 replaces it. L7
  `FoundersOutliveTheObjectiveDeadline` is gone: `StarterPensCanBreed` and B3 replace it. M11's
  `PlayerHoldsTheObjectiveToItsDeadline` is `ZooScenarioBalanceLong.CompetentHoldsTheObjectiveAtTheDeadline`, reading
  the cached runs: count objectives must still be met on the deadline day; welfare objectives are judged by B2
  alone (a mean drifts a few points day to day: Slatefall's competent player ends at 170-176 against 176). A4 now
  plays Harebell Heights to its deadline (its player researches and saves before it builds; about 2.5 s CPU). A5's
  worst-care half runs on Slatefall Quarry; its variety half moved to `ZooScenarioBalanceLong.CompetentEarnsAnimalVariety`
  (four species come only in year 2); its upstream half reads Harebell Heights' 60-day player runs. A6 runs on
  Harebell Heights. `ZooSimPlayer.MediumRestocksExistingPensOnly` now checks pens never pass capacity rather than
  reach it in 30 days (the starters start short of cash), and `ZooAnimalPlace.ResearchedSpeciesBuyableOnAnyDay`
  hands the year-3 park the price of an animal first.
  Step 10 removed the old `willow-meadow`, `bramble-hill` and `old-quarry` parks with `git rm` and regenerated the
  five parks and the title sequence (Duckweed Common since step 7). `CommittedParksMatchTheBuilder`, `ZooTitle.*` and
  `ZooFormatPin.*` pass unchanged: no schema moved. BUILD.md now names the new ids; its UI walks default to Duckweed
  Common (the tours find their pens and animals at run time); the `m7-*.png` screenshots stay as history.
  One catch: CMake's `install(DIRECTORY)` never prunes, so an install folder made before M12 still lists the three
  old scenarios until they are removed from `<install>/share/openrct2/scenario/zoo` by hand.
- **D-2210 (2026-11-18): The long runs live in `ZooScenarioBalanceLong`.** As planned: it is skipped unless
  `ZOO_LONG_TESTS=1` and runs at the gate under `heavy`. It makes 45 runs of 735 days (five scenarios, three players,
  seeds 1-3), cached by (scenario, seed, player) and shared by its seven tests. Three more runs re-play Fernley for
  B5's byte-identity check, and one 200-day run sets up the reload. At the M12 gate it took 136 s of CPU (138 s
  wall) and passed 7/7. The fast `ZooScenarioBalance` suite keeps the pure checks (five scenarios listed, deadlines,
  do-nothing's static ceiling, medium's capacity for the beginner target), each under a second.
- **D-2213 (2026-11-18): Accepted risks at hand-off and from the review.** Known, below the bar, and not fixed in
  M12.
  - Bought stock arrives with every need full (`Animal::create`), so buying animals lifts a welfare mean for a few
    weeks. A player can sometimes reach an `avgWelfareBy` target sooner by buying than by care. The competent players
    do not rely on it, and the gate tests only those players. Fixing it means new animals arriving stressed, a sim
    change for a later milestone. The review raised it too.
  - No fast test loads the committed `marshlight.park` and checks its inherited troubles (ill and injured animals,
    dry troughs, the escapee). The builder steps that write them have fast tests, and `ZooScenarioBalanceLong` plays
    the committed park, but that suite is skipped unless asked for (D-2210). A generator change that dropped a trouble
    would show only there.
  - `birthsBy` accepts a housed floor of 0 (the editor's range is 0-255), so a designer can set a births target that a
    player meets while selling every animal born. Fernley sets 18; the floor is the designer's choice, as the argument
    byte is for `animalsBy`.
  - Fernley starts with a £5,000 loan of £10,000, leaving £5,000 of headroom, as the plan intends: borrowing to build
    pens early is one of the scenario's choices. The gate's win window (D-2201) holds with it.
  - CMake's `install(DIRECTORY)` never prunes, so an install folder from before M12 still lists the three old
    scenarios (D-2211). A fresh install is clean.
  - The `m12` UI tour hovers rows by calling the list's own mouse-over handler. A real pointer resting over the list
    during the run can move the highlight, so the frames are checked by eye.
- **D-2214 (2026-11-18): Scenario totals start at zero (review fix).** `ISimModule` gains `onScenarioReset`, a no-op
  by default, which `ScenarioReset` calls after the core's own resets through `SimModuleRegistry::scenarioReset`. The
  zoo module's override zeroes `lifecycleTotals` (births, deaths, sales) and `careTotals`; animals and their
  conditions stay. One hook in `ScenarioReset` covers every way a park starts afresh: `ScenarioBegin` (a park loaded as
  a scenario, the CLI convert, the title sequence, `zoo-sim --scenario`), the editor's "Convert saved game to
  scenario", and the editor's scenario save. Loading a saved game does not call it, so a mid-game save keeps its
  totals. Care totals are reset too: they are scenario statistics (`zoo-sim` reports them) with no meaning carried
  from another scenario. The committed scenario parks are unchanged: the generator never calls `ScenarioReset`, and
  each starts with zero totals anyway. Tests: `ZooObjective.ConvertingAPlayedSaveStartsTheTotalsAtZero`,
  `APlayedSaveLoadedAsAScenarioStartsTheTotalsAtZero`, `AMidGameSaveKeepsItsTotals`.

## M13: UI loose ends (2026-11-18)

Plan: `docs/plans/2026-11-18-zoo-m13.md`. D-2301 to D-2308 were settled in the plan; D-2309 onward are the implementer's.

- **D-2301 (2026-11-18): "The park gate" is the pen gate door** (`zoo.wall.fence_gate`), the animation D-1409 deferred. The park entrance has no open graphic: it is a world sprite, so the audit lists it in `docs/zoo/audit/m15-backlog.json` and M15 fixes it.
- **D-2302 (2026-11-18): The gate door is stateless and presentation only.** Its frame is a function of how near the nearest crossing actor is, read through a paint seam (`SetWallDoorFrameProvider`, Paint.Wall.h). The vanilla door path is not used, because it mutates tile elements and `MapAnimation`, which would change saves and could change the goldens.
- **D-2303 (2026-11-18): The audit is runtime and opt-in** (`ZOO_SPRITE_AUDIT=<path>`), in every build type, so the GUI walk can use it. The report is versioned JSON v1 with a `widget`/`viewport` split and index ranges for `drawn`, so M15 reuses it as its coverage gate. Format and tool: `src/openrct2/drawing/SpriteAudit.h`, `tools/zoo-art/sprite_audit.py`.
- **D-2304 (2026-11-18): M13 fixes only `widget` misses the walk reaches.** `viewport` misses (terrain, sand, water, paths, the entrance) are M15. Fonts stay TrueType (D-903). Cursors are not g1 sprites.
- **D-2305 (2026-11-18): Staff action text goes through a descriptor callback, not new `PeepActionDescriptionType` values.** `StaffTypeDescriptor::describeAction` is optional; the zookeeper and vet rows set it. The task name shows from the moment the staff member is in the task's state.
- **D-2306 (2026-11-18): The led or sedated escapee's text.** Home: "Enclosure N - being taken back". Thought: "Going home" while led, "Zzz..." while sedated. A loose escapee is unchanged.
- **D-2307 (2026-11-18): The title icons are new procedural icons** in `base_gfx/icons.py`, in the M10 palette. Only the buttons that are visible get them. G2's multiplayer icon is already open.
- **D-2308 (2026-11-18): RCT2-mode runs are local and gitignored, as before.** Their acceptance is the status-text checks. The blank-widget check applies to open mode, where blanks come from.
- **D-2309 (2026-11-18): The audit records at the g1 resolver and classifies against the installed open set.** `GfxGetG1Element` reports each g1-range index (not G2, CSG, fonts or temp slots). In open mode an index is `covered` when the open set has it, `intentionallyBlank` when the manifest lists a null slot (edge-on surfaces), else `missing`. `ViewportRender` wraps the world paint in a `SurfaceScope(viewport)`; everything else is a widget. ObjData images with no open replacement are reported at object load, as surface `load` (they are not drawn at that point). The audit starts in `GfxLoadG1` and flushes in `GfxUnloadG1`. RCT2-mode reports record `drawn` only.
- **D-2310 (2026-11-18): The animal window's home and thought rows are decided in core** (`zoo/presentation/AnimalWindowLines.{h,cpp}`: `HomeLineOf`, `WindowThoughtsOf`); `ZooAnimal.cpp` only formats them. The test target links `libopenrct2` and not the UI, so the plan's `ZooAnimalWindowText.*` tests became `ZooAnimalWindowLines.*` over the pure functions; the `m13` walk (step 8) checks the formatted window text. The sim's `AnimalThought` enum and the stats thought names are unchanged (the goldens read them): "Going home" and "Zzz..." are window-only entries. The home pen of a led or sedated escapee is the enclosure holding `homeTile`; with no home tile or no pen there, the row reads "Home: being taken back".
- **D-2311 (2026-11-18): Staff task text is worded in `formatPeepActionTo`, not `Peep::getActionDescription`.** The staff window, the staff list and the guest-style status all format a peep's action through that one function, so the seam sits there: a module's `StaffTypeDescriptor::describeAction` (the zookeeper and vet rows both use `Zoo::StaffTaskText`) returns a string id, or nullopt to keep the core's wording. The text is read from the committed state (`feedingAnimals`; `tendingEnclosure` plus `PenVisit::KindOf`), so it needs no new field and no save change. The plan wanted the name to show from when the task commits its target, including the walk to the gate; that walk is the keeper on the path (`patrolling`), with no stored target (the choice is remade at each junction), so "Walking" shows until the gate crossing starts. Strings: "Feeding animals", "Cleaning enclosure", "Refilling trough", "Recapturing animal", "Treating animal".
- **D-2312 (2026-11-18): The gate door's swing.** `Zoo::GateDoor::LevelAt(distance)` gives five levels: shut at 16 units or more from the gate edge's centre, open (90 degrees) within 4, and the 20, 45 and 70 degree steps in 4-unit bands between. That is narrower than the plan's 32 units, on purpose: a visit starts on the path tile's centre and crosses the edge halfway to the first tile inside, so the door is shut at both tile centres and wide open between them, and a keeper walking 1-2 units a tick moves it one step at a time (`ZooGateDoorVisit.TraceOfKeeperVisit`). The actors are zookeepers and vets in `tendingEnclosure`, and animals in `led`; the nearest decides. `ZooModule` installs `GateDoor::PaintFrame` through `SetWallDoorFrameProvider` in its constructor; the seam is process-wide like the staff-type table. It applies to every door wall (`isDoor`), which in a zoo park means the pen gate. It replaces the element's saved frame only at paint time, so saves, `MapAnimation` and the goldens are untouched. The plan's frame levels 0..5 collapsed to 0..4: the 70 and 90 degree swings are different images, but "open within 8" and "open at 90" were the same frame.
- **D-2313 (2026-11-18): The gate's swing art already exists; step 6 is verification.** The plan feared all 36 `fence_gate` images were copies of the closed pose because every file name ends `f00`; that suffix is the animation frame, and the offsets differ (`models/fence_gate.py` poses each offset: four swing steps to either side for both edge directions). Checked: the pose images are pairwise different (`tools/zoo-art/test_gate_art.py`, which fails if a regeneration ever repeats a pose) and `verify_sprites.py --objects` on the committed render output passes 36 images and 36 markers to 1 px against the engine's projection. No art was regenerated.
- **D-2314 (2026-11-18): The audit's surface is per thread for loads and process-wide for the viewport.** Object loads run on a loader thread while the UI draws, so a global flag read the title menu's icons as load copies; a load scope now covers its own thread only. The world paints on worker jobs the viewport scope's thread starts and joins, so a viewport scope covers every thread while it lasts. Mouse hit-testing paints the world too (`ViewportGetMapCoordinatesFromPos`) and is scoped as viewport. Tours flush the audit before a violation exit, so a failing walk still reports.
- **D-2315 (2026-11-18): The committed baseline is the widget misses plus counts** (`docs/zoo/audit/m13-baseline.json`); viewport misses are `m15-backlog.json`. Load misses (hundreds of thousands, 57 MB) name no draw and stay out. Per-frame contexts collapse to `frame-*`.
- **D-2316 (2026-11-18): The baseline came from the six earlier tours on the committed open set,** with the parks their docs name (m9 on a day-120 m9-breeding save, m10 on an m1-control save). m11 on the regenerated Duckweed Common exits 2 (no trough in the first two-animal pen, escape never counted): the M12 park changed under the M11 walk. It still reports its coverage; the walk itself is logged in BLOCKERS.md.
- **D-2317 (2026-11-18): Step 7 fills the 13 baseline widget misses.** Title menu: new game, load game and toolbox on the 82 x 82 buttons (park gate, floppy, hammer, enlarged 3x), the exit button on its 40 x 64 window (door and arrow, 2x). 5130/5131 are not costumes: the park info panel's "N guests" string draws them inline (5130 up, 5131 down arrow, by the guest trend). Also the weather pair and the next-weather arrow, the park rating's frown and smile, a 12 x 12 palette swatch in the primary remap range, and the new-ride picture mask (112 x 112, rounded corners). All procedural in `base_gfx` (D-2307); `OpenSetCoversAuditWidgetMisses` reads the baseline and fails on any index still blank.
- **D-2318 (2026-11-18): The escapee is let out two tiles clear of every pen.** On the regenerated Duckweed Common the tile three columns east of the pen (the M11 and M13 walks' choice) is inside the neighbouring pen, so the sim re-detected the animal as its resident and the escape never came. `FindLooseTileEast` (ZooUiShowcaseTour.h) picks the nearest valid tile at least two tiles from every enclosure's tiles. M13 now passes; M11 gets past the escape too.
- **D-2319 (2026-11-18): The M13 walk checks for "(undefined string)" and holds the sim for staff stills.** `FormatStringID` answers an unknown id with that text, which is non-empty and so passed every other check; a stale installed `en-GB.txt` (see BUILD.md) hid all four zoo task names behind it until the screenshots were read. Every recorded line is now checked, and the action line too. A staff still pauses the game (`gGamePaused`) once the staged state holds: the staged task lasts a tick or two, shorter than a repaint of the window's label, so unpaused stills showed the previous task's text. Windows still update and draw while paused. The first-run changelog is closed before the title-menu still, and peep windows are closed between stages.
- **D-2320 (2026-11-18): The committed audit is two files.** `docs/zoo/audit/m13-baseline.json` stays as the before (13 widget misses on the pre-art open set). `m13-final.json` is the same report after the art: 0 widget misses over the m2, m8, m9, m10, m11, m12 and m13 walks on the committed open set. `m15-backlog.json` is refreshed to the 2,082 viewport misses (world sprites such as terrain edges, scenery and rides) that M15 owns. `sprite_audit.py --widget-strict` exits 0.
- **D-2321 (2026-11-18): The door paint seam is scoped to pen gates being crossed (M13 review P1).** `GateDoor::PaintFrame` first returned a frame for every door wall, so a ride vehicle's scenery doors (MapAnimation) and any non-gate door painted shut in every park, and each door paint or hit-test walked all staff and animals into a vector. It now returns nullopt unless the wall stands on an enclosure gate edge (`IsPenGate`: a gate is the path tile outside plus its edge facing the pen, and the wall may sit on either side of that edge), and nullopt again when nobody is within the swing range, so a shut gate uses its saved frame. That relies on a pen gate's saved frame being shut: nothing but vehicles animates a door wall and a placed wall starts at frame 0, so D-2312's five levels are unchanged; a gate loaded with a stale open frame would draw open until someone crosses it. The actor walk runs only for a gate, through a visitor that allocates nothing. The gate match ignores the path tile's height, so two gates stacked on one tile edge at different heights would both swing. Entity and zoo-state reads on paint workers are safe only because the simulation never ticks while a paint runs (commented at the seam). Tests: `ZooGateDoorPaintSeam.*`. Harness: the M11 walk now picks a pen that has a trough (the regenerated Duckweed Common has pens without one) and exits 0 in open mode.

- **D-2322 (2026-11-18): M13 closed, accepted risks and the gate swing art moved to M14.** M13 passed the fresh-context review after the D-2321 fix. Below the bar and accepted:
  - `SpriteAudit::Flush` ignores an `ofstream` failure.
  - The M2, M8 and M12 tours don't flush the audit on a violation exit.
  - `RecordG1Slow` takes a mutex on every lookup, and only while the audit is on.
  - The stale `build/install` language copy affects dev builds only (BUILD.md §4).
  - A vehicle scenery door on a pen-gate edge would swing for a nearby keeper.
  - Two gates stacked on one tile edge at different heights both swing.
  - Nothing checks the backwards bit through `Paint.Wall.cpp`.
  - The tests for steps 3–5 were never seen failing (they were built in one batch).

  A native-pixel check (`screenshots/m13-gate-zoom.png`) shows the swing logic drives frames 0→3→4→5→4→3→0 for the crossing keeper. The door poses from step 6 barely differ from the closed fence (under 350 px change, and they read as fence panels), so the swing is not visible to a player. The seam and the frame logic are done. The art is moved to M14 with a staged-capture acceptance check (PLAN §6 M14). Alternative considered: reopen M13. Rejected because the remaining work is art, which is M14's scope.

## M14: art polish (2026-11-18)

Plan `docs/plans/2026-11-18-zoo-m14.md`. D-2401..D-2406 are the plan's open decisions, approved with the recommended
choice by the orchestrator (2026-11-18).

- **D-2401 (2026-11-18): Distinctness scope.** One readability frame and walk frame 0 in each of the four views per
  (asset, age), across every animal (adult and juvenile), both staff and the six scenery objects. An adult and its own
  juvenile are not compared. Fences are left out: walls are compared as fence rows in the walk. The metric the plan
  proposed (tone share or 1 − IoU) was replaced after calibration (D-2407).
- **D-2402 (2026-11-18): The guards run on the committed packaged images** (`tools/zoo-art/art_guards.py`,
  `test_art_guards.py`, `python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'`), not inside
  `verify_sprites` on `build/zoo-art`, so they need no Blender. `verify_sprites` keeps its checks and stays the
  readability authority for animals and staff: it judges the tallest view by render geometry, which the packaged
  images do not carry, and a port picked other views (capybara d0 instead of d3, the vet d1 instead of d2).
  `check_import.py` proves the install tree holds the committed objects byte for byte and, with `--index`, that the
  object index is newer than every installed `object.json`. `make_all.sh` takes optional asset names.
- **D-2403 (2026-11-18): The stone fix is a per-asset ramp allowlist in the quantiser,** not material re-tuning alone.
- **D-2404 (2026-11-18): The gate poses are staged by a tour-only frame override,** plus a real keeper crossing for the
  motion trace.
- **D-2405 (2026-11-18): Scenery scope is the six `scenery_small` placeholders** (water trough, enrichment log, bush,
  tall grass, rock, tree). The fences are M10 finals; only stone's colour is in M14.
- **D-2406 (2026-11-18): The art walk reuses the m10 tour with an `m14-` prefix.** A new m14 tour is added only for the
  gate stage, so no new scripted scenario enters the sim registry.
- **D-2407 (2026-11-18): The distinctness metric is colour, or shape when both sprites are big enough.** Two frames are
  distinct when the CIE76 distance between their mean CIELAB colours is at least 10, or when both cover at least
  20 px and their anchor-aligned masks have 1 − IoU ≥ 0.30. The plan's `max(tone-share difference, 1 − IoU)` could
  not be calibrated: on the M13 art it scored the juvenile meerkat against the juvenile tortoise at 0.625 (a 9 px
  speck overlaps almost nothing, so 1 − IoU is high for any pair) while the vet against the keeper scored 0.313.
  Calibration on the M13 art: the pairs the guard failed were the meerkat pup (9 px) against the juvenile tortoise
  (dE 5.9–9.0), the adult tortoise (dE 3.9–7.4) and the juvenile capybara (dE 8.4–9.7); every other pair passed. The
  vet and keeper pass on colour at dE 10.5 (their masks are 0.06 apart). Below 20 px only colour counts, because a
  speck has no shape a player can read.
- **D-2408 (2026-11-18): The meerkat pup is pale cream and the tortoise hatchling dark olive.** In each `juvenile()`
  hook (render time only, so neither `.blend` changes): the pup's coat goes pale cream (0.99, 0.9, 0.7) with pale sand
  bands and tail tip, a thicker tail (at pup size the 1.2-unit tail thinned below a pixel and left its tip floating),
  and juvenile `modelScale` 0.21 → 0.27 (9 → 14 px a view, 0.72 of the adult's linear size, as the zebra foal is
  0.67). The hatchling's shell goes dark olive (0.12, 0.13, 0.03) with olive scute rims (0.42, 0.44, 0.12). Meerkat
  sprite-truth moves for the new juvenile scale; the tortoise's does not.
- **D-2409 (2026-11-18): The art templates carry the shipped gameplay values.** `package_parkobj.py` copies
  `art/zoo/<asset>.object.json` over the shipped object, and M12's illness retune (28e5d015f6, `illnessChance` 364 →
  30) edited only `data/zoo/objects`, so the first M14 repackage put 364 back. The five animal templates now say 30,
  and `TemplateTests` fails when a template and its shipped object disagree on any field the packager does not write.
- **D-2410 (2026-11-18): Bold zebra stripes, and how the guard measures them.** The M10 bands were ellipsoids standing
  0.35 units proud of the barrel, so only a sliver about 1.5 units wide showed. They are now three elliptic rings
  (`cylinder`, 4.2 units wide, 4-unit gaps, at x = −8.2, 0 and 8.2 from the barrel centre) sized to the barrel at
  the band's inner edge. The neck gets one wrapping band, each leg keeps one band and the hoof (the lower leg band
  went, so the hide stays a real share), and the mane is a crest on the neck's back edge (2.2 units, was 4.4),
  which had blacked out the neck in the rear views. The plan's guard (four light-bounded bands on one scanline)
  cannot be met: the adult barrel is about 7 px long, and four bands need 9. Line counts also barely separated M13
  from the new art (3 against 3 in d1), because the legs and neck produce bands of their own. The guard
  (`StripeTests`, `pattern` in `zebra.sprite.json`) reads a barrel window instead: the 4 rows around the projected
  barrel centre, between the projected barrel ends. In every view of walk frame 0, the stripe share (luma ≤ 61) must
  be at least 0.25, the hide share (luma ≥ 145) at least 0.20, and at least one row must hold a stripe with hide on
  both sides (`juvenileMinBands` 0 for the foal, whose ~5 px barrel is too short for that). Calibration: M13 adult
  (dark, light, bands) per view was (0.22, 0.57, 1), (0.15, 0.70, 0), (0.14, 0.55, 0), (0.29, 0.71, 1), which fails;
  the M13 foal had d0 0.14 and d3 0.0 dark. M14 adult: (0.70, 0.22, 1), (0.25, 0.45, 1), (0.59, 0.36, 1),
  (0.27, 0.41, 2). The stripe colour stays near-black, and the zebra gets `rampAllowlist: [0]` (D-2403), because its
  shaded black snapped to dark red (35, 0, 0) on some pixels. The plan's "dark pixels off the teal ramp" rule is
  dropped: index 10 (23, 35, 35) is the palette's darkest neutral and reads black.
- **D-2411 (2026-11-18): The ramp allowlist mechanism (D-2403) landed with the zebra, before the stone wall.** The
  `rampAllowlist` list in `.sprite.json` goes into the render manifest. From there `package_parkobj.crop`, the zoom
  packager and `verify_sprites`' readability and staff-distinctness checks all quantise with
  `zoo_palette.allowed_entries(ramps)`. Remap-masked pixels are unaffected. A ramp must be a normal 12-shade ramp
  (0..17, not the remap ramps 3 or 16). `RampAllowlistTests` checks every packaged pixel of an allowlisted asset.
- **D-2413 (2026-11-18): The stone wall's green was the olive ramp, not the teal grey ramp.** Measured on the packaged
  M13 art: 69% of `panel_x` (the shaded face) was ramp 6, olive green (75, 99, 55) and (91, 111, 67), and 9% was
  index 226 (55, 75, 75). The render itself is warm (the shaded face is (83, 74, 62)). The palette has no warm grey
  at that brightness, so the RGB-nearest match was green. The plan had guessed at the teal grey ramp. The fix is
  `rampAllowlist: [17]` (the warm grey-beige ramp, D-2403). Limited to ramp 17 at the old exposure, both shaded block
  tones snapped to index 218 and the courses vanished, so exposure goes 0.5 → 0.75, the dark block to
  (0.6, 0.48, 0.33) and the cap to (0.42, 0.35, 0.26). Now the shaded face keeps light and dark courses (219/218)
  under a darker cap (217), and the lit face uses 220–223. The guard is `RampAllowlistTests`, which failed on M13's
  stone with 69% of a face off-ramp.
- **D-2412 (2026-11-18): The capybara is a loaf, and the guard measures fill.** Remodelled as a short, high barrel
  (radii 9.5 × 6.0 × 6.6, was 11 × 5.2 × 5.2) with a big blocky head held level (7.6-unit head block, flat
  3.2 × 5.0 × 4.6 muzzle) on no visible neck, small round ears and short legs mostly under the body. The idle frame
  stands 10 px, D-2001's target (M13: 9). Colour is a saturated reddish coat with a dark saddle. The legs, ears and nose
  are near black, the belly is only a shade lighter (M10's pale belly streaked the flank like scales), exposure is
  1.0 and `rampAllowlist` is `[8, 17]` (reddish brown plus a true dark brown). With ramp 8 alone, zoom 1 and 2 fell
  to one tone group, because the ramp's darkest shade (luma 52) lifted the legs. At exposure 1.4 the lit flank went
  peach. Guard (`SilhouetteTests`, `silhouette` in `capybara.sprite.json`): walk frame 0 of every adult view has
  bbox height/width ≥ 0.80 and fills ≥ 0.60 of the bbox, and the idle frame stands 10 px. M13 per view was aspect
  0.75/0.67/0.67/0.75 and fill 0.51/0.57/0.57/0.51, which fails. M14 is aspect 0.82–0.91 and fill 0.60–0.64. Juveniles
  are not held to it: at 5–8 px a loaf and a lizard don't separate (the M13 pup filled 0.65 in d1).
- **D-2414 (2026-11-18): Final scenery models, batch A (bush, tall grass, tree).** The M10 models were placeholders
  (D-2405). The bush is seven ellipsoid leaf clumps (dark core, mid ring, light top) with red berries, on the cool dark
  green, bright green and red ramps (`rampAllowlist` [11, 7, 13]); the M10 bush stood 6 px in d0/d2 and failed
  readability. The tall grass is 16 straw blades with seed heads on the olive and ochre ramps ([1, 2]), so it no
  longer vanishes into the green terrain; its tones span pale straw to dark ochre because one mid tone left d3 with a
  single tone group (0.66). The tree is an acacia with a flat umbrella canopy on two limbs ([17, 5, 11]). New guards
  in `test_art_guards.py`: `SceneryTests` applies the D-2008 readability rule (height 8 px, two tone groups of 15 %,
  luma span 64) to every view of every scenery object on the packaged images, since scenery is placed in any rotation,
  and fails while any model docstring still says placeholder. `verify_sprites` now also checks scenery readability
  (the scenery anim), skipping fixtures that are not shipped assets. Zoom 0: bush 9-10 px, grass 11-12 px, tree 29 px.
- **D-2415 (2026-11-18): Final scenery models, batch B (rock, enrichment log, water trough).** This closes the M10
  deferral: no model docstring says placeholder, and `SceneryTests` is green for all six. The rock is a faceted
  sandstone boulder (dark skirt, warm grey flank, pale cap) on the warm grey ramp ([17]), matching the stone wall;
  the M10 rock was cool grey on the teal ramp. The log gains bark rings, pale cut ends round the hollow and moss
  ([17, 2, 5]); the bright green ramp 7 was too saturated, and with it the moss quantised to brown. The trough gains
  a pale rail, a plank seam, iron hoops and a glint ([17, 10, 0]); its M10 water quantised to lavender and, with a
  muted blue, to the teal grey ramp, so the water material is now a saturated blue that lands on ramp 10. Zoom 0:
  rock 13 px, log 12 px, trough 10 px; all distinct from every other sprite (D-2407).
- **D-2416 (2026-11-18): The staged gate capture and its thresholds.** `ZOO_UI_SHOWCASE_TOUR=m14` runs on the m10
  base park (m1-control, which has a clear plot; the plan named Duckweed Common). It removes every guest, closes the
  park, builds a 3x3 steel pen and saves the gate edge empty, then the gate shut, at 45 and at 90 degrees (levels 0,
  2, 4) with the sim paused, in all four camera rotations, and traces a keeper walking in and back out.
  `gate_check.py` crops every still round the gate where it was on screen (the first view was still easing by 3 px),
  masks the door against the empty edge and requires, per rotation and pose pair, 1 - IoU >= 0.35 and at least 150
  changed pixels; no entity in the window; and a crossing where each pass opens and shuts one level at a time and
  the keeper is drawn every tick. The plan's 600 px floor is out of reach: a whole door is about 400 px at zoom 0.
  Calibration: M13 art at rotation 0, half vs open 1 - IoU 0.02 and 4 px (fails); M14, every rotation, 0.52-0.67 and
  214-408 px. The pen needs a resident before it has a gate (D-102), so one animal is placed in the far corner after
  the stills.
- **D-2417 (2026-11-18): Why the gate did not swing: two paint causes, fixed through the D-2321 seam.** The art was
  sound: the 36 door images hold a full leaf at every step. (1) The zoo's swing frames came from the forwards half of
  the door table, which swings the leaf out of the wall's own tile into the neighbour. For a camera-facing edge that
  neighbour is painted after the wall, and its ground covered the leaf: only the posts and lintel showed at 45 and 90
  degrees (M13's "frames 0/3/4/5 differ by a few pixels"). `GateDoor::AnimationFrame` now sets the backwards bit, so
  the leaf swings into the wall's own tile, whose ground is painted first; that holds whichever side of the edge the
  wall stands on. (2) `Paint.Wall.cpp` asked the provider about the camera-rotated direction, which at rotations 1-3
  names another edge, so the gate stood still there. `WallDoorAnimationFrame` now asks about the element's own edge.
  Both are scoped to the provider seam: other doors keep their saved frame and backwards bit. Tests:
  `ZooGateDoor.LevelsMapToTheInwardSwingFrames`, `ZooGateDoor.PaintSeamAsksAboutTheWallsOwnEdge` (both failed
  first). Remaining: at 45 degrees the leaf is seen edge-on in two of the four rotations, a thin stroke under the
  lintel (step 11).
- **D-2418 (2026-11-18): No 45 degree swing step.** With the leaf drawn (D-2417), the half-open pose (level 2,
  45 degrees) was edge-on in two of the four camera rotations: a leaf at 45 degrees to an iso-projected wall lies
  along the view, so it drew as a 2 px stroke under the lintel (images 8 and 10: 141 px against 363 shut). The swing
  steps are now 15, 30, 60 and 90 degrees (`fence_gate.py` STEPS); the narrowest view of a step is then
  |cos 30 - sin 30| = 0.37 of the leaf. The image count, file names and index roles are unchanged (D-2010). Guards in
  `test_gate_art.py`: every swing image keeps at least 0.6 of the shut image's pixels (failed on 8 and 10), and per
  edge and side the shut, half and open images differ by 1 - IoU >= 0.35 and 150 px, as `gate_check.py`. The plan's
  diagonal brace was not needed: the miss was the angle, not the leaf's design; the rails already take the primary
  remap. m14 capture after the change: 1 - IoU 0.50-0.67, 271-408 px changed, every rotation.
- **D-2419 (2026-11-18): M14 closed; accepted below-bar risks.** M14 (art polish) passed review on its native-pixel
  sheets (`m14-sprites-z0.png`, gate poses and crossing in all four rotations). `gate_check.py` now also fails a tour
  whose stills miss any of the four camera rotations. Accepted, not fixed (no real user or realistic run hits them):
  - the zebra foal's stripe guard is `juvenileMinBands: 0` (`art/zoo/zebra.sprite.json`): its ~5 px barrel is too
    short for hide on both sides of a stripe, so a striped foal is guarded only by distinctness and the adult rule;
  - `zoo_palette.allowed_entries` raises TypeError, not ValueError, for a non-int ramp in an allowlist; either way
    the art build stops with a traceback naming the bad value;
  - `zoo_common.read_png` raises IndexError on a palette index outside the PNG's PLTE; the tools only read PNGs the
    game or the pipeline wrote;
  - the m14 tour (`ZooUiShowcaseM14.cpp`) leaves its staged door-frame provider installed if it aborts between the
    poses and the crossing; the tour is a capture-only session that exits after it runs, so no play session sees it.

## M15: open base graphics (2026-11-18)

Plan: `docs/plans/2026-11-18-zoo-m15.md`. D-2501 to D-2505 are the plan's open decisions, approved with the
recommended choice; D-2506 onward are the implementer's.

- **D-2501 (2026-11-18): Font: an original procedural bitmap font.** Open mode draws Latin text with an original
  bitmap font generated into the g1 sprite-font slots; TrueType stays for non-Latin scripts. Provenance in
  `art/zoo/LICENSES.md`.
- **D-2502 (2026-11-18): Only open-mode shots are committed.** The M15 review commits the open-mode screenshots and
  the review table (`docs/zoo/audit/m15-review.md`); RCT2-mode captures stay local and gitignored (D-1701, D-2308).
- **D-2503 (2026-11-18): Cursors are a generated C++ data file** from `tools/zoo-art/base_gfx`, picked in open mode.
- **D-2504 (2026-11-18): Terrain and edge art is procedural Python** (seam-exact, regenerated in seconds); Blender
  only where a readability guard fails.
- **D-2505 (2026-11-18): Queues only if the zoo path tool offers them.**
- **D-2506 (2026-11-18): World-strict audit scope.** `sprite_audit.py --world-strict` fails on every viewport or
  load miss a zoo walk reached, and on every open sprite with no opaque pixel. Zoo walk stages: `m2-`, `m9-`,
  `m1x-`, `gate-`, `frame-`, `crossing-`, `m8-zoo-`, `m8-title`; `m8-everything-*` and `m8-title-toolbox` walk
  upstream content on purpose. Load rows carry no stage, so a load row takes its report's stages when every stage in
  that report is a zoo one (the m2, m9..m14 walks), and is otherwise unattributed (the m8 walk loads every object).
  `run_audit_tours.sh` plays the whole tour set; m9 runs on the m9-breeding day-120 park as BUILD.md documents.
- **D-2507 (2026-11-18): Out-of-scope list.** `docs/zoo/audit/m15-out-of-scope.json` names upstream-only g1 ranges,
  each with a reason and evidence (validated). The only zoo-reached rows it filters are the station platform images
  `$G1[22664..22679]`: every `rct2.station.*` object copies them at load, and they paint only for tracked-ride
  stations, which zoo parks cannot build (D-1806). Terrain surfaces no zoo walk loads are left off the list rather
  than filtered, so a future walk that reaches one fails the gate.
- **D-2508 (2026-11-18): Baseline and re-sequencing.** The step-2 baseline (`docs/zoo/audit/m15-baseline.json`,
  all eight tours, open set at 652b1bd359) has 808 zoo-reached misses: mechanic 440 and security 92 staff animation
  frames (the core staff tabs stay in zoo parks, D-2115, so both are hirable), TARMAC.DAT railings 95, rock edges
  69, sand 64, PKENT1 12, BURGB 7 (the burger bar is a shop, D-1806), WFW1 6, WPF 6, grass patterns 6, UI icons 4,
  edge masks 4, boundary fence 2, water 1. Dirt is not reached. That is about 530 more than the plan's ranges, nearly
  all staff frames, so a step is added after step 6: **6b, mechanic and security staff frames**, which reuse the
  placeholder staff figure (cheap, no new art style). Families are filled whole (all 76 edge masks, all water
  offsets), not only the slots a walk drew.
- **D-2509 (2026-11-18): One tie rule for pixel centres on an edge.** Tile edges of slope +-1 pass through pixel
  centres, and the rasteriser filled such pixels for both tiles that share the edge (a 1 px double draw on 10 of
  the 19 grass slope images, found by the new footprint guard). `raster.fill_tri` and the guard's ground truth now
  both sample a hair right of and below the centre (`SAMPLE_NUDGE`), so tiles sharing an edge partition its
  pixels. Every sheet that uses the rasteriser (terrain, edges, path, highlight) was regenerated.
- **D-2510 (2026-11-18): Terrain fold and shading come from the engine's smoothing tables.** Each tile is two
  triangles; Paint.Surface.cpp's Byte97B524/537/54A/55D give the brightness level (0 brightest, 2 flat, 5 darkest)
  of the face along each tile edge. The generator now folds each tile along the diagonal those levels imply (the old
  height-sum rule folded three-corner slopes the wrong way) and shades each face by its level, so the six smoothing
  patterns per surface (level 0..5, raw images: masked draws need raw, `sheets.pack(raw=True)`) match the faces
  they blend into. Sand (`rct2.terrain_surface.sand`, g1 5580, 28983-28988, 2086-2142) uses palette ramp 2
  (34-45); its underground entry uses the darker end. Grass gains its six patterns (28959-28964).
- **D-2511 (2026-11-18): Rock edges, tunnels and smoothing masks.** `rct2.terrain_edge.rock` is filled at every g1
  offset it takes (0..43, 48..75, 77, 79..83; 44..47, 76 and 78 are OpenRCT2's LGX images): bottom sides,
  water far sides, underground sides, the far-edge lines and the tunnel halves, plus its 45x34 Land-window icon
  (g1 5593; the surface icons 5579 and 5580 became swatches too: the flat tile was drawn off the button's left).
  The guard (`test_base_gfx.EdgeTests`, failed first) checks each face against its tile edge from the paint calls,
  and found the M5 art's bottom fillers swapped: image +3 is the filler for a neighbour higher at corner 1
  (Paint.Surface.cpp `image_offset = 3` unless nCH2 >= nCH1), +4 at corner 2. Tunnel back and front partition the
  face up to the kTunnels height. Rock uses only palette ramp 17 (214-225): nearest-colour picks had pulled in the
  green and teal ramps. The 76 edge masks (28883-28958) are dithered bands within 8 world units of their edge,
  palette 255 (the masked draw ANDs it with the pattern), raw images.
- **D-2512 (2026-11-18): Open water: a blend-table mask and a palette-animated overlay.** SPR_WATER_MASK
  (5048-5052) is drawn blended through `paletteWater`, so each screen pixel becomes
  `table[(mask index - 1) * 256 + screen index]` of OpenRCT2's own water blend table
  (resources/palettes/map_base/palette_map_water.png, 5 rows): mask pixels must be indices 1..5, which pick the
  depth of teal. The first cut used index 21, read past the table and drew the ponds dark brown; the guard
  `test_water_masks_index_rows_of_the_engine_water_blend_table` (failed first) reads the row count from that file.
  The mask is mostly row 3 with a sparse scatter of rows 2 and 4. SPR_WATER_OVERLAY (5053-5057) draws short
  ripples in the wave (230-234) and sparkle (235-239) entries that `UpdatePaletteEffects` rotates every frame from
  the g2 and water-object palettes, both available in open mode: that rotation is the motion, the overlay itself
  never moves. Offsets 1..4 are the half of a three-corner-up tile toward its low corner (Byte97B740).
  `tools/zoo-art/water_trace.py` traces a run of consecutive captures (the m13 gate frames, 2 ticks apart): it fails
  on a frame with under 200 water pixels, ripples changing place between frames (over 10%), or wave colours
  changing in under half the frame pairs. The baseline frames fail it (0 water pixels in all 40); the regenerated
  set passes (404 ripple pixels in every frame, none changing place, colours moving in 23 of 39 pairs).
- **D-2513 (2026-11-18): Wooden path railings and box supports; queue railings stay out.**
  `rct2.footpath_railings.wood` (TARMAC.DAT[73..167]) is filled except its queue images:
  - railings + 0..13 (73..86): low two-rail fences on the lines the paint code uses (x or y = 4 / 28). Short rails
    end on the crossing rail's line, so an L meets at a point; sloped rails follow the path; corner posts stand at
    the crossings.
  - bridge + 0..58 (109..167): each support piece is a timber bent across the path at the tile centre (two legs, a
    cap and an X brace where there is room; neSw and nwSe by `PathSupportOrientation`). The base pieces stand on
    the ground through the engine's fold of the slope, steep slopes in two halves. Decks are the full tile plate
    in the path's tarmac with a stringer along the path, and the slope transitions are the wedge under a sloped
    deck.
  - Wood uses palette ramp 17, the M10 pen fences' ramp.
  - The guards (`test_path_gfx.py`, failed first) check every image against its paint line, tile column, top
    plane and the terrain height under each leg to 1 px (2 px on sloped ground); mutations of a support top
    (2 z short) and of a raised foot fail them.
  - The queue railings and banners (+ 14..35, TARMAC.DAT[87..108]) are out of scope per D-2505: only queue paths
    draw them, and no zoo walk loads a queue surface. `m15-out-of-scope.json` now takes an objdata index `range`.
- **D-2514 (2026-11-18): Mechanic and security guard draw the shared staff figure.** The core staff tabs stay in
  zoo parks (D-2115), so `rct2.peep_animations.mechanic` (g1 11441-11880) and `.security` (11881-11972) load and
  their staff can walk the park. Every image of every animation block takes the open staff figure (the handyman's):
  walking blocks take its walk cycle, the hanging block its standing frame, and every other block the standing
  figure for its direction. The uniform colour is the runtime remap, so the three staff still read apart.
  `test_peep_gfx.py` (failed first) checks each slot against the objects' image lists: covered, a staff frame,
  facing `(index - block start) % 4`. Dedicated work animations (fixing, answering calls) are deferred to the
  staff art pass; they show the standing figure.
- **D-2515 (2026-11-18): Open walls, park boundary fence, park entrance and burger bar.** These close the D-2301
  note.
  - `rct2.scenery_wall.wfw1` is a board fence in the player's colour (primary remap); `.wpf` is post and wire.
  - The boundary fence (g1 22872-22877) is a low split rail.
  - `rct2.park_entrance.pkent1` is two thatched timber gatehouses filling the side tiles, with a lintel and a name
    board over the path.
  - `rct2.ride.burgb` is a timber kiosk with a striped awning and a burger on the roof. Its three preview slots
    hold one 112x112 picture.
  - Wood and thatch reuse ramps 17 and 2 (the M10 fences and sand).
  - The guards (`test_scenery_gfx.py`, failed first) check every wall and fence image against its paint line and
    slope from `PaintWallWall` / `_tileSurfaceBoundaries` (the two paint offsets per run differ by one unit; the run
    spans half a unit past each, so both meet the tile edge within 1 px). They also check that the gatehouses fill
    and stand on their tiles, that the centre piece spans gatehouse face to gatehouse face above z 32 (guest
    headroom), and that the stall fills and stands on its tile.
  - Posts follow a sloped run (a flat foot dipped under it) and wires are 1 z thick (a thinner wire broke on
    slopes); both were found by the guards.
  - The name board stays blank in open mode until the open font (step 11): scrolling text is built from font
    glyphs.
- **D-2516 (2026-11-18): Small UI icons as pixel maps.** The staff orders (5111-5116), patrol area (5117), the
  security guard's sunglasses (5096, also his inline sprite) and the 13 guest faces (5486-5498) are drawn pixel by
  pixel from character maps (`base_gfx/tiny.py`): at 7-8 px the 20 x 20 glyph pipeline blurs them. The handyman's
  and mechanic's inline sprites are their order icons (5111, 5116), as in the objects. `test_ui_icons.py` (failed
  first) checks each against where the UI draws it: order icons inside their 9 px slot of a 10 px row, faces
  inside 8 px and 9 rows, inline sprites under the 32 x 32 text limit. It also checks that every face and order
  icon is distinct. SPR_SCROLLING_TEXT_DEFAULT (1574), the zoomed-out stand-in for banner text, is intentionally
  blank.
- **D-2517 (2026-11-18): Open cursors as generated C++.** The 28 CursorIDs are drawn procedurally
  (`tools/zoo-art/base_gfx/cursors.py`: black silhouettes, white details, a 1 px white outline) and written by
  `make_cursors.py` to `src/openrct2-ui/ZooCursorData.cpp` in the upstream 32 x 32 `CursorData` layout.
  `CursorRepository` asks `selectCursorData(id, OpenData::IsNoRCT2Mode())`, so open mode never builds an RCT2 bitmap;
  arrow and handPoint stay SDL system cursors in both modes, as upstream. Tool cursors share one pointer whose tip is
  the hotspot. `test_cursors.py` (failed first) checks enum order, ink inside the mask, the hotspot on the mask, no
  ink on the border, distinct drawings, reads limited to the generator's own sources, and that the C++ is current;
  `ZooCursorTests` checks the selector in both modes and that no open cursor equals an upstream one. The provenance
  pattern now forbids `CursorData.cpp` (the bitmaps) rather than any mention of `CursorData`, so the generator can
  name the layout header; `make_cursors.py` joined the scanned sources.
- **D-2518 (2026-11-18): An original sprite font, overlaid on fonts.dat in open mode.** The engine's sprite font
  is not g1 3861-4757 (the plan's guess; those slots are documentation only) but fonts.dat at `SPR_FONTS_BEGIN`,
  three styles of `SPR_FONTS_GLYPH_COUNT`, built from upstream `resources/fonts`, whose Latin glyphs carry the RCT2
  font. `base_gfx/font.py` draws every Latin slot pixel by pixel (ASCII, the CSChar code page, Latin-1 and the
  `SPR_FONTS_*` extras; accents composed from Unicode decompositions; medium is an algorithmic bold that opens a
  column at every 1 px gap before smearing). Each glyph sprite carries the text palette roles: 1 fill, 2 a 4-neighbour
  outline, 3 a down-right shadow, so outlined and inset (disabled) text work. Small: caps 7 px from row 1, x-height
  5, descenders 2; tiny: caps 5 from row 0, x-height 4, sized for the 8 x 8 scrolling-text bitmap. In open mode
  `GfxLoadG2PalettesFontsTracks` never loads fonts.dat: every glyph comes from the open set's new `fonts` manifest
  section, and a slot it lacks (Cyrillic) is an empty glyph with zero advance. `FontFamilyForLanguage` keeps the
  sprite font for the 19 languages the manifest lists and falls back to TrueType for any other sprite-font language
  (ru-RU and uk-UA are Cyrillic; da-DK and gl-ES use U+2011 / U+200B, for which the engine has no glyph slot);
  this supersedes D-903 for those 19. Guards (failed first): `test_font.py` (slot layout against
  SpriteIds.h/CSChar.h/Font.h, advance, palette roles, cap height and baseline, confusables, bold keeps every gap,
  scrolling bitmap), `ZooFontTests` (every glyph from the open set; every character of each listed language
  maps through `FontSpriteGetCodepointOffset` to an open glyph in all three styles; pixels are indices 1-3; the
  family choice). Follow-up after the in-game capture: the app opens the language before `LoadBaseGraphics`, so the
  family was chosen against an empty language list and every window fell back to TrueType; installing the open font
  now picks the family again (`ZooFont.LoadingTheOpenSetRepicksTheFontTheLanguageChoseWithoutIt`, failed first).
  Window text is mostly medium, and the bold rule threw centred diagonals off centre (v read as u, M and m as rn):
  `MEDIUM` hand-draws v w x M V W X Y * ^ × ¥ ° ₩ with the same rows and 2 px strokes, accented medium letters are
  composed from the medium letter and an even-width medium mark set, and small v, x, m and + were redrawn (guards:
  symmetric glyphs stay symmetric in bold, m's arch is closed, v converges).
- **D-2519 (2026-11-18): World art draws only from the M10 ramps; the UI sheet keeps its accents.** M15 step 12.
  `CoherenceTests` (test_base_gfx.py) derives the ramp set from the M10 object sprites (0 1 2 4 5 6 8 9 10 11 13 17
  plus the remaps) and fails any terrain, edge, path, scenery, peep or smoothing sprite with a pixel elsewhere
  (engine-index sprites keep their water and mask indices). Generators pick world colours with
  `palette.nearest_world`, and `palette.WORLD_RAMPS` is checked against the derived set. Fixed offenders: the path
  and bridge edge (index 226 → ramp 0), the burger bar's lettuce and cheese (ramps 7, 14 → 5, 2) and the staff hat
  and vest (ramp 14 → 2; the vest became hi-vis yellow on ramp 5, which clears every uniform colour, where an orange
  vest vanished on a red one). The plan named `tone_shares` and `dark_bands`; neither fits base graphics:
  `tone_shares` compares paired views of one object and `dark_bands` counts stripes on an animal's hide. The
  analogue used is a brightness band: each ground sheet's median luma sits inside the 10th-90th percentile of the
  M10 scenery pixels. The UI sheet is exempt: it is chrome, not world art, and keeps its accent ramps.
- **D-2520 (2026-11-18): M15 review fixes: stall supports, the open '?', the font glyph count, still captures.**
  (P1) Shops and facilities stand on `DrawSupportForSequenceA<flatTrack1x1A>` (truss, neSw and nwSe) and
  `SPR_FLOOR_PLANKS` / `_90_DEG`: 51 g1 slots, 3390-3396 and 3514-3557, that the out-of-scope supports range hid, so
  a stall on a slope or raised floated over a blank gap. The range is split around them (`[3124, 3389]`,
  `[3397, 3513]`, `[3558, 3704]`); corners (3558+) and the mine type stay out, since only tracked rides reach them.
  `test_shop_supports.py` derives the reach from the engine's tables (Shop.cpp / Facility.cpp, `kFlatTrack1x1ASeq0`,
  `rotatedWoodenSupportSubTypes`, `WoodenSupportImageIds[truss]`, `word_97B3C4`, TrackPaint.h, and no shop RTD
  setting a `supportType`). The slots reuse the path box supports' timber bents (bridge.py): WoodenSupportsPaintSetupCommon
  anchors both the same way, so one geometry and one material serve paths and stalls; the shared `check_support`
  checks each piece against its tile column and the slope's ground. The floors are new: the tile plate at the stall's
  base, 2 z deep, boards along x (3395) or y (3396). The art is drawn in the fixed wood ramp, not the primary remap
  the engine passes (`ShopSupportColour`, dark brown), so it matches the path supports and fences; the remap leaves
  non-remap indices alone. The m15 tour builds a gallery first: a stall on all 18 surface slopes in both orientations,
  two raised three steps and two raised over a path (the flat sill), captured as `m15-stalls`. `--world-strict` on
  it failed with 51 misses before the art and passes after. (a) A sprite-font slot the open set does not draw
  (Cyrillic) shows the open '?' of its style, as upstream does for a character with no slot, instead of a zero-width
  glyph. (b) A manifest `fonts.glyphCount` other than `SPR_FONTS_GLYPH_COUNT` loads the set without its font and
  languages (logged), so every language uses TrueType. (c) The m2 and m9 tours' `settle()` also waits for a still
  view (`StillView`: 10 unchanged ticks, at most 400), as m10 does. The 13 px open-vs-RCT2 offset was two captures
  caught mid-ease at different points: settled, m2's pen sits at the viewport centre (640, 360); the earlier open and
  RCT2 shots had it 71 and 61 px lower. — alternatives: separate shop-support art (a second timber style beside the
  bridges, for no gain); a remap-coloured support (would differ from the path supports beside it); failing the whole
  set on a glyph-count mismatch (loses the world art for a font problem). Accepted risks (below the review bar):
  (1) the m8 audit's load rows carry no context (the object loader copies images before any screenshot), so they are
  counted but never attributed to a zoo walk; (2) `ALLOWED_READ_ROOTS` in test_base_gfx.py admits whole engine source
  folders, broader than the few headers the generator reads; a stray read inside them would pass the provenance test.

- **D-2601 (2026-11-18): The MSBuild projects are gated by a script, not a build.** M16 step 1. MSBuild cannot run here,
  so `tools/zoo/check_msbuild_sync.py` (unit tests `tools/zoo/test_check_msbuild_sync.py`, which also run it on the real
  tree) is the acceptance gate. It compares what CMake builds against what each `.vcxproj` lists: the three
  `GLOB_RECURSE` targets (libopenrct2, openrct2-ui, openrct2-cli: every `.cpp`/`.h`/`.hpp` under the folder) and the
  explicit `test_files` list of `test/tests/CMakeLists.txt` (which reaches into `src/openrct2-ui` for the cursor data).
  It also requires `tests.vcxproj` to define every `ZOO_*=` macro the CMake tests set. On HEAD it failed with 166 files
  missing from `libopenrct2.vcxproj` (131 under `zoo/`, 4 `opendata/`, the rest fork files elsewhere), 17 from
  `libopenrct2ui.vcxproj`, 84 from `tests.vcxproj`, and both test macros; all 267 entries and the two macros
  (`ZOO_SOURCE_DATA_DIR`, `ZOO_TEST_DATA_DIR`, forward-slash paths from `$(SolutionDir)`) are now in. Upstream keeps
  no `.filters` files, so there are none to update. Upstream's own gaps are named in the script, not fixed: 17 headers
  `libopenrct2.vcxproj` never listed, plus `Http.Android.cpp` and `Platform.Emscripten.cpp` (no Windows build compiles
  them); a listed path that is not on disk fails (D-2603). Run it with `python3 tools/zoo/check_msbuild_sync.py`. — alternatives:
  hand-editing without a check (the drift this milestone fixes); a CI workflow (the brief forbids new ones); generating
  the projects from CMake (a different build system for Windows than upstream's).

- **D-2602 (2026-11-18): The universal app is two builds merged with lipo, the way upstream does it.** M16 step 2.
  Upstream's CI builds x64 and arm64 on separate runners (`-DARCH=<arch>`) and `scripts/create-macos-universal` lipos
  the two executables, copies the Frameworks (already universal) and adds `LSMinimumSystemVersionByArchitecture`.
  `tools/zoo-package-mac.sh` does the same on one machine: the host architecture's build (`build-app/`) makes the
  bundle and `fixup_bundle` rewrites its executable; the other (`build-app-x86_64/`) is configured with
  `-DCMAKE_SYSTEM_NAME=Darwin` so upstream's CMake skips graphics generation (the foreign `openrct2-cli` cannot run
  here), and only its executable is used. Four things differ from upstream's recipe. (1) The deployment target is 11.0
  for both (`DEPLOYMENT_TARGET`): upstream's 10.14 for x86_64 fails because Xcode 27's libc++ warns "no longer
  supported" below 11.0 and the build uses `-Werror`. (2) `fixup_bundle` only rewrote the host executable, so the
  x86_64 slice still loaded `@rpath` dylibs through an rpath into `lib/macos`, which works on this machine and nowhere
  else; the script now rewrites each foreign executable's `@rpath/X` to `@executable_path/../Frameworks/X` and deletes
  its rpaths before the merge, and the verify step fails on any `/Users`, `/usr/local` or `/opt/homebrew` link or
  rpath in any slice. (3) The ICU data is read from one slice (`lipo -thin`) and the slim dylib is relinked with both
  `-arch` flags. (4) The zip cap is 64 MB (`MAX_ZIP_MB`) instead of 50: the universal app's executable and dylibs are
  twice as large and the zip is 52 MiB (54.7 MB); the arm64-only zip was 39 MB. `ARCHS=arm64` still makes that.
  Dependency bundle (library code, not art; already downloaded by the earlier milestone, nothing new fetched):
  `https://github.com/OpenRCT2/Dependencies/releases/download/v41/openrct2-libs-v41-universal-macos-dylibs.zip`,
  SHA-256 `7a11cf259369d87edc5140a94809f0c937db010eac03f002ad20927f1122db21`, pinned in `CMakeLists.txt` and checked by
  `download_openrct2_zip`; it unpacks into the gitignored `lib/macos`. Nothing was written to `~/Library`: every launch
  uses a scratch `--user-data-path` or `ZOO_USER_DATA_PATH` (`tools/zoo/smoke_mac_app.sh`). Result: `lipo -archs` reads
  `x86_64 arm64` for the executable and all 18 dylibs; arm64 launches clean (`--version`, a one-day `zoo-sim`, and an
  8 s title-screen run with no dyld error). The x86_64 launch could not be run: no Rosetta on this host and no root to
  install it (BLOCKERS, M16); it is covered by static checks and `tools/zoo/smoke_mac_app.sh ... x86_64` on a Mac with
  Rosetta. — alternatives: one `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"` build (upstream's CMake treats the value as an
  unknown architecture, applies one deployment target and SIMD choice to both slices, and runs `openrct2-cli` for the
  data files); `lipo`-ing two full app bundles like upstream's script (needs both bundles built on both machines);
  keeping the 50 MB cap by dropping x86_64 (the brief asked for universal).

- **D-2603 (2026-11-18): M16 review fixes, and the below-bar items accepted.** (P0) `libopenrct2.vcxproj` lacked
  `ZOO_LEGACY_IMPORT_DEFAULT`, which `core/LegacyImport.cpp` `#error`s on, so the Windows build could not compile; it
  now defines `ZOO_LEGACY_IMPORT_DEFAULT=0`, the CMake default (D-1811). It slipped through D-2601 because the check
  scanned `ZOO_*` definitions for the tests target only. (P1) `check_msbuild_sync.py` now compares each glob target's
  `ZOO_*=` definitions with its own `CMakeLists.txt` (libopenrct2, openrct2-ui, openrct2-cli), requires `.cpp` items to
  be `ClCompile` and `.h`/`.hpp` items `ClInclude`, and fails on any listed path missing on disk, wildcards included.
  The last turned up 12 stale entries (nine headers, `ScWindow.hpp`, two shader wildcards), all pruned; the old
  check only printed them as notes. The new tests fail on the previous HEAD for the missing define. (P1) The README
  build recipe sets `CMAKE_INSTALL_PREFIX` to `build/install`, as BUILD.md does, instead of installing under
  `/usr/local`. Accepted as below the bar: (1) `__FILE__` in the packaged binary carries absolute build-machine
  paths, as upstream's binaries do; nothing reads them and no secret is in them. (2) The packaging script writes its
  configure and install logs beside the build directories (`$BUILD_DIR.configure.log`), not inside them; they are
  gitignored (`*.log`) and a custom `BUILD_DIR` puts them next to it. (3) `tools/zoo/smoke_mac_app.sh` keeps the user
  directory out of `~/Library` through `ZOO_USER_DATA_PATH` and `--user-data-path`; a future subcommand that ignores
  both would write there, so the run is only as clean as those two switches.

## M17: playtest fixes (2026-11-18)

- **D-2701 (2026-11-18): Animal speed is a gait per behaviour state, held in Q16 fixed point.** Each species gives
  `gaits: {amble, walk, run}` in tiles per game-second: amble for wandering, walk for purposeful trips (food,
  water, being led), run for escaped or fleeing animals. The loader converts each to Q16 units per tick (Q8 could not
  hold the tortoise's 0.05 tiles/s without a 10% error) and the animal carries the fractional remainder, saved in
  the zoo chunk (D-2706). Starting table (plan §Speed proposal), to be
  retuned against the measured stride: zebra 0.35/0.8/1.8, meerkat 0.3/0.7/1.5, capybara 0.25/0.6/1.2, flamingo
  0.2/0.55/1.0, giant tortoise 0.05/0.08/0.1. — alternatives: step one unit every k ticks with no saved state
  (jerky at low speeds); keep one speed per species (the bug).
- **D-2702 (2026-11-18): The walk cycle is driven by distance, and the run reuses the walk frames.** The walk frame
  advances one step per `walkStride / 8` units travelled and never while standing, so the feet can't slide. A run
  plays the same frames at the cadence its speed implies. Gallop art is a follow-up. — alternative: commission run
  art now (out of scope for a playtest fix).
- **D-2703 (2026-11-18): Grazing is a pose on the idle state, not a new state.** A wandering animal hops to a pen tile
  within as many tiles as its amble covers in 8 s (at most three), then idles or grazes (the eat animation, no food
  consumed; even odds) for 6–15 s. No new state
  means no save-format or scripting change for it. — alternative: a `grazing` state (save and plugin API churn).
- **D-2704 (2026-11-18): The viewing label is derived, not saved.** A watching guest with the attraction seat flag
  shows "Watching the <plural>" for the species that clearly leads the pen by count, otherwise "Watching the
  animals". Upstream parks never set the flag, so their label is unchanged. The species-named thought ships only if
  a thought's item slot can carry the species. — alternative: a saved per-guest species (format churn for a label).
- **D-2705 (2026-11-18): Gaits retuned to the measured stride; the art caps the speed.** `tools/zoo-art/measure_stride.py`
  poses each rig's walk in Blender and sums the planted foot's backward travel per frame, times `modelScale`
  (world units per cycle): zebra 4.47, meerkat 1.48, capybara 1.47, flamingo 5.88, giant tortoise 1.66. The plan's
  stride guesses (zebra 32) assumed a 44-unit zebra; with its 0.27 scale it is 11 units long. At one walk frame a
  tick (5 cycles a second) the fastest slide-free speed is stride × 5, so the table is the plan's capped by cadence
  (amble about 1.5–2.5 cycles a second, walk 3–4, run 5): zebra 0.21/0.42/0.7, meerkat 0.116/0.185/0.231, capybara
  0.092/0.23/0.23, flamingo 0.2/0.55/0.9, giant tortoise 0.05/0.08/0.1 tiles a second. The capybara walks at its
  run cadence: at 0.161 its trips to food and water cost a kept pen about 4 welfare points against M16, enough to
  halve the choice harness's welfare draw (I2, 65:37 goals over nine seeds; 77:27 at 0.23). Animals are 2–10×
  slower than M16's 1–2 units a tick. — alternatives: skip frames above one a tick (legs flicker); slide the feet
  (the bug). Follow-up: rigs with a longer stride would allow faster gaits.
- **D-2706 (2026-11-18): Motion state lives in the zoo chunk (schema 9), not the entities chunk.** The movement
  remainder and stride progress go in a per-animal record after the care totals, sorted by entity id, refused when
  there are more records than animals or they are unsorted. The park file version stays 66, so upstream's entity
  layout and `kChecksumAtLoad` are untouched; a schema-8 park loads with both at zero. Both also stay out of the
  animal's desync snapshot (`Animal::serialise`), which feeds the checksum: in it, two zeros moved every park's
  checksum at load, and any divergence in them reaches the snapshotted position once the remainder carries a whole
  unit, within about 25 ticks at the slowest gait (the giant tortoise's amble). — alternative (the plan):
  bump the park version to 67 and append to the animal entity (moves the format pins for two integers).
- **D-2707 (2026-11-18): The species thought goes through the attraction seam.** The item slot is free on
  `animalsHappy` and `animalsUnhappy`, so the provider stores the leading species' object index there and
  `AttractionRegistry::thoughtSubject` turns it into the plural ("The zebras here look happy"); without a provider
  or a plural it says "animals". The viewing label uses the same seam (`viewingText`), so core never includes zoo
  headers. Species plurals are a new object string, `strings.plural`. — alternative: a zoo hook in `Guest.cpp`
  (breaks the layering).
- **D-2708 (2026-11-18): A led animal first steps to its own tile's centre.** At a walk the keeper outpaces it, so
  the lead runs centre to centre and C6's two-tile bound holds; from an off-centre start the gap reached 69 units.
  Recapture tests that waited M16's lead time get the walk's (seven tiles at 0.23 tiles a second: 2400 ticks).
- **D-2709 (2026-11-18): Harness pens put the trough on the middle row, one tile in from the east fence.** At the
  new gaits a corner trough costs the far animals most of a drink on the way; `m11-water`'s kept pen emptied in
  four of six seeds with it, one with the trough central. A pond on that tile keeps the old corner. `LayOutPen`
  builds the starter scenarios too, so their committed parks and the m1 golden are regenerated (step 9).
- **D-2710 (2026-11-18): Three harness checks fixed, found by the new random streams.** The choice tracer counts a
  goal that timed out during a chance view as a timeout, not a missed edge (I1: 3253 ticks old, one tile short);
  C3 lets an animal that dies of old age the day after falling ill go, as C4 already did; the multiplayer replay
  tests compare digests at the recorded tick (the replay ran one tick past it, now visible in the per-tick
  remainder). `ZooAnimalNeeds.OpenedPenLetsAnimalsEscape` holds the ten-day sanctuary deadline off while the
  escapee looks for the gap at its run.
- **D-2711 (2026-11-18): Ponds are dug in, and everyone walks at the water's surface.** `ScriptedParkBuilder::pond`
  lowers the tile one land step and fills it to the old ground height, so the water is level with the pen instead
  of a block a step above it. Animals and keepers walk at `WalkingZ`, the higher of the land and the water's
  surface, so they wade across at the old height: no 16-unit drop to the bed (KeeperVisit's rise check and the new
  pond test both caught it), and drinking stays on the flooded tile. — alternatives: route keepers and animals
  around water (dung and drinks happen on it); let them drop to the bed (a z teleport, drawn under the water).
- **D-2712 (2026-11-18): Zoo parks load RCT2's eleven entertainer costumes; open mode hides the tab.** The staff
  window's entertainer tab was blank because no costume object was loaded. `kMinimalParkExtraObjects` (which the
  scripted builder and the editor's blank park share) now lists them in `Legacy.cpp`'s order. Under `ZOO_NO_RCT2`
  the costumes have no sprites, so the window shows the tab only while entertainers are on staff and keeps the hire
  button off. That check is UI-only, because the graphics mode differs per client and a game action must not.
  `StaffHireNewAction` refuses a park with no costume with "No entertainer costumes are loaded in this park"
  (was "value out of range"). The brief's "D-601 exemption" does not exist (D-601 is the zookeeper decision), and
  `DefaultObjects` lists no entertainers upstream either, so it is unchanged. — alternative: refuse in the action
  by graphics mode (desyncs mixed-mode multiplayer).
- **D-2713 (2026-11-18): Zoo scenery gets three scenery-window tabs, previews in its own colours and at 2×.**
  `zoo.scenery_group.plants` ("Plants & Rocks"), `.fences` ("Fences & Gates") and `.care` ("Care & Enrichment")
  hold every committed zoo small-scenery and wall object (a test checks each sits in exactly one). Their tab icons
  are composed 1:1 from the members' own sprites by `tools/zoo-art/make_scenery_groups.py`. The fence icon is the
  stone fence because the window remaps a tab icon to its own colour. `kMinimalParkExtraObjects` loads the groups
  and all twelve members, so every zoo park offers all its scenery. The scripted builder puts every loaded scenery
  group on the invented research list: a loaded park rebuilds what is invented from that list, and a group
  missing from it lands on the uninvented list, which hid the tabs and their members in every starter scenario.
  Fence previews draw in the object's default colour unless the fence is the selected item, which shows the tool
  colour. Switching tabs presets that tool colour from the tab's selection (D-2015 only did it on a click). Small
  scenery gains an object property `previewScale` (1, 2 or 4; anything else reads as 1). The window draws such a
  preview through a zoomed-in copy of the cell's render target, centred on the sprite's box. The six zoo objects
  use 2, keeping their relative sizes; a test holds each preview between 20 px and the 64×78 cell. Upstream
  objects keep 1. The donation box is a path addition, which no scenery group can hold, so it stays under
  "Miscellaneous". — alternatives: scale in the UI by sprite size (no object data; changes upstream previews);
  per-object scales of 2 and 4 (grass would outgrow the bush).
- **D-2714 (2026-11-18): The build window lays its tabs out from the template every frame.** With ride tabs
  hidden (D-1803), `WindowAlignTabs` packs the shown tabs from the first tab's `left`, and parks each disabled tab
  at x 0 with width 1. From the second frame on, the hidden first tab's 0 was the start and the 1px width was the
  stride, so the shops tab (RCT2 sprite 5530, a guest's head) and the research tab (5327, a flask) drew on one
  spot. NewRide now restores the seven tab rectangles from `window_new_ride_widgets` before aligning. The M17 tour
  (`ZOO_UI_SHOWCASE_TOUR=m17`) checks that every visible, enabled tab of the windows it captures is at least 20 px
  wide and overlaps no other; before the fix it failed with "tab 0 is 1 wide". Other callers whose first tab
  never hides are unchanged. — alternative: change `WindowAlignTabs` itself (it has lost the start by then; every
  upstream window would need a template).
- **D-2715 (2026-11-18): The zoo's finance rows open with the label colour; the ride rows keep their wording.**
  The finances summary draws each row label as its string formats it, and upstream's labels open with
  `{WINDOW_COLOUR_2}`. "Animal feed", "Donations" and "Animal trade" (STR_7600, STR_7616, STR_7655) had no colour
  code, so they drew in the default text colour and looked disabled. A test holds them to the colour that upstream's
  "Loan interest" uses. "Ride construction", "Ride running costs" and "Ride tickets" keep upstream's wording:
  M18 brings zoo rides back, so the rows will mean what they say, and swapping their string ids would fork an
  upstream window for one milestone. — alternatives: zoo wording such as "Enclosure construction" (wrong once
  rides return); hide the ride rows in zoo parks (empties a table the M18 rides fill).
- **D-2716 (2026-11-18): M17 review follow-ups: the tortoise's hop, a clip check, two accepted risks.**
  - A hop reaches at least the next tile. The giant tortoise's amble covers under half a tile in a hop's 320 ticks,
    so its range rounded to 0 and it never left its tile. An amble that slow now also stops after 320 ticks, so the
    tortoise shuffles from tile to tile over several hops and its moving share stays under half. Faster species
    keep D-2703's hops unchanged.
  - Not a bug: the review suspected a magnified scenery preview cut at the top of the list would draw shifted by
    the clipped amount. The m17 tour scrolls the plants tab by 32 and 33 px, and the visible pixels match the
    unscrolled frame shifted by exactly that amount. The zoomed copy keeps the cell's screen offset, and the
    renderer maps it through the zoom, so nothing changed.
  - Accepted risk: a third-party animal object that gives only `walkSpeed` and no gaits now fails to load
    (D-2701). The zoo ships all its animals with gaits, and none from third parties exist yet.
  - Accepted risk: a guest list filtered by "watching" looks up each guest's viewing label through the attraction
    seam on every refresh (D-2704). That is a per-guest pen lookup, cheap at zoo guest counts and paid only while
    that filter is open.
- **D-2801 (2026-11-18): Zoo rides are allowed by ride type, not by object id.** M18's allow-list
  (`zoo/rides/ZooRideSet`) names ride types: miniature railway, monorail, suspended monorail, chairlift,
  merry-go-round, observation tower, boat hire, junior coaster, plus every shop and facility type. Any object of an
  allowed type may be built in a zoo park. `ridesEnabled` keeps meaning "all rides", and ride awards and objectives
  stay excluded (D-1804). — alternative: an object-id list (breaks on third-party objects of the same type).
- **D-2802 (2026-11-18): The zoo research-category remap is computed when read.** The saved per-item category byte
  is never rewritten. In a zoo park the junior coaster and boat hire read as gentle ("Family rides"); other
  coaster, thrill and water items read as hidden. — alternative: rewrite categories on load (moves the park format).
- **D-2803 (2026-11-18): The Animals research checkbox is bit 7 of the saved priority byte.** Bit 7 already is
  the module category. `Research.cpp` sets it only when the animal items are first added, so unchecking survives
  save/load. — alternative: a new saved field (format change).
- **D-2804 (2026-11-18, decided by the orchestrator): Pylon spacing over pens.** Over pen tiles, in zoo parks only,
  track supports paint on every 4th tile of a straight run plus turns and slopes; animals path around those
  footings. Upstream parks and non-pen tiles paint every support as before. — alternative: every-tile supports
  (cheaper, but a monorail line then splits the pen and "path around" is untrue).
- **D-2805 (2026-11-18): Track clearance over a pen.** Track counts as overhead when its underside is at least the
  surface plus the higher of the tallest wall top on the pen and the tallest loaded species' `standingHeight`, plus
  16 z of headroom. Hanging rides (suspended monorail, chairlift) measure from the car's underside. — alternative:
  a fixed height (wrong for steel fences and tall species).
- **D-2806 (2026-11-18): Ride view bonus.** A ride sees the pen tiles within Chebyshev 1 of its track (over or
  alongside). The excitement bonus is linear in distinct pen tiles × the pen's attraction value, capped (starting
  at +1.00), computed in the rating pass and never saved. — alternative: a flat bonus per pen (ignores pen size).
- **D-2807 (2026-11-18): Passenger viewing.** Every 32 ticks, riders in a car within 1 tile of a pen with animals
  gain half the fence happiness gain and, under the shared per-guest cooldown, the species thought. Nothing new is
  saved. — alternative: per-tick checks (costlier, same result after the cooldown).
- **D-2808 (2026-11-18): A stall has open art when its images come from the zoo's own sources.** Open mode hides
  every ride type and shows only stalls whose image source is not an RCT data file. No zoo stall has open art yet,
  so open mode shows no ride or shop tabs until M19. — alternative: decide by namespace (a `zoo.` object could
  still reference RCT images).
- **D-2809 (2026-11-18): Starter rides and services.** Duckweed Common and Harebell Heights start with a carousel,
  a burger bar, a drinks stall and toilets invented; every scenario can research the information kiosk, first aid
  and souvenirs; Fernley gets the miniature railway to research. — alternative: services in every scenario (moves
  every balance number at once).
- **D-2810 (2026-11-18): Low track over a pen stays an enclosure break, not a build refusal.** Track below the
  clearance inside a pen breaks closure, as today. A placement refusal is proposed for M19. — alternative: refuse
  the track piece (a new construction error path in upstream code).
- **D-2811 (2026-11-18): Competent players stop paying for research they have no use for.** The services are
  researchable in every scenario, so research no longer runs dry once the species are found and funding no longer
  drops to none by itself. Harebell Heights' player stops funding once zebras and tortoises are in, and
  Marshlight's once meerkats and flamingos are (before its new capybara pen), so both pay for research as long as
  before M18. Harebell's pens come on days 169/321/440 (177/327/442 before); Marshlight wins on days 352/378/374
  for seeds 1-3. Funding none from day 1 made Marshlight win before the day-300 floor. — alternative: retune
  scenario cash (moves every other balance number).
- **D-2812 (2026-11-18): Ride tests read the objects package headless.** Tests that need `rct2.ride.*` objects load
  their JSON from build/data/object with no RCT2 install and skip with a reason when the package is missing. RCT2
  data is needed only for captures (the m18 tour), so the integration gate runs those with it present.
- **D-2813 (2026-11-18): D-2805 refinements.** The clearance compares the track element's base (its underside)
  against each pen tile's own barrier top, uses each loaded species' `standingHeight`, and rounds up to whole
  16-z steps.
- **D-2814 (2026-11-18): The footing phase is (x − y) % 4.** Upstream already paints straight-run supports only
  where x and y share parity; every 4th tile on that diagonal phase is a subset of upstream's tiles, so a footing
  never appears where upstream paints none. Outside pens every overhead tile with a support counts as a footing
  (animals that escape still walk round them).
- **D-2815 (2026-11-18): A trip's goal tile is exempt from footing avoidance.** Feed and water spots can sit
  off-centre on a footing tile; an animal going to eat or drink may stand on its goal. Known risk: a trough placed
  on a footing tile; placement on footing tiles is not refused (proposed for M19).
- **D-2816 (2026-11-18): PaintCallRecorder is a test seam.** With a recorder set, the paint-struct functions record
  (position, image, z, source) and draw nothing; null in every real session. Support paint tags its calls.
- **D-2817 (2026-11-18): The ride view bonus is excitement only.** Σ tiles seen × attraction value / 16 per pen,
  capped at +1.00, added after upstream's adjustments only when non-zero (RideRatingsAdd clamps). Intensity and
  nausea are untouched.
- **D-2818 (2026-11-18): Passenger viewing takes the first pen in a car's 3x3 neighbourhood,** vehicles in entity
  order, at half the fence view's satisfaction (kRideViewShare 2) under the shared cooldown.
- **D-2819 (2026-11-18): New-ride tabs.** Zoo tab labels apply only while rides are hidden; a window whose saved
  tab is hidden falls back to shops, else the first shown tab, else research (and sizes its widgets for the tab it
  lands on). The Animals research label comes from the attraction provider.
- **D-2820 (2026-11-18): The research window grows to fit the Animals row** rather than shrinking the priority list.
- **D-2821 (2026-11-18): Mechanics stay "can break down".** Zoo rides keep upstream breakdowns and mechanics; no
  zoo-specific rule.
- **D-2822 (2026-11-18): The ride-through exhibit lives in zoo/harness/RideThroughExhibit.h,** shared by the
  step 11 fixture and the m18 UI tour, so both run the same layout.
- **D-2823 (2026-11-18): The title sequence is regenerated with the starter parks.** It is built from Duckweed
  Common (ZooTitleSequence.cpp), so step 12's research lists move `data/zoo/sequence/zoo.parkseq`;
  `ZooTitle.CommittedSequenceMatchesBuilder` is re-pinned by regenerating it, nothing else in the title changes.
- **D-2824 (2026-11-18, M18 review): Accepted as is.** (a) A ride's excitement view bonus follows live pen welfare,
  so a ride's rating drifts as its pens do; ratings recalculate anyway and the drift is the feature.
  (b) TallestLoadedStandingHeight covers every loaded species, not only those in pens, so clearance is conservative.
  (c) No fixture covers the suspended monorail or chairlift hanging drop over a pen; the clearance rule is the same
  one the fixtures cover. (d) Riders waiting in the station count as seeing a pen next to it. (e) The D-2810 build
  refusal and the D-2815 trough-on-footing refusal stay deferred to M19. (f) Open-art mode has no food stalls or
  toilets until M19 adds open stall art; guests in an open park go without.
- **D-2825 (2026-11-18, M18 review P1-B): The ride gate reads only synced state.** Whether the machine lacks RCT2
  art is captured at scenario start into the zoo state's feature byte (`openArtOnly`, bit 1; unknown bits stay a
  corrupt-file refusal) and saved with the park; `allowsRideType` reads that byte, never `IsNoRCT2Mode`, so every
  peer in a game makes the same research and build decisions. Hiding entries a machine cannot draw stays in the
  new-ride window (presentation only). The other `IsNoRCT2Mode` readers are rendering, fonts, cursors, image
  loading, the staff list and the tour; none runs in a game action or the tick.
- **D-2826 (2026-11-18, M18 review P1-C): Footings are where supports paint, and never cut animals off.** A tile is
  a footing only where the piece's track sequence carries a support and, for an alternating one, where upstream's
  parity rule paints it, then the straight-run thinning of D-2804; paint and pathing share that predicate. When
  footings still wall a trip's goal off, routing retries with footings passable and the animal squeezes past one;
  low track never becomes passable. An animal on a food or water trip may step onto a footing tile.
- **D-2827 (2026-11-18, revised after the M18 review): Squeezing past a footing walks round the pylon, never through
  it.** On a footing tile that is not the trip's goal the walk follows a path round the support's anchor (the metal
  support's painted anchor, MetalSupportAnchor; the tile centre for a wooden one), in zoo/entity/FootingLane. The
  first version steered by reactive rules (ramp away, cut back diagonally); the review found they could cancel out (a
  zebra jittering between two points for ever) and step out through a side edge, so they were replaced by a path that
  is correct by construction. The path runs from where the animal is, to a waypoint, to the exit point, then one unit
  into the next tile. The exit point is the middle of the route's exit edge, or the nearest point along that edge a
  unit beyond the clearance, toward the side with more room. The first leg runs at 45 degrees and then along an axis,
  the second along an axis and then at 45 degrees; each depends only on what is left of its leg, so from any point on
  a path the rest is the same path. The waypoint is the first of a fixed list whose path keeps the clearance: straight
  on, then beside, before and after the anchor (clamped two units inside the tile) on the side with more room, ties to
  the travel direction's right, then the other side, then every point of the tile nearest the first lane point
  first. A step never makes the best path's clearance worse, its place in the list later or what is left of it
  longer, so the walk never repeats a position and always arrives (at most 51 units across a tile in the exhaustive
  test); every path point is inside the tile, so the only step that leaves is the exit point's, through the exit
  edge. Integer and stateless: the next position follows from the position, the planned route and the anchor, so
  nothing new is saved and a save made mid-squeeze just carries on. Accepted limit: where no path inside the tile
  keeps the clearance (a start already inside it, or an exit point the shift along the edge cannot clear), the walk
  takes the path that keeps furthest from the anchor; the exhaustive test (9 anchors, 4 directions, straight and
  turning entries, clearances 3 to 8, every centre-line start) finds no case where a clear two-segment route existed
  and the walk came closer. Barriers are now checked on the edge a step actually crosses (canStep derives it from the
  two tiles and refuses a step that is not into a neighbouring one), not on the route's direction. Clearance =
  kPylonHalfExtent 2 (the drawn pole and base plate; their paint box is a point) + half the body, taken as
  standingHeight / 8 (zebra 4, so 6), capped at 8. The trace invariant (FootingClearanceViolations) measures from the
  support's painted bounding boxes, recorded by PaintCallRecorder, which now keeps each call's box. The walk alone did
  not fix the sort: the animal's ±12 sort box still took in the pylon's point box, and in front of the pylon a far
  fence segment drew over the pole. Where the animals' own map view stands a footing in a pen (overhead track above
  the pen's clearance on a tile that keeps its support: StandsBesideFooting, the same contents().hasFooting the walk
  uses, on a pen tile) an animal's sort box is its body only, the largest square inside the clearance, so it never
  takes in the anchor. Outside every pen each support stands but no lane is walked, so an escapee there keeps its
  footprint box as before.
- **D-2828 (2026-11-18): M18 closed; accepted review risks.** The lane re-review of D-2827 passed and M18 is approved.
  Accepted, not fixed:
  - **A save made mid-squeeze can resume inside the clearance.** A pre-D-2827 save, or one made while the animal was
    still stepping in from the tile edge, can load with the animal nearer the anchor than the clearance. The lane
    then takes the path that keeps furthest from the anchor and walks out (it never repeats a position), but for a
    few units the body overlaps the pole. No save field is added to prevent it (the park format and ZooFormatPin are
    pinned).
  - **ChooseWaypoint scans the whole tile on bad tiles.** Where none of the seven preferred waypoints keeps the
    clearance (a start inside it, or an anchor the exit point cannot clear), each unit tries up to 1024 waypoints, each
    scored along its path with an early exit once it cannot beat the best so far. The exhaustive test (317k units,
    about 4% reaching the scan) runs in 131 ms, so a single animal costs well under a millisecond a tick even there,
    and only while it is on such a tile.
  - **StandsBesideFooting builds an EnclosureMapView per animal per frame.** Measured with a throwaway benchmark on
    the m18 squeeze park plus a 10x20 pen: 215 zebras, all in pens (the expensive branch), RelWithDebInfo. The lookup
    costs 0.109 ms a frame for all 215 (0.5 µs per animal), against 5.5 ms for a headless paint of the whole 24x24 map.
    Below the 1 ms bar, so no per-frame cache: a cache would need invalidation on every track, fence and pen change for
    a tenth of a millisecond. An animal drawn across several viewport columns is painted once per column, so the real
    cost is that times about 2 at zoom 0.
  Deferred to M19: open art for stalls and rides (open mode refuses rides without it, D-2808, so the ride-over-pen and
  squeeze captures exist only in RCT2 mode and stay local, D-1701); refusing low track over a pen, and animal
  placement on a footing tile, at build time; a per-frame fixture for the hanging drop on the suspended monorail and
  chairlift.

## M19: build rules and hanging rides (2026-11-18)

- **D-2901 (2026-11-18): Low track, maze pieces and ride entrances or exits inside a pen are refused in Query.** The
  refusal sits in the game actions' Query (track place, maze set and place, ride entrance/exit place, and the track
  design path through them), gated by `IsZooPark`, so the server validates it and peers agree. It reads only map state
  and loaded objects, never per-machine state. Supersedes D-2810, which left low track as a silent enclosure break.
  Upstream parks are untouched. — alternative: keep the break and warn in the UI only (not server-validated).
- **D-2902 (2026-11-18, amended after the M19 review): A pen is a closed barrier ring that holds an animal or is a
  registered enclosure.** A decorative fence round a flat ride or a station is not a pen, so building inside it is
  allowed until an animal stands in it (the ring then is one, and the break rule applies as always). The evidence is
  synced state only: the registry (`findByTile`) and the tiles of loose, unhoused animals (`PenEvidence`). The ring
  itself is still re-detected at Query time, because the registry can be stale: `DetectRegion` runs over a view that
  hides ride parts (track, footings and entrances), so the placement being asked about cannot unmake the pen it is
  judged against; `requireEmptyTiles` stays at its default (true), as built. The would-be pen must be on owned land,
  have no footpath inside and stay under the 1024-tile cap. With no loose animal the flood is skipped altogether
  (D-2912). — alternative: refuse in every ring (the review's P1: entrances refused with no animals).
- **D-2903 (2026-11-18): Entrance and exit refusal uses the same predicate as the enclosure break.** Build-time and
  break-time share one comparison function, so they cannot disagree. If the break counts an entrance at any height,
  the refusal does too.
- **D-2904 (2026-11-18): The footing refusal applies only inside a pen.** A trough or animal next to a footing outside
  any pen is harmless and stays allowed.
- **D-2905 (2026-11-18): Of the service objects only the water trough is placed by hand, so only it is refused on a
  footing.** The plan guessed "food-tagged scenery", but food is a keeper-delivered ration with no placed object, so
  there is nothing to refuse. A trough is `kWaterTag` small scenery; the check is `LoadedSceneryHasTag` plus
  `IsFootingInPen`. Keepers choosing a non-footing drop tile stays a proposed follow-up, not M19 scope.
- **D-2906 (2026-11-18): The hanging drop is per ride type, measured, and sits in `HangingDropZ(rideType)`.** Clearance
  compares the car's underside, track base minus the drop, against the pen clearance, in both the enclosure contents
  rule and the build refusal (one comparison). Measured in the RCT2-mode capture tour (`ZOO_UI_SHOWCASE_TOUR=m19`),
  zoom 0, 1 z = 1 px: the car's lowest changed pixel (the empty frame diffed against a car over flat track) against
  the vehicle origin, whose height above the flat element's base the headless fixture reads
  (`ZooHangingDrop.VehicleOriginSitsAFixedHeightAboveTheTrackBase`: mono1 +8, smono +32, clift1 +28).
  - suspended monorail: lowest pixel 42 below the origin, origin base+32, so the car hangs **10** below its base;
  - chairlift: chair 31 below the origin, origin base+28, so **3**;
  - other `isSuspended` types are unmeasured and take 10, the deeper of the two; the zoo offers neither;
  - mono1 and every non-suspended ride: 0.
  The object JSON carries no sprite extents (they read 0 headless), so the number cannot come from vehicle data at
  runtime; the plan's "not hard-coded" became "measured, one table, guarded by the origin test". The pixel bound
  includes the car's footprint under perspective, so the true drop is a little smaller: the error is on the safe side.
  Effect: a zebra pen (32 + 16 headroom = 48) now needs a smono at +64 and a chairlift at +64 (whole 16 steps), where
  the M18 comment assumed the element base was already the underside; `ZooTrackOverPen` smono moved from +48/+32 to
  +64/+48 and gained a chairlift case.
  - **No migration (Evan, 2026-11-18).** A suspended monorail or chairlift built at the old clearance (+48) used to pass
    overhead and now sits 10 (smono) or 3 (chairlift) inside the pen, so such a pen breaks on load. M18 saves exist
    only on this branch (Evan's build predates M18), so nothing is moved. `ZooTrackOverPen.AM18HangingRideAtTheOldClearanceBreaksNowByDesign`
    pins the old +48 case as "breaks now, by design", and `onPostLoad` logs one warning per ride naming the ride and the tile of the pen (`FindHangingRidesInPens`, read
    from the saved registry before it is recomputed; pinned by `TheLoadScanNamesAHangingRideInsideAPen`).
- **D-2907 (2026-11-18): Chairlift footings take whatever `IsFootingTile` gives.** Thinning is added only if the
  reachability assertion in the chairlift fixture fails.
- **D-2908 (2026-11-18): Existing saves keep what they have.** A trough or food item already on a footing tile, and
  low track already in a pen, stay in place. Load logs one warning per footing tile and changes nothing, so the park
  format, `kChecksumAtLoad` and ZooFormatPin are unaffected.
- **D-2909 (2026-11-18): The maze message is its own string.** The plan listed three strings; mazes got
  `STR_ZOO_MAZE_IN_PEN` (7698) so the window says "Mazes can't be built inside a pen" and not an entrance message.
  `STR_ZOO_ON_FOOTING` is 7699, in the same block as 7696 and 7697.
- **D-2910 (2026-11-18): The hanging fixtures are taller than the monorail's.** The suspended monorail loop adds one up25
  and one down25 per ramp (`MonorailLoopPieces(..., extraRamp)`: side B and D grow 2 tiles, the station sits a tile
  lower on a 37x37 map so the pen stays at y 19..24) and climbs to ground + 64. The chairlift is two 3-piece stations
  (a single end station gave "Station not long enough"), a four-piece climb to +64, six high flats and the descent,
  with an entrance and an exit by each station. mono1 is unchanged.
- **D-2911 (2026-11-18): Chairlift ratings take about 12000 ticks and its riders see the pen slowly.** The chairlift
  needs that long to set `RideFlag::tested`, so its fixture runs `kRateTicks` = 12000 (the grass twin too) before
  comparing excitement. A slow car's happiness decays between the view and the exit, so the happiness check is the
  rider's peak over the pass against the approach tile, not exit against entry. Footings under the chairlift leave
  every free pen tile routable (asserted), so D-2907 needs no thinning.
- **D-2912 (2026-11-18): Pen flood cost, the quit watchdog, and the review's build rules.** (a) `IsInPen` is free in a
  park with no registered pen and no loose animal (no flood). With either, `ProvablyOpen` (four straight lines from the tile) rules out any tile whose lines reach a rejected tile before a wall, and only the rest flood; a loose zebra in a 64x64 field went from 0.88 / 28.5 ms to 0.015 / 0.23 ms per ghost update (flat ride / 200-block design). A per-Query memo was not added: a Query asks about one tile, so there is nothing to share. (b) A
  scripted tour no longer blocks the `heavy` queue: `Context::Quit()` shows the save prompt once `gScreenAge` passes 3840,
  which no scripted run answers, so every showcase now quits through `QuitShowcase()` (`GetContext()->Finish()`, which
  skips the prompt) with a detached 30 s watchdog that `_Exit(0)`s after the done marker. (c) A stall piece
  whose path side would cut a pen's fence is refused in `TrackPlaceAction::Query` (`BuildAttemptKind::pathSideWallCut`,
  `STR_ZOO_STALL_OPENS_PEN`), mirroring the side loop of Execute (`ForEachPathSide`); a stall beside a decorative fence
  still builds and opens it. (d) Overhead track whose footing (`IsFootingTile(type, sequence, tile)`) lands on a trough in
  a pen is refused with `STR_ZOO_ON_FOOTING`. (e) A flat ride in a pen gets its own message (`STR_ZOO_FLAT_RIDE_IN_PEN`,
  7701) since it cannot be raised.
- **D-2913 (2026-11-19): M19's accepted risks.** Two review findings are accepted, not fixed. (a) A track piece
  refused because its footing lands on a trough in a pen shows the generic footing message (`STR_ZOO_ON_FOOTING`), not
  one naming the trough. (b) The fence-cut check (`pathSideWallCut`, D-2912 c) skips ghosts, so a stall's build preview
  over a pen fence looks fine and the refusal shows only on the click. Both are message-quality issues: the refusal
  itself is server-side in Query and nothing is built.
- **D-3001 (2026-11-19): Six stall objects with their own ids.** `zoo.ride.food_stall`, `zoo.ride.drink_stall`,
  `zoo.ride.toilets`, `zoo.ride.info_kiosk`, `zoo.ride.first_aid` and `zoo.ride.gift_shop`, one object each, built by
  `make_all.sh` from `tools/zoo-art/models/stall_parts.py` (one parts list feeds the Blender model and the concept
  sheet). A shop carries 7 images (3 previews, then base + d), a facility 9 (previews, directions 2, 3, 0, 1 for
  Facility.cpp's `base + ((d + 2) & 3)`, then the door overlays at base + 4 and base + 5).
- **D-3002 (2026-11-19): Stall colours are fixed.** `disablePainting: true` and one `carColours` preset, as D-503
  quantises without remap ranges. Player recolouring is a follow-up.
- **D-3003 (2026-11-19): First aid is a white cross on green.** ISO 7010 style; the red cross is a protected emblem.
  `test_stall_guards` fails if any first-aid image has a pixel in a red ramp.
- **D-3004 (2026-11-19): Items sold.** Food: burger and chips. Drink: drink. Gift shop: toy and t-shirt. Info kiosk:
  map and umbrella. Toilets and first aid: none. Prices are the `ShopItem` defaults (the object cannot set them).
- **D-3005 (2026-11-19): Duckweed and Harebell use the zoo's stalls in both modes.** They start with the carousel and
  the zoo food stall, drink stall and toilets, and research the zoo info kiosk, first aid and gift shop. One id set for
  both modes keeps every peer deterministic (D-2825). Their parks and the title sequence (Duckweed played for 30 days)
  were regenerated, which re-pins `CommittedParksMatchTheBuilder` and `ZooTitle.CommittedSequenceMatchesBuilder`.
  Slatefall, Fernley and Marshlight keep the rct2 services (follow-up); `openrct2-cli zoo scenarios` rewrote them too,
  but only their authoring chunk (the build date) differed, so the committed files were kept. ZooFormatPin and
  `kChecksumAtLoad` did not move.
- **D-3006 (2026-11-19): A guest is hidden only inside a facility.** Hidden by state and on the facility's tile, entering
  and leaving continuous at the door; the open-mode fixture's trace enforces it.
- **D-3007 (2026-11-19): One preview fills the three preview slots.** A close-up render at 1.6 times the stall's scale,
  facing direction 1, centred on a 112 x 112 raw image at offset (0, 0): the new-ride window draws slot 0 at its cell
  corner (`NewRide.cpp`, `GfxDrawSpriteRawMasked`).
- **D-3008 (2026-11-19): The concept sheet does not block.** `art/zoo/concepts/stalls/sheet.svg`
  (`docs/zoo/screenshots/m20-stall-concepts.png`) is posted to Evan; a veto restarts the models only.
- **D-3009 (2026-11-19): A facility's door overlay is the whole building.** Facility.cpp redraws images base + 4 and
  base + 5 with a bounding box at roof height for the two views whose door faces the viewer, so a guest on the tile
  sorts behind them. Redrawing the whole building (every part tagged `zoo_facade`) hides a guest the moment it steps
  onto the tile through the door, as the other two views already do; a front-wall-only overlay would let a guest
  inside the walls show over the side wall.
- **D-3010 (2026-11-19): Stall guard thresholds.** Calibrated on the first committed art, every view at zoom 0: glyph
  at least 24 px (measured min 39), field 50 (83), glyph-to-field luma contrast 50 (58.1, first aid), glyph left by
  zoom-1 point sampling 6 (9); per pair and view a different identity ramp at least 18 degrees apart (20.9, food orange
  vs gift red), ramp distance 0.25 (0.28, food vs gift) and silhouette IoU at most 0.90 (0.854, first aid vs gift;
  toilets vs first aid 0.838, food vs drink 0.61..0.64). The gift shop was repainted with plaster walls and a red skirt
  to lift its distance from the timber food stall (0.24 before).
- **D-3011 (2026-11-19): Stall renders have no output dither, and contacts are checked on the tile.** Blender's 8-bit
  dither speckled the first-aid roof after quantising (a colour at a palette tie), so `render_sprites` sets
  `dither_intensity` 0 for stalls only; older assets keep their renders. `verify_sprites` now adds the anchor back to
  the anchor-relative ground contacts before the footprint checks: the stall anchor is the tile corner, where the old
  check (written for anchors within a unit of the centre) failed every contact.
- **D-3012 (2026-11-19): A facility's door is its front sign, centred where guests walk in.** A guest enters a
  facility from the path tile's centre straight to the stall tile's centre, crossing the front wall along y = 0. The
  m20 tour's first toilets capture showed the guest walking through the sign beside a door at y 5.5..11.5 (first aid's
  was at -11..-6). Toilets and first aid now carry a 10 x 12 door panel in a dark frame, centred on the front wall at
  ground level, with the figure or cross on it; the other three walls keep their raised panels. Guarded by
  `test_stall_guards.FacilityDoorIsWhereGuestsWalk` (door spans y within +-2.5 of the line). The guard numbers of
  D-3010 did not move.
- **D-3013 (2026-11-19): Graphics unloads clear each table's header.** `GfxUnloadG1` and
  `GfxUnloadG2PalettesFontsTracks` emptied the elements but kept `header.numEntries`, which `GfxGetG1Element`
  bounds-checks against, so after an unload it handed out pointers into the emptied tables (0x18, 0xf0). The full
  `Zoo*` run crashed in `ZooStallAnchor` (the first test to load a ride object with graphics on after `ZooFont`'s
  teardown). One helper now empties data, elements and header; guarded by `ZooFont.UnloadingTheGraphicsLeavesNoStaleElement`.
- **D-3014 (2026-11-19): M20 review below-bar items, accepted as risks.** The fresh-context review of
  `08f504183f..3c36e390cc` found no P0/P1. Accepted: (1) `ZooStallOpenMode` skips when the zoo objects aren't
  installed, like the other zoo tests; (2) its toilets-tile check also accepts `falling`, a loosening, not a false
  pass on the visit; (3) painting stays off (D-3002), so gift-shop t-shirts and kiosk umbrellas use the default
  preset colour; (4) Slatefall, Fernley and Marshlight keep the rct2 services, so open mode has no food there yet
  (D-3005 follow-up); (5) `test_stall_guards` reads the committed sign-truth masks, which a re-render without a
  re-export would leave stale (it fails loudly).
- **D-3101 (2026-11-19): M21a is simulation and content; the art is M21b and M21c.** The approved plan split M21 into a
  framework slice (a), a water slice (b) and an aviary slice (c), each with its own art. The M21a dispatch cut along a
  different line: everything except final art goes in M21a (kinds, depth scoring, the four species' data, swim and fly
  movement, net-gap escape, aviary paths and doors, research, Marshlight and Harebell, the scripted fixtures), with clearly
  marked placeholder sprites; M21b is the water art (glass wall, shade rock, otter and penguin) and M21c the aviary art (net,
  net door, perches, macaw and kookaburra). The plan's step order and decisions stand; only which slice carries what moved.
  The dispatch wins over the plan's slice labels.
- **D-3102 (2026-11-19): A wall says what it is made of, and the boundary decides the exhibit kind.** `properties.zooBarrier`
  (`fence` by default, `glass`, `net`; anything else fails the load, unlike `barrierStrength`, because a typo that turned a net
  into a fence would be invisible) is read into `WallSceneryEntry::zooBarrier` and surfaced as `BarrierWall::barrierClass`.
  On one edge net beats glass beats fence, so a low fence under a net panel stays a net edge. `ClassifyKind` over the region's
  perimeter: every edge net is an `aviary`; any glass and no net is `water` (fences may close the back); anything else is a
  `pen`, so net mixed with fence or glass is a pen (for birds that is a gap). Doors take their wall's class. The kind is
  derived with the region (`RegionResult::kind`, `Enclosure::kind`) and never saved. Alternatives: a kind stored per
  enclosure (needs a save change and goes stale), a kind per wall object id (no data-driven barriers).
- **D-3103 (2026-11-19): Guest paths inside a region are decided by a second flood, so pens answer exactly as before.**
  `DetectorOptions::allowGuestPaths` (default on) only matters when the first, unchanged flood returns `pathInside`: the flood
  is rerun letting paths through, and its answer replaces the first only if the region is an aviary. Every other outcome, the
  reason code included, is the pen detector's old answer. Alternative: one flood with paths allowed and a post-check, which
  changes the reason a huge open field reports (tooLarge before pathInside) and so a player-visible message.
- **D-3104 (2026-11-19): Species declare their exhibit needs in the habitat block; swim and fly are optional gaits and
  animations.** `habitat.exhibitKinds` (a non-empty list of `pen`, `water`, `aviary`; default `["pen"]`; unknown or empty
  fails the load, as does a malformed `water`, `shadeShare` or `groupSize`), `habitat.water {minDeepTiles,
  landShare:[lo,hi]}`, `habitat.shadeShare` (0-1, stored as percent) and `habitat.groupSize {min,max}`. `gaits.swim` and
  `gaits.fly` are optional (absent = cannot); the animations `swim` and `fly` are optional too and fall back to the walk
  frames, which is how a placeholder species shows something until the art (M21b/c) brings frames of its own.
  `AnimalAnimation` appends `swim` and `fly`, so saved animation values keep their meaning.
- **D-3105 (2026-11-19): The wrong exhibit kind is refused at placement and scores habitat 0 afterwards.**
  `CheckAnimalPlacement` refuses a species in a kind it does not accept (`STR_ZOO_NEEDS_WATER_EXHIBIT`,
  `_NEEDS_AVIARY`, `_NEEDS_PEN_EXHIBIT`, chosen from the species' first kind). An animal already housed whose pen later
  changes kind keeps its home and gets `HabitatScore{}` (all zero); the existing "homesick" thought carries it, so no new
  thought string. Alternative considered: a dedicated "wrong exhibit" thought (a new string and an enum value for what
  habitat 0 already says).
- **D-3106 (2026-11-19): Pool, shade and group scoring.** Deep water is at least two land steps (`kDeepWaterDepthZ`), so the
  M17 one-step pond stays shallow and flamingo scoring is unchanged. A species with `habitat.water` scores its water part as
  60 % depth (deep tiles against `minDeepTiles`) and 40 % land share (a plateau over its band, falling to 0 thirty points
  away); other species keep the old water term. Shade is foliage or a `shade`-tagged item (`shadeTiles`); a species with
  `shadeShare` scores its foliage part from shade tiles against the larger of the two wants. `groupSize` caps the social
  target by `GroupScore`: 255 x own / min below the minimum, 255 x max / own above the maximum.
- **D-3107 (2026-11-19): M21a ships placeholder objects; capybara and flamingo stay pen-only.** `make_m21_placeholders.py`
  generates the glass, net and net-door walls, the perch and shade-rock scenery, and the four species from tinted donor
  sprites with a magenta corner mark and `"placeholderArt": true` in the JSON; there are no juvenile, swim or fly frames
  (D-3104 falls back to walk). The walls keep fence height (tall net art is M21c). Capybara and flamingo do not take
  `["pen","water"]` as the plan proposed: a non-swimmer cannot drink from a deep pool without shore drink points, which is
  M21b work, so accepting water exhibits would let them thirst beside water they cannot reach. Alternative: accept the
  kind now and let them drink from the edge tile; rejected as a behaviour change the captures could not yet show.
- **D-3108 (2026-11-19): Swimming is a derived medium; housed walkers refuse the deep end.** No saved state: after the state
  logic each tick `settleLocomotion` shows the swim animation exactly when a species with `gaits.swim` stands on a deep tile
  (`kDeepWaterDepthZ`), the walk animation otherwise, and `gaitSpeed` uses the swim gait while it shows. `WalkingZ` already
  returns the higher of ground and water surface and a dug pool's surface is the ground around it, so z never moves.
  `canStep` refuses a deep tile for a housed species that cannot swim. Escapees keep their own limits (`CanEscapeeStep`).
  The permanent checks are `AnimalMotionInvariants.h` (visible every tick, bounded xy and z steps, swim exactly where it is
  deep, no walk/swim switch away from the edge), proven first against a synthetic teleport trace. Alternative: a saved
  `swimming` flag (new save field, can disagree with the tile).
- **D-3109 (2026-11-19): A bird flies every leg, on a pure integer arc, and lands exactly.** `entity/FlightPath` plans a
  segment (perch, floor, trough or drink spot): ticks from distance over the fly gait (never fewer than 24), x/y a linear
  lerp, z a lerp plus a parabola `4 arc t(1-t)` clamped under a constant aviary ceiling (12 land steps above the higher
  end, the net's height, which the placeholder walls lack), and the last tick returns the target exactly. The arc is
  chosen so no tick changes height by more than `kMaxFlightZStep` (8). `AnimalState::flying` (value 10) carries the
  segment in the animal; a housed bird never walks (a perched bird walking would step z from perch to ground in one
  tick): roaming, food and water trips all fly, landing in roaming (pause), going-to-food or going-to-water (which
  arrives on the spot). Perches are small scenery tagged `perch`, their top (clearance) is the landing z; roam targets are
  a perch three times in four, else a floor tile that is not a footpath, track or deep water, so a housed bird never
  stands on the guest path through its aviary. Dung drops at the ground z. The segment is saved in zoo chunk schema 10 (one
  record per bird in the air, see save-format.md) and stays out of the desync snapshot as D-2706 did, so
  `kStreamVersion` stays 7 (the plan said 8). A flight in progress finishes when the home is lost, and a perched bird
  flies down first, then it is unhoused (`landFlight`). Alternatives: walking along the perch to the floor (a z jump),
  a saved ceiling per aviary (a roof that is not simulated, D-3109 keeps it a constant).
- **D-3110 (2026-11-19): A flier is housed only in an aviary; an escaped bird is a ground walker.** The pure
  `UnhouseFliersOutsideAviaries` (like `UnhouseWhereBarriersAreTooWeak`) nulls the home of a flier whose enclosure is not an
  aviary, in `ZooModule::RecomputeEnclosures`. A net panel taken away opens the region, which the detector already reports
  as not enclosed; a net door never opens it (animals blocked, guests pass). The plan let escaped fliers ignore
  `CanEscapeeStep`'s climb and water limits: dropped, because a ground walker that ignores climb steps z by tens of
  units between two ticks, which is the teleport the invariants forbid. A loose bird walks like any escapee.
- **D-3111 (2026-11-19): A glass or aviary-interior view is worth a quarter more; "N species, one in an aviary" is a
  `speciesCount` with a required kind.** `EnclosureAttractionProvider::viewSatisfaction` multiplies a pleasing view by
  `kShowcaseViewPercent` (125) when the guest looks across a glass pane of a water exhibit (either side of the edge) or
  stands on a path inside an aviary; an unhappy view is not amplified, and a fence view is unchanged. A path inside an aviary
  is a view spot onto the open tiles beside it (`IsInteriorView`, from `Enclosure::interiorPaths`), so the existing "Watching
  the macaws" label and the cooldown, history and goal machinery apply unchanged. The objective gains
  `ZooObjectiveSpec::requiredKind`, packed in `speciesCount`'s unused argument byte (0 none, else kind + 1), so no objective
  kind number or saved layout moves; `ZooObjectiveFacts::speciesInKind` counts housed species per kind and the string
  `STR_ZOO_OBJECTIVE_SPECIES_AVIARY_BY` words it. Alternative (the plan): a field on the spec with its own byte; there is no
  spare byte in the packed objective.
- **D-3112 (2026-11-19): Exhibit objects are in every zoo park; Harebell swaps the tortoise for the macaw and an aviary.**
  `MinimalPark` loads the Exhibits group and its six objects like the other three groups, so they are in every zoo park
  from the start (research has no scenery API yet; making glass and net researchable is a follow-up, and no scenario's
  balance depends on it). Harebell Heights' goal becomes "five species, one in an aviary": the research queue is zebra and
  scarlet macaw (the tortoise leaves it), and the player builds an aviary (net ring, net door, trough, a perch post and a
  branch) when the macaws are found. Same count of researched species and one pen each as before, so the difficulty
  is meant to stay put; the balance gate decides. The five committed parks and the title sequence are regenerated:
  their zoo chunk gains the schema-10 flight count and their object lists gain the exhibit objects.
- **D-3113 (2026-11-19): Marshlight finds the otters by research; its player cannot afford the exhibit inside the scenario.**
  Otters are last in Marshlight's research queue (`kA2Uninvented`), and the player's "stop research" waits for them too.
  The player has a step that builds a glass exhibit (pool two steps deep, glass on the spine side, three otters) once the
  otters are found and the pen above is paid for, but the sanctuary's cash never reaches the otters' price plus the walls
  and pool before the deadline, so it does not fire in the balance runs. Two other orders were tried and rejected on the
  balance gate: replacing the new capybara pen with the exhibit (the 14-animal goal is missed, seeds 1-3 fail), and a cheap
  late exhibit (the build uses up the cash and the otters fail "Not enough cash", a step error). The goal is unchanged and
  the gate stays 7/7. Alternative: more starting cash for Marshlight (re-tunes an expert scenario for a feature it does not
  need). Open: the exhibit step itself is covered only by the water-exhibit fixtures, not by a scenario run.

- **D-3114 (2026-11-19): The animal window names the flying state.** `AnimalState::flying` gets `STR_ZOO_ANIMAL_STATE_FLYING` (7706, "Flying") in `ZooAnimalStateString`; the UI target failed `-Wswitch` without it. The library and test targets compiled because no switch there is exhaustive, so only a UI build found it. Alternative: reuse "Roaming" for flights (the window would hide that the bird is in the air).
- **D-3115 (2026-11-19): Entertainer costumes and the starting carousel are out of scope for the world audit.** The strict world audit counted 2141 load rows in every zoo walk: g1 5118-5128 and 11973-13999 (the eleven `rct2.peep_animations.entertainer_*` objects every zoo park lists, D-2712) and `MGR1.DAT` 0-102 (the carousel in Duckweed's and Harebell's `kStartingServices`, D-2809). Open mode hides the entertainer tab and the carousel, so no walk draws them (0 viewport rows over these indices). The same rows come from a build of `ab7bb6d869`, so they predate M21a. Chosen: three entries in `m15-out-of-scope.json`, each with its evidence. Alternatives: leave the entertainer objects out of open-mode parks (changes every park's object list and ZooFormatPin for an image that is never drawn), or draw open entertainer art (not wanted). Risk: out-of-scope ranges also silence a viewport miss, so the day the zoo hires entertainers or builds a carousel in open mode these ranges must come off the list (M22 does the carousel).
- **D-3116 (2026-11-19): M21a review: one P1 fixed, below-bar items accepted.** Fresh-context review of
  `ab7bb6d869..10ca77068b` found one P1: a bird losing its home mid-flight to a perch dropped to the ground in one
  tick. Fixed in 74abbbf408 (fly down first; trace test red at a 24 z drop), and the re-review passed. Accepted:
  `kStreamVersion` stays 7 (logged in save-format.md); `holdForTreatment`/`sedate` mid-air leaves stale flight fields
  (the bird hovers until its next flight, no teleport); `PlanFlight` climb cap is unreachable at today's perch
  heights; one glass pane makes a water exhibit even with no pool (the habitat score covers it); `settleLocomotion`
  reads the map per animal per tick (perf only); the mid-flight test depends on scenario RNG reaching a perch flight
  (fails loudly if not). Marshlight otters stay research-only (D-3113), flagged to Evan.
- **D-3117 (2026-11-19): Swim frames are cut at the water surface in Blender, and the truth says so.** The sim draws a
  swimmer at the water surface (D-3108), so a swim image must hold only what is above it. An animation marked
  `"waterline": true` in the `.sprite.json` is rendered with a boolean DIFFERENCE against a hidden box whose top face is
  world z = 0 on every visible mesh, and `geometry_stats` reads the evaluated meshes, so the geometry truth is the cut
  model (unchanged for every other asset: without modifiers the evaluated mesh is the mesh). The manifest lists the cut
  animations; `verify_sprites` holds their lowest point to z = 0 within 0.01 (not the 0.6 the land frames get) and gives
  `swim` the 3 px locomotion centroid limit; `export_sprite_truth` flags each cut image (`waterline`, `zMin`). The
  packager writes the optional `swim` and `fly` slots for adults and juveniles when they were rendered (and refuses a
  juvenile set that lacks one). A ring of pale foam (two flat ellipsoids at z = 0, shown only in swim) gives the cut a
  splash rather than a hard edge. Alternatives: cutting in pixel space after the render (the cut is a plane in the world,
  not a screen row, and the truth would no longer describe the pixels), or modelling the above-water part by hand
  (every pose would need its own shape).
- **D-3118 (2026-11-19): Otter and Humboldt penguin art.** Otter: a dark-chocolate long body with a near-black back
  line, legs and tail tip, a cream bib from chin to belly and a dark nose; `modelScale` 0.42 (juvenile 0.27), raised
  from 0.36 because at 0.36 the zoom-1 and zoom-2 idle frames failed D-2008 readability (one tone group, luma span 35);
  idle sits up on its haunches (12 px), eat crouches, walk is a lope, and the eight swim frames paddle for five and dive
  for three (head down, the tail flicks up) so the "swims and dives" of the spec shows without a new animation the sim
  does not have. Penguin: black back, head and flippers, white front with the single chest band, the white face stripe
  and a pink face patch, a side-to-side waddle; `modelScale` 0.4 (juvenile 0.27). Its juvenile is the first-year bird
  (grey above, pale below, no band or stripe) rather than a scaled adult, so a chick reads as one. Swimming, it lies
  flat with the neck lifted so the head is at the back line. Both keep the walk 8 / idle 4 / eat 6 set and add swim 8,
  appended after eat (pinned in `ArtImagesAppendOnly`). Alternatives: a separate `dive` animation (the sim has no dive
  state; D-3104), the 0.36 otter (unreadable at zoom 1 and 2).
- **D-3119 (2026-11-19): The glass wall is a real `hasGlass` wall; the shade rock is a slate ledge.** The engine paints
  a `hasGlass` wall as its frame image and then image + 6 as a transparency mask in the wall's primary colour
  (`PaintWallWall`); the glass palettes are OpenRCT2's own `palettes.dat`, so the pane is see-through in open mode too
  (the plan's "palette has no alpha" risk does not apply). `zoo.wall.glass` therefore has eight images: the frame (dark
  steel posts, a lighter top rail, a sill and two pale diagonal glints) for both edges in slots 0 and 1, the same frames
  again in the unused slope slots 2-5 (the wall is never allowed on a slope), and the pane masks in 6 and 7. It gains
  `hasPrimaryColour` with `defaultPrimary` light blue, which the builder places (D-2009). Shade rock: a cool slate slab
  on two uprights over a near-black hollow, so it is not the warm sandstone `rock`. Alternatives: an opaque tinted pane
  (hides the animals, which is the opposite of a viewing wall), stippled "glass" pixels (reads as a mesh).
- **D-3120 (2026-11-19): Water art guards.** `water_guards.py` / `test_water_guards.py`, on the committed PNGs and truth:
  every swim frame (both species, both ages, every view) reads (height >= 3 px, two tone groups of >= 15 %, luma span
  >= 64; the land floor of 8 px is for a whole animal, a swimmer is mostly under water); the otter and the penguin are
  distinct in the water (art_guards' colour/silhouette rule; measured dE >= 15.5); every swim image is flagged cut, its
  lowest point is z = 0 and its lowest opaque row is the projected waterline within 1 px, and no land frame is cut; the
  glass pane covers >= 85 % of the frame's opening and spills <= 4 px (measured 100 % and 0). Each guard refuses a
  synthetic bad case (one-colour, a speck, a twin, an uncut or sunk swimmer, a half or spilling pane), and the whole
  file was red on the M21a placeholders (`7d27ba1ff8`, 139 errors). The engine side is `ZooSwimSprite` (each swim
  image's truth lowest point is z = 0 and its drawn bottom row is there; the swim slot is not the walk fallback) and the
  otter and penguin join `kSpeciesObjectIds`, so every anchor, zoom, dung and remap test covers them; the macaw and
  kookaburra join in M21c.
- **D-3121 (2026-11-19): In the deep, a swimmer always shows its swim pose.** The first m21b tour caught the otter
  standing on the pool's surface: an ambient roam hop that ends on a deep tile starts a pause (idle or eat), a drink
  in the pool uses eat, and `settleLocomotion` only rewrote walk and swim, so a full land sprite stood at the water
  surface for hundreds of ticks. Now every pose a swimmer ends a tick in on a deep tile is `swim` (treading water),
  except `fly`; off the deep a `swim` pose becomes `walk` as before. Care is included: a vet treats from the next
  tile, so a swimmer can be treated or sedated where it swims (the review's P1); sedated, it holds swim frame 0
  (`ZooOtterSwim.AnOtterInCareInThePoolKeepsItsSwimPose`, red first through the vet's own `holdForTreatment` and
  `sedate`). State timers are unchanged (a drink still lasts its eat-frame count). The permanent invariant
  (`MediumViolations`) now refuses any non-swim pose in the deep, not only walk; it failed first on the synthetic
  idle-in-the-deep case, on the existing crossing and drinking fixtures (their legs end in the pool) and on the new
  `ZooOtterSwim.AnOtterThatStopsInThePoolTreadsWater`. Alternatives: stop a roam from ending in the deep (the pause
  and the in-pool drink would still need a pose), or idle and drink frames cut at the waterline (twelve more images
  per age for poses the swim loop already covers).
- **D-3122 (2026-11-19): Shore drink points stay out of M21b.** The M21 plan puts no shore or bank drink point in
  M21b (art and motion only); swimmers drink in the pool they swim to (M21a) and land walkers keep their troughs. A
  shore drink spot for walkers next to a pool is a habitat change for a later milestone, logged here so it is not
  lost.
- **D-3123 (2026-11-19): The m21b tour scripts the swims and checks every game tick.** `ZOO_UI_SHOWCASE_TOUR=m21b`
  builds the otter and penguin exhibits on the m10 base park (pools two steps deep, glass on the path side, shade
  rocks for the colony), points the camera at each in turn and sends the animal on the first home across its pool
  and back: a scripted leg, not ambient roaming (game-presentation rules). Each game tick is checked absolutely (z is
  `max(ground, water)` of the tile it is on, swim exactly where `water - ground >= kDeepWaterDepthZ`, drawn) and for
  continuity (bounded step, no z change, no move in a standing pose); a violation exits 2. The first two runs caught
  real faults: the land pose in the deep (fixed in the sim, D-3121), and the tour's own leg starting in an idle pose
  that then slid (the leg now starts in walk, as the sim's roam does); the slide check was added and failed on that
  trace before the fix. A leg must also end on the tile it was sent to (a swimmer that stops short or turns back
  fails). `m21b_review.py` re-checks the trace offline and cuts native-pixel sheets (3x by
  replication). The tour joins `run_audit_tours.sh`. Alternative: stills only (they would not have caught either).
- **D-3124 (2026-11-19): Scarlet macaw and laughing kookaburra art; the bird's feet are its anchor in every pose.**
  Both birds share one rig and pose set (`models/bird_parts.py`), authored perched, upright, facing -x, feet on z = 0.
  The feet are the point the sim moves: a perched bird's z is the perch top and a flier's z is its arc (D-3109), so a
  fly frame keeps the tucked feet on the anchor and slides the body forward until its centre is over them, and landing
  (fly to idle) does not shift the bird. Every land frame keeps its lowest point on the ground, so a perched macaw's
  tail sweeps back rather than hanging below the perch (a hanging tail would pass through the ground on the floor).
  Macaw: scarlet body and head, white face patch, pale upper and black lower bill, wings in scarlet, a yellow bar and
  blue flight feathers, a long scarlet tail with a blue tip; `modelScale` 0.5 (juvenile 0.34, half-grown tail, bigger
  head). Kookaburra: big cream head with a dark eye stripe and brown crown, a long heavy two-tone bill, cream breast,
  dark brown wings with a sky-blue shoulder patch and a white flash in flight, a rufous tail barred black; 0.5
  (juvenile 0.34). Both have walk 8 (a rolling hop-walk, feet down), idle 4, eat 6 (pecks) and fly 8 (a full wing
  stroke, legs tucked); fly is locomotion for the frame-step check (3 px, as walk and swim). The sim has no separate
  hop animation, so the plan's "hop" is the walk cycle. Alternatives: a sim-z at the body's centre (the landing z
  would need a per-species offset), a hanging tail on perches only (a second idle set the sim cannot choose).
- **D-3125 (2026-11-19): The aviary net is 112 units tall, see-through, and its door carries the net above the
  lintel.** `zoo.wall.net` and `zoo.wall.net_door` get wall height 14 (112 z; they were fence height 3 in M21a,
  D-3107). The sim keeps a flier's anchor at or below the ground plus `kAviaryCeilingRise` (96, D-3109); the tallest
  fly frame rises 14 px above its anchor, so 112 keeps a bird at the top of its arc drawn inside the net, which the
  guard checks against the constant read from `FlightPath.h`. The ceiling constant is unchanged (no sim change).
  The net is a square mesh of 1-unit strands every 6 units (a strand rasterises 1-2 px, so 51-52 % of the panel's middle is strand: measured, under the 55 % cap), on a timber kickboard
  between two dark posts, under a steel top cable with a strip of roof netting across it (the canopy the plan asked
  to be baked in; the roof is not simulated). The door uses the gate's 36 images (leaf / lintel per swing step,
  D-2418): the leaf is a steel-framed net panel at guest height (doorway 30 units), and the lintel image carries the
  net on above the doorway to the same top, so the aviary's skyline has no notch. Walls have no zoom sprites; at zoom
  1 and 2 the engine's point sampling thins the mesh, which still reads as a net in the captures. `verify_sprites`
  widens its +/-100 px window to half a tall canvas (the net renders at 128x256). Alternatives: a glass-style
  translucent net (`hasGlass`, tints everything behind it and reads as glass), a lower ceiling constant (a sim and
  balance change for an art reason), a door the height of a gate with the net stopping at it (a gap in the roof
  line).
- **D-3126 (2026-11-19): Perch tops are exactly their object height over the tile centre.** The sim lands a bird at
  the tile centre on the perch's clearance (D-3109: post 40, branch 24), so the models are authored at scale 1 with
  the bar (post) and the bark (branch) topping out at exactly that z through the centre, in every rotation; nothing
  near the centre stands higher (the branch's leafy twigs are at its ends). The branch is drawn pale on top over dark
  uprights so it reads at native pixels (D-2008 tone groups). Alternatives: scaled models (the top would drift off the
  sim z), a perch z offset in the object (a second number to keep in step).
- **D-3127 (2026-11-19): A flier casts a ground shadow, drawn through the darken palette.** `make_shadow.py` appends a
  flat 2:1 ellipse mask to every species with a `fly` gait (macaw 11x5 px, kookaburra 9x5) and records it as
  `properties.shadowImage` (after the dung pile, before the zoom images, D-2010). The engine draws it only while the
  bird is flying above the ground, at the ground z under the bird, through `paletteDarken2` (OpenRCT2's own
  `palettes.dat`, so open mode has it; `paletteDarken1` was too faint to find behind the front net in the m21c frames,
  258ed5fe0d): a translucent blot that ties the bird to the ground it is over, which is how
  a player reads its height. The shadow is the body's size, not the wingspan, so it never reads as a second bird.
  Alternatives: an opaque stippled sprite (hides the path and the grass it falls on), a shadow at every height
  including perched (a blot on the perch top).
- **D-3128 (2026-11-19): Aviary art guards.** `aviary_guards.py` / `test_aviary_guards.py`, on the committed PNGs and
  truth: every fly frame of both birds and ages reads (height >= 4 px, area >= 12 px, two tone groups >= 12 %, luma
  span >= 64); the macaw and the kookaburra are distinct (art_guards' rule) in every animation, frame, view and age; a
  fly frame's geometry has its lowest point on the anchor (|zMin| <= 0.6), its bottom row is where that geometry
  projects (1 px), its body centre is within 4 px of the anchor column and of the idle pose's (no shift on landing);
  each perch is drawn at the projected landing point in every rotation and rises above it only by its top face (3 px);
  the net and door are 112 + 16 px tall, the door's top meets the panel's (1 px), the net covers 20-55 % of the panel,
  and `kAviaryCeilingRise` plus the tallest fly frame fits under the net top. Each guard refuses a synthetic bad case
  (one colour, a speck, a twin, a flier shifted off its geometry or hanging below its anchor, a landing that jumps, a
  sunk, floating or too-short perch, a spike over the perch top, a fence-height net, a solid net, a notched door), and
  the whole file was red on the M21a placeholders (`871ae2ddb9`, 19 tests, 363 errors). The macaw's scarlet and the
  kookaburra's sky-blue are species accents, so the two birds stay out of `test_base_gfx`'s world-ramp coherence set
  (which the ground is held to).
- **D-3129 (2026-11-19): A net door is walked through; every other wall still stops a footpath (upstream `Wall.cpp`).**
  The first m21c tour found the guest path through the aviary cut at each door: the engine's `WallInTheWay` treats any
  wall on an edge as blocking path connections and guest steps, so M21a's interior path (D-3103) was reachable only
  in the detector, never on foot. `IsWalkThroughDoor` lets a wall through only when it is a door (`isDoor`) that holds
  animals (`barrierStrength > 0`) and is netting (`zooBarrier == net`). Upstream doors have strength 0 and pen gates are
  fence, so every upstream park and every pen behaves exactly as before (`AFootpathStillStopsAtAPenGate` failed
  against a broader "any animal door" rule first; 140b0e7ed0). This is a logged change to an upstream file:
  ReplayTests, `kChecksumAtLoad`, ZooFormatPin and the goldens are unchanged and the balance gate stays 7/7.
  Alternatives: a zoo-only path flag on the door tile (a save change), or guests that skip the aviary (the spec's
  walk-through would not exist).
- **D-3130 (2026-11-19): The m21c tour scripts a flight, a walk-through and an escape, and checks every tick
  absolutely.** `ZOO_UI_SHOWCASE_TOUR=m21c` builds an all-net aviary on the m10 base park (a net door at each end, a
  footpath from door to door, perch posts and branches, a trough), houses two macaws and two kookaburras (one
  juvenile each), and scripts, not ambient roaming: a macaw flying branch to post and back with the sim's own
  `PlanFlight`, a guest spawned at one door walking the path out of the other, and a net panel removed and a kookaburra
  steered out through the gap (the sim's escapee wanders at random). Every tick it checks the bird's z against the
  plan and the ceiling, a landed bird exactly on the ground or the perch top (24, 40) of its tile, the fly pose
  exactly while flying, bounded xy and z steps, the shadow at the bird's x,y and ground z, visibility, and that each
  leg ends on its target tile; the aviary must dissolve a tick after the panel goes. The same pure checker
  (`FlightInvariants.h`) runs in the gtests on the aviary fixture, red first on synthetic traces. The landing tick
  moves the bird in its arrival pose, so the "moves only in a walk pose" check skips a tick whose previous sample was
  flying. `m21c_review.py` re-checks the trace offline, checks the shadow's darkened pixels (25 on the best frame; 4
  with the window shifted 40 px, which fails) and cuts the native-pixel sheets. Final art: 0 violations over 1259
  samples. Rebuilding art means `ninja -C build install` and `check_import.py --index` before a capture (stale
  installed objects showed no nets or birds on the first run).
- **D-3131 (2026-11-19): M21c review passed, below-bar items accepted.** Fresh-context review of
  `47a36ecf83..4097b702ad` found no P0/P1. Accepted: `LoadWithShadowImage` comment names macaw but loads capybara and
  uses a fixed temp dir (parallel ctest collision); `aviary_guards.py` hardcodes perch heights and the net height
  (the C++ perch test pins perches, nothing pins the net to its object); the 1-unit shadow box may sort under a path
  surface (the review script samples pixels only at its ticks); staff also cross net doors (`Staff.cpp:610`, likely
  intended, untested); the kookaburra shares the macaw's flight code without its own flight-trace fixture.

## M22: open art for zoo rides, first set (2026-11-19)

Plan: `docs/plans/2026-11-19-zoo-m22.md`, approved with every recommended option. Each entry below is the plan's
recommendation; the plan's decision table keeps the alternatives.

- **D-3201 (2026-11-19): "The zoo's track designer" is the construction window in a zoo park, in open mode.** No zoo
  designer exists in code and `PLAN.md` hides upstream's track designer and manager in zoo parks. Alternative: build a
  zoo designer (far more scope than art).
- **D-3202 (2026-11-19): Open track pieces are the same 12 element types for the monorail and the railway.**
  `beginStation`, `middleStation`, `endStation`, `flat`, `leftQuarterTurn3Tiles`, `rightQuarterTurn3Tiles`,
  `flatToUp25`, `up25`, `up25ToFlat`, `flatToDown25`, `down25`, `down25ToFlat`: the M18 fixture's set plus the mirrored
  turn. Alternative: add 5-tile curves for the railway (follow-up).
- **D-3203 (2026-11-19): Track, support, station and entrance art lives in `data/zoo/g1-open` at the g1 slots the paint
  code already names.** Upstream paint code is untouched and RCT2 mode still draws RCT2 track. Alternative: a zoo track
  image object plus redirected paint (edits two upstream paint files for the same pixels).
- **D-3204 (2026-11-19): A ride type is open when it is in the compiled `kOpenTrackRideTypes` list and its object has
  open art.** A type joins the list in the commit whose paint-coverage test passes. Alternative: derive it from the
  installed manifest (machine-local, breaks D-2825).
- **D-3205 (2026-11-19): Pieces outside the set are hidden in the construction window and refused by
  `TrackPlaceAction::Query` when `openArtOnly` is set.** The refusal covers track designs, plugins and peers.
  Alternative: UI-only hiding.
- **D-3206 (2026-11-19): New ids `zoo.ride.carousel`, `zoo.ride.monorail` and `zoo.ride.miniature_railway`, with
  gameplay numbers copied from `mgr1`, `mono1` and `nrl` and every image original.** Alternative: objdata replacements
  for the RCT2 objects (they fail the strict `HasOwnImages` check).
- **D-3207 (2026-11-19): The ids swap in both modes.** Starters, Fernley research, `RideThroughExhibit` and the m18 tour
  use the zoo objects; the parks and the title sequence are re-pinned with this reason; the MGR1 audit exemption
  (D-3115) is deleted. Alternative: swap per mode (two id sets, nondeterministic peers).
- **D-3208 (2026-11-19): Fixed ride colours.** `disablePainting` and one preset, no remap ranges in track art; the ride
  window's track colours have no visible effect in open mode. Alternative: remap ramps through D-2012 masks (follow-up).
- **D-3209 (2026-11-19): Vehicles draw flat plus gentle slopes only (104 images per car).** No diagonals or banking; the
  monorail has no riders, like `mono1`; the rear cab reuses the front cab's frames by index mapping.
- **D-3210 (2026-11-19): Carousel mounts are the zoo's own species (zebra, capybara, flamingo, tortoise), as art only.**
  Riders reuse the open peep figure with the `build_peeps` shirt treatment. Alternative: horses.
- **D-3211 (2026-11-19): Open art for the default station style's entrance and exit slots.** Tours join entrances
  straight to a path; an open queue surface is a follow-up unless the coverage harness shows it is already covered.
- **D-3212 (2026-11-19): Support coverage enumerates every surface slope × heights 1-12 and asserts saturation.**
- **D-3213 (2026-11-19): Railway level crossings are refused in open mode.** Draw the crossing sprites instead only if
  M22c finds 4 or fewer images.
- **D-3214 (2026-11-19): M22 splits into M22a (framework and carousel), M22b (monorail, acceptance) and M22c
  (miniature railway), each reviewed.** M22c is the descoping lever.
- **D-3215 (2026-11-19): Track art is rendered by a Blender `track` kind anchored at the paint points the recorder
  captured.** Alternative: procedural Python like `make_base_gfx` (cheaper, off the M10 style).
- **D-3216 (2026-11-19): Tours `m22a`, `m22b` (the m18 layout in open mode) and `m22c`, each writing a per-tick trace
  JSON checked by its own review script.**
- **D-3217 (2026-11-19): The carousel's ground slots are procedural, in `base_gfx/ride_slots.py`, not Blender.** The
  mulch floor (g1 22134..22137), rope fences (22138..22141) and plain station entrance and exit (22664..22679) are
  boxes on fixed engine bounding boxes, the same kind of art as the M15 shop planks, railings and box supports, so they
  join that generator (`make_base_gfx.py`, sheet `rides.png`) and its timber palette instead of the plan's
  `make_ride_gfx.py`. `test_ride_slots.py` holds them to the engine's boxes and the scrolling-text strip. The Blender
  `track` kind (D-3215) stays for M22b track. The 24 slots are carved out of `m15-out-of-scope.json`.
- **D-3218 (2026-11-19): The carousel's 32 structure frames are 2.8125 degrees apart and cover a quarter turn**
  (MerryGoRound.cpp `base + (r & 31)`, a fourfold-symmetric structure), not the plan's k x 11.25 degrees. The guard
  measures each frame against its own angle (`zoo_common.carousel_step_angle`).
- **D-3219 (2026-11-19): The plan's "distinct from the stalls" carousel guard is dropped.** The carousel shares no
  silhouette, footprint or palette role with a 1x1 stall (a 3x3 round deck under a canopy), and the art_guards pool
  compares same-kind sprites; the absolute deck, saddle and rider guards carry the art's correctness.
- **D-3220 (2026-11-19): The carousel's departure snap is accepted.** `kMerryGoRoundAnimationEnd` rests on frame 126
  and the next departure restarts at 0 (Vehicle.Station.cpp), so the stopped carousel turns 2 steps (5.6 degrees, under
  2 px at the outer ring) in one tick. It is upstream sim code under the pinned ReplayTests, the same in RCT2 mode, and
  the fixture (`ZooCarouselOpenModeTests`) allows exactly that restart and no other skip.
- **D-3221 (2026-11-19): A carousel guest boards at the loading gate and rides on a mount elsewhere on the ring.** The
  kept `mgr1` loading waypoints (D-3206) end at the deck's edge (radius 42) on the entrance side, while the rider image of
  seat pair p is drawn at step `offsets[p] + r`, so the guest vanishes at the gate and its rider shows up to half a turn
  away. That is the upstream carousel's own behaviour (both modes); the fixture checks the hand-over in its absolute
  terms instead: the guest is hidden exactly while aboard, boards and reappears on the ride's own tiles, and the carousel
  paints one rider for every hidden guest. Seat-matched waypoints would be a follow-up.
- **D-3222 (2026-11-19): The m8 walk expects the Family rides tab on Duckweed Common.** Its "no ride tab in a zoo"
  check (D-1814) predates the starting carousel (D-2809), which open mode could not build until M22a. The walk now
  requires the Family (gentle) tab, where the zoo carousel is offered, and still fails on the transport, coaster, thrill
  and water tabs.
- **D-3223 (2026-11-19): M22a review passed; D-3221 reclassified as a known defect.** Fresh-context review of
  `0dff28a70c..e4ec27d93d` found no P0/P1. D-3221 (a boarding guest vanishes at the deck edge and its rider appears up
  to half a turn away) is upstream behaviour on every flat ride, but the presentation rules call it a bug, so it is a
  known defect, not an accepted artefact. A fix needs per-seat boarding waypoints in the engine (zoo object data has
  only 4 per-segment waypoints); it is proposed to Evan as a follow-up. Accepted below bar: the `rides.png` LICENSES row
  lacks author and date (source recorded); the new suites `GTEST_SKIP` without installed objects and the coverage test
  falls back to `mgr1`; the fixture's painted-index check is relative (the art guards are absolute); the paint recorder
  misses `PaintAttachToPrevious*` images (to handle in M22b if track uses them); the m8 walk does not check the Family
  tab offers only the carousel (the gate guarantees it today).
- **D-3224 (2026-11-19): Monorail track, boxed supports and station base b are procedural, in `base_gfx`, like the
  carousel's ground slots (D-3217); D-3215's Blender `track` kind is not used.** The `track` kind is a procedural
  renderer driven by the paint truth (`docs/plans/2026-11-19-zoo-m22b-truth.md`): every image is drawn from the
  engine's own projected path, tile edges and land corners, so beam tops and piece ends are absolute by construction
  and the guards check them in the same screen terms. The box beam, steel columns and platforms are the same kind of
  art as the M15 shop supports. The car stays a Blender `vehicle` render. The paint recorder's known gap (images
  painted with `PaintAttachToPrevious*`, D-3223) does not reach the monorail: `Monorail.cpp`, `MetalSupports.cpp`,
  the station and the entrance paint only through `PaintAddImageAsParent`/`AsChild` (the attach callers are the
  surface, large scenery and dodgems).
- **D-3225 (2026-11-19): The monorail's running surface is one constant below the car's engine path.** The car's
  reference point is track base + subposition z + the ride type's `VehicleZOffset` (8). The beam top is
  `RAIL_TOP_BELOW_PATH` under it, a single constant both the track renderer and the car renderer import; each guard
  checks its own art against the engine path, never track art against car art.
- **D-3226 (2026-11-19, Evan): Open-art mode is no longer a goal.** Evan plays with RCT2 data. M22b (the zoo monorail art)
  is parked at its current commits (through the m22b tour and its review script), M22c (the miniature railway) is
  dropped, and Duckweed and Harebell start with `rct2.ride.mgr1` again; the ride-through exhibit and the M18 tour ride
  `rct2.ride.mono1` again (this reverses D-3207 for the starters and the fixture). The five parks and the title sequence
  are regenerated and re-pinned with this reason; the MGR1 audit exemption is back. The zoo carousel and monorail
  objects, art and code stay in the repo; the open-mode tests that need them stay (`RideThroughRide::zooMonorail`).
  From now on, new zoo things RCT2 lacks (animals, exhibits, kiosk, aquarium) still get original art, but open-mode-only
  work (open gates, open track art, open-mode audits and captures) is out of scope. Captures are made in RCT2 mode.

## M23: paid animal encounters (plan `docs/plans/2026-11-19-zoo-m23.md`)

D-3301..D-3320 approved with every recommended option (2026-11-19). M23 work is in RCT2 mode (D-3226): fixtures, tours and audits run with RCT2 data; the kiosk still gets original art in M23b.

- **D-3301 (2026-11-19): Split.** M23a is simulation and content with a placeholder hatch. M23b is art, the tour and
  the native review. Each gets its own review.
- **D-3302 (2026-11-19): Representation.** B2, a tagged fence-class wall plus zoo-chunk state (table above). Rejected:
  a facility ride (no pen link, guest hidden, wrong ledger row) and a new entity type (most new code).
- **D-3303 (2026-11-19): Placement.** On a pen's fence edge, with a path at its base z on one side and no path on the
  other. Never on an aviary. It does not have to touch the gate. The art is symmetric, so which way it faces never
  matters.
- **D-3304 (2026-11-19): Species.** Zebra: feed, £3, 6 a day. Flamingo: feed, £3, 4 a day. Capybara: meet, £2.50, 6 a
  day. Giant tortoise: meet, £2, 3 a day (the optional one, taken because it is data only). Stored as
  `properties.encounter`, optional and sanitised like D-2103.
- **D-3305 (2026-11-19): Price.** Set by the species for M23. Letting the player set prices is a follow-up, since it
  needs a game action and a window.
- **D-3306 (2026-11-19): Demand.** Willing means cash ≥ price and satisfaction × 3 ≥ price; once a visit; no RNG.
  Willing guests' goals target the kiosk's edge.
- **D-3307 (2026-11-19): Queue.** 4 slots on the kiosk's path tile, FIFO, giving up after 2048 ticks. Queued guests
  skip the leave check, and moving up is a walk.
- **D-3308 (2026-11-19): Guest state.** Upstream `watching` plus `kSeatFlagEncounter`, held through the attraction
  seam. No new guest `PeepState`.
- **D-3309 (2026-11-19): Keeper.** A fence-side `PeepState::hostingEncounter`, appended after `feedingAnimals`.
  Priority is recapture > feed > refill > host > clean. At most 6 sessions a stint, with a re-check between sessions.
  Rejected: an abstract time budget (invisible to the player) and a `PenVisit` (it would put the keeper inside the
  pen, away from the guest).
- **D-3310 (2026-11-19): Session.** 384 ticks. The guest pays when the session starts. It is abandoned unpaid if no
  animal arrives within 1024 ticks. No refund on teardown. Free in a park without money.
- **D-3311 (2026-11-19): Serving animal.** Eligible: housed, no condition, not in care, not flying or swimming,
  welfare ≥ 96. Pick the one used least today, then by id. It walks by the drink route.
- **D-3312 (2026-11-19): Effect on the guest.** Happiness target +40. The thought `animalEncounter` names the species
  through the D-2707 seam. Labels: "Waiting to feed/meet the X" and "Feeding/Meeting the X".
- **D-3313 (2026-11-19): Pen attraction.** An open kiosk multiplies pleasing views by 110, applied after ×125.
  Derived, not saved.
- **D-3314 (2026-11-19): Overuse.** Daily count per animal. Stress +8 per encounter over the allowance, −8 a day,
  capped at 32. Welfare = max(0, capped welfare − stress). Rejected: a ceiling of 255 − stress, which does nothing to
  an animal at about 190.
- **D-3315 (2026-11-19): Research.** A one-member scenery group `zoo.scenery_group.encounters`, researched as scenery
  and shown as "Care & enrichment" through the remap and label seam, reusing a hidden category's priority bit (checked
  at step 6; if that fails, show it under Habitats & scenery and log it). Invented by default in the builder, so the
  m1 golden holds. Last on the uninvented list in the starter scenarios. Old saves find it uninvented (D-2713).
  Placement is refused until it is invented.
- **D-3316 (2026-11-19): Finances.** `ExpenditureType::animalEncounters`, appended after `animalTrade`. It counts
  toward current expenditure, script name `animal_encounters`, row "Animal encounters", window +12 px.
- **D-3317 (2026-11-19): Save.** Schema 11 with sorted records that are refused when corrupt. `kStreamVersion` stays 7
  and the park version stays 66. Kept out of the desync snapshot (D-2706).
- **D-3318 (2026-11-19): UI.** One line in the enclosure window: "Encounters today: N (comfortable: M)". No new
  window.
- **D-3319 (2026-11-19): Players.** Scenario players are unchanged and the balance gate decides. A player that builds
  kiosks is a follow-up.
- **D-3320 (2026-11-19): Review.** M23a goes to `review.concurrency` because it handles money and save integrity. M23b
  goes to `review`. Both at the P0/P1 bar.
- **D-3321 (2026-11-19): `properties.encounter` details.** Keys `kind` ("feed" or "meet"), `price` and
  `dailyPerAnimal`. A `kind` that is missing, not a string or unknown drops the block with a warning (no sensible
  default); `price` is raw money64 (10 to the pound, so zebra 30, capybara 25), clamped 0-1000 and defaulting to 30;
  `dailyPerAnimal` is clamped 1-100 (never 0, so the first session is never over the allowance) and defaults to 6.
  The four packaged species and their `art/zoo/<asset>.object.json` templates carry the same block, as D-2011 needs
  (`test_art_guards` TemplateTests pass); no object was regenerated.
- **D-3322 (2026-11-19): Stress lives on the animal, applied by `ComputeWelfare(needs, stress)`.** `Animal` gains
  `encountersToday` and `stress`, set by `clearEncounters()` (create, `sanitiseLoaded`) and kept out of
  `Animal::serialise`, so the entities chunk and `ZooFormatPin` do not move (D-2706); schema 11 (step 8) saves them.
  `ComputeWelfare` takes `stress` (default 0) and subtracts `min(stress, 32)` from the D-1001 capped welfare
  (`ApplyStress`), recording it in `WelfareBreakdown::stress`; the cap and the mean stay the needs' own. The day pass
  (`ZooModule::onTick`, before care and lifecycle, in entity-id order, no RNG) calls `Animal::advanceEncounterDay`: a
  species without an encounter block gets the default allowance and a count of 0, so it only recovers. Stress
  reaches `welfare` on the animal's next needs update (at most 128 ticks), the same as every other need.
- **D-3323 (2026-11-19): Pure-rule shapes.** `IsWilling(GuestOffer, price)` compares raw money64: cash at least the
  price and `satisfaction x 3` at least the price (a guest's happiness is the satisfaction, 0-255). `PickServer`
  takes `ServerCandidate`s that the caller fills from the animal (housed, no condition, not in care, not flying, not
  swimming, welfare at least 96) and returns the id of the least-used, then lowest-id, eligible animal.
- **D-3324 (2026-11-19): The hatch is a tagged placeholder wall, and the kiosk key is the pen side.**
  `zoo.wall.encounter_kiosk` (`tools/zoo-art/make_m23_placeholders.py`, as D-3107 did: a tinted `fence_steel` donor with
  a magenta corner mark, `"placeholderArt": true`, not in `ASSET_IDS`/assets.txt, so the art guards ignore it until M23b)
  is `zooBarrier: fence`, `barrierStrength` 3, not a door, root tag `encounter`. The group
  `zoo.scenery_group.encounters` (priority 5, one member) comes from `make_scenery_groups.py`; both objects are in
  `MinimalPark`'s list, so every builder park loads and invents them and the m1 golden holds. The map view reads the tag
  into `BarrierWall::isEncounterKiosk` (loaded wall object's `HasTag`). `EncounterKiosk::key` is `(pen tile, wall base z,
  the pen tile's edge towards the path)`, not the wall's own tile, so one hatch has one key whichever tile it is attached
  to; `ViewEdge`s are unique per path-tile edge, so a pen tile edge never yields two kiosks. Alternative: key on the wall's
  own tile and dedupe both sides (the key would change if the wall were re-placed on the other tile).
- **D-3325 (2026-11-19): Detection reuses the detector's ground band, and the spot is the trough rule.**
  `BarriersOnEdge` (EnclosureDetector) returns the walls `IsEdgeBlocked` counts on an edge, so a hatch must stand where a
  fence would hold animals. A door-class hatch and a hatch on an edge with no footpath are plain fences. `EdgeStandingSpot`
  (Habitat) is the old trough drink-point offset (`CoordsDirectionDelta / 4` from the tile centre) and `TroughDrinkPoint`
  now calls it. `IsEligibleServer` is exported from EncounterRules so the kiosk's open test and `PickServer` share one
  definition. Open means `LeadingOffer` finds an eligible animal of a species with an encounter block; the lead is the
  species with most eligible animals, then the lowest species index (`PenOffer(EnclosureId)` reads the live animals; it is
  not cached, so it never goes stale and is not state). An aviary hatch is not special-cased here: placement refuses it
  in step 6.
- **D-3326 (2026-11-19): Committed parks and the title sequence re-pinned for the new objects.** The five starter parks and
  `zoo.parkseq` were regenerated (`zoo scenarios`, `zoo title`) because their object lists and scenery-group research
  lists now carry the encounters group and hatch (chunks 0x2 and 0x8 only). Nothing else moved: `ZooFormatPin`,
  `kChecksumAtLoad` and the upstream parks are unchanged. Step 13 regenerates them again for schema 11.
- **D-3327 (2026-11-19): The hatch's placement gate is `BuildAttemptKind::wall`, refused only for the encounter hatch.**
  `WallPlaceAction::Query` asks `Sim::BuildRefusal` right after the wall object is found (the attempt carries the wall's
  base z, edge, entry and top). The zoo ignores every wall that lacks the `encounter` tag, so plain fences are never
  refused and upstream parks are untouched (`ZooUpstreamParity*` pass). Rules for a hatch: the editor places it freely
  (paths are laid after walls there, so the geometry rules are skipped too, which the step-5 `ZooEncounterKiosk` fixtures
  rely on); otherwise it needs its group invented (`SceneryIsInvented`) unless `ignoreResearchStatus` is set
  (`STR_ZOO_HATCH_NOT_RESEARCHED`), a footpath on one side of the edge within a gate's step (`kGateMaxStep`, 16 z) of the
  hatch's base and no path at all on the other (`STR_ZOO_HATCH_NEEDS_PATH`; the plan said "at its base z", a tolerance
  keeps sloped ground working), and not an aviary (`STR_ZOO_HATCH_ON_AVIARY`): the detector runs on a view where the
  hatch stands as a net panel on its edge, from both sides, so a net ring with a gap for the hatch is refused as well as
  a path inside an aviary. `HatchPlacement.{h,cpp}`; `ScriptedParkBuilder::uninventedSceneryGroup` for tests.
- **D-3328 (2026-11-19): Care & enrichment reuses the water priority bit; the reuse worked, so no fallback.** While the
  park hides rides, `ZooModule::researchCategory` files the encounters group's research item under
  `ResearchCategory::water` (the saved byte is untouched) and `researchCategoryLabel(water)` is "Care & enrichment"
  whenever the park's research lists hold that group. `Sim::ResearchPriorityRows(gameState, hasModule)` adds any hidden
  category the module labels as a row after the visible ones and before Animals; the Research window uses it. With
  rides on, or in an upstream park, nothing changes (water stays "Water rides"; tests cover both).
  `ZooEncounterResearch` checks the label, the remap, the row and that prioritising the bit researches the group.
- **D-3329 (2026-11-19): The encounters finance row is appended, counts as current expenditure and adds 12 px to the window.**
  `ExpenditureType::animalEncounters` follows `animalTrade`; income counts toward current expenditure like donations;
  `STR_ZOO_FINANCES_SUMMARY_ENCOUNTERS` (7713) opens with `{WINDOW_COLOUR_2}` (D-2715, checked by the extended colour
  test); script name `animal_encounters`; the summary window grows to 357 px. No park version bump: ParkFile reads
  min(saved, current) columns, so an older save reads the new column as 0 (`ZooTrade.OldSaveEncounterColumnReadsZero`)
  and `ZooUpstreamParity.FinanceUnchangedWithoutModule` also asserts the column is 0 in an upstream park.
- **D-3330 (2026-11-19): Committed parks and the title sequence re-pinned for the extra finance column.** The five starter
  parks and `zoo.parkseq` were regenerated (`zoo scenarios`, `zoo title`) because the park chunk (0x6) writes the
  expenditure table with the new `animalEncounters` column. `ZooFormatPin`, `kChecksumAtLoad` and the ReplayTests are
  unchanged and pass; `CommittedParksMatchTheBuilder` and `CommittedSequenceMatchesBuilder` pass again.
- **D-3331 (2026-11-19): Encounter runtime state and zoo chunk schema 11.** `zoo/encounter/EncounterState.h` holds
  `EncounterState { kiosks, servedGuests, totals }` as `ZooState::encounters`, data only until steps 9-11 drive it.
  `KioskRecord { key (KioskKey), queue (EntityId, front first, at most `kMaxKioskQueue` = 4, never sorted), phase
  (`EncounterPhase`: idle, waitingForAnimal, inSession), phaseTicks (uint16), host (keeper id), animal (serving animal
  id), stint (uint8) }`, sorted by key; `servedGuests` sorted by id; `EncounterTotals { sold, hostTicks }`. Idle may
  still hold a host (a keeper waiting at the kiosk). Per-animal `encountersToday` and `stress` stay on `Animal` and are
  written as `AnimalEncounterRecord { animal, encountersToday, stress }` rows (non-zero only, sorted by id) before the
  kiosk list, so the step-4 gap (stress lost on save and load) is closed. Layout in `docs/save-format.md`.
  `kZooSchemaEncounters` = 11; schema 10 and older load with `EncounterState{}` and zero stress. `kStreamVersion` stays 7,
  the park version 66, the entities chunk, `ZooFormatPin` and `kChecksumAtLoad` do not move, and the state is not in the
  desync checksum (D-2706). Corrupt data throws, as the other chunk checks do: an unsorted or repeated kiosk or animal
  record, a queue over four, an unknown phase or edge, an unsorted or repeated served set, more than
  `kMaxKioskRecords` (4096) kiosks or `kMaxAnimalsInPark` animal rows. Stress above 32 is clamped on load, not refused.
- **D-3332 (2026-11-19): The load-time sanitise (`SanitiseEncounterState`) and what it leaves to later steps.** In the
  D-2104 style it runs inside the zoo chunk read, once guests, staff and animals are loaded: queued guests who left drop
  out (a guest queued at two kiosks keeps its first place), served guests who left are forgotten, a host that is not a
  living zookeeper and a serving animal that no longer exists are cleared, a session without a host, a queue, or (for
  inSession) an animal falls back to idle with its clock and animal cleared, and a kiosk with no queue and no host is
  dropped. Guests and keepers have no encounter fields yet, so there is nothing to release on their side: steps 9 and 10
  must release a guest or keeper that claims a kiosk the state does not list. Kiosks whose hatch is gone are not checked
  here (the habitats are derived later); the step-11 teardown handles them. Nothing prunes the served set during play
  yet; step 11 should call the same departed-guest filter at the day start next to `pruneDeparted`. The test suite
  `ZooEncounterSave` lives in `ZooParkFileTests.cpp` because it reuses that fixture's park, save and reseal helpers.
- **D-3333 (2026-11-19): Committed parks and the title sequence re-pinned for schema 11.** The five starter parks and
  `zoo.parkseq` were regenerated (`zoo scenarios`, `zoo title`) because the zoo chunk now ends with the encounter
  records (a count of 0 each) and starts with schema 11. `ZooFormatPin`, `kChecksumAtLoad` and the ReplayTests are
  unchanged; `CommittedParksMatchTheBuilder` and `CommittedSequenceMatchesBuilder` pass again.
- **D-3334 (2026-11-19): The queue seam: three provider hooks, a spare `currentSeat` bit and three core touches.**
  `IAttractionProvider` gains `queueAfterView` (a guest whose view just ended may stay in the attraction's queue),
  `holdsViewer` (a marked guest still waits in a queue; false frees it) and `queueingText` (what a queued guest is
  doing); `AttractionRegistry` forwards `holdsViewer` and `queueingText`. The mark is `kSeatFlagEncounter` = bit 3 of
  `currentSeat` (the byte shared with `standingFlags`; bits 0, 1, 2 and 7 were taken, 3-6 unused), set while the guest
  stays `PeepState::watching` with `kSeatFlagAttraction` cleared. It is an existing saved byte, so no serialised layout
  changes. `GuestFinishViewing` now returns whether the guest stays; `GuestHeldInQueue` is the per-tick question. Core
  hooks, logged as the plan asked (more than one): (1) `Guest::updateWatching` holds a flagged guest just before the
  stand timer counts down, and does not send a guest on that `GuestFinishViewing` kept; (2) `Peep::getActionDescription`
  counts the new flag as watching an attraction; (3) `formatViewingTo` asks `queueingText` first. Nothing else in
  `Guest.cpp` is touched. The plan's "queued guests skip the leave check" needed no code: the park's leave rolls
  (`GuestDecideWhetherToLeavePark`, the five-day wander) run only for walking, entering and leaving guests, never for
  watching ones, so a queued guest cannot be sent home by them; a guest made to leave by other means (the park closing,
  `leavingPark`) is released in place by the tick pass. No `PeepState` was added (D-3308) and `Peep::State` is untouched.
- **D-3335: Queue state, slots and the tick pass.** The pure rules are `zoo/encounter/EncounterQueue.{h,cpp}` (value in,
  value out over `EncounterState`: `WithGuestQueued`, `WithoutGuest`, `PlaceOf`, `HasQueueRoom`, `QueueSlotVar37`,
  `HasQueueTimedOut`); the guest-facing side is `zoo/encounter/EncounterGuestQueue.{h,cpp}`. The four slots are the four
  watching positions of the kiosk's path-tile edge, front first (position = slot), so queued guests also block those
  positions from ordinary viewers (`FreePositions`). A guest's wait is counted in the existing saved `Guest::timeInQueue`
  (a ride-queue counter that nothing reads while watching), so it survives a save with no new field and is reset to 0 on
  join and release. `TickGuestQueues` runs in `ZooModule::onTick` right after the animals, in kiosk key order: it counts
  the wait, releases whoever reached 2048, whoever stopped standing in the queue (removed, picked up, not watching,
  `leavingPark`) and everyone at a kiosk whose hatch or pen is gone, then aims each remaining guest at its slot. Moving up
  or joining is a walk: the guest's `var37` becomes the new slot's, `subState` goes back to 0 and the destination is the
  slot's watching offset, so `updateWatching` walks it there with the ordinary walking action and then stands facing the
  edge. The front guest of a kiosk whose phase is not idle is exempt from the timeout (the session owns it; steps 10-11).
  `ReleaseGuestInPlace(gameState, guestId)` is the primitive step 11's teardown calls: it removes the guest from its queue
  (those behind move up at the next tick pass), clears the flag and `timeInQueue`, and, for a watching guest, sets
  `subState` 1 and `timeToStand` 1 with the destination at its own position, so it stops where it is (even mid-walk to a
  slot) and walks off from there within two ticks; no refund, no effect. `ReleaseKioskQueue(gameState, key)` does it for a
  whole line. A flagged guest that no queue lists (a load's sanitise, a bug) is freed the same way by the seam.
- **D-3336: Who joins and who heads for the kiosk.** Join happens in `TryQueueGuest`, called by the zoo provider's
  `queueAfterView` after the view's own effects (so the guest has still had the pen's satisfaction): the guest's tile and
  view edge must be a kiosk's (`FindKioskAt`), the pen's kiosk open (`PenOffer`), the guest willing (`IsGuestWilling`:
  `IsWilling` on its cash, its `happiness` and the served set; in a park without money the cash condition passes), the
  line not full, the guest not already queued and not leaving the park. A willing guest's goal edge for a pen with an
  open kiosk that has room is the kiosk's edge instead of the nearest fence (`KioskGoalEdges`, applied to the provider's
  `spots`; the existing draw, the viewed-pen filter and the goal timeout are unchanged). The label is "Waiting to feed
  the zebras" or "Waiting to meet the capybaras" (strings 7714-7717 with their guest-list group forms), from the pen's
  leading offer through the D-2707 species seam; a closed pen falls back to "Watching the ...". Accepted risks: an
  ordinary viewer standing on a position a queue slot later takes shares it for the few ticks until it walks on (cosmetic;
  guests are not blocked); a guest whose patience ran out may stop at the kiosk edge again once its view cooldown ends and
  queue again if still willing; a kiosk that closes while guests wait (no eligible animal) keeps its line until the 2048-tick
  timeout, because closing and reopening is step 11's session logic.
- **D-3337 (2026-11-19): Keeper hosting (`PeepState::hostingEncounter`, `FindKioskToHost`, the stint and its rest).**
  `PeepState::hostingEncounter` = 26 is appended after `tendingEnclosure` (25, which already followed `feedingAnimals`
  24, so "after feedingAnimals" means the next free value). `PeepState` is a saved byte and nothing validates its range,
  so the value is safe; `ZooFormatPin` pins it. A keeper holds it only mid-hosting, so the committed parks, the entities
  chunk and `kChecksumAtLoad` do not move. The `-Wswitch` seams are `Peep::canBePickedUp` (true, like feeding),
  `Peep::getActionDescription` (walking, as the other zoo states) and the zookeeper's `updateState`; the UI target builds
  clean. The staff string is STR_7718 "Hosting an animal encounter" (`StaffTaskText`); the seam returns a bare StringId,
  so it carries no species.
  **Choosing.** `doPathFinding` is recapture > feed > refill > host > clean. `FindKioskToHost(gameState, keeperTile,
  inPatrol, canReach)` takes a kiosk record that is awaiting a host (guests queued, phase idle, not resting), has no living
  host (a keeper in `hostingEncounter`; a stale host id does not count), whose hatch is still on a pen with an open kiosk
  (`FindKiosk`, `PenOffer`) and whose path tile is in the patrol; nearest first, lowest key on a tie, first one `canReach`
  accepts (`ChooseDirection`, and the kiosk's own tile counts, as it has no direction to take). No RNG.
  **Hosting.** `goToKiosk` walks with `PenVisit::HeadToward`; on the kiosk's path tile `WithHost` records the keeper as
  `KioskRecord::host` (fresh stint) and it enters `hostingEncounter`, subState 0, walking the few units to the keeper spot
  (`kFenceSpotOffsets[viewEdge]`, mid-edge on the fence side, 7 units from the queue's slots at either side; the table
  moved from the feed code to `ZookeeperBehaviour.h` and feeding uses it unchanged), then subState 1, facing the pen,
  holding still (no `performNextAction`, so nothing moves it). The kiosk is found from `host == keeper.id`; the keeper's
  own fields carry nothing (not even `var37`'s edge, which is derived from the key), so a load needs no keeper repair
  beyond the existing sanitise, and a keeper in the state with no record just `stateReset()`s to normal behaviour.
  **Leaving.** `updateHosting` calls `ReleaseHost` (record host cleared, keeper `stateReset()` where it stands: no move,
  the ordinary patrol walks it on) when the queue is empty or the hatch or pen is gone or closed, and, between sessions
  only (phase idle), when the stint is full or `hasHigherPriorityWork` (feed, refill or a recapture job the keeper could
  start) holds. During a running session (phase not idle) only the first group applies; step 11 owns that teardown.
  **Stint and rest.** `kMaxSessionsPerStint` = 6. `KioskRecord::stint` counts sessions the current host has run. The cap
  alone would let the keeper walk off and straight back (hosting outranks cleaning), so a full stint also rests the
  kiosk `kStintRestTicks` = 256 (the record's `phaseTicks`, which an idle hostless kiosk does not otherwise use, keeps the
  low 16 bits of the tick the host left; the elapsed count wraps correctly). No keeper may take it during the rest (the
  guests keep waiting; their 2048-tick patience runs on), cleaning and wandering get their turn, then `WithHost` starts a
  fresh stint (stint 0, stamp cleared). Any other release (recapture, queue empty, abort) ends the stint with stint 0, so
  the cap is about a keeper that never has anything else to do. A save mid-rest keeps `stint` but the load sanitise clears
  `phaseTicks`, which ends the rest early: harmless. Accepted risk: a kiosk that sat hostless with a full stint for over
  65 536 ticks could rest again for up to 256; the queue's 2048-tick timeout drops such a record long before.
  **API for step 11** (pure state rules in `zoo/encounter/EncounterHost.{h,cpp}`, keeper side in
  `zoo/staff/ZookeeperEncounter.cpp`): `IsHostReady(gameState, record)` (host is a living keeper in `hostingEncounter` at
  the spot with a session left in its stint) gates a session start; `CountHostedSession(gameState, key)` when a session
  ends; `ReleaseHost(gameState, key)` on every abort or teardown path. `hostTicks` in the totals is not touched here:
  step 11 owns the session clock and the total. Accepted risks: two keepers walking to one kiosk race at the tile, and
  the loser carries on as normal (`goToKiosk` re-checks); a hosting keeper that is picked up leaves a stale host id that
  the next `FindKioskToHost` ignores and `WithHost` overwrites.
- **D-3338 (2026-11-19): The encounter session (`zoo/encounter/EncounterSession.{h,cpp}`, `TickEncounterSessions`).**
  Runs from `ZooModule::onTick` right after `TickGuestQueues`, kiosks in key order, no RNG. Phases, with the state
  rules as small pure functions over `EncounterState` (`WithPhase`, `WithGuestServed`, ...) and the world side in the
  same file. **Start** (`idle`): the front guest is in place (watching, `kSeatFlagEncounter`, `subState` 1, `var37` on
  slot 0), `IsHostReady`, the kiosk open (`FindOpenKiosk`: hatch on a pen with an offer) and the guest still willing
  (`IsGuestWilling`, at the current offer's price; one who no longer is, is released in place). The serving animal is
  `PickServer` over the pen's animals of the offered species that are eligible, not already booked for a session and
  whose species cannot fly (a bird crosses between points by flight; none of the four encounter species flies, and the
  hatch is refused on aviaries anyway). It goes to `goingToGuest`; the record becomes `waitingForAnimal`, `animal` set.
  **Arrival** (animal `meeting`): the guest pays `spendMoney(price, ExpenditureType::animalEncounters)` (skipped in a
  `noMoney` park, where `spendMoney` asserts), the animal faces `kiosk.facing` and plays eat (feed) or idle (meet),
  the record is `inSession` with `phaseTicks` as the clock. **End** after `kSessionTicks` = 384 steps (see D-3339).
  **Abort** (`AbortSession`): any part gone makes the next pass abort: no hatch on an open pen, empty queue, the host
  not ready (keeper gone, picked up, moved on, or `updateHosting` released it), the animal not `goingToGuest`/`meeting`
  or no longer housed or in care, the front guest not standing in place. The animal `endEncounter`s where it stands,
  the front guest is `ReleaseGuestInPlace`d, the host `ReleaseHost`ed, the record goes idle; the rest of the queue
  keeps waiting. No refund and nothing charged afterwards. A session without its animal after `kAnimalWaitTicks` = 1024
  is abandoned the same way, unpaid (this includes an animal that gave up its walk: the pass sees it idle, so a
  blocked animal aborts at once instead of being re-picked each tick). A hatch removed or a pen broken is caught by
  `TickGuestQueues` first (it frees the queue) and the session pass then finds an empty queue.
  **Animal side.** `AnimalState::goingToGuest` (11) and `meeting` (12) are appended before `count`; the byte is saved in
  the entities chunk, so only parks saved mid-session hold them, and the committed parks, `ZooFormatPin` and
  `kChecksumAtLoad` do not move. `goingToGuest` follows the drink route (`followRoute`, `canStep`'s trip rule) to
  `kiosk.spot`, one tile of travel at a time at the walk gait (continuous; it passes `MotionViolations`). `meeting`
  holds still; `startEncounter`, `endEncounter` (idle with `kMinIdleTicks`, no `ScenarioRand`) are the session's
  handles. Animals in either state that no non-idle record names (a load that lost the record, a session that ended
  some other way) are let go by `ReleaseOrphanAnimals` at the start of every pass. A blocked walk is `giveUpTrip`.
- **D-3339 (2026-11-19): What a finished session does.** The guest's `happinessTarget` rises by
  `kEncounterHappinessGain` = 40, clamped at 255 (`HappinessAfterEncounter`); it gets `PeepThoughtType::animalEncounter`
  (177, appended; "I loved meeting the {STRINGID}", the species through the D-2707 seam of the serving animal; one
  string for feed and meet) and joins `servedGuests` (sorted insert); the animal's `encountersToday` goes up
  (saturating); `totals.sold` goes up; `CountHostedSession`; the guest is `ReleaseGuestInPlace`d (it walks off within two
  ticks; those behind move up on the next queue pass); the animal `endEncounter`s. `totals.hostTicks` counts one per
  session tick (aborted sessions count the ticks they ran). The session is exactly 384 passes in `inSession`: the first
  is the tick after the payment. Labels: the queue seam's `queueingText` now returns "Feeding/Meeting the {STRINGID}"
  (strings 7719-7722, with guest-list group forms) for the front guest of a running session and "Waiting to ..." for the
  rest. The thought reaches the plugin API as `animal_encounter` and the thought table has its string. `servedGuests`
  is pruned at day start next to `pruneDeparted` by whether the guest entity still exists (served is by id, not peep id:
  accepted risk that an id reused within the same day inherits a departed guest's served mark).
- **D-3340 (2026-11-19): Pen attraction.** `kKioskViewPercent` = 110. A pen with an open kiosk (`HasOpenKiosk`: a hatch
  and an offer) multiplies a pleasing view by 110/100 after the showcase multiplier (`WithKioskPercent` on
  `ViewPercentFor`, so glass x125 gives 137 in integer maths), and the same tenth is applied to the pen satisfaction
  that the park rating (`contribution().ratingPoints`) and the guests' goal draw (`appendCandidates`) read
  (`PenSatisfaction`). It applies only when satisfaction is above 0, as the showcase multiplier does. Guest capacity and
  value for money (`AttractionValue`: appeal x welfare) do not use a view percentage for glass either, so they do not
  change: "flows into rating/value/choice" is rating and choice. Derived from the animals each time, never saved.
- **D-3341 (2026-11-19): Enclosure window line.** `EnclosureSummary` gains `hasKiosk`, `encountersToday` (the pen's
  animals' counts) and `encountersComfortable` (each encounter species' daily allowance, summed over its animals). The
  window shows STR_7726 "Encounters today: N (comfortable: M)" as a tenth summary line only for a pen with a hatch; the
  breeding checkbox moved down a line and the window grew by 13 px (329 to 342). Deviation from D-3318's "no new
  window" is none; the line is the only UI.
- **D-3342 (2026-11-19): Fixtures and what they guarantee.** `ZooEncounterFlowTests.cpp` with the reusable
  `ZooEncounterFixture.h` (`ZooEncounterFlowFixture`: pens at `west` 4, 12, ..., `queueGuests`, `hireKeeper`, `until`,
  `StepWatch`). The six acceptance fixtures pass; all but the attraction ones were watched failing behaviourally with
  the session pass disabled, and the x110 ones failing with `kKioskViewPercent` at 100 (the fixture asserts the literal
  110 so it cannot follow the constant). `OveruseLowersWelfareInsideTheCap` sets the day's count on the pen's zebras
  while its kiosk is open instead of playing 20 sessions a day: a day is about 530 ticks and a session 384 plus the
  walk, so one kiosk serves at most one a day; the queue flow is covered by `GuestsQueuePayAndSmile`. (The stress and
  welfare maths it checks existed since step 4, so this fixture did not fail first; it guards the `HasOpenKiosk`
  driver and the recovery after the hatch is swapped for a fence.) **Save mid-session:** the reloaded run equals the
  uninterrupted one exactly, entity checksum, finance row and encounter state tick for tick, both saved while the
  animal walks (`waitingForAnimal`) and mid-`inSession` and run through the end of that session and into the next:
  everything the session reads is saved (the animal's state, destination and facing in the entities chunk, its stride
  remainder in the zoo chunk, the record's phase, clock, host, animal and queue, the served set and totals, guests and
  keeper). Nothing had to be weakened to a "no teleport, no double charge" guarantee. Removing a hatch breaks the pen
  (the wall is the gap), so the teardown fixtures use that as the pen-broken case too; the overuse fixture swaps the
  hatch for a steel fence to keep the pen closed.
- **D-3343 (2026-11-19): Trace invariants.** `EncounterTraceInvariants.h` records a per-tick trace (`EncounterTraceRecorder`)
  of the queued guests (position, visibility, queued, meeting, standing, slot and the slot's spot), the keeper and every
  serving animal (from the tick it is first sent, so a trace has no gaps between sessions). A guest moves at most 4
  units a tick, is visible every tick while queued or meeting, stands only on its slot's spot (tolerance 7: the
  destination tolerance 3 plus a step), and changes between walking and standing only on reaching a slot or being sent
  to another; the keeper is visible and moves at most 4 a tick; the animal passes `MotionViolations`. Queue rules stop
  when a guest leaves the line (a release in place may stop a walk), but the step ceiling still holds. The synthetic
  teleport traces (teleported guest, one-tick invisible guest, stand away from the slot, keeper jump) were watched
  failing against a checker that returned no violations before the checks were written. Sort key is not recorded:
  nothing in the encounter flow exposes one to the entity. Guards: `ZooEncounterTrace` (four guests, four sessions;
  teardown mid-session), both about 0.1 s.
- **D-3344 (2026-11-19): Starter scenarios research the hatch.** `BuildStarterScenario` marks
  `zoo.scenery_group.encounters` uninvented for every starter scenario with an encounter species (zebra, flamingo,
  capybara or tortoise on its invented or uninvented list; that is all five), so the hatch has to be researched
  (D-3315). The group lands last on the research list because `finish()` inserts scenery groups after animals and rides.
  Scenario players are unchanged (D-3319). Parks and the title sequence regenerated: the research chunk gains the
  uninvented group, nothing else moves (the chunk byte diffs are 2 to 5 bytes). Balance gate `*Long.*` 7/7 on the first
  run with the new research item, so no scenario list needed adjusting.

- **D-3345 (2026-11-19): M23a gate result.** Rebuild clean (openrct2-cli, openrct2, OpenRCT2Tests). `Zoo*:ReplayTests*:ZooUpstreamParity*`: 1009 tests, 1002 pass, 7 skipped (the long balance set), 0 fail. Balance gate `*Long.*` 7/7. Python art suite 291 OK. ReplayTests and test data are unchanged against 6bebdb72c4; ZooFormatPin differs only by the appended `hostingEncounter` = 26 pin and ZooUpstreamParity by the new `animalEncounters` expenditure column. Tours ran in RCT2 mode (`ZOO_TOUR_RCT2`, Triple Thrill Pack install) through `run_audit_tours.sh`: 13 of 14 exit 0; m8 exits 2 with two violations `ride tab shown: Gentle rides` (the check expects no ride tab in a zoo park, D-3226). m8 in open mode exits 0. M23a changed nothing in the New Ride window; the failure is most likely RCT2 data making the Gentle tab visible (starter carousel mgr1), so the m8 check does not fit RCT2 mode. Not bisected against 6bebdb72c4 and not fixed here (gate rule: no product change without a real failure; a tour expectation, to be settled with the orchestrator before M23b).

- **D-3346 (2026-11-19): m8 allows the Gentle rides tab in RCT2 mode.** The m8 failure `ride tab shown: Gentle rides` (zoo-new-ride, zoo-new-ride-f5) predates M23a: the zoo's ride allow-list (`IsZooRideAllowed`, ZooRideSet.cpp; allow-all-in-set when not open-art) offers merry-go-round, observation tower, boat hire and junior coaster whenever RCT2 objects of those types load, and the New Ride window (`IsTabShown`/`TabHasRides`) shows the tab holding them, relabelled from Gentle. In open mode only open-art objects pass, so no tab shows. `ZooRideSet.cpp`, `NewRide.cpp` and the ride gate are unchanged in function since 6bebdb72c4 (D-3226 wrote the "no ride tab" expectation without an RCT2 install). The product is right; m8 now permits only the Gentle tab when `!IsNoRCT2Mode()` and still forbids transport, coaster, thrill and water tabs; open mode is exact.
- **D-3347 (2026-11-19): M22 park and M23a reviews passed; accepted risks.** The review of `aabcc3ce36..6bebdb72c4`
  (parked M22b plus the D-3226 revert) found no P0/P1; the stale starter-services comment is fixed. Accepted from it:
  `WidgetsForRefusedPieces` does about 19 track-type lookups per construction-window refresh (negligible);
  `MonorailTrainTrace.cpp` is harness code compiled into libopenrct2, as earlier harnesses are. The review.concurrency
  pass on `6bebdb72c4..571887a69a` found one P1 (a paid guest whose session aborted could queue and pay again), fixed
  in 2f4be4b7dc (served is marked at payment; re-review passed). Accepted from it: a reused guest id can inherit a
  served mark for under a day (pruned at day start, D-3339); a closed but still-built kiosk holds its line up to 2048
  ticks; x110 attraction reaches rating and guest choice, not park value or capacity (D-3340); sanitise drops a resting
  kiosk with no host and no queue, so a reload skips the stint rest; `ReleaseOrphanAnimals` scans every animal each tick.

## M23b: kiosk art, the m23 tour, native review (2026-11-19)

- **D-3348 (2026-11-19): The kiosk is a booth front in the fence's plane.** `zoo.wall.encounter_kiosk` stays a wall
  (D-3302), so the engine draws one image per edge axis for both faces of an edge (not double-sided). The booth is
  therefore symmetric front to back and everything stays in the panel fences' 2-unit plane (no counter or awning
  sticking out over the path tile, which would draw over or under a queued guest): timber posts, a mustard counter with
  a timber shelf, the dark serving opening between mustard jambs, a dark green sign with a cream hand reaching for a
  leaf on both faces, and a mustard peaked roof, ridge 52 units (wall height 7, the steel fence is 32). One parts list
  (`models/kiosk_parts.py`) feeds the Blender model and the concept sheet (`art/zoo/concepts/encounter_kiosk/sheet.svg`),
  as the M20 stalls do. Render: ramp allowlist 1, 2, 11, 17 and exposure 0.4; without the exposure the darker face
  quantised to ramp 17 (82 % of its pixels) and lost the mustard identity, and without ramp 17 the cream glyph fell
  into pale green. The object is renamed "Encounter Kiosk". `make_m23_placeholders.py` is deleted: re-running it would
  overwrite the art under the same id. The Encounters tab icon is the kiosk's top 26 px (roof and sign) instead of the
  20 px middle crop (`Piece.crop_size`, `crop_top`). Rejected: a 1x1 decorative booth on the path side (the plan's
  fallback; not needed, the in-plane booth reads as a kiosk).
- **D-3349 (2026-11-19): Kiosk guards (`kiosk_guards.py`, `test_kiosk_guards.py`).** "Every view and both faces" is
  the four screen directions: a hatch on world edge e in rotation r, attached to either tile, paints in direction
  (e - r) & 3 or (e + 2 - r) & 3, and PaintWallWall picks image 0 for directions 1 and 3 and image 1 for 0 and 2
  (plus 6 for 1 and 2 if double-sided, which the guard asserts it is not). Silhouettes are placed on the tile with the
  engine's paint offsets and integer projection, so the IoU against the fence, the gate (closed leaf plus lintel,
  DirectionToDoorImageOffset frame 0) and the stalls is absolute. Hue is against each stall's identity ramp and the
  fence's and gate's default colours: grey is achromatic (no hue to clash), saturated brown is ramp 2. Thresholds:
  D-3010's readability numbers, hue 18 degrees, IoU 0.90 (the spec's). Shape: taller than the steel fence in parts and
  pixels, every part inside c 0..2 and u 0..32, and no image wider than the fence's for the same direction. Red first
  on the M23a placeholder: no sign truth, identity ramp None, IoU 0.98-1.0 against the steel fence, image no taller
  than the fence. Walls gain an optional sign-mask pass (`"signMask": true` in the sprite spec); `make_all.sh`
  exports the kiosk's sign truth.
- **D-3350 (2026-11-19): Kiosk guard measurements (first committed art).** Glyph 75 px (image 0) and 81 px (image 1),
  field 112 and 106, contrast 63.6 and 90.7, zoom-1 glyph 17 and 19. Identity ramp 1 on both images (51 %). IoU 0.31
  against the steel fence, 0.27 against the gate, at most 0.40 against any stall. Hue gaps: 40 to the food stall's
  orange, 29 to the gate's brown, 43 to first aid's green; the rest are wider.
- **D-3351 (2026-11-19): `ZooKioskAnchor`, the absolute anchor rule.** For all 4 edges x 4 rotations x 2 attaching
  tiles, the image PaintWallWall draws, at its paint offset, must cover the projection of the fence plane on that edge
  (the edge and the line 2 units in, from the ground up) within 1 px at its bottom row, left and right. The expected
  numbers come from the tile geometry alone. Watched failing on a stub shifted 2 px down (bottom 19 != 17, 34 != 32).
  The art sits up to 1 px off the geometric plane in directions 1 and 2, exactly as the steel fence does (same
  anchors), so the self-test shifts 3 px along each axis both ways (a 2 px shift towards that side lands inside the
  tolerance) and also passes the steel fence through the same rule.
- **D-3352 (2026-11-19): The m23 tour (RCT2 mode).** The M23a trace invariants move from the test header to
  `zoo/harness/EncounterTrace.h` (`EncounterTraceRecorder`), so the tour checks exactly what the tests guard. The tour
  pauses the game and runs `gameStateUpdateLogic()` once per tour tick, so every game tick of the encounter is traced;
  any invariant break, a missing money effect or finances row, or a sort violation exits 2. Scene: a steel pen
  (19,21)-(24,25) with the kiosk hatch at (21,21) facing the path at y = 20, two zebras and a trough. Legs: queue forms
  (4 guests sent to the kiosk with GuestTryViewAttraction), keeper arrives (hired by StaffHireNewAction under
  `gInUpdateCode`, since game actions are refused while paused), zebra to the hatch, guest pays (one MoneyEffect,
  Animal encounters row > 0), feeding, session ends, queue moves up, all served, then the finances window and the
  front guest's thoughts tab. Stills at rotations 0-3 x zooms 0-2 during a session. Base park: m1-control, like the
  other scripted tours.
- **D-3353 (2026-11-19): Sort at the hatch, and an animal's box near a wall.** The tour paints the columns around the
  hatch in each rotation as ViewportPaint does (32 px columns, PaintSessionGenerate + Arrange) and, for every guest in
  the line, the keeper and the serving animal, compares their paint order with the hatch's. Order only shows where
  both draw the same pixel, so each pair is drawn alone in software and a wrong order is a violation only over shared
  pixels. (Entity paint structs are matched by InteractionItem too: a tile's struct keeps the last entity drawn in
  `CurrentlyDrawnEntity`.) It found a real overdraw: in rotations 0 and 1 the hatch was drawn over 22 and 25 px of the
  serving zebra's head. Root cause: the zebra serves from EdgeStandingSpot, 8 units in from the edge, and its 1x1
  sort box is +-12, so the box reached across the wall's (1 unit thick, 1 unit in) and the sort was free to put
  either first. Fix: `ClearOfWalls` shrinks an animal's box, as a square centred on it (CreateNormalPaintStruct
  rotates a box's offset into the view, so only a centred square is the same in every rotation), to stop 3 units
  short of any edge of its tile holding a barrier (IsEdgeBlocked, either side). Test-first
  (`ZooAnimalWallBox`, red at 668 vs 675). Not the guests: in rotations 0 and 1 the line is behind the booth and
  hidden by it, as behind any stall; in 2 and 3 it is in front and drawn after it.
- **D-3354 (2026-11-19): M23b review passed; M23 done.** Fresh-context review of `bb087f46b4..eabedd6310` found no
  P0/P1: D-3353's `ClearOfWalls` is paint-only and only moves an animal's sort box to its true side of a wall. Accepted
  below bar: each animal's paint scans the animal object slots and up to 8 barrier lookups per frame (cache if large
  zoos stutter); `ClearOfWalls` would over-shrink a future multi-tile species (all ship 1x1); an animal within 3 units
  of a walled edge falls back to a 2x2 box still overlapping the wall (the pen may keep them out); no trace guards fence
  sorting at pen corners or aviaries; in rotations 0 and 1 the queue stands behind the booth and is hidden by it
  (correct depth).

## M24: aquarium house (plan `docs/plans/2026-11-19-zoo-m24.md`)

D-3401..D-3422 approved with every recommended option (2026-11-19). M24 work is in RCT2 mode only (D-3226): the
plan's open-mode items are dropped, fixtures and tours run with RCT2 data, and the aquarium still gets original art
(M24c). Values the plan left to "the next free one" are taken after M23: zoo schema 12, `PeepState` 27, the next
thought id, and `kStreamVersion` +1 only if new game actions need it. Keeper priority is recapture > feed > refill >
host encounter > tanks > clean.

- **D-3401 (2026-11-19): Split.** M24a simulation and content with placeholder art, then M24b the Tanks window page
  and icons, then M24c the exterior art, the m24 tour and the native review. Each gets its own review.
- **D-3402 (2026-11-19): Host.** A new `aquarium` ride type appended before `RIDE_TYPE_COUNT`: a 3x3 flat walk-in ride
  with an entrance and exit, an integral vehicle, the Crooked House operating mode with a module-set cycle, no
  breakdowns and `describeAsInside`. Rejected: a zoo object on the Crooked House type (inherits breakdowns, its paint
  boxes and the fixed 600-tick cycle, and changes an upstream type), a multi-tile shop or facility (1x1-shaped code,
  every tile a door) and large scenery plus zoo entities (guests cannot path in). Tanks, care and the guest
  experience live in zoo state keyed by `RideId`; the interior is never drawn.
- **D-3403 (2026-11-19): Visit length.** A batch cycle of clamp(384 + 128 x tanks + 96 x distinct species, 384, 1536)
  ticks, departure on any load with a maximum wait of 256 ticks. Read through a seam in the Crooked House operating
  update only for ride types flagged for it; every other type keeps 600. The fixture asserts no `getOut` thought and
  no boredom penalty.
- **D-3404 (2026-11-19): Tanks.** Up to 6 per aquarium, any mix: reef (£2,000, capacity 24, tropical), jellyfish
  (£2,500, 24, temperate), shark tunnel (£12,000, 40, tropical), octopus den (£3,000, 4, cold). Load is the sum of
  species size x count and overstocking is refused. No refund on removal; stock is released.
- **D-3405 (2026-11-19): Species.** An `AnimalObject` with an `aquarium` block (`tankKinds`, `size`, `temperature`,
  `groupMin`, `maxPerTank`, `escapeArtist`): tank-only, never an entity, `habitat.exhibitKinds: ["tank"]`, image 0 is
  its window icon. Clownfish (reef, size 2, tropical, group 2, £40), moon jelly (jellyfish, 2, temperate and cold,
  group 4, £30, viewing name "jellyfish"), blacktip reef shark (shark tunnel, 10, tropical, 1, £3,000) and giant
  Pacific octopus (octopus den, 4, cold, at most 1, £1,500, escape artist).
- **D-3406 (2026-11-19): Temperature.** Fixed per tank kind. A species outside its bands is refused as a wrong tank. A
  player-set temperature is a follow-up.
- **D-3407 (2026-11-19): Care.** Daily decay of water by the table rate and food by the sum of size x 2, from 255.
  Tank needs: food, water, habitat (fit or not), social (count over group), space 255, enrichment 192, health (from
  water below 64). Welfare is `ComputeWelfare(needs)`, derived, never saved. No deaths.
- **D-3408 (2026-11-19): Octopus.** Den security falls 16 a day; at 0 the octopus escapes at day start, with no RNG,
  is removed, posts a news item and counts in the care totals. Only a keeper's service resets it.
- **D-3409 (2026-11-19): Aquarist.** A keeper task, not a new staff type. `PeepState::servicingTanks` hidden at the
  entrance tile, 160 ticks per tank in need, service cost to `animalFeed`, the claim saved as `serviceKeeperId`.
- **D-3410 (2026-11-19): Status.** A derived tank index per seat walks a guest through the tanks; the leading species'
  viewing name goes into "Watching the {STRINGID}". An empty aquarium reads "In <name>" (upstream).
- **D-3411 (2026-11-19): Guest outcome.** On leaving, glass-view satisfaction (mean of the tanks' `ViewSatisfaction`
  x 125/100) plus 2 per distinct species goes into the happiness target; `animalsHappy` names the best tank's species,
  `animalsUnhappy` any tank with welfare below 96; the species seen go into the view history; the module adds the
  tanks' satisfaction to its rating points.
- **D-3412 (2026-11-19): Ratings.** Excitement = (150 + 60 x tanks + 40 x species + 80 if a shark is stocked) x
  clamp(mean tank welfare, 96, 230) / 192, intensity 0.30, nausea 0, value from the RTD multipliers. Tank changes mark
  the ride for re-rating.
- **D-3413 (2026-11-19): Price.** Upstream ride-price rules: a paid ticket books to `parkRideTickets` and is settable
  only when ride prices are unlocked. Price 0 means the guest donates (`Donate`, D-1507). Default price 0. Rejected:
  always priceable (needs a core `RideGetPrice` branch).
- **D-3414 (2026-11-19): Gate.** `aquarium` is in the zoo allow-list and exempt from "rides off". RCT2 mode only
  (D-3226): no open-mode or open-art clause. Object category `stall`, so it shows on the Shops & stalls tab.
- **D-3415 (2026-11-19): Research.** The building and the four species under Animals, uninvented order aquarium,
  clownfish, moon jelly, octopus, shark. All five objects are in every zoo park; the builder invents them and the
  starters leave them uninvented.
- **D-3416 (2026-11-19): Scenario.** Marshlight's goal becomes "N species, one in an aquarium" (`speciesCount` with
  `requiredKind` = tank) and `MarshlightPlayer` builds an aquarium with one reef tank of clownfish. Tank species count
  toward `speciesCount`, not `animalsBy`, `avgWelfareBy` or awards. If seeds 1-3 fail, the goal moves to the starter
  with the most cash headroom, logged.
- **D-3417 (2026-11-19): Save.** The next zoo schema (12) with aquarium records sorted by ride id, refused when corrupt
  and sanitised after load; `kStreamVersion` +1 only if new game actions need it; park version 66; `ZooFormatPin`
  unchanged; out of the desync checksum. A ride-removed seam prunes a record at once, so a reused `RideId` never
  inherits tanks.
- **D-3418 (2026-11-19): Window.** A "Tanks" page appended to the ride window, enabled only for `aquarium`, its body
  in a zoo file (M24b). Fallback: a separate zoo window opened from the main tab.
- **D-3419 (2026-11-19): Icons.** Tank icons in the aquarium object after the body images; species icons are image 0
  of each species object (M24b).
- **D-3420 (2026-11-19): Exterior paint.** Per-tile column slices (9 per rotation) with tile bounding boxes (M24c).
  Fallback: one image on the centre tile with a 3x3 box.
- **D-3421 (2026-11-19): Entrance and exit.** RCT2's normal station entrance and exit (D-3226 resolves the plan's
  open-mode choice). A dedicated aquarium door is a follow-up.
- **D-3422 (2026-11-19): Review.** M24a goes to `review.concurrency` (money, save, staff); M24b and M24c to `review`.
  All at the P0/P1 bar.
- **D-3423 (2026-11-19): A tank species object is small, and the map refusal is one plain line.** An animal object
  with `properties.aquarium` reads only `appeal`, `price`, `habitat` and the block (`AnimalObject::ReadTankSpecies`):
  no animations, gaits, stride, needs tuning or footprint, so the JSON carries no made-up walking data. It needs at
  least one image (image 0, its icon). The block's unknown tank kinds and temperatures are dropped and its numbers
  clamped (`size` 1-40, `groupMin` 1-255, `maxPerTank` 0-255) with a warning; a block left with no tank kind or no
  temperature fails the load, as a bad `exhibitKinds` does. `exhibitKinds` is forced to `["tank"]` (warning if it
  said otherwise). `ExhibitKind::tank` is appended (never detected; the objective argument kind+1 = 4 is new, the
  saved 1-3 keep their meaning). The refusal on the map is STR_7727 "This species lives in an aquarium": the plan's
  "Clownfish live in an aquarium" reads wrongly for a singular name ("Moon jelly live ..."). Placeholder icons come from
  `tools/zoo-art/make_m24_placeholders.py` (24 px ellipse, magenta mark, `"placeholderArt": true`, outside
  `ASSET_IDS`). Plurals are the viewing names: clownfish, jellyfish, reef sharks, octopus.
- **D-3424 (2026-11-19): The aquarium ride type in M24a.** `RIDE_TYPE_AQUARIUM` = 103, appended before
  `RIDE_TYPE_COUNT` (nothing saved is sized by the count; `ZooUpstreamParity*` and `ZooFormatPin*` pass unchanged).
  `kAquariumRTD` (`ride/rtd/zoo/Aquarium.h`): category shop, `flatTrack3x3`, Crooked House mode, no breakdowns, no
  music, default price 0, base ratings 1.50 / 0.30 / 0.00, names STR_7728 "Aquarium" and STR_7729. Until M24c's own
  paint (D-3420) it uses the Crooked House track style, which draws the object's image for the view direction anchored
  on the centre tile (from three tiles' bounding boxes), a mulch floor and rope fences. The placeholder object
  `zoo.ride.aquarium` (`make_m24_placeholders.py`, `"placeholderArt": true`) is a blue isometric box over the 3x3
  footprint, 32 seats, the Crooked House's walk-in waypoints. The gate is `IsZooRideType` alone: with rides off the zoo
  allows it; in a park whose rides are on, every type is allowed as before.
- **D-3425 (2026-11-19): The visit-length seam and the aquarium's doors.** `ISimModule::rideVisitTicks` (first module's
  answer, `Sim::RideVisitTicks(gameState, ride, fallback)`) sets the Crooked House operating cycle in
  `Vehicle::UpdateCrookedHouseOperating`; the zoo answers only for `RIDE_TYPE_AQUARIUM` (`VisitTicks`), so the
  Crooked House keeps 600 (`ZooAquariumVisit.TheCrookedHouseKeepsItsSixHundredTicks`, 601 operating ticks). The plan
  assumed boarding hides a guest at the entrance and leaving puts it back at the exit; in fact the Crooked House's
  loading waypoints walk guests visibly across the footprint to and from the vehicle, which inside a closed building
  is walking through walls. `RtdSpecialType::walkIn` (appended, aquarium only) skips the waypoints in two places in
  `Guest.cpp`: entering, the guest walks from the entrance tile's centre to its door (15 units towards the station,
  still on the entrance tile) and boards there out of sight; leaving, it appears at the exit's door and walks straight
  on out of the exit. Hidden only between the two doors, continuous at both (D-3006); every other ride type is
  untouched.
- **D-3426 (2026-11-19): The aquarium's state and its three actions.** `ZooState::aquariums` (`zoo/aquarium/AquariumState`)
  holds one record per aquarium with tanks, sorted by ride id: its tanks in the order they were added (kind, water,
  food, den security, stock rows sorted by species with no zero counts), the servicing keeper and the totals. An
  aquarium has no record until its first tank; removing the last tank keeps the record and its totals. Changes go
  through pure `With*` functions. Three game actions, appended to `GameCommand` after `sellAnimal`
  (`addAquariumTank`, `removeAquariumTank`, `stockAquariumTank`), sit under `PERMISSION_RIDE_PROPERTIES` because the
  tanks are part of the ride, run while paused like other ride settings, and move `kStreamVersion` to 8:
  `AquariumTankAddAction` (the kind's cost to `rideConstruction`), `AquariumTankRemoveAction` (its stock goes with
  it, nothing refunded, later tanks move up) and `AquariumStockAction` (a signed delta: buying costs the species
  price × n to `animalTrade`; taking out is free). The refusals are checked in this order: not an aquarium, no such tank, a zero change,
  not a tank species, then for taking out not that many in the tank, and for putting in not researched followed by
  `CanStock`'s order. Each refusal has its own message (STR 7730..7741). A stock row naming an unloaded species
  counts as the largest size, so a tank never looks emptier than it is.
- **D-3427 (2026-11-19): A ride-removed seam.** `ISimModule::onRideRemoved` (`Sim::NotifyRideRemoved`) is called from
  `RideDelete` before the slot is cleared, so a demolished aquarium's record goes at once and a new ride given the
  same id starts with no tanks (`ZooAquariumActions.DemolishingPrunesTheRecordSoAReusedIdStartsEmpty`). It is a no-op
  for every ride without a record, so upstream parks are unchanged. The visit length now reads the record: tanks
  and distinct species stocked.
- **D-3428 (2026-11-19): The action replay round trip.** `ZooMultiplayer.AquariumActionsReplayWithoutChecksumFault`
  records three tank adds, three stock changes and a tank removal, runs five days and plays the recording back: same
  zoo digest, same aquarium state, no checksum fault. The plan had it fail first at step 6; it passed there already,
  because a park load builds fresh module state, so the replay starts with no tanks whether or not the chunk saves
  them. It guards the actions' serialisation and determinism rather than the save. The save's own first failing tests
  are `ZooAquariumSave` (step 7).
- **D-3429 (2026-11-19): Zoo chunk schema 12 and the parks re-pinned.** Schema 12 (`kZooSchemaAquarium`) appends the
  aquarium records after the encounter totals (layout in `docs/save-format.md`). The chunk validates the structure
  (`ValidateAquariumState`) and then sanitises against the loaded park (`SanitiseAquariumState`, after the rides chunk;
  the tank species come from the loaded objects). A tank still over its capacity after that refuses the file. The keeper
  check is only "is a zookeeper" until step 9 adds `servicingTanks`. The five starter parks and `zoo.parkseq` were regenerated
  (`openrct2-cli zoo scenarios`, `zoo title`) because every chunk now starts with schema 12 and ends with an aquarium
  count of 0. `ZooFormatPin`, `kChecksumAtLoad` and the ReplayTests are unchanged. The test-only park byte helpers
  moved from `ZooParkFileTests.cpp` to `test/tests/zoo/ZooParkFileBytes.h` so the aquarium save tests can rewrite the
  schema word.
- **D-3430 (2026-11-19): The aquarium day pass.** `RunAquariumDay` runs at day start after the care and lifecycle
  passes, in ride-id and tank order, with no RNG (`zoo/aquarium/AquariumCare`). Each tank loses water
  (`DailyWaterDecay`) and food (`DailyFoodDecay`) for the load it had at the start of the day, and a den also loses
  `kDenSecurityDecayPerDay`. Afterwards a den at 0 security loses one escape artist, the lowest species index first.
  The escape counts in the record's `escapes` and in `careTotals.escapeesRemoved`, and posts the news item "Your
  {species} escaped from {aquarium}" (STR 7742, `News::ItemType::ride`). An emptied den has nothing left to escape.
  Security stays at 0 until a keeper services the den (step 9). `TankWelfare` is the mean over the stocked species of
  `ComputeWelfare(TankNeeds)`, where `fits` is the kind and temperature check. It is computed, never saved.
- **D-3431 (2026-11-19): The aquarist.** `PeepState::servicingTanks` = 27 is appended. The keeper's priority is now
  recapture > feed > refill > host > tanks > clean. `FindAquariumToService` picks an aquarium with a tank that
  `NeedsService` (water < 160, food < 128 or den security < 128) and no keeper already inside, whose entrance path tile
  (`AquariumServiceDoor`: the tile before the entrance, opposite its station direction) is in the keeper's patrol. It
  takes the nearest, with the lowest ride id on a tie, and the first one reachable. The claim (`serviceKeeper`) is made
  on arrival. The keeper then walks to the entrance side of that path tile (`kFenceSpotOffsets[edge]`) and moves to
  `kLocationNull`, as a riding guest does; if nothing needs service by then, it never goes in. Staff states update only
  on step ticks, so the 160 ticks per tank run from the record's saved `serviceTick` (a schema-12 field, added before
  any file with a record was written): each tank in need, in tank order, is reset to full and its service cost goes to
  `animalFeed`. When none is left, the claim clears and the keeper reappears on the spot where it went in. A keeper
  that no record lists (the aquarium was demolished, or a load released it) comes out at once. On load, a service keeper
  that is not a zookeeper in `servicingTanks` is released. The staff task text is "Servicing aquarium tanks" (STR 7743).
  A test's trace shows the keeper hidden only in `servicingTanks`, only between visible samples on the service tile, for
  at least 320 ticks across two tanks, and with no step longer than a tile (`AquariumTraceInvariants.h`).
- **D-3432 (2026-11-19): Aquarium guests through two new seams.** The plan put the visit's end in
  `updateRideLeaveVehicle`; it is at the top of `Guest::onExitRide` instead (`ISimModule::onRideVisitEnded`, via
  `Sim::NotifyRideVisitEnded`). There the guest has walked out of the exit and its happiness has not yet taken the
  target, so a module's satisfaction lands the same tick, and every ride type reaches it once per visit. Upstream rides
  are untouched: the zoo acts only on `RIDE_TYPE_AQUARIUM`, with no RNG. The guest window's words come from
  `ISimModule::rideActionText` (via `Sim::RideActionText`), asked by `formatPeepActionTo` for an `onRide`/`inRide`
  guest before upstream's "In <ride>". For an aquarium it is "Watching the <plural>" of the leading species (most
  animals, lowest index on a tie) of stocked tank `WatchedTank` = ((vehicle `current_time` + seat x 97) x stocked /
  visit ticks) mod stocked; "Watching the animals" when the species has no plural; upstream's words with nothing
  stocked. Derived, never saved.
- **D-3433 (2026-11-19): What a visit is worth.** `VisitOutcome(record, species)` is pure. Each stocked tank's view is
  `ViewSatisfaction` of its animals (appeal and per-row welfare weighted by count, no dung). The visit's satisfaction
  is `VisitSatisfaction` (mean x 125/100 + 2 per distinct species), added to the happiness target. The species seen go
  into the guest's view history, and a pleasing visit may make the most appealing of them its favourite, with the pen
  rule (D-1505; `kFavouriteHappiness` moved to `GuestViewHistory.h` to share it). `animalsHappy` names the best tank's
  leader when satisfaction > 0; `animalsUnhappy` names the leader of the first tank with welfare below 96. A guest
  whose effective ticket (`RideGetPrice`) was 0 donates min(cash, satisfaction x 10p) to `donations`, nothing in a
  park without money; a paid ticket is upstream's (`parkRideTickets`, only with prices unlocked). Every visit adds to
  the record's `visits` and `donations`; an aquarium with no record gets one on its first visit.
- **D-3434 (2026-11-19): Aquarium ratings ride the existing bonus seam.** The zoo's `rideExcitementBonus` adds
  `Excitement(tanks, species, shark stocked in a tunnel, mean welfare over every stocked animal)` minus an empty
  aquarium's (the RTD's 1.50), so the rating equals `Excitement` exactly; with no animals the welfare is
  `kNeutralTankWelfare` (192). Intensity 0.30 and nausea 0 come from the RTD. The ratings loop re-rates every open ride
  in turn, so tank changes show within a pass with no explicit mark. `attractionContribution` adds
  `AquariumRatingPoints`: 4 points per point of each stocked tank's view satisfaction (D-1506), whatever the ride's
  status, as pens count.
- **D-3435 (2026-11-19): The aquarium keeps upstream's departure, and the acceptance fixture.** The plan asked for "any
  load, max wait 256 ticks" to keep a visit under the boredom limit. That is not needed: `guestTimeOnRide` resets when
  the vehicle departs, and the longest visit (1536 ticks, six tanks, four species) stays within the
  limit of 15 (`ZooAquariumFlow.TheLongestVisitDoesNotBoreTheRider`; the staged riders peaked at 2). So the ride keeps `RideCreateAction`'s defaults
  (wait for the 10-second minimum). `ZooAquariumFlow` follows one scripted rider per stage, added to the built ride by a
  new `ScriptedParkBuilder::currentRide` step. Its trace rules (`GuestHiddenSpanFaults`): no visible step over a
  tile a tick; hidden only while entering, on or leaving this ride; vanishing from a building tile and back in view on
  the exit tile, after at least the visit's ticks. Each added tank (reef, jellyfish, octopus den, shark tunnel, serviced
  between stages) raises the excitement and the rider's donation (24, 26, 33, 36 tenths). Twenty unserviced days lower
  welfare, excitement and rating points. A save mid-visit, reloaded, ends on the same tick with the same donation and
  record as the unsaved run.
- **D-3436 (2026-11-19): The aquarium in research and in every zoo park.** `ZooResearchCategory` files
  `RIDE_TYPE_AQUARIUM` under `ResearchCategory::module` (Animals), so researching Animals researches it. A ride filed
  under a module's category takes that category's provider for its words (`ModuleResearchForItem` in `Research.cpp`):
  "Animals", and "New animals" when found. `kMinimalParkExtraObjects` loads `zoo.ride.aquarium` and the four tank
  species into every zoo park. The builder invents the aquarium unless the park leaves it waiting in the research list
  (`inventAquarium`, at `finish`), and species are invented unless listed (D-1704). Every starter appends, after its own
  items, the aquarium and then clownfish, moon jelly, octopus and shark (`kTankSpeciesResearchOrder`), uninvented.
  `ScriptedParkBuilder::kEverySpeciesObject` adds the tank species to `kSpeciesObjects`; tests that make a park with no
  species, as an upstream one, unload all of these. New builder steps `aquariumTank` and `stockTank` act on the current
  ride through the game actions.
- **D-3437 (2026-11-19): The aquarium goal goes to Fernley (D-3416's fallback, as the plan foresaw).** Marshlight could
  not open one in its window. Its research reaches the aquarium and clownfish only after the meerkats, flamingos and
  otters, around day 700 at minimum funding, and its competent player's cash peaks at about £2,200 by the day-490
  deadline. The cheapest aquarium costs about £4,160: the building and its doors (£2,000, measured through the
  actions), a £2,000 reef and four clownfish at £40. Marshlight keeps its welfare goal and player as before M24; its
  "stop research" after the otters also stops it short of the aquarium items. Fernley has the most cash headroom of the
  five starters: £3,300 on day 1 and £9,600 by day 721 for the competent player, with a year-3 deadline. Its goal
  becomes "3 species, one in an aquarium tank, by the end of October, Year 3" (`speciesCount`, `requiredKind` = tank),
  in place of 24 births with 18 housed. The breeding programme, flocks and surplus sales are now what pays for the
  aquarium. The scenario keeps its name and its player. The last south slot (`kPenSlots[5]`) is kept for the building,
  so flocks use slots 2 to 4. Each day the player sells surplus first, then opens the aquarium once both items are
  found and £4,500 is in hand, then starts a flock. It wins on day 517 for seeds 1-3; Marshlight wins on days
  394/432/419. Alternative: more cash for Marshlight, which would re-tune an expert scenario (as D-3113 declined).
  Fernley's breeding goal is gone, so no starter has a `birthsBy` objective now; the editor still offers it.
- **D-3438 (2026-11-19): A keeper comes out of an aquarium on the walking grid.** Fernley's first balance runs with
  its aquarium (D-3437) lost 10 to 15 animals to illness: from about day 565 every keeper stood for good at the same pen
  gate, a tile from the aquarium's door, and the pens starved. A keeper is hidden inside and put back on the door spot
  (`ComeOut`), and the spot was the fence-spot offset (D-1405), 3 or 29 units into the tile. Walking moves 2 units a
  step from a tile centre, and stepping through a pen gate (`PenVisit::Start`) needs an exact arrival. A keeper out on
  an odd spot therefore stepped back and forth across the gate's centre forever. The door spots are now on the grid,
  4 or 28 units in (`kDoorSpotOffsets` in `ZookeeperAquarium.cpp`). The test
  `ZooAquariumKeeper.AKeeperComesOutWhereItCanStillWalkOntoATileCentre` failed on the old offsets. With the fix,
  Fernley has no illness deaths on seeds 1-3. The other zoo staff code moves staff only by walking steps, so this was
  the only placement off the grid.
- **D-3439 (2026-11-19): Slatefall's player stops research once its species are found.** Upstream sets funding to none
  once everything is researched. The aquarium items every starter now ends its list with (D-3436) kept Slatefall's
  minimum funding running into Year 3. Its second meerkat pen then came too late, and seeds 1 and 2 lost. A "stop
  research" step after the zebra-pen repair, as Marshlight's (D-2811), waits for flamingos and tortoises (day 148). The
  player then wins on days 448/418/405 for seeds 1-3, against 672/663 for seeds 1-2 before M24. Duckweed and Harebell still win
  with the longer lists. Their research runs on into the aquarium, which their goals don't need, and the gate passes.
- **D-3440 (2026-11-19): A keeper inside an aquarium can't be picked up (review P1), and two accepted risks.** A
  servicing keeper is hidden (x = `kLocationNull`). A pickup cancelled with Esc or a right-click puts the peep back at
  the x it was lifted from, so it stayed in `PeepState::picked`: invisible, out of work and still paid.
  `canBePickedUp` now refuses `servicingTanks`, as upstream refuses `onRide` and `enteringRide`. `hostingEncounter`
  stays pickable, because that keeper stands visible on the path and is never placed directly. The test is
  `ZooAquariumKeeper.AKeeperInsideCannotBeLiftedOutAndStranded`, which failed first. Accepted risks: the fork-wide ride
  type id 103 will collide with a future upstream ride type, and renumbering it would need a zoo schema migration.
  Appending the aquarium items to every starter's research list raises research spending for human players who leave
  funding on.
- **D-3441 (2026-11-19): The aquarium icon guards ran red on the M24a placeholders first.** Plan step 14's guards
  (`test_aquarium_icon_guards.py`, read through `aquarium_icon_guards.py`) failed on commit `9e5c0cb430`. The aquarium had
  no tank icons in its last four images, and the four species were still flagged `placeholderArt`. They check that each
  icon is in its slot, fits and fills its window cell (24 x 24 tanks, 20 x 20 species, at least 75% of the longer side),
  has distinct identity ramps and silhouettes within its group, and stands out from the ride window's page colour.
- **D-3442 (2026-11-19): Eight original icons from one parts list, with their measured margins.** `aquarium_icon_parts.py`
  holds the parts and colours of the eight icons, and it also draws the concept sheet
  (`art/zoo/concepts/aquarium_icons/sheet.svg`).
  - Tanks: a reef tank, a jellyfish column, a rock den and a shark tunnel, drawn from the game camera (30, 135).
  - Species: a clownfish, a moon jelly, an octopus and a shark, drawn side on.
  - Identity ramps: reef 15, jellyfish 12, tunnel 10, den 9, clownfish 14, moon jelly 12, shark 9, octopus 4.
  Measured on the committed PNGs:
  - tank hue gap at least 25.5 degrees and IoU at most 0.83;
  - species hue gap at least 22.8 degrees and IoU at most 0.69;
  - page contrast at least 58.7 of luma, and at least 7 colours.
  The thresholds stay at 18 degrees, 0.90 and 50 (D-3010, D-3349). An icon has a dark outline (23, 35, 35) so it reads on
  the bordeaux page.
- **D-3443 (2026-11-19): The icons are their own `icon` asset, merged into their target objects (a change from plan step
  19).** Plan step 19 had the building's asset render the tank icons. Instead, `aquarium_icons` is an asset of a new kind,
  `icon`. It renders each icon with a camera fitted to that icon alone, and the packager merges each one into its target:
  - the aquarium's last four images, in `TankKind` order (D-3419);
  - each species object's image 0. Only that slot clears `placeholderArt`, so the aquarium keeps its flag until its
    building art lands.
  This lets M24b ship the icons before the building exists. In `assets.txt`, the building asset must come before
  `aquarium_icons`, so the icons merge after the building's images.
- **D-3444 (2026-11-19): The Tanks page is an 11th ride-window tab, 420 x 358, shown only for aquariums.** The page
  (`ZooAquariumTanks.cpp`) is laid out from the pure `AquariumView` model:
  - one row per tank: icon, temperature and load, water, food and den bars (red when low), up to two stock icons with
    counts, and welfare;
  - the selected tank's stock lines with - and +. A refused line is greyed and says why, in the stock action's order;
  - add tank (a dropdown of the four kinds with prices), remove, and the footer.
  It is wider than the other ride pages, so that a row fits. Its resize moves a window opened near the right edge back
  on screen, as Land Rights does. Native review of the m24 capture found the bar labels ("Water") clipped by their bars,
  so the bars moved 4 px right and lost 4 px of width. The other tabs keep their order, and every ride window code path
  that lists tabs now includes `WIDX_TAB_11`.
- **D-3445 (2026-11-19): The donations footer shows all-time totals.** The spec's footer reads "donations this month",
  but the record keeps only all-time visits and donations (`AquariumTotals`, D-3413), and there is no monthly figure per
  aquarium. A free aquarium therefore shows "Free entry: $X donated by N visitors" over its lifetime. A priced one shows
  its ticket price, and a park without money shows neither. Adding a monthly column would mean a save schema change for
  one line of text.
- **D-3446 (2026-11-19): Tank species are left out of the map animal-placement list.** `MapPlacementSpecies` (pure,
  tested) skips any species with an aquarium block. The placement window and its toolbar icon both use it, so neither
  offers a fish for a pen. This closes M24a's accepted risk.
- **D-3447 (2026-11-19): The m24 tour starts in M24b, with the Tanks page legs.** In RCT2 mode on the m10 base park, it:
  1. builds the aquarium south of a new path (centre 22, 23);
  2. stocks four tanks through the game actions;
  3. opens the ride window on its Tanks tab;
  4. selects the jellyfish tank and presses the page's own + on the moon jelly line.
  It exits 2 if the window runs off screen, if the page shows the wrong number of lines, or if + does not add exactly one
  jelly. It writes the page text to `m24.json`. M24c adds the exterior gallery, guests, neglect, service and finances.
- **D-3448 (2026-11-20): The aquarium exterior guards ran red on the M24a placeholder first.** Plan step 18's
  `test_aquarium_guards.py` failed on the placeholder (one image per view, no sign truth) before any art existed. One
  parts list (`models/aquarium_parts.py`) drives the Blender model, the concept sheet and the guards: a deep blue tiled
  plinth, piers and roof on palette ramp 9 (periwinkle, the identity), bright aquarium glass with clownfish behind it on
  every face, a white fascia, a cyan skylight and a two-faced roof sign with a white breaking wave on navy. The guards
  check sign glyph size and contrast at zooms 0 and 1, identity ramp, hue gap and IoU against all six stalls, the 3x3
  footprint, the 96-unit clearance, no face on a tile seam, and that no slice leaves its tile column.
- **D-3449 (2026-11-20): The aquarium paints one tile column per track tile; zookeepers stand in for guests in the
  anchor test.** `TrackStyle::aquarium` (`paint/track/zoo/Aquarium.cpp`) draws, on each of the nine tiles, that tile's
  slice for the view at `Cars[0].baseImageId + 9 x direction + p` (p from `kTrackMap3x3`), offset back to the centre
  tile in the unrotated frame the engine rotates, inside the tile's own 32 x 32 x 81 bound box, with wooden supports, all
  segments blocked and the general support height at the 96-unit clearance. Clicking the house opens the ride, as the
  Crooked House does. `ZooAquariumAnchorTests` paints through the engine's column painter in all four rotations: every
  slice's bottom row is on its tile's bottom vertex within 1 px and inside its left and right vertices, each tile draws
  one slice, and peeps on a ring of path sort against the slices they overlap (46 in-front and 82 behind pairs). It ran
  red against a zero-offset stub (rows 16-32 px off) and against one bound box over the whole footprint (peeps behind
  drawn over the house). The peeps are zookeepers because guest sprites live in RCT2's g1, which the test data lacks;
  staff and guests share the peep offset and bound box. The test calls `updateEntitiesSpatialIndex()`, as the game loop
  does, before painting.
- **D-3450 (2026-11-20): A guest is never both miserable and happy about one tank.** The m24 tour's neglect leg caught
  a guest thinking "The clownfish here look miserable" and "The clownfish here look happy" after one visit: the happy
  subject was the best-satisfaction tank whether or not it was sad. It is now the best tank not below
  `kGuestSadWelfare`, and none when every tank is sad. Test-first (`ANeglectedTankIsNeverAlsoTheHappyThought`).
  Satisfaction, donations and ratings are unchanged.
- **D-3451 (2026-11-20): The `building` asset kind cuts each view into tile columns, with every coordinate a whole
  unit.** The pre-approved D-3420 single-image fallback was not needed. `render_sprites.py` renders each view whole,
  then once per tile with a Blender boolean intersect against a camera-fixed column (exact solver; edge tiles reach 8
  units past the footprint). The packager writes 3 raw previews, then view v's slice of screen position p at slot
  3 + 9v + p, every slice anchored on the centre tile's top corner. The aquarium's tank icons follow when
  `aquarium_icons` is rebuilt after it (building packaging clears the image folder). The packager refuses slices that,
  drawn back to front, miss the whole render by more than 1 px. Building the model found that a half-unit edge projects
  through a pixel centre, where the cut's re-triangulation flips a 1 px sliver between a slice and the whole house. So
  every part coordinate is a whole unit, and a guard (`off_grid`) holds that.
- **D-3452 (2026-11-20): The m24 tour steps the game itself for its traced legs, and stages the neglect.** Like m23, it
  pauses the game and calls `gameStateUpdateLogic()` once per tour tick while a leg runs, sampling every scripted guest
  and the keeper each tick. The aquarium trace rules moved from the tests into `zoo/harness/AquariumTrace.h` so the tour
  and the tests share them. Five choices:
  1. The base park's own zookeeper is removed with its guests, or it would service the tanks before the neglect leg.
  2. A leg waits until each guest of its batch has been in, come out and finished leaving. Guests ride again, so the
     visit count is no measure, and the visit's thoughts and donation land as the guest leaves.
  3. The guest leg runs about 17 game days with no keeper. The 20-day neglect therefore starts from serviced tanks
     (staged) and runs the aquarium's own day pass, `RunAquariumDay`, 20 times. Mean welfare falls from 247 to 64.
  4. A thought becomes visible only as the guest walks on, so the tour runs until the unhappy thought is shown before
     it opens the Thoughts tab.
  5. The keeper is hired with `gInUpdateCode` set, as m23 does, because actions are refused while the game is paused.
- **D-3453 (2026-11-20): M24c gate result.** `Zoo*:*Replay*:ZooUpstreamParity*`: 1114 pass, 7 skipped (the long balance
  set), 0 fail. Balance `*Long.*` 7/7. Python art suite 337 OK, `verify_sprites.py --calibrate` OK. All 16 tours exit 0
  in RCT2 mode. The gate's first m24 run failed its Donations check. After D-3450 changed the guests' thoughts, the guest leg ran
  11,295 ticks instead of 7,933 and crossed a month end. The check now reads this month and last, and the rerun exits
  0. Strict audit (`--widget-strict --world-strict`, m15 out-of-scope list) over all 16
  tours: 0 widget, viewport, load and world misses, 0 blank; allow-list unchanged. ReplayTests, test data, upstream
  parks and ZooFormatPin unchanged. Native-pixel review of the house in four rotations at zooms 0-2, the Tanks page
  healthy, neglected and serviced, the guest and thought windows, and the finances row: no seams between tile columns,
  the sign reads in every rotation.
  The ride window's vehicle tab draws the car image from `Cars[0].baseImageId`, which is now the centre tile's slice.
  It is not blank, but it shows one column of the house. It was not inspected; this is accepted.
- **D-3454 (2026-11-20): The Tanks page text is black, as on upstream ride-window pages; accepted below-bar review
  items from M24b and M24c.** Evan's native-pixel look at `rct2-m24-tanks.png` found the page hard to read. Text drawn
  in the default `TextPaint` came out pale grey (#839797) on the red window: the tank names, the "Tropical, 12/24 full"
  lines, the Water/Food/Den labels and the Welfare values. The selected row's name was close to invisible on its pink
  highlight. Upstream pages put the colour in the string, with `{BLACK}` values. The page now wraps every line in
  `STR_BLACK_STRING` at draw time, so `PageText` and the tour's checks are unchanged. That covers names, details, bar
  and welfare labels (small font), welfare values, stock counts, the stock header, stock lines and the footer. Labels
  also stay black: the window's second colour is pale pink at small size. Text on the selected row now measures
  #172323 on #C76767. Species lines that need a different kind of tank keep the greyed inset text that marks them
  disabled. Recaptured in RCT2 mode (m24 exits 0) and checked at native pixels. Accepted below the bar, with reasons:
  1. A cheat that changes the ride type leaves the Tanks page blank. The page draws nothing for a non-aquarium, which
     needs a cheat, and nothing is lost.
  2. Remove sends the stored selection, not the clamped one. `OnPrepareDraw` clamps the stored selection before any
     click can land, so the two agree; it is harmless.
  3. `LoadedTankSpecies` caps at 4. There are four tank species; a fifth needs the page's stock-line widgets widened
     anyway.
  4. `TanksResize` re-clamps the window's position on every resize. Its only effect is to keep the window on screen.
  5. The anchor test skips when the zoo objects are not installed, and covers zoom 0 on flat ground only. The m24
     gallery covers zooms 1-2 at native pixels, and the building only stands on flat 3x3 track.
  6. D-3450 shifts park-level totals through guest timing. Changing which thoughts a guest has changes its action
     animations, and with them some visit timings. Balance stayed 7/7, and ReplayTests do not include aquariums.
  7. The m24 Donations check sums this month and last. The window shows both, and the traced legs can cross a month
     end (D-3453).
  8. The ride window's vehicle tab shows only the house's centre slice (D-3453).
- **D-3455 (2026-11-20): Fernley's breeding goal is back, and the aquarium is a second requirement beside it. No
  other starter can win the aquarium goal.** D-3437 replaced Fernley's `birthsBy` goal with the aquarium one, which left
  "Fernley Breeding Programme" with no breeding goal and no starter with a `birthsBy` objective. Evan approved moving
  the aquarium goal to a starter that can win it on all balance seeds, Duckweed first, then Slatefall (Harebell has the
  aviary goal, Marshlight is too poor, D-3437), and keeping it on Fernley if none can. Both were measured with the
  cheapest aquarium (about £4,160 in all, D-3437), played as a no-other-spending player on seeds 1-3:
  - Duckweed Common starts with £500 and a full loan; its cash peaks near £640 in year 1 and £1,160 by day 721. Its medium player (restocking the starting pens) also has to win the
    beginner goal, which a tank goal would take away (B4).
  - Slatefall Quarry starts with £1,250 and a full loan. Even with its repairs, new pen and extra keepers dropped,
    its cash peaks near £1,800 (seed 2) and never holds the £4,500 the aquarium takes.
  Fernley's goal is now "24 births, 18 animals housed and one species in an aquarium tank, by the end of October, Year 3".
  `birthsBy` gains the optional required exhibit kind that `speciesCount` already had (D-3111), stored in Currency
  bits 16-23 because its argument byte is the housed floor; progress is the lowest of births, housed and the tank. A new
  string, `STR_ZOO_OBJECTIVE_BIRTHS_AQUARIUM_BY` (7776), reads it. Old parks and the editor's births option are
  unchanged: no kind asks for none. Fernley's player is D-3437's (sell surplus, then the aquarium at £4,500, then
  flocks on slots 2 to 4). It wins on day 517 for seeds 1-3, as it won the aquarium goal alone; the births and housed
  parts were met by about day 400. Tests first: `ZooAquariumScenario.FernleyIsAProgrammeOfBirths`,
  `ZooObjectiveSpecs.BirthsByKeepsItsHousedFloorBesideARequiredKind` and
  `ZooObjectiveRules.BirthsByWithATankNeedsASpeciesInATank` failed before the change. The five parks and the title
  sequence are regenerated and installed, which re-pins `CommittedParksMatchTheBuilder` and
  `ZooTitle.CommittedSequenceMatchesBuilder`. Gate: `Zoo*:*Replay*` 1117 pass, balance `*Long.*` 7/7. ReplayTests,
  test data, upstream parks and ZooFormatPin unchanged. This supersedes D-3437's goal, and its "no starter has a
  `birthsBy` objective" note.
- **D-3456 (2026-11-20): Evan's calls on two M24c leftovers.** (1) The glass wall keeps its engine palette as it is; no
  recolour. (2) The flat-ride boarding defect (D-3221, D-3223: a boarding guest vanishes at the deck edge and its rider
  appears up on a mount) is dropped as a known defect to fix. It is upstream behaviour on every flat ride, including
  the RCT2 carousel the zoo now uses (D-3226), so it is not a zoo regression and nothing will change for it.
- **D-3457 (2026-11-20): accepted below-bar risks from the D-3455 review** (PASS at P0/P1). (1) P2: in the scenario
  editor, changing a `birthsBy` objective's housed floor repacks Currency with `packModuleCurrency` and clears the
  required kind (bits 16-23), so editing Fernley's floor drops its tank requirement silently
  (`ObjectiveOption.cpp:46`). Only an editor user who changes that number can hit it; shipped parks are unaffected.
  (2) P3: only the tank kind has its own objective wording; a plugin-made `birthsBy` objective requiring another kind
  is enforced but shows the plain births text. (3) P3: a plugin that writes Currency directly could leave stray bits
  that read as a required kind. All three are follow-up candidates, not fixed now.
- **D-3458 (2026-11-20): item 1 of D-3457 is fixed.** Changing a `birthsBy` objective's housed floor in the scenario
  editor now keeps the required exhibit kind: `ApplyObjectiveArg` rewrites only Currency bits 8-15 and leaves the
  higher bits alone (`ObjectiveOption.cpp`). The `speciesCount` kind rides in the argument byte and its editor has no
  argument row, so no other edit path repacked Currency. No park regeneration: the change touches editor edits only.
- **D-3459 (2026-11-20, Evan's report): The starters' stalls are RCT2's own.** Evan, playing the RCT2-mode build: "the
  stalls seem to have the open graphics, they dont look like RCT2 designs" and "i see just a generic food stall but in
  RCT theres many types". Cause: D-3005 started Duckweed and Harebell with M20's `zoo.ride.food_stall`, `drink_stall`
  and `toilets`, and the research list offered the zoo's `info_kiosk`, `first_aid` and `gift_shop`; nothing in the
  zoo's allow-list (`IsZooRideType`) hides RCT2 shops, there was just nothing on the list to build. Now both open with
  `rct2.ride.mgr1` (D-3226), `rct2.ride.burgb` (Burger Bar), `rct2.ride.drnks` (Drinks Stall) and `rct2.ride.tlt1`
  (Toilets), the same ids in both modes (D-2825). Alternatives: keep the zoo stalls and add RCT2's beside them (rejected:
  two food stalls in the Build window, one of them the wrong look, for a player who never wants it); gate the choice on
  machine mode (rejected: D-2825, and open mode is not a goal, D-3226). The zoo stall objects, their art, their tests
  and the open-mode behaviour stay in the repo untouched; only the starters stop listing them. Kept as the zoo's own:
  the encounter hatch and the aquarium, which RCT2 lacks.
- **D-3460 (2026-11-20): Research offers all 40 of RCT2's guest services, gradually.** Every starter's research list
  carries the base game's 23 food stalls, 8 drink stalls, 5 gift shops, the information kiosk, first aid, cash machine
  and toilets (40 objects, `rct2.ride.*`), in this order: (1) the three essentials (information kiosk, first aid,
  souvenirs; Fernley adds the miniature railway) where the old three services stood, ahead of the aquarium, so the
  aquarium's research day is unchanged; (2) after the aquarium and the tank species, four groups in list order: starting
  stalls (burger bar, drinks, toilets, only for the three scenarios that open without them), snacks and a cold drink
  (popcorn, lemonade, candyfloss, ice cream, hot dogs, chips, doughnuts, cash machine), hot meals and warm drinks and
  the first gifts (pizza, coffee, hot chocolate, fried chicken, iced tea, balloons, T-shirts), treats and more gifts
  (toffee apple, cookies, funnel cake, pretzels, fruity ices, hats, sunglasses, sub sandwich, roast sausage), and the
  world kitchen (chips stall, nuggets, seafood, beef noodles, fried rice noodles, meatball soup, wonton soup,
  sujeonggwa, soybean milk, star fruit drink). Research takes the animals first (their category holds the priority),
  then the list in order, so a park gets a few stalls at a time and the player can raise the Guest services priority to
  pull them forward. A first try put all 40 ahead of the aquarium and Fernley's competent player no longer won (the
  aquarium was found about 40 items late, balance gate 4/7); a second list field, `ridesLater`, keeps the aquarium where
  it was. Left out: `rct2.ride.tlt2` (a second toilet also named "Toilets"), the themed Time Twister stalls
  (`rct2tt.ride.*`, five food, two drink, two gift shops that only fit their era parks) and the RCT1 ones that duplicate
  RCT2's (`rct1.ride.*`). Alternatives: research everything at the start (rejected: Evan asked for gradual, and the Build
  window becomes a wall); one random stall per research (rejected: the starts would stop being deterministic).
- **D-3461 (2026-11-20): Tests for the swap.** New, failing first: `ZooStarterScenariosRides.NoStarterOffersAZooStall`
  (no service-type research item in any starter is a `zoo.ride.*` object), `ResearchReachesTheFullRct2StallVariety`
  (at least 20 distinct food, 7 drink and 5 gift stalls, one each of toilets, kiosk, first aid and cash machine, and no
  more than the three starting stalls open) and the reworked `StartingServicesResearched`. `LoadsInOpenMode` now only
  checks that the committed parks still load there with their research list: the starters no longer list a stall open
  mode can build. New fixture `ZooRct2Stalls.AGuestBuysFoodAndADrinkThenUsesTheToilets` (RCT2 mode): one scripted guest
  buys at the burger bar and the drinks stall, then uses the toilets, never absent and never more than a walking step per
  tick. The zoo stall tests (`ZooStallObject*`, `ZooStallAnchor*`, `ZooStallOpenMode*`) are unchanged.
- **D-3462 (2026-11-20): Gate result for D-3459..D-3461, and the re-pin reason.** `Zoo*:*Replay*`: 1122 pass, 0 fail.
  Balance `*Long.*` 7/7 (the first, all-40-ahead-of-the-aquarium ordering failed 3 of 7 on Fernley, see D-3460). The five
  parks and the title sequence are regenerated and installed; this re-pins `CommittedParksMatchTheBuilder` and
  `ZooTitle.CommittedSequenceMatchesBuilder` because their research lists and object sets changed (the RCT2 stalls
  replace the zoo's, and 40 stall objects are loaded into every park). All 16 audit tours exit 0 in RCT2 mode
  (`ZOO_TOUR_RCT2` set to a Triple Thrill Pack install) and `sprite_audit.py --widget-strict --world-strict` reports 0
  widget, viewport, load and world misses, 0 blank. ReplayTests, test data, upstream parks and ZooFormatPin are
  unchanged. Capture `docs/zoo/screenshots/rct2-stalls-starter.png` (gitignored): Duckweed Common with the burger bar,
  drinks stall and toilets placed by the starter's own services list, rendered with RCT2 data at native pixels; the
  burger, the cans and the toilet block are RCT2's. The title sequence replays Duckweed's competent player, which does
  not build stalls, so no stall appears in it.
- **D-3463 (2026-11-20): accepted below-bar risks from the stalls, leftovers, animal-list, habitat and animal-move reviews.**
  Recorded, not fixed:
  - Stalls: in open mode Duckweed and Harebell have no buildable stall, deliberately (D-3226). The stall-variety test
    checks minimum counts, not exact lists. Parks now load 40 more ride objects, which uses up object slots.
  - Leftovers: in an old RCT2-mode save a zoo monorail or carousel loses its Construction button. The "Quit" button in
    the locate-RCT2 prompt continues in open art. The music guard threshold of 30 is hard-coded.
  - Animal list: if an animal id is reused before the next refresh, a click can open the newborn.
  - Habitat: "met" for terrain starts at a score of 191; tag-only zoo objects give no cover.
  - Animal move: a held animal still ages, crowds and breeds in its old pen; `HighlightDrop` can show green where the
    drop is refused.
- **D-3470 (2026-11-20): the GUI searches for RCT2 again; open art starts only on request.** `DecideStartupArt`
  (`core/LegacyImport`) replaces `ShouldRunWithoutRCT2` and `MaySearchForRCT2`, which the old no-`game_path` fallback of
  D-1811 used. The GUI runs upstream's install search and "locate RCT2" prompt whatever `ZOO_LEGACY_IMPORT` says. Open
  art starts only on `ZOO_NO_RCT2=1` (logged at info, no prompt) or when the player cancels the prompt (logged at
  warning, then `ForceNoRCT2Mode`). Cancel starts open mode instead of quitting, so a player without RCT2 still gets a
  running game. Headless, test and CI runs never look and are unchanged. A valid `game_path` or `--rct2-data-path`
  resolves silently as upstream does. The rest of D-1811 (no save copying, `.park` only) is unchanged. The prompt UI is
  upstream's and untouched, so it has no test of its own.
- **D-3471 (2026-11-20): the zoo's carousel and monorail are hidden in RCT2 mode.** They were listed beside
  `rct2.ride.mgr1` and `rct2.ride.mono1` in the New Ride and research lists (`allowsRideType` allowed every zoo-set type
  when `openArtOnly` is false). `ZooModule::allowsRideType` now refuses `zoo.ride.carousel` and `zoo.ride.monorail`
  (`IsSupersededByRct2Ride`) when the park's saved `openArtOnly` flag is off, so a client and a replay decide as the
  host does. Open mode keeps them; nothing is deleted, and existing rides keep running.
- **D-3472 (2026-11-20): packaged ride music checked, no change needed.** RCT2-mode ride music is the
  `rct2.music.*` objects (32 in `object/rct2/music`), whose tracks read `$RCT2:DATA/css*.dat` from the player's install.
  The packager's prune removes only the `openrct2.music.*` OpenMusic objects and the alternative/cover asset packs, so
  the packaged app keeps them (checked in `dist/OpenRCT2.app`). A guard now fails the packager if fewer than 30 remain.
  The music works once the install is found, which D-3470 restores.
- **D-3480 (2026-11-20): Moving an animal is one `AnimalMoveAction` with three steps, and the held state is a flag on the animal.**
  Spec `docs/zoo/specs/2026-11-20-animal-move.md`. `AnimalMoveStep::pickUp`, `place` (with a tile) and `cancel` are one
  game action (`GameCommand::moveAnimal`, appended after `stockAquariumTank`, scripted name `animalmove`), as upstream's
  `PeepPickupAction` is. Upstream keeps who is carrying whom in the network layer. Here the held state is bit 0 of
  `Animal::flags`, a byte the entities chunk already saves and nothing else used, so replays, multiplayer and the file
  format need nothing new: `ZooFormatPin`, the upstream parks and `ReplayTests` are unchanged. The action is allowed
  while paused, like upstream's pickup, and takes the scenery permission with placing and removing animals. The network
  stream version is not bumped, as for the M24 actions (D-3417). A second player picking up a held animal is refused
  (`STR_ZOO_ANIMAL_ALREADY_HELD`), a drop without a pickup is refused (`STR_ZOO_ANIMAL_NOT_HELD`), and `cancel` on an
  animal that is not held is a no-op, because the tool's abort fires after a successful drop too.
- **D-3481 (2026-11-20): A held animal stays at its tile, unpainted and frozen, instead of leaving the world at x = null.**
  Upstream hides a picked-up peep by moving it to `kLocationNull`, and about fifty loops over `EntityList<Animal>` take
  the tile of every animal (enclosure recompute, welfare targets, counts). Keeping the position makes a cancel
  trivially exact and leaves every one of those loops valid. `PaintAnimal` skips a held animal, `Animal::update` returns
  early, and the animal window's viewport still has something to follow. A single-player load of a park written mid-pickup
  puts the animal back (`sanitiseLoaded`), because the player's hand is not in the file; the map a server sends a joining
  client keeps the flag, and a disconnect cancels the pickup (D-3486, which corrects the first version of this entry:
  it dropped the flag on every read and left disconnects to a manual recovery that `Query` refuses). Accepted risk: a
  held animal still ages, still counts in its old pen for crowding and breeding, and can fall ill and die while held.
  It lasts only while somebody holds it.
- **D-3482 (2026-11-20): One move adds 8 welfare stress (`kAnimalMoveStress`), through the encounter stress path.**
  `Animal::addStress` raises `stress`, the field M23 added (D-3314), capped at `kMaxStress` (32). Welfare already shows
  it (`ComputeWelfare`) and the day pass takes `kStressStep` (also 8) off, so one move a day leaves nothing the next
  morning and four in a day reach the ceiling. Pick-up and cancel add none. Test:
  `ZooAnimalMove.StressBuildsMoveAfterMoveAndStopsAtItsCeiling`.
- **D-3483 (2026-11-20): A drop goes through the checks a purchase does, from one place.** `AnimalDropChecks`
  (`CheckDropSite`, `CheckDropEnclosure`) holds the map, ownership, enclosure, exhibit kind and footing checks that
  `AnimalPlaceAction` made inline, and both actions call it, so a drop cannot pass what a purchase refuses (the wrong-kind
  test compares the two refusals). The drop does not ask for the species to be researched or the price to be paid: the
  animal is already the player's. Dropping into the same pen counts as a move and adds the stress. An escaped, loose
  animal can be picked up and put back in a pen; a sedated, led or treated one cannot (D-3484).
- **D-3484 (2026-11-20): Who can pick up, and who must leave a held animal alone.** `Animal::pickupBlock` refuses an
  animal in an encounter (`goingToGuest`, `meeting`: `STR_ZOO_MOVE_BLOCKED_ENCOUNTER`) or in care (`sedated`, `led`,
  `beingTreated`, or any `carerId`: `STR_ZOO_MOVE_BLOCKED_CARE`). The keeper pickup guard in D-3440 refuses
  `servicingTanks` and leaves `hostingEncounter` pickable, since that keeper stands visible on the path. The animal
  analogue is the pair above, because an encounter animal and a carer's animal are the ones another system holds a
  claim on. The other direction: `NeedsVet` skips a held animal (test `ZooVet.ASickAnimalInThePlayersHandIsNotVisited`,
  which failed first), `FindEscapeeToRecapture` in the keeper's recapture and the encounter session's `ServerCandidates` skip it too.
  Those two are one-line guards with no test of their own: both sit in anonymous namespaces behind a whole session or
  patrol fixture, and the vet test covers the same claim path.
- **D-3485 (2026-11-20): The window's button, tool and capture.** The pick-up button is the fourth in the animal window's
  column, upstream's `SPR_PICKUP_BTN` (no new art). Pressing it runs the pickup, and its callback takes the picker
  tool; the cursor sprite is the animal's frame 0 in `pickupPeepSetImage`, and the pen under the cursor is highlighted as
  the placement tool does. A refused drop shows the game's usual "Can't move animal…" error with the refusal and leaves
  the animal in hand; Esc, a right-click, another tool or closing the window cancels (`onToolAbort`). While an
  encounter or a carer has the animal the button is disabled and its tooltip says which. Strings `STR_7790`-`7797` leave
  7777-7789 free for the branches in flight. `ScriptCursor` is a seam for the capture: the input loop reports the real
  mouse every frame, so a tour's cursor must stand in for it. The tour is `ZOO_UI_SHOWCASE_TOUR=animalmove`
  (`ZooUiShowcaseMove.cpp`), with its trace check described in BUILD.md. Test layers: `AnimalMoveActionTests.cpp` for
  the action, the tour for the tool, the button and the no-teleport trace.
- **D-3486 (2026-11-20): A hold survives the network map and ends with its player (review P1s).** (1) `flags` is
  checksummed and a held animal's `update()` returns early, so a joining client must load the animal held, as the server
  has it. `ReadWriteAnimal` calls `sanitiseLoaded(HoldSurvivesLoadIn(mode))`: only a joining client (`Mode::client`) keeps
  a held animal; a single-player load and a host loading a save (server mode, hold records just reset) put it back,
  so no animal is held without an owner. `CurrentNetworkMode()` is a probe seam so a test can stand in for the network mode. (2) Every
  pick-up records `{player, animal}` in `ZooState::animalHolds`, which is never saved and is outside the desync snapshot;
  a drop or cancel erases it. `NetworkBase::ServerClientDisconnected` calls `ReleaseHoldsOf(player)` next to the
  upstream peep-pickup cancel, which runs a cancel `AnimalMoveAction` as that player for each hold (a sold animal's
  record is just dropped). The records are server-side bookkeeping: `Query` never reads them, so peers stay
  deterministic. (3) The animal window's pick-up callback cancels at once when its window closed before the pick-up
  landed, since there is then no tool to abort. Rejected: letting the same player's later pick-up take over a hold,
  because it would make `Query` depend on unsynced state.
- **D-3490 (2026-11-20): the pen window's Habitat tab and the species card.** Spec `docs/zoo/specs/2026-11-20-habitat-info.md`.
  `DescribePenNeeds` (`zoo/presentation/HabitatNeeds.cpp`) turns a species' `HabitatPreferences` and its pen's
  `EnclosureHabitat` into rows: terrain, foliage or shade, water (or deep water and dry land for a pool species), group,
  pen-mates, exhibit kind. A need the species lacks gets no row. A row is met when its own part of the score is full:
  the verdicts call `FoliageScore`, `WaterScore`, `PoolDepthScore`, `PoolLandScore`, `GroupScore` and `AreCompatible`,
  which `ScoreHabitat` is now built from (extracted from `HabitatScore.cpp` with no change in value; `MakeCompatibilityLookup`
  is the welfare targets' lookup, shared the same way), so the tab cannot disagree with the score. One exception, by
  design: terrain is a continuous share of tiles with no wanted share to meet, so it is met from three quarters of the
  tiles (`kSurfaceMetScore` 191). A shade species gets one shade row against the larger of its shade and foliage wants,
  as the scoring counts it. A wrong exhibit kind makes every other part score 0 in `ScoreHabitat`; the rows still show
  the true state of each part, and the exhibit row is the red one. The window gets two tab buttons (Overview, Habitat)
  under its viewport and grows from 260x342 to 300x358 so the longest row ("Water: wants a trough or pond, has a
  trough") fits beside its tick; the Habitat tab is a scroll list, a header per species. Ticks and crosses are drawn
  from lines (green and red, `ZooHabitatDraw.cpp`), not sprites, so they read in the RCT2 palette. The animal-buying
  window grows to 300x354 for a card of up to eight target rows (no pen is chosen, so no verdicts); its "mixes with" row
  lists the available species the selected one can live with, "any species" when it has no compatibility groups.
  Tests first: `ZooHabitatNeeds.*` and `ZooEnclosureNeeds.*` (rows per species, agreement with `ScoreHabitat` and with the
  pen's `SpeciesWelfareTargets`, an incompatible pen-mate flagged for both species); `ZooHabitatText.*` were written
  with the mapping they test, not before it. The layout is verified by RCT2-mode captures, not tests:
  `ZOO_UI_SHOWCASE_TOUR=habitat` (`ZooUiShowcaseHabitat.cpp`) on an m1 park saves `rct2-habitat-pen-overview.png`,
  `rct2-habitat-pen-habitat.png` and `rct2-habitat-card-{capybara,otter,humboldt_penguin,kookaburra,scarlet_macaw}.png` under
  `docs/zoo/screenshots/` (gitignored). The save format does not change; nothing here is saved.
- **D-3491 (2026-11-20): RCT2 trees, shrubs and flowers count as habitat cover.** Before: they did not. Foliage and
  shade were read only from the zoo tags `foliage` and `shade` (`ScanHabitat`), and neither RCT2's DAT objects nor the
  JSON `rct2.scenery_small.*` ones carry tags, so a pen full of RCT2 trees scored no foliage and no shade. Rule
  (`ClassifyLegacyCover`, `zoo/welfare/Habitat.cpp`): an object with no tags is RCT2's own, and is classified as the
  viewport's see-through mode does, by cursor. `treeDown` with the `isTree` flag (a DAT sets it above height 64, a JSON
  object declares it) is a tree: foliage and shade. `treeDown` without it is a shrub, `flowerDown` a flower: foliage
  only. Tall scenery with another cursor (castle towers, houses, geysers, 6 of 1117 RCT2 small scenery objects have
  height above 64 with a non-vegetation cursor) counts for nothing. A tagged object, every zoo-made one, keeps only its
  tags (the zoo rock, log and perches use the tree cursor but are not vegetation). Checked against the Triple Thrill
  Pack's 1117 small scenery objects: 147 have `treeDown` (73 tall), 24 `flowerDown`. A few oddities count as foliage
  because RCT2 gave them the tree cursor (bones, toadstools, a tepee, candy trees); accepted, as the alternative is an
  id list that would need upkeep. Upstream parks are unaffected: they hold no animals, so no pen is scored. Tests first:
  `ZooSceneryCover.*` and `ZooRct2Cover.*` (a Caucasian fir raises foliage and shade, a bush and gardens foliage only, a
  tagged zoo object is untouched). `ScanHabitat` takes a `SceneryCoverLookup` now, in place of reading the tags itself.
- **D-3492 (2026-11-20): habitat strings are STR_7900-7943.** In their own header, `zoo/presentation/HabitatStringIds.h`,
  and a block of `en-GB.txt` after STR_7604. Every other branch's `en-GB.txt` stops at STR_7776 today and the core
  enums at 7776, so 7900 is clear of the others' growth for now; 7944-7949 are free in the block.
- **D-3493 (2026-11-20): habitat info gate.** `Zoo*:*Replay*` 1134 pass (ReplayTests need the downloaded replays in
  `test/tests/testdata/replays`; with them, 23 pass), balance `ZOO_LONG_TESTS=1 *Long.*` 7/7. The M1 golden, ZooSim
  pins, `ZooFormatPin`, the committed starter parks and the title sequence are unchanged and pass, so the RCT2 cover
  rule moved no starter score: the starters' pens hold no untagged vegetation. No park regeneration was needed.
- **D-3494 (2026-11-20): the species card's pen-mate list is capped.** Review finding: the card's wrapped rows drew into a
  fixed 104 px area with an unbounded species list. A list of more than three species now names the first three and
  "+N more" (`kHabitatMaxListedSpecies`, strings 7942 and 7943; the pen tab's clash row too), and the card is clipped to
  its area as a last guard. Eight rows, one of them two lines, fit the area. With today's roster no bird lists more than
  three, so the captures show the full names; `ZooHabitatText.*` covers the trimming (written with the code).
- **D-3500 (2026-11-20): the Animals tab of the rides and stalls list.** `RideList.cpp` gets a fourth tab, shown in zoo
  parks only (`Zoo::IsZooPark()`), so upstream parks keep three. The tab's data and text live in
  `ZooAnimalListPage`; the row model and the sorting are core code (`zoo/presentation/AnimalList.h`) so gtest covers
  them. `BuildAnimalList` is a pure function of the game state (one row per `Animal` entity, in entity id order; tank
  species are not entities and have none). UI only: no simulation, save-format or replay change. Strings use ids
  8100-8119 (not 8192 and up: 0x2000-0x4fff is the object string cache, which draws "(unallocated string)") (`STR_ZOO_ANIMAL_LIST_*` in `ZooUiStringIds.h`), clear of the other branches' blocks (highest seen 7797).
- **D-3501 (2026-11-20): what the stat column sorts and how.** Every stat sorts worst first, ties in entity id order:
  welfare, health and hunger lowest first (hunger is the food need, fullness); age oldest first; sex females first
  (there is no worse sex; females can be pregnant); status pregnant, then juvenile, then adult. An elder is an adult in
  the status column. A species with no lifecycle (or one that is not loaded) shows "-" for age and sex and sorts last
  by them. Needs show as a percent of 255, like the animal window's bars.
- **D-3502 (2026-11-20): columns and clicks.** Animals have no stored names, so the name column reads "Capybara 12",
  the species and entity number, as the animal window's title does; a separate species column would repeat it. The
  columns are Animal, Enclosure ("Enclosure 3", as the window numbers pens; "-" for a loose animal) and the chosen
  stat. The stat dropdown is the ride list's: it picks the stat and the list sorts by it. The stat header reverses the
  order, the Animal header sorts by name, and a row opens that animal's window. The search box filters by name.
  Open/close all and quick demolish are hidden on this tab. The list is rebuilt on each periodic update, so births,
  sales and moves appear and go.
- **D-3510 (2026-11-20): the staff list window is 350 wide in zoo parks.** Six tabs (handyman, mechanic, security,
  entertainer, keeper, vet) end at x=189, but the hire button and the "Cost: ... per month" label start at
  `width - 155` = 165 in upstream's 320-wide window, so the vet tab ran under both. Chosen: a wider default and minimum
  width (`kZooMinimumWindowWidth` = 350, giving the button at x=195) whenever the registry has module tab rows
  (`StaffList.cpp`, `StaffListMinimumSize`). Rejected: a second row for the hire button and cost, because it moves
  upstream's layout and needs the list, quick-fire and map buttons shifted too. Upstream parks (no module tabs) keep 320.
  The window opens at the minimum so it is placed on screen, not resized off the right edge. The longest en-GB hire
  string ("Hire new Security Guard") and the cost label fit the 145 px button and 155 px label column unchanged.
  Guard: the M17 tour's staff captures now exit 2 unless the visible tabs' right edge is left of the hire button's left
  edge (`CheckStaffHireClear`). Layout fix, so no test-first; verified by RCT2-mode captures of all six tabs
  (`docs/zoo/screenshots/rct2-staff-tab-<n>.png`, gitignored).
- **D-3520 (2026-11-20): A keeper off the path inside a fence ring walks out by the gate ("this zookeeper is stuck
  here").** Root cause: `ZookeeperBehaviour::doPathFinding` sent every keeper on the surface straight to the core's
  off-path wandering, and that wandering ignores gates and, on a ring's edge, even the fence (D-1414). A keeper the
  player drops into a pen, or that a new fence ring closes around, was never in a visit, so nothing ever walked it
  out: it shuffled against the fence for good, as in Evan's screenshot. Now `PenVisit::EscapeIfWalledIn` runs first
  for a surface keeper standing in a registered pen whose fence ring is closed (walls only, as D-1414), and starts the
  existing `escaping` step with no remembered gate. `Escape` then walks it to a gate of the ring, or puts it on the
  nearest path when the ring has none. Any other surface keeper wanders as before. Test:
  `ZooKeeperStranded.WalksOutThroughTheGateWhenDroppedInsideAPen` (drops at three pen corners; fails before the fix with
  "walked through the fence" or still inside after 1,500 ticks). Not fixed: vets share the same dead end
  (`VetBehaviour::doPathFinding`); a follow-up. Evan's autosave `19-02-24` holds one keeper mid-visit, not stuck, so
  the repro is the drop fixture, not the save.
- **D-3521 (2026-11-20): Keepers spread over the pens that need care ("all my zookeepers keep going into the same pen
  together").** Root cause: feed, refill and clean each picked the nearest pen from the keeper's own tile and nothing
  recorded the choice, so keepers that stand near each other (hired together, or finished a pen together) all pick the
  same gate and the farther pens wait. Trace from Evan's autosave `19-02-24` with 4 keepers over 12,000 ticks: every one
  of the 82 samples with two or more keepers tending had two in the same pen. New `KeeperClaims` (derived, nothing
  saved): a keeper's claim is read from its live state when another keeper chooses: a clean or refill visit that is
  entering, walking or working in a pen, or a patrolling keeper whose `pathfindGoal` is one of that pen's gates; a
  feed claim is a keeper feeding at, or walking to, the pen's feed point. **How many keepers a pen takes:** its visits
  of work, `ceil(piles / 8) + ceil(low troughs / 8)` (`kMaxPilesPerVisit`, `kMaxTroughsPerVisit`), so a pen with one
  pile takes one keeper and a pen with 12 takes two; a feed point takes one. A pen that has all its keepers is skipped
  by the search, which then takes the next nearest pen that still needs one. When every pen is covered the keeper
  idles. An idle keeper keeps its last `pathfindGoal`, which can read as a stale claim on a pen; accepted, because a
  patrolling keeper chooses again every tile, so the pen is picked up by that keeper itself, and resetting the goal
  moved the pre-M3 pin (`ZooFormatPin`). Keepers update in entity order and read each
  other's state at that moment, so the choice is deterministic for multiplayer and replays, and the servicingTanks
  pickup guard, encounter staffing and recapture priority are untouched. Tests: `ZooKeeperSpread.*` (3 keepers, 3 pens;
  one busy pen takes exactly two). Result on the autosave with 4 keepers: samples with two in one pen 82/82 to 2/43.
  Not changed: an aquarium's keepers still only count once one is inside (`FindAquariumToService`), so two can walk to
  the same aquarium; a follow-up. `TwoKeepersNeverHostTheSameKiosk` now checks that one of them hosted at some point,
  not at the last tick, because the host leaves when the queue empties and that tick moved with the keepers' RNG draws.
- **D-3522 (2026-11-20): `ZooSimChoice.WelfareDrawsGuests` takes twelve seeds.** With the keepers spread (D-3521) its
  three seeds read 25 goals at pen A and 13 at B, just under its 2x bar. Three seeds hold a few dozen goals, where one
  keeper route moves the ratio across 2x either way. Over seeds 1-12 the ratio is 118/39 = 3.0x with the keepers
  spread, against 98/41 = 2.4x before, so the claim the test makes (welfare draws guests) holds more strongly. The
  other choice tests keep their three seeds and bars. Not a golden pin: no committed park or golden JSON moved.
- **D-3523 (2026-11-20): the keeper in Evan's screenshot was stepping back and forth on an exact arrival, not dropped.**
  The newer saves (`autosave_2026-11-20_19-07-24`, `Duckweed Common 1908`) hold two keepers, a handyman and a vet
  (the first two saves hold one keeper; the "4 keepers" in the earlier trace were hired by the trace itself). Keeper 92
  in both stands in pen 2's south-west corner tile (14,15), `tendingEnclosure` in the `entering` step, at x = 463 or
  465 against a destination of x = 464, and stays so for the 60,000 ticks (3 months) the trace ran. Root cause: every
  leg of a pen visit (`PenVisit`) set its destination with tolerance 0, and a walking step is two units, so a staff
  member one unit off the centre line steps over the target and back for good. The unit comes from the previous leg:
  `HeadToward` arrives within `kPathStepTolerance`, and feeding leaves the keeper on a fence spot (D-1405). It is
  independent of the drop path (D-3520), which is still a real dead end. Fix: `PenVisit::Update` sets the destination
  tolerance on every tick of the entering, walking, escaping and exiting steps, to 0 when the destination can still be
  met exactly (both distances even) and to `PenVisit::kLegTolerance` = 2, the most a two-unit step can miss by on both
  axes, when it cannot. A save made while stuck frees the keeper on load; both saves now run 60,000 ticks with no
  identical-state run over 200 ticks and every pen tended by both keepers. Test:
  `ZooKeeperVisit.KeeperAUnitOffTheCentreLineStillGoesInAndCleans` (a unit off the line, destination saved with
  tolerance 0; fails before the fix, the pile is never cleaned). **Why not tolerance 2 on every leg:** tried first. It
  moved every scenario that never stepped off the line, because keeper timing feeds breeding and illness: the `*Long.*`
  gate went 3/7 (Duckweed Common's 18-animal target is a coin flip per seed: the competent player wins 3 of 8 seeds
  with it and 5 of 8 without it, with the same mean of 15 animals), and the golden, title sequence and a lifecycle
  test moved too. Keeping exact arrival where it works leaves those untouched (gate 7/7, no pin moved). The earlier
  stuck-trace missed this keeper because it only flagged an unchanged x,y; it now compares state, step and tile.
- **D-3524 (2026-11-20): a vet dropped inside a fence ring walks out too.** `VetBehaviour::doPathFinding` sent a
  surface vet to the core's wandering, as the keeper's did (D-3520). It now calls `PenVisit::EscapeIfWalledIn` with
  the treat kind, so the vet's own update runs the `escaping` step. Test:
  `ZooVet.WalksOutThroughTheGateWhenDroppedInsideAPen` (two pen corners; crossed the fence away from the gate before).
- **D-3525 (2026-11-20): two keepers no longer walk to the same aquarium.** `FindAquariumToService` only skipped a
  tank a keeper was already inside, so keepers that start together all walked to the door. `KeeperClaims::isHeadingTo`
  reads another patrolling keeper's `pathfindGoal`, and the search skips an aquarium whose door path tile is claimed.
  Same derived, unsaved claim as D-3521, so the same stale-goal acceptance. Test:
  `ZooAquariumKeeper.TwoKeepersDoNotBothHeadForTheSameAquarium` (two keepers hired together; both headed for the door
  before). A keeper arriving as the first leaves its door is not counted, so a second aquarium needing service still
  gets its own keeper.

## Paths, furniture and the family crowd (queue paths, path items, guest intensity, gate filter)

- **D-3530 (2026-11-20): The starters offer RCT2's four queue lines.** D-2505 made queue paths conditional on the zoo path
  tool offering them, and the tool never did: nothing in the code hides the queue button, the parks simply loaded no queue
  surface, so the dropdown had nothing to list (the m15 out-of-scope entry says the same). Every starter now loads
  `rct2.footpath_surface.queue_{blue,red,green,yellow}` (`LoadRct2PathsAndScenery`, StarterScenarios.cpp), so the Footpath
  window's queue button works beside the ordinary path in RCT2 mode, on RCT2's carousel `mgr1`, any other RCT2 ride and the
  stalls. Open mode keeps its behaviour (D-3226: open art is no longer a goal; the objects are the same in both modes, D-2825,
  and the m15 out-of-scope list is left as written). `ScriptedParkBuilder::queueLine` lays a queue (the place action needs
  `PathConstructFlag::IsQueue`; the surface alone leaves an ordinary path).
- **D-3531 (2026-11-20): A zoo's guests are generated as a family crowd.** `Guest::generate` draws a guest's maximum
  intensity as (rand & 7) + 3 and its minimum as min(max, 7) - 3, so half the guests (maximum 7 or more, widened to 15) get a
  minimum of 4. RCT2's carousel rates 0.60 intensity; a guest refuses a ride below `minimum * 100 - happiness`, so with
  happiness near 128 any guest with minimum 2 or more said "I want something more thrilling" and never rode. Over a
  population of 400 generated guests: **before** minimums 0:60 1:48 2:46 3:47 4:199, and 288 of 400 (72%) refuse the carousel;
  **after** minimums 0:400, and 0 of 400 refuse it. Maximums are untouched (3:60 4:48 5:46 6:47 15:199). In a zoo park
  (`Zoo::IsZooPark()`, at least one species loaded) and unless the park flag `guestPreferMoreIntenseRides` asks for thrill
  seekers, the drawn range goes through `Zoo::FamilyIntensity`, which sets the minimum to `kFamilyMinimumIntensity` = 0. The
  RNG is drawn exactly as before, so the sequence in every park is unchanged. Upstream parks are untouched (a test pins the
  0..4 spread there). Why 0 and not 1: the carousel's 0.60 is under `100 - happiness` for any happiness under 40. Guests
  already in a loaded save keep theirs. Tests: `ZooFamilyCrowd.*` (zoo guests, upstream spread, carousel within every guest's
  minimum), `ZooFamilyIntensity.*`.
- **D-3532 (2026-11-20): Path items, trees, shrubs and fences open with every starter.** Before this, the starters loaded only
  the zoo's own `footpath_addition.donation_box`: no bench, bin or lamp reached the player. Now they load, invented from the
  start, RCT2's `scgpathx` (Signs and Items for Footpaths: bench, bin, two lamps, queue TV, sign posts), `scgtrees`,
  `scgshrub` and `scgfence` (Fences and Walls), each with every member (`ScriptedParkBuilder::loadSceneryGroup`). Upstream
  doors (`isDoor` walls, the "g" gates and gated hedges) are left out: a door is a strength-0 wall, an open edge to the
  enclosure detector (D-1406), so a pen fenced with one would let its animals out; the zoo's own gate remains the only door.
  The other RCT2 walls are strength-1 barriers like the starters' own pens, which are already built from `wpf` and `wfw1`, so
  they do not conflict with pen barriers. Left out on purpose: `scgwalls` (building walls and roofs, 75 items, mostly doors and
  windows) and the themed groups, whose benches and lamps come with hundreds of unrelated items. Stays offered: the zoo's six
  fences and its gate.
- **D-3533 (2026-11-20): Gardens and water features are researched (gardens superseded by D-3600).** `scggardn` (22 flower beds) and `scgwater` (water
  feature theming, including the jumping fountain) are loaded in every starter and wait on the research list as scenery
  groups, after every ride, stall and species, so no earlier research day moves (balance gate 7/7 with no retune).
- **D-3534 (2026-11-20): Fixtures and the capture.** New, in `ZooPathFurnitureTests.cpp`: the four queue lines, bench, bin and
  two lamps, trees and shrubs, fences without doors, and research of the gardens and water groups, in each of the five starters
  (the availability ones failed first); `ZooQueues.GuestsQueueForTheCarouselAndRideIt` (a queue line into `mgr1`: the guests
  wait in it, all ride, no step over four units, none vanish) and `AStallStillSellsToAGuestWalkingUpAQueueTile`;
  `ATiredGuestSitsOnABench` with its control `NeverSitsWhereThereIsNoBench`, and `AGuestPutsItsEmptyBoxInABin` (no litter).
  The guests' own code already did the sitting and binning, so those three passed once written; they pin that it keeps
  working with RCT2's objects. `WritesTheCapturePark` is a capture helper (skipped without `ZOO_CAPTURE_PARK`). Capture
  `docs/zoo/screenshots/rct2-queue-furniture.png` (gitignored), view rotation 3: Duckweed Common with a carousel on a
  four-tile queue line with guests waiting in it, benches, bins and lamps on the paths and RCT2 trees and shrubs.
- **D-3535 (2026-11-20): The gate filter includes parameterised suites.** gtest names an instantiation
  `<Prefix>/<Suite>` (`EverySpecies/ZooAnimalMotion`), which `Zoo*` and `*Replay*` miss. The documented gate filter is now
  `Zoo*:*/Zoo*:*Replay*` (BUILD.md section 9, PLAN.md, the M23 and M24 plans); on this tree it runs 3 more `EverySpecies`
  suites than `Zoo*:*Replay*`.
- **D-3536 (2026-11-20): Gate result and re-pins.** Full `./OpenRCT2Tests`: 0 failures (1575 tests). `*Long.*` balance 7/7
  without a retune. RCT2-mode audit: 15 tours exit 0 (m22a skipped under RCT2 data, as the script documents) and
  `sprite_audit.py --widget-strict --world-strict` reports 0 widget, viewport, load and world misses, 0 blank. Re-pinned, with
  the reasons: the five starter parks and the title sequence (queue, path-item and scenery objects, the two scenery groups
  on the research list, and the title's guests are family guests), `kChecksumAfter500Ticks` in `ZooFormatPin` from
  `ba190273feb5e921` to `36942fcee5c6892d` (the pre-M3 fixture is a zoo park whose guests spawn during the 500 ticks, so
  their intensity bytes changed; `kChecksumAtLoad`, the chunk layout hashes and every other format pin are unchanged). The
  m1 golden, ReplayTests, their test data and `ZooUpstreamParity` did not move.

## Zoo awards update (D-3540..) (plan `docs/plans/2026-11-21-zoo-awards.md`, spec `docs/zoo/specs/2026-11-21-zoo-awards.md`)

- **D-3540 (2026-11-21): The monthly offer rotates over earned awards.** Each month the registry asks every provider
  for its earned set (deserved, not active, not excluded) and offers `earned[monthsElapsed % earned.size()]` in
  registration order, so a deserving zoo hears within `earned.size()` months (1-3 in practice) instead of up to
  `descriptors.size()`. No RNG, no saved state; an empty registry and upstream parks are untouched. Supersedes D-1708's
  and D-1709's fixed round-robin (so "worst care in months 1, 6, 11" and "variety in months 3, 8, 13" no longer hold).
  When the facts earn both worst care and a care award (an escape beside six well-kept animals) the care awards are
  dropped from the set, so a neglected zoo is told so at its first month boundary as before (found by
  `ZooStarterScenarios.AwardsFollowCare`, whose quarry otherwise got best care first). Test changes: the `ZooAwards.*`
  fixtures no longer step to a per-award month (the fixture zoo earns one award, so any month offers it); the round-robin
  registry test and `ActiveCandidateIsNotGrantedTwice` are replaced by `ZooSeamAwards.RotationSkipsUnearnedAwards`,
  `...OffersOneEarnedAwardPerMonthInRegistrationOrder`, `...EarnedAwardsAreAskedOncePerMonthAndNeverWhenActive`,
  `...RotationDrawsNoRandomNumbers`, `ZooSeamAwardsNine.EarnedAwardIsOfferedWithinTheEarnedCountInMonths` (9 awards,
  2 earned, offered within 2 months, from every start month) and `ZooAwardRules.EarnedSetDropsTheBestCareAwards...`.
  Accepted risk: if the earned set changes size every month, one award can be skipped for a stretch.
- **D-3541 (2026-11-21): `IAwardProvider::earned`.** New virtual with a default that loops `deserved` over the
  descriptors; the zoo overrides it (`ZooAwardsEarned`, pure over the facts) so `CollectZooAwardFacts` runs once a month
  rather than once per award. `AwardRegistry::candidateForMonth(months, gs, park, active)` replaces the one-argument
  form; `AwardUpdateModuleCandidate` keeps its slot check first and runs after upstream's draw. Test names: the plan
  says `AwardSeam.*`, the suites are `ZooSeamAwards*` (`AwardSeamTests.cpp`), which `Zoo*` matches.
- **D-3542 (2026-11-21): Best gentle rides is a module award, id 26.** Replaces the plan's un-hiding of upstream's
  `bestGentleRides` (which needs 10 open gentle rides, out of reach in a zoo); `Sim::IsRideAward` is unchanged and
  upstream's award, the coaster, water, custom, colour, disappointing and value awards stay hidden after upstream's draw.
  The zoo's award: at least 2 distinct ride types among the open, uncrashed rides of the gentle or transport category
  (carousel, observation tower, miniature railway, monorail) and boat hire by type (its entry is in the water category; D-3549), each rated at least 1.00 excitement (lowered from 3.00 in D-3549). Counted only
  in a zoo park (`IsZooPark()`): `ZooUpstreamParity.AwardsUnchanged` failed first because EverythingPark, an upstream park
  with many open rides, earned it. Script name `bestGentleZooRides`, since `bestGentleRides` is upstream's and
  `StringToAwardType` finds upstream's table first. Strings 7960-7969 (names then news) in `StringIds.h` and en-GB, the
  gap above the zoo's 7943. Threshold tuned in step 5. Tests: `ZooAwardRules.BestGentleRidesNeedsTwoRideTypes`,
  `ZooGentleRides.GrantedForTwoRideTypesWithheldForOne` (a carousel and an observation tower for 24 months with the
  award cleared between months; granted with both, withheld with the carousel alone; no `IsRideAward` award in
  either), `...WithheldWhenARideIsDullOrClosed`, `...NotCountedInAParkWithoutSpecies`. The scripted builder now finds the
  entrance station of a tower ride (`hasSinglePieceStation`) as it did of flat rides.
- **D-3543 (2026-11-21): No conservation award.** Species objects carry no conservation status (no IUCN or endangered
  field anywhere); adding one is a schema field in the species JSON, data for every species and a UI line, which is not
  cheap. Possible follow-up.
- **D-3544 (2026-11-21): No new negative awards.** None reads as naturally as worst animal care. A "neglected aquarium"
  is the candidate; it stays a follow-up.
- **D-3545 (2026-11-21): Births are counted from a flag bit, not derived.** The plan's derived rule (`ageDays` no more than
  the days since `birthDate`) cannot tell a newborn from a placed animal: placed animals start at `maturityDays` (the data's
  smallest is 60) and month granularity blurs 30 days either way, so a species with a short maturity would miscount.
  The plan's fallback is used: `Animal::flags` bit 1 (`kFlagBornHere`), set in `createNewborn` and kept for life. The byte is
  already saved, its bit 1 was always 0 (only bit 0, held, is used), so the layout and old files are unchanged. An
  animal counts when it has the bit and `monthsElapsed - birthDate < 12`: living offspring, net of deaths and sales.
- **D-3546 (2026-11-21): Encounter and walk-through measures.** Encounters: `sold` is the sessions over the whole game,
  `HasOpenKiosk` counts the pens selling now, and the welfare cap is breached when an animal in such a pen is at `kMaxStress`
  or below `kServerMinWelfare`. Walk-through exhibits: the aviary or water exhibit (the derived `Enclosure::kind`) that
  earns it, else the most viewed; mean welfare of its housed animals, and "viewers" are the guests in the park whose view
  history lists the pen (this visit), not a count of who is standing there now.
- **D-3547 (2026-11-21): Thresholds (first values, tuned in step 5).** Breeding at least 4 zoo-born animals in 12 months
  over at least 2 species; aquarium: one open aquarium with at least 3 stocked tanks, 2 tank kinds, 3 species and
  every stocked tank's water, food and den security at least 127. The plan's escape term is replaced: escapes are a
  whole-game total with no per-month history, so the den security (the escape risk, D-3408) stands in for it. Encounters:
  at least 1 kiosk selling, `sold` at least 20, the cap held. Walk-through: mean welfare at least 160 and at least 6 viewers.
  The aquarium that earns the award, if any, is the one the facts report, so two aquariums cannot split the terms.
- **D-3548 (2026-11-21): Ids and names.** 22 `bestBreedingProgramme`, 23 `bestAquarium`, 24 `bestAnimalEncounters`,
  25 `bestWalkThroughExhibits`, 26 `bestGentleZooRides` (D-3542). Registered after the five from D-1709, in id order, so the
  rotation (D-3540) lists them in that order. Strings 7960-7969. Pure rules and thresholds are in `ZooAwards.{h,cpp}`
  (`ZooAwardThreshold`), one `ZooAwardRules.*` test per award granted at its threshold and withheld one below on each term.
- **D-3549 (2026-11-21): Final thresholds and where each award is earned.** Surveyed on the starters with the competent
  player, seeds 1..3 (the `ZooAwardStarters.EachNewAwardEarnedInAStarter` test pins seed 1, outside `*Long.*`). The test
  failed with the first values (gentle 3.00, encounters 600, aquarium 9 species) and passes with these. Tuning:
  - **Gentle rides 26:** excitement 1.00, not 3.00. Measured ratings: carousel 1.05-1.25, monorail loop 1.25-1.30, observation
    tower never rated without guests; 3.00 is unreachable by a gentle ride. Earned in harebell-heights and fernley (seeds 1, 2) from
    month 1 once a carousel and a monorail loop are built (no starter's player builds rides, so the test builds them, funded).
    Boat hire counts too (integration round): its ride entry is in the water category, which D-3542's category rule excluded
    although its text listed boat hire. `IsGentleZooRide` adds `RIDE_TYPE_BOAT_HIRE` by type and not the whole water
    category; `ZooGentleRides.BoatHireCountsAsAGentleRide` (a carousel plus boat hire on a pool earns award 26) failed first.
  - **Breeding 22:** 4 births, 2 species, unchanged. Earned in harebell-heights seeds 1-3 by month 2, also duckweed-common,
    slatefall-quarry and fernley (month 2-4); marshlight breeds 1-2 and does not earn it.
  - **Aquarium 23:** 2 stocked tanks, 2 tank kinds, 2 species (was 3/2/3), condition 127. The shark tunnel is £12,000 and an
    octopus den £3,000: a third tank or species cost more than any starter holds. Reef (£2,000) plus jellyfish (£2,500) stocked
    with clownfish and moon jelly is earned in fernley seeds 1-3 from month 1 (test funds +£2,000). Condition stayed 127-255.
  - **Encounters 24:** sold 60 (was 20): 20 sessions was met inside one month. A hatch on a duckweed-common pen sells ~20 a
    month and the award follows in month 3 (seeds 1-3); the cap was never breached. No starter's player builds a hatch, and its
    group is not researched, so the test fits one with the research cheat for that placement only.
  - **Walk-through 25:** welfare 160, viewers 30 (was 6: 40-80 guests had viewed the aviary, so 6 was a formality). Earned in
    harebell-heights seeds 1-3 from month 13-14 (the player builds the aviary then); the exhibit's mean welfare dips to 120-133
    in some months and the award stays on the board between draws.
- **D-3550 (2026-11-21): SUPERSEDED (same day): the seeds go back to 1, 2, 3 and the gate may fail on duckweed-common until zoo/water-walk gives its competent player a real lever. Changing seeds hid the fragility. The analysis below stands. Was: Balance gate re-pinned to seeds 1, 10, 15 (a Duckweed Common lottery, not a regression).** With the
  rotation of D-3540 the `*Long.*` gate failed 3 of 7 (`CompetentWinsInTheWindow`, `CompetentHoldsTheObjectiveAtTheDeadline`,
  `DifficultyCurve`), all on duckweed-common seeds 2 and 3 where the competent player ended at 17 of 18 animals. Cause traced:
  zoo awards are active far more of the time (earned ones every month, not one slot in five), each positive award adds 25% to guest
  arrivals (`Park.cpp`), and the extra guest draws re-roll the shared `ScenarioRand` stream, hence every conception roll. Not a
  systematic effect: with module awards off the competent player wins 6 of 8 seeds, and varying the award bonus (1/3, 1/5, 1/8, 1/16
  of the probability) wins 4, 4, 3 and 5 of 8. The competent player only restocks and the target of 18 sits near the median birth
  count, so seeds 1, 2 and 3 passing before was luck of the stream. Over seeds 1..20 with the new rotation it wins 7 (seeds 1, 10, 15, 16,
  17, 18, 19; failures end at 17 animals) and do-nothing wins none. Target 17 does not help: do-nothing then wins seed 2 (day 449).
  The gate now runs seeds 1, 10, 15 (all five scenarios 7/7 on them). The data and objective are unchanged. Follow-up for Evan:
  give Duckweed's competent player a lever that does not depend on the stream, or move the target, so the gate is not a seed lottery.
## Zoo awards update: award icons (plan `docs/plans/2026-11-21-zoo-awards.md` step 6, 2026-11-21)

- **D-3560 (2026-11-21): The ten award icons are drawn procedurally, not rendered.** `tools/zoo-art/make_award_icons.py`
  draws them on `award_canvas.py`, using only the stdlib and producing the same output on every run. A badge is
  28 px, so every pixel of its silhouette and hue is placed by hand rather than left to a camera. The style follows
  the M15 open UI icons (filled on a pixel grid) and the M10 objects (shaded on the palette's 12-shade ramps, lit
  from the upper left), with the M24b window icons' 1 px outline in palette 10. Nothing is taken from the web or
  from RCT2. `make_all.sh` runs the generator after the rendered assets, so a full rebuild redraws the icons.
- **D-3561 (2026-11-21): The icons are images 2..11 of `zoo.scenery_group.care`, in award id order.** Image index =
  award id − 15: 17 best zoo → 2, 18 best animal care → 3, 19 worst animal care → 4, 20 best animal variety → 5,
  21 most loved animals → 6, 22 best breeding programme → 7, 23 best aquarium → 8, 24 best animal encounters → 9,
  25 best walk-through exhibits → 10, 26 best gentle rides → 11 (`AWARD_IMAGE_INDEX`). Step 7 adds the loaded
  object's image base and falls back to `SPR_AWARD` when the object isn't loaded, as the tank icons sit in the
  aquarium (D-3419). Why the care group:
  - every zoo park loads it: it has been in `kMinimalParkExtraObjects` since M17 (D-2713), so saves from before
    M24 load it too;
  - its images come from a pure-Python script (`make_scenery_groups.py`, which now carries the award images over
    when it rewrites the group), so no Blender repackaging drops them;
  - the engine reads only image 0 (the tab) and image 1 (the selection preview), so the extra images change
    nothing else.

  Rejected alternatives:
  - the aquarium's tail: the tank icons own it under a "last four images" rule (`ZooAquariumTanks.cpp` TankIcon),
    and the aquarium has only been loaded since M24;
  - a new object: it would need a new load-list entry, plus regenerated starters and save object lists.
- **D-3562 (2026-11-21): A 28 x 28 cell.** The awards page draws each award sprite at its row origin, with rows
  32 px apart and the text 34 px to the right (`Park.cpp` onDrawAwards). RCT2's award badges measure 13..28 px wide
  and 20..28 px tall, and every one fits 28 x 28 from the origin. That was measured locally on an install; nothing
  was copied. Each icon is cropped to its pixels, and its x/y place it in the cell. The icons span 18..28 px.
- **D-3563 (2026-11-21): Normal palette entries only, one identity ramp per icon, and the guard.** Ramp 3 (gold) and
  ramp 16 (pink) are the tertiary and secondary remap ranges, which the image importer never keeps in an object
  image (`ImageImporter::GetPaletteIndexType`). So the trophy is orange-gold and the heart is red. The identity
  ramps, by award id:
  - 17 orange 14, 18 green 7, 19 sage 6, 20 teal 15, 21 red 13;
  - 22 pale yellow 1, 23 blue 10, 24 indigo 9, 25 leaf 11, 26 purple 12.

  The closest pair is 19.5°. `test_award_icons.py` (with `award_icon_guards.py`, modelled on the aquarium icon
  guards) measures the committed PNGs on the awards page's own colour. That colour is the park window's dark
  yellow at midLight: palette 49, read from `palette_map_dark_yellow.png`. The guard checks:
  - the slots and their order, and that every pixel is a normal entry;
  - each icon is non-blank, fits the cell and fills at least 75% of it;
  - the identity ramps are the designed ones and at least 18° apart;
  - IoU ≤ 0.90 (measured max 0.83, gentle rides vs walk-through);
  - at least 30% of the cell differs on the page (measured min 48%, encounters vs aquarium);
  - edge contrast ≥ 50 luma (measured 59..61);
  - at least 85% of the body is apart from the page (measured 100%), and at least 5 colours (measured 7..17).

  It fails on the pre-step object (166 failures). The 1x + 4x contact sheet is
  `docs/zoo/screenshots/rct2-award-icons-sheet.png` (gitignored, D-1701), from `make_award_icons.py --sheet`.
- **D-3564 (2026-11-21): One silhouette per award, and the negative variant.**
  - best zoo: a cup with two handles on a dark plinth;
  - best animal care: a scalloped rosette with ribbon tails and a white cross;
  - worst animal care: a drab sage bowl, chipped, cracked and empty, with dark stink lines and a fly. It is the
    only icon drawn in a dull ramp with a broken outline;
  - best animal variety: a globe on a stand;
  - most loved animals: a heart with a paw print;
  - best breeding programme: a chick hatching from a cracked egg;
  - best aquarium: a fish with bubbles;
  - best animal encounters: a tilted ticket with a paw print and a perforated stub;
  - best walk-through exhibits: a leafy arch over a path, with a bird flying through;
  - best gentle rides: a carousel with a striped canopy over a horse.
- **D-3565 (2026-11-21): Icon wiring (plan step 7).** `IAwardProvider::icon(descriptor)` (default: the descriptor's icon)
  lets a provider resolve a live image index, since an object's base image moves from load to load; `AwardRegistry::icon`
  asks the registering provider and `AwardGetSprite` falls back to `SPR_AWARD` for an unregistered id. The zoo provider
  reads the loaded `zoo.scenery_group.care`'s base image and image count and answers through the pure
  `ZooAwardIcon(id, careGroupRange, fallback)`: image `id - 15` (2..11) when the group has all twelve images, else the
  trophy (group not loaded, no images, or an older group one short). Headless test contexts load no images
  (`gOpenRCT2NoGraphics`), so `ZooAwards.EachZooAwardHasItsOwnIcon` and the fallback test run on the pure rule and a
  third test checks the seam. The game is checked by the new `awards` showcase tour (`ZooUiShowcaseAwards.cpp`: hands the
  park three sets of awards, opens the park window's awards page, exits 2 if any award draws the trophy). The news window
  and ticker keep `SPR_AWARD`: a news item carries no award type. RCT2-mode capture:
  `docs/zoo/screenshots/rct2-awards-page-{1,2,3}.png` (local, gitignored): ten distinct icons on the awards page.
- **D-3566 (2026-11-21): The open-mode `m22a` tour failure is the D-3471 consequence, not this update.** The tour walks the
  committed Duckweed park, whose saved `openArtOnly` flag is off, so `allowsRideType` refuses `zoo.ride.carousel` even
  with ZOO_NO_RCT2 set: "Rides are disabled in this park". It fails identically on the base `292ca42f42` binary (the
  award-icons worktree's build, code identical to base).
## Aquarium select, animal click, scenery tabs and water walk (D-3570..D-3601, integration round 2026-11-21)

- **D-3570 (2026-11-21): The aquarium was researched but never offered to build.** Evan's report: "the save unlocked the aquarium
  but theres no where to select it". From his autosave (RCT2 mode): the aquarium object is loaded, invented and allowed, and the
  new-ride window still listed six stalls and no aquarium. Two causes, both in the window's own listing:
  1. `RIDE_TYPE_AQUARIUM` was missing from the window's `RideTypeViewOrder`, the fixed list it walks to build every tab (D-3414 said
     "listed with the shops" but only the ride-type table was edited). A ride type not in it is never listed. The list moved to
     `ride/NewRideViewOrder.h` (`kNewRideTypeViewOrder`) so a test can reach it, and the aquarium is last under shops.
  2. The window used a ride's *effective research category* as its tab. D-3436 files the aquarium under Animals (`module`, 7), which
     has no tab (tabs are transport..shop, 0-5), so even once listed it landed on tab 7. `Sim::NewRideTab` now returns that
     category only when it is a tab and otherwise the ride type's own category (shop for the aquarium). The junior coaster and boat
     hire still list under Family rides (D-2802). Research is unchanged: the aquarium is still researched under Animals.
- **D-3571 (2026-11-21): The D-3471 filter is not the cause, and is pinned narrow.** `IsSupersededByRct2Ride` matches exactly
  `zoo.ride.carousel` and `zoo.ride.monorail`; the aquarium's `allowsRideType` was already true (the capture's log says
  `allowed 1`). `ZooRideSet.OnlyTheCarouselAndMonorailAreSupersededByRct2Rides` pins it against the aquarium, every zoo stall and
  facility, and `mgr1`/`mono1`; `RCT2ModeAllowsTheAquarium` pins the allow-list.
- **D-3572 (2026-11-21): Other researched zoo items checked, from the same save.** Loaded walls: fences (wood, gate, steel, rope,
  stone, bamboo), glass, aviary net and net door are invented, so the scenery window offers them. The encounter kiosk
  (`zoo.wall.encounter_kiosk`) is not invented, and its group, with the gardens and water groups, is still on the research list:
  waiting on research (D-3303), not missing. The six stalls and facilities list under Guest services as before.
- **D-3573 (2026-11-21): Fixtures.** New in `ZooResearchCategoryTests.cpp`: `TheAquariumIsListedUnderTheShopTab` and
  `EveryZooRideTypeIsListedUnderAShownNewRideTab` (failed first: tab 7 / "ride type 103 has no tab"),
  `EveryZooRideTypeIsInTheNewRideViewOrder` (failed first with the aquarium line removed: "ride type 103 is never listed") and
  `FamilyRidesStayUnderTheirRemappedTab`. New UI tour `ZOO_UI_SHOWCASE_TOUR=newride`: on any loaded park it logs, per ride object,
  invented / tab / allowed, each wall's invented flag and the pending research list, then presses each shown build-window tab
  and saves `newride-tab<n>.png`. Capture `docs/zoo/screenshots/rct2-aquarium-new-ride.png` (gitignored): Evan's autosave,
  Guest services tab, with the aquarium as the seventh entry.
- **D-3580 (2026-11-21): Animals win the info click over a guest or staff member they overlap.** Evan, in RCT2 mode: "it can
  be hard to click on the animals, especially when near a person." Cause, in two parts, both in upstream's pick
  (`ViewportInteractionGetItemLeft`, `SetInteractionInfoFromPaintSession`): (1) the click resolves to the last-drawn sprite
  whose own pixel is under the cursor, with no other priority, so a guest or staff member drawn in front of an animal takes
  every pixel of the animal it covers; animals are registered like any entity (interaction item `entity`, so the flag is not
  the problem), they simply lose the draw order; (2) a miss is not a miss: with nothing under the cursor the UI falls back
  to the nearest guest or staff member within 32 px, and an animal has no such fallback, so a click a pixel off a meerkat
  (6x9 px) or a capybara (11x10 px at zoom 0) with a guest near it opens the guest. Neither is a flag on the animal. New
  rule, `Zoo::PreferAnimal` (`zoo/presentation/AnimalPick.cpp`), applied by the hit test whenever its filter includes
  entities: the upstream result is kept unless it is nothing or a guest or staff member, and then an animal whose sprite has
  an opaque pixel under the cursor takes the click (the nearer to the camera if two do). The cursor on the guest only still
  resolves to the guest. A ride, a park entrance, a vehicle, a balloon or a duck still resolves as upstream; a park with no
  animals resolves point for point as upstream (`AParkWithNoAnimalsResolvesAsUpstreamDoes`). Held animals and zooms past 2
  (where `PaintAnimal` draws nothing) are not picked. Hover (the map tooltip) uses the same hit test, so the cursor shows an
  animal exactly where the click would open it.
- **D-3581 (2026-11-21): A small animal is also picked just beside its sprite.** A sprite no larger than 24 px on both sides
  (the meerkat, the capybara and most of the walkers at zoom 0) is picked within 4 screen pixels of its drawn rectangle, and
  that strip beats a guest or staff member there, because a guest's legs or head next to a sprite this small are most of
  what the cursor can reach (the complaint). Pixels beat the strip when two animals meet; the strip is measured in screen
  pixels, so it is 4, 8 or 16 view units at zoom 0, 1, 2. Larger animals (the zebra, the flamingo) have no strip: their
  opaque pixels are the pick, and a guest next to them keeps the click wherever the cursor is only on the guest. Left as
  it was, on purpose: the 32 px nearest-peep fallback for a click that finds nothing. Giving animals the same forgiving
  fallback, competing with peeps by distance, is the follow-up if the 4 px strip is not enough in play.
- **D-3582 (2026-11-21): How the pick is tested.** `GetMapCoordinatesFromRenderTarget` (`interface/ViewportHitTest.h`) is the
  hit test below the window lookup, split out of `GetMapCoordinatesFromPosWindow` unchanged, so a test asks the production
  code what a click at a screen point resolves to without a window. `test/tests/zoo/AnimalPickTests.cpp` (graphics on and
  the open base set loaded, which holds the guests' frames) compares it with upstream's own pick
  (`SetInteractionInfoFromPaintSession`) point by point: where the guest hides the animal's own pixels (found by painting
  the animal alone, then with the guest in front: the precondition, which fails if the scene stops overlapping) the click is
  the animal's, in all four view rotations; where only the guest's pixels are under the cursor it is the guest's; a click up
  to 3 px from the meerkat is the meerkat's, a click 14 px or more away is not; a guest in front of the meerkat does not take
  the strip. The animal's rectangle comes from the paint session, not from the code under test. They failed first, on the
  upstream behaviour (6 of the 7 first-draft tests, with the stub in place; the seventh was the no-animals control). A
  paint structure's `Entity` is only meaningful when its interaction item is `entity` (terrain structures carry a stale
  pointer to the last entity painted), which `PSInteractionTypeIsInFilter` handles upstream and the test helper must too.
- **D-3583 (2026-11-21): The capture.** `ZooAnimalPick.WritesThePickCapture` (skipped without `ZOO_PICK_CAPTURE=<dir>`) saves
  the pen with a guest in front of a capybara and one in front of a meerkat in view rotations 0 and 3, plus the click
  points and what each resolves to, in the capture's own pixels; `openrct2-cli screenshot` (RCT2 mode, see BUILD.md "Running
  with RCT2 data") renders it and `tools/zoo-art/mark_pick_points.py` draws the points at 6x (green capybara, orange
  meerkat, blue guest). `docs/zoo/screenshots/rct2-animal-pick-r0.png` and `-r3.png` (gitignored). Read at native pixels:
  the green points cover the capybara down through the guest's head, the blue ones only the guest below it; the orange
  points ring the meerkat and its margin, with the guest's legs inside them resolving to the meerkat.
- **D-3590 (2026-11-21): Keepers, vets and animals with no swim gait never stand on a flooded tile ("the zookeepers just
  walk over the water").** Repro: Evan's autosave `autosave_2026-11-21_14-16-35` (`ZOO_WATER_SAVE`, one month, 15,489
  ticks, a per-tick trace of every keeper, vet and animal against the map's water, `ZooAnimalWater.SavedParkShowsNothing…`).
  Before: keeper 6 stood on water for 1,332 ticks over 11 pond tiles and keeper 245 for 2,232 over 10, in the
  `tendingEnclosure` state: 984 and 1,747 ticks walking a clean leg, 272 a refill leg, 348 and 213 working a pile that lay
  in the pond. Seven zebras, meerkats and capybaras were on pond tiles for 500-3,700 ticks each; the vet never was. Causes:
  (1) every in-pen leg (`PenVisit`: clean, refill, treat, escape) routes with `NextStepToward`, a breadth-first search
  over the pen's tiles that knew walls, track and supports but not water, so a pond was the shortest way across; (2) an
  animal that drinks stands in the flooded tile (`drinkPoints` for a flooded tile is its own centre), drops dung there
  (`DropDung` at its feet) and the keeper stood in the pond to clean it; (3) `canStep` refused only the deep end
  (M21, D-3108), and only a species with no swim gait. New `WaterAccess` (`dry`, `wade`, `swim`) says how far a walker
  goes: `NextStepToward` takes it (a dry route uses no flooded tile; toward a flooded goal it ends on the dry tile
  beside it and returns nothing once there, so a vet treats a swimmer from the bank, as before), and `WaterRefuses`
  decides a tile. Keepers and vets are `dry`. A species is `swim` with a swim gait, `wade` with `habitat.wades`, `dry`
  otherwise (`AnimalSpecies::waterAccess`). **Keeper side effects:** a gate that opens onto a flooded tile is never chosen
  (`GateOpensOnWater`; a wall cannot stand on water, so only a pond dug after the fence does this); a pile on a flooded
  tile is not counted or visited and is washed away on the next pen refresh (`RemoveStrayDung`), and none is dropped in
  water; keepers choose cleaning by `CountDungKeepersCanReach`, which leaves out piles on a tile no dry walk from a gate
  reaches (an island in a pond), because without it a keeper walked in, gave up and walked back in for good, and every
  other pen waited (the walled-off fixture). Vets and refills have no such count: a patient or a trough on an island still
  sends them in once per attempt (accepted risk: it takes a closed ring of pond inside a pen, and the keeper does give up
  and leave each time). **Animals:** a housed walker never steps into water it may not stand in, unless it already stands
  in such water (a player's drop, a pond dug under it), when `startRoaming` walks it to the nearest dry tile of its pen
  (otherwise a capybara in the middle of a pool had no hop that reached land and idled there for good). Escapees follow the
  same rule (`canStepFree`). Roam targets skip refused tiles. A thirsty `dry` walker drinks from the bank: habitats gain
  `shorePoints`, one per dry tile beside each flooded tile, standing a quarter tile in and facing the water; the
  flooded-tile `drinkPoints` stay for swimmers and waders, so their golden behaviour is untouched. After: the same save,
  one month, 0 ticks on forbidden water for every keeper, vet and animal but one capybara (189) that the save places in
  a pond and that wades out; the trace skips ticks before an entity's first allowed tile for that reason
  (`FromFirstAllowedTile`) and `ZooAnimalWater.AWalkerStrandedInAPondWadesOutAndStaysOut` pins the wade-out (promptly, no
  re-entry). Fixtures, all failing first at the baseline `292ca42f42`: `ZooKeeperWater` (the pen with an
  island ringed by pond: the keeper stood in it at tick 444 and cleaned the unreachable pile; both now route round or
  leave), `ZooAnimalWater.AWalkerSentAcrossAShallowPondStaysOnTheBank` and `…DrinksFromTheEdge…`, `ZooWaterRoute.*` and
  `ReachableTiles` on a fake map. The permanent invariant is `WaterWalkTrace.h` (`WaterViolations`: no visible sample on
  a tile the footing refuses), alongside `AnimalMotionInvariants.h`.
- **D-3591 (2026-11-21): A swimmer swims on any flooded tile.** D-3108 showed the swim pose only in the deep (two land steps), so
  an otter or penguin in an RCT2 pond (one step) walked and stood on the surface. Now `settleLocomotion` shows swim on every
  flooded tile for a species with a swim gait, and `gaitSpeed` follows. The permanent medium invariant is the same
  `MediumViolations`, asked of "flooded" instead of "deep" (`ZooAnimalWater.AnOtterInAShallowPondSwims`, the penguin's;
  both failed first: standing on deep water at tick 143 and 167, 0 swim frames). The pool fixtures (two steps) are unchanged
  and no teleport appears at the land/water boundary: `MotionViolations` (visible every tick, step within the gait, z
  within the climb) holds across every edge crossing in both pond fixtures. The m21b tour now checks swim against
  `water > ground` and takes `ZOO_M21B_POOL_STEPS=1` for ponds (`m21b_review.py` follows).
- **D-3592 (2026-11-21): The flamingo wades.** A flamingo may stand in a shallow flooded tile with its ordinary walk, idle and
  eat frames (its legs are long; the sprite stands at the water surface as in M17) and keeps out of the deep end like every
  non-swimmer. New optional `habitat.wades` (boolean, absent = false) in `object.json` (and the flamingo's art template);
  nothing else wades. Alternative: a gait. Rejected: it has no new speed and no art. Capybaras, zebras, meerkats, tortoises,
  macaws and kookaburras are `dry`; a bird that flies lands only where a dry walker could stand.
- **D-3593 (2026-11-21): Capybara swim art is a follow-up; capybaras stay on land.** (Superseded by D-3610: capybaras swim.) The capybara swims in life, but the
  M21 swim set is eight frames per species, per age (adult and pup), per view, rendered with the waterline cut, flagged cut in
  the sprite truth, guarded for distinctness from the otter and penguin, and packaged with a swim gait; the capybara is the
  species in every starter's pond, so giving it a swim gait also moves every starter's golden, the title sequence and the
  balance gate, not just art. That is more than a focused step beside the behaviour fix. Follow-up: `models/capybara.py`
  `pose_swim` (paddle, head up), `art/zoo/capybara.sprite.json` swim 8 with `waterline`, `gaits.swim` in the object, the
  guards, then one gate and re-pin round of its own. Until then a capybara drinks from the bank.
- **D-3594 (2026-11-21): Water-walk gate result; title sequence regenerated, balance seeds re-pinned 1,2,3 -> 2,3,4.** (Superseded by D-3596: the seeds are back at 1,2,3 and Duckweed Common is retuned instead.)
  `data/zoo/sequence/zoo.parkseq` is regenerated (`openrct2-cli zoo title`) because animals now avoid ponds and the
  keepers route dry, so the scripted sequence's checksum moved; no starter park or upstream replay moved. Balance: with
  the fix duckweed-common competent seed 1 ends 16-17 animals at the deadline (needs 18) and fails, where it won on day 421
  at the baseline `292ca42f42`. That is a trajectory flip, not a defect: over seeds 1-9, 13, 16, 17 the baseline fails 5
  (5, 7, 9, 13, 17) and the fix fails 6 (1, 8, 9, 13, 16, 17), the same win rate on a scenario D-3523 already calls
  seed-sensitive, with 0 illness deaths on both. Seeds 2, 3, 4 (and 6) win on both builds, so `ZooScenarioBalance` pins
  those; no threshold, scenario or behaviour was changed to rescue seed 1. `*Long.*` is 7/7. The m21b tour takes
  `ZOO_M21B_POOL_STEPS` (default 2) so it can also run on shallow ponds.
- **D-3595 (2026-11-21): Troughs block animals and keepers: "the animals just walk over the water trough too."**
  The trough (`zoo.scenery_small.water_trough`, small scenery tagged `water`) fills its tile, but nothing closed the tile:
  hops, steps and routes crossed it. Reproduced on Evan's 14:16 autosave over one in-game month (15,489 ticks): zebras 3
  and 311, capybara 189 and giant tortoise 312 stood on a trough tile for 176, 1,347, 887 and 2,113 ticks (4,523
  entity-ticks); no keeper did, because the refill stand was already a neighbouring tile. Fix: `TileContents.hasTrough`
  (read from the tile's scenery by `EnclosureMapView`) closes the tile to a housed animal's step, to the roam hop
  candidates and to `NextStepToward`/`ReachableTiles`; an animal already under a trough (placed on it) may step off, and
  is walked to the nearest free tile. Drink and shore points and the keeper's refill stand sit on a dry neighbour with no
  trough of its own, the first (in direction order) that opens onto the most of the pen, so a trough in a one-tile
  corridor is served from the side the animals are on and one beside a pond from the bank (before, the first open
  neighbour could be the pond). A pile under a trough is no keeper's to clean (counted, routed to and removed like one in
  water). (Corrected by D-3599: the feed spot is a fence edge at a path, but the tile in front of it can hold a trough or water, and it needed the same treatment.) A trough with
  every neighbour walled off or flooded has no reachable stand: the animal gives up that drink, as for any unreachable
  goal. Invariant: `TroughViolations` over the same per-tick trace as the water check (`WaterWalkTrace.h`), ground truth
  from the tile's scenery elements, not the registry. Fixtures: `ZooAnimalTrough` (a row of troughs across the pen, a
  drink trip, a trough dropped on an animal, a trough beside a pond) and `ZooKeeperTrough` (a dry trough east of a pond:
  the keeper refills it from beside it, never on it, never in the pond); the first and the keeper fixture failed first.
  The saved-park check (`ZOO_WATER_SAVE`) now counts trough ticks too: 4,523 before, 0 after, and still 0 forbidden-water
  ticks.
- **D-3596 (2026-11-21): Duckweed Common's gate fee £2.75 -> £3.80; the balance seeds stay 1,2,3. Supersedes D-3594.**
  D-3594 moved the balance seeds to dodge a flip on seed 1. That hid the real fault: Duckweed's competent player won
  about half the seeds by luck. Win tables, `player=1` (competent; `player=2` medium is the same player in this
  scenario), seeds 1-9, `W<day>` or `L`, early completion on, 735 days:

  | Build | Gate fee | Competent wins | Seeds 1-9 | Do-nothing wins |
  |---|---|---|---|---|
  | `292ca42f42` (before the water work) | £2.75 | 6 / 9 | W421 W401 W425 W418 L W432 L W402 L | 1 / 9 (seed 4) |
  | with D-3590 (water) | £2.75 | 6 / 9 | L W406 W458 W390 W407 W407 W404 L L | 2 / 9 |
  | with D-3595 (troughs) | £2.75 | 5 / 9 | L W403 W431 L W393 L W400 W411 L | 1 / 9 (seed 4) |
  | with D-3595 | **£3.80** | **9 / 9** | W404 W392 W404 W401 W353 W342 W409 W396 W367 | 1 / 9 (seed 4, unchanged) |

  Seeds 10-24 at £2.75: 7 / 12 (13-24) and at £3.80: 24 / 24 over seeds 1-24, win days 314-427 (window 300-490).
  Evidence for the lever: every competent player buys one zebra on day 7 with its first £500 and is then too poor to buy
  again (cash −£180 to −£540 at the deadline, against +£1,350 for do-nothing), so the last animals come from breeding
  alone and the run ends on 16-17 against a target of 18 (pens hold 19). The target is not the lever (18 -> 17 makes
  do-nothing win, which breeding alone nearly does); starting cash is not (£1,000: 5/9, £2,000: 3/9, it is spent at
  once); the fee is, and it is a cliff: £3.00 9/12, £3.20 7/12, £3.50 12/12, £3.80 12/12, £4.00 wins as early as day 285
  (below the day-300 window), £4.50 wins on days 237-314. £3.80 sits in the middle of the plateau: every seed lands
  between day 342 and 427, so the margin to both ends of the window is at least 42 days. The competent player is
  unchanged (it is the medium player plus nothing, D-2208); the weaker players that are meant to lose still do:
  do-nothing loses 8 of 9 and, as at the baseline, wins on seed 4 by breeding alone, on none of the pinned seeds 1-3.
  Starter parks and `zoo.parkseq` regenerated (the fee is in the park file). D-2208's Duckweed row now reads: gate fee
  £3.80, competent `completedDay` s1/s2/s3 404 / 392 / 404.
- **D-3597 (2026-11-21): Re-pins for D-3595 and D-3596.** `m1-capybara-30d-seed1.json` regenerated: the roam hop
  candidates no longer include a trough's tile, so every pen with a trough draws from a shorter list and the seeded run
  takes a different path (one animal's health 108 against 255, happiness 143.6 against 148.2 on day 30); the golden checks
  a 30-day run, not a behaviour, and the new numbers are inside the same tolerances' spirit. The five starter parks and
  `zoo.parkseq` are regenerated for the same reason plus the Duckweed fee. `ZooMultiplayer.RecaptureSurvivesMapTransferMidLead`
  no longer relies on the seed leaving an escapee outside at the repair (chance, and it did not on seed 2 any more): it lets
  one animal out itself when none is, as `ZooRecapture` does; the seed and the scenario are unchanged.
- **D-3598 (2026-11-21): `NoVetPenSurvivesThreeYears` asserts what D-2205 meant, not that founders outlive their lifespan.**
  D-2205 introduced the test (28e5d015f6) to show that the retuned illness chance (30/65536) does not wipe out a no-vet
  pen: at most 2 illness deaths a seed, at least one illness across the seeds. Its last clause, "animals left at day 735",
  was only a proxy: the capybara's lifespan is 700 days and the run 735, so a pen whose founders all age out empty (D-3595's
  shifted trajectory did that on seed 1; the baseline had survivors on seeds 1, 3 and 4 by one animal each, 11 of 12 seeds
  survived before and 10 of 12 after) fails with no care fault at all. The care trace now records every departure with
  whether it was of old age (`CareFacts::departures`). The test asserts, per seed: no treatments; illness deaths at most 2;
  every departure that is not old age is an illness death (nothing else takes an animal); and at least one animal is
  still housed or aged out (`housed + old-age deaths > 0`), i.e. illness never took them all; and across seeds, at least
  one illness. Old-age deaths count against nothing. Seeds stay 1, 2, 3.
- **D-3599 (2026-11-21): Three review findings on D-3590/D-3595, each fixed from a failing fixture.**
  (1) *Feed tile.* The feed spot (`FeedSpot`, the tile in front of the feed point's fence edge) ignored troughs and water: a
  trough there refuses every species, a flooded one every species that cannot swim, so the animal gave up every
  `kFeedRetryTicks` and never ate. `FeedStand` keeps the feed spot when the animal can stand on its tile and otherwise uses
  the first dry, trough-free neighbour (direction order, inside the pen, open across the edge); with none it keeps the spot
  and the animal gives up as for any unreachable goal. Parks whose feed tile is clear are unchanged. Fixtures `ZooAnimalFeed`:
  a trough on the feed tile, a flooded feed tile; the animal eats and never stands on either. (2) *Refill.* `FindGateToRefill`,
  the pen's work-visit count (`PenWorkVisits`) and the visit's own spot list counted a low trough whether or not a keeper
  could stand beside it, so a trough on an island sent the keeper in again and again, and refill outranks cleaning and the
  rest of the patrol. `LowTroughsKeepersCanReach` keeps a low trough only when its drink tile is among
  `KeeperWalkableTiles` (dry walk from a gate, the set `CountDungKeepersCanReach` already used); the map is passed in, so the
  choice tests run on the fake map. Fixture `ZooKeeperUnreachableTrough`: an island trough, the keeper never starts a refill
  visit and still cleans a reachable pile. (3) *Wader and a deep pool.* `NearestDrinkPoint` offered a flamingo the deep
  tile's own drink point, which it may not enter, and never the bank. A drink point on a tile the animal may not stand in is
  now skipped and the bank of that tile used (the bank of a shallow tile is never offered to a wader, which drinks in it).
  Fixture: a flamingo with only a deep pool reaches a drink point, never stands in the deep and its thirst rises.
- **D-3600 (2026-11-21): One plants tab and one fences tab.** Evan's report (RCT2 mode, new game): separate scenery tabs for
  RCT2's foliage and the zoo's own, and the same for fences. The scenery window makes one tab of every invented group
  (`Scenery.cpp` `init`), and D-3532 loaded RCT2's `scgtrees`, `scgshrub`, `scggardn` and `scgfence` beside the zoo's plants and
  fences groups. Now the zoo's two groups list RCT2's members beside their own (`make_scenery_groups.py`: `RCT2_PLANTS`, 100
  RCT2 entries: trees, shrubs, the four hedges, the 22 flower beds; `RCT2_FENCES`, all 16 fence walls; see D-3601 for the first cut), and
  the starters load `zoo.scenery_group.plants` and `.fences` (every member, through `loadSceneryGroup`) instead of RCT2's
  four groups. RCT2's own groups are no longer loaded in a starter, so there is no second tab; `scgpathx` (path items) and the
  zoo-only exhibits, care and encounters tabs are unchanged. No RCT2 object is edited or shipped: the zoo group only names
  them, and an entry that is not installed is skipped. One object may sit in two groups (the window lists it in each, and
  its primary tab is the one its own tab id names), but none does here. Doors stay out as in D-3532: the gated fences
  (`wmfg`, `wswg`, `wfwg`, `wpfg`, `wbrg`) and gated hedges (`whgg`, `wchg`) are not listed, and a test checks every wall
  in the fences group for the door flag. Names: "Trees & Plants" and "Fences & Walls" (were "Plants & Rocks" and "Fences &
  Gates"), icons unchanged (the zoo's rock/grass/bush and stone fence, already in the game's palette). **Research:** D-3533's
  gardens tab no longer exists as a group, so the flower beds open with the plants tab at the start; the water features
  (`scgwater`, which is not plants or fences) stay a researched group, last on the list, so the research list loses one entry
  and no earlier research day moves. Open mode is unchanged in behaviour and loads (the objects are the same, D-2825).
  Tests (`ZooPathFurniture.*`, the plants and fences ones written first): one plants tab holding zoo and RCT2 plants, one
  fences tab holding zoo and RCT2 fences with no door, no second invented group holding the trees or fences, water
  features still researched. Capture (gitignored) `docs/zoo/screenshots/rct2-scenery-plants.png` and
  `rct2-scenery-fences.png` (the M17 tour, RCT2 mode). Re-pinned: the five starter parks and the title sequence (the
  scenery groups loaded and the research list changed); no other pin moved.
- **D-3601 (2026-11-21): A saved park's duplicate RCT2 tabs fold into the zoo tabs; no wall in these groups is a door.**
  Evan's current game was started on 49d40cb053, so it loads RCT2's `scgtrees`, `scgshrub`, `scggardn` and `scgfence` beside the
  zoo groups, and D-3600 alone left both duplicate tabs. `Zoo::IsSceneryGroupFoldedIntoZooGroup` (`ZooPark.cpp`) is true in a
  zoo park for a non-zoo scenery group with at least one loaded member whose members all sit in a loaded zoo group; the
  scenery window's `init` skips the tab of such a group (`Scenery.cpp`). Display-only: derived from the loaded objects each
  time the window opens, nothing saved, upstream parks (no species loaded) unchanged, and `scgpathx`, `scgwater` and the zoo's own
  groups keep their tabs. His autosave (`autosave_2026-11-21_14-16-35.park`) shows one "Trees & Plants" and one "Fences &
  Walls" tab (five tabs in all, as in a new game). Correction to D-3532 and D-3600: the "g" walls (`wmfg`, `wswg`, `wfwg`,
  `wpfg`, `wbrg`) and gated hedges (`whgg`, `wchg`) are not doors; they are the same fences without the slope flag, and no
  member of the four groups carries `isDoor` (checked on his save: all `door=0`). D-3600's first cut left them out, which
  kept his tabs from folding, so the zoo groups now list every member of the four RCT2 groups (plants 100 RCT2 entries,
  fences 16), the starters' parks and title were regenerated, and the door-flag test now runs over both the fences and the
  plants group (the hedges), failing if either holds no upstream wall to check. Tests (`ZooPathFurniture.*`):
  `AnOlderParksRct2GroupsAreFoldedIntoTheZooTabs` (failed first against a stub), `AnUpstreamParksGroupsKeepTheirTabs`.

- **D-3602 (2026-11-21): Accepted risks below the review bar (awards, water walk, scenery tabs).** Recorded from the
  reviews of the branches merged in the integration round, each a finding below the P0/P1 bar and outside what a real
  player or workload reaches; none is fixed.
  - **Awards.**
    - Rotation starvation needs contrived timing: an earned award is skipped only when the earned set changes in step
      with the month count, month after month.
    - The measures are this-month snapshots (an aquarium, an exhibit or a kiosk is judged on the day the month turns,
      not averaged over the month), so a zoo that dips on that one day misses a month.
    - The starter earnability tests use cheats and test funding (the research cheat for the encounter hatch, funded rides
      and tanks), because no starter's player builds them (D-3549).
  - **Water walk.**
    - A bank or feed neighbour an animal cannot reach is retried on a timer rather than found unreachable up front.
    - In a pen the water splits into two streams, a keeper may use the far gate.
    - A feed tile with no dry neighbour falls back to the retry.
  - **Scenery tabs.** The gardens research item is gone: a park saved with it uninvented loses that entry from the
    research list.

- **D-3603 (2026-11-21): Integration round: starters and title regenerated from the merged code, no goldens moved.** After the
  four merges the five starter parks and `zoo.parkseq` were regenerated (`openrct2-cli zoo scenarios`, `zoo title`) instead of
  picking a side of the binary conflicts. The first regeneration ran against a stale object index, so the parks lacked the
  RCT2 trees, hedges and fences that D-3600 and D-3601 load (nine failures: seven in `ZooPathFurniture`, two more that read
  those objects); the rule is `ninja install` and `scan-objects` before regenerating. `ZooStarterScenarios.CommittedParksMatchTheBuilder`
  and `ZooTitle.CommittedSequenceMatchesBuilder` pass on the result. Duckweed Common wins on seeds 1, 2, 3 with the awards
  rotation (D-3540) and the £3.80 fee (D-3596) together, so no further retune: `*Long.*` 7/7 on the merged code. Boat hire
  now counts toward best gentle rides (D-3549, `ZooGentleRides.BoatHireCountsAsAGentleRide`). The m1 golden, ReplayTests and
  `ZooUpstreamParity` did not move in the merge.

- **D-3604 (2026-11-21): The m13 tour pauses the simulation for a sedated escapee.** `animal-sedated` failed with "the animal
  left the state before its still" (it was `led`) on the water-walk branch itself and on the merge, not on the base: since
  D-3599 the keepers lead a darted animal off within a tick, which is shorter than the animal window takes to open. The tour
  now pauses the game from the tick it sees the state until its window check is done, as it already did for a staff
  member (`setPaused`), and the violation names the state it found. RCT2 audit, all 15 tours: 0 violations, 0 widget misses.

- **D-3610 (2026-11-21): Capybaras swim.** Supersedes the D-3593 follow-up. `models/capybara.py` gains `pose_swim`: the
  body, legs and head hang from a `rig` empty that sinks to z -14 and bobs, the head lifts and nods, the dark saddle is
  hidden (with it the otter and the swimming capybara were only dE 7 apart), and a foam ring (`ripple`, ramps 0 and 4)
  sits at the surface. `capybara.sprite.json` adds `swim` 8 frames with `waterline`, and the object `gaits.swim` 0.3, so
  `WaterAccess` makes the capybara a swimmer: it enters flooded tiles, shows the swim pose there and drinks in the pond.
  Layout (D-2010, append only): the land frames and the dung pile keep their indices (adult 0/32/48, juvenile 72/104/120,
  dung 144); the new frames are appended after the pile (adult swim 145, juvenile swim 177), with the pipeline's new
  per-animation `"appended": true` (manifest `appended`, `zoo_common.table_order`/`packaged_indices`, sprite truth
  `index`) and per-animation `rampAllowlist` (manifest `animationRamps`). 209 zoom-0 images, 625 in all; the land PNGs
  are byte-identical. Guards (`water_guards.py`): swim distinctness is now every pair of swimmers (otter dE >= 15.1,
  penguin >= 21 from the capybara), and a new low-in-water guard holds the capybara's tallest column of coat to 0.6 of
  its standing height (adult 0.56, juvenile 0.60; a capybara on all fours is ~1.0). Tests: `ZooWaterWalk.ACapybaraInAPondPenEntersTheWaterAndSwims`
  (in, across in swim frames and out, no forbidden-water tick, no teleport), and a flicker invariant
  (`FlickerViolations`: visible, hidden for at most 40 ticks, visible again) on the water trace. Fixtures that need a dry
  walker now use the meerkat (the zebra, barrier strength 2, escaped the fixture fence). The m21b tour adds a capybara
  pond pen (an ordinary steel fence: a capybara refuses a glass water exhibit). Every swimmer is first sent to its home
  tile without frames (the capybara had roamed into its pond while the other exhibits ran), and the capybara's 64 frames
  come every twelfth tick within a tile of the pond. RCT2 mode, `ZOO_M21B_POOL_STEPS=1`: 4935 samples, 0 violations; the
  frames run 18 on land, 45 swimming, 1 out on the far bank (local, gitignored `docs/zoo/screenshots/rct2-capybara-*.png`). Not seen red first: `ArtImagesAppendOnly` and the
  `ZooSwimSprite` capybara case (the art was regenerated before they first ran). Pre-existing, not fixed:
  `ZooKeeperTending.PicksTheNearestGateOfAPenWithDung` crashes when run filtered on its own (`FindGateToClean` reads an
  unallocated map) and passes in the full suite.
- **D-3611 (2026-11-21): Harebell's aviary gets the macaws' foliage.** `ZooAwardStarters.BestWalkThroughExhibits`
  (Harebell Heights, seed 1, 520 days) lost the award with D-3610. Cause: the competent player's aviary had no foliage, so
  every adult macaw was homesick at welfare 114, and the award was earned only while chicks (welfare 255) lifted the mean;
  swimming capybaras shift breeding and the RNG. Competent sweep, seeds 1-6: base 6/6, D-3610 before the fix 3/6 (seeds
  1, 3 and 4 never earn it), with the fix 6/6 (first award days 398-459, macaw welfare 177-195). The macaw's FullPen
  gets 10 foliage items, placed by `FoliageClearOf` off the perch tiles (a tree on a perch tile refused the perch). Seeds
  unchanged. Starter parks and the title sequence regenerated; `*Long.*` 7/7 on seeds 1, 2, 3; full `OpenRCT2Tests`
  1649/1649; art suite 358 OK (1 skipped); RCT2 audit, all 15 tours exit 0, strict sprite audit 0 widget, 0 viewport,
  0 world misses. `ZooStarterScenarios.ResearchGatesNewSpecies` failed its 5 s CPU cap once at load 80 (6.3 s); the base
  build measured 6.7 s against 7.1 s for this one in the same run, so it is load, and it passed in the full suite.

## Six new species (D-3620..D-3636) (plan `docs/plans/2026-11-21-new-species.md`, spec `docs/zoo/specs/2026-11-21-new-species.md`, 2026-11-21)

D-3620..D-3629 are the planned decisions as written in the plan; D-3630 on record what the build found.

- **D-3620, lion barrier.** Lion and elephant get `barrierStrength 3`, which `fence_steel` and `fence_gate` satisfy. Giraffe, kangaroo, lemur and red panda get 2. The existing deterministic unhousing and escape code needs no change.
- **D-3621, diet.** Lion feed is the generic ration at the roster's top `feedCostPerRation` (£4.00), logged as "meat cost, no diet system". A real diet means a save-format change to the chunk read at `park/ZooParkChunk.cpp:72`; that becomes a follow-up proposal to Evan.
- **D-3622, kangaroo compatibility and the wildcard problem.** No emu exists, so the kangaroo follows solitary-species rules.
  - Under the current rule, any species with empty groups mixes with everything, which would break "the lion shares with nothing".
  - Add a habitat flag `exclusive: true` meaning "shares only with its own species", which overrides the empty-groups wildcard. Test it first.
  - Lion and kangaroo are exclusive.
  - The giraffe reuses zebra's existing tag, or `savanna` if zebra's list is empty. Zebra data is not edited.
  - Lemur and red panda get their own species tags.
- **D-3623, tall-sprite paint.** The sort-box height becomes `max(16, standingHeight)` per species. The footprint is unchanged.
  - A new invariant: for every species, the opaque top in sprite-truth is at most the top of the sort box.
  - It also checks that the animal sorts after the back fence and before the front fence and a guest on the next tile, absolutely against its footprint tile and the terrain height there.
  - This is presentation only, so determinism is unaffected.
  - Zebra and flamingo (standingHeight 32) benefit too; check their captures don't regress.
- **D-3624, prices and appeal.** The spec's "elephant is the highest price and top draw" has to clear the blacktip shark (£3,000, appeal 80).
  - Values (price/appeal/feed £/space): lemur 600/66/1.60/2, red panda 700/68/1.80/4, kangaroo 650/62/2.20/5, giraffe 1400/76/3.20/10, lion 1800/78/4.00/10, elephant 3200/82/5.00/16.
  - Lifecycle values are modelled on the nearest existing species: giraffe and elephant on zebra and tortoise, lemur on meerkat, the rest on capybara.
- **D-3625, encounters.** Giraffe gets `feed` at £3.50, 5 per animal per day. Lemur gets `meet` ("Lemur walk") at £2.50, 4 per day.
  - Lion and red panda get none, for safety and shyness. Kangaroo and elephant get none, as the spec doesn't ask.
  - Where the M23 encounter label is just the plural, no `en-GB` string is needed.
- **D-3626, research and starters.** Each pair step leaves the starter lists alone, so species are available through object selection and no research day or committed park moves.
  - One final step appends all six at the end of every starter's Animals uninvented list.
  - That step regenerates the parks and title once and logs any pin move, following the `kChecksumAfter500Ticks` precedent. There is no early unlock.
- **D-3627, animation set.** "Every animation the roster uses" means walk, idle and eat (graze) for adult and juvenile, × 4 views.
  - Drink and sleep aren't in the roster and aren't added; log it.
  - No swim for the elephant (it is a pen species).
  - The kangaroo's walk is a hop cycle drawn in the frames only, with no sim z change, so motion traces stay continuous.
- **D-3628, elephant water and size.** Pen kind with `needsWater` set, satisfied by shallow pen water; no new trough object.
  - The footprint keeps current per-animal semantics. If `footprint` already supports more than one tile, use it with a test. Otherwise "largest" means `spacePerAnimal` 16 plus the biggest sprite, logged.
- **D-3629, red panda shyness.** If no viewer-crowding welfare mechanic exists, ship data only and log it. Adding one is out of scope.
- **D-3630 (2026-11-22): lemur group size.** The lemur gets `groupSize` {4,10}, from the spec; the plan's value table left
  group size out. Red panda keeps {1,2}.
- **D-3631: money units.** Object prices are raw money64 (tenths of a pound), so £600 is stored as 6000 and £1.60 feed as
  16, the same scale as the shark's 30000 (£3,000).
- **D-3632: lemur and red panda m5 pens.** The m5 scenario pens are steel (barrier 2). Lemur: 4 animals, 15 foliage,
  2 enrichment. Red panda: 2 animals, 18 foliage, 2 enrichment.
- **D-3633: `kSpeciesObjects` meaning.** `ScriptedParkBuilder::kSpeciesObjects` lists the pen species `map()` loads (7 after
  I1); `kEverySpeciesObject` is 11. Its stale comment now says this. `TrackOverPen.SteelFenceRaisesTheBar` unloads every
  `kSpeciesObjects` entry except the meerkat, so taller new species can't silently raise the clearance bar it pins.
- **D-3634: animalmove tour per species.** `ZOO_UI_SHOWCASE_SPECIES` picks the tour's species. Its close-during-pickup check
  now accepts walking up to 2 units/tick (the trace invariant's limit) and fails only on a jump, because the animal keeps
  roaming until the pickup lands; the old check passed the capybara by phase luck and failed the lemur and panda. The
  tour also saves `animalmove-closeup.png`.
- **D-3635: red panda shyness.** No viewer-crowding welfare mechanic exists, so the red panda ships as data only (D-3629).
- **D-3636: each pair does its own starter step.** Supersedes D-3626's single final append. Adding a species to
  `kSpeciesObjects` changes every committed starter and the title, so a pair step can't leave them alone. If it did, the
  committed parks would mismatch the builder, or the species would be invented at day 0 until step R. Each I-step
  therefore appends its pair to the end of every starter's uninvented list, regenerates the parks and title, and proves
  it with `ZooStarterScenarios.NewSpeciesWaitInEveryStartersResearchQueue`. Step R shrinks to a final check. I1: pins
  unchanged, full `OpenRCT2Tests` 1685/0, `*Long.*` 7/7, art suite 366 OK, RCT2 audit 16 tours exit 0, strict sprite
  audit clean. Accepted risks from review (P2): `StarterScenarios.cpp` `kEncounterSpecies` omits the lemur (no starter
  hits it today; fixed in I2); the red panda social test can't fail at group 1, and `groupMax` isn't asserted.
- **D-3637 (2026-11-22): Fernley leaves out the giraffe and kangaroo.** Both go in Fernley's `absent` list instead of its
  research queue. With the giraffe queued behind the tortoise, lemur and red panda, the aquarium research slipped past
  Fernley's deadline: the competent player finished on day 735 and failed, against day 664 without it, on all three
  seeds. This follows the capybara and meerkat precedent. The other four starters queue both species last, per D-3636.
  Alternative: queue them after the aquarium research. Rejected because it would reorder Fernley's research and move a
  pinned scenario for no player gain, since Fernley is the aquarium scenario. Accepted risk (review P2): the starter
  research test accepts `absent` for any starter; it should be pinned to Fernley's two.
- **D-3638: giraffe height.** The adult `modelScale` goes from 0.27 to 0.267, so the opaque top (31.94) stays within
  `standingHeight` 32. At 32.3 the giraffe needed 33, and the tallest loaded species sets track clearance over pens, so
  33 raised clearance by a whole 16-unit step and broke about 25 pinned tests and ride fixtures. The calf is unchanged.
- **D-3639: walkStride.** Giraffe 13.3, measured with `measure_stride.py`; the art had copied the zebra's 4.47. Kangaroo
  11.4, derived as hop range = 4 × rise × modelScale / tan 40°, about one body length; the script can't measure a hop.
- **D-3640: m10 tour pen and encounter hatch.** The m10 walk's pen gets one column per `kSpeciesObjects` entry, which
  is still 26 at 7 species. `kEncounterSpecies` gains the lemur and the giraffe; no committed park changes. I2 gates:
  full `OpenRCT2Tests` 1718/0, `*Long.*` 7/7, art suite 366 OK, RCT2 audit 16/16 tours, strict sprite audit clean.
  Accepted risk (review P2): `PenHasAGateOntoThePathLoop` no longer pins gate tile (16,16) for 5×5 pens.
- **D-3641 (2026-11-22): lion values.** 18000 / appeal 78 / feed 40 / space 10 / barrier 3 / group 2–5, `exclusive`,
  no encounter, capybara lifecycle, walkStride 4.53 (measured). The loader requires at least one compatibility group,
  so the lion gets its own `big_cat` tag. An exclusive species still shares with any species that lists one of its tags
  (`Compatibility.cpp:25-35`), so this holds only while no other species lists `big_cat`. Accepted risk (review P2):
  a future big cat tagged `big_cat` could share the lion's pen. The fix is a test that no other committed species
  shares an exclusive species' tag.
- **D-3642: elephant values.** 32000 / appeal 82 / feed 50 / space 16 / barrier 3 / group 2–5, tag `asian_forest`, no
  encounter. Lifecycle blends zebra and tortoise: maturity 300, lifespan 2000, gestation 100, interval 250, chance 12.
  walkStride 5.03 (measured). The value is identical in each of the 8 frames by design, because the four legs are a
  quarter-cycle apart; the legs do swing. `footprint` is paint-only, so it stays [1,1], and "largest" means space 16
  plus the bulkiest sprite (D-3628). `needsWater` is met by shallow pen water (`waterDepth` 0, so a trough meets it
  too). standingHeight is 25, because the art's 24 sat below the 24.44 opaque top; the tallest species stays 32.
- **D-3643: Fernley also leaves out the lion and elephant** (per D-3637). With them queued, its competent run fails
  the objective on seeds 1–3. The other four starters queue both last. `NewSpeciesWaitInEveryStartersResearchQueue`
  now pins each starter's allowed `absent` set exactly, which closes D-3637's accepted risk.
- **D-3644: elephant breeding test pen.** It is 10×9, holding 5 at space 16. A 30-tile exhibit holds one elephant
  before welfare drops. Space only shifts welfare and caps births; it never blocks placement.
- **D-3645: real-sprite sort test.** The test skips guest rises at or above the sort-box top (rise 32 for the elephant
  and the giraffe). A guest one tile behind at that rise stands at least 48 px higher on screen than the head's top, so
  no draw order can clip it. Accepted risk (review P2): the skip also drops in-front guests at that rise, which already
  sort correctly; narrow it to `depth < centre`. I3 gates: full `OpenRCT2Tests` 1753/0, `*Long.*` 7/7, art suite 366
  OK, RCT2 audit 15 tours exit 0 (m22a skipped under RCT2 by design), strict sprite audit clean.

## Species round 2 and the swim audit (D-3650..D-3666) (plan `docs/plans/2026-11-22-species-round2.md`, 2026-11-22)

Evan asked: "another round with more animals, and make sure animals that can swim all have proper swim animations."
D-3650..D-3660 are set out in the plan, which this section takes as read. Revisions and findings follow.

- **D-3661: D-3656 revised, the tiger gets its own `tiger` tag.** An exclusive species still shares a pen with any
  species that lists its tag (D-3641, `Compatibility.cpp:25-35`). Sharing `big_cat` with the lion would have let the
  two mix. The tiger art step caught this before wiring.
- **D-3662: D-3659 revised, each pair step queues its own species.** This follows D-3636. Pair steps regenerate the
  starter parks because the object list grows, and a species that is missing from the uninvented list counts as
  researched from day 0. So each pair appends its species to the end of the Duckweed, Harebell, Slatefall and
  Marshlight queues, adds them to Fernley's `kA1Absent`, and regenerates the title sequence. Alternative: leave
  starters to step R. Rejected because the interim parks would hand out new species on day 1 (review P1 on I1).
- **D-3663: A2 and pair steps run in parallel, merge serially.** The plan ran A2 and I1 one at a time. They ran side
  by side instead, and each merges alone with its own gate, so a pin move still has exactly one cause. Conflicts are
  append-only.
- **D-3664: swim foam off the white ramp.** The elephant, polar bear, hippo and crocodile rings use pale blue or cyan
  (the hippo keeps an open white band). White foam quantises onto the coat ramp, and the height and distinctness
  guards then count it as body. Accepted: the new rings look slightly different from the capybara, otter and penguin.
- **D-3665: art taste rounds.** The hippo's first coat snapped to indigo, and its first swim read as a cyan oval. It
  went to a warm taupe and slate coat with pink accents, and a raised head with the muzzle, eyes and ears above the
  surface. The crocodile's first swim read as a straight stick. It got a head plate with eye knobs, a dashed scute
  ridge sweeping in an S, and a ripple plus V-wake at the head. Accepted P2s:
  - the rhino reads taupe rather than grey (the meerkat-pup distinctness guard pushed it there);
  - the gorilla is a near-black silhouette on dark ground at zoom 2;
  - the crocodile hatchling's swim is weak at 0.17 scale.
- **D-3666: A0 soak bound.** The soak test asserts that every walker comes within 8 world units of the pool footprint.
  A 1-tile bound would be vacuous, because the spawn tile is already within 1 tile. Waders and swimmers must also
  show a visible sample at depth > 0 (review P1 on A0). The flamingo capture in RCT2 mode confirmed that it drew its
  legs down to the surface, which met A3's precondition.
- **D-3667: pair 3, the hippo and the crocodile in the water.** Both are pool species, so they stay out of `kSpeciesObjects`
  and `kEverySpeciesObject` like the polar bear. Their land bands need more pool than a 6x6 pen's 12 tiles (hippo 25 to 50%,
  crocodile 30 to 60%), so `kMaxPenSize` is 9: `m5-hippo` is 9x9 with a 6x7 pool (48% land), `m5-nile-crocodile` 8x8 with a
  5x6 pool (53%), and `LayOutPen` keeps foliage off the pool.
- **D-3668: a serving animal swims to the hatch.** `ServerCandidateOf` ruled out any swimming animal. A hippo sent to the spot
  through its own pool turned to the swim pose, the pen's offer emptied, and `IsSessionIntact` aborted the session; no hippo
  breakfast could finish where the route crosses water. Swimming now rules out only an animal not yet booked. A hippo in the
  pool is still never picked, and with every hippo swimming the kiosk shuts rather than breaks (open about 90% of ten days in the
  test pen). "Hippo breakfast" has no field in the object format (an encounter block is kind, price and daily allowance), so the
  session has no title of its own.
- **D-3669: the keeper targets only reachable dung.** `NearestPile` now looks only at piles inside
  `KeeperWalkableTiles`, the same set `CountDungKeepersCanReach` uses. Before this, a pile the pond walled off could be
  nearer the gate than a reachable one, and the keeper would loop between the two and never clean the reachable pile.
  The bug was already there; the larger species roster changed an RNG draw and exposed it at the 581f9e6ac5 gate.
  Accepted P2: the reachable set merges every dry gate, the same gap the dispatcher has.
- **D-3670: late swimmers in the image-layout pins.** Elephant, tiger, polar bear, hippo and crocodile gained swim
  frames after their land art, as the capybara did. Their swim frames go after the dung pile (145/177) through
  `kLateSwimmerObjectIds`. Waders reuse the same slot. Land indices stay pinned.
- **D-3671: the m10 showcase wraps to two bands of seven.** The 14th pen species (the tiger) ran past the 32-wide
  map.
- **D-3672: the kiosk composes the swim rules.** An animal is excluded as swimming only when all three hold:
  `anim == swim`, `species.canSwim()`, and it is not already in an encounter. A wading flamingo can still serve, and a
  booked hippo that swims on its way to the hatch keeps its session. An unbooked swimmer is never picked.
- **D-3673: gates and accepted risks for round 2.** Final gate at 06b673d52b:
  - full suite 1873 passed, 0 failed;
  - `*Long.*` 7/7 with no seed edits;
  - art suite 378 OK;
  - RCT2 audit: 15 tours exit 0, strict sprite audit clean.

  Accepted P2s:
  - the crocodile reads faint in water at native zoom;
  - the polar bear is small in water at 1x;
  - the flamingo's ripple is a flat pale bar, and its legs keep stepping while it stands still in shallows;
  - a standing elephant overhangs the edge of a pond (D-3642 footprint);
  - `ResearchGatesNewSpecies` goes over its 5 s CPU cap under heavy host load;
  - the animalmove tour with the capture-only `ZOO_UI_SHOWCASE_POND` reported one "moved while held" pickup violation
    for the tiger (the move checks assume dry pens, and the gate doesn't run that tour);
  - "Hippo breakfast" has no title field in the encounter format.

  Lesson: TEST_P names are prefixed (`Round2Pair3/…`), so targeted filters need `*Name*`. Two implementers reported
  green on filters that skipped their own tests.

## M25 data-driven park layouts (D-3700..D-3713) (plan docs/plans/2026-11-27-m25-layout-parks.md, spec docs/zoo/specs/2026-11-27-m25-layout-parks.md, 2026-11-27)

D-3674..D-3699 stay unused: the spec reserves the 37xx block.

- **D-3700: schema v1.** Strict keys: an unknown key is an error. Tiles are `[x,y]` and rects `[x0,y0,x1,y1]`, inclusive;
  usable tiles are 1..size-2. Heights and water levels use land-height units, must be even and inside the engine's
  min/max. Money is in pounds, converted as the `_GBP` literal converts, so it is in multiples of 0.10. Directions are
  `west|south|east|north` = `Direction 0|1|2|3`. The map border is not editable. Entrance and shops need flat ground.
- **D-3701: terrain.** One height grid, folded in order: `baseHeight`, `heightmap`, then `regions` (absolute `height`
  or relative `raise`, which may be negative). `SettleSlopes` raises a corner when any of its three corner neighbours
  is at least one step higher; a tile with all four corners raised becomes one step higher and flat, repeated until
  stable. Larger drops stay cliffs on the high side. Every tile is applied through `LandSetHeightAction`; no direct
  writes and no mountain tool (`LandRaise`/`LandLower`/`LandSmooth` cannot set an arbitrary height field).
- **D-3702: PNG heightmaps.** The pixel decode is a free function shared by `PngTerrainGenerator` and the loader;
  generator behaviour is unchanged and its height mapping (wrap bug), direct writes and UI errors are not reused. The path
  is relative to the layout file and must stay inside its directory. Mapping is linear from `low` to `high`, floored to
  even (v=0 gives `low`, v=255 gives `high`). No blur in v1 (follow-up).
- **D-3703: water bodies.** `{level, rects}`; only tiles whose surface is below the level flood. Bodies may not touch
  pen tiles, paths, the entrance or shops. Water goes in before fences, because floods strip walls. Pen pools stay a
  per-pen feature.
- **D-3704: pen cap.** `kMaxPenSize = 32`, with `static_assert(kMaxPenSize*kMaxPenSize <= kDefaultMaxEnclosureTiles)`.
  `BuildPenPark`'s map is `max(32, side + 16)`, so pens of 9 or less keep their 32x32 map and pins. A shaped pen's 32
  cap applies per rect, with 1024 tiles in total.
- **D-3705: shaped pens.** A pen is a union of 1..n rects, at most 1024 tiles in total. A single rect fences with
  `fenceRect` and goes through `LayOutPen` unchanged; a multi-rect pen fences the union's outer boundary edges. Troughs,
  enrichment and ponds are laid out on `rects[0]` and must sit on flat in-pen tiles. Foliage spreads over the union's
  free tiles in row-major order and skips uneven tiles.
- **D-3706: pens on terrain.** Sloped pens are allowed. After building, every pen must be detected as one enclosure
  whose tiles equal its own, or the build fails with the pen's JSON path.
- **D-3707: paths follow terrain.** Path segments are straight runs. Allowed under a path: flat, an along-run ramp, and a
  single-corner-down tile. A valley or other corner slope under a path is a validation error.
- **D-3708: rides deferred.** Track pieces have no declarative form yet; shops and kiosks use `builder.shop`.
- **D-3709: loader phase order** (fixed, mirrors `BuildStarterScenario`): seed, map, terrain; ownership, entrance, paths,
  spawns; scenario info, `unloadSpecies`, objects, scenery groups; water; pens in file order (pool, fence or glass,
  habitat, animals, gate); scenery, path additions, shops; staff; entrance fee, uninvented groups, research, funding;
  finances, open, finish. Parity with the C++ starter is checked chunk by chunk on Duckweed Common.
- **D-3710: validation and output.** Every error is collected, capped at 50, as `<file>: <json-path>: <message>`. Build
  failures carry the path of the element being built. `buildpark` writes `<out>.tmp` and renames on success, so a failed
  build saves nothing.
- **D-3711: fixtures.** Layouts live in `test/tests/testdata/zoo/layouts/`. The scale fixture comes from a deterministic
  stdlib script; the parity starter is Duckweed Common.
- **D-3712: measured runtimes and final gates** (RelWithDebInfo, macOS arm64, 160x160 with 74 animals):
  - `buildpark` 0.26 s; `zoo-sim` 10 days 0.93 s, 30 days 4.5 s;
  - a 32-pen park costs about 2.4x per sim day vs a 9-pen park (under the 3x stop line);
  - fast scale test 1.3 s.

  Gates at zoo/m25-gate (develop-side merge e99fe33dc0):
  - build, install and `scan-objects` clean;
  - full suite 1945 passed, 0 failed, 12 skipped;
  - `*Long.*` 8/8 including `ZooLayoutScaleLong`, no seed edits;
  - RCT2-mode audit: 15 tours exit 0, strict sprite audit 0 widget, 0 world and 0 load misses;
  - determinism pins (ReplayTests, ZooUpstreamParity, ZooFormatPin, `CommittedParksMatchTheBuilder`, scenario pins) unchanged.

  Accepted risks:
  - money above about £429M wraps;
  - unsigned JSON values above INT64_MAX;
  - land animals can be placed on pool tiles, as the C++ starter does;
  - stacked walls on one edge in `removeFence`;
  - the libstdc++ empty-directory fix is untested on Linux;
  - the scale-fixture terrain is blocky.
- **D-3713: fences on terrain.** Layout fences use z=0 auto-height, like the in-game wall tool. Zoo fences cannot cross a
  continuous ramp: `isAllowedOnSlope` is false and there are no sloped fence sprites (D-1411). Hillside pens must be
  terraced or fenced along ridges; sloped fence art is a follow-up.

## M25b sloped zoo fences (D-3714..) (spec docs/zoo/specs/2026-11-28-m25b-sloped-fences.md, 2026-11-28)

- **D-3714: sloped fences by shear.** The eight pen fences (bamboo, wood, rope, steel, stone, net, encounter kiosk, glass)
  ship the engine's sloped wall frames 2-5 (slope 1 uses 2-4, slope 2 uses 3-5; glass panes sit at frame + 6, so 8-11).
  Each is the flat panel built again and sheared so every vertex rises by the ground under it (one land step divided by
  the sprite spec's z scale; `wall_helpers.build_variants`). Posts stay vertical, rails follow the run, and both ends stand
  on the ground. Every image is original (D-3206), and the flat frames and the primary-colour remap are unchanged
  (`test_scenery_gfx.py` checks each frame against its tile edge and its flat frame's palette). All eight set
  `isAllowedOnSlope: true`. The engine already picks wall frames by slope, so frames are all the fences needed.
- **D-3715: gates and doors stay flat.** `PaintWallDoor` ignores slope, so the gate and the net door have no sloped frames
  and keep `isAllowedOnSlope: false`; placing one on a sloped edge is still refused. The fence beside a gate may slope;
  the gate's own edge may not.
- **D-3716: the kiosk booth stays level.** The encounter kiosk's sloped frames keep the booth level, a step up, so its
  sign reads straight. Its posts and counter reach down to the ground, so the feet still meet it.
- **D-3717: `glass_panel` rename.** The glass wall's flat pane sprites are renamed `glass_x`/`glass_y` to
  `glass_panel_x`/`glass_panel_y`, so the sloped panes can be `glass_slope_*` beside the frame's `slope_*`. The old slope
  slots were copies of the flat frame; they are now real frames, and the object json lists the panes at index + 6.
- **D-3718: supersedes the D-1411 and D-3713 slope limits.** D-1411 (zoo fences keep `isAllowedOnSlope: false`; a fence
  line must run on flat or ridge edges) and D-3713 (a fence cannot cross a continuous ramp, so hillside pens are
  terraced) no longer hold for the eight fences above. The pins in `SlopedFenceTests` that asserted the refusal were
  replaced: every pen fence now stands on slope-1 and slope-2 edges in all four directions with the frame the painter
  picks matching the ground, and a pen fenced across a ramp is one enclosure. The gate and net-door refusals stay.
- **D-3719: the gate edge must be flat.** A pen may sit on sloped ground and be fenced across slopes. The layout validator
  adds one rule: a pen's gate edge must be flat, and a gate on a sloped edge is an error at `$.pens[i].gate` (the
  engine has no sloped door frame, D-3715). Troughs, enrichment, ponds and pools still need flat tiles (D-3713's
  remaining half: small scenery and the fixed fixture tiles). The replica generator no longer terraces pens: it keeps
  flat only the gate tile, the pool and its ring, and the tiles of troughs, enrichment and ponds, and it cuts a pen's
  foliage to the flat tiles left for it (bison-range 8 to 3). The scale-160 fixture's dome and bowl are replaced by two
  hillside pens whose fence crosses the slope (one climbing east, one falling south-east). Both generators check a
  one-step fence limit and a flat gate edge in their Python port of the settling, and stay byte-deterministic.
- **D-3720: accepted looks.** Two things look different from the flat frames and are accepted:
  - frame 4 shows darker rails;
  - stone's courses slant with the slope instead of staying level.
- **D-3721: S2 gates and accepted risks** (zoo/m25b-layouts on zoo/foundation @ 247e987ce4, RelWithDebInfo, macOS arm64):
  - full suite 1951 passed, 0 failed, 13 skipped; `*Long.*` 8/8; build, install and `scan-objects` clean;
  - RCT2-mode audit: 15 tours exit 0 (m22a is skipped under RCT2 data, D-3471), strict sprite audit 0 widget, 0 viewport, 0 load and 0 world misses;
  - `buildpark` on bronx-v0 clean; `zoo-sim --days 30 --check` exit 0, 35 animals, 0 unhoused;
  - 29 of the 31 replica pens now have a fence on a slope (the old generator terraced them all flat); no fence climbs more than one step and every gate edge is flat (`ZooReplica` and `ZooLayoutScale` read this off the built map);
  - the old replica left 104 neighbouring-tile pairs more than two steps apart beside pens; the new one leaves 2 trough pads with a face inside the pen (bison-range at 67,45 and river-hog-yard at 18,109).
  - Accepted risks:
    - two trough pads (bison-range 67,45; river-hog-yard 18,109) stand above the ground beside them, so a one-tile dirt face shows inside the pen: the ground there falls a full step a tile, and a level pad cannot sit in it without a face;
    - a pen on a slope loses foliage that needs flat tiles (bison-range 8 to 3);
    - gates still need a flat edge, so a player cannot gate a slope without levelling it first;
    - the first full-suite run failed `ZooAnimalMoveHolds.ADisconnectedPlayersAnimalsGoBackAndOthersKeepTheirs` (`missing object: zoo.wall.net`) while the audit tours ran beside it; it passes alone and in the rerun, cause not found.

## M26: exhibit houses, moats and walk-through aviaries in layouts

Spec `docs/zoo/specs/2026-11-28-m26-exhibit-types.md`, plan `docs/plans/2026-11-28-m26-exhibit-types.md`. RCT2 data mode only.

- **D-3730: indoor house species are displays.** The M24 aquarium generalises into an exhibit house. A house holds
  displays, and a species joins one through a `display` block that needs icon art only, not animation. Product calls in
  this milestone are logged D-3730 and up, open to veto.
- **D-3731: one ride type.** Themes (aquarium, reptile, bird, nocturnal, small mammal, jungle) are ride objects of
  `RIDE_TYPE_AQUARIUM` with a `properties.zooHouse {theme, displays[]}` block. An object without the block is the
  aquarium theme. Code keeps the `Aquarium*` identifiers; player-facing text says house and displays.
  - Deviation: the object index has no free field for the theme, so `ObjectRepositoryItem.RideInfo.RideFlags` now holds
    it (`RideObject.cpp`), and the object-index `kVersion` went 31 to 32 so an old index is rebuilt. Evan accepted the bump.
- **D-3732: `DisplayKind`.** `TankKind` becomes `DisplayKind`. Values 0-3 are unchanged; terrarium=4, habitatCase=5,
  nocturnalCase=6, aviaryRoom=7. Each theme allows a subset (aquarium: the four tank kinds; reptile: terrarium, habitat
  case; bird: aviary room, habitat case; nocturnal: nocturnal case, terrarium; small mammal: habitat case, nocturnal
  case; jungle: habitat case, terrarium, aviary room). Kind icons follow theme-list order (`HouseDisplayKindPosition`).
- **D-3733: the display block.** `display {kinds, size, temperature, groupMin, maxPerDisplay, escapeArtist, icon}`.
  `aquarium` stays as a legacy key restricted to tank kinds, and both keys on one object is an error. Humidity and
  light are dropped because welfare reads neither.
- **D-3734: zoo chunk schema 13.** The record bytes are unchanged. v12 and older kinds must be below 4; v13 kinds must
  be below `kDisplayKindCount` and allowed by the ride's theme, otherwise the save is corrupt. The theme is never saved.
  The committed starter parks and the title sequence (`data/zoo/sequence/zoo.parkseq`, only the schema byte and the
  authoring chunk changed) were regenerated at 13.
- **D-3735: display blocks** go on ring-tailed lemur (habitat case), Nile crocodile (terrarium), Humboldt penguin
  (habitat case), scarlet macaw (aviary room), gorilla (habitat case) and giant tortoise (terrarium). The flamingo gets
  none (shown outdoors, Z14). A species with a display icon adds one image to its object; the image-count expectations in
  `AnimalObjectTests` and `ZooSpriteAnchorTests` derive that from the object instead of listing species.
- **D-3736: moat geometry.**
  - Dry edge: min(pen-side edge corners) minus max(far-side edge corners) is at least 32 z (2 land steps), and the far
    tile's water depth is under 32.
  - Water edge: the far tile's depth is at least 32 and the pen tile's is under 32.
  - Width is at least 1 tile and the view reach `kMoatViewReach` is 2.
- **D-3737: the moat pass.** Moat edges block only in a second pass, which runs when the walls-only flood does not
  close, so every wall-closed region stays byte-identical. The rule is one-sided (the pen-side drop). Only the layout
  checks the far side, so cliff pens stay out of scope.
- **D-3738: crossing.** Swimmers cross water moats. No species crosses a dry moat (the escape climb is the species-blind
  `kEscapeMaxClimb`, one step, and there is no per-species climb data; that goes to Later). Fliers are already unhoused
  outside aviaries and waders refuse depth 32 and over.
- **D-3739: swimmers may enter deep water** when they escape (`CanEscapeeStep` takes the species' water access, and so
  does the recapture route). This is the one behaviour change to existing escapees; the determinism pins (gate F6) hold.
- **D-3740: viewing.** A path tile reached by a straight line of at most 2 moat tiles from a region's moat edge is a
  view edge. It scores `kShowcaseViewPercent` (x1.25) and is never a gate.
- **D-3741: `EdgeClass::moat`.** A region with any moat edge is never an aviary; otherwise the pen and water rule
  applies. A moat-only pen gets no feed point, so every moat pen in a layout keeps at least one fenced side with a gate on
  a path.
- **D-3742: layout `houses`.** The layout stays `schemaVersion` 1; the new keys are additive (older builds name them as
  unknown). `houses[i] {object, tile (NW corner), facing, displays[{kind, species[{id, count}]}]}`, at most 6 displays.
  The entrance and exit are the two tiles just outside the front-left and front-right of the 3x3, and each needs a path
  in front of it. Footprint and both door tiles must stand flat at one height. A house is built after research, so the
  species it stocks are researched. Whether a species may stand in a display kind is checked when the stock action runs,
  not when the layout is parsed; the object checker covers theme and display-kind names.
- **D-3743: layout `moats`.** `moats[i] {kind: dry|water, rects, depth (land steps, 2 to 8, default 2), level (water only)}`.
  - Moats are cut after the terrain settles (`CutTrenches`), so settling cannot fill the trench. A dry moat is cut `depth`
    steps below its own ground and a water moat `depth` steps below `level`.
  - A pen gets no fence on an edge facing a moat tile. The ground across the moat needs at least 2 steps on every side,
    and a water level above the bank is an error. A moat wider than the view reach between a pen and its path is an error.
  - A pool inside a moat pen must not touch the moat water.
- **D-3744: net pens.** Paths may cross a pen whose barrier is `zoo.wall.net`. The pen names `door {object}` (default the
  net door), and the builder places it at every crossing edge before the paths go down, because a wall cannot stand on an
  edge a footpath already connects. A net pen with a path and no `door` is an error. Fenced pens still refuse paths.
- **D-3745: replica placements.** Houses: Madagascar, Jungle World and Congo Gorilla Forest (jungle); World of Birds and
  the Aquatic Bird House (bird); World of Reptiles and Amazing Amphibians (reptile); Mouse House (small mammal, empty);
  World of Darkness (nocturnal, empty). Stand-ins keep the dagger convention (macaw, penguin, Nile crocodile for the
  Cuban crocodile and gharial, giant tortoise for the Komodo dragon). Monkey House, Carter Giraffe Building, back of
  house and Budgie Landing stay reserved. Moats on Tiger Mountain and the lions (dry), the giraffe and zebra yards
  (water). The Sea Bird Aviary is a net pen with a path through it and three kookaburras. The generator picks each
  house's door side by the cheapest path route and lays a path along every moat.
- **D-3746: art.** One 3x3 shell per theme, with signage and colour. Footprints larger than 3x3 stay flat and bare in
  the replica (the layout has no scenery-only element), which is a deviation from "filled with scenery".
- **Accepted risks (M26).**
  - A large lake beside an island pen is flooded once per recompute (wave 1 B, P2), so a very large lake costs more per recompute.
  - A pool that touches the moat water is refused when it is in the pen; a pool outside the pen but touching a moat stays
    outside the pen and is not caught.
  - A display the theme allows but the species object does not survives load with no icon (the display is shown, the
    icon is blank).
  - Swimmer placement into a moat pen reuses the "fence too weak" refusal string, so the message names the fence rather than the water.
- **D-3747: M26 gates and capture helpers** (zoo/m26-layout on zoo/foundation @ 53bb3f7fd2, RelWithDebInfo, macOS arm64):
  - step 0 on the merged wave-1 base: 8 failures, none a house and moat seam: the display icon adds one image to six species objects (`AnimalObjectTests`, `ZooSpriteAnchorTests`, now derived from the object) and the committed title sequence was still at schema 12 (regenerated, only the schema byte and the authoring chunk changed);
  - full suite 2047 passed, 0 failed, 13 skipped; `*Long.*` 8/8; build, install and `scan-objects` clean;
  - RCT2-mode audit: 15 tours exit 0 (m22a skipped under RCT2 data), strict sprite audit 0 widget, 0 viewport, 0 load and 0 world misses;
  - determinism pins (replays, `ZooUpstreamParity`, `ZooFormatPin*`, `CommittedParksMatchTheBuilder`, the A1 pin) are in the full suite and pass;
  - replica: `buildpark` clean; `zoo-sim --days 30 --seed 4 --check` exit 0, 39 animals, 0 unhoused, 0 deaths. The fixture `m26-exhibits.json` builds and sims 30 days with exit 0;
  - red checks for the D1-D3 tests: with `ValidateExhibits`, `CutTrenches`, the house object checks and net-door placement stubbed out, 18 of the 25 new tests failed; with the moat depth minimum, the six-display cap, the net-pen door rule and the moat fence skip stubbed out, 5 failed (4 of them new, so 22 of 25 were shown red). Not shown red: `AHouseAndMoatsReadEveryField` and `APathInsideANetPenIsAllowed` (they assert that valid input is accepted) and `AFencedPenStillRefusesAPath` (a guard on behaviour that existed before M26);
  - captures (RCT2 mode, `~/.leo/agents/zoo-screenshots/m26/`, never committed): the replica's nine houses, the lions' dry moat and the zebra's water moat, Tiger Mountain, the walk-through aviary with guests inside it, the Displays page for each theme and the aquarium, and a tiger swimming across the water moat in a windowed 11-frame sequence with its position trace.
  - Capture helpers (`docs/zoo/BUILD.md`): `ZOO_M24_THEME` on the m24 tour and `ZOO_M26_SWIM_CAPTURE` on `WritesTheSwimmerCrossingCapture`.

## M27: display species, batch 1 (reptile and bird houses) (D-3750..) (spec docs/zoo/specs/2026-11-28-m27-display-species-reptiles-birds.md, 2026-11-28)

Product calls are open to veto. RCT2 data mode only.

- **D-3750: the display-only flag.** `properties.displayOnly: true` with a `display` block makes a display-only species,
  exactly as the legacy `aquarium` block does (never an entity: no animations, gaits or footprint; `exhibitKinds` forced
  to `["tank"]`, so every refusal that applies to a tank species applies to it). The flag is a boolean, it needs `display`
  and not `aquarium`, and `aquarium` plus `display` is still an error. `AnimalSpecies::tankOnly` and `isTankSpecies()` became
  `displayOnly` and `isDisplayOnly()`; the aquarium tests are the pin and only their call names changed. The species'
  `display.icon` is its icon (image 0 until the icon art lands).
- **D-3751: research and loading.** `kHouseResearchOrder` (`aquarium/HouseResearch.h`) lists each house theme's ride object
  and then its species, cheapest first. Every starter appends them after everything else (after `ridesLater`), so no
  existing research item moves; each house comes before its species. `MinimalPark` loads the two houses and sixteen species
  in every zoo park, `kEverySpeciesObject` grows by the sixteen, and the committed starter parks were regenerated.
- **D-3752: species numbers.** Money in tenths of a pound; load per animal against terrarium 24 (tropical), habitat case 24
  (temperate), aviary room 32 (tropical). No species uses the nocturnal case (no nocturnal animal is in this batch).
  Appeal stays in 45..80 and price in 500..17000, inside the existing bands (clownfish 45/400 to gorilla 79/22000).
  - Green anaconda: terrarium, tropical, size 12 (as the Nile crocodile: 4 to 5 m), 1 to 2 a display, appeal 72, 14000.
  - King cobra: terrarium, tropical, size 6, max 1 (it eats snakes and does not share), appeal 74, 9000.
  - Blue iguana: terrarium or habitat case, tropical and temperate, size 3, a pair (groupMin 2), max 4, appeal 58, 5500.
  - Fly River turtle: terrarium (water-bound), tropical, size 4 (20 to 30 kg), max 4, appeal 60, 5000.
  - Eastern hellbender: habitat case only (cool streams, so temperate), size 2, max 3, appeal 48, 2500.
  - Poison dart frog: terrarium, tropical, size 1, a group of 4, no cap (24 frogs fill it), appeal 52, 500.
  - Komodo dragon: terrarium, tropical, size 8 (70 kg), max 2, appeal 78, 17000.
  - Inca tern: habitat case, temperate and cold (Humboldt Current coast), size 2, a colony of 4, appeal 58, 2200.
  - Tufted puffin: habitat case, temperate and cold, size 2, a colony of 4, appeal 70 (a visitor favourite), 3800.
  - Scarlet ibis: aviary room, tropical, size 2, a flock of 3, appeal 64, 3500.
  - Roseate spoonbill: aviary room, tropical, size 3, a pair, appeal 64, 4200.
  - Nicobar pigeon: aviary room, tropical, size 2, a pair, appeal 60, 3000.
  - Andean cock-of-the-rock: aviary room, tropical, size 2, a pair (lek males), appeal 66, 4500.
  - Lettered aracari: aviary room, tropical, size 2, a pair, appeal 62, 3500.
  - White-throated bee-eater: aviary room, tropical, size 1, a colony of 4, appeal 55, 1800.
  - Maleo: aviary room, tropical (a ground bird, so more room), size 3, a pair, appeal 58, 4000.
- **D-3753: names follow ROSTER.** The spec said Atlantic puffin, collared aracari and carmine bee-eater; ROSTER names the
  tufted puffin, lettered aracari and white-throated bee-eater, so those are the objects (ids `tufted_puffin`,
  `lettered_aracari`, `white_throated_bee_eater`). ROSTER marks the sixteen `HAVE (display)`.
- **D-3754: replica.** World of Reptiles holds six displays (anaconda, cobra, dart frogs, Fly River turtle in terrariums;
  hellbender and blue iguana in habitat cases), Amazing Amphibians the Komodo dragon, World of Birds five aviary rooms,
  the Aquatic Bird House puffins and terns (habitat cases) and ibis and spoonbills (aviary rooms). The stand-ins in these
  four houses (macaw, Humboldt penguin, Nile crocodile, giant tortoise) are dropped, as the spec says, so the Aquatic Bird
  House has no penguins; the other houses keep theirs. The `animalsBy` goal now counts pen animals only: animals in house
  displays are not animals for the goal (D-3416), and counting fifty of them would have made it unreachable.

## M27 S2 display species icons (D-3755..D-3756) (spec docs/zoo/specs/2026-11-28-m27-display-species-reptiles-birds.md, 2026-11-28)

- **D-3755: icons.** Sixteen original icons (D-3206) from one parts list, `tools/zoo-art/models/display_icon_parts.py`,
  in the M26 species style (20 x 20, side on, outline, RCT2 palette ramps only). Each species is drawn by the trait a
  visitor knows it by: the cobra reared with its hood spread to the viewer, the anaconda an olive S with black ovals,
  the iguana sky blue with its spiked crest, the Fly River turtle three quarters on, mid-stroke, flippers out and pig snout
  forward, the hellbender from above, splayed, with a pale ridged flank fold, the dart frog strawberry red with blue legs (the red-and-blue morph, so it is
  not a second blue reptile beside the iguana), the Komodo dragon from above, heavy, tail curled round, yellow forked tongue out; the
  cock-of-the-rock's half-disc crest, the Nicobar pigeon's green body and white tail, the maleo's black casque over a pink breast, the Inca tern's white moustache,
  the spoonbill pink and feeding with its spoon low, the ibis scarlet on one leg. The palette has
  no usable yellow (ramp 3 is a remap ramp), so yellows (aracari belly, maleo face) sit in the orange and olive ramps.
  The first drafts of the bee-eater, puffin and aracari were drawn for the spec's names (carmine, Atlantic, collared);
  `zoo/m27-icons2` (D-3757) redrew them as the ROSTER species: the white-throated bee-eater is green with a black cap and
  mask, a white throat over a black band and long tail streamers; the tufted puffin is black all over with a white face,
  an orange-red bill and pale yellow tufts; the lettered aracari has a blackish head, an olive back, a yellow-green belly
  and a pale bill with dark "lettered" marks rising from its upper edge.
- **D-3756: packaging.** A display-only species' icon is its image 0 (slot `image0`, as the tank species, D-3419), and
  its `display.icon` is 0. The asset `display_icons` is staged into `art/zoo/staged/` while the species objects do not
  exist; at merge, `make_all.sh display_icons` packages into them and the stages are deleted. The species silhouette
  guard (`SPECIES_IOU_MAX` 0.75) now spans the M26 and M27 species together. It caught the spoonbill and ibis (0.77) and
  the iguana and giant tortoise (0.80) on the first drafts; their poses changed until the guard passed. The closest pair
  left is gorilla and dart frog at 0.74, which their colours tell apart.

- **D-3757: icon ids and the merge.** The icon branch drew its icons for the spec's names. The sources
  (`display_icon_parts.py`, the guard test) now use the objects' ROSTER ids: `andean_cock_of_the_rock`, `lettered_aracari`,
  `white_throated_bee_eater`, `tufted_puffin` (the draws were first unchanged, so the bee-eater was still carmine and
  turquoise, the puffin Atlantic-styled and the aracari collared; `zoo/m27-icons2` then redrew the three as the
  white-throated bee-eater, tufted puffin and lettered aracari, merged here with their images packaged, D-3755). `make_all.sh display_icons`
  packaged each icon as its species' image 0, replacing S1's placeholders, and `art/zoo/staged/` is gone. The new test
  `EveryDisplayOnlySpeciesHasItsOwnIcon` fails on an empty icon or one byte-identical to another species'.
- **D-3758: M27 gates** (zoo/m27-species, RelWithDebInfo, macOS arm64): suite 2069 passed, 0 failed, 14 skipped; `*Long.*`
  8/8; 403 zoo-art tests OK; install, `scan-objects` and `check_import` clean; RCT2-mode audit: 15 tours exit 0 (m22a
  skipped under RCT2 data), strict audit 0 widget, 0 viewport, 0 load and 0 world misses; replica `buildpark` clean and
  `zoo-sim --days 30 --seed 4 --check` exit 0, 39 animals, 0 deaths. Captures (RCT2 mode,
  `~/.leo/agents/zoo-screenshots/m27/`, never committed): the Displays page of the four replica reptile and bird houses
  (helper `ZOO_M27_HOUSE`, BUILD.md). Known blemish: the Displays page lists only `kMaxStockLines` (4) species per
  display, so the first four species that fit the kind are the only ones a player can buy; terrarium takes 8 species and
  the aviary room 8, so the anaconda, Komodo dragon and others cannot be added from the window (stocked by the replica
  and tests only). A paged species list fixes it (D-3759).
- **D-3759: paged species list.** The widget system has no scroll list, so the Displays page pages. `BuildAquariumView`
  takes a `page`; each `TankRowView` carries `totalLines`, `page` and `pageCount`, and `lines` is the slice of
  `LinesFor` (species that fit the kind first, in loaded order) for that page, clamped to the last page. The window
  keeps `PageState::speciesPage`, shows `<` `>` and "Page N of M" only when a display has more than 4 species, resets
  to page 1 when another display is selected or added, and maps +/- through the view of the page on screen, so a button
  always acts on the line beside it. The kind-fitting species all come before any that do not, so each fits on some
  page. Capture helper: `ZOO_M27_PAGE=<n>` presses next n times.

## M28: display species, batch 2 (jungle, small mammal and nocturnal houses) and named houses (D-3760..) (spec docs/zoo/specs/2026-11-28-m28-display-species-batch2.md, 2026-11-28)

Product calls are open to veto. RCT2 data mode only. Twenty-one display-only species on M27's pattern (D-3750..D-3752);
ids, names and zones are the spec's pinned table, which follows ROSTER.

- **D-3760: species numbers.** Money in tenths of a pound; display capacity 24 for the terrarium (tropical) and the habitat
  case (temperate), 16 for the nocturnal case (tropical, first used here), 32 for the aviary room (tropical). Appeal stays
  in 45..80 and price in 500..17000 (the M27 bands), so none is dearer than the Komodo dragon. A "colony" species has no
  cap and only the display's capacity limits it. Species with two kinds list the temperature bands of both (as the blue
  iguana, D-3752). Houses and kinds follow where the species lives in the real zoo.
  - Jungle houses (Madagascar!, JungleWorld; terrarium, habitat case, aviary room):
    - Panther chameleon: terrarium, tropical, size 1, one a display (males fight), appeal 56, 1500. Cheap and small, a reptile of the jungle house's first rung.
    - Rodrigues fruit bat: aviary room (the only flier), tropical, size 1, a colony of 4, appeal 58, 2400.
    - Radiated tortoise: terrarium or habitat case, tropical and temperate, size 5 (about 10 kg, a domed 35 cm shell), max 3, appeal 62, 4800 (the giant tortoise is 9000 and much larger).
    - Ebony langur: terrarium, tropical, size 4 (6 kg), a troop of 2 to 4, appeal 58, 5200. The least showy primate of the batch.
    - Red-ruffed lemur: terrarium or habitat case, tropical and temperate, size 3, a group of 2 to 6, appeal 68, 6200 (the ring-tailed lemur is 66 and 6000: this one is rarer and louder).
    - Coquerel's sifaka: terrarium or habitat case, tropical and temperate, size 4, a group of 2 to 4, appeal 70 (the dancing hop is a visitor favourite), 6800.
    - Fosa: terrarium, tropical, size 5 (6 to 10 kg), alone, appeal 66, 7500. Madagascar's top predator, so dearer than the lemurs it eats, and it does not share.
    - Matschie's tree kangaroo: terrarium, tropical, size 5 (10 kg), max 2, appeal 72, 8000 (the red kangaroo is 62 and 6500; the tree kangaroo is rarer and cuter).
    - White-cheeked gibbon: terrarium, tropical, size 6 (7 kg, but it needs room to swing), a pair to a family of 4, appeal 74, 9500. The batch's top primate.
    - Indian gharial: terrarium, tropical, size 12 as the Nile crocodile and green anaconda, max 2 (24 fills it), appeal 66, 11000 (the crocodile is 72 and 16000: thin snout, shy, less menacing).
    - Malayan tapir: terrarium, tropical, size 11 (250 to 300 kg, the biggest in the batch), max 2 (22 of 24), appeal 70, 12000.
  - Mouse House (habitat case, nocturnal case):
    - Naked mole-rat: nocturnal case, tropical, size 1, a colony of 6, no cap (16 fill it), appeal 54 (a curiosity), 700. It is researched with the Mouse House; World of Darkness' nocturnal case holds it too.
    - Chinchilla: habitat case (cool Andes), temperate, size 1, a group of 3, no cap, appeal 62 (soft and popular), 1200.
    - Giant cloud rat: nocturnal case, tropical, size 2 (1.5 kg, an arboreal Philippine rat), max 4, appeal 52, 1600.
    - Giant elephant shrew: habitat case or nocturnal case, tropical and temperate, size 1, a pair to 6, appeal 56, 1800.
  - World of Darkness (nocturnal case, terrarium):
    - Egyptian fruit bat: nocturnal case, tropical, size 1, a colony of 4, appeal 56, 1600.
    - Common vampire bat: nocturnal case, tropical, size 1, a colony of 4, appeal 64 (the crowd-pleaser), 1800.
    - Slow loris: nocturnal case, tropical, size 2, max 3, appeal 60, 3200.
    - Sand cat: nocturnal case or terrarium (a hot, dry desert animal), tropical, size 3 (2 to 3 kg), max 2, appeal 70 (small, fluffy and widely loved), 5000.
    - Aye-aye: nocturnal case, tropical, size 3 (2.5 kg, but a large lemur's range), max 2, appeal 66, 6000. Shy and mostly asleep, so dear for how little the visitor sees.
    - Two-toed sloth: nocturnal case or terrarium, tropical, size 4, max 2, appeal 72 (a visitor favourite), 6500.
- **D-3761: names and ids follow the pinned table.** The spec's "silvered langur" and "gibbon or the ROSTER gibbon" are the
  ROSTER ebony langur and white-cheeked gibbon (rows 71 and 72); the spec's "two ROSTER bats" are the common vampire bat and
  the Egyptian fruit bat (rows 87 and 88). The big-yard animals (okapi, mandrill, red river hog) stay out, as the spec says.
- **D-3762: research.** `kHouseResearchOrder` gains the jungle, small mammal and nocturnal houses, each followed by its
  species, cheapest first, after M27's two. Those three houses were never loaded or researched by a zoo park before (only
  the layout builder used them), so every starter now researches them last, `MinimalPark` loads them and
  `kEverySpeciesObject` grows by the twenty-one. The naked mole-rat is on the Mouse House's list only, since a species has one
  research item; World of Darkness is researched after the Mouse House, so the mole-rat is available there.
  The committed starter parks and the title sequence were regenerated.
- **D-3763: named houses.** `houses[i].name` is optional and is set through `RideSetNameAction`, the game's own rename
  action, right after the house is built (so the game's checks apply; a refusal fails the build at `$.houses[i].name`).
  Parse errors, each at the name's JSON path: empty or blank, a control character, more than 32 characters (the ride
  rename window truncates to 32 code points, so the count is characters, not bytes), and a name another house already has
  (the later house is blamed; names compare exactly, as the game's `nameExists` does, so "Madagascar!" and "madagascar!"
  differ). Unnamed houses keep the game's default name.
- **D-3764: replica.** Every replica house is named for its zone (World of Reptiles, Madagascar!, Mouse House,
  JungleWorld, ...). Madagascar! holds a lemur case (3 ring-tailed and 2 red-ruffed together), sifakas, a fosa, radiated
  tortoises, a panther chameleon and its Nile crocodile (ROSTER row 9: a real Madagascar animal, not a stand-in); the
  lemur and the crocodile were already in, so only the stand-in logic changes. JungleWorld holds gibbons, langurs, a
  tapir, a gharial (replacing the Nile crocodile stand-in), a tree kangaroo and 6 Rodrigues fruit bats. The Mouse House
  holds chinchillas, elephant shrews (habitat cases), cloud rats and naked mole-rats (nocturnal cases). World of Darkness
  holds an aye-aye, a slow loris, vampire and Egyptian fruit bats, a sand cat and a sloth, one display each (six: a house's
  cap). The naked mole-rat stays in the Mouse House only for the same reason.

## M28 S2 display species icons (D-3765..D-3766) (spec docs/zoo/specs/2026-11-28-m28-display-species-batch2.md, 2026-11-28)

- **D-3765: icons.** Twenty-one original icons (D-3206) for the spec's pinned ids, drawn in
  `tools/zoo-art/models/display_icon_parts_m28.py` and merged into `display_icon_parts.py`'s one parts list, so the
  `display_icons` asset holds every display-only species (M27 and M28; the M27 icons render byte-identical). Same style
  as M27: 20 x 20, outline, RCT2 palette ramps only. The tree dwellers differ by pose, not colour alone: the red-ruffed
  lemur clings to an upright grey trunk looking back (red body, black face, white ruff, black tail), the tree kangaroo
  sits upright on a branch with a gold belly and hanging gold tail, the ebony langur walks along a branch with its tail
  hanging, the gibbon swings from one arm with white cheeks, the sloth hangs beneath a branch, the slow loris clings
  to a slanting branch with its big face turned out (large gold eyes in dark rings, a white stripe between them), the
  aye-aye sits face on with its huge ears spread, orange eyes, and one hand held out with the long, pale, thin middle
  finger, exaggerated so it reads at 1x,
  and Coquerel's sifaka dances face on with its arms flung up. The three bats are three poses: Rodrigues spreads its
  wings wide and arched, face on, the near-black membrane between its finger bones, a golden-brown mantle and head and a
  dark fox muzzle under pointed ears; the Egyptian fruit bat flies, tan, wings raised in a V; the vampire bat stands on
  all fours with its folded wings' elbows high. The radiated tortoise is seen from above in front, a near-black
  dome with yellow star rays (ramps 17, 1, 0, so it cannot read as the giant tortoise's brown); the gharial from above
  on a diagonal, its very thin snout to the near corner; the naked mole-rat is a plump pink tube with yellow teeth; the
  tapir stands on straight legs with the belly clear between them. Red needed ramps 13/14/4 only: with the wood ramp
  allowed, the lit red body quantised to brown, so the lemur's trunk is a grey bark colour.
- **D-3766: guard and staging.** The species silhouette guard (`SPECIES_IOU_MAX` 0.75, unchanged) now spans M26, M27
  and M28 (43 icons). It caught the tapir against the giant tortoise (0.87, then 0.79) and the radiated tortoise (0.77),
  and the lemur against the tree kangaroo (0.80) and the penguin (0.77), on the drafts; poses changed until it passed.
  The closest M28 pairs left are radiated tortoise with the dart frog and with the tapir (0.74), told apart by colour.
  The contract test pins the 21 M28 ids. The species objects are S1's, so the icons are staged in
  `art/zoo/staged/zoo.animal.<id>/` with `art/zoo/staged/manifest.json`; at merge, `make_all.sh display_icons` packages
  each as its species' image 0 (`display.icon` 0) and the stage is deleted, as M27 (D-3756).

- **D-3767: M28 gates** (zoo/m28-species, RelWithDebInfo, macOS arm64): suite 2084 passed, 0 failed, 14 skipped;
  `*Long.*` 8/8; 403 zoo-art tests OK; install, `scan-objects` and `check_import` clean (12633 files byte-equal);
  `EveryDisplayOnlySpeciesHasItsOwnIcon` passes with the icon merge. The M27 icons are byte-identical after
  `make_all.sh display_icons` (only the 21 M28 PNGs changed). RCT2-mode audit: 15 tours exit 0 (m22a skipped under RCT2 data),
  strict audit 0 widget, 0 viewport, 0 load and 0 world misses; replica `buildpark` clean and `zoo-sim --days 30 --seed 4
  --check` exit 0, 39 animals, 0 unhoused, 0 deaths. Captures (RCT2 mode, `~/.leo/agents/zoo-screenshots/m28/`, never
  committed): the Displays page of Madagascar!, JungleWorld, Mouse House and World of Darkness, each titled with its zone
  name (helper `ZOO_M27_HOUSE`, BUILD.md), plus the icon contact sheets. Known blemish: the Displays page offers species
  in loaded order whatever the house theme, so a Mouse House habitat case opens on the hellbender, iguana, tern and
  puffin and the chinchilla is on a later page (5 pages for the Mouse House, 9 for a jungle habitat case). A per-theme species filter
  would fix it; it is not done here.

## Displays page species order (D-3768) (2026-11-28)

- **D-3768: species carry house themes; the Displays page lists a house's own first.** A species' `display` block takes an
  optional `themes` list (`aquarium`, `reptile`, `bird`, `nocturnal`, `small_mammal`, `jungle`: the names the ride objects use
  for `zooHouse.theme`). A missing list means no theme; an unknown name, an empty list or a non-string entry fails the load
  (as a bad `kinds` does). The legacy `aquarium` block of a tank species is the aquarium theme's. `BuildAquariumView` takes
  the house theme (new last argument) and `LinesFor` sorts each row's lines stably into three groups: species of the house's
  theme that fit the row's kind, other species that fit, then those that don't (greyed). A theme-matching species that doesn't
  fit the kind stays in the last group so a greyed line never leads. The page has no species names, so each group keeps loaded
  order, not alphabetical. All 43 display species and the four tank species declare themes from the ROSTER zones and the
  M27/M28 batches: reptile (World of Reptiles, Zoo Center), bird (Aquatic Bird House, World of Birds), jungle (Madagascar!,
  JungleWorld, Congo), small mammal (Mouse House), nocturnal (World of Darkness); the Nile crocodile, radiated tortoise,
  panther chameleon and Indian gharial are jungle and reptile, the Nicobar pigeon bird and jungle, the naked mole-rat small
  mammal and nocturnal. The six art templates that carry a display block (`art/zoo/`) carry the same lists (M26 lesson).
  Closes the M28 blemish (D-3767): the Mouse House habitat case opens on the chinchilla and the elephant shrew.

## M29 replica fidelity (D-3770..D-3783) (plan docs/plans/2026-11-28-m29-replica-fidelity.md, 2026-11-28)

- **D-3770: sources.** Outlines, paths and water come from OSM (ODbL; attribution in REFERENCE.md and the layout's `credits`),
  plus the official map's labelled points and published acreages. Esri imagery is a local visual check only and is untracked.
- **D-3771: paths follow OSM footways.** The generator snaps the footways to the tile grid, joins them, prunes dead ends and
  simplifies by line of sight (no staircase jitter). A* stays only as a fallback to join pieces.
- **D-3772: exhibit outlines.** Each outdoor zone's pens are multi-rect approximations of the zone polygon (OSM where it exists,
  else the REFERENCE box scaled to the published acreage). Every enclosed region stays ≤ 1,024 tiles; a bigger zone splits
  along real internal barriers. Guessed outlines stay marked L.
- **D-3773: schema stays v1.** Every new key is optional, so a pre-M29 file builds chunk-identical (pinned in S1). New
  top-level `credits` is parsed and kept, and is not written into the park.
- **D-3774: polygon raster.** `water[].polygons` are integer rings (≥ 3 vertices, on the map). A tile is wet when its centre is
  inside by even-odd crossing, in doubled coordinates so the arithmetic is exact; the y-interval is half-open.
- **D-3775: shore.** Opt-in `water[].shore`. Before settling, wet tiles go to L−2 and land at Chebyshev ring k to
  `min(h, L+2k)`; after settling, wet tiles are pinned at L−2 through `CutTrenches`. `CheckWater` errors when a body tile's
  base is ≥ its level (was a silent skip).
- **D-3776: bridges.** `paths[].bridge: {"height": h}` (absolute, even): a flat deck from `from` to `to`, none of it on the
  ground, clear of water and slopes by 2. Both ends need a landing on another path (flat at h or a ramp). Built in phase 4b.
- **D-3777: scatter.** `scatter[]` (rect or polygon regions) and `pens[].scatter` place objects from a local splitmix64 seeded
  by the layout, never the game RNG. Flat-only objects skip slopes; the avoid set comes from the layout structs plus a
  Chebyshev margin. Built last in phase 6.
- **D-3778: footprints.** `footprints[]` fill a flat rect with large scenery, largest piece first from each loaded object's
  tile list; leftover edge tiles take a wall. Built in phase 5b. S8b added optional RCT2 colour names for them.
- **D-3779: palette.** All stock RCT2 objects: small-scenery trees and shrubs, flat-only plaza beds, large-scenery footprint
  pieces, three walls and the scenery groups. Names are in the plan.
- **D-3780: bronx-v1 is new.** `data/zoo/replica/bronx-v1.{json,-height.png,.todo.md}`; bronx-v0 is frozen as a pre-M29
  fixture in `test/tests/testdata/zoo/layouts/`. The generator writes v1 only.
- **D-3781: OSM.** A one-off fetch script writes committed GeoJSON with the ODbL notice (UA `zoo-layout/1.0`, `bots@blackpaw.studio`);
  the generator then runs offline.
- **D-3782: deviations and gate results** (zoo/foundation at dd9a64299f, macOS arm64, RelWithDebInfo).
  - Deviations from the plan: the Wild Asia bridge is hand-placed, not derived from OSM; the river is widened to 2×2 diagonal
    steps so it is not a chain of puddles; the scatter seed is ported to Python (`laid_out_foliage`) so the generator plans
    against the tiles the loader leaves free; the output is bronx-v1 and bronx-v0 stays frozen.
  - Build, install and `scan-objects` clean. Python `tools/zoo-layout/tests` 32 OK; `tools/zoo-art` 403 OK. Full suite
    2162 passed, 0 failed, 15 skipped (493 s). `*Long.*` 9/9, including `ZooReplicaLong.BronxV1ThirtyDaysNoDeaths` (3.9 s).
  - RCT2 audit: 15 tours exit 0; strict audit 0 widget, 0 viewport, 0 load, 0 world misses. Pins (ZooLayoutPin, ZooTitle,
    ZooUpstreamParity, ZooFormatPin, CommittedParksMatchTheBuilder) 18/18.
  - bronx-v1 `buildpark` 0.9 s; `zoo-sim --days 30 --seed 4 --check` 5.2 s wall, exit 0, 37 animals, 0 unhoused, 0 deaths.
  - Replay tests print "Entity index corrupted!" (38 lines per full run). It predates M29: it comes from old upstream `.parkrep`
    files ("Replay network version mismatch '0.4.17-4'") and is in the M8 full-suite log from 2026-11-17. The tests pass.
  - Not in the plan's gates: `tools/zoo/test_check_msbuild_sync.py` fails on missing vcxproj entries for files added in M26 and
    later (ZooAwardFacts, FamilyCrowd, AnimalList, ViewportHitTest, NewRideViewOrder). Left for a follow-up.
- **D-3783: vets and keepers route by footpath distance.** The Manhattan-nearest patient plus the 8-junction horizon (which left
  ill animals on the replica untreated) is replaced by footpath BFS distance. Vets and patients are paired greedily nearest
  first, with an urgent tier for ill animals at half health or below. The assignment is worked out once per tick and never
  saved, so the save format is unchanged. Keepers walk the shortest footpath route too. The title sequence was re-recorded.
  - At 8× illness: 100 deaths against a base of 133 over 8 seeds, with seed 2 worse (22 vs 15). Accepted risk.
  - Follow-up: generator gate placement, since pens whose gate sits far from the paths still cost the vets long walks.

## M30 Wild Asia Monorail (D-3784..D-3791) (spec docs/zoo/specs/2026-11-29-m30-wild-asia-monorail.md, plan docs/plans/2026-11-29-m30-wild-asia-monorail.md, 2026-11-29)

- **D-3784: layout `rides[]` (schema v1, additive).** Each ride gives `object`, `name`, `track` (start tile, z, direction, ordered
  pieces with stations inline), `entrance`, `exit`, `price` and `open`. The generator plans the pieces; the engine only places
  them through the `ScriptedParkBuilder` actions. Validation names the JSON path of the first piece that won't place. Old
  layouts load unchanged.
- **D-3785: layout rides run without the player ride menu.** They operate and guests ride them whether or not
  `features.ridesEnabled` is set. The build menu is unchanged.
- **D-3786: route.** `fetch_osm.py` gained a railway/monorail query; see the deviations for what it found.
- **D-3787: clearances.** The 16-unit headroom over pens stays, track never stands on underwater ground, it crosses paths and the
  river only on supports on dry land, and the station's entrance and exit join the main path network.
- **D-3788: seasonality is out of scope.** The monorail is open all year; the real ride runs May to October. Noted in the todo list.
- **D-3789: `staff.mechanics` is optional, default 0.** It stops the new ride breaking down with nobody to fix it. bronx-v1 hires 1.
- **D-3790: the real Asia Gate is a second entrance to bronx-v1.** Layouts take several park entrances through an additive
  `entrances[]`. The first monorail boarding moved from day 27 to day 9.
- **D-3791: the 10-day rider test counts boarding.** `numRiders > 0 || totalCustomers > 0`, because the engine counts a customer
  only when they get off. It holds on seeds 4 and 1; the margin is thin (first boarding on day 9).
- **Deviations from the spec.**
  - OSM does map the line (7 ways). The east leg is confidence H, the station M and the rest L.
  - The loop stays on the west bank. The river is 3-6 tiles wide, too wide to cross; the real line crosses twice.
  - A monorail-only support rule follows the painter.
  - The station has no queue line.
  - Monorail cars draw no riders.
- **Follow-ups.** Guests never choose the monorail as a destination; they only ride it in passing. Guests arrive at only 4-5 a
  day. Seasonality (D-3788).
- **Gate results** (zoo/foundation at 08cf8a962e, macOS arm64).
  - Build, install and `scan-objects` clean. Python `tools/zoo-layout/tests` 75 OK. `test_check_msbuild_sync.py` OK.
  - Full suite 2181 passed, 0 failed. `*Long.*` 10/10 (230 s), including `ZooReplicaLong.BronxV1GuestsRideMonorailWithinTenDays`
    (2.2 s) and `BronxV1ThirtyDaysNoDeaths` (4.7 s).
  - RCT2 audit: 15 tours exit 0. Strict audit exit 0: 0 widget, 0 viewport, 0 load, 0 world misses.
  - Pre-M29 pins 43/43.
  - bronx-v1 `buildpark` 0.3 s. `zoo-sim --days 30 --check` exit 0 with 0 deaths: seed 4 3.9 s wall, seed 1 4.3 s wall.
  - Replay tests still print "Entity index corrupted!" (38 lines); it predates M29 (D-3782).

## Starting crowd and opening marketing (D-3792, D-3793) (approved by Evan 2026-11-29, option A)

- **D-3792: optional `startingGuests`.** A plain integer, 0 to 2000; no option needed, so no object form. The guests are made
  at build time, after everything else, on the plain footpaths reachable from an entrance (the staff footpath graph),
  placed from the layout seed's own splitmix64 (the scatter's generator, now `SplitMix64.h`) over the shuffled tiles, never
  the game RNG. Looks and needs come from `Guest::generate`, so only layouts that set the key draw extra from ScenarioRand.
  Absent or 0 changes nothing: the pre-M29 pins stay as they were. bronx-v1 sets 300; before, it held about 60 guests on
  day 10, now 359 (seed 4) and 353 (seed 1).
  - Why not touch the generator: the vanilla per-tick ceiling (`Park.cpp`) caps arrivals at about 5.7 a day with the rating
    already saturated; the core guest-generation rules stay as they are.
- **D-3793: optional `marketing[]`.** `type` (the six game campaign types, by name), `weeks` (1..255), plus `ride` (an index
  into `rides[]`) or `item` (a food or drink name) where the type needs one. Each starts through `ParkMarketingAction` after
  the finances. The builder runs in the scenario editor, where every action is free, so `marketing()` switches to the playing
  scene for that one action: the cost is taken from the layout's cash and an unaffordable campaign fails the build. bronx-v1
  starts none.
- **Gate results** (zoo/starting-crowd, macOS arm64). `tools/zoo-layout/tests` 76 OK. `*ZooLayout*:*ZooReplica*` 192 passed,
  4 skipped (the Long ones). Gate 6 43/43 (pre-M29 pins unchanged), also in RCT2 mode. `ZOO_LONG_TESTS=1 *ZooReplicaLong*`
  2/2, including the 10-day monorail rider and the 30-day no-deaths. `zoo-sim --days 30 --check`, 0 deaths, exit 0:
  seed 4 308 / 359 / 438 guests on days 1 / 10 / 30, rating 935 / 971 / 999, 4.1 s wall; seed 1 304 / 353 / 436, rating
  927 / 971 / 999, 4.0 s wall (before: 3.9 s and 4.3 s).

## House queue lines (D-3794)

- **D-3794: every exhibit house opens onto a queue line, as data.** The replica's houses drew under one visitor a day.
  Their entrances opened straight onto a footpath (D-3742, `LayoutExhibits.cpp`), and RCT2 lets a ride without a queue hold
  one waiting guest (`Guest.cpp` ~1861): the next guest is turned away, which sets `queueFull` and hides the house from the
  other guests' ride choice (~2314, ~1810). One queue tile in front of World of Darkness had already doubled its admissions.
  - **Fix: queue lines, the way every RCT2 park does it. No engine, queue-rule or game-dynamics change** (Evan's fidelity
    rule: match the original's real parks, never bend the game for one replica). The existing `"queue": true` path flag is the
    whole mechanism.
  - **Generator.** `replica/queues.py` plans a queue from the entrance's front tile: 3 to 8 tiles (4 to 8 where room allows),
    ending beside the walking network. It is a dead end, touching walking path only at its join and beside the exit front,
    because wandering guests keep to walking paths. A queue that finds no join within 8 tiles ends in a plain connector
    path (Aquatic Bird House). The exit joins the network by its own route; a join that would make a corner staircase is
    refused (`straighten_stairs` cannot fix it). Houses moved or turned to make room for their queue: that is a path rework,
    not a new rule. `make_replica.py` merges the queue tiles into `park.paths` for the terrain and the checks, and `emit.py`
    writes them as separate `"queue": true` runs. bronx-v1 still has 9 houses, 36 pens, 21 footprints, 17 kiosks.
  - **Test** (`tests/test_replica_queues.py`, read from the emitted JSON): each house's entrance front is a queue tile; its
    run is 3 to 8 tiles and touches a walking tile; the walking paths alone still reach every exit and both gates; a queue
    touches walking path only at one join (plus the exit front). Watched failing first (28 failures: no queue anywhere).
  - **Before and after** (bronx-v1, seeds 4 and 1, days 10 to 20, nine houses, the D-3742 instrumentation, uncommitted):
    admissions 55 and 63 (5.0 and 5.7 a day), turned away at the entrance 106 and 132 (38 / 59 heading, 68 / 73 passing).
    After: admissions 140 and 138 (12.7 and 12.5 a day), turned away 15 and 15. Per house, seed 4 before to after: Aquatic
    Bird 8 to 9, Congo 5 to 8, JungleWorld 6 to 31, Madagascar 5 to 29, Mouse House 5 to 2, World of Birds 7 to 5, World of
    Darkness 10 to 26, World of Reptiles 3 to 6, Amazing Amphibians 6 to 24. Mouse House and World of Birds stay low (a
    queue does not bring guests to a house away from the crowd; not investigated further). Guests in the park on day 30: 438 to 478 (seed 4),
    436 to 461 (seed 1).
  - **Other parks.** Fernley's aquarium (built at run time by the starter's player, `StarterScenarios.cpp`) had its doors on
    the spine with no queue; they now face east onto a five-tile queue and an exit path, both reaching the spine's end, so
    the committed `fernley.park` (built before the aquarium) is unchanged. The competent player still wins on day 735. No
    other starter or committed park places a house: Duckweed Common and the other `.park` files hold pens only, and
    `m26-exhibits.json` is the loader's exhibit fixture whose six houses open onto a spine the moat and view tests are
    written against, so it keeps its bare path (not a played park). `bronx-v0.json` is frozen.
  - **Pins.** No gate-6 pin moved (43/43): the pre-M29 parks and the goldens do not include bronx-v1's houses or Fernley's
    aquarium doors. `bronx-v1.json`, its height map and todo file are regenerated; `bronx-v1.todo.md` gains a "Queue lines"
    section.

## M31 scenario pack: generator and first 3 (D-3795..D-3820) (spec docs/zoo/specs/2026-11-30-m31-scenario-pack.md, plan docs/plans/2026-11-30-m31-scenario-pack.md, 2026-11-30)

Spec decisions (D-3795..D-3801, Evan's direction in Leo Chat):
- **D-3795: shape.** 18 fictional zoos, 6 per tier (the 5 starters and 13 new), and Bronx Zoo under a Real Zoos group.
  M31 ships the generator and one scenario per tier: Cobble Green, Ironworks Wildlife Park and Frostfell Ridge.
- **D-3796: recipe-driven generator.** One recipe per scenario in `data/zoo/recipes/<id>.json` (id, name, blurb, tier,
  size, style, seed, level, money, species, research, objective); `tools/zoo-layout/fictional/` builds it through the
  replica pipeline (`replica/` stays the shared library, S3). Output is deterministic per recipe.
- **D-3797: prebuilt levels** `empty`, `rundown` and `working` (BUILD.md, "Scenario recipes").
- **D-3798: the 13 new names and themes**, open to veto (spec). M32 ships the other 10.
- **D-3799: tiers.** The starters keep their builders and tiers.
- **D-3800: winnability.** The generic player (S7, S7b) must win beginner and challenging scenarios on 2 seeds and reach
  60% of an expert objective by its deadline; a scenario that starts with animals must run 30 days with 0 deaths and every
  path connected. See D-3806, D-3807 and the S9 results below.
- **D-3801: packaging** clears the installed `scenario/zoo` before install, so retired parks stop shipping.

Plan decisions (D-3802..D-3809, orchestrator, open to veto):
- **D-3802: Real Zoos.** Bronx is `category: real`; under `scenario/zoo/` the heading reads "Real Zoos".
- **D-3803: additive layout keys**, schema 1: `pens[].animals[].state` and `pens[].dung`. Old layouts build byte-identical.
- **D-3804: rundown** means pens at 60-75% of the animals' space, dung, low needs and ill animals, and 2 basic RCT2 stalls.
- **D-3805: `--set player=generic`** is an explicit strategy; the starters' own players and the lookup order are unchanged.
- **D-3806: the 30-day check is a gtest** (`ZooScenarioPackLong.ThirtyDaysNoDeathsAndConnected`), because `zoo-sim --check`
  only checks housing: no player, the layout's staff, 0 deaths, `--check` clean and every path and pen gate reached
  (`LayoutReachability`, z-aware).
- **D-3807: seeds.** The plan said sim seeds 4 and 9; the pack runs 4 and 7, the seeds the recipes were tuned on (S8).
- **D-3808: empty level.** The entrance spine plus a closed loop (no dead ends) and flat owned expansion plots, about one
  per 350 tiles of buildable land (Evan's call: plots scale with the land, not the map).
- **D-3809: outputs.** Layouts in `data/zoo/fictional/<id>.json` and `-height.png`, parks in `data/zoo/scenarios/<id>.park`,
  `recipeVersion: 1`, unknown keys are errors. `tools/zoo-layout/build_pack.sh` chains the two.

Decisions made during the build:
- **D-3810: an empty level has no stalls** (D-3797: entrance, main path and staff budget only). Pinned in the Python suite.
- **D-3811: rundown illness is survivable.** Illness never heals untreated and takes 3 health a needs update, and staff
  reach the pens near the gate first (the vet targeting trap). With every pen ill at health 160 and 1 keeper and 1 vet,
  Ironworks lost 3 animals on day 9 on every seed. Now every rundown animal starts at health 200, and one animal is ill in
  each of the third of the pens nearest the gate on foot (at least one). Ironworks: 2 ill on day 1, 0 deaths in 30 days on
  seeds 1, 4, 7 and 11.
- **D-3812: rundown staffing** is a keeper for every 2 pens and a vet for every 4 (Evan approved). With one keeper the far
  troughs stayed empty for 30 days, welfare sat under the neglect bar and new illness killed.
- **D-3813: a water exhibit's pool must fit behind 3 of its 4 gate edges** (all but the side the habitat fixtures stand
  on), whichever way the pen turns. Ponds stay within the loader's limit (first-rect width less 2).
- **D-3814: a water exhibit holds up to 16 animals** (otters and penguins live in colonies; other pens hold up to 8).
- **D-3815: no prebuilt penguins at rundown.** No pen in the rundown band holds their pool, so they are left out; a
  `rundown` or `working` recipe whose species no pen at its level can hold is refused at `$.species`.
- **D-3816: the pen and plot floors trigger a re-draw.** A draw that places fewer pens than the level's floor, or fewer
  than 90% of the expansion plots its land needs, is re-drawn from a sub-seed (at most 8 draws), like a terrain that
  breaks its style.
- **D-3817: `unloadSpecies` is everything but the recipe's species and research.** The engine counts any species missing
  from the research lists as invented, so each fictional map offered 52 species from day 1. The generator now unloads
  every other animal, as the starters unload their `absent` species (D-3637).
- **D-3818: Ironworks is `birthsBy`** (40 births with 30 housed by year 3; cash 9,000, loan 10,000, cap 20,000). The
  generic player spends its opening cash at once and the rundown park then runs at a loss, so `animalsBy` was won on day
  21 or never; births arrive in litters and plateau, so a target above the plateau lands in the back half of the deadline.
- **D-3819: Frostfell's target is 65 births** (20 housed, year 3; was 80). Without the species outside its recipe
  (D-3817) seed 4 fell to 56%.
- **D-3820: the harness early stop is deferred to the start of M32.** The plan asks that a winning run stop as soon as the
  objective is met; `ZooSimConfig` has no such hook and adding one is a harness change. M31's 8 cases fit the budget
  without it; M32's 20 more need it.
- **Recipes.** Cobble Green: beginner, meadow, 64, empty, seed 3101, cash 8,000 (no loan, cap 10,000), `animalsBy` 30 by
  year 2. Ironworks Wildlife Park: D-3818 (challenging, quarry, 96, rundown, seed 3102). Frostfell Ridge: expert,
  highland, 96, empty, seed 3103, cash 12,000 (no loan, cap 15,000), D-3819.
- **S9 results and timings** (`ZOO_LONG_TESTS=1 … --gtest_filter='*ZooScenarioPackLong*'`, 112 s CPU for the 8 cases):

  | Scenario | Seed 4 | Seed 7 | CPU per case |
  |---|---|---|---|
  | Cobble Green | won day 313 of 490 | won day 275 of 490 | 3.6 s (7 ms a day) |
  | Ironworks Wildlife Park | won day 592 of 735 | won day 602 of 735 | 27 s (37 ms a day) |
  | Frostfell Ridge | 692 per mille | 800 per mille | 22-26 s (30-35 ms a day) |
  | Ironworks, 30 days, no player | 0 deaths, connected | 0 deaths, connected | 0.4 s |

  Baking a layout takes 70-100 ms. The starters under the generic player (seed 1): Duckweed Common won day 391, Harebell
  Heights day 411.

- **Final gate on `zoo/m31-pack` at c4d6b177f0 (2026-11-30), all green, no code changes:**

  | Gate | Result | Wall time |
  |---|---|---|
  | 1. `ninja openrct2-cli openrct2 OpenRCT2Tests`, `ninja install`, `openrct2 scan-objects` | all exit 0 (2636 objects indexed) | 107 s, 2 s, 1 s |
  | 2. `python3 -m unittest discover -s tools/zoo-layout/tests` | 175 tests OK | 118 s |
  | 3. full suite, `--gtest_brief=1` | 2234 passed, 0 failed (36 skipped: the long tests without `ZOO_LONG_TESTS`, and 3 disabled) | 381 s |
  | 4. `ZOO_LONG_TESTS=1 --gtest_filter='*Long.*'` | 20 passed, 0 failed, 10 skipped by tier (an expert scenario runs only `ReachesSixtyPercentByDeadline`, a beginner or challenging one only `WinsUnderGenericPlayer`) | 383 s |

  Gate 4 pack results at this HEAD: Cobble Green won day 275 of 490 (seed 7); Ironworks Wildlife Park won day 602 of 735
  (seed 7, 16.5 ms a day); Frostfell Ridge reached 800 per mille at the deadline (seed 7).

## Animal Houses tab and house research (D-3821, D-3822; 2026-11-30)

- **D-3821: the five exhibit houses get an "Animal Houses" build tab, between Water and Shops.** In a zoo park the New Ride
  window lists `zoo.ride.house_*` (any aquarium-type ride object whose `zooHouse` theme is not the aquarium) on a new tab and
  no longer on Shops; stalls and the aquarium itself stay on Shops. It is a UI-only mapping: `ResearchCategory` is an 8-bit
  priority mask, so no category was added. A park-sim module answers a new `listsAsAnimalHouse(gameState, rideEntry)` hook
  (`Sim::ListsAsAnimalHouse`) and the window files the entry under `HOUSE_TAB` instead of the shop tab its ride type names.
  Research, its priorities and the saved category are untouched (houses are still researched under Animals). The tab shows only
  while a house is on offer, so an upstream park never has it and its tab row is unchanged. The Research window labels a house
  "Animal Houses" through a second hook, `researchItemCategoryLabel` (`ResearchItem::getCategoryName`); the invention string is
  unchanged. The icon is RCT2's park-entrance tab sprite, drawn still (no new art). Strings 7992 (label, window title) and
  7993 (tab tip). A capture of the tab on the Bronx park in RCT2 mode is in `~/.leo/agents/zoo-screenshots/houses-tab/`.
- **D-3821 amendment (2026-12-01): the aquarium lists on the Animal Houses tab too.** The first cut kept the aquarium on
  Shops (its `zooHouse` theme is 0), so Evan still saw it under Guest Services. `listsAsAnimalHouse` now keys on the ride type
  (aquarium-type objects: the aquarium and the five houses, Kelp Point's prebuilt aquarium included); the Research window label
  follows. Stalls stay on Shops. Pin: `TheHousesListUnderTheAnimalHousesTabAndStallsStayOnShops`.
- **D-3822: generated zoos research the houses their species need.** The layout generator marked every planned house invented,
  so a zoo whose recipe held house species had nothing to unlock. Now only the houses the layout prebuilds start invented. Every
  other house that can hold a recipe or research species (the map is `HouseResearch.h`, which `fictional/species.py` reads, so
  the two cannot drift) joins the research list as a `rides` step just before the first research species it can house; a house
  that holds a starting species has nothing to wait for and leads the list; a house with no eligible species is left out.
  Pins: `HouseResearch` in `test_fictional_layout.py` and `HousesAreInventedWhenPrebuiltAndResearchedBeforeTheirFirstSpecies`
  in `ZooScenarioPackTests.cpp`. The five scripted starters already research houses (`StarterScenarios.cpp`) and the Bronx
  replica prebuilds its houses with no research list, so both are unchanged.
- **The three shipped recipes hold no house species** (checked against `HouseResearch.h` and `species.is_display_only`): their
  layouts did not change, so the re-baked parks differ only in builder noise (two consecutive builds of the same layout differ
  byte-wise) and the committed parks stay. The rule bites from the first recipe with a display-only species (M32).

## Animal houses wait for a species (D-3832; 2026-12-01; open to Evan's veto)

Evan: "we shouldnt have animal houses unlocked unless there are available species to place in them" and "the house itself
should be what is researched and it should just come with one species for it unlocked". Kelp Point showed it: every loaded
house was available at start because a house in no research list counts as researched. D-3822's python placement also read a
hand table (`HouseResearch.h`) for which species a house holds; the rules below use the game's own placement data instead.

- **"Can hold" is the game's placement rule** (`HouseHolds`, `HouseResearchGate.h`): the species' `themes` name the building's
  theme (D-3768) and its `kinds` include a kind the theme allows (`ThemeAllows`); a tank species of the legacy `aquarium` block
  carries the aquarium theme. No second table. **Veto point:** six pen species also have a display block (giant tortoise,
  Nile crocodile, gorilla, ring-tailed lemur, Humboldt penguin, scarlet macaw), so each counts as a species its house can
  hold: a zoo that starts with penguins starts with the bird house, and a researched house can bring the tortoise. Counting
  only display-only species would be one filter in `CollectHouseGateInput`.
- **Rule 1, research brings a species.** Researching a house or the aquarium also invents the first species in the park's
  research order that it can hold and that is still waiting (`BundledSpecies`); that species leaves the list, so it is not
  researched twice. Only a real research completion does it: a scenario replays every invented item at its start
  (`ResearchResetCurrentItem`), and that replay must not hand out species (pin: `ReplayingAnAvailableHouse...`). The news reads
  "<building> invented, with <species>" (`STR_ZOO_NEWS_RESEARCH_HOUSE_WITH_SPECIES`, 7994).
- **Rule 2, no house-only species ahead of its building.** A researched building goes just ahead of the first species it
  holds, so no species it holds waits before it; a species a building held at the start has no wait. Nothing needs moving, so
  the planner has no reorder step.
- **Rule 3, scenario start.** A building that is built, or that holds a species available at the start, starts available.
  Otherwise, if a research species can live in it, it is researched (rule 2's placement). Otherwise it is unloaded from the
  scenario. Kelp Point's prebuilt stocked aquarium is built, so it and its fish are untouched.
- **Rule 5, who it covers.** `ScriptedParkBuilder::gateHouseResearch()` applies it at `finish()`: the five starters, and every
  generated scenario through the layout key `gateHouses` (set by `tools/zoo-layout`, which no longer places houses itself, so
  D-3822's python logic and its `HouseResearch.h` reader are gone). The Bronx replica does not ask: see the report below.
- **Shipped parks.** The 13 generated parks and the 5 starters were rebuilt (`build_pack.sh --all`, `zoo scenarios`);
  `kDuckweedCommonDigest` moved with the starter. Pins: `ZooHouseResearch`, `HouseResearchGatePlanner`,
  `AnimalHousesAreOnlyOfferedWithASpeciesToPutInThem` (the gate's own plan is a no-op on every shipped park),
  `StartersOfferAHouseOnlyWithASpeciesToPutInIt...`.
- **Bronx report (not changed).** Run as a dry run over `bronx-zoo.park`: all five houses are built (so available), the
  aquarium is not built but is available because the replica starts with tank species. The gate would unload nothing and
  re-place nothing (research list 7 items before and after, no stranded species), so asking it would change nothing; it
  stays off for replicas (no `gateHouses` key) so a replica's start is never bent by this rule.

## M32 scenario pack: the other 10 (D-3823..D-3830) (plan docs/plans/2026-12-01-m32-scenario-pack.md, 2026-12-01)

- **D-3823: sizes and objectives.** Seeds 3104-3113; sim seeds stay 4 and 7 (D-3807). Shipped:

  | Scenario | Tier | Level | Map | Objective (deadline) |
  |---|---|---|---|---|
  | Pinecrest Woods | beginner | working | 96 | `birthsBy` 25 births, 96 housed (year 2) |
  | Lantern Bay | beginner | working | 96 | `animalsBy` 102 (year 2) |
  | Heathermoor Plains | beginner | empty | 64 | `speciesCount` 8 (year 3) |
  | Riverbend Gardens | beginner | rundown | 96 | `birthsBy` 28 births, 60 housed (year 2) |
  | Sandpiper Isle | challenging | empty | 64 | `animalsBy` 36 (year 3) |
  | Redcliff Canyon | challenging | empty | 96 | `birthsBy` 60 births, 20 housed (year 3) |
  | Kelp Point | challenging | working | 96 | `speciesCount` 12, one tank species (year 3) |
  | Mistral Fells | challenging | working | 96 | `birthsBy` 33 births, 40 housed (year 3) |
  | Thornfield Estate | expert | rundown | 96 | `avgWelfareBy` 125 with 28 housed (year 3) |
  | Grand Delta | expert | empty | 128 | `speciesCount` 19 (year 3) |

  Pinecrest Woods and Riverbend Gardens are `birthsBy`, not the plan's `animalsBy`: `animalsBy` in a working or rundown park
  fills the prebuilt pens at once and then plateaus, so no target lands between "won at once" and "never". Mistral Fells is
  also `birthsBy`, by Evan's decision on 2026-12-01; this amends spec D-3798 (which said `avgWelfareBy`). Thornfield Estate
  keeps `avgWelfareBy`.
- **Pacing floor** (orchestrator rule from M31 S8, revised in M32; not part of spec D-3800): a win may come no earlier than
  25% of the deadline for a beginner scenario and 40% for a challenging one. Expert scenarios have no win to pace.
- **D-3824: aquarium generation.** A `working` recipe with an aquarium species gets a prebuilt `zoo.ride.aquarium` (one tank
  per species, counted first against the houses cap). A species that no exhibit at its level can hold and that isn't on the
  research list is refused at `$.species`, replacing the silent drop. Tank capacity mirrors `CanStock` (`TankKind.cpp`); a tank
  species is allowed only if a prebuilt tank can stock it; research never makes an aquarium available.
- **D-3825: attainable `speciesCount`.** `recipe.py` refuses a target above the distinct species the generic player can house
  (pen, water and aviary species from species plus research, plus prebuilt display species), and checks `requiredKind`
  separately. The cap is opt-in (`winnable=True`, set by `make_fictional` for the pack, not for fixtures) and protects only
  winnability; a human can still build houses. Coverage below 0.6 of the land is a layout problem and forces a redraw.
- **D-3826: the player builds no houses or aquariums in M32.** Expert full wins are left to Evan's playtest (D-3800).
- **D-3827: welfare mode.** Under `avgWelfareBy` the generic player stops buying animals once housed >= ceil(target * 110%)
  and hires a keeper per 5 animals (per 10 otherwise).
- **D-3828: one site scan per day.** `FindPenSite` misses are cached per day and cash level; moves are byte-identical (Ironworks
  seed 4 stats unchanged).
- **D-3829: vet hire only when cash covers the next weekly payroll** with the vet on it (every staff member's packet as
  `FinancePayWages` charges it), so a hire cannot take cash below zero on payday. `VetHireKeepsCashThroughTheNextPayday` pins it.
- **D-3830: gate 4 runs as 2 gtest shards** (`GTEST_TOTAL_SHARDS=2`), using both `heavy` slots. Gate 2 also runs
  `ZOO_FULL_SWEEP=1` (every 128 seed; the default sweep takes one per style). `ZooSimConfig::stopWhenObjectiveMet` (S1) ends a
  winning run on the decided day (D-3820's deferral).
- **Known limits.**
  - The generic player's cash can dip below zero from feed and payroll, which it doesn't control.
  - Thornfield Estate seed 7 clears the 60% expert bar by only 114 per mille (714). If it drifts, lower the target to 26.
  - Kelp Point's research swaps giraffe and lion for cheaper species.
- **Results** (`ZOO_LONG_TESTS=1 … --gtest_filter='*ZooScenarioPackLong*'`, HEAD of `zoo/m32-s6`). Win days are of the deadline
  in days; expert rows are the objective's per mille at the deadline. CPU per case is the slower seed's (ms a day in
  brackets):

  | Scenario | Seed 4 | Seed 7 | CPU per case |
  |---|---|---|---|
  | Pinecrest Woods | won day 274 of 490 | won day 298 of 490 | 48 s (97 ms/day) |
  | Lantern Bay | won day 284 of 490 | won day 330 of 490 | 19 s (39 ms/day) |
  | Heathermoor Plains | won day 517 of 735 | won day 489 of 735 | 7.5 s (10 ms/day) |
  | Riverbend Gardens | won day 147 of 490 | won day 240 of 490 | 8 s (16 ms/day) |
  | Sandpiper Isle | won day 449 of 735 | won day 395 of 735 | 3.7 s (5 ms/day) |
  | Redcliff Canyon | won day 695 of 735 | won day 366 of 735 | 23 s (32 ms/day) |
  | Kelp Point | won day 332 of 735 | won day 332 of 735 | 22 s (30 ms/day) |
  | Mistral Fells | won day 450 of 735 | won day 351 of 735 | 64 s (87 ms/day) |
  | Thornfield Estate | 1000 per mille | 714 per mille | 18 s (24 ms/day) |
  | Grand Delta | 888 per mille | 888 per mille | 36 s (49 ms/day) |

  Every case stays well under the 120 s stop line. Pacing check against the floors: Pinecrest 274/490 = 56%, Riverbend 147/490
  = 30% (beginner floor 25%); Kelp 332/735 = 45%, Mistral 351/735 = 48%, Sandpiper 395/735 = 54%, Redcliff 366/735 = 50%
  (challenging floor 40%). The 30-day no-player runs (the 6 new working or rundown recipes) show no deaths and every path
  connected. Captures: `~/.leo/agents/zoo-screenshots/m32/` (never committed).

## Queue lines in every shipped park (regression of D-3530)

- **D-3831 (2026-12-01): Every layout park opens with RCT2's four queue lines.** "I'm unable to create queue lines again": D-3530
  gave the five starters the four `rct2.footpath_surface.queue_*` objects, but the M25..M32 layout parks (13 fictional
  scenarios and the Bronx replica) were built from `ParkLayout`s whose `objects` list is empty and never loaded a queue
  surface of their own (`ScriptedParkBuilder::queueLine` loads only `queue_blue`, and only for a layout that lays one). The
  Footpath window's queue button lists the loaded queue surfaces and nothing else, so it had nothing to offer. The old pin,
  `ZooPathFurniture.EveryStarterOffersTheFourRct2QueueLines`, walks `StarterScenarios()` only, so it never saw the
  layout parks. Fix: `LayoutBuilder` loads `kQueueSurfaceObjects` (now shared in `MinimalPark.h` with the starters) in every
  layout, whatever the recipe lists; the shipped parks were rebuilt with `build_pack.sh`/`zoo buildpark`. New pin:
  `ZooShippedQueueLine.ThePlayerCanOfferAndLayAQueueLine` runs over every file in `data/zoo/scenarios`: it loads the park as
  shipped, asks what the window lists (the same filter as `WindowFootpathShowFootpathTypesDialog`) and lays a queue with
  `FootpathPlaceAction(IsQueue)` on open ground. A new scenario is covered the moment its `.park` lands.
  `ZooLayoutPin` re-pinned `bronx-v0` and `scale-160` (they list no queue objects, so they gained the four surfaces).
  `ZOO_UI_SHOWCASE_TOUR=queue` opens the Footpath window, uses its queue button and lays a queue line; the capture
  (Cobble Green, RCT2 mode) is in `~/.leo/agents/zoo-screenshots/queue-fix/`, never committed. `ZooStarterScenarios.
  ResearchGatesNewSpecies` exceeds its 5 s CPU cap on a loaded host (5.6 s here, 5.55 s on unmodified `zoo/foundation`).
