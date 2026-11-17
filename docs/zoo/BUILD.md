# Building and running the zoo fork (macOS, arm64)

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

## 5. Run headless, with no RCT2 data

Always set `ZOO_USER_DATA_PATH`. Subcommands ignore `--user-data-path`. Without the variable,
OpenRCT2 writes `config.ini`, an object index and crash dumps to
`~/Library/Application Support/OpenRCT2`.

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user"

# Create a 32x32 park with a 5-tile footpath, run 1000 ticks, and save it.
# This works with no RCT2 data and no environment switch.
build/openrct2-cli zoo newpark /tmp/minimal.park 1000
#  -> Created 32x32 park with 5 path tiles
#  -> Ran 1000 ticks (currentTicks=1000), entity checksum 25232284…
#  -> Saved /tmp/minimal.park

# Load any .park/.sv6 file and tick it. ZOO_NO_RCT2=1 is required here, because simulate
# does not set no-graphics and otherwise dies looking for g1.dat.
ZOO_NO_RCT2=1 build/openrct2-cli simulate /tmp/minimal.park 500
ZOO_NO_RCT2=1 build/openrct2-cli simulate test/tests/testdata/parks/EverythingPark.park 500

# Render a park to PNG with the blank stub g1. Only self-contained .parkobj images draw.
ZOO_NO_RCT2=1 build/openrct2-cli screenshot test/tests/testdata/parks/EverythingPark.park /tmp/shot.png 640 480
```

Exit code 0 means success. `simulate` prints the entity checksum after N ticks. The checksum
is the same whether or not object images are loaded (checked on EverythingPark.park and
bpb.sv6), so object images do not affect the simulation.

### Headless zoo harness: `zoo-sim` (PLAN 4, D-113)

`zoo-sim` builds a scripted park (or loads a `.park`), seeds the RNG, simulates N in-game days
headless and writes stats JSON (schema v1, PLAN 4.3). It needs no RCT2 data and no
`ZOO_NO_RCT2`, because it runs with no graphics. The gtests call the same `RunZooSim` in-process.

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user"

build/openrct2-cli zoo-sim --list-scenarios      # scripted parks and --set keys
build/openrct2-cli zoo-sim scripted:m1-capybara --days 30 --seed 1 --out "$SCRATCH/stats.json"
build/openrct2-cli zoo-sim scripted:m1-capybara --days 10 --save-park "$SCRATCH/m1.park"
build/openrct2-cli zoo-sim "$SCRATCH/m1.park" --days 5 --seed 4 --check
build/openrct2-cli zoo-sim scripted:m1-capybara --days 65 --set keepers=0,entranceFee=50
```

- **Park:** a `.park` file, or `scripted:<name>`. Today these are `m1-capybara` (a 32x32 loop
  park with one 5x5 pen, 3 capybaras, 1 zookeeper and free entry, D-802) and `m1-control` (the
  same park with no animals).
- **Options** go after the park. `--days N` (default 30) counts day boundaries, not fixed ticks.
  `--seed S` (default 1) fully determines the run, overriding a loaded park's saved RNG.
  `--sample-every D` sets the daily sample interval. `--out FILE` writes the JSON there, and
  stdout is the default. `--save-park FILE` saves the park after the run.
- **`--set key=value[,key=value...]`:**
  - `animals`, `keepers` and `entranceFee` apply to scripted parks only. `entranceFee` is raw
    money: 10 = £1.
  - `viewAttemptChance` is out of 65536.
  - The flag can't be repeated, because the CLI parser keeps only the last value of an option.
- **`--check`:** exit code 2 if a housed animal ever stands outside its enclosure.
  The other exit codes are 0 for ok and 1 for a load, build or argument error.
- **Determinism:** the same build, park and seed give byte-identical JSON (keys sorted, 2-space
  indent, means rounded to 2 dp). `meta.build` names the binary.
- **Stats:**
  - `final` has the calendar date, guests in park, mean happiness of guests in the park, cash
    (raw money64), and park rating.
  - Each animal has species, enclosure (null if unhoused), state, fullness and welfare.
  - Each enclosure has tiles, animals, food stock, views, mean view satisfaction and mean welfare.
  - Each staff member has a type. Zookeepers also have `feedsCompleted`.
  - `daily` has the same headline numbers plus `minAnimalFullness` (null with no animals) and
    cumulative `views`.
- **m1-capybara, 30 days, seed 1** (15856 ticks, under 0.4 s): 34 guests, mean happiness 163.5,
  park rating 702, 254 views, all three capybaras at welfare 131, food stock 6, and 1 feed.
  m1-control has 4 guests at mean happiness 124.25.
