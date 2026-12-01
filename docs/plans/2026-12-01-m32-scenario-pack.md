# Plan: M32 scenario pack (the remaining 10)

Spec: `docs/zoo/specs/2026-11-30-m31-scenario-pack.md` (it wins on conflict). Base: `zoo/foundation` @ d19f7abdf1. Integration branch: `zoo/m32-pack`. S1 (the harness early stop, D-3820) lands first and isn't planned here.

## Capability audit (code evidence at d19f7abdf1)
| Capability | Status | Evidence, and what fails or is missing |
|---|---|---|
| `working` level at 96/128 with `startingGuests` | Supported | Pens 6/10/14 and floors 5/8/11 (`fictional/placement.py:31-38`), stalls `:42-44`, guests fixed at 60/120/200 by size (`layout.py:24`), up to 8 re-draws (`layout.py:48,56-70`). These one-off generations exited 0: coast/forest/island at 96 working, delta at 128 working. Gaps: highland at `working` was never generated; the 128 sweep has one seed (`tests/test_fictional_layout.py:284`). A recipe can't set guests. |
| Aquarium tanks (Kelp Point) | Generator missing; engine and player partial | The layout already accepts `houses[]{object: zoo.ride.aquarium, displays:[{kind: reef, …}]}` (`LayoutParse.cpp:425,687`; example in `testdata/zoo/layouts/m26-exhibits.json:19`). The generator drops aquarium species silently: `lives_in_pen` excludes them (`species.py:65-67`), `house_options` only takes `displayOnly` species (`placement.py:171`), and `check_recipe` only checks pen species (`placement.py:152-156`). A probe recipe with clownfish exits 0 with no tank. The player stocks existing tanks (`GenericPlayer.cpp:332-369`) but only for `speciesCount` or `requiredKind: tank` (`:416-429`). It never builds an aquarium. |
| `avgWelfareBy` | Partial, untested | The objective needs housed ≥ target **and** welfare sum ≥ welfare × *all* animals (`ZooObjectives.cpp:168-170`). The player picks cheapest-first (`GenericPlayer.cpp:195-201`), builds pens 1.5× (`:220-222`) and restocks to capacity (`:432-436`; `ScenarioPlayers.cpp:113-122`). No player test covers it, and no recipe uses it. |
| `speciesCount` high at 128 | Partial | The player adds the cheapest researched species not yet housed (`GenericPlayer.cpp:191-204`) and skips display-only and unresearched species (`:173,176`). It never sets research funding or builds a house. `recipe.py:248-269` caps the target at 32 but doesn't check that the target is attainable. |
| Houses being researched (D-3822) | Generator supported; player missing | Research order: `layout.py:156-190`, pinned. Houses are prebuilt only at `working` (`placement.py:170`). The player never builds a researched house, so researched house species count only for a human player. House research steps also delay pen species, which slows `speciesCount`. |
| 128-map CPU in the long tests | Unmeasured | `FindPenSite` costs one full map pass (about 16k tiles, `GenericPlayer.cpp:447-482`), and `NextMove` runs `PlanPen` up to 3× per call in both `ready` and `act` (`:421,426,437`). That is 2-8 scans on an affordable but stuck day. Estimate: about 0.1 s per sim day at 128 (0.15 s at 160², D-3712). |
| Cash floor | Bug | Vet hires skip `CanAfford` (`GenericPlayer.cpp:410-411`), so Thornfield's heavy debt can push cash below zero, against D-3800. |

## Decisions (orchestrator, Evan can veto; numbered from D-3823, renumber at merge if S1 took one)
- **D-3823 Sizes and objectives.** Map sizes and objective kinds per scenario:
  - Pinecrest Woods: 96, `animalsBy`.
  - Lantern Bay: 96, `animalsBy`.
  - Heathermoor Plains: 64, `speciesCount`.
  - Riverbend Gardens: 96, `animalsBy`.
  - Sandpiper Isle: 64, `animalsBy`.
  - Redcliff Canyon: 96, `birthsBy`.
  - Kelp Point: 96, `speciesCount` with `requiredKind: tank`. That runs on the player's existing tank path, so the player needs no change for it.
  - Mistral Fells: 96, `avgWelfareBy`.
  - Thornfield Estate: 96, `avgWelfareBy`.
  - Grand Delta: 128, `speciesCount`.
  - Seeds 3104-3113. Sim seeds stay 4 and 7 (D-3807).
