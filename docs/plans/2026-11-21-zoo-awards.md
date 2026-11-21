# Plan: zoo awards update

Spec: `docs/zoo/specs/2026-11-21-zoo-awards.md`. Branch `zoo/foundation`, base 9da69ba197. Decision ids start at D-3540.

## What the investigation found
- **Award seam.** `src/openrct2/sim/AwardProvider.{h,cpp}` holds `IAwardProvider`, `AwardRegistry` and `candidateForMonth(months) = entries[months % n]`. Its only caller is `AwardUpdateModuleCandidate` in `src/openrct2/management/Award.cpp:681-700`, which runs after upstream's draw and draws no RNG. The zoo awards live in `src/openrct2/zoo/awards/ZooAwards.{h,cpp}`: ids 17..21, pure `IsZooAwardEarned(id, ZooAwardFacts)`, and `CollectZooAwardFacts`. Ids 22..31 are free.
- **Icons.** M10 never added per-award icons. All five descriptors still use `kIcon = SPR_AWARD` (`ZooAwards.cpp:31`, deferral D-1713). New art is needed for 9 icons (5 existing awards plus 4 new). RCT2 mode uses the real g1, so the icons have to ship as images of a zoo-owned object. The aquarium tank icons already work this way (D-3419, `ZooAquariumTanks.cpp:94`).
- **Conservation status.** Species data has none: there is no conservation, IUCN or endangered field anywhere.
- **Births.** `ZooState::lifecycleTotals.births` is cumulative only, with no per-species or 12-month history. `Animal::birthDate` is the month the animal was created, set for placed animals and newborns alike (`Animal.cpp:221`). `ageDays` starts at 0 for a newborn.
- **Aquarium.** `AquariumState.aquariums[]` → `tanks[]` gives `{kind, water, food, stock}`, plus `DistinctSpecies` and `totals.escapes`.
- **Encounters.** `EncounterState` gives kiosks and `EncounterTotals.sold`, the sessions that ended with the guest served. `AnimalEncounterRecord.stress` is capped at `kMaxStress` (32), and `EncounterRules.h:52` sets a welfare floor below which an animal is not shown to guests. There is no saved per-session satisfaction.
- **Exhibit kind.** `ExhibitKind {pen, water, aviary, tank}` is derived and never saved (`enclosure/ExhibitKind.h`). Viewers come through the attraction seam (`guest/EnclosureAttractionProvider`, the "watching" label from D-2704).
- **Ride awards.** `Sim::IsRideAward` (`sim/RideGate.cpp:37`) hides 8 awards, `bestGentleRides` among them. Upstream's `AwardIsDeservedBestGentleRides` needs at least 10 open gentle-category rides (`Award.cpp:606`).
- **Tests.** `test/tests/zoo/ZooAwardTests.cpp` has pure `ZooAwardRules.*` tests plus `ZooAwards` fixtures (grant in the award's month, exclusion, registration). `AwardSeamTests.cpp` covers the seam. `ZooScenarioBalanceTests.cpp` has 7 `ZooScenarioBalanceLong` tests, which drive the scripted competent player on the starter scenarios.

## Decisions (orchestrator to confirm; log in DECISIONS.md under a new "Zoo awards update (D-354x)" section)
- **D-3540, rotation.** Rotate only over earned awards. Each month, the registry asks every provider for its earned set, in registration order. An award counts as earned when it is deserved, not active and not excluded. The registry offers `earned[monthsElapsed % earned.size()]`. There is no RNG and no saved state, and an empty registry stays exactly upstream. If an award stays earned while k awards are earned, it is offered within k ≤ 9 months; in practice that is 1–3. Alternatives:
  - Keep the plain round-robin: worst case 9 months.
  - "Least recently offered": needs saved state, which breaks the save-format constraint.
  - Accepted risk: if the earned set changes size every month, one award can be skipped for a stretch.
- **D-3541, rotation seam.** Add `IAwardProvider::earned(gs, park, active) -> AwardTypes`. The default loops over `deserved`; the zoo overrides it so `CollectZooAwardFacts` runs once a month, not 9 times. The registry gains `candidateForMonth(months, gs, park, active)`, and `Award.cpp` keeps the slot check before it.
- **D-3542, gentle-ride award.** Recommend un-hiding upstream `bestGentleRides` with its check unchanged (at least 10 open gentle rides), so it uses upstream's icon and draw. Only `IsRideAward`'s list changes. Coaster, water, custom-designed, dazzling-colours, disappointing and both value awards stay hidden.
  - Flag for the orchestrator: 10 carousels is a high bar in a 32×32 starter. If Evan wants one carousel to be enough, the alternative is a module "best gentle ride" award (id 26) with a zoo threshold, keeping upstream's hidden. That needs its own icon.
- **D-3543, conservation is out.** Species objects carry no status. Adding one means a schema field in the species JSON, data for every species and an editor/UI line, which is not cheap. Log it as a possible follow-up.
- **D-3544, no new negative awards.** None reads as naturally as "worst animal care" already does. "Neglected aquarium" would be the candidate; it stays a follow-up.
- **D-3545, how births are counted without a saved history.** An animal counts as zoo-born in the window when `monthsElapsed − birthDate < 12` and its `ageDays` is no more than the days since `birthDate`. A newborn starts at age 0; a placed animal starts older. So the count is living offspring, net of deaths and sales; log that.
  - Step 4 must confirm placed animals always start with `ageDays > 0`.
  - If they don't, fall back to a spare bit in `Animal::flags` set in `createNewborn`. That byte is already saved, so the layout doesn't change; confirm the bit is always 0 today.
- **D-3546, encounter "satisfaction"** is measured as served sessions (`sold`), because nothing else is recorded. The welfare cap is respected when no encounter animal is at `kMaxStress` and every animal on show is above the floor in `EncounterRules.h:52`.
- **D-3547, thresholds:** first values, tuned in step 5 and logged with the starter evidence.
  - **Breeding:** at least 4 zoo-born animals from the last 12 months, across at least 2 species.
  - **Aquarium:** at least one aquarium open with at least 3 stocked tanks, at least 2 tank kinds and at least 3 species, every stocked tank's water and food at least `kTankFull/2`, and no escape this month (compare escapes to last month's, or drop the escape term if it can't be compared without state).
  - **Encounters:** at least 1 kiosk open, `sold` at least 20, and the cap held.
  - **Walk-through exhibits:** at least one aviary or water exhibit with mean welfare at least 160, and at least 6 guests watching one of them.
- **D-3548, ids and names:**
  - 22 `bestBreedingProgramme`
  - 23 `bestAquarium`
  - 24 `bestAnimalEncounters`
  - 25 `bestWalkThroughExhibits`

  Registration order appends them after the five existing awards.
- **D-3549, earnability test naming.** The earnability proof runs as `ZooAwardStarters.*`, outside `*Long.*`, so the balance gate stays 7/7. If its runtime forces it to be Long, the gate count change gets logged.

## Steps (one `implement` run, effort high; step 6 is `implement.design`, which can run in parallel after step 3)

**1. Rotation over earned awards (seam).**
- Files: `sim/AwardProvider.{h,cpp}`, `management/Award.cpp` (`AwardUpdateModuleCandidate`), `zoo/awards/ZooAwards.{h,cpp}` (the `earned` override).
- Failing tests first, in `AwardSeamTests.cpp`:
  - `AwardSeam.RotationSkipsUnearnedAwards`
  - `AwardSeam.EarnedAwardOfferedWithinEarnedCountMonths`: a fake provider with 9 awards, 2 earned, so N = 2. This is the spec's "within N months" test.
  - `AwardSeam.RotationDrawsNoRandomNumbers`: same RNG state before and after.
- `ZooUpstreamParity.*` must stay unchanged.
- Re-read D-1709's rotation sentence and the existing `ZooAwards.*Month` tests. They pin months 1/6/11, so update the expectations and log it in D-3540.
- Verify: `cd build && ZOO_USER_DATA_PATH=$PWD/zoo-user ./OpenRCT2Tests --gtest_filter='AwardSeam*:ZooAward*:ZooUpstreamParity*'`

**2. Gentle-ride award back in zoo parks.**
- Files: `sim/RideGate.{h,cpp}`, which drops `bestGentleRides` from the hidden list.
- Failing test first, in `ZooRideGateTests.cpp`: `ZooRideGate.GentleRideAwardShownWithCarouselsCoastersHidden`. A zoo park gets 10 open merry-go-rounds. Following the D-2117 pattern, it runs 64 months of upstream draws from one RNG state, clearing awards each time. Assert:
  - `bestGentleRides` is granted at least once;
  - no other `IsRideAward` award is ever granted;
  - the RNG state matches a rides-shown replay.
- Also update `ZooRideGate.RideAwardsNotGrantedWhenHidden` for the 7-award list.
- Verify: `--gtest_filter='ZooRideGate*:ZooRidesOff*:ZooUpstreamParity*'`

**3. New awards as pure rules.**
- Files: `ZooAwards.h`, which gets the new ids, `ZooAwardThreshold` entries and `ZooAwardFacts` fields:
  - `zooBornRecent`, `zooBornRecentSpecies`
  - `bestAquarium{stockedTanks, tankKinds, species, minCondition}`, `aquariumEscapedThisMonth`
  - `encountersSold`, `encounterKiosksOpen`, `encounterCapBreached`
  - `bestWalkThrough{meanWelfare, viewers}`
- `ZooAwards.cpp` gets the descriptors and `IsZooAwardEarned` cases. Strings go in the zoo string ids and the en-GB language entries (follow how `STR_ZOO_AWARD_*` are defined), and script names go into the plugin enum/docs if the zoo lists them.
- Failing tests first, in `ZooAwardTests.cpp`: one `ZooAwardRules.*` test per award, each granted at its threshold and withheld one below on each term. `ZooAwards.ZooRegistersItsNineAwards` replaces the five-award test.
- Verify: `--gtest_filter='ZooAward*'`

**4. Collecting the facts from real state.**
- Files: `CollectZooAwardFacts` reads lifecycle (D-3545), `AquariumState`, `EncounterState` and its records, enclosure kind and the attraction-seam viewers. Use injected views where the existing code does; keep helpers small, in `zoo/awards/ZooAwardFacts.cpp` if the main file grows past ~300 lines.
- Failing tests first, as `ZooAwards` fixtures built with `ScriptedParkBuilder`, one granted/withheld pair per award (the spec's per-award fixture):
  - `BreedingGrantedForRecentBirthsWithheldForPlacedAnimals`
  - `AquariumGrantedWhenTanksKeptWithheldWhenWaterLow`
  - `EncountersGrantedWhenSessionsServedWithheldAtMaxStress`
  - `WalkThroughGrantedWithViewersWithheldInAPlainPen`
  - Each grant test advances to the month the rotation offers the award.
- Verify: `--gtest_filter='ZooAward*:ZooAquarium*:ZooEncounter*'`

**5. Threshold tuning and earnability on the starters.**
- Expose the new facts in zoo-sim stats (`harness/ZooSimStats.*`, daily `awards` already exists).
- Run the competent player on each starter for seeds 1-3. For awards the player never builds toward (aquarium, encounters, aviary), add scripted `ScenarioPlayer` steps in the test only, never in the shipped scenarios. Tune the D-3547 values and log the per-starter evidence.
- Failing test first: `ZooAwardStarters.EachNewAwardEarnedInAStarter`, one case per award naming its starter.
- Verify: `--gtest_filter='ZooAwardStarters*'`, then `ZOO_LONG_TESTS=1 … --gtest_filter='*Long.*'`, which must be 7/7.

**6. Icons (`implement.design`, Opus).**
- Brief: 9 procedural award icons in the M10/M15 style:
  - best zoo, best care, worst care (a negative variant), variety, most loved
  - breeding, aquarium, encounters, walk-through
- Each icon is sized for the park window's awards page. They must differ in silhouette and dominant hue, not only in colour.
- Generator: `tools/zoo-art/make_award_icons.py`. Package them as images of one zoo-owned object that every zoo park loads; the designer picks the object and records why, as the tank icons did.
- Guard: `tools/zoo-art/test_award_icons.py`, modelled on `aquarium_icon_guards.py`, checks:
  - non-blank;
  - fits the award cell;
  - pairwise distinct (pixel difference and hue);
  - readable, by a contrast floor.
- Add a contact sheet to the scratch folder for the orchestrator.
- Verify: `python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'`, then `make_all.sh` and `openrct2 scan-objects` (rebuild means reimport).

**7. Icon wiring.**
- Descriptors resolve their icon from the object at draw time. Either add `IAwardProvider::icon(AwardType)` with a fallback to `SPR_AWARD` when the object isn't loaded, or set it on load, whichever the park window's award page path allows.
- Failing test first: `ZooAwards.EachZooAwardHasItsOwnIcon`. With the zoo object loaded, all 9 icons are distinct and none is `SPR_AWARD`; without it they fall back.
- Visual check: in RCT2 mode, a native-pixel capture of the park window awards page showing at least 3 zoo icons (the capture helper from D-3536). Captures stay uncommitted (D-1701); post the capture to the orchestrator.

**8. Gate, goldens, docs.**
- Run the full zoo filter and the Long gate.
- Run the RCT2 audit per BUILD.md "Sprite audit": `heavy tools/zoo-art/run_audit_tours.sh` in open and `ZOO_TOUR_RCT2` modes, then `sprite_audit.py --widget-strict`. 0 widget misses for the awards page.
- Re-pin any golden that moved (m1 golden, `ZooFormatPin` checksum), with a logged reason per file.
- Update `ZooAwards.h`'s doc comment, the D-1709 cross-reference and the BUILD.md award notes.

## Gate commands
```sh
cd build && ZOO_USER_DATA_PATH=$PWD/zoo-user ./OpenRCT2Tests --gtest_filter='Zoo*:*/Zoo*:*Replay*'
cd build && ZOO_LONG_TESTS=1 ZOO_USER_DATA_PATH=$PWD/zoo-user heavy ./OpenRCT2Tests --gtest_filter='*Long.*'   # 7/7
# RCT2 audit per docs/zoo/BUILD.md (run_audit_tours.sh with and without ZOO_TOUR_RCT2, then sprite_audit.py --widget-strict)
python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'
```
Note: `Zoo*` doesn't match `AwardSeam*`, so steps 1 and 8 also run `AwardSeam*` explicitly.

## Invariants the reviewer should check
- With an empty registry or an upstream park, behaviour matches upstream byte for byte: `ZooUpstreamParity`, ReplayTests and the RNG state.
- The save format is untouched: no schema bump, no new saved fields. Unknown ids are still dropped on load.
- Rotation is a pure function of (month, earned set) and draws no RNG.
- The ride-award filter still runs after upstream's draw.

## Risks and open items
- D-3542's 10-gentle-ride bar may be unreachable in starters. That's acceptable under the spec because it's an upstream award, but the orchestrator should confirm with Evan.
- D-3545's derived births count drops on deaths and sales: accepted and logged.
- Changing rotation months may move the balance Long test `CompetentEarnsAnimalVariety` (D-1712's 100-day Bramble run). It should get faster, not slower. If it breaks, fix the test's month expectation, not the threshold.

## Orchestrator overrides (2026-11-21, these take precedence over the plan above)
- **D-3542 is replaced.** Upstream's `bestGentleRides` needs at least 10 open gentle rides, which no zoo reaches,
  so it stays hidden. Add a module award instead: **id 26 `bestGentleRides`, "Best gentle rides"**. It uses a zoo
  threshold: at least 2 open gentle or transport rides of different types (for example carousel, miniature railway,
  boat hire or observation tower), each with excitement of at least 3.00. Tune the threshold in step 5. The award
  gets its own icon, so step 6 makes 10 icons. Step 2 becomes: add the module award with a failing-first test (granted
  with a carousel and a railway, withheld with a single carousel), and keep `IsRideAward` unchanged.
- All other recommended decisions (D-3540, D-3541, D-3543 to D-3549) are approved as written.