- **Golden:** `test/tests/testdata/zoo/golden/m1-capybara-30d-seed1.json`. `ZooSim.*`
  compares the run against it within PLAN 4.4's tolerances. To regenerate it, run the command
  above with `--out` pointing at the golden file, and put the JSON diff and the reason in the
  commit.
### Open base graphics (ZOO_NO_RCT2 renders a world)

With `ZOO_NO_RCT2=1` the stub g1 is blank except for the entries listed in `data/zoo/g1-open/manifest.json`.
They are open, procedurally generated placeholders (no RCT2 data, no Blender). The loader is
`src/openrct2/zoo/BaseGraphics.*`, called from `GfxLoadG1` (stub path) and `ImageTable::LoadObjectImages`.
It finds the set in `$ZOO_G1_OPEN_PATH`, else `<install>/share/openrct2/zoo/g1-open` (`ninja -C build install`
copies it). If the set is missing, the stub stays blank and a warning is logged.

| Covered | g1 / ObjData slots |
|---|---|
| `rct2.terrain_surface.grass`: all 23 entries (mown, stripes, grid, grown, long, underground) x 19 slope images | g1 1915..1971, 2663..3042, icon 5579 |
| `rct2.terrain_edge.rock` faces, offsets 0..9 (straight, wedges, both edges) | g1 1579..1588 |
| `rct2.footpath_surface.tarmac`: flat pieces, corner fills, slopes | `$RCT2:OBJDATA/TARMAC.DAT[0..50]` |
| `rct2.peep_animations.guest`: every animation image (walking has 6 frames x 4 facings, the rest stand) | g1 6409..11228 |
| `rct2.peep_animations.handyman` (stand-in keeper) | g1 11261..11440 |

Still blank: path railings and bridges (only drawn on elevated or sloped paths), terrain smoothing masks, edge
tunnels and underground edges, UI/toolbar/font sprites, mechanic/security/entertainer peeps, peep icons, scenery,
and every `$RCT2:OBJDATA` object other than TARMAC.DAT. Slope image 16 (`slope 27`) of each terrain entry is
empty on purpose: its surface projects to a line.

Regenerate (deterministic, stdlib Python, about 1.5 s):

```sh
python3 -I tools/zoo-art/make_base_gfx.py          # rewrites data/zoo/g1-open
```

Geometry is taken from the paint code (`Paint.Surface.cpp`, `Paint.Path.cpp`, `Paint.Staff.cpp`) and checked by
`test/tests/zoo/BaseGraphicsTests.cpp` against the engine projection. Peeps use the primary and secondary remap
ranges, so the engine recolours shirts and trousers.

Screenshot of a small zoo (demo park: entrance, path loop, fenced enclosure, capybaras, a handyman, guests):

```sh
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
build/openrct2-cli zoo demopark /tmp/demo.park 3000
build/openrct2-cli screenshot /tmp/demo.park docs/zoo/screenshots/basegfx-minimal-park.png 960 640 400 528 0 0
```

`docs/zoo/screenshots/basegfx-minimal-park.png` is that exact output: terrain, path loop, fence, guests and a
handyman. It has no animals, because `Animal` is not written to `.park` yet (PLAN step 12), so the capybaras
`demopark` spawns are lost on save. `basegfx-minimal-park-animals.png` shows them: the same park with three
capybaras spawned after load by a throwaway local patch to the screenshot command (not committed). It confirms the
capybara sprites sit correctly on the base graphics. Once step 12 lands, the command above shows them directly.

### Environment switches (`src/openrct2/zoo/ZooRuntime.h`)

| Variable | Effect |
|---|---|
| `ZOO_NO_RCT2=1` | The GUI skips the "locate RCT2" prompt. `GfxLoadG1` installs a blank stub g1 (`SPR_G1_END` empty sprites) instead of reading `g1.dat`. `$RCT2:OBJDATA/…` image references become blank placeholders, and no ObjData files are opened. |
| `ZOO_G1_OPEN_PATH=dir` | Where `ZOO_NO_RCT2` looks for the open base graphics (default `<install>/zoo/g1-open`). |
| `ZOO_USER_DATA_PATH=dir` | Sets the user, config and cache directory when `--user-data-path` is not given. |

## 6. Tests

```sh
ZOO_USER_DATA_PATH="$PWD/build/zoo-user" build/OpenRCT2Tests --gtest_brief=1
# Zoo-only tests:
build/OpenRCT2Tests --gtest_filter='Zoo*'
```

Results on 2026-11-16:
- 277/277 passed on the untouched upstream baseline.
- 280/280 passed with the zoo changes, plus 3 new `Zoo*` tests.
- 280/280 also passed with `ZOO_NO_RCT2=1`.

The whole suite takes under 10 s. No upstream test needs RCT2 data, because all of them run
headless with no graphics.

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
- **Fonts.** The sprite font comes from g1 (`FontSpriteInitialiseCharacters`).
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