- **D-3824 Aquarium generation.** An aquarium species in a `working` recipe gets a prebuilt `zoo.ride.aquarium` with reef displays; it counts against the houses cap. A recipe species that no exhibit at its level can hold, and that isn't on the research list, is refused at `$.species`. This replaces the silent drop.
- **D-3825 Attainable `speciesCount`.** `recipe.py` refuses a target above the number of distinct species the generic player can house: pen, water and aviary species from species plus research, plus prebuilt display species. The cap protects only winnability. A human can still build houses.
- **D-3826 The player builds no houses or aquariums in M32.** Expert full wins are left to Evan's playtest (D-3800). Building houses is a follow-up proposal, not M32 scope.
- **D-3827 Welfare mode.** Under `avgWelfareBy` the player stops buying animals once housed ≥ target + 10%, and hires keepers at a denser ratio. Other kinds are unchanged.
- **D-3828 One site scan per day.** The player caches `FindPenSite` misses per day and cash level. Moves stay byte-identical.
- **D-3829 Vet hire needs cash for the hire.** No reserve applies, so a vet still comes for an ill animal whenever cash covers the hire.
- **D-3830 Gate 4 runs as 2 gtest shards** (`GTEST_TOTAL_SHARDS=2`), using both `heavy` slots.

## Long-test budget
- **Cases:** 13 recipes × 2 seeds = 26 objective cases. Then 7 scenarios that start with animals × 2 seeds = 14 thirty-day cases (Ironworks, Pinecrest, Lantern, Riverbend, Kelp, Mistral, Thornfield). Plus the 2 starter generic wins.
  - The brief said 16 scenarios. I count 13 generated (3 from M31, 10 now), and the budget below covers 16 too.
- **Per case:** ≤120 s CPU. The stop line stays at 180 s.
- **Estimates by tier:**
  - Beginner: early stop, 96 working at about 50-80 ms a day, ≤40 s.
  - Challenging: ≤60 s.
  - Grand Delta: a year-3 deadline (735 days) at about 0.1 s a day is about 75-100 s. If S1's hook takes a predicate, expert cases also stop at ≥600‰.
  - Thirty-day cases: ≤3 s each.
- **Total:** pack ≤20 min CPU, estimated about 17 min, and about 10 min wall on 2 shards. Each case prints its timing. The numbers go into DECISIONS.

## Steps
Conventions as in M31: C++ runs from `build/` with `ZOO_USER_DATA_PATH="$PWD/zoo-user"` and `*Name*` filters. Builds run as `heavy ninja -C build -j8 openrct2-cli OpenRCT2Tests` in the background. Python: `python3 -m unittest discover -s tools/zoo-layout/tests`. RCT2 mode only.

Recipe batches touch only `data/zoo/recipes/<id>.json`, `data/zoo/fictional/<id>*` and `data/zoo/scenarios/<id>.park`, built through `tools/zoo-layout/build_pack.sh`. They never edit `tools/` or `src/`: a generator or player bug means stop and raise. They return their DECISIONS text to the orchestrator; only S6 writes DECISIONS.md.

**S2 · implement (high): generator capabilities (Python lane, parallel with S3 and R1)**
- Files: `fictional/species.py`, `placement.py`, `recipe.py`, `layout.py`; tests `test_fictional_recipe.py` and `test_fictional_layout.py`; new fixtures `tests/fixtures/recipes/{coast-aquarium-96,highland-working-96,delta-empty-128}.json` with their committed layouts.
- Failing tests first:
  - `AquariumSpeciesGetAPrebuiltAquarium`
  - `SpeciesNoExhibitHoldsIsRefused`
  - `SpeciesCountAboveAttainableIsRefused`
  - `HighlandWorkingPlacesPenFloor`
  - 128 sweep seeds 2→4 for delta empty and rundown
- Stop line: the 3 M31 layouts and the 8 S5 fixtures stay byte-identical.
- Verify:
  - the Python suite, including the hash-seed determinism tests
  - `*ZooScenarioPack*:*ZooLayoutPin*`
- Review: 1 round.

**S3 · implement.hard (high): generic player for welfare, 128 maps and cash (engine lane, parallel with S2)**
- Files: `src/openrct2/zoo/scenario/GenericPlayer.{h,cpp}`, `test/tests/zoo/ZooGenericPlayerTests.cpp`.
- Failing tests first, in `ZooGenericPlayer`:
  - `StopsBuyingOnceWelfareHeadcountIsMet`
  - `HiresDenserKeepersForAvgWelfareBy`
  - `ScansForPenSiteAtMostOncePerDay`: an injected scan counter, no timing.
  - `VetHireNeverTakesCashBelowZero`
- Stop line: M31 pack and starter win days stay unchanged (Cobble 313/275, Ironworks 592/602, Duckweed 391, Harebell 411). Any change not explained by D-3829 means stop.
- Verify:
  - `*ZooGenericPlayer*:*ZooSimPlayer*`
  - `ZOO_LONG_TESTS=1 … '*ZooScenarioPackLong*:*ZooGenericPlayerLong*'`
- Review: 2 rounds (the player is shared by every scenario).

**R1 · implement (high): recipe-only batches, after S1 only (two dispatches in parallel)**
- R1a: Pinecrest Woods, Lantern Bay and Riverbend Gardens (beginner).
- R1b: Sandpiper Isle and Redcliff Canyon (challenging).
- Failing tests: the existing TEST_P cases enumerate the new recipes and fail until each recipe is baked, tuned and passes:
  - `ZooScenarioPack.ShippedParkMatchesTheBuilder`, `ListedWithItsTier`, `LoadsWithItsFinancesAndObjective`, `HousesAreInvented…`
  - `ZooScenarioPackLong.*`
