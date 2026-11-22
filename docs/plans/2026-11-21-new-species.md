# Plan: six new species

Spec: `docs/zoo/specs/2026-11-21-new-species.md`. Base: `zoo/foundation` @ 496a8cacc6. Four explore dispatches did the discovery. I ran nothing.

## What adding a species involves today (M21 pattern)
- **Object data.** `data/zoo/objects/zoo.animal.<id>/object.json` holds `properties` (appeal, price, gaits, standingHeight, decay, feedCostPerRation, footprint, habitat{barrierStrength, compatibilityGroups, exhibitKinds, groupSize, needsWater, water…}, lifecycle, care, animations, optional `encounter{kind,price,dailyPerAnimal}`) and inline `strings` (name, plural, description). The parser is `zoo/object/AnimalObject.cpp`. CMake installs the directory wholesale.
- **Art.** Each species has `art/zoo/<sp>.sprite.json`, `.object.json` and `.blend`, plus `tools/zoo-art/models/<sp>.py`.
  - It is registered in `art/zoo/assets.txt`, `zoo_common.py` `ASSET_IDS`, `make_dung.py` `PILE_SIZE`, `LICENSES.md`, and a guard tuple (`aviary_guards.BIRDS`, `water_guards.SWIMMERS`).
  - `make_all.sh <asset>` renders adult and juvenile: walk 8, idle 4 and eat 6 frames (plus swim or fly), × 4 views, at 128×128. It packages into `data/zoo/objects/<id>/` and sprite-truth JSON.
  - It does not call `heavy`. The README puts the whole batch at about 7 s unloaded. No per-species render log exists; the cost is modelling, not rendering.
- **Species lists.** These exist only in tests, in `test/tests/zoo/ZooTestData.h:27-52`: `kSpeciesObjectIds` (std::array of 9), walker, swimmer and flier lists. `ZooExhibitFixture.h:26-28` and `ScriptedParkBuilder.h:74` `kSpeciesObjects` cover 5 of the 9 land species.
- **Research.** No global animal research order and no research-day pin exist. Animals live in the per-starter `k*Uninvented` lists in `zoo/scenario/StarterScenarios.cpp`. `ZooResearchCategory` covers rides only.
- **Compatibility.** Two species share a pen if they have a tag in common **or either has no groups** (`welfare/Compatibility.cpp:19-29`). An incompatible placement only warns; welfare applies the penalty.
- **Diet.** There is no diet concept: one `foodStock` per enclosure and a per-species `feedCostPerRation`. A meat diet would need a second stock and a save-chunk change.
- **Barriers.** Tiers run 1–3. Escape is deterministic: an animal whose enclosure is weaker than its `barrierStrength` is unhoused.
  - Strength 3: `fence_steel`, `fence_gate`, `encounter_kiosk` and `glass`. Glass makes the exhibit a water exhibit.
  - Net is strength 2.
- **Encounters (M23).** Each species carries an optional `encounter` block; there is no central list. Today: zebra and flamingo have feed, capybara and tortoise have meet. They are pinned by hand in `ZooEncounterSpecTests.cpp:59-88`.
- **Paint.** `paint/Paint.Animal.cpp:36-52` gives every animal a fixed 16-high sort box and ignores `standingHeight`. No test checks head extent or overdraw by the tile in front.
- **Shared files.** Two species built in parallel worktrees conflict only in append-only lists: `assets.txt`, `ASSET_IDS`, the guard tuples, `make_dung`, `LICENSES.md`, `ZooTestData.h`, `ScriptedParkBuilder`, `ZooEncounterSpecTests`, `DECISIONS.md` and `StarterScenarios.cpp`.
  - Species names live in object JSON, so `en-GB.txt` and `StringIds.h` are touched only if new code strings appear.
  - Per-species outputs never collide, and there is no global image index.
  - Blender writes only inside the worktree.

## Decisions (append to DECISIONS.md under a new `##` section; the last id is D-3604)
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

## Steps
Every step is test-first and commits on its own branch, then gets a fresh-context `review` dispatch before merging (severity bar: P0/P1 plus anything a player can hit).

**S0 · implement, medium (worktree): art guard scaffold.** Runs alone, first.
- Add `tools/zoo-art/land_guards.py` holding a `WALKERS` tuple of every existing pen walker, with distinctness and readability checks against the whole roster (silhouette and `DISTINCT_MIN_COLOUR_DE`), in the style of the aviary and water guards.
- Add a no-crop guard: no opaque pixel on the canvas edge.
- Switch the `ZooTestData.h` arrays to `std::to_array` so adding a species is a one-line append.
- Failing test: `test_land_guards.LandGuardsCoverEveryPenSpecies`, which compares against the pen species in `assets.txt`.

**G1 · implement, high (worktree): paint and compatibility groundwork** (D-3622, D-3623).
- Failing tests:
  - `ZooAnimalPaint.SortBoxCoversSpriteTop`, with a synthetic `standingHeight` 64 species and every entry in `kSpeciesObjectIds`.
  - `ZooAnimalPaint.TallAnimalSortsBetweenFrontAndBackFence`, the clipped-head fixture: the paint order against the front-tile fence, the back fence and an adjacent guest.
  - `SpeciesCompatibility.ExclusiveRefusesWildcardPartner`.
- Files: `Paint.Animal.cpp`, `AnimalObject.{h,cpp}` (the `exclusive` field), `Compatibility.cpp`, the new tests, `CMakeLists`/`vcxproj`.

