# Zoo fork: overnight run report

Branch `zoo/foundation` is 146 commits ahead of `develop`. Milestones M1–M7 are done. M8–M10 are not started.
Sources: `git log develop..zoo/foundation`, [PLAN](PLAN.md), [DECISIONS](DECISIONS.md), [BLOCKERS](BLOCKERS.md),
[BUILD](BUILD.md), [ARCHITECTURE](ARCHITECTURE.md), [M1-SIGNOFF](M1-SIGNOFF.md), `docs/plans/2026-11-17-zoo-m{6,7}.md`.

## 1. Summary

- OpenRCT2 now runs as a zoo game with **no RCT2 data**: open base graphics, open objects, system TrueType fonts (D-003, D-701, D-903).
- You fence a pen, place animals (5 species), hire zookeepers, and guests walk to pens and watch. Rides still exist but are untouched (M8).
- Animals have six welfare needs, dung, illness and escapes. Species are researched, and zoo awards and zoo objectives exist.
- Three starter `.park` scenarios ship in `data/zoo/scenarios`; a scripted player wins each at its deadline.
- Zoo code is a module (`src/openrct2/zoo/`). Core reaches it through registries and seams (M3), and the park format is v66.

## 2. What got done, per milestone

| Milestone | Delivered | Key commits |
|---|---|---|
| Pre-M1 | Headless runs without RCT2 data (`ZOO_NO_RCT2`), `zoo newpark`, architecture map, plan, BUILD.md | `c66b5e4469`, `adf830c1bd`, `b934011c88`, `dae1ff61cd` |
| Open base graphics | Generated terrain, rock edge, tarmac path, guest and handyman sprites for `ZOO_NO_RCT2`; manifest loader; 1 px anchor tests | `a8db49ec98`, `da72b5582e`, `bc5fa30629` |
| M1 vertical slice | Park-sim module seam, enclosure detector and registry, Blender art pipeline (capybara, keeper, wood fence), `Animal` entity, place/remove actions, food need, zookeeper, guests viewing pens, D-401 (pens count as attractions), park-file chunk, `zoo-sim` harness and golden. Sign-off in [M1-SIGNOFF](M1-SIGNOFF.md) | `7345ad4fcd`…`6e9eba0f2d`, `a8f03234ba` |
| M2 UI | Zoo toolbar button, animal placement tool, enclosure, animal and keeper windows, picking, zookeepers in staff list; open UI icon set (about 150 sprites); `ZOO_UI_SHOWCASE` tour | `b7062b118b`, `6e4225dd8a`, `49dbc3119f`, `1db6df9025` |
| M3 core seams | Entity-type and staff-type registries, module action and object-type registries, `ScAnimal`, CLI commands moved to `zoo/command_line`, no-RCT2 runtime moved to `opendata/`. Zoo names left in core code are listed in D-1307 | `1a368dc0fa`…`1d842f643d`, `64f90db678` |
| M4 needs and welfare | Water, space, enrichment, health, welfare score, feed cost, guest thoughts, escapes and fright, trough and log objects, M4 in the windows | `111925ec80`, `e32205c705`, `b78c682a86` |
| M5 species and habitat | Flamingo, tortoise, meerkat, zebra; habitat need, compatibility, barrier strength, gates, dung, keeper cleaning, sloped pens, foliage/rock/steel fence art | `571459e45f`, `06cda8c765`…`0361340584`, `951dcc8b9b` |
| M6 guest choice | Attraction-choice seam, enclosure goals, view history and favourite species, signed module rating points, donation boxes, multi-pen harness with invariants I1–I6, keeper-escape fix | `56da2a12c2`…`66ddb55a3a`, `397598705d`, `dad749accd` |
| Art scale and readability | Per-asset and per-axis `modelScale`. Species and keeper sized against a measured 18 px guest, small animals raised, fences lowered, scenery shrunk (D-1601–D-1605) | `e03f3fb869`, `4cd015a62f`, `99ce37cdba`, `1e08494a5c` |
| RCT2-data support | Run with real RCT2 data through `game_path` in `config.ini`; scale measured against real sprites; `rct2-*.png` untracked (D-1701) | `91087824ed`, `80496d312c` |
| M7 research, scenarios, awards | Module research, award and objective seams (park v66); species research and placement gating; objectives `animalsBy`, `speciesCount`, `avgWelfareBy`; 5 zoo awards; scripted player; 3 starter scenarios | `4a59e1380b`, `c0392a7c22`, `89e541468d`, `11602f0116`, `d8e5c62970`, `e1cec0e9c7` |