- Tune only with `zoo-sim … --set player=generic` on seeds 4 and 7. Engine edits are never allowed.
- Verify: `*ZooScenarioPack*`, then long tests filtered to the batch's ids.
- Review: 1 round, on the recipes plus the win days.

**R2 · implement (high): Heathermoor Plains and Kelp Point (after S2)**
- Same tests as R1. Kelp also adds `ZooScenarioPack.KelpPointPrebuildsAStockedAquarium`.

**R3 · implement (high): Mistral Fells and Thornfield Estate (after S2 and S3); R4 · implement (high): Grand Delta (after S2 and S3, parallel with R3)**
- Same tests as R1.
- R4 also reports CPU per case. Over 120 s means stop and raise: no recipe shrinking to dodge cost without the orchestrator's OK.

**S6 · implement (medium): docs, gates and captures (after all batches are merged into `zoo/m32-pack`)**
- Docs:
  - DECISIONS: D-3823 and up, with per-recipe tuning, the results table and timings.
  - `BUILD.md`: the aquarium rule and the `speciesCount` cap in the recipe-schema section.
  - Fix the stale "no early stop" comment at `ZooScenarioPackTests.cpp:461-462`, if S1 left it.
- Captures, in RCT2 mode: each new scenario's opening view, plus the full Other-tab list with all 4 headings and 6/6/6 tiers plus Real Zoos. Return the paths; the orchestrator copies them to `~/.leo/agents/zoo-screenshots/m32/`. They are never committed.
- Review: 1 round.

## Order and parallelism
1. **Wave A:** S2 ∥ S3 ∥ R1a ∥ R1b. The lanes share no files.
2. **Wave B:** R2 as soon as S2 merges. R3 ∥ R4 once both S2 and S3 merge. Every batch rebases onto `zoo/m32-pack` before its long run.
3. **Wave C:** S6, then the final gates.
- **Review bar:** P0/P1, plus anything a realistic recipe, seed or player can hit. At most 2 rounds.

## Gates (at each lane merge, plus the final gate)
Gates 1-8 from M31 are unchanged, with these differences:
- Gate 2 also runs the full 128 sweep: `ZOO_FULL_SWEEP=1 python3 -m unittest discover -s tools/zoo-layout/tests`.
- Gate 4 runs in 2 shards (D-3830).
- Gate 6's allowed drift is only the new parks; the M31 parks and fixtures stay byte-identical.
- Gate 7's bundle self-check expects 16 parks: 5 starters, Bronx, and 10 new.
- `tools/zoo-package-mac.sh` is never wrapped in `heavy`.

## Risks
- **Welfare is hard to reach without engine changes.** If D-3827 can't win Mistral on both seeds, the recipe gives up target or welfare first. If it still can't win, stop and raise; no balance changes.
- **The objective's welfare mean counts unhoused animals as 0** (`ZooObjectives.cpp:168-170`). That's engine behaviour and stays as it is. **Evan: is that intended?** It doesn't block M32.
- **Working parks at 96 earn only from their prebuilt stalls and guests.** The player builds no stalls. If a beginner working park can't earn its way, raise cash or lower the target in the recipe.
- **Research speed caps `speciesCount`** on Heathermoor and Grand Delta: the player never funds research, and house research steps come first (D-3822). The tuning lever is the order of the research list. Thornfield and Riverbend get no prebuilt houses (they're `rundown`).
- **128 CPU.** If S3's scan cache isn't enough and R4 runs over 180 s, stop and raise. A profiler pass is the next step there.
- **The island's tight land** may fall under the plot floor (D-3816) at 64. If so, Sandpiper moves to 96 (logged, no veto needed).
- **Needs Evan:** only the welfare-denominator question, and any veto of D-3823..D-3830.

## Orchestrator amendments (2026-12-01)
- **Checkouts:** parallel lanes never share a checkout or `build/`.
  - S1, then S3 (engine lane) run in the main checkout `/Users/evan/.leo/agents/OpenRCT2` with its `build/`.
  - S2 (Python lane) runs in `/Users/evan/.leo/agents/OpenRCT2-wt-s3`.
  - R1a and R1b run one after the other in a single dispatch in `/Users/evan/.leo/agents/OpenRCT2-wt-m32`, which has its own `build/`, configured after S1 merges. Recipe batches never edit `src/`, so a separate build of the merged engine is stable for them.
- **Welfare mean counts unhoused animals as 0** (`ZooObjectives.cpp:168-170`). This is kept as is, because changing it would be a balance change. Recipes tune around it. Evan doesn't need to rule on it.
- **S1** is the harness early stop on `zoo/m32-early-stop` (dispatch d-3869b0f72d61). It is reviewed, then merged into `zoo/m32-pack` before R1 and S3 start their long runs.
