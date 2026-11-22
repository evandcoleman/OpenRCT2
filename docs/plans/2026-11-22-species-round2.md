# Plan: species round 2 and the swim audit

Ask (Evan, 2026-11-22): "another round with more animals, and make sure animals that can swim all have proper swim animations." Base: `zoo/foundation` @ 2e957a6fec. This plan restates only what changed from `docs/plans/2026-11-21-new-species.md` (that plan covers the per-species mechanics). Drafted by a `plan` dispatch from explore findings; file:line refs come from those explores.

## How water works today
- Water access depends only on the species' object data. `AnimalObject::waterAccess()` (`AnimalObject.h:157-162`) works like this:
  - `gaits.swim > 0` makes the species a **swimmer**, allowed on any flooded tile.
  - Otherwise `habitat.wades` makes it a **wader**, allowed where depth < `kDeepWaterDepthZ`.
  - Anything else is **dry**.
- `WaterRefuses` (`AnimalRoute.cpp:37-49`) applies this rule to routing, standing and drinking (`Animal.cpp:115-133, 191, 702-710, 786-793`).
- `settleLocomotion` (`Animal.cpp:576-583`) gives a swimmer the `swim` animation on any flooded tile (D-3591). A wader keeps its walk frames.
- A species with no `swim` block silently gets its walk frames copied into the swim slot (`AnimalObject.cpp:573-579`, D-3104).

| Species | Real world | Sim now | Frames in water | Verdict |
|---|---|---|---|---|
| capybara | swims | swim 0.3 | own swim, 8×4, adult+juv (D-3610) | OK |
| otter | swims | swim 0.8, pool | own swim | OK |
| humboldt_penguin | swims | swim 1.1, pool | own swim | OK |
| elephant | bathes and swims daily | dry (D-3627) | none | **gap: make it a swimmer** |
| flamingo | wades, swims rarely | wade | walk frames in shallows | **gap: wade pose** |
| lion, zebra, red_kangaroo, giant_tortoise | swim only when forced | dry | n/a | stay dry |
| giraffe, ring_tailed_lemur, red_panda, meerkat, scarlet_macaw, kookaburra | avoid water | dry | n/a | OK |
| 4 tank species | tank only, no entity | n/a | n/a | out of scope |

Guard gaps:
1. `kSwimmerObjectIds` (`ZooTestData.h:43`) is maintained by hand. `ZooSwimSprite` (`ZooSpriteAnchorTests.cpp:277-338`) checks only the listed ids, so a species could gain `gaits.swim` without swim art and swim on walk frames while CI stays green.
2. `water_guards.SWIMMERS` is also maintained by hand.
3. No test sweeps every species for "never stands in water it refuses". The water tests cover only named species.