## 3. What works

**Tests** (from `build/`, see BUILD §9)
- Full `OpenRCT2Tests`: **707/707**; `Zoo*`: **400**. Upstream baseline was 277, and M1 sign-off was 406 total / 129 `Zoo*`.
- 270/270 `Zoo*` also passed with RCT2 data present (BUILD §RCT2 data); the sim output is the same with and without it.

**M1 acceptance** (golden `test/tests/testdata/zoo/golden/m1-capybara-30d-seed1.json`; evidence in M1-SIGNOFF)
- 30 days, seed 1: happiness 139.95 vs 124.25 control (+15.70), 38 vs 4 guests. This was the M1 baseline.
- 90-day food loop closes with no tuning: 3 feeds, 12 meals, no starvation, fullness never below 96, 0 invariant violations.
- Zero ticks with an animal outside its pen over 30 days. Same seed gives byte-identical JSON.
- A ride-less park draws guests: 43–53 at day 30 (seeds 1–4) with three capybaras, vs 2–9 without animals (D-605, B-301).

**Golden, current** (D-1513, seed 1, 30 days)
- 30 guests, mean happiness 146.6, rating 754, 176 views, mean view satisfaction 13.07.
- Cash 97629, feed cost 120, welfare 192 on all three animals, food stock 6.
- The golden was re-baselined deliberately several times (M4, habitat, dung and gates, M6, the zoo/foundation merge). Each re-baseline has a reviewed old→new diff in DECISIONS (D-1009, D-1405, D-1410, D-1511, D-1513).

**M6** (D-1510, `ZooSimChoice.*`)
- Invariants I1–I6 hold on seeds 1–3 in the multi-pen park.
- Goal-seeking guests reach a view edge, and guests give up on unreachable pens (D-1512).

**M7 scenarios** (D-1711, D-1712; each completed by its scripted player on seeds 1–3 at its deadline, and not won by waiting)

| Scenario (placeholder name) | Difficulty | Objective |
|---|---|---|
| Willow Meadow | beginner | 10 animals by year 1 |
| Bramble Hill | challenging | 4 species by year 2; zebra must be researched |
| Old Quarry | expert | 12 animals at mean welfare ≥ 192 by year 2; bare pens, dung, weak fence, tired animals |

- Awards follow care (D-1709): best zoo, worst care, best care, variety, most loved. A neglected zoo hears about it at its first month boundary.
- Reload keeps results: a test pins each shipped `.park` to its builder and checks determinism across a reload.

**Art** (verified by absolute anchor tests, `ZooSpriteAnchorTests`, per D-116)
- Heights at zoom 0 against an 18 px guest: keeper 17 (D-1601), zebra 15, flamingo 12, capybara 10, tortoise 9, meerkat 8 (D-1602). Wood fence posts 14.4 px, steel 18 px.

**Screenshots** (tracked, open graphics only; all under `docs/zoo/screenshots/`)
- M1: [m1-capybara](screenshots/m1-capybara.png), [rotations](screenshots/m1-capybara-rotations.png), [day 10 vs 11](screenshots/m1-capybara-day10-11.png)
- M2: [main view](screenshots/m2-main-view.png), [animal place](screenshots/m2-animal-place.png), [area not enclosed](screenshots/m2-area-not-enclosed.png), [enclosure window](screenshots/m2-enclosure-window.png), [animal window](screenshots/m2-animal-window.png), [staff](screenshots/m2-staff-zookeepers.png), [keeper window](screenshots/m2-zookeeper-window.png)
- M4–M5: [welfare](screenshots/m4-welfare.png), [capybara](screenshots/m5-capybara.png), [flamingo](screenshots/m5-flamingo.png), [tortoise](screenshots/m5-giant-tortoise.png), [meerkat](screenshots/m5-meerkat.png), [zebra](screenshots/m5-zebra.png)
- M6: [choice](screenshots/m6-choice.png), [rotations](screenshots/m6-choice-rotations.png)
- M7: [Willow Meadow](screenshots/m7-willow-meadow.png), [Bramble Hill](screenshots/m7-bramble-hill.png), [Old Quarry](screenshots/m7-old-quarry.png)
- Art and base graphics: [art sheet](screenshots/art-contact-sheet.png), [M5 art sheet](screenshots/m5-art-contact-sheet.png), [UI icons](screenshots/ui-icons-contact-sheet.png), [base park](screenshots/basegfx-minimal-park.png), [base park with animals](screenshots/basegfx-minimal-park-animals.png)

