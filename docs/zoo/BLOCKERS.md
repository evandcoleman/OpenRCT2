# Zoo fork — blockers and open problems

Append-only. Each entry: what is blocked, what was tried, current workaround.

## B-001 (2026-11-16) — The GUI has no base graphics without RCT2
- **Blocked:** A usable GUI. With `ZOO_NO_RCT2=1`, `openrct2` starts and runs (checked for
  20 s with no crash and no prompt), but every g1 sprite is blank: terrain, UI chrome, sprite
  font, peeps, and the 261 object images that use `$G1[...]`. Only `.parkobj` images and
  g2 sprites draw. The screenshot command confirms this.
- **Tried:** Stub g1 only. The GUI was not inspected visually.
- **Workaround:** Work headless for now. The real fix is open replacement base graphics: an
  asset pack or a zoo-specific g1 replacement.

## B-002 (2026-11-16) — Inherited test data may contain original RCT content
- **Blocked:** A clean "no RCT1/RCT2 assets in git" guarantee.
  - `test/tests/testdata/parks/volcania.sea` is an encrypted RCT Classic scenario, added
    upstream in 06f1b58004 and used by `S6ImportExportTests` (DecryptSea).
  - The `.sv6` test saves may derive from original scenarios.
- **Workaround:** None yet. This needs an owner decision: remove these files and their tests,
  or replace them with zoo-made parks.

## B-003 (2026-11-16) — Upstream `simulate` needs base graphics
- **Problem:** `openrct2-cli simulate` sets headless but not no-graphics, so it fails with
  "Unable to load g1 graphics" when there is no RCT2 data.
- **Workaround:** Run it with `ZOO_NO_RCT2=1`, or use `zoo newpark`. Changing `simulate`
  itself was skipped: no-graphics would also stop object image loading, and that difference
  should be measured before changing upstream behaviour.

## B-301 (2026-11-16) — A ride-less park generates very few guests (risk for M1 step 13)
- **Problem:** `CalculateParkRating` gives a park with no rides a rating of 0, so
  `guestGenerationProbability` sits at its floor of 50/65536 per tick, about 0.4 guests per
  in-game day, and drops to 12/65536 (about 0.1 a day) once guests exceed the suggested
  maximum, which is 0 with no rides. `ZooScriptedPark.BuildsOpenParkWithPathLoop` passes
  at 2 days with seed 1, but the step 13 harness (`m1-capybara`, PLAN §4.3 shows ~87
  guests at day 30) would see a handful of guests, too few for the happiness invariant.
- **Tried:** Nothing yet; out of scope for steps 1–4.
- **Options for step 13:** let enclosures count toward `totalRideValueForMoney`/suggested
  maximum early (pulls part of M6 forward), add a harness override for the generation
  probability, or start the scenario with a marketing campaign. Needs an owner call.

## B-301 — resolved (2026-11-17)
- **Resolution:** D-401 / D-605. Occupied enclosures now count as attractions in the park rating, the suggested
  guest maximum and the park's value for money. Proven by `ZooAttractions.ZooDrawsGuestsWithoutRides`: the
  32x32 loop park with three capybaras and free entry has 43-53 guests at day 30 (seeds 1-4), against 2-9 for the
  same park without animals (`RideLessParkWithoutAnimalsStaysNearlyEmpty`).
- **Note for step 13:** with a £10 entrance fee the same park still gets ~0 guests. One capybara pen is worth
  £4-8 of value for money (appeal 40), so £10 trips the upstream "entrance fee above total ride value" penalty
  (probability /16). `m1-capybara` needs a fee at or below its enclosures' value (about £5 with a keeper keeping
  welfare up), more or higher-appeal enclosures, or a deliberate retune of `kValueForMoneyPerPoint`. Not changed
  here: that is scenario pricing, not the attraction gap.
- **B-701 (2026-11-17): animals are not saved in `.park`, so `zoo demopark` + `screenshot` cannot show them.** `Animal` is missing from `ReadEntitiesOfTypes`/`WriteEntitiesOfTypes` in `park/ParkFile.cpp` (PLAN step 12). The M1 sign-off screenshot with animals needs that step; until then `docs/zoo/screenshots/basegfx-minimal-park-animals.png` is made with a throwaway patch (see BUILD.md). Also note `EntityBase::moveTo` does not update the spatial index, so an entity spawned outside a tick is invisible to the painter until `moveToAndUpdateSpatialIndex`.
- **B-701 — resolved (2026-11-17):** M1 step 12 (469a1560aa, D-801) saves animals in the entities chunk and
  enclosures in zoo chunk 0x40, so `zoo demopark`/`zoo-sim --save-park` parks keep their animals and the
  screenshot command draws them with no patch (`docs/zoo/screenshots/basegfx-minimal-park.png` is now the plain
  `zoo demopark` output, capybaras included). Entities placed by the
  game actions/`Animal::create` path are in the spatial index after load (`GameLoadInit` resets it).
