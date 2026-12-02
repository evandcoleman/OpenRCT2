# Building and running the zoo fork (macOS; Windows project check)

Verified 2026-11-16 on macOS 27 (arm64), Xcode 27 toolchain, CMake from Homebrew.
A full build of the three targets is about 750 compile units.

## 1. Dependencies

```sh
brew install cmake ninja
```

Nothing else is needed from Homebrew. The configure step downloads OpenRCT2's prebuilt,
SHA-256-pinned macOS dylib bundle (`openrct2-libs-v41-universal-macos-dylibs.zip`) into
`lib/macos/`, which is gitignored. The bundle provides SDL2, ICU, libzip, libpng, speexdsp,
FLAC, Vorbis, nlohmann-json and GTest. See D-001.

## 2. Configure

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DWITH_TESTS=ON \
  -DMACOS_BUNDLE=OFF \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/install"
```

`MACOS_BUNDLE=OFF` builds `openrct2` as a plain executable next to `openrct2-cli` instead of
an `.app`.

`-DZOO_LEGACY_IMPORT=ON` restores RCT1/RCT2 import at the user entry points (M8, D-1811). It defaults to OFF:
startup files, the file browser, title sequences and `convert` take `.park` only, the scenario list shows no
`.sc4`/`.sc6`, `set-rct2` and `track` are hidden and refused, the title toolbox has no track tools, and the GUI
neither searches for RCT2 nor copies its saves. The option only sets the default policy the context is created
with, so tests cover both values in one build. The importers and `LoadParkFromFile` are not gated.

## 3. Build

```sh
# On Dionysus, wrap in `heavy` and run it in the background.
ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests
```

The test target is `OpenRCT2Tests`, not `tests`.

## 4. Install the open data (once)

```sh
ninja -C build install
```

This builds `g2.dat`, `fonts.dat`, `palettes.dat` and `tracks.dat` from `resources/`. It
also downloads the pinned packages from `assets.json` (objects, OpenSoundEffects, OpenMusic,
title-sequences, and replays for the tests) into `build/install/share/openrct2`, then
symlinks `build/data` to that folder. Everything is OpenRCT2-authored and none of it is
RCT1/RCT2 data (D-002). The binaries in `build/` find their data through `build/data`.

That folder is a copy. After editing `data/language/*.txt`, refresh it
(`cp data/language/*.txt build/install/share/openrct2/language/`) or the binary shows "(undefined string)" for the new
strings. The M13 walk fails on that text.

## 5. Environment switches (`src/openrct2/opendata/OpenDataRuntime.h`)

Always set `ZOO_USER_DATA_PATH`. Subcommands ignore `--user-data-path`. Without the variable,
OpenRCT2 writes `config.ini`, an object index and crash dumps to
`~/Library/Application Support/OpenRCT2`.

| Variable | Effect |
|---|---|
| `ZOO_USER_DATA_PATH=dir` | Sets the user, config and cache directory when `--user-data-path` is not given. |
| `ZOO_NO_RCT2=1` | The GUI skips the "locate RCT2" prompt. `GfxLoadG1` installs a stub g1 (`SPR_G1_END` sprites) instead of reading `g1.dat`, filled from the open base graphics where they exist (section 8) and blank elsewhere. `$RCT2:OBJDATA/…` image references become blank placeholders (except the open TARMAC.DAT set), and no ObjData files are opened. |
| `ZOO_G1_OPEN_PATH=dir` | Where `ZOO_NO_RCT2` looks for the open base graphics (default `<install>/share/openrct2/zoo/g1-open`). |

## 6. Run headless, with no RCT2 data

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user"

# A 32x32 park with a 5-tile footpath: run 1000 ticks and save. Needs no environment switch.
build/openrct2-cli zoo newpark "$SCRATCH/minimal.park" 1000
#  -> Created 32x32 park with 5 path tiles
#  -> Ran 1000 ticks (currentTicks=1000), entity checksum 25232284…

# The demo zoo (entrance, path loop, fenced pen, three capybaras, a handyman), run and saved.
build/openrct2-cli zoo demopark "$SCRATCH/demo.park" 3000

# Load any .park/.sv6 and tick it. simulate does not set no-graphics, so it needs ZOO_NO_RCT2=1
# (otherwise it dies looking for g1.dat; B-003).
ZOO_NO_RCT2=1 build/openrct2-cli simulate test/tests/testdata/parks/EverythingPark.park 500
```

Exit code 0 means success. `simulate` prints the entity checksum after N ticks. Object images do
not affect the simulation: the checksum is the same with or without them (checked on
EverythingPark.park and bpb.sv6).

## 7. Headless zoo harness: `zoo-sim` (PLAN 4, D-113)

`zoo-sim` builds a scripted park (or loads a `.park`), seeds the RNG, simulates N in-game days
headless and writes stats JSON (schema v1, PLAN 4.3). It needs no RCT2 data and no
`ZOO_NO_RCT2`, because it runs with no graphics. The gtests call the same `RunZooSim` in-process.

```sh
build/openrct2-cli zoo-sim --list-scenarios      # scripted parks and --set keys
build/openrct2-cli zoo-sim scripted:m1-capybara --days 30 --seed 1 --out "$SCRATCH/stats.json"
build/openrct2-cli zoo-sim scripted:m1-capybara --days 10 --save-park "$SCRATCH/m1.park"
build/openrct2-cli zoo-sim "$SCRATCH/m1.park" --days 5 --seed 4 --check
build/openrct2-cli zoo-sim scripted:m1-capybara --days 65 --set keepers=0,entranceFee=50
```

- **Park:** a `.park` file, or `scripted:<name>`. Today these are `m1-capybara` (a 32x32 loop
  park with one 5x5 pen, 3 capybaras, 1 zookeeper, free entry, and since M4 one water trough and
  one enrichment log, D-802/D-1008) and `m1-control` (the same park with no animals). The M4
  scenarios each take one need away: `m4-no-water` (no trough), `m4-no-enrichment` (no log),
  `m4-small-pen` (a 2x2 pen) and `m4-escape` (the pen's west panel removed). The M9 scenarios
  use a 6x6 pen: `m9-breeding` (a capybara pair), `m9-crowded` (9 capybaras, the pen's capacity),
  `m9-no-male` (two females) and `m9-savanna` (a pair each of zebras and meerkats). The lifecycle
  tests run them for 735 days with `--set parkOpen=0` (D-1911). The M11 scenarios (D-2121) are the m1 pen:
  `m11-water` (kept, no vet), `m11-dry` (no keeper, so its trough runs dry), `m11-escape` (its west middle panel
  removed on day 2 and rebuilt on day 4), `m11-escape-unmanned` (the panel removed on day 2 for good, no keeper),
  `m11-sick` (illness 8x as likely, one vet) and `m11-sick-novet` (the same with no vet). `ZooCareHarness.*` runs
  them for 735 days with `--set parkOpen=0`.
- **Options** go after the park. `--days N` (default 30) counts day boundaries, not fixed ticks.
  `--seed S` (default 1) fully determines the run, overriding a loaded park's saved RNG.
  `--sample-every D` sets the daily sample interval. `--out FILE` writes the JSON there, and
  stdout is the default. `--save-park FILE` saves the park after the run.
- **`--set key=value[,key=value...]`:**
  - `animals`, `keepers` and `entranceFee` apply to scripted parks only. `entranceFee` is raw
    money: 10 = £1.
  - `troughs` and `enrichment` (0-2 each), `penSize` (2-32), `openPen` (0/1) and `parkOpen` (0/1,
    default 1) also apply to scripted parks only.
  - `breeding=0` switches breeding off in every pen for the whole run (M9, any park).
  - M11: `vets` (scripted parks) hires that many vets. `breach=from..to` (single-pen scripted parks) removes the
    pen's west middle panel at the start of day `from` and rebuilds it at the start of day `to`; `breach=from..`
    never rebuilds it. `illnessBoost` (1-64, default 1, any park) multiplies every daily illness chance.
    `care=0` (any park) skips the daily care pass: no illness, injury or escape deadline (D-2119).
  - `viewAttemptChance` is out of 65536.
  - The flag can't be repeated, because the CLI parser keeps only the last value of an option.
- **`--check`:** exit code 2 if a housed animal ever stands outside its enclosure.
  The other exit codes are 0 for ok and 1 for a load, build or argument error.
- **Determinism:** the same build, park and seed give byte-identical JSON (keys sorted, 2-space
  indent, means rounded to 2 dp). `meta.build` names the binary.
- **Stats:**
  - `final` has the calendar date, guests in park, mean happiness of guests in the park, cash
    (raw money64), park rating, `animalFeedCost` and `guestsScared`.
  - Each animal has species, enclosure (null if unhoused), state, fullness, welfare, `needs`
    (food, water, space, enrichment, health), `welfareBreakdown` (weighted mean, cap, limiting
    need, per-need contributions) and `thoughts`.
  - Each enclosure has tiles, animals, food stock, views, mean view satisfaction, mean welfare,
    `waterTiles`, `troughs`, `enrichmentItems` and `tilesPerAnimal`.
  - Each staff member has a type. Zookeepers also have `feedsCompleted`.
  - `daily` has the same headline numbers plus `minAnimalFullness`, `minAnimalWelfare`,
    `avgAnimalWelfare`, `avgAnimalNeeds` (null with no animals), `unhousedAnimals`, `guestsScared`
    and cumulative `views`.
  - M9 adds lifecycle keys. Each animal has `sex` and `ageDays` (null without a lifecycle), `stage` and
    `pregnancyDays` (null unless pregnant). Each enclosure has `capacity`, `juveniles` and `breeding`.
    `daily` has `animals`, `juveniles`, `pregnant` and cumulative `births` and `deaths`, and `final` has
    `births`, `deaths` and `sales`. The keys are additive, so `schemaVersion` stays 1.
  - M11 adds care keys, also additive. Each animal has `condition` (none, ill or injured), `escapedDays` and
    `carer` (the keeper or vet working on it, or null). Each enclosure has `troughLevels` (drinks left per trough,
    0-4). `daily` has `ill`, `injured` and `emptyTroughs`, and `final.care` has the totals: `illnesses`,
    `injuries`, `treatments`, `illnessDeaths`, `recaptures` and `escapeesRemoved`.
- **Golden:** `test/tests/testdata/zoo/golden/m1-capybara-30d-seed1.json`. `ZooSim.*`
  compares the run against it within PLAN 4.4's tolerances. To regenerate it, run the 30-day
  command above with `--out` pointing at the golden file, and put the JSON diff and the reason in
  the commit. Current numbers are in `docs/zoo/M1-SIGNOFF.md`.

### Scenarios and the scripted players (M7, D-1711, D-1712; M12, D-2207)

The five scenarios (three starters and, since M12, two advanced ones) are committed as
`data/zoo/scenarios/{duckweed-common,harebell-heights,slatefall-quarry,fernley,marshlight}.park` and installed to the
data folder's `scenario/zoo`, where the scenario list finds them. They are built in code
(`src/openrct2/zoo/scenario/StarterScenarios.cpp`, which also holds their names, descriptions and competent players)
and saved by:

```sh
build/openrct2-cli zoo scenarios data/zoo/scenarios/      # then ZooStarterScenarios.CommittedParksMatchTheBuilder
```

`ZooStarterScenarios.CommittedParksMatchTheBuilder` fails until the committed files match the builder.

The zoo title sequence (`*ZOO`, the default when legacy import is off, D-1812) is Duckweed Common played by its
competent player for 30 days. It is committed as `data/zoo/sequence/zoo.parkseq`, installed to `sequence/`, and
regenerated by:

```sh
build/openrct2-cli zoo title data/zoo/sequence/zoo.parkseq   # then ZooTitle.CommittedSequenceMatchesBuilder
```

```sh
# Play a scenario with its competent player; the objective is decided as soon as it is met.
build/openrct2-cli zoo-sim data/zoo/scenarios/slatefall-quarry.park --scenario --set player=1,earlyCompletion=1 \
  --days 735 --check --out "$SCRATCH/s.json"
# Full length: the objective is decided at its deadline.
build/openrct2-cli zoo-sim data/zoo/scenarios/slatefall-quarry.park --scenario --set player=1 --days 760 --out "$SCRATCH/s.json"
```

- **`--scenario`** loads the park as a new scenario: date, cash, awards and research start afresh, as when it is
  picked from the scenario list.
- **`player=0|1|2`** picks who plays (M12, D-2202). `0` is do-nothing: no step at all, the same run as no
  `player`. `1` is the scenario's own competent player: its steps run in order at the start of each day, each once,
  except a repeating step, which plays on every day it is ready and holds the later steps back. `2` is the medium
  player, the same for every scenario: it hires a vet on day 1 and keeps the pens it started with stocked while it
  has the cash. A failed step exits 1 with `player step '<name>' failed on day N`.
- **`earlyCompletion=1`** turns on the "allow early scenario completion" option for this run only.
- **Stats (M7):**
  - `final.objective` has `type`, `kind`, `status` (undecided, success or failure) and `completedDay`.
  - `final.awards` lists `{type, monthsLeft}`, and `final.research` has `inventedAnimals` and
    `uninventedAnimals`.
  - Each `daily` sample adds `objectiveStatus` and `awards`.
  - The top-level `player` lists `{step, day}` for each step played.

### Layout parks: `zoo buildpark` (M25, D-3700..D-3711)

A park can be described in a JSON file instead of C++ and built through the same `ScriptedParkBuilder` (every change is a game action).

```sh
# Build a layout and save it. Every problem is printed as `<file>: <json path>: <message>` (at most 50, all of them, not
# just the first) and the command exits 1; nothing is written on failure (the park goes to <out>.tmp and is moved into
# place only when whole).
build/openrct2-cli zoo buildpark test/tests/testdata/zoo/layouts/duckweed-common.json "$SCRATCH/dw.park"
build/openrct2-cli zoo-sim "$SCRATCH/dw.park" --days 5 --seed 4 --check
```

`test/tests/testdata/zoo/layouts/duckweed-common.json` is the Duckweed Common starter as a layout: a test builds it and
the C++ starter and requires identical park chunks (`ZooLayoutParity`). It is the reference for the schema.

Schema v1, in short (unknown keys are errors; only `schemaVersion` and `map` are required):

```json
{ "schemaVersion": 1, "seed": [1592590337, 1592590338], "map": { "width": 32, "height": 32 },
  "terrain": { "baseHeight": 14,
    "heightmap": { "png": "hills.png", "origin": [1, 1], "low": 14, "high": 26 },
    "regions": [ { "rect": [8, 4, 20, 12], "raise": 2 }, { "rect": [22, 4, 26, 8], "height": 12 } ] },
  "water": [ { "level": 14, "rects": [[22, 4, 26, 8]] } ],
  "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16]] },
  "entrance": { "tile": [3, 16], "facing": "east" },
  "paths": [ { "from": [1, 16], "to": [2, 16] }, { "from": [4, 16], "to": [25, 16], "queue": false } ],
  "peepSpawns": [ { "tile": [1, 16], "facing": "west" } ],
  "scenario": { "name": "…", "details": "…", "category": "beginner",
                "objective": { "kind": "animalsBy", "year": 2, "target": 18 } },
  "pens": [ { "rects": [[8, 10, 11, 15]], "barrier": "zoo.wall.fence_wood",
              "gate": { "tile": [8, 15], "edge": "south" }, "surface": "rct2.terrain_surface.sand",
              "habitat": { "troughs": 1, "enrichment": 1, "foliage": 6, "ponds": 0 },
              "pool": { "rects": [[9, 11, 10, 14]], "depth": 2, "glass": "south" },
              "animals": [ { "species": "zoo.animal.zebra", "count": 2, "sex": "female" } ] } ],
  "scenery": [ { "tile": [30, 20], "object": "zoo.scenery_small.tree", "facing": "north" } ],
  "pathAdditions": [ { "tile": [10, 16], "object": "zoo.footpath_addition.donation_box" } ],
  "shops": [ { "object": "rct2.ride.burgb", "tile": [12, 18], "facing": "north" } ],
  "staff": { "zookeepers": 1, "vets": 0 },
  "research": { "funding": "normal", "uninventedSceneryGroups": [],
                "steps": [ { "animals": { "invented": [], "uninvented": [] } }, { "rides": { "invented": [], "uninvented": [] } } ] },
  "finances": { "cash": 500.00, "loan": 4000.00, "maxLoan": 4000.00 }, "entranceFee": 3.80, "open": true }
```

- **Entrances.** `entrance` is one park entrance; `entrances` lists several (D-3790, below).
- **Optional keys** (schema 1 still; absent, the build is what it was): `pens[].animals[].state` and `pens[].dung` for a
  rundown zoo (D-3803, below), `startingGuests` and `marketing` (D-3792, D-3793, below), and `unloadSpecies`, a list of
  `zoo.animal.*` ids unloaded before the build (neither bought nor researched; a starter's `absent` species, D-3637), and
  `gateHouses` (boolean, D-3832): gate the animal houses and the aquarium on the species that can live in them at the end
  of the build (a house starts available only with a species available, else it is researched just ahead of the first
  species it holds, else it leaves the scenario; researching one brings that species).
- **Units.** Tiles are `[x, y]`, rects `[x0, y0, x1, y1]` inclusive. Heights and water levels are land-height units (2 per
  one-step slope), even, 2..254. Money is in pounds, in steps of 0.10. Directions are `west|south|east|north` (0..3).
- **Map border.** Cells with x or y = 0 or size-1 may not be edited or used; tiles are 1..size-2. Before slopes are settled
  each border cell takes its interior neighbour's height, so no ring of slopes forms at the map edge.
- **Terrain.** `baseHeight`, then `heightmap` (greyscale PNG, linear `low`..`high`, path inside the layout's directory),
  then `regions` in order (`height` absolute or `raise` relative). The result is settled into one-step slopes and applied
  tile by tile. Paths follow one-side ramps along their run; a path, entrance or shop on a corner, valley or diagonal
  (steep) slope is an error, and an entrance or shop needs flat ground.
- **Pens.** A pen is the union of one or more connected rects, each at most 32 a side, at most 1024 tiles in all. Gate,
  troughs, enrichment, ponds and animals go on `rects[0]`; foliage spreads over the union. `glass` needs a single-rect pen.
  A pool keeps one tile in from the pen's edge. After the build every pen must read back as one enclosure of its own tiles.
- **Order.** The loader builds in a fixed order (seed, map and terrain; ownership, entrance, paths, spawns; scenario,
  objects, scenery groups; water and water moats; pens in file order; scenery, path additions, shops; staff; fee,
  research, funding; houses; finances, open), mirroring `BuildStarterScenario`. Tracked rides (`rides[]`, M30, below) go
  after the pens and before the scenery; shops and stalls stay in `shops[]`, and the exhibit houses are below.

#### Exhibit houses, moats and walk-through net pens (M26, D-3742..D-3744)

Three keys, all additive to schema 1 (an older build names them as unknown keys).

```json
{ "houses": [ { "object": "zoo.ride.house_reptile", "tile": [12, 16], "facing": "south",
                "displays": [ { "kind": "terrarium", "species": [ { "id": "zoo.animal.giant_tortoise", "count": 2 } ] },
                              { "kind": "habitat_case" } ] } ],
  "moats": [ { "kind": "dry", "rects": [[6, 21, 14, 22]], "depth": 2 },
             { "kind": "water", "rects": [[18, 21, 26, 22]], "level": 14 } ],
  "pens": [ { "rects": [[30, 23, 38, 29]], "barrier": "zoo.wall.net", "door": { "object": "zoo.wall.net_door" } } ] }
```

- **`houses[i]`** (at most 6 `displays`; build order: after research, before finances). `object` is a ride object of
  the aquarium ride type (`zoo.ride.aquarium` or a `zoo.ride.house_*` theme). `tile` is the north-west tile of the 3x3
  footprint, which must be flat at one height. `facing` is the side the doors are on (`west|south|east|north`). The
  entrance and the exit stand just outside the footprint on that side, over the footprint's first and last column;
  for `north` that is `(x, y-1)` and `(x+2, y-1)`, and each needs a path tile in front of it, one step further out.
  A display's `kind` is `reef|jellyfish|shark_tunnel|octopus_den|terrarium|habitat_case|nocturnal_case|aviary_room`,
  and the theme must hold it (`$.houses[i].displays[j].kind` names the path when not). `species` is optional: each
  `{id, count}` is stocked through the stock action, so the species needs a `display` block holding that kind. Costs are
  paid in the build, before `finances` sets the cash.
- **`moats[i]`.** `kind` is `dry` or `water`. `rects` are inclusive tile rects (rectangles only), and a moat may not
  overlap a pen, path, entrance, shop, house, water body or another moat. `depth` is land steps (2..8, default 2). Heights
  are in land-height units, 2 per step.
  - A dry moat is cut after slopes are settled: each tile ends flat, `depth` steps below the ground it stood on.
  - A water moat takes `level` (the surface) and is cut `depth` steps below it, then flooded. Both banks must be at least
    2 steps above the floor, and a water moat's banks may not sit below its `level`.
  - A pen gets no fence on an edge that faces a moat tile. Such a pen must keep a fenced side: a `gate` whose edge does not
    face the moat and opens onto a path tile (keepers feed from there; a moat-only pen has no feed point). A path must reach
    it across at most 2 moat tiles in a straight line, which is how guests view it (`kMoatViewReach`). A pool in the pen
    may not touch the moat water.
- **Net pens and paths.** A path may run through a pen whose `barrier` is `zoo.wall.net` when the pen names a `door` (the
  net door). The builder puts the door on every pen edge where a path inside meets a path outside. Any other pen still
  refuses a path.

#### Replica fidelity: polygon water, bridges, scatter, footprints (M29, D-3770..D-3781)

Additive again (an older build names these as unknown keys). Replica v1 (`data/zoo/replica/bronx-v1.json`, from
`tools/zoo-layout/make_replica.py`) is built on them. The frozen v0 stays in `test/tests/testdata/zoo/layouts/`.

```json
{ "water": [ { "level": 10, "polygons": [[[70, 30], [74, 30], [74, 44], [70, 44]]], "shore": true } ],
  "paths": [ { "from": [72, 41], "to": [79, 41], "bridge": { "height": 14 } } ],
  "scatter": [ { "region": { "polygon": [[30, 20], [40, 20], [40, 30], [30, 30]] },
                 "objects": [ { "id": "rct2.scenery_small.tco", "weight": 5 }, { "id": "rct2.scenery_small.tcf", "weight": 3 } ],
                 "density": 0.30, "seed": 1234,
                 "avoid": { "paths": true, "pens": true, "houses": true, "footprints": true, "water": true, "shops": true, "margin": 1 } } ],
  "pens": [ { "rects": [[40, 40, 50, 50]], "scatter": { "objects": [ { "id": "rct2.scenery_small.tsh0" } ], "density": 0.12, "seed": 99 } } ],
  "footprints": [ { "rect": [20, 20, 25, 23], "pieces": ["rct2.scenery_large.shs2", "rct2.scenery_large.shs1"],
                    "wall": "rct2.scenery_wall.wallcf32", "facing": "south",
                    "colours": [23, 2, 2], "wallColours": [22, 2, 2] } ],
  "credits": "Map data © OpenStreetMap contributors (ODbL)" }
```

- **`water[].polygons`** (instead of `rects`, or with them): each ring lists integer tile-corner vertices. A tile is wet when
  its centre `(2x+1, 2y+1)` is inside the ring (even-odd); rings are rasterised separately and joined. A body needs no holes.
- **`water[].shore`.** With `shore: true` the loader digs the wet tiles to `level - 2` and smooths the banks: ring k of the
  land around the water (8-neighbour, k = 1 next to it) is capped at `level + 2(k-1)`, so ring 1 ends exactly at `level`.
  A body or shore errors when a land tile beside it lies below `level`, and water may not flood a path, shop, entrance or
  pen tile (`$.water[i]`).
- **`paths[].bridge {height}`.** The run is a flat deck at `height` (even, absolute) over the water or dip below it: its
  ground and water must be at least 2 below the deck, no other path may share a deck tile, and each end needs a landing, a
  ground path tile flat at `height` or a ramp whose high end faces the deck. Errors name `$.paths[i]`.
- **`scatter[]`.** A `region` of `rects` or one `polygon`, an `objects` list (`id`, `weight`), a per-tile chance `density`
  (0 < d <= 1), a `seed`, and `avoid` (`paths`, `pens`, `houses`, `footprints`, `water`, `shops`, and a `margin` in tiles).
  The plan is pure: the same layout always plants the same items (a splitmix64 stream, four draws a tile in row-major order).
  Objects that need flat ground skip slopes. `pens[].scatter` takes the same without `region` and `avoid`: it plants over
  the pen's free tiles, on slopes too, which is how a pen on a hillside gets trees (habitat foliage stays flat-only).
- **`footprints[]`.** A level rect (no paths, pens, water or shops on it) filled with large-scenery `pieces`, largest first,
  and fenced with `wall` on the rest; `facing` orients the pieces and keeps a house's doors outside. `colours` and
  `wallColours` are `[primary, secondary, tertiary]` RCT2 colour indices (0..31). Without `colours` the pieces take white,
  grey and white and the wall its default; without `wallColours` the wall takes `colours`.
- **Replica workflow.** `python3 -I tools/zoo-layout/make_replica.py` writes `bronx-v1.json`, `-height.png` and `.todo.md`
  (stdlib only, deterministic, about 1 s; the Python test compares the output with the committed files, so regenerate
  after any change). `REPLICA_DEBUG=<dir>` also writes the OSM overlay PNGs of each area at 8 px a tile. The C++ side:
  `ZOO_USER_DATA_PATH="$PWD/build/zoo-user" build/OpenRCT2Tests --gtest_filter='*ZooReplica*'` (the suite builds the park
  once, under a second), and the 30-day run with `ZOO_LONG_TESTS=1 ... heavy ... --gtest_filter='ZooReplicaLong*'`, or
  `build/openrct2-cli zoo buildpark data/zoo/replica/bronx-v1.json "$SCRATCH/b1.park"` then
  `build/openrct2-cli zoo-sim "$SCRATCH/b1.park" --days 30 --seed 4 --check`. RCT2-mode captures use a scratch user directory
  whose `config.ini` sets `game_path` (see "Running with RCT2 data"): `screenshot "$SCRATCH/b1.park" out.png giant 1 0` for
  the whole park, `screenshot ... 960 640 <x*32+16> <y*32+16> <z> 0 0` for native-pixel views (z is the height times 8).

#### Tracked rides and mechanics (M30, D-3784..D-3789)

Additive again: an older build names `rides` and `staff.mechanics` as unknown keys, and a layout without them builds as
before (no ride step runs, no mechanic is hired, so the RNG stream is unchanged). Replica v1 carries the Wild Asia Monorail
(`tools/zoo-layout/replica/monorail.py` plans it; the fixture is `test/tests/testdata/zoo/layouts/m30-monorail.json`).

```json
{ "rides": [ { "object": "rct2.ride.mono1", "name": "Wild Asia Monorail",
               "track": { "start": [55, 118], "z": 18, "direction": "south",
                          "pieces": ["beginStation", "middleStation", "middleStation", "middleStation", "middleStation",
                                     "endStation", "flat", "flatToUp25", "up25", "up25ToFlat", "rightQuarterTurn3Tiles", "…"] },
               "entrance": [54, 119], "exit": [54, 122], "price": 0, "open": true } ],
  "staff": { "zookeepers": 10, "vets": 2, "mechanics": 1 } }
```

- **`rides[]`.** `object` is a ride object id (it must load as a ride). `name` is optional (the ride's own name rules
  apply). `track.start` is the first piece's tile, `track.z` its base in land-height units, and `track.direction` the
  heading it starts in (`west|south|east|north`). `track.pieces` lists at least one piece, stations inline, each laid where
  the previous one ends. A piece name outside the 14 below is a parse error that lists them: `flat`, `beginStation`,
  `middleStation`, `endStation`, `flatToUp25`, `up25`, `up25ToFlat`, `flatToDown25`, `down25`, `down25ToFlat`,
  `leftQuarterTurn3Tiles`, `rightQuarterTurn3Tiles`, `leftQuarterTurn5Tiles`, `rightQuarterTurn5Tiles` (what the monorail
  builds without diagonals, banks or sloped curves). `entrance` and `exit` are tiles; `price` (default 0) is money as
  elsewhere; `open` (default true) opens the ride once it is built.
- **Validation** (`$.rides[i]…`): every track tile, the entrance and the exit lie on the usable map on owned land, and
  none of them stands on a house or its doors, a shop, a footprint, explicit scenery or the park entrance. The entrance
  and the exit each sit beside a station piece, off the ride's own track, and not on the same tile.
- **Build.** Each piece is placed by a game action in file order under `$.rides[i].track.pieces[k]`, so the first piece
  that will not place names its JSON path (ground or a path in the way, too high, or track below a pen's clearance:
  over a pen the track's underside must clear the fence or the tallest animal by 16 z, D-2805). Then the entrance, the
  exit, the name, the price, and opening when `open`. After the build no track support may stand on a wet tile or a path
  tile, else `$.rides[i].track.pieces[k]` (D-3787). A support stands where its piece paints one (the monorail's own rule:
  every station tile, and a straight's supports only on alternate tiles), and over a pen only on a footing tile.
- **Around the track.** Every ride tile (track, entrance and exit) is kept free of `scatter[]` items and of pen foliage
  and pen scatter. Troughs, enrichment and ponds keep their fixed places on the pen's first rect, so a generator keeps
  the track off them.
- **Running.** A layout ride runs and guests ride it whether or not the player's ride menu is enabled (D-3785); the
  build menu stays as the scenario sets it.
- **`staff.mechanics`** (0..64, default 0): mechanics hired after the keepers and vets, to inspect and fix the rides
  (D-3789). Each hire draws on the scenario RNG, which is why a layout without the key hires none.

#### Several park entrances (D-3790)

`entrance` takes one park entrance. `entrances` takes a list of them in the same form, for a park with several gates
(replica v1: the Fordham Road Gate and the Asia Gate). A layout gives one key or the other; both together is an error at
`$.entrances`. Errors name the item (`$.entrances[1].tile`), and a single `entrance` keeps its old paths, so older layouts
load, build and pin exactly as before.

```json
{ "ownership": { "ownAll": true, "unown": [[1, 16, 2, 16], [27, 16, 28, 16]] },
  "entrances": [ { "tile": [3, 16], "facing": "east" }, { "tile": [26, 16], "facing": "west" } ],
  "peepSpawns": [ { "tile": [1, 16], "facing": "west" }, { "tile": [28, 16], "facing": "east" } ] }
```

- Each entrance is built in file order and checked like the single one: flat ground, outside every pen, and kept clear
  of footprints, houses, shops, scenery, bridges, scatter and ride tiles.
- Give each gate its own unowned approach path and a spawn on it (`peepSpawns` already takes a list). The spawn's
  `facing` points away from the park: new guests walk the other way. Each new guest takes a spawn at random and walks
  in through the gate in front of it. The engine already handles several entrances: guests leaving head for the
  nearest one, and each charges the entrance fee.

#### A rundown zoo: animal state and dung (D-3803)

Optional keys, `schemaVersion` stays 1. Absent, the build is what it was (no entity is touched, nothing draws on the RNG);
`ZooLayoutPin` and `ZooReplicaScenario` hold the existing parks byte-identical.

```json
{ "pens": [ { "dung": 6,
    "animals": [ { "species": "zoo.animal.zebra", "count": 4,
                   "state": { "ill": 1, "health": 120,
                              "needs": { "food": 80, "water": 60, "enrichment": 40 } } } ] } ] }
```

- **`animals[].state`** applies to the animals of that entry after they spawn. `ill` is 0 to the entry's `count`
  (higher is an error at `...state.ill`): that many animals, lowest entity id first, are ill from day 0 (a vet is
  needed; illness never heals alone). `health` is 1 to 255 (all the entry's animals). `needs` holds any of `food`,
  `water`, `space`, `enrichment`, `habitat`, `social`, each 0 to 255; a missing field keeps the spawn value, and the
  sim recomputes `space`. Welfare follows. Any other key is an error.
- **`pens[].dung`** is 0 to 64 dung piles of the pen's first animal entry's species (a pen with no animal entry and
  `dung` above 0 is an error). Tiles come from a pen-seeded splitmix64 shuffle of the pen's tiles, each used once before
  any repeats.

#### A starting crowd and opening marketing (D-3792, D-3793)

Both keys are optional. Absent (or `startingGuests` 0) the build is byte-for-byte what it was: no guest is made, nothing
draws on the scenario RNG, no campaign starts. An older build names them as unknown keys.

```json
{ "startingGuests": 300,
  "marketing": [ { "type": "parkEntryHalfPrice", "weeks": 4 },
                 { "type": "ride", "weeks": 2, "ride": 0 },
                 { "type": "foodOrDrinkFree", "weeks": 1, "item": "burger" } ] }
```

- **`startingGuests`** is an integer from 0 to 2000 (`$.startingGuests` names a bad value). The game lets guests in at about
  5.7 a day whatever the rating (the per-tick ceiling in `Park.cpp`), so a large zoo would stay empty for weeks; this is the
  opening crowd, and it does not change how guests arrive afterwards. After the park is built, each guest is put on a level,
  open (not a queue) footpath that a guest can walk to from the path in front of any entrance, owned land only, along
  ramps and decks as staff walk them. The tiles are put in row-major order and shuffled with the layout's own splitmix64
  (seeded from `seed`, never the game RNG), and the guests take them in turn, so no two share a tile until there are more
  guests than tiles; each stands at its own spot inside the tile. Their looks and needs are the engine's own
  (`Guest::generate`), which draws on the scenario RNG: that is why only a layout that sets the key sees any change. They
  count as in the park (`numGuestsInPark`), not as heading for it. A layout with no path in front of an entrance fails
  at `$.startingGuests`.
- **`marketing[]`** entries run after the finances (so they are paid from `finances.cash`, as a player's would be: a
  campaign the cash cannot cover fails the build at `$.marketing[i]`), after the park is opened. `type` is one of
  `parkEntryFree`, `rideFree`, `parkEntryHalfPrice`, `foodOrDrinkFree`, `park`, `ride` (anything else is an error that
  lists them, at `$.marketing[i].type`); `weeks` is 1 to 255. `ride` and `rideFree` also need `ride`, an index into the
  layout's `rides[]`. `foodOrDrinkFree` also needs `item`, a food or drink name (`burger`, `drink`, `chips`, `iceCream`,
  and so on; the error lists them). The game keeps one campaign of each type, so a type may appear once. Other keys on
  an entry are errors. bronx-v1 asks for 300 starting guests and starts no campaign.
- Keep other paths off a gate's approach. Two path tiles side by side join, so a park path beside the approach would
  let guests walk round the gate.

### Scenario recipes: the fictional zoos (M31, D-3795..D-3809)

A fictional scenario is one recipe, `data/zoo/recipes/<id>.json`. `tools/zoo-layout/make_fictional.py` turns it into a
layout (`data/zoo/fictional/<id>.json` and `<id>-height.png`), and `zoo buildpark` turns that into the shipped park
(`data/zoo/scenarios/<id>.park`, installed into the scenario list). The output depends only on the recipe.

```sh
tools/zoo-layout/build_pack.sh --all                          # every recipe: layout, then park
tools/zoo-layout/build_pack.sh data/zoo/recipes/cobble-green.json
python3 -I tools/zoo-layout/make_fictional.py <recipe.json ...> [out_dir]   # layouts only
python3 -I tools/zoo-layout/make_fictional.py --fixtures      # the 11 test fixtures into test/tests/testdata/zoo/layouts/pack
python3 -I tools/zoo-layout/fictional/sweep.py --sizes 64 96 --seeds 40     # seeds that do not lay out, and re-draws
build/openrct2-cli zoo-sim data/zoo/scenarios/cobble-green.park --scenario --set player=generic,earlyCompletion=1 \
  --days 490 --seed 4 --out "$SCRATCH/cg.json"                # tuning: the generic player (D-3805)
```

```json
{ "recipeVersion": 1, "id": "cobble-green", "name": "Cobble Green", "blurb": "A village green …",
  "tier": "beginner", "size": 64, "style": "meadow", "seed": 3101, "level": "empty",
  "money": { "cash": 8000.0, "loan": 0.0, "maxLoan": 10000.0 },
  "species": ["zoo.animal.capybara", "zoo.animal.meerkat", "zoo.animal.flamingo", "zoo.animal.ring_tailed_lemur"],
  "research": [ { "animals": ["zoo.animal.zebra"] }, { "rides": ["rct2.ride.burgb"] } ],
  "objective": { "kind": "animalsBy", "year": 2, "target": 30 } }
```

- **Fields.** Every key is required and unknown keys are errors at every level; `make_fictional.py` reports every problem
  at once, each with its JSON path (`$.money.loan: …`). `id` is a lower-case slug and must be the file's name. `tier` is
  `beginner|challenging|expert` (the scenario list's heading). `size` is 64, 96 or 128. `style` is `meadow`,
  `valley-river`, `forest`, `coast`, `island`, `quarry`, `highland` or `delta`. `seed` is a non-negative integer; a draw
  that cannot be laid out is re-drawn from sub-seeds of it, deterministically. `money` is in pounds in steps of 0.10, and
  `loan` may not pass `maxLoan`. `objective` follows the layout loader's rules (`animalsBy`, `speciesCount`,
  `avgWelfareBy` with `welfare`, `birthsBy` with `housed`, optional `requiredKind`; `year` is the deadline,
  245 days a year).
- **Species and research** (D-3796). `species` are the only animals on offer at the start, and `research` (steps of
  `animals` or `rides`, researched in order) is the only thing research can bring. Every other `zoo.animal.*` object goes
  in the layout's `unloadSpecies`, so it can be neither bought nor researched. Species and `zoo.*` research ids must be
  objects in `data/zoo/objects`; `rct2.*` rides are checked by prefix only. A `rundown` or `working` recipe must list a
  species some pen at its level can hold (penguins alone at `rundown` are refused at `$.species`).
- **Aquarium rule** (D-3824). A `working` recipe with an aquarium species gets a prebuilt `zoo.ride.aquarium`, one tank per
  species, counted first against the houses cap. Research never makes an aquarium available, so a tank species is refused
  at its `$.species` or `$.research` path unless a prebuilt tank holds it or can be stocked with it (capacity mirrors
  `CanStock` in `TankKind.cpp`). It is a refusal, not the old silent drop.
- **`speciesCount` cap** (D-3825). `recipe.parse`/`load` take `winnable=True` (`make_fictional` sets it for the pack,
  fixtures don't). A `speciesCount` target above the species the generic player can house (pen, water and aviary species
  from `species` plus `research`, plus prebuilt display species) is refused, and a `requiredKind` is checked separately
  (the engine needs housed >= target and one animal of that kind). The cap protects winnability only; a human can still
  build houses. A network covering under 0.6 of the land is a layout problem and the draw is redone.
- **`level`** (D-3797, D-3804, D-3808):
  - `empty`: the entrance, a spine and a closed loop of path, flat owned expansion plots (about one per 350 tiles of
    land), no pens, no stalls, no staff.
  - `rundown`: 3 to 8 cramped pens (60-75% of the animals' space) with dung and hungry, thirsty, bored animals at health
    200; one animal is ill in each of the third of the pens nearest the gate (at least one). Two dated stalls, a keeper
    for every two pens and a vet for every four, and whatever loan the recipe sets.
  - `working`: 5 to 14 roomy pens (100-150%), stalls along the network, a house where the species allow and a starting
    crowd (60, 120 or 200 guests by size).
  - The gate fee is the tier's: 4, 5 or 6 pounds.
- **Tests.** `python3 -m unittest discover -s tools/zoo-layout/tests` holds every fixture and shipped recipe to the
  layout invariants (no dead ends, everything reachable, the pen and plot floors, the loader's habitat limits) and to the
  committed layouts. The C++ pins are `ZooScenarioPack.*` (the park matches the builder, the scenario list shows it under
  its tier, it loads with its money, objective and species, every path connects; the list test needs
  `cmake --install build`). The winnability runs (D-3800) are `ZOO_LONG_TESTS=1 … --gtest_filter='*ZooScenarioPackLong*'`
  (the `Recipes/` prefix needs the leading `*`): beginner and challenging recipes must win under the generic player on
  seeds 4 and 7, no earlier than 25% (beginner) or 40% (challenging) of the deadline; expert ones must reach 600 per mille by it; one that starts with
  animals must run 30 days with no player, no deaths and every path connected. The pack takes about 8 min CPU, run as 2 gate shards.

## 8. Open base graphics and screenshots

With `ZOO_NO_RCT2=1` the stub g1 is blank except for the entries listed in
`data/zoo/g1-open/manifest.json`. They are open, procedurally generated placeholders (no RCT2
data, no Blender). The loader is `src/openrct2/opendata/BaseGraphics.*`, called from `GfxLoadG1`
(stub path) and `ImageTable::LoadObjectImages`. It finds the set in `$ZOO_G1_OPEN_PATH`, else
`<install>/share/openrct2/zoo/g1-open` (`ninja -C build install` copies it). If the set is
missing, the stub stays blank and a warning is logged.

| Covered | g1 / ObjData slots |
|---|---|
| `rct2.terrain_surface.grass`: all 23 entries (mown, stripes, grid, grown, long, underground) x 19 slope images | g1 1915..1971, 2663..3042, icon 5579 |
| `rct2.terrain_edge.rock` faces, offsets 0..9 (straight, wedges, both edges) | g1 1579..1588 |
| Blank tile (`SPR_BLANK_TILE`): a flat tile in black (palette 10), painted on every tile beyond the map edge | g1 3123 |
| `rct2.footpath_surface.tarmac`: flat pieces, corner fills, slopes | `$RCT2:OBJDATA/TARMAC.DAT[0..50]` |
| `rct2.peep_animations.guest`: every animation image (walking has 6 frames x 4 facings, the rest stand) | g1 6409..11228 |
| `rct2.peep_animations.handyman` | g1 11261..11440 |
| Tile selection outlines (corner, edge, quarter) x 19 slope shapes, drawn with the engine's marker palettes | g1 3043..3099 |
| Toolbar buttons (normal, pressed, zoom disabled) | g1 5597..5634 |
| Flat button icons (previous .. park entrance) | g1 5160..5197 |
| Tab frames and tab icons (each animation repeats one drawing) | g1 5198..5200 and the `SPR_TAB_*` animation ranges in 5201..5568 |
| Resize grip | g1 5058 |

Zoo objects (capybara, zookeeper, wooden fence) carry their own images in `data/zoo/objects/` and
draw in any mode. Still blank: path railings and bridges (only drawn on elevated or sloped
paths), terrain smoothing masks, edge tunnels and underground edges, font sprites, peep faces, land tool sizes, ride construction and other UI sprites,
mechanic/security/entertainer peeps, peep icons, scenery, and every `$RCT2:OBJDATA` object
other than TARMAC.DAT. Slope image 16 (`slope 27`) of each terrain entry is empty on purpose:
its surface projects to a line.

Regenerate the set (deterministic, stdlib Python):

```sh
python3 -I tools/zoo-art/make_base_gfx.py          # rewrites data/zoo/g1-open
```

Geometry is taken from the paint code (`Paint.Surface.cpp`, `Paint.Path.cpp`, `Paint.Staff.cpp`)
and checked by `test/tests/zoo/BaseGraphicsTests.cpp` against the engine projection. Peeps use
the primary and secondary remap ranges, so the engine recolours shirts and trousers.

Screenshots (`screenshot <park> <png> <width> <height> <x> <y> <z> <zoom> <rotation>`, world
coordinates of the view centre):

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"

# The M1 sign-off images (docs/zoo/M1-SIGNOFF.md). Day 84: the keeper is at the fence on the way
# to the day-85 restock and a crowd is viewing. The view centre is the pen centre, tile (13,16), at z 112.
build/openrct2-cli zoo-sim scripted:m1-capybara --days 84 --seed 1 --save-park "$SCRATCH/m1-d84.park" --out /dev/null
build/openrct2-cli screenshot "$SCRATCH/m1-d84.park" docs/zoo/screenshots/m1-capybara.png 960 640 432 528 112 0 0
for r in 0 1 2 3; do   # rotations; tiled 2x2 into m1-capybara-rotations.png
  build/openrct2-cli screenshot "$SCRATCH/m1-d84.park" "$SCRATCH/r$r.png" 480 320 432 528 112 0 $r
done
magick \( "$SCRATCH"/r0.png "$SCRATCH"/r1.png +append \) \( "$SCRATCH"/r2.png "$SCRATCH"/r3.png +append \) \
  -append docs/zoo/screenshots/m1-capybara-rotations.png
# Movement: the same 480x320 view after --days 10 and --days 11, side by side in m1-capybara-day10-11.png.
# These record the M1 sign-off; since M4 the same commands also draw the trough and log (D-1010).

# M4: the same view on day 16, with the trough (south corner) and the log (west corner) in the pen.
build/openrct2-cli zoo-sim scripted:m1-capybara --days 16 --seed 1 --save-park "$SCRATCH/m4-d16.park" --out /dev/null
build/openrct2-cli screenshot "$SCRATCH/m4-d16.park" docs/zoo/screenshots/m4-welfare.png 960 640 432 528 112 0 0

# M5: one pen per species on day 12 (m5-capybara, m5-flamingo, m5-giant-tortoise, m5-meerkat, m5-zebra), same
# view. Each pen has its species' terrain, foliage, ponds and fence, a gate on the east panel (screen lower left)
# and dung; in m5-capybara and m5-flamingo the keeper is inside cleaning. Sand and pond water draw blank or as bare
# edges under ZOO_NO_RCT2 (not in the open set, BLOCKERS).
for sp in capybara flamingo giant-tortoise meerkat zebra; do
  build/openrct2-cli zoo-sim scripted:m5-$sp --days 12 --seed 1 --save-park "$SCRATCH/m5-$sp.park" --out /dev/null
  build/openrct2-cli screenshot "$SCRATCH/m5-$sp.park" docs/zoo/screenshots/m5-$sp.png 960 640 432 528 112 0 0
done

# M6: m6-choice on day 14, view centre the spine between pen A (north, full habitat) and pen B (south, no water,
# log or foliage), tile (10,16). Guests watch from both sides of the spine; a donation box stands on each free edge
# of the spine tiles facing the pens. Rotations tiled 2x2 as for M1.
build/openrct2-cli zoo-sim scripted:m6-choice --days 14 --seed 1 --save-park "$SCRATCH/m6-d14.park" --out /dev/null
build/openrct2-cli screenshot "$SCRATCH/m6-d14.park" docs/zoo/screenshots/m6-choice.png 960 640 336 528 112 0 0
for r in 0 1 2 3; do
  build/openrct2-cli screenshot "$SCRATCH/m6-d14.park" "$SCRATCH/m6r$r.png" 480 320 336 528 112 0 $r
done
magick \( "$SCRATCH"/m6r0.png "$SCRATCH"/m6r1.png +append \) \( "$SCRATCH"/m6r2.png "$SCRATCH"/m6r3.png +append \) \
  -append docs/zoo/screenshots/m6-choice-rotations.png

# M7: the m7-*.png opening views are history: M12 replaced those scenarios (D-2207); the M12 views follow.
# M12: each scenario's opening view, centred over the first three pen slots.
for id in duckweed-common harebell-heights slatefall-quarry fernley marshlight; do
  build/openrct2-cli screenshot data/zoo/scenarios/$id.park docs/zoo/screenshots/m12-$id.png 960 640 400 528 112 0 0
done

# The demo zoo.
build/openrct2-cli zoo demopark "$SCRATCH/demo.park" 3000
build/openrct2-cli screenshot "$SCRATCH/demo.park" docs/zoo/screenshots/basegfx-minimal-park.png 960 640 400 528 0 0
```

Inspect the PNGs at native pixels. `basegfx-minimal-park.png` is the plain demopark output, capybaras
included. `basegfx-minimal-park-animals.png` predates step 12 (animals
were not saved then, B-701) and was made with a throwaway patch; `zoo demopark` parks now keep
their animals, so the plain commands above show them.

### Window screenshots (M2 UI)

The GUI renders its windows without RCT2 data: under `ZOO_NO_RCT2` text uses system TrueType fonts (D-903),
though g1 icons stay blank (B-901). `ZOO_UI_SHOWCASE=<dir>` runs a scripted tour of the zoo windows on any park
with an enclosure, saves one PNG per step into `<dir>` and quits (D-904). It needs a desktop session (it opens a
real window) and prints `[zoo-ui-showcase]` lines, including whether viewport picking hit the animal.

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
build/openrct2-cli zoo-sim scripted:m1-capybara --days 20 --seed 1 --save-park "$SCRATCH/m2.park" --out /dev/null
ZOO_UI_SHOWCASE=docs/zoo/screenshots build/openrct2 "$SCRATCH/m2.park"
#  -> m2-main-view, m2-animal-place, m2-area-not-enclosed, m2-animal-window,
#     m2-enclosure-window, m2-staff-zookeepers, m2-zookeeper-window (.png)
```

### M8 UI walk (rides off)

`ZOO_UI_SHOWCASE_TOUR=m8` runs a different tour (D-1814). On Duckweed Common it opens Construct ride, F5, a stall's
ride window, Research, Staff and the scenario objective dropdown; then the title screen and its toolbox; then
EverythingPark's toolbar and New Ride. Each step adds its visible widgets and dropdown rows to `<dir>/walk.json` and
saves `m8-<step>.png`. The process exits 2 if a zoo park shows a ride-construction entry or EverythingPark misses
one. Use a fresh user folder so the title defaults to `*ZOO`; run from the repo root (EverythingPark is read from
`test/tests/testdata/parks/`, or `ZOO_UI_SHOWCASE_EVERYTHING_PARK`).

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m8-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
ZOO_UI_SHOWCASE="$SCRATCH/m8" ZOO_UI_SHOWCASE_TOUR=m8 build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
```

### M9 UI walk (lifecycle)

`ZOO_UI_SHOWCASE_TOUR=m9` (D-1912) picks the first pen with three or more animals that age and an adult female.
It shows the pen, the animal window of an expecting female and of a juvenile, the enclosure window before and
after its breeding switch is pressed, an animal's sell button and the sale, and the finance summary. It then
brings the mother's birth forward to the next day start and saves a frame every 16 ticks across it into
`<dir>/birth/`, logging the mother's screen position per frame. A pregnancy or juvenile the park lacks is staged
on the animal and listed under `staged` in `walk.json`. The process exits 2 if a window line, caption or effect is
missing, or if a newborn appears away from its mother.

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m9-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
ZOO_UI_SHOWCASE="$SCRATCH/m9" ZOO_UI_SHOWCASE_TOUR=m9 build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
# The committed m9-*.png come from m9-breeding at day 120, where the pregnancy and juveniles are real:
build/openrct2-cli zoo-sim scripted:m9-breeding --days 120 --seed 1 --save-park "$SCRATCH/d120.park" --out /dev/null
ZOO_UI_SHOWCASE="$SCRATCH/m9b" ZOO_UI_SHOWCASE_TOUR=m9 build/openrct2 "$SCRATCH/d120.park"; echo $?
```

For `rct2-m9-*.png`, unset `ZOO_NO_RCT2` and `ZOO_G1_OPEN_PATH` and add `--rct2-data-path "<install>"` after the
park (options go last).

### M10 art walk (every species, juvenile, fence and the keeper)

`ZOO_UI_SHOWCASE_TOUR=m10` (D-2014) runs on m1-control. It plays a player's build on the running park
(`ScriptedParkBuilder`, attach mode, with no money so no cost labels float over the scene): a steel pen holding an
adult and a juvenile of each species (the juvenile is staged by age), and a 2x2 ring of each of the six fences, once
in its default colour and once painted bright red with `WallSetColourAction`. At zoom 0, 1 and 2 it saves
`m10-pen-z<N>`, `m10-fences-z<N>` and `m10-keeper-z<N>`. It then waits for the view to stand still, waits for an
adult to walk, and saves 8 frames 4 ticks apart into `<dir>/walk/`. `walk.json` records the screen position of each
animal, fence block, keeper and walk frame. The process exits 2 if the build fails, a species lacks an adult or a
juvenile, a fence block lacks a wall or has the wrong colour, or the view moves during a walk.
`tools/zoo-art/showcase_crops.py` (needs ImageMagick) turns a run into 4x nearest-neighbour review sheets:
`m10-crops-animals-z<N>` (adults, then juveniles, then the keeper), `m10-crops-fences-z<N>` and `m10-crops-walk-z<N>`
(the 8 frames, all cut from one screen window).

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m10-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
build/openrct2-cli zoo-sim scripted:m1-control --days 1 --seed 1 --save-park "$SCRATCH/m10-base.park" --out /dev/null
ZOO_UI_SHOWCASE="$SCRATCH/m10" ZOO_UI_SHOWCASE_TOUR=m10 build/openrct2 "$SCRATCH/m10-base.park"; echo $?
cp "$SCRATCH"/m10/m10-*.png docs/zoo/screenshots/
python3 -I tools/zoo-art/showcase_crops.py "$SCRATCH/m10" docs/zoo/screenshots
```

For `rct2-m10-*.png`, run the same tour with a scratch user folder whose `config.ini` sets `game_path` (see "Running
with RCT2 data") and `ZOO_NO_RCT2`/`ZOO_G1_OPEN_PATH` unset, copy each `m10-*.png` as `rct2-m10-*.png`, and pass
`--prefix rct2-m10-` to `showcase_crops.py`. They are gitignored (D-1701).

### M12 scenario list

`ZOO_UI_SHOWCASE_TOUR=m12` opens the scenario list from the title screen and points at each zoo scenario in turn,
saving `m12-scenario-select-<n>.png` with its name and description shown and logging the window's rectangle. It exits
2 unless the list holds exactly the five M12 scenarios (an install made before M12 still holds the old three: remove
them from `<install>/share/openrct2/scenario/zoo`). The five frames, cropped to the window, are stacked into one image:

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
ZOO_UI_SHOWCASE="$SCRATCH/m12" ZOO_UI_SHOWCASE_TOUR=m12 build/openrct2 | tee "$SCRATCH/m12.log"; echo $?
rect=$(grep -m1 -o 'window [0-9x+]*' "$SCRATCH/m12.log" | cut -d' ' -f2)
magick "$SCRATCH"/m12/m12-scenario-select-{1,2,3,4,5}.png -crop "$rect" +repage -append \
  docs/zoo/screenshots/m12-scenario-select.png
```

Since M32 the tour also saves `m12-scenario-list-end.png`, the list scrolled to its bottom (the full list no longer fits one view).

### M11 care walk (the vet, a treatment, a recapture, a dry trough)

`ZOO_UI_SHOWCASE_TOUR=m11` runs on Duckweed Common. In the first pen with two animals it hires a vet through the
builder (attach mode, with no money for the hire) and checks the staff list's vet tab (the hire button reads "Hire
new vet"); drains the pen's trough and checks the enclosure window's red "Water: 1 trough(s), lowest 0%" line,
then fills it again; and saves the vet at zoom 0, 1 and 2. It then makes one animal ill and follows the vet's whole
treatment, and lets another out on the grass east of the pen and follows the keeper's whole recapture (dart, lead
home, release), saving a frame every 16 ticks into `<dir>/treatment/` and `<dir>/recapture/` with the actors'
screen positions in `walk.json`. The animal window is checked while ill, being treated, escaped, sedated and led
home; a still taken on a state change waits two ticks for the redraw. What it stages is listed under `staged`. The
process exits 2 if a line is missing, the vet does not treat its patient within 8000 ticks or the escapee is not
home within 14000. `tools/zoo-art/care_sheets.py` (needs ImageMagick) makes `m11-crops-vet` (4x) and the native-pixel
`m11-treatment-sheet` and `m11-recapture-sheet` (12 evenly spaced frames, all cut from one screen window).

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m11-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
ZOO_UI_SHOWCASE="$SCRATCH/m11" ZOO_UI_SHOWCASE_TOUR=m11 build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
cp "$SCRATCH"/m11/m11-*.png docs/zoo/screenshots/
python3 -I tools/zoo-art/care_sheets.py "$SCRATCH/m11" docs/zoo/screenshots
```

For `rct2-m11-*.png`, run the same tour with a scratch user folder whose `config.ini` sets `game_path` (see
"Running with RCT2 data") and `ZOO_NO_RCT2`/`ZOO_G1_OPEN_PATH` unset, copy each `m11-*.png` as `rct2-m11-*.png`, and
pass `--prefix rct2-m11-` to `care_sheets.py`. They are gitignored (D-1701).

Ground sprites in the open set (terrain, the blank tile, rock edges) start on a multiple of 8 world pixels from
their paint position, as RCT2's do, so they meet with no seam at every zoom level (D-1817).
Run it with `game_path` (see below) for `rct2-m8-*.png`; those are never committed.

### M13 UI walk (staff tasks, escapee window, gate swing, every zoo window)

`ZOO_UI_SHOWCASE_TOUR=m13` runs on Duckweed Common. It stages each staff task (idle, feeding, cleaning, refilling,
recapturing, treating) on a keeper or the vet and checks the staff window's action line against the task's name (never
"Walking", never "(undefined string)"), saving `m13-staff-*.png` with the sim paused for the still. It lets an animal
out clear of every pen and checks the animal window's home, escape and thought rows while it is escaped, sedated and led
home (`m13-animal-*.png`). It walks the keeper through the pen gate, saving a frame every second tick into `<dir>/gate/` with the
door's and keeper's screen positions in `gate.json`, then opens every zoo window (`m13-window-*.png`), the title menu
(`m13-title-menu.png`) and the scenario list. The process exits 2 on any violation (a wrong line, a missing window, a
state that never comes) and writes the sprite audit first.

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m13-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
ZOO_UI_SHOWCASE="$SCRATCH/m13" ZOO_UI_SHOWCASE_TOUR=m13 build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
cp "$SCRATCH"/m13/m13-*.png docs/zoo/screenshots/
python3 -I tools/zoo-art/care_sheets.py --gate "$SCRATCH/m13" docs/zoo/screenshots --prefix m13-
```

`rct2-m13-*.png` come from the same walk with `game_path` set (see "Running with RCT2 data"); they are gitignored.

### M14 gate capture (the pen gate's swing at zoom 0, D-2416)

`ZOO_UI_SHOWCASE_TOUR=m14` runs on the m10 base park. It removes every guest and closes the park, builds a 3x3 steel
pen on a clear plot, and saves the gate edge empty and then the gate shut, at 30 and at 90 degrees, with the sim
paused, in each of the four camera rotations (`gate-r<N>-<pose>.png`). It then places one animal (a pen needs a
resident to have a gate) and walks a keeper in and back out, tracing the door level and the keeper every tick and
saving a frame every second tick into `crossing/`. `gate.json` holds each still's window and occluders and the trace.
`gate_check.py` fails on any entity in front of the gate, on any two poses of a rotation that are not clearly
different shapes (1 - IoU < 0.35 or fewer than 150 changed pixels), and on a crossing that jumps a level, flickers or
does not open and shut smoothly. The process exits 2 if a step cannot be staged.

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/m14-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
build/openrct2-cli zoo-sim scripted:m1-control --days 1 --seed 1 --save-park "$SCRATCH/m14-base.park" --out /dev/null
ZOO_UI_SHOWCASE="$SCRATCH/m14" ZOO_UI_SHOWCASE_TOUR=m14 heavy build/openrct2 "$SCRATCH/m14-base.park"; echo $?
python3 -I tools/zoo-art/gate_check.py "$SCRATCH/m14" --sheet docs/zoo/screenshots/m14-gate-poses.png \
  --crossing-sheet docs/zoo/screenshots/m14-gate-sheet.png
```

The M14 art walk is the m10 tour on the same base park, cropped with `showcase_crops.py "$SCRATCH/m10"
docs/zoo/screenshots --prefix m14-`, with `m10-pen-z<N>.png` copied as `m14-pen-z<N>.png`.
A crop whose box also holds another animal's anchor is outlined in red and named on stdout: the pen's animals wander,
so two can share a cell. Judge every sprite set alone on `docs/zoo/screenshots/m14-sprites-z0.png`, drawn from the
packaged images (adult and juvenile per species, keeper and vet, 4 views, x4 on flat grass):
`python3 -I tools/zoo-art/sprite_sheet.py docs/zoo/screenshots/m14-sprites-z0.png`.

### Rides in the harness and the m18 tour (M18)

`ScriptedParkBuilder` builds rides through game actions in any mode: `ride(objectId)` makes a ride the current one;
`track(piece, tile, direction, z)` and `trackRun(pieces, tile, direction, z)` lay its track (a run that ends where it
started closes the circuit); `rideEntrance`, `rideExit` and `openRide(price)` finish it; `shop(objectId, tile,
direction)` places an open stall; `researchRides(invented, uninvented)` puts ride objects on the research lists; and
`boardRiders(tile, count)` sends guests from a path tile to the current ride through their own pathfinding.
`zoo/harness/RideThroughExhibit.h` builds the step 11 exhibit (a monorail loop whose high side crosses a 6x6 zebra
pen) for `ZooRideThrough.MonorailOverZebras` and the tour. Tests that need `rct2.ride.*` objects read the objects
package headless and skip when it is missing (D-2812).

`ZOO_UI_SHOWCASE_TOUR=m18` runs on Duckweed Common. It saves `m18-new-ride.png` (the zoo build tabs, checked by the
M17 tab invariant), `m18-research.png`, `m18-research-funding.png`, `m18-research-animals-tip.png` (a mouse-motion
event rests the pointer on the Animals checkbox and the game's own hover opens its tooltip) and
`m18-finances-research.png`, then builds the exhibit and, once a train nears the pen, saves 90 frames 4 ticks apart at
zoom 0 to `ride/m18-ride-f<n>.png` with every car's and zebra's world and screen position in
`ride/m18-ride-frames.csv`. Last it builds a one-tile zebra corridor that a junior coaster climb crosses, so the
climb's footing on (9, 11) walls the trough off (D-2826), makes the zebra thirsty and saves a frame every 4 ticks from
the moment it sets off until it drinks to `squeeze/m18-squeeze-f<n>.png`, with its position, tile and state in
`squeeze/m18-squeeze-frames.csv`; it is a violation if the zebra drinks without crossing the footing tile or comes
within its lane clearance of the pylon (D-2827). In open mode the park refuses rides without open art
(D-2808), so the tour stops after the research captures. It needs RCT2 data for the frames; exit 2 is a violation.

```sh
ZOO_USER_DATA_PATH="$SCRATCH/m18-user" ZOO_UI_SHOWCASE="$SCRATCH/m18" ZOO_UI_SHOWCASE_TOUR=m18 \
  heavy build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
```

### Animal list tour (D-3500)

`ZOO_UI_SHOWCASE_TOUR=alist` runs on the m10 base park (`zoo-sim scripted:m1-control --days 1`). It builds a steel pen
with a pair of every species, stages their stats, opens the rides and stalls list on its Animals tab and saves
`alist-welfare`, `alist-dropdown` (the stat dropdown open), `alist-age`, `alist-status` and `alist-after-sale` (one
animal sold, the list rebuilt). The list window is 340x240 at (32, 32); crop to it with
`magick alist-X.png -crop 340x240+32+32 +repage`. Exit 2 if the tab is missing. Copy the crops as
`docs/zoo/screenshots/rct2-alist-*.png` (gitignored).

### Awards page tour (D-3565)

`ZOO_UI_SHOWCASE_TOUR=awards` runs on any zoo park (Duckweed Common will do). It gives the park three sets of zoo awards
(ids 17-20, 21-24, 25-26), opens the park window on its awards page and saves `awards-1`..`awards-3`. The window is
230x182 at (1050, 30) in a 1280x720 frame: crop with `sips -c 182 230 --cropOffset 30 1050 awards-1.png`. Exit 2 if the
page does not open or an award draws the trophy instead of its own icon. Copy the crops as
`docs/zoo/screenshots/rct2-awards-page-*.png` (gitignored). Zoo award notes: ids, thresholds and rotation are
D-3540..D-3549 and the icons D-3560..D-3565 in DECISIONS.md.

### M26 capture helpers

Two helpers for the M26 capture gate (D-3747). Neither changes a default run.

- `ZOO_M24_THEME=<bird|reptile|nocturnal|small_mammal|jungle> ZOO_UI_SHOWCASE_TOUR=m24` builds that theme's house with its
  displays on the m10 base park instead of the aquarium, saves `m26-<theme>-built.png` and `m26-<theme>-displays.png` (the
  Displays page) and stops.
- `ZOO_M27_HOUSE=<species id> ZOO_M27_NAME=<name> ZOO_UI_SHOWCASE_TOUR=m24` on a loaded replica park (`zoo buildpark` output)
  opens the Displays page of the house that stocks that species and saves `m27-<name>-displays.png` (M27 gate: anaconda,
  Komodo dragon, maleo and tufted puffin pick the four replica reptile and bird houses). `ZOO_M27_PAGE=<n>` first presses the species list's next-page button n times.
- `ZOO_M26_SWIM_CAPTURE=<dir>` with the `*WritesTheSwimmerCrossingCapture*` test builds `m26-exhibits.json`, stages one of
  the dry-moat tiger pen's tigers (a swimmer) on the water-moat pen's top row and, every 6 ticks of a 1200-tick run, saves
  `f<tick>.park` and appends every animal's position to `trace.csv`. `openrct2-cli screenshot` in RCT2 mode turns the saves
  into the frames (a tiger leaves the bank, swims the two moat tiles and climbs out on the far path, with no jump between
  frames).

### Sprite audit (M13, D-2303, D-2314, D-2320)

`ZOO_SPRITE_AUDIT=<file.json>` makes the game write every g1 or object-data sprite a walk asked for and found blank,
by surface (widget, viewport or load) with counts and the screenshot each was drawn for. Run each walk with its own file,
then merge and gate them:

```sh
python3 -I tools/zoo-art/sprite_audit.py --widget-strict --out m13-final.json --viewport-out m15-backlog.json "$SCRATCH"/audit/audit-*.json
```

`--widget-strict` exits 1 for any widget miss not on the allowlist, so a blank button or icon fails the check. The
committed result is `docs/zoo/audit/m13-final.json` (0 widget misses over the m2, m8, m9, m10, m11, m12 and m13 walks;
`m13-baseline.json` is the 13 it started from). Viewport misses are the world's blank sprites and go to
`docs/zoo/audit/m15-backlog.json`. Load rows (the object loader copying images) are only counted. Run
`openrct2 scan-objects` before any walk after a rebuild of the art.

M15 gate (D-2506): play every tour, then check the world as well as the widgets.

```sh
heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/gate"            # open mode, all tours incl. the m15 water frames, m21b and m21c
python3 -I tools/zoo-art/sprite_audit.py --widget-strict --world-strict \
  --out-of-scope docs/zoo/audit/m15-out-of-scope.json --g1-open data/zoo/g1-open \
  --world-out m15-final.json "$SCRATCH"/gate/audit/audit-*.json
# RCT2 reference run and side-by-side sheets, for review only (local, gitignored: D-2308)
ZOO_TOUR_RCT2="/path/to/RCT2 install" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"
python3 -I tools/zoo-art/compare_sheet.py "$SCRATCH/gate" "$SCRATCH/rct2" "$SCRATCH/compare"
```

The committed result is `docs/zoo/audit/m15-final.json` (0 missing, 0 blank) and the review
`docs/zoo/audit/m15-review.md`.


### Hanging rides and build refusals: the m19 tour (M19)

`ZOO_UI_SHOWCASE_TOUR=m19` runs on Duckweed Common and needs RCT2 data (it exits 0 with nothing saved in open mode). It
builds the monorail exhibit, then tries four placements through `GameActions::Execute` and saves the error window of
each to `refuse/m19-refuse-<name>.png`: low track in the pen, an entrance in it (the ride is closed first, since an open
ride refuses any change), a trough on a footing and an animal on a footing. Each is a violation (exit 2) if it is allowed
or refused with another message. Then for the suspended monorail and the chairlift it builds a grass twin (no animals),
saves the view with every train away (`<ride>/m19-<ride>-grass-empty.png`) and six frames with a car over the ramp, then
the real exhibit: 100 frames 10 ticks apart from when a car nears the pen to `<ride>/m19-<ride>-f<n>.png`, with every
car's and zebra's world and screen position in `<ride>/m19-<ride>-frames.csv`. The hanging drop (D-2906) is the lowest
pixel that changes between the empty frame and a car over flat track, against the car's screen origin (1 z = 1 px).

```sh
ZOO_USER_DATA_PATH="$SCRATCH/m19-user" ZOO_UI_SHOWCASE="$SCRATCH/m19" ZOO_UI_SHOWCASE_TOUR=m19 \
  heavy build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
```

After adding strings, copy `data/language/*.txt` to `build/install/share/openrct2/language/` first, or the windows show
"(undefined string)". Copy stills to `docs/zoo/screenshots/rct2-m19-*.png` (gitignored: they contain RCT2 art).

### Moving an animal: the animalmove tour (D-3480)

`ZOO_UI_SHOWCASE_TOUR=animalmove` needs RCT2 data (the animal sprites and fences are RCT2 art in this mode). It replaces the
park with two steel pens and a footpath, opens the animal window and saves `animalmove-window.png` (crop the rectangle it
logs, 220x348+0+30, for the window at native pixels). Then it presses the pick-up button and hovers the other pen
(`animalmove-carrying.png`: the animal hidden in its pen, the pen highlighted, the sprite at the cursor), drops on open
land (`animalmove-refused.png`: the real refusal, animal still in hand), drops in the other pen (`animalmove-dropped.png`),
picks up again and cancels with `ToolCancel` (`animalmove-cancelled.png`), and opens the window of an animal staged in an
encounter with the game paused (`animalmove-blocked.png`: button disabled, tooltip checked). Before that step it closes the window in the same tick as a
pick-up and checks the animal is put back, not stranded in hand. Every tick from the first
pick-up goes to `move-trace.csv` and `move-trace.json`. Violations (exit 2): no button, a pick-up or drop that does not
hold or place the animal, a move without its stress, an animal that is hidden in more than one run, moves while hidden or
more than 2 units a tick while shown, jumps anywhere but the drop (the cancel run must have none), or a disabled button
without its reason. The window crop, from a 1280x720 frame: `sips -c 348 220 --cropOffset 30 0 in.png --out out.png`.

```sh
export SCRATCH=...   # a scratch dir; its user/config.ini needs game_path set (see "Running with RCT2 data")
ZOO_USER_DATA_PATH="$SCRATCH/user" ZOO_UI_SHOWCASE="$SCRATCH/move" ZOO_UI_SHOWCASE_TOUR=animalmove \
  heavy build/openrct2 data/zoo/scenarios/duckweed-common.park; echo $?
```

Copy stills to `docs/zoo/screenshots/rct2-animalmove-*.png` (gitignored). The gtests are
`test/tests/zoo/AnimalMoveActionTests.cpp` and `ZooVet.ASickAnimalInThePlayersHandIsNotVisited`.

### Animal click pick (D-3580..D-3583)

The pick is tested headless (`ZooAnimalPick.*`, `test/tests/zoo/AnimalPickTests.cpp`). The capture needs RCT2 data
(`game_path`, see "Running with RCT2 data"):

```sh
export SCRATCH=...   # a scratch dir; its user/config.ini needs game_path set
ZOO_PICK_CAPTURE="$SCRATCH/cap" ZOO_USER_DATA_PATH="$SCRATCH/user" build/OpenRCT2Tests --gtest_filter='*WritesThePickCapture'
for r in 0 3; do   # the json holds the screenshot arguments; unset ZOO_NO_RCT2 and ZOO_G1_OPEN_PATH
  build/openrct2-cli screenshot "$SCRATCH/cap/pick-r$r.park" "$SCRATCH/cap/raw-r$r.png" $(python3 -c "import json;print(json.load(open('$SCRATCH/cap/pick-r$r.json'))['args'])")
  python3 -I tools/zoo-art/mark_pick_points.py "$SCRATCH/cap/raw-r$r.png" "$SCRATCH/cap/pick-r$r.json" docs/zoo/screenshots/rct2-animal-pick-r$r.png 6
done
```

(zsh does not split the command substitution: use `${=args}`.) The stills are gitignored.


### Animal sort capture (D-3623)

The sort box of an animal is tested headless (`ZooAnimalPaint.*`, `test/tests/zoo/ZooAnimalPaintTests.cpp`). The capture needs
RCT2 data (`game_path`, see "Running with RCT2 data") and shows the zebra and the flamingo in a steel pen, at the corner nearest
the viewer (a guest just outside the fence in front) and the corner farthest from it (the fence behind, and a guest behind that,
on land one step higher in the `-bank` parks), at all four rotations. Run it before and after a paint change and compare:

```sh
export SCRATCH=...   # a scratch dir; its user/config.ini needs game_path set
ZOO_SORT_CAPTURE="$SCRATCH/cap" ZOO_USER_DATA_PATH="$SCRATCH/user" build/OpenRCT2Tests --gtest_filter='*WritesTheSortCapture'
for j in "$SCRATCH"/cap/sort-*.json; do for v in front back; do   # unset ZOO_NO_RCT2 and ZOO_G1_OPEN_PATH
  build/openrct2-cli screenshot "${j%.json}.park" "${j%.json}-$v.png" $(python3 -I -c "import json,sys;print(json.load(open(sys.argv[1]))[sys.argv[2]])" "$j" $v)
done; done
magick compare -metric AE before.png after.png null:    # 0 = no pixel moved
```

(zsh does not split the command substitution: use `${=args}`.) The stills are gitignored.

### The build window's tabs on any park: the newride tour (D-3573)

`ZOO_UI_SHOWCASE_TOUR=newride` loads any park, logs for every loaded ride object whether it is invented, its tab and whether the
park allows it, every loaded wall's invented flag and the pending research list, then saves each shown build-window tab as
`newride-tab<n>.png` (0 Transport, 1 Family rides, 5 Animal houses, 6 Guest services) and quits. Use it to answer "I researched X and cannot find it".

```sh
unset ZOO_NO_RCT2 ZOO_G1_OPEN_PATH
ZOO_USER_DATA_PATH="$SCRATCH/nr-user" ZOO_UI_SHOWCASE="$SCRATCH/nr" ZOO_UI_SHOWCASE_TOUR=newride \
  build/openrct2 "$SCRATCH/save.park" --rct2-data-path "<RCT2 install>"
```

### Guest-service stalls: the m20 tour (M20)

`ZOO_UI_SHOWCASE_TOUR=m20` runs on Duckweed Common in open mode. It opens the build window on its Guest services tab
(`m20-new-ride-shops.png`, checked by the M17 tab invariant), then builds a path with the six zoo stalls beside it,
each facing it, and saves `gallery/m20-stalls-r<R>-z<Z>.png` at rotations 0-3 and zoom 0-2. Last it puts one guest on
the path and sends it to the toilets twice, at rotations 2 and 3 (the views with a door overlay), saving frames
4 ticks apart while it is at the door and 150 apart while it is inside to `toilets/m20-toilets-r<R>-f<n>.png`, with its
position, tile, state and screen point every tick in `toilets/m20-toilets-trace.csv`. A vanished guest, a step of more
than 4 units a tick, standing on the toilets' tile outside a visit, or crossing that tile's edge other than from the
door tile is a violation (exit 2). The sprite audit runs it with the other open tours (`run_audit_tours.sh … m20`).

```sh
ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open" ZOO_USER_DATA_PATH="$SCRATCH/m20-user" \
  ZOO_UI_SHOWCASE="$SCRATCH/m20" ZOO_UI_SHOWCASE_TOUR=m20 heavy build/openrct2 data/zoo/scenarios/duckweed-common.park
```

### Water exhibits: the m21b tour (M21b)

`ZOO_UI_SHOWCASE_TOUR=m21b` runs on the m10 base park (`zoo-sim scripted:m1-control --days 1`) in open mode. It
builds two glass-fronted water exhibits with pools two steps deep, three otters (one a pup) and five Humboldt penguins
(one first-year) with two shade rocks, and a capybara pen with a pond (D-3610), then for each sends the animal on the
first home tile across its pool and back (the capybara walks in from the bank, swims across and climbs out the far side). Every game tick it records the swimmer's position, z, ground and water height, flooded, swim, anim, state and
screen point (`m21b.json`), and saves a zoom-0 frame every second tick while it is in the pool
(`<who>-swim/<who>-swim-NN.png`, up to 48; the capybara, sent to its home tile first, every twelfth tick within a tile of its pond, up to 64, so
the frames show it walk in and climb out); paused mid-pool it saves `<who>-r<R>.png` at rotations 0-3. A swimmer
not drawn, z off the surface it is on (`max(ground, water)`), a swim pose not exactly where the tile is flooded (D-3591), a step over
twice the gait's per-tick bound, a z change, or a move in a standing pose is a violation (exit 2).
`tools/zoo-art/m21b_review.py <out dir>` re-checks the trace offline and writes the native-pixel review sheets
(`docs/zoo/screenshots/m21b-*.png`). The sprite audit runs it with the other open tours. `ZOO_M21B_POOL_STEPS` (1-4, default 2)
sets the pool depth in land steps; 1 gives the shallow RCT2-style pond a swimmer must also swim in.

```sh
build/openrct2-cli zoo-sim scripted:m1-control --days 1 --seed 1 --save-park "$SCRATCH/m10-base.park" --out /dev/null
ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open" ZOO_USER_DATA_PATH="$SCRATCH/m21b-user" \
  ZOO_UI_SHOWCASE="$SCRATCH/m21b" ZOO_UI_SHOWCASE_TOUR=m21b heavy build/openrct2 "$SCRATCH/m10-base.park"
python3 -I tools/zoo-art/m21b_review.py "$SCRATCH/m21b"
```

### The zoo carousel: the m22a tour (M22a)

The carousel (`zoo.ride.carousel`, kind `flatride`) is built by `make_all.sh carousel` and guarded by
`carousel_guards.py`. The ground it paints from g1 (mulch floor 22134-22137, rope fences 22138-22141, the plain
station's entrance and exit 22664-22679) comes from `base_gfx/ride_slots.py` through `make_base_gfx.py` (D-3217) and
is guarded by `test_ride_slots.py`. `ZooCarouselOpenModeTests` scripts four guests through a cycle
(`ZOO_CAROUSEL_TRACE=<csv>` writes its per-tick trace).

`ZOO_UI_SHOWCASE_TOUR=m22a` runs on Duckweed Common in open mode. It saves the build window's Family rides tab
(`m22a-new-ride-family.png`), builds the carousel with four guests, and once it turns with riders saves
`gallery/m22a-carousel-r<R>-z<Z>.png` (rotations 0-3, zoom 0-2) and 24 consecutive frames at zoom 0 in rotations 0
and 2, with a per-tick trace in `m22a.json`. A guest that vanishes, jumps, is hidden other than while aboard, or a
rider count that is not the hidden-guest count is a violation (exit 2). `tools/zoo-art/m22a_review.py <out dir>`
re-checks the trace, matches each zoom-0 capture against the structure frame the paint formula names, and writes the
review sheets (`docs/zoo/screenshots/m22a-*.png`). The sprite audit runs it with the other open tours.

```sh
heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/m22a-gate" m22a
python3 -I tools/zoo-art/m22a_review.py "$SCRATCH/m22a-gate/m22a"
```

## 9. Tests

```sh
cd build   # test data paths (testdata/parks/...) are relative to the working directory
ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_brief=1
# Zoo-only tests:
ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_filter='Zoo*'
# The zoo gate: the zoo suites, their parameterised instantiations and the upstream replays:
ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_filter='Zoo*:*/Zoo*:*Replay*'
```

`Zoo*` alone misses every parameterised suite, because gtest names an instantiation `<Prefix>/<Suite>` (`EverySpecies/ZooAnimalMotion`,
`Swimmers/ZooSwimSprite`, `ZooMoveTiles/ZooAnimalMoveRefusals`), and `*/Zoo*` is the pattern that matches them (D-3535). The gate
filter is `Zoo*:*/Zoo*:*Replay*`; `ZooUpstreamParity` is inside `Zoo*`, and `*Replay*` takes the upstream `ReplayTests`. A bare
`Zoo*:*Replay*` runs 3 `EverySpecies` suites fewer than the gate filter does. The gate for a merge is the full `./OpenRCT2Tests` run.

### Art guards and the import check (M14, D-2402)

```sh
python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'   # art guards on data/zoo/objects; no Blender needed
tools/zoo-art/make_all.sh capybara zebra                          # rebuild only the named assets (REBUILD=1 for .blend)
heavy ninja -C build install                                      # the import step: copy data/zoo/objects into the install
build/openrct2 scan-objects                                       # refresh the object index in $ZOO_USER_DATA_PATH
python3 -I tools/zoo-art/check_import.py --index "$ZOO_USER_DATA_PATH/objects.idx"
```

The guards: all-pairs distinctness at zoom 0 with juveniles (D-2407), zebra stripes (D-2410), capybara silhouette
(D-2412), ramp allowlists (D-2403), scenery readability in every view and no placeholder model (D-2414), template
gameplay values (D-2409), and the gate's swing images (`test_gate_art.py`, D-2418).

`check_import.py` fails unless every committed object file is installed byte for byte and, with `--index`, the
object index is newer than every installed `object.json`. Run it after any art rebuild and before any capture. A rebuild of the art only reaches the game after `heavy ninja -C build install` (the m21c tour first showed
no nets or birds from stale installed objects, D-3130).

`ZooScenarioBalanceLong` (M12, D-2210) plays every scenario for 735 days with each player on seeds 1-3 (45 runs)
and checks the balance: do-nothing loses, the competent player wins between day 300 and the deadline, medium wins
only Duckweed Common, and no zoo is empty in year 3. It is skipped unless `ZOO_LONG_TESTS=1`, and goes through
`heavy` as a background job:

```sh
ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*Long.*'
```

Run from `build/`. From the repo root, every test that loads a fixture park fails: the upstream
`RideRatings`, `S6Import*` and `PlayTests`, and the zoo's `ZooUpstreamParity`.

No upstream test needs RCT2 data, because all of them run headless with no graphics. The whole
suite takes about 30 s. Latest counts are in `docs/zoo/M1-SIGNOFF.md`; on the untouched upstream
baseline 277/277 passed (2026-11-16).

## Running with RCT2 data

The real RCT2 files are supplied locally and never enter the repo: copy nothing from them, commit nothing
derived from them. Point the game at an install (the Triple Thrill Pack works) through a scratch user
directory, not `~/Library`:

```sh
export ZOO_USER_DATA_PATH="$SCRATCH/user"      # first run writes config.ini here
build/openrct2-cli screenshot ...              # once, so config.ini exists
sed -i '' 's|^game_path = ""|game_path = "/path/to/RCT2 install"|' "$ZOO_USER_DATA_PATH/config.ini"
unset ZOO_NO_RCT2 ZOO_G1_OPEN_PATH             # both must be unset
```

`--rct2-data-path` does not exist on `openrct2-cli` ("Unknown option"); `game_path` in `config.ini` is the
mechanism. The first command fails with "Unable to load g1 graphics", as it always has: its job is to write
`config.ini`. `config.ini` lives under `$ZOO_USER_DATA_PATH`, outside the repo.

With legacy import off (the default since M8, D-1811) the recipe still works: an explicit `game_path` (or the
GUI's `--rct2-data-path`) loads RCT2's graphics and objects. What changes is everything that imports RCT2 *files*:
the install's saved games and landscapes are no longer copied into the user directory, its scenarios are not
listed, `.sv6`/`.sc6`/`.td6` files are refused at the user entry points, and `set-rct2` and `track` are refused.
Without a `game_path` the GUI no longer searches Steam or GOG or prompts for an install; it starts as
`ZOO_NO_RCT2=1` does. Headless commands with neither still fail as above. Verified 2026-11-17 with the Triple
Thrill Pack: `openrct2-cli screenshot data/zoo/scenarios/duckweed-common.park out.png 640 480` renders RCT2 terrain.

What depends on it: `g1.dat` base graphics (terrain, sand, water, path, peep sprites, UI icons), every
`$RCT2:OBJDATA` object (scenery, footpaths, entrance, rides) and the screenshots `docs/zoo/screenshots/rct2-*.png`.
What does not: simulation (`zoo-sim` JSON for `scripted:m1-capybara --days 30 --seed 1` is byte-identical with
and without the data, `meta.build` excepted) and the gtest suite (`Zoo*` passes 270/270 with the data present).

Screenshot recipe: the M5 loop in section 8 with `ZOO_NO_RCT2` unset, output `rct2-m5-$sp.png`; the overview
is `zoo-sim scripted:m1-capybara --days 84` then `screenshot ... 1280 800 400 480 112 0 0` into `rct2-overview.png`;
the M6 view is section 8's `m6-choice` day-14 run and 960x640 shot, output `rct2-m6-choice.png`.

## RCT2 asset dependencies

Each entry gives what assumes RCT1/RCT2 data, where that happens, and what goes wrong
without it.

### Startup and paths
- **RCT2 install path prompt.** `src/openrct2/Context.cpp` (`Initialise` → `GetOrPromptRCT2Path`)
  and `src/openrct2/config/Config.cpp` (`FindOrBrowseInstallDirectory`, `FindRCT2Path`).
  - GUI: a modal loop asks for the RCT2, GOG or Steam location, and the game quits if none
    is found. Bypassed by `ZOO_NO_RCT2`.
  - Headless: already skipped upstream.
- **Path defaults.** `src/openrct2/PlatformEnvironment.cpp` takes `DirBase::rct1` and
  `DirBase::rct2` from `config.ini`'s `game_path`. With no RCT2, they are empty or invalid.

### Graphics
- **`g1.dat`, the RCT2 base sprite sheet (~29k sprites).**
  `src/openrct2/drawing/Drawing.Sprite.cpp` (`GfxLoadG1`), called from
  `Context::LoadBaseGraphics`.
  - Context initialisation fails unless `gOpenRCT2NoGraphics` is set.
  - The GUI and the `simulate` and `screenshot` commands all need it.
  - `ZOO_NO_RCT2` swaps in a blank stub. Terrain, UI chrome, peeps and many objects then
    draw nothing.
- **`$G1[n]` image references in object JSON** (`src/openrct2/object/ImageTable.cpp`) index
  into g1. Examples: `rct2.terrain_surface.grass` and `rct2.peep_animations.guest`. There are
  261 such references in the open objects package. With the stub, they draw blank.
- **`$CSG[n]`**, the RCT1 `csg1.dat`/`csg1i.dat` sprites. Used by `src/openrct2/rct1/Csg.cpp`
  and `GfxLoadCsg`, and by 11 objects in `rct1/`. Optional, and blank without RCT1.
- **`$RCT2:OBJDATA/<NAME>.DAT[range]`**, the original RCT2 object files.
  `ImageTable::LoadObjectImages` and `ResourceTable.cpp`.
  - In the open objects package (v1.8.1), these references appear in:
    - 727 of 763 `rct2/*.json` objects
    - all 612 `rct2tt` objects
    - all 689 `rct2ww` objects
    - 11 `rct1` objects
    - 1 `official` object
  - The `.parkobj` files (422 of them) embed their own images and need nothing.
  - Without RCT2 data: a "Unable to open X.DAT" warning per object (thousands for a big
    park) and blank placeholders. `ZOO_NO_RCT2` skips the lookup and the warning.
  - Headless with no graphics: never read.
- **Fonts.** The sprite font comes from fonts.dat (`SPR_FONTS_BEGIN`), whose Latin glyphs carry the RCT2 font;
  `ZOO_NO_RCT2` replaces it with the open font in `data/zoo/g1-open` (D-2518).
  - The TrueType path (freetype plus system fonts) does not need RCT2.
  - `fonts.dat`, `g2.dat` and `palettes.dat` are built from OpenRCT2's own `resources/`.

### Audio
- **`$RCT2:DATA/CSS1.DAT` sound banks.** Used by 25 audio objects, through `ResourceTable.cpp`
  and `src/openrct2/audio/`. The OpenSoundEffects asset pack replaces them.
- **`$RCT2:DATA/CSS*.DAT` ride music.** `src/openrct2/object/MusicObject.cpp:226`, used by the
  `rct2.music.*` objects. OpenMusic covers most of them.
- **`$RCT2:DATA/*.ogg`.** A few single sounds referenced from object JSON.
- **RCT1 path for title music.** `src/openrct2/audio/Audio.cpp:257`.
- Headless never initialises audio. GUI audio without RCT2 is not verified.

### Content
- **Scenarios.** `src/openrct2/scenario/ScenarioRepository.cpp:132` scans the RCT1 and RCT2
  `Scenarios/` folders. Without them the scenario list is empty. RCT1's `mp.dat` is at line 458.
- **Track designs.** `src/openrct2/ride/TrackDesignRepository.cpp:64` scans the RCT1 and RCT2
  `Tracks/` folders. Empty without them.
- **Saved games and landscapes.** `Context::CopyOriginalUserFilesOver`
  (`src/openrct2/Context.cpp`, about line 1475) copies the `.sv6` and `.sc6` files from the
  RCT2 install. It does nothing without one.
- **Title sequences.** The open package works. Its parks use the `rct2.*` object IDs, which
  come from the open objects package, so it loads without RCT2.

### Loading a `.park` that references RCT2 objects
Loading only needs the object IDs to exist in the open objects repository, and all `rct2.*`,
`rct2tt.*` and `rct2ww.*` IDs do. With no graphics, image data is never read. With
`ZOO_NO_RCT2` and graphics on, image data comes back blank. `EverythingPark.park` loads and
simulates cleanly either way.

### Test data inherited from upstream
`test/tests/testdata/parks/volcania.sea` is an encrypted RCT Classic scenario. The `.sv6`
saves there may come from original scenarios. See B-002.

## 10. A self-contained universal macOS app (D-2016, D-2602)

```sh
brew install icu4c           # only for the tools that slim libicudata
tools/zoo-package-mac.sh     # -> dist/OpenRCT2.app and dist/OpenRCT2-zoo-macos-universal.zip (about 55 MB)
ARCHS=arm64 tools/zoo-package-mac.sh   # single-architecture app instead: dist/OpenRCT2-zoo-macos-arm64.zip
tools/zoo/smoke_mac_app.sh   # --version, a one-day zoo-sim and an 8 s title-screen launch per architecture
```

The script builds each architecture in its own directory (`build-app/` for the host, `build-app-x86_64/` for the
other) with upstream's `-DARCH=<arch>` and `MACOS_BUNDLE=ON`, merges the executables with `lipo` the way upstream's
`scripts/create-macos-universal` does, and keeps the dylibs fat: upstream's pinned bundle (`lib/macos`, v41) is
already universal. The host build supplies the bundle (`cmake --install` runs upstream's `fixup_bundle`), and the other
architecture is configured as a cross-compile (`-DCMAKE_SYSTEM_NAME=Darwin`) so no foreign `openrct2-cli` has to run.
The deployment target is 11.0 on both (`DEPLOYMENT_TARGET`): upstream's 10.14 for x86_64 is rejected by the current
SDK's libc++. The script then slims the ICU data, leaves out the optional ride/cover music and the RCT2-park title
sequence, ad-hoc signs, zips, and checks that every executable and dylib has every architecture, that none refers to
`/opt/homebrew`, `/usr/local` or `/Users` (links or rpaths), and that the zip is under 64 MB (`MAX_ZIP_MB`).

The app runs without RCT2 data (section 11). Copied to another Mac it is quarantined: run `xattr -cr OpenRCT2.app`
once (or right-click, Open). `tools/zoo/smoke_mac_app.sh` runs the x86_64 half under `arch -x86_64`, which needs
Rosetta (`softwareupdate --install-rosetta`); it reports the architecture as not tested when Rosetta is missing.

## 11. Open mode and RCT2-data mode

- **Open mode** needs nothing from RCT2. It is what the app and the GUI do by default (legacy import off, no
  `game_path`), and what `ZOO_NO_RCT2=1` forces for headless commands (section 5). Base graphics come from
  `data/zoo/g1-open` (section 8); objects, scenarios and the title sequence are in `data/zoo`.
- **RCT2-data mode** draws RCT2's own graphics and objects: set `game_path` in `config.ini` (or pass
  `--rct2-data-path` to the GUI) and unset `ZOO_NO_RCT2` and `ZOO_G1_OPEN_PATH`. Nothing from the install is copied
  into the repo or the app. The recipe and what it does and does not change are under "Running with RCT2 data".

## 12. Windows projects (D-2601)

MSBuild cannot run on macOS, so `tools/zoo/check_msbuild_sync.py` compares what CMake builds with what the `.vcxproj`
files list: every `.cpp`/`.h`/`.hpp` under `src/openrct2`, `src/openrct2-ui` and `src/openrct2-cli`, and the
`test_files` list of `test/tests/CMakeLists.txt`, plus the `ZOO_*` definitions the CMake tests set.

```sh
python3 tools/zoo/check_msbuild_sync.py                                   # exit 1 lists each missing file
python3 -m unittest discover -s tools/zoo -p 'test_check_msbuild_sync.py'  # its tests; one runs it on the tree
```

Adding a file under those folders (or to the test list) means adding it to the matching `.vcxproj`, or the check
fails. Upstream's own gaps are named in the script. Upstream keeps no `.filters` files.

### Encounters: the m23 tour (M23b)

```sh
ZOO_TOUR_RCT2="/path/to/RCT2 install" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2" m23
```

RCT2 mode only (D-3226). The tour steps the game one tick per tour tick and traces guests, keeper and the serving
animal against the encounter invariants (`zoo/harness/EncounterTrace.h`), checks the money effect and the Animal
encounters finances row, and compares paint order at the hatch with every person in the line by shared pixels in all
four rotations (D-3352, D-3353). It exits 2 on any violation and writes `m23/m23.json`. The kiosk art rebuilds with
`tools/zoo-art/make_all.sh encounter_kiosk`, which also exports its sign truth for `test_kiosk_guards.py`.

### The aquarium house: the m24 tour (M24b, M24c)

```sh
ZOO_TOUR_RCT2="/path/to/RCT2 install" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2" m24
```

RCT2 mode only (D-3226), on the m10 base park. The tour builds and stocks the aquarium, photographs the house in
rotations 0-3 at zooms 0-2 (`m24-house-r<r>-z<z>.png`), drives the Tanks page, then pauses the game and steps it one tick
per tour tick through the guest, neglect, keeper and finances legs, tracing every scripted peep against
`zoo/harness/AquariumTrace.h` (D-3452). It exits 2 on any violation and writes `m24/m24.json`.

The house is a `building` asset (D-3451): rebuild it with its icons, which its packaging drops, then reimport:

```sh
REBUILD=1 heavy tools/zoo-art/make_all.sh aquarium aquarium_icons
git checkout art/zoo/aquarium_icons.blend   # timestamp-only churn
heavy ninja -C build install && build/openrct2-cli scan-objects
python3 -I tools/zoo-art/check_import.py --index "$ZOO_USER_DATA_PATH/objects.idx"
```

`make_all.sh` exports the sign truth for `test_aquarium_guards.py`; the packager refuses slices that do not recompose
the whole render within 1 px. `ZooAquariumAnchorTests` checks the paint in the engine (D-3449).

### The habitat info tour
`ZOO_UI_SHOWCASE_TOUR=habitat` (D-3490, RCT2 mode) adds a meerkat and RCT2's own tree, bush and flowers to an m1 park's
pen, then saves the pen window's Overview and Habitat tabs and the species card for four species, and logs every row.

```sh
build/openrct2-cli zoo-sim scripted:m1-capybara --days 20 --seed 1 --save-park "$SCRATCH/m2.park" --out /dev/null
ZOO_UI_SHOWCASE="$SCRATCH/cap" ZOO_UI_SHOWCASE_TOUR=habitat build/openrct2 "$SCRATCH/m2.park"
#  -> habitat-pen-overview, habitat-pen-habitat, habitat-card-{capybara,otter,humboldt_penguin,kookaburra,scarlet_macaw} (.png)
```
Copy them to `docs/zoo/screenshots/` as `rct2-habitat-*.png` (gitignored, they carry RCT2 art).