## 4. Broken, stubbed or deferred

**Open blockers** ([BLOCKERS](BLOCKERS.md))

| Id | Item |
|---|---|
| B-001 | The GUI has no complete base graphics without RCT2. Terrain, path, peeps, UI icons and the zoo slice are covered; the rest of g1 is blank. Full UI parity is about 1,500 sprites (B-901). |
| B-002 | Upstream test data may contain original RCT content (`volcania.sea`, `.sv6` saves). Left in place (D-402). |
| B-003 | Upstream `simulate` needs `ZOO_NO_RCT2=1` to run without data. |
| B-901 | Open-UI gaps remain: the g1 font (D-903 works around it) and the off-map void, which leaves stale pixels in screenshots. The zookeeper sprite no longer overflows the staff tab, but this was not re-checked. |

**Gameplay and art**
- **Open graphics gaps without RCT2 data:** sand draws blank/white and pond water has no surface sprite. The flamingo and meerkat pens use sand. With RCT2 data both draw. Fix is entries in `tools/zoo-art/make_base_gfx.py`. No park entrance graphic either (M1-SIGNOFF).
- **Meerkat is 8 px tall** (0.46 of a guest). Contrast was built into the model (D-1603), but the markings mostly merge at this size.
- **No recapture:** an escaped animal is re-housed only if a recompute finds it inside a closed fence. Keepers do not catch it (D-1006, D-1012).
- **Unlimited water:** a trough in a pen gives water with no stock or refill (D-1003).
- **No vet or treatment loop:** animals have health but no treatment (M5 deferral).
- **The pen gate does not animate:** keepers pass through while the sprite stays shut (D-1409).
- **Staff window says "Walking"** while a keeper feeds or cleans.
- **Not built:** large-animal composite sprites, since every species is 1×1 (D-1411), and the favourite/goal lines in the windows (D-1509).
- **Scenarios are too easy:** Willow Meadow and Old Quarry complete within days under early completion. Old Quarry's welfare target sits at 192 while mean welfare swings 166–205, so other seeds may fail at the deadline (D-1712, D-1715).
- **Other deferred (D-1713):** an "Animals" research-priority checkbox, zoo objectives and animal research in the scenario editor, per-award icons.

**Build and platform**
- **Windows MSBuild and Xcode project files** do not list the new files; the build is CMake only, which globs (D-006). Windows is untested.
- Multiplayer and replays: not tested as a feature until M8. `kStreamVersion` is bumped to 3 (D-1412, D-1508), and the park format is v66 with minimum 66, so M6 and upstream builds refuse M7 saves (D-1703).

**Accepted review risks** (details in D-1412, D-1013, D-1715)
- Core registries are process-global, so "no modules" parity holds only if nothing registered first.
- `ScAnimal` setters bypass `AnimalRemoveAction`.
- The scenario editor's `RemoveSelectedObjectsFromResearch` has no animal case (fixed with M8).

## 5. Key decisions