## Decisions (D-3650..D-3660, logged in DECISIONS.md)
- **D-3650, swimmer criterion.** A species swims in the game if it enters water by habit in zoos (bathing, foraging, cooling), not just when forced. Every walker carries a pinned water role (swim, wade or dry).
- **D-3651, the elephant swims.** Supersedes D-3627's "no swim". `gaits.swim` 0.4. Pose: body sunk; crown, back ridge and raised trunk tip clear the surface; ears flat; wide foam ring. D-3591 and D-3628 still hold. `ZooElephantWater` expectations change to the swimmer drinking rule, logged.
- **D-3652, flamingo wade pose.** Waders reuse the swim animation slot for an in-water pose: legs cut at the waterline, ripple ring at the shins. No enum or save change. `settleLocomotion` picks it for a wader on a flooded tile; speed stays at the walk gait. Precondition: A0's RCT2 capture must show the defect; if not, drop A3 and log.
- **D-3653, swim guards come from data.** The swimmer set and water roles are computed from committed objects and the hand-kept lists must match. A swimmer whose swim image equals its walk image fails CI. The D-3104 fallback stays for non-swimmers and fliers.
- **D-3654, the six species.** Swimmers: Bengal tiger, polar bear, hippopotamus, Nile crocodile. Dry: western lowland gorilla, southern white rhino. Skipped: river otter (otter exists), sea lion (overlaps penguin/polar bear pools), flamingo (exists). Rhino is dry (swims poorly; mud wallowing isn't modelled).
- **D-3655, values.** Raw money64 (lion 18000 = £1,800). Elephant stays top at 32000/82; shark is 30000/80.

| Species | id | Price | Appeal | Space | Barrier | Exhibit | Water | Compat | Excl | Group | Feed £ | Encounter |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Bengal tiger | zoo.animal.tiger | 20000 | 79 | 10 | 3 | ground, pond | swim 0.6, needsWater | tiger | Y | 1–3 | 4.00 | none |
| Polar bear | zoo.animal.polar_bear | 28000 | 80 | 12 | 3 | water pool (minDeep 4, land 40–70%) | swim 0.9 | arctic | Y | 1–3 | 4.50 | none |
| Hippopotamus | zoo.animal.hippo | 24000 | 78 | 12 | 3 | water pool (minDeep 4, land 25–50%) | swim 0.4 | african_river | Y | 2–6 | 4.80 | feed 40/3 |
| Nile crocodile | zoo.animal.nile_crocodile | 16000 | 72 | 6 | 3 | water pool (minDeep 3, land 30–60%) | swim 0.7 | crocodilian | Y | 1–4 | 3.00 | none |
| W. lowland gorilla | zoo.animal.gorilla | 22000 | 79 | 8 | 3 | ground | dry | gorilla | no | 3–8 | 3.40 | none |
| S. white rhino | zoo.animal.white_rhino | 21000 | 76 | 14 | 3 | ground | dry | african_savanna | no | 2–5 | 4.60 | meet 35/3 |

  - Surface/foliage: tiger grass 0.4, polar bear sand 0, hippo grass 0.2, crocodile sand 0.1, gorilla grass 0.6, rhino grass 0.15. Polar bear uses rock/snow only if the loader already has it (I2 checks).
  - Lifecycle copies the nearest existing species: tiger and polar bear from lion; hippo, rhino, gorilla from elephant; crocodile from tortoise.
- **D-3656, compatibility.** Tiger gets its own `tiger` tag (revised: an exclusive species still shares with any species listing its tag, D-3641, so sharing `big_cat` would let tiger and lion mix). Rhino mixes with zebra, giraffe, meerkat via `african_savanna`; strictest barrier wins. Gorilla has its own tag, not exclusive; solitary in practice.
- **D-3657, encounters.** Hippo feed £4.00, 3/animal/day ("Hippo breakfast"). Rhino meet £3.50, 3/day. None for tiger, polar bear, crocodile (safety) or gorilla (great-ape welfare). I3 pins kiosk behaviour while a hippo swims (`EncounterKiosk.cpp:87` reads `anim == swim`).
- **D-3658, diet and climate.** Carnivores get the generic ration at their `feedCostPerRation` (D-3621). No climate model, so the polar bear has no cold need.
- **D-3659, research and starters.** Pair steps leave starters alone. R appends the six, in merge order, to the end of the Duckweed, Harebell, Slatefall and Marshlight uninvented lists. Fernley's absent set (`kA1Absent`, `StarterScenarios.cpp:461-466`) gains all six (D-3637/D-3643). No early unlock.
- **D-3660, swim art standard (D-3610 applied to every swimmer).** Swim is 8 frames × 4 views for adult and juvenile, appended after the dung pile (D-2010: `appended: true`, `animationRamps`). Land frames stay byte-identical. `waterline` in `sprite.json`. Tallest opaque point ≤ 0.6 of standing height. Swim colours distinct (dE) from every other swimmer, foam ring breathes, hidden ≤ 40 ticks. If the elephant's trunk breaks 0.6, give a named per-species allowance with a reason; don't loosen the global rule.

## Steps
Every step is test-first, commits on its own branch, and gets a fresh-context `review` before merging (bar: P0/P1 plus anything a player can hit). Implement and fix rounds run targeted checks only (`./OpenRCT2Tests --gtest_filter='ZooSwim*:ZooWater*:ZooSpeciesScenario.<Sp>*'` plus the art suite).

**A0 · implement, high (worktree `zoo/swim-guards`): guards derived from data** (D-3650, D-3653). Runs first.
- Failing tests, in order:
  - `ZooSwimRoster.FallbackDetectorFlagsASwimmerWithoutSwimFrames` (synthetic species JSON with `gaits.swim` and no swim block is reported).
  - `ZooSwimRoster.SwimmerListMatchesObjectData`: `kSwimmerObjectIds` == every committed `zoo.animal.*` with `canSwim()`.
  - `ZooSwimRoster.EverySpeciesHasAPinnedWaterRole`: new `kSpeciesWaterRole` table in `ZooTestData.h` covers every walker and equals `waterAccess()`. Elephant stays dry until A2.
  - `ZooSwimSprite.SwimFramesAreNotTheWalkFallback`: every swimmer, frame, view, age: swim image ≠ walk image, 8 frames per age.
  - `ZooWaterSoak.NoSpeciesStandsInWaterItRefuses`, parameterised over the data-derived walker set. Scripted: pen of the species' exhibit kind with a deep pond and shallow margin, forced drink need, route target on the far bank, then free wander. Each tick: `!WaterRefuses(access, depth)`; `anim == swim` exactly when the species may use its in-water pose and depth > 0; `AnimalMotionInvariants.h` checks; hidden ≤ 40 ticks. Fewest ticks that make each species cross or circle the pond; sweep ≲ 2 s via a shared pen fixture.
  - Python `test_water_guards.SwimmersMatchObjectData`: `SWIMMERS` == assets whose `art/zoo/<asset>.object.json` has `gaits.swim > 0`, each with adult+juvenile swim at 8 frames plus `waterline`.
- Capture (RCT2 mode, native pixels, `animalmove` tour): capybara, otter, penguin swimming; flamingo in shallows. Settles A3's precondition.
- Files: `ZooTestData.h`, `ZooSpriteAnchorTests.cpp`, `WaterWalkTrace.h` (if needed), `tools/zoo-art/water_guards.py`, `test_water_guards.py`, `test/tests/CMakeLists.txt`, `tests.vcxproj`; new `ZooSwimRosterTests.cpp`, `ZooWaterSoakTests.cpp`. No `src/` behaviour change (a read-only accessor on `AnimalObject.h` is allowed). Lands green on current data.

**A1 · implement.design, Opus (worktree `zoo/swim-elephant`): elephant swim art** (D-3651, D-3660).
- `models/elephant.py` `pose_swim`; `elephant.sprite.json` swim, adult+juvenile, 8 frames, `waterline`, appended. Add elephant to `water_guards.SWIMMERS`; `REBUILD=1 tools/zoo-art/make_all.sh elephant`.
- Failing test: guard fails on missing frames and distinctness vs capybara, otter, penguin.
- Land PNGs byte-identical; no-crop at current `renderSize` (raise only with a sprite-truth anchor note). Return a native-pixel contact sheet.

**A2 · implement, high (same branch, after A1): the elephant swims in the sim.**
- Failing tests: elephant → swim in `kSpeciesWaterRole`, append to `kSwimmerObjectIds`, add `ZooWaterWalk.AnElephantInAPondPenEntersTheWaterAndSwims`.
- Data: `gaits.swim` 0.4 in `art/zoo/elephant.object.json`, repackage (precedent 4029763896).
- Update `ZooElephantWater` (`ZooSpeciesPairScenarioTests.cpp:408-413`) to the swimmer drinking rule; log why.
- Capture enter/swim/leave in RCT2 mode, `move-trace.json` exits 0.

**A3 · implement.design then implement (worktree `zoo/wade-flamingo`): flamingo wade pose** (D-3652). Only if A0's capture confirms the defect.
- Art: flamingo `pose_swim` as wading (shins cut at waterline, ripple), 8 frames per age; `WADERS` tuple with a shin waterline rule.
- Sim: failing test `ZooWaterWalk.AFlamingoInShallowsShowsItsWadePose`; soak widens to swim-or-wade. Only `settleLocomotion` changes; `gaitSpeed` unchanged for waders.
- Determinism: flamingos start in Duckweed and Harebell. A pin moved by flamingo animation state is logged; any other cause, stop and raise.

**Art-<sp> · implement.design, Opus, one per species (worktree).** As last round's A-sp step, plus:
- Swimmers (tiger, polar bear, hippo, crocodile) get swim frames per D-3660 and go in `SWIMMERS`; tiger also in `WALKERS` (capybara precedent). Gorilla and rhino in `WALKERS` only.
- Register in `assets.txt`, `ASSET_IDS`, `make_dung.PILE_SIZE`, `LICENSES.md`.
- Failing test: adding the species to its guard tuple fails on the missing asset. Done when the art suite is clean.
- Notes: gorilla knuckle-walks; rhino and hippo are the bulkiest after the elephant (no-crop at 128 first); crocodile belly-crawls, swim shows eyes, nostrils, scute ridge, tail tip, small ring; polar bear's white coat must pass distinctness vs the penguin.
- Return native-pixel contact sheets.

**I-pair · implement, high (branch `zoo/species-r2-p<n>`).** As last round's I-pair step.
- Set D-3655–D-3658 values in each `.object.json`, repackage.
- Append to `ZooTestData.h` (`kSpeciesObjectIds`, walker list, `kSpeciesWaterRole`, `kSwimmerObjectIds`), `ScriptedParkBuilder.h` (`kSpeciesObjects`, `kEverySpeciesObject`), `Scenarios.cpp` kM5 pens (pond for tiger, glass pool for pool species), encounters (`ZooEncounterSpecTests`, `kEncounterSpecies` at `StarterScenarios.cpp:85` for hippo and rhino), UI showcases (`ZooUiShowcaseM10.cpp`, `ZooUiShowcaseMove.cpp`).
- Failing tests first: `ZooSpeciesScenario.<Sp>` (placement, refusal in wrong exhibit kind, welfare, a birth, no teleport, "Watching the <plural>"); swimmers add `ZooWaterWalk.A<Sp>…Swims` (pen) or follow `ZooOtterSwim` (pool); A0 roster and soak go red when the object exists, then green.
- Pair extras: I1 rhino shares with zebra/giraffe (strictest barrier), gorilla shares with nobody. I2 tiger and lion never share. I3 hippo kiosk correct at a water exhibit while the hippo swims; crocodile birth in a pool pen.
- Capture via `animalmove`, `move-trace.json` exits 0, each swimmer mid-swim.

**R · implement, medium: starters** (D-3659). After M3.
- Failing tests: extend `ZooStarterScenarios.NewSpeciesWaitInEveryStartersResearchQueue` (`ZooStarterScenarioTests.cpp:310`) with the six, absent from Fernley; then `CommittedParksMatchTheBuilder`.
- Edit `StarterScenarios.cpp` lists and `kA1Absent`. `ninja install` + `scan-objects` first; then `build/openrct2-cli zoo scenarios data/zoo/scenarios/` and `build/openrct2-cli zoo title data/zoo/sequence/zoo.parkseq`.
- Re-pin `kChecksumAfter500Ticks` only with a logged reason. If Long fails, trim the appended research; never edit seeds.

## Order, parallelism (≤4 concurrent worktrees), merge points
1. Wave 1: A0, A1, Art-gorilla, Art-rhino.
2. MA0: merge A0 into `zoo/foundation`; open branches merge foundation.
3. MA1: `zoo/swim-elephant` (A1 + A2) into foundation; full gate + elephant capture.
4. As slots free: Art-tiger, Art-polar_bear, Art-hippo, Art-croc, A3-art.
5. M1: gorilla + rhino, then I1.
6. M2: tiger + polar bear, then I2.
7. MA2: A3-sim on its own, so any pin move has one cause.
8. M3: hippo + crocodile, then I3.
9. M4: R.

Art steps conflict only on append-only lines (`assets.txt`, `ASSET_IDS`, guard tuples, `make_dung`, `LICENSES.md`). A2, A3-sim and I-steps run one at a time (shared `ZooTestData.h`, water tests, `Animal.cpp`). Pairs run in risk order so stopping early still leaves shippable species. The orchestrator writes DECISIONS entries at each merge point.

## Gates (at MA0, MA1, MA2, M1–M4, from `build/`)
1. Build: `heavy ninja -C build -j8 openrct2-cli openrct2 OpenRCT2Tests` (background).
2. Install: `heavy ninja -C build install`; `build/openrct2 scan-objects`; `python3 -I tools/zoo-art/check_import.py --index "$ZOO_USER_DATA_PATH/objects.idx"`.
3. Full suite: `ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_brief=1` (background).
4. Long: `ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH="$PWD/zoo-user" heavy ./OpenRCT2Tests --gtest_filter='*Long.*'`, 7/7, seeds {1,2,3}, no seed edits. Failure: stop and raise.
5. Art: `python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'`.
6. RCT2 audit: `heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/gate"` (background), then `python3 -I tools/zoo-art/sprite_audit.py --widget-strict --world-strict --out-of-scope docs/zoo/audit/m15-out-of-scope.json --g1-open data/zoo/g1-open --world-out m15-final.json "$SCRATCH"/gate/audit/audit-*.json`. Reference: `ZOO_TOUR_RCT2="<install>" heavy tools/zoo-art/run_audit_tours.sh "$SCRATCH/rct2"`.
7. Determinism: ReplayTests, ZooUpstreamParity, ZooFormatPin unchanged except at R and MA1/MA2 with a logged reason.
8. Motion: at MA1, MA2, M2, M3, capture every swimmer in water, RCT2 mode, native pixels; orchestrator posts to Evan.
- Never wrap `zoo-package-mac.sh` in heavy; run `make_all.sh` directly.

## Risks and unverified points
- Elephant pins: elephants now enter ponds; pins involving elephants may move. Log the reason or stop.
- D-3591 depth rule turns a 1-step puddle into a swim; a sunk elephant may look odd in ankle-deep water. Keep the rule; if the capture looks wrong, propose a per-species swim depth as a follow-up.
- Soak cost grows with the roster (21 walkers); share the fixture and watch runtime.
- Unverified: `kCoordsZStep` scope in `Habitat.h` (deep-water threshold); whether animation state feeds checksums (A3); rock/snow surface (polar bear); whether a kiosk in a glass pool keeps it a water exhibit (I3); whether otter and penguin sprite.json carry `waterline` (A0's Python guard will show it).
