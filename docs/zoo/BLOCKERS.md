# Zoo fork — blockers and open problems

Append-only. Each entry: what is blocked, what was tried, current workaround.

## B-001 (2026-11-16) — The GUI has no base graphics without RCT2 — CLOSED 2026-11-18 (M15)
- **Closed:** M15 draws every sprite the zoo reaches from the open set: terrain, edges, paths, water, UI,
  cursors (D-2517) and the sprite font (D-2518). The strict audit over every tour finds 0 missing and 0
  blank (`docs/zoo/audit/m15-final.json`); review in `docs/zoo/audit/m15-review.md`.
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

## B-901 (2026-11-17) — Zoo UI renders without RCT2, but its g1 icons and highlights are blank
- **State:** with `ZOO_NO_RCT2=1` plus D-903's TrueType fallback, every M2 window renders legibly: frames, text,
  scroll lists, progress bars and viewports (`docs/zoo/screenshots/m2-*.png`). Still blank:
  - **Enclosure highlight:** `SPR_TERRAIN_SELECTION_CORNER` g1 3043-3061 (19 slope shapes) and the ground-marker
    palettes g1 3100-3110 (the green highlight uses 3105). The placement tool sets the selection correctly; nothing
    draws.
  - **Icons:** toolbar buttons g1 5597-5634 (19 buttons x 2 states), flat-button icons g1 5160-5200 (locate 5167,
    rename 5168, demolish 5165, map 5192), tab frames 5198-5199 and tab icons 5200-5596 (8-frame animations), resize
    grip 5058. The Zoo toolbar button draws the capybara preview instead, so it is visible.
  - **Sprite font:** g1 3861-4757 (897 glyphs); D-903 works around it.
  - **Off-map void:** areas outside the map are not repainted in this mode, so closed windows leave stale pixels
    there in screenshots (`m2-main-view.png` shows the loading window's remnant at the top). Not traced further.
  - The placeholder zookeeper sprite (16x35) overflows the staff-list tab (M10 art, see M1-SIGNOFF). Resolved by D-2005: the final keeper is 8x18.
- **Estimate for an open UI set:** about 150 sprites cover the zoo slice (19 selection corners + 1 remap palette,
  ~40 toolbar images, ~30 button icons, 2 tab frames, ~50 first-frame tab icons, resize grip); full parity with the
  upstream UI is about 1,500 (g1 5000-5768 plus markers, excluding the font). Same pipeline as
  `tools/zoo-art/make_base_gfx.py`; not started (out of M2 scope).
- **Also not done:** PLAN's "manual run builds the M1 scenario by hand from a blank park (recorded capture)". It needs
  a person driving the footpath and fence tools, whose icons are blank. The showcase (D-904) covers each M2 window and
  picking instead.

## M5 deferrals (2026-11-17)

- Gate door animation: keepers pass through the zoo gate while its sprite stays shut. Wall door animation is driven by ride vehicles in the core; a peep-driven trigger is a core hook for later (D-1409). Resolved: M13 added the trigger (D-2302); M14 made the swung leaf visible in every camera rotation (D-2417, D-2418).
- Vet task: optional in M5 and not done; animals have health but no keeper or vet treatment loop.
- Staff window action text for feeding and cleaning still reads "Walking".
- Open graphics gaps seen in the M5 screenshots: `rct2.terrain_surface.sand` draws blank (white) and pond water has no surface sprite (only the edge faces draw) under `ZOO_NO_RCT2`. Both need entries in `tools/zoo-art/make_base_gfx.py`; with RCT2 data they draw normally. The flamingo and meerkat pens use sand.
- Large-animal composite sprites (multi-tile footprints drawn in parts) are deferred: every M5 species is 1×1 (zebra and tortoise included), so nothing needs them yet. Sloped fence sprites are deferred with them (D-1411).

## B-901 follow-up: scale and anchoring against real RCT2 graphics (2026-11-17)
Measured on `docs/zoo/screenshots/rct2-m5-*.png` and `rct2-overview.png` (native pixels, zoom 0). Measurement only; no art changed.
- Real guest standing: about 18 px head to feet (8x crop of the flamingo shot). Shirt-to-feet about 13 px.
- Keeper sprite 16x35 (walking frame), so about 1.9x a guest. Too tall: a keeper should be guest height, 18-20 px. Resolved by D-1601 (17 px) and the M10 keeper (D-2005): 18 px walking, 8 px wide.
- Animal idle sprites (w x h px) and ratio to a guest: capybara 33x27 (1.5x), tortoise 35x28 (1.6x), meerkat 17x26 (1.4x, standing up), flamingo 37x48 (2.7x), zebra 45x54 (3.0x). A capybara is hip-high on a person in life, so 27 px is too large next to an 18 px guest; the tortoise and meerkat are also oversized. Flamingo and zebra stand taller than a guest by design, but are still large against one.
- Fence panel sprite 41 px tall including the ground diamond; posts rise about 25 px above the tile edge, 1.4x a guest (head-high in the shots). Reads as a tall fence; a zoo fence would be nearer guest-shoulder, about 14-16 px.
- Fence and gate alignment: fence runs along the pen edge and meets the real path tiles' inner edge on all four sides, no visible gap or overlap. The gate sits in the east panel flush with its neighbours. No misalignment seen. Not checked at sub-pixel level; no per-frame trace was taken.
- Sand (flamingo, meerkat) and pond water (water surface plus rock edge) draw with real data; the blank-sand and bare-edge gaps from the M5 note are `ZOO_NO_RCT2`-only.
- Flat paths show no railings (upstream draws them only on slopes and bridges), so the overview has none.
- Resolved for species, keeper and dung by D-1601 (2026-11-17): keeper 17 px, zebra 15, flamingo 12, capybara 8, tortoise 7, meerkat 6. Small animals raised by D-1602; current heights after the M10 art pass (D-2001, D-2006): zebra 15, flamingo 13, capybara 9, tortoise 8, meerkat 10 standing (walking 8). Fence height and scenery (tall grass, bushes) are unchanged and now hide the smaller animals in some shots. Fences and scenery were rescaled by D-1604 and D-1605, and every animal shows in its species shot.

## M13 deferrals (2026-11-18)

- ~~**Viewport sprites are not covered in open mode (B-001, M15).**~~ Closed by M15 (0 zoo-reached misses). 2,082 g1 sprites the world paints are blank without RCT2 data; they are listed with counts and contexts in `docs/zoo/audit/m15-backlog.json`. The M13 acceptance covers widgets only, as PLAN §6 M13 words it.
- **The installed language file goes stale.** `build/data` points at `build/install/share/openrct2`, a copy made by `ninja install`. A change to `data/language/*.txt` is invisible to the binary until that copy is refreshed (BUILD.md §4). It showed as "(undefined string)" in the M13 staff stills.

## M16 (2026-11-18): the x86_64 half of the universal app was not launched

- **Open: `arch -x86_64` fails here ("Bad CPU type in executable").** This Apple Silicon host has no Rosetta (`/Library/Apple/usr/share/rosetta` is absent) and installing it needs root (`sudo -n` asks for a password), so the x86_64 slice of `OpenRCT2.app` has never been run, natively or translated. Tried: `arch -x86_64 /usr/bin/true`, `sudo -n true`, looking for an installed runtime. Not tried: `softwareupdate --install-rosetta --agree-to-license`, because it is a system-wide change that needs a password.
- What was checked instead (static, not a launch): `lipo -archs` shows `x86_64 arm64` for the executable and all 18 bundled dylibs; the x86_64 slice's `minos` is 11.0; its 13 non-system dependencies are `@executable_path/../Frameworks/...` with no rpath, and every one of those files exists, in every dylib too; `codesign --verify --deep --strict` passes (ad hoc). The arm64 half passes `tools/zoo/smoke_mac_app.sh` (`--version`, one-day `zoo-sim`, 8 s title-screen launch, no dyld error).
- To close it: on a Mac with Rosetta (or after `softwareupdate --install-rosetta --agree-to-license`), run `tools/zoo/smoke_mac_app.sh dist/OpenRCT2.app x86_64`.

## M21a (2026-11-19): world-strict sprite audit reports 2141 load misses, not attributed

- **Open: `sprite_audit.py --widget-strict --world-strict` exits 1 in open mode.** Every tour exits 0 and widget misses are 0, but the merged world report lists 2141 zoo-reached load misses (g1 5118-5128 staff costumes, g1 11973-13999, 103 `MGR1.DAT` slots) where `m15-final.json` has 0. They appear in the m12 tour alone (scenario select, no park interaction), and identically with the pre-M21a scenario parks and title sequence, and with a UI binary built after the first M21a commit only, so no M21a feature (kinds, flight, swim, schema 10, objects) is the evident cause.
- **Not baselined:** a build of `ab7bb6d869` was not made to confirm the same run fails there. Next step: build that commit in a worktree, run `run_audit_tours.sh` and compare the two world reports.
- RCT2-mode audit was not run: it needs a local RCT2 install (`ZOO_TOUR_RCT2`).