| Id | Decision |
|---|---|
| D-101 | Enclosures are first-class (`EnclosureRegistry`), not fake rides. |
| D-105 | The animal is a new `EntityType`, with its own entity list. |
| D-106/D-108 | Guests view pens through `PeepState::watching` and a generic `Attraction` seam. |
| D-109 | `ISimModule` seam (tick, reset, chunk); the zoo is a module, not core edits. |
| D-401 | Occupied pens count as attractions for rating and guest generation (resolved B-301). |
| D-001/D-002 | Prebuilt SHA-pinned dylibs. Build-time downloads of OpenRCT2's own open packs are allowed. |
| D-003 | `ZOO_NO_RCT2` is an environment switch, and the sim is identical with or without the data. |
| D-801 | Zoo chunk 0x40 and animals in the entities chunk; a newer schema fails the load cleanly. |
| D-1001/D-1403 | Welfare is a weighted mean of six needs, capped by the worst; weights 20/20/12/12/16 + habitat 12 + social 8. |
| D-1300–D-1307 | M3 registries replace core knowledge of zoo types. |
| D-1501/D-1506 | One draw scale; the registry picks the highest. The zoo adds signed rating points, clamped to ±300. |
| D-1601/D-1602 | Sprites are sized against a real 18 px guest; small animals are raised for readability. |
| D-1701 | RCT2-derived screenshots are untracked (see §6). |
| D-1702/D-1706 | Research, award and objective seams are providers on a Context-owned registry. One generic `ObjectiveType::module = 12`. |
| D-1703 | Park version 66, minimum 66. |
| D-1705 | Uninvented species cannot be placed, except in the scenario editor. |
| D-1711 | Scripted `ScenarioPlayer` drives scenarios through `ScriptedParkBuilder`. |

## 6. Look at first

1. **B-002 upstream encrypted test data.** `volcania.sea` is an encrypted RCT Classic scenario used by `S6ImportExportTests`. Decide whether to delete these fixtures and tests or replace them with zoo-made parks. Until then, "no RCT assets in git" is not true.
2. **D-1701 RCT2-derived screenshots in history.** `rct2-m5-*`, `rct2-m6-choice` and `rct2-overview` were committed in `91087824ed..2a8fa6d2fc` and untracked in `80496d312c`. They remain in history. This matters only if the fork is ever published, and history rewrite was ruled out.
3. **D-401 / D-801 balance.** The `m1-capybara` entrance fee has to stay at or below the pens' value (about £5); £10 gives about 0 guests (B-301 note). Pricing, guest numbers and welfare weights were tuned only on the harness scenarios. Scenarios are too easy and need a balance pass.
4. **M3 registry design and D-1412 risks.** The registries are process-global, and plugins can bypass the actions. Confirm the design before M8 and M9 build on it.
5. **Starter scenario names** (Willow Meadow, Bramble Hill, Old Quarry) and their descriptions are placeholders at the top of `StarterScenarios.cpp`.
6. **RCT2 data as a dev dependency.** It is only needed for the `rct2-*` scale checks and screenshots. Decide whether to keep that recipe (BUILD §RCT2 data) or drop it.
7. **M8 rides-off plan.** `ridesEnabled=false` hides ride UI, research, objectives and awards; `ZOO_LEGACY_IMPORT=OFF` (PLAN §6, §3). It also folds in the editor research fix and ride-award exclusion (D-1710). Say whether you want it as planned, and whether the Windows project files and the open-UI gaps (B-901) are in scope.

## 7. How to run

Full detail is in [BUILD.md](BUILD.md). Run from the repo root unless noted.

```sh
# 1. Build (BUILD §1–4: brew install cmake ninja; configure with -DWITH_TESTS=ON -DMACOS_BUNDLE=OFF)
ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests && ninja -C build install

# 2. Tests (from build/, with ZOO_USER_DATA_PATH set)
cd build && ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_brief=1      # add --gtest_filter='Zoo*' for the zoo only

# 3. Simulate
export ZOO_USER_DATA_PATH="$PWD/build/zoo-user" ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
build/openrct2-cli zoo-sim scripted:m1-capybara --days 30 --seed 1 --out stats.json
build/openrct2-cli zoo-sim data/zoo/scenarios/old-quarry.park --scenario --set player=1 --days 760 --out s.json

# 4. Screenshot (park file, output, w h, view x y z, zoom, rotation)
build/openrct2-cli zoo-sim scripted:m1-capybara --days 84 --seed 1 --save-park m1.park --out /dev/null
build/openrct2-cli screenshot m1.park out.png 960 640 432 528 112 0 0

# 5. With RCT2 data: set game_path in config.ini, then unset ZOO_NO_RCT2 and ZOO_G1_OPEN_PATH (BUILD §RCT2 data)
sed -i '' 's|^game_path = ""|game_path = "/path/to/RCT2 install"|' "$ZOO_USER_DATA_PATH/config.ini"
```
