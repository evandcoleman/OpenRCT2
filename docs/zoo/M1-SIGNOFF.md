# M1 sign-off (vertical slice)

Checked 2026-11-17 on branch `zoo/foundation`, Dionysus (macOS), Release build. This file records
how M1 measured against the acceptance criteria in PLAN.md (M1 and §4.4) and step 14. The commands are in
BUILD.md §7 (zoo-sim) and §8 (screenshots).

## Acceptance checklist

| # | Criterion (PLAN) | Result | Evidence |
|---|---|---|---|
| 1 | All `Zoo*` gtests green (determinism, invariants, golden) | PASS | see Test counts |
| 2 | 30 days: `avgHappiness` ≥ control + 8 | PASS | 139.95 vs 124.25 (+15.70); 38 vs 4 guests |
| 3 | 30 days: minimum fullness > 0 every day | PASS | lowest daily minimum 131 |
| 4 | No keeper: fullness reaches 0 by the deadline | PASS | `ZooSim.NoKeeperStarves` |
| 5 | Enclosure viewed; animals always inside their pen (per-tick trace) | PASS | 154 views in 30 days, 0 unhoused ticks; `--check` clean over 90 days |
| 6 | Determinism: same seed gives byte-identical JSON, another seed differs | PASS | `ZooSim.Deterministic` |
| 7 | Golden envelope | PASS | `m1-capybara-30d-seed1.json`, regenerated once on purpose for D-805 |
| 8 | Screenshot: animals inside the fence, feet on terrain, keeper at the fence, guests watching, native pixels | PASS | `screenshots/m1-capybara.png` |
| 9 | All 4 rotations at zoom 0 | PASS | `screenshots/m1-capybara-rotations.png` |
| 10 | Consecutive days show the animals moving | PASS (stills) | `screenshots/m1-capybara-day10-11.png` |
| 11 | Zoo chunk round-trips; upstream parks still load | PASS | `ZooParkFile.*` |
| 12 | A park with no zoo state rates and simulates like upstream | PASS | `ZooUpstreamParity.ParkWithoutZooStateMatchesUpstream` |

## The food loop over 90 days (seed 1)

The 30-day acceptance run never gets hungry. Fullness starts at 255 and the hunger threshold is 96,
so a 90-day run was used to confirm the whole loop. It closes without tuning:

| Day | Event | Pen food stock |
|---|---|---|
| 2 | Keeper feed 1 (6 rations) | 6 |
| 38–39 | All 3 capybaras eat (lowest fullness 97 → 156) | 3 |
| 53–54 | All 3 eat | 0 |
| 55 | Keeper feed 2 | 6 |
| 68–69 | All 3 eat | 3 |
| 84–85 | All 3 eat; keeper feed 3 | 6 |

- Totals: 3 feeds completed, 12 meals eaten (18 rations delivered, 6 left), and no starvation.
  Fullness never fell below 96 on any day.
- Day 90: welfare and fullness 135 for all three animals; 31 guests; mean happiness 135.03;
  rating 646; 476 views.
- `zoo-sim --check` found 0 invariant violations.
- Guarded from now on by `ZooSim.HungryAnimalsEatWhatTheKeeperDelivers`, a 45-day run that fails
  with `keepers=0`.

## Screenshots

All made with `ZOO_NO_RCT2=1` and `ZOO_G1_OPEN_PATH=data/zoo/g1-open`, which means no RCT2 data.

- `m1-capybara.png`: day 84 at 960x640, rotation 0. The fenced 5x5 pen holds three capybaras.
  The zookeeper stands on the path at the north fence on the way to the day-85 restock. About 30
  guests line the fence. Checked at 3x nearest-neighbour: the far rails occlude the guests and the
  keeper correctly, there is no z-fighting with the fence, and feet sit on the grass or the path.
- `m1-capybara-rotations.png`: the same save in rotations 0–3. Every view shows the animals inside
  the fence and the keeper on the path.
- `m1-capybara-day10-11.png`: day 10 beside day 11. The animals and the keeper have moved, and
  everyone is still inside the fence.

## Fixed during sign-off

- The m1-capybara pen took the builder's default fence, `rct2.scenery_wall.wpf`. That fence
  needs RCT2 images, so the pen was drawn with no fence. The scenario now uses
  `zoo.wall.fence_wood`. The simulation is unchanged: the 30-day stats match the golden byte for byte.

## Known gaps (not M1 blockers)

- The placeholder zookeeper sprite is 16x35 and stands about twice as tall as the open guest
  placeholders. It is cosmetic and belongs to the art pass (M10).
- Movement is shown by stills a day apart and by the per-tick housing trace. No per-frame
  position-jump invariant exists for animals yet. A windowed capture needs RCT2 UI sprites, which
  the open set doesn't cover.
- No park entrance graphic is drawn under `ZOO_NO_RCT2`; the open base set doesn't include it
  (BUILD.md §8).

## Test counts

Run from `build/` with `ZOO_USER_DATA_PATH` set:

- Full `OpenRCT2Tests`: 406 of 406 passed in 59 suites, 30 s. The upstream baseline was 277.
- `Zoo*` only: 129 of 129 passed in 24 suites, including the 16 `ZooSim*` tests.
- 30 days, seed 1: byte-identical to the golden `m1-capybara-30d-seed1.json` after the fence fix.