**A-sp · implement.design (Opus), one per species (worktree).**
- Model `models/<sp>.py`, `<sp>.sprite.json` and `.object.json` with placeholder properties. Render with `tools/zoo-art/make_all.sh <asset>`.
- Register in `assets.txt`, `ASSET_IDS`, `land_guards.WALKERS`, `make_dung.PILE_SIZE` and `LICENSES.md`.
- Failing test: the species added to `WALKERS` makes `test_land_guards` fail on the missing asset. Done when the art suite is clean.
- Giraffe and elephant must pass the no-crop guard at 128×128. If either doesn't fit, raise `renderSize` and note the sprite-truth anchor change.
- Return contact sheets at native pixels.

**I-pair · implement, high (on branch `zoo/species-<pair>`).** Starts after the orchestrator merges the pair's A branches and G1 into it.
- Real property values from D-3620–3629.
- Add the species to `kSpeciesObjectIds` and walkers, `ScriptedParkBuilder::kSpeciesObjects` (and fix its stale comment), and the `ZooEncounterSpecTests` rows.
- Failing test first: per species, `ZooSpeciesScenario.<Sp>`. It covers placement in a valid pen, refusal in the wrong exhibit kind (an aviary), welfare responding to unmet needs, a breeding birth, the no-teleport trace (`AnimalMotionInvariants.h`) and "Watching the <plural>" (`ZooExhibitViewingTests`).
- Then the RCT2-mode capture via the `animalmove` tour, with `move-trace.json` exiting 0, plus a captured frame per species for the orchestrator to post.
- I3 also extends the D-3623 sort-box fixture to the real elephant and giraffe sprites, so the clipped-head check is absolute against their footprint tiles.

**R · implement, medium: starters.** After M3.
- Append all six to every starter's uninvented list (D-3626).
- Failing test: `ZooStarterScenarios.CommittedParksMatchTheBuilder`.
- Run `ninja install` and `scan-objects` first (the D-3603 lesson), then `build/openrct2-cli zoo scenarios data/zoo/scenarios/` and `build/openrct2-cli zoo title data/zoo/sequence/zoo.parkseq`.
- Re-pin `kChecksumAfter500Ticks` only with a logged reason.

## Order, parallelism (≤4 concurrent), merge points
Pairs run from least to most risk, so stopping overnight still leaves shippable species.
1. S0 runs alone and merges to `zoo/foundation`.
2. **Wave 1:** G1, A-lemur, A-redpanda and A-giraffe (4 concurrent).
3. As slots free up, run A-kangaroo, A-lion and A-elephant, keeping the cap at 4. I1 starts once both art branches for its pair are in.
4. **M1 (lemur + red panda):** merge A-lemur and A-redpanda into `zoo/species-p1` and run I1. When the gates pass, fast-forward `zoo/foundation`. M1 doesn't need G1.
5. **M2 (giraffe + kangaroo):** needs G1 merged, since the giraffe needs the paint fix and the kangaroo needs `exclusive`. `zoo/species-p2` is cut from post-M1 `zoo/foundation`; then A-giraffe, A-kangaroo and I2.
6. **M3 (lion + elephant):** `zoo/species-p3` from post-M2; A-lion, A-elephant and I3.
7. **M4:** R.

Conflicts between parallel steps are limited to append-only list lines. The orchestrator resolves them at merge and reruns the art suite. The I-steps are serial because they share `ZooTestData.h`, `ScriptedParkBuilder` and the encounter tests. DECISIONS entries are written by the orchestrator at each merge point, never by parallel steps, so ids don't collide.

## Gates
- **Implement and fix rounds:** targeted checks only (that species' tests, the art suite, one capture).
- **At M1–M4, from `build/`:**
  1. Build: `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests`, in the background.
  2. Install so the regenerated art is visible: `heavy ninja -C build install`, then `scan-objects`.
  3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" ./OpenRCT2Tests --gtest_brief=1`. Run it directly the first time; it was about 30 s at baseline. If it runs past 2 minutes, use `heavy` next time.
  4. Long gate: `ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`, in the background (about 140 s). It must be 7/7 on seeds {1,2,3} with no seed edits. If it fails, stop and raise it; don't retune silently.
  5. Art suite: `python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'`.
  6. RCT2 audit per `docs/zoo/BUILD.md`: `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"` in the background, then `python3 -I tools/zoo-art/sprite_audit.py --widget-strict --world-strict …`.
  7. Determinism: ReplayTests, ZooUpstreamParity and ZooFormatPin must be unchanged at M1–M3; only R may move a pin, with a logged reason.
- **`heavy` nesting.** `tools/zoo-package-mac.sh` already calls `heavy`, so never wrap it. `run_audit_tours.sh` doesn't call `heavy` itself and gets wrapped. `make_all.sh <asset>` is fast and runs directly.

## Risks to watch
- Sort-box height changes the draw order for zebra and flamingo. Their RCT2 captures must be rechecked at M2.
- Exploration couldn't confirm whether `footprint` supports more than one tile, whether art packaging regenerates `object.json` from `art/zoo/<sp>.object.json`, or which existing species have empty compatibility groups. The steps that depend on each must check it first.
  - If packaging overwrites data, I-steps edit the art `.object.json` source and repackage.
- A balance failure at R means trimming the appended research, never editing seeds.
