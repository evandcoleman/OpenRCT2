# Zoo fork: overnight run report

Branch `zoo/foundation` is 370 commits ahead of `develop`. Milestones M1–M19 are done; M20 and M21a are built and await their review. Every milestone had a fresh-context review.
Sources: `git log develop..zoo/foundation`, [PLAN](PLAN.md), [DECISIONS](DECISIONS.md), [BLOCKERS](BLOCKERS.md),
[BUILD](BUILD.md), [ARCHITECTURE](ARCHITECTURE.md), [M1-SIGNOFF](M1-SIGNOFF.md), `docs/plans/2026-11-17-zoo-m{6,7,8,9,10}.md`.

## 1. Summary

- OpenRCT2 now runs as a zoo game with **no RCT2 data**: open base graphics, open objects, system TrueType fonts (D-003, D-701, D-903).
- You fence a pen, place animals (5 species), hire zookeepers, and guests walk to pens and watch. Rides are hidden in zoo parks and old saves still load (M8).
- Animals age, breed, have juveniles and die of old age; you can sell them (M9). Final art, zoom sprites and recolourable fences ship (M10).
- Animals have six welfare needs, dung, illness and escapes. Species are researched, and zoo awards and zoo objectives exist.
- Three starter `.park` scenarios ship in `data/zoo/scenarios`; a scripted player wins each at its deadline.
- Legacy RCT1/RCT2 import is off by default and the game starts on a zoo title sequence (D-1811, D-1812).
- Since M10: animals fall ill and a vet treats them, escapees are recaptured (M11); five balanced scenarios (M12); animated park gate and zoo staff task names (M13); distinct juveniles, bold zebra stripes and a gate swing that reads at 1x (M14); every base sprite the zoo reaches has an open replacement, 808 missing in open mode down to 0 (M15).
- Windows project files are checked against CMake by script, and the macOS app is universal (arm64 + x86_64), though only its arm64 half could be launched here (M16, BLOCKERS).
- Playtest fixes: gaits with a distance-driven walk cycle, "Watching the zebras", sunken ponds, zoo scenery tabs (M17). Zoo parks offer an allow-list of transport and family rides plus guest services under zoo research labels with an Animals priority, and elevated track can cross a pen: animals walk round the support footings and riders enjoy the view (M18).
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
| M8 rides off | `ridesEnabled` per park (zoo chunk schema 6) and a rides-hidden seam; gates for ride awards, research, ride creation and UI; zoo toolbar only in zoo parks; species and zoo objectives in the scenario editor; zoo state across map transfer and replays; legacy import off (`ZOO_LEGACY_IMPORT`); zoo title sequence. Plan: [m8](../plans/2026-11-17-zoo-m8.md) | `f4c6541910`…`94fac4bf59`, `a4308a1343` |
| Graphics fixes | Open blank tile beyond the map edge (D-1816); no seams between open terrain, cliffs and the blank tile when zoomed out (D-1817) | `e690f9a8c4`, `49f556eaf1` |
| M9 breeding and lifecycle | Pure lifecycle rules, species `lifecycle` block, chunk schema 7, sex, ageing, pregnancy, births, pen capacity, old-age death, per-pen breeding switch, selling, juvenile sprites, lifecycle UI and scripting, three-year harness runs. Plan: [m9](../plans/2026-11-17-zoo-m9.md) | `f633451a1e`…`c85914dc39`, `e17a65ee7d`, `039830e24b`, `271680a2fb` |
| M10 art pass | Zoom-1/2 sprites, readability check, recolour masks, final zebra/flamingo/capybara/tortoise/meerkat models, keeper in the staff colour, recolourable wood/steel/gate fences plus rope, stone and bamboo fences, art walk. Plan: [m10](../plans/2026-11-17-zoo-m10.md) | `ef3349b917`…`220172ed63`, `311f580463` |
| M11 animal care | Illness and injury with a vet who treats through the gate, finite trough water with keeper refills, recapture of escapees (dart, lead home, release) with a 10-day deadline; the scripted players hire a vet (D-2114). Screenshots: [vet](screenshots/m11-vet-z0.png), [vet crops](screenshots/m11-crops-vet.png), [ill](screenshots/m11-animal-ill.png), [treated](screenshots/m11-animal-treated.png), [escaped](screenshots/m11-animal-escaped.png), [sedated](screenshots/m11-animal-sedated.png), [dry trough](screenshots/m11-enclosure-dry.png), [treatment sheet](screenshots/m11-treatment-sheet.png), [recapture sheet](screenshots/m11-recapture-sheet.png). Plan: [m11](../plans/2026-11-17-zoo-m11.md), D-2101..D-2123 | `82903515fe..a969cbbbae` |
| M12 scenario balance | Three player strategies (`player=0\|1\|2`), `birthsBy` objective, illness retuned, breedable 4x6 starter pens with adult pairs, starters renamed and retuned, two advanced scenarios (breeding, care), `ZooScenarioBalanceLong` gate. Screenshots: [scenario select](screenshots/m12-scenario-select.png), [Duckweed Common](screenshots/m12-duckweed-common.png), [Fernley](screenshots/m12-fernley.png), [Harebell Heights](screenshots/m12-harebell-heights.png), [Marshlight](screenshots/m12-marshlight.png), [Slatefall Quarry](screenshots/m12-slatefall-quarry.png). Plan: [m12](../plans/2026-11-17-zoo-m12.md) | `a6cab9a42e..2c54a0323a` |
| M13 UI loose ends | The park gate is the pen gate door and animates (D-2301, D-2302); the staff window shows zoo task names (feeding, cleaning, recapturing, treating, refilling); title menu icons in open mode; a screenshot walk of every zoo window in both graphics modes with the sprite audit (D-2303, D-2314, D-2320). Screenshots: [title menu](screenshots/m13-title-menu.png), [staff idle](screenshots/m13-staff-idle.png), [feeding](screenshots/m13-staff-feeding.png), [treating](screenshots/m13-staff-treating.png), [animal window](screenshots/m13-window-animal.png), [enclosure window](screenshots/m13-window-enclosure.png), [gate sheet](screenshots/m13-gate-sheet.png). Plan: [m13](../plans/2026-11-18-zoo-m13.md), D-2301..D-2320 | `2c54a0323a..d590689100` |
| M14 art polish | Art guards on the packaged objects (all-pairs distinctness with juveniles, zebra stripes, capybara silhouette, ramp allowlists, scenery readability), `check_import.py`; cream meerkat pup and olive tortoise hatchling, bold zebra stripes, a loaf-shaped capybara, warm grey stone wall, final bush/tall grass/tree/rock/log/trough models; the pen gate swings visibly in every camera rotation (paint fixes D-2417, 15/30/60/90 degree steps D-2418) with a staged capture and `gate_check.py`; an isolation sheet of every sprite set (`sprite_sheet.py`), and `showcase_crops.py` outlines crops that hold two animals. Closed with D-2419. Screenshots: [pen z0](screenshots/m14-pen-z0.png), [gate poses](screenshots/m14-gate-poses.png), [gate sheet](screenshots/m14-gate-sheet.png), [animal crops](screenshots/m14-crops-animals-z0.png), [sprite sheet](screenshots/m14-sprites-z0.png). Plan: [m14](../plans/2026-11-18-zoo-m14.md) | `d590689100..5fa4602e17` |
| M15 open base graphics | Open terrain, edges, paths, bridges, water, UI icons, cursors (generated C++) and an original sprite font, all procedural; world art held to the M10 ramps; strict audit over every tour: 808 missing → 0, 0 blank; native-pixel review against RCT2 mode with three fixes (font fallback, bold diagonals, path seams). Screenshots: [stalls](screenshots/m15-stalls.png), [pen z0](screenshots/m15-m10-pen-z0.png), [main view](screenshots/m15-m2-main-view.png), [water frames](screenshots/m15-water-frames.png), [finances](screenshots/m15-m13-window-finances.png). Plan: [m15](../plans/2026-11-18-zoo-m15.md), review: [m15-review](audit/m15-review.md) | `5fa4602e17..8eabe0d43c` |
| M16 platform and cleanup | `tools/zoo/check_msbuild_sync.py` gates the Windows projects against CMake (267 missing entries added, D-2601); `tools/zoo-package-mac.sh` builds a universal (arm64 + x86_64) `OpenRCT2.app` the way upstream does, one build per architecture merged with lipo (D-2602); the proposed-removals list in PLAN §3 is refreshed with evidence, nothing deleted; BUILD, README and this report updated. No screenshots: the output is a script result and a package. | `8eabe0d43c..0945d0f107` |
| M17 playtest fixes | A gait per behaviour state with a walk cycle driven by distance (no foot slide) and calmer wandering, checked by per-frame motion invariants; guests at a pen say "Watching the zebras"; ponds sit in the ground; the entertainer tab draws its costume in RCT2 mode and is hidden in open mode; zoo scenery tabs with real fence colours; one sprite per ride-window tab (D-2701..D-2716). Screenshots: [zebra gait z0](screenshots/m17-zebra-gait-z0.png), [guest watching](screenshots/m17-guest-watching.png), [scenery fences](screenshots/m17-scenery-fences.png), [finances](screenshots/m17-finances.png), [new ride](screenshots/m17-new-ride.png). Plan: [m17](../plans/2026-11-18-zoo-m17.md) | `0945d0f107..cc748dd88b` |
| M18 zoo rides, services, research | Zoo parks offer an allow-list of rides (miniature railway, monorail, suspended monorail, chairlift, carousel, observation tower, boat hire, one junior coaster) and guest services, filed under zoo research labels with an Animals priority checkbox; elevated track may cross a pen above its clearance, support footings are obstacles animals path round (D-2804, D-2826) and squeeze past on a precomputed waypoint lane that keeps clear of the pylon (D-2827); pen tiles beside a ride raise its excitement and riders watch the animals; Duckweed Common and Harebell Heights start with a carousel, food, drinks and toilets researched, and Fernley can research the miniature railway (D-2809). Upstream parks unchanged, ReplayTests green. Screenshots (open mode; the ride-over-pen and squeeze frames need RCT2 rides and stay local, D-1701): [new ride](screenshots/m18-new-ride.png), [research](screenshots/m18-research.png), [Animals tooltip](screenshots/m18-research-animals-tip.png), [finances research](screenshots/m18-finances-research.png). Spec: [m18](specs/2026-11-18-m18-zoo-rides.md), plan: [m18](../plans/2026-11-18-zoo-m18.md) | `cc748dd88b..d9e7b398da` |
| M19 build rules, hanging rides | Low track, maze pieces and ride entrances or exits inside a pen are refused at build time in the action's Query; a trough, food or animal on a support footing is refused; a stall whose path side would cut a pen fence is refused; the suspended monorail and chairlift pass ride-through fixtures over a pen with their measured hanging drops (10 and 3); pen flood checks are cheap again (`ProvablyOpen`); showcase tours quit without blocking the queue. Old saves keep what they have and log it. Upstream parks, `kChecksumAtLoad` and ZooFormatPin unchanged. Accepted risks D-2913. Spec: [m19](specs/2026-11-18-m19-m22-overnight.md), plan: [m19](../plans/2026-11-18-zoo-m19.md) | `d9e7b398da..08f504183f` |
| M20 open art for guest services (built, review pending) | Six original zoo stalls (`zoo.ride.food_stall`, `drink_stall`, `toilets`, `info_kiosk`, `first_aid`, `gift_shop`) from one parts list: concept sheet, Blender models, four views each, door overlays for the two facilities (the whole building, D-3009) and a centred door that carries the sign (D-3012). Guards: sign readability and pairwise distinctness on the committed PNGs (D-3010), the facility door on the guests' entry line, every view and overlay anchored on its tile within 1 px. Duckweed and Harebell start with the zoo food, drink and toilets in open mode; a guest buys food and uses the zoo toilets in an open-art-only park with no teleport (fixture and the m20 tour, two visits frame by frame). Graphics unloads no longer leave stale table headers (D-3013). Strict sprite audit 0 misses, 0 blank; balance gate 7/7; `kChecksumAtLoad` and ZooFormatPin unchanged. Spec: [m20](specs/2026-11-18-m19-m22-overnight.md), plan: [m20](../plans/2026-11-18-zoo-m20.md) | `4654181d54..68fe743a59` |
| M21a new exhibit types, simulation and content (built, review pending) | The exhibit kind comes from the perimeter barriers (all net: aviary; any glass and no net: water; else pen), is derived and never saved, and each species lists the kinds it accepts; a wrong-kind placement is refused with a message (D-3101..D-3103). Four species with placeholder art: otter and Humboldt penguin (water, scored on depth and land-to-water ratio, D-3104..D-3106), scarlet macaw and kookaburra (aviary). Swimmers move at a swim gait through deep water and non-swimmers refuse it (D-3108). Birds fly a pure integer arc between perches and land exactly on the target; a net gap lets them escape, and a bird whose home is lost lands then walks free (D-3109, D-3110). Zoo chunk schema 10 saves flight, `kStreamVersion` stays 7, park version stays 66. Guests who look through glass or stand on an aviary path rate the view x1.25 (D-3111). Marshlight researches otters, Harebell Heights has a "5 species, one in an aviary" goal (D-3112, D-3113). Fixtures: placement, welfare, refusal, swim and fly per-tick traces with no teleports, "Watching the otters". Art is placeholder only; real art and the swim and fly captures are M21b and M21c. Upstream parks, `kChecksumAtLoad` and ZooFormatPin unchanged; balance gate 7/7. All ten UI tours exit 0; strict world audit 0 misses, 0 blank in open mode after D-3115 put the entertainer costumes and the starting carousel, whose load rows an `ab7bb6d869` build shows too, on the out-of-scope list (RCT2 mode not run: no local install). Spec: [m21](specs/2026-11-18-m19-m22-overnight.md), plan: [m21](../plans/2026-11-18-zoo-m21.md) | `ab7bb6d869..bc03d4d772` |
| M21b water exhibit art and motion (built, review passed after one P1 fix) | Original Blender art replaces the M21a placeholders for the water exhibit: Asian small-clawed otter and Humboldt penguin (adults and juveniles; walk, idle, eat and an 8-frame swim; the penguin chick has no band or face stripe), a real `hasGlass` glass wall (frame plus pane mask, tinted by the engine's glass palette, so it is see-through in open mode) and a slate shade rock (D-3118, D-3119). Swim frames are cut at the water surface by a boolean in the render, so a swimmer's truth lowest point is z = 0 and its drawn bottom row is the projected waterline (D-3117). Guards: swim readability and otter/penguin distinctness, waterline, glass pane cover, each red on a synthetic bad case and on the placeholders (D-3120). The m21b tour scripts an otter crossing and a penguin crossing, checks every game tick (drawn, z on the surface, swim exactly in the deep, bounded step, no slide, leg ends on target) and caught a sim bug: a swimmer pausing, drinking or in care in the deep stood on the water in a land pose; it now treads water (D-3121, D-3123). Shore drink points deferred (D-3122). 876 Zoo/Replay tests, balance gate 7/7, 168 python tests, all 11 UI tours exit 0, strict world audit 0 misses and 0 blank in open mode (allow-list unchanged); upstream parks, ReplayTests, `kChecksumAtLoad` and ZooFormatPin unchanged. Captures: [otter rotations](screenshots/m21b-otter-rotations.png), [otter swim](screenshots/m21b-otter-swim.png), [penguin rotations](screenshots/m21b-penguin-rotations.png), [penguin swim](screenshots/m21b-penguin-swim.png). Accepted risks: a led animal halted in the deep restarts swim frame 0 each tick (keepers do not wade in); `verify_sprites` allows a 0.01 waterline slack the water guards do not (stricter, not looser). Spec: [m21](specs/2026-11-18-m19-m22-overnight.md), plan: [m21](../plans/2026-11-18-zoo-m21.md) | `73005ee0bb..HEAD` |
| M21c aviary art and motion (built, review pending) | Original Blender art replaces the last M21a placeholders: scarlet macaw and laughing kookaburra (adults and juveniles; walk, idle, eat and an 8-frame fly, one shared rig whose feet are the anchor in every pose, D-3124), aviary netting and net door 112 units tall (wall height 14) with a see-through mesh, kickboard, top cable and canopy strip, the door carrying the net above its lintel (D-3125), and a perch post and branch whose tops are exactly their object height over the tile centre (D-3126). A flier casts a ground shadow through the darken palette (`shadowImage`, D-3127). Guards: fly readability, macaw vs kookaburra in every animation, fly anchor and landing shift, perch top, net height against `kAviaryCeilingRise`, net see-through, door meets net; red on synthetic bad art and on the placeholders (D-3128). The m21c tour scripts a macaw flying perch to perch, a guest walking the aviary path in one net door and out the other, and a kookaburra escaping through a removed panel, checking every tick absolutely (0 violations over 1259 samples, D-3130); it found guests could not walk through a net door at all, fixed in `Wall.cpp` for net doors only (D-3129). 885 Zoo/Replay tests, balance gate 7/7, 187 python tests, all 12 UI tours exit 0, strict world audit 0 misses and 0 blank (allow-list unchanged); upstream parks, ReplayTests, `kChecksumAtLoad` and ZooFormatPin unchanged. Captures: [aviary rotations](screenshots/m21c-aviary-rotations.png), [macaw flight](screenshots/m21c-macaw-frames.png), [guest walk-through](screenshots/m21c-guest-frames.png), [escape](screenshots/m21c-escapee-frames.png). Accepted risks: the front net dims birds and guests behind it (51 % strand over the panel's middle, under the 55 % cap); the macaw's zoom-1 idle sits at the 15 % second-tone-group floor; walls have no zoom sprites, so the mesh thins at zoom 1 and 2. Spec: [m21](specs/2026-11-18-m19-m22-overnight.md), plan: [m21](../plans/2026-11-18-zoo-m21.md) | `871ae2ddb9..HEAD` |
| M22a open art for the zoo carousel (built, review pending) | The open-mode ride gate now allows a tracked or flat ride type whose track art is open (`OpenTrackSet`, D-3204); in M22a that is the carousel only. A paint-coverage harness (`ZooOpenTrackCoverage`, `PaintCallRecorder` with paint offsets) paints the carousel in 4 directions x 4 rotations over 0-12 land steps and 19 slopes and asserts every g1 id it draws is open. `zoo.ride.carousel` (type merry_go_round with mgr1's numbers, D-3206) is original Blender art through a new `flatride` pipeline kind: 32 structure frames over a quarter turn (2.8125 degrees each, D-3218) and 68 rider frames placed by the MerryGoRound.cpp formula, with zebra, capybara, flamingo and tortoise mounts. Guards check the deck against the 3x3 ground, the front saddle against each frame's angle and every rider pixel against its seat, red on shifted and turned art. The carousel's g1 ground slots (mulch floor, rope fences, the plain station's entrance and exit with a sign board under the scrolling-text strip) are procedural in `base_gfx/ride_slots.py` and guarded against the engine's paint boxes (D-3217). Duckweed and Harebell start with the zoo carousel in both modes; the five parks and the title sequence are regenerated with reason D-3207, and the MGR1 audit exemption is deleted. `ZooCarouselOpenModeTests` scripts four guests through a ride with per-tick invariants (no teleport, hidden exactly while aboard, one painted rider per hidden guest, painted ids match the formula in 4 rotations). The m22a tour captures the Family tab, the carousel at 4 rotations x zoom 0-2 and consecutive frames; `m22a_review.py` re-checks the trace and matches each zoom-0 capture to the structure frame the formula names. The m8 walk now expects the Family tab (D-3222). 899 Zoo/Replay tests (892 pass, 7 long skipped), balance gate 7/7, 208 python tests, `verify_sprites --calibrate` OK, all 13 UI tours exit 0, strict world audit 0 misses and 0 blank with no MGR1 exemption; upstream parks, ReplayTests and ZooFormatPin unchanged. Captures: [rotations](screenshots/m22a-carousel-rotations.png), [zooms](screenshots/m22a-carousel-zooms.png), [frames](screenshots/m22a-carousel-frames.png), [art](screenshots/m22a-carousel-art.png), [ground slots](screenshots/m22a-ground-slots.png), [Family tab](screenshots/m22a-new-ride-family.png). Accepted risks: the stopped carousel snaps 2 frames at departure (upstream sim, D-3220); a guest boards at the loading gate and its rider appears on a mount elsewhere on the ring (upstream waypoints, D-3221); the entrance and exit look the same in opposite directions. Spec: [m22](specs/2026-11-18-m19-m22-overnight.md), plan: [m22](../plans/2026-11-19-zoo-m22.md) | `9e1874bb9a^..HEAD` |
| M22 wrap-up: open-art mode dropped (D-3226) | Evan does not care about open-art mode, so M22 stops after M22a. M22b (the zoo monorail) is parked at its commits: `zoo.ride.monorail` with original art, the procedural open track art and its guards, the per-tick anchor test and the m22b tour with its offline reviewer all exist, but the open-mode acceptance review was not run. M22c (miniature railway) is dropped. Duckweed and Harebell start with `rct2.ride.mgr1` again and the ride-through exhibit and M18 tour ride `rct2.ride.mono1`; the MGR1 audit exemption is back, the five parks and the title sequence are regenerated with reason D-3226, and the m8 walk expects no ride tab again. The zoo carousel and monorail objects and code stay; open-mode tests use `RideThroughRide::zooMonorail`. From here, new things RCT2 lacks still get original art; open-mode-only work is out of scope and captures are made in RCT2 mode. 909 Zoo/Replay tests (902 pass, 7 long skipped), balance gate 7/7, 291 python tests, all 14 UI tours exit 0; upstream parks, ReplayTests and ZooFormatPin unchanged | `5244cfa418..HEAD` |
| M23a paid animal encounters, simulation and content (built, review pending) | A tagged hatch wall (placeholder art until M23b) lets a pen sell encounters; zebra, flamingo, capybara and tortoise carry encounter terms (price, duration, daily comfort limit). Guests queue at the hatch through three provider hooks and a spare seat bit (D-3334..D-3336), a keeper hosts a stint and rests (`PeepState::hostingEncounter`, D-3337), and the serving animal walks up while the guest pays and the session runs 384 ticks, then happiness +40 and the `animalEncounter` thought; any abort releases in place (D-3338, D-3339). Overuse past the comfort limit adds welfare stress inside the existing cap; an open kiosk lifts the pen's attraction x110 (D-3340). The enclosure window shows "Encounters today: N (comfortable: M)" (D-3341) and finances gain an Animal encounters income row. Save schema 11 holds the encounter state with a load-time sanitise (D-3331, D-3332); the five parks and the title sequence are re-pinned (D-3333). Research lists the hatch under Care & enrichment, and the starter scenarios research it (D-3315, D-3344). `ZooEncounterFlow` fixtures cover queue/pay/smile, overuse, attraction, teardown, no money and a save mid-session (D-3342); per-tick trace invariants (no teleport, no flicker, one pose source) run over guest, keeper and animal (D-3343). 1009 Zoo/Replay tests (1002 pass, 7 long skipped), balance gate 7/7, 291 python tests, all 14 UI tours exit 0 in RCT2 mode (m8 first exited 2 on `ride tab shown: Gentle rides`: the zoo's family ride set shows the Gentle tab in RCT2 mode, a wrong tour expectation from D-3226 that predates M23a, fixed in `d7a0488dba`, D-3346; m8 exits 0 in both modes); ReplayTests, test data and upstream parks unchanged, ZooFormatPin gains only the appended `hostingEncounter` = 26. Accepted risks (D-3331..D-3344): a viewer on a tile a queue slot later takes shares it for a few ticks; a hostless kiosk with a full stint can rest again for up to 256 ticks; two keepers racing to one kiosk (the loser carries on); a picked-up hosting keeper leaves a stale host id until day start; a reused guest id inherits a departed guest's served mark within the day. Spec: [m19-m22](specs/2026-11-18-m19-m22-overnight.md) §M23, plan: [m23](../plans/2026-11-19-zoo-m23.md) | `1214e8ad31..HEAD` |

## 3. What works

**Tests** (from `build/`, see BUILD §9)
- Full `OpenRCT2Tests`: **833/833**, run at M10 step 8; `Zoo*`: **516**, plus 1 fence test added afterwards (D-2015). Upstream baseline was 277, and M1 sign-off was 406 total / 129 `Zoo*`.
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

**M8 rides off** (D-1801–D-1815)
- A zoo park is derived: any loaded `animal` object (D-1801). EverythingPark and upstream fixtures stay ride parks, and `ZooUpstreamParity.NotGatedOutsideZoo` pins it.
- One seam (`hidesRides`) drives the gates (D-1803). Value awards count as ride awards (D-1804). Research skips ride categories (D-1805). Rides in old saves still simulate (D-1806).
- Editor: species research (D-1808, closes the D-1715 risk) and zoo objectives (D-1809). Zoo state survives `SaveMap`/`LoadMap` and replays (D-1810).
- The m1 golden did not move (D-1813). Review had no P0/P1; accepted risks are in D-1815.

**M9 breeding and lifecycle** (D-1901–D-1914; `ZooLifecycleHarness.*` runs three game years on seeds 1–3, about 1–2 s CPU each, D-1911)
- A pen holds ⌊tiles ÷ spacePerAnimal⌋ animals; females conceive only if the litter fits (D-1905). Death is from old age only (D-1906). Selling refunds a stage- and welfare-scaled value (D-1908).
- Breeding is a per-enclosure switch, on by default (D-1910). The m1 golden was re-baselined at step 4 with a reviewed diff (D-1909).
- Capybara and meerkat lifespans were raised so founders outlive the starter deadlines (D-1913).
- Review: one P1, plugin `animalplace` without `sex` (fixed in `039830e24b`; missing now means auto). Lower findings are accepted risks in D-1914.

**M10 art pass** (D-2001–D-2015)
- Low-poly "toy naturalism" models (D-2001), zoom-1/2 sprites (D-2004), a readability check (D-2008), and no existing image index moves (D-2010).
- Recolour masks only on fences, gate and keeper (D-2003, D-2012). New rope, stone and bamboo fences (D-2009).
- Review: no P0/P1. One finding was below the bar but every player would hit it, so it was fixed (`311f580463`, D-2015): the scenery tool started a zoo fence in bordeaux red instead of its default colour.

**RCT2-data mode** works through the `game_path` config key, including with legacy import off (D-1811); `rct2-*.png` screenshots stay local only (D-1701).

**Scenarios** (M12, D-2207..D-2209). Each is played for 735 days on seeds 1-3 by `ZooScenarioBalanceLong`: do-nothing loses, the competent player wins between day 300 and the deadline, and medium wins only Duckweed Common.

| Scenario | Difficulty | Objective | Deadline | Competent wins on day (s1/s2/s3) |
|---|---|---|---|---|
| Duckweed Common | beginner | `animalsBy` 18 | year 2 | 403 / 408 / 370 |
| Harebell Heights | challenging | `speciesCount` 5 (zebra and tortoise researched) | year 2 | 429 / 424 / 414 |
| Slatefall Quarry | expert | `avgWelfareBy` 22 at 69 % | year 3 | 448 / 437 / 451 |
| Fernley Breeding Programme | expert (advanced) | `birthsBy` 24 with 18 housed | year 3 | 365 / 376 / 363 |
| Marshlight Sanctuary | expert (advanced) | `avgWelfareBy` 14 at 69 % | year 2 | 373 / 355 / 360 |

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
- M8: [zoo main](screenshots/m8-zoo-main.png), [new ride](screenshots/m8-zoo-new-ride.png), [objectives](screenshots/m8-zoo-objectives.png), [research](screenshots/m8-zoo-research.png), [staff](screenshots/m8-zoo-staff.png), [title](screenshots/m8-title.png)
- M9: [expecting](screenshots/m9-animal-expecting.png), [juvenile](screenshots/m9-animal-juvenile.png), [sell](screenshots/m9-animal-sell.png), [birth before/after](screenshots/m9-birth-before.png), [breeding off](screenshots/m9-enclosure-breeding-off.png), [finances](screenshots/m9-finances.png), [pen with juveniles](screenshots/m9-pen-juveniles-day120.png)
- M10: [pen z0](screenshots/m10-pen-z0.png), [fences z0](screenshots/m10-fences-z0.png), [keeper z0](screenshots/m10-keeper-z0.png), [animal crops z0](screenshots/m10-crops-animals-z0.png); z1 and z2 variants sit beside them
- M12: [Duckweed Common](screenshots/m12-duckweed-common.png), [Harebell Heights](screenshots/m12-harebell-heights.png), [Slatefall Quarry](screenshots/m12-slatefall-quarry.png), [Fernley](screenshots/m12-fernley.png), [Marshlight](screenshots/m12-marshlight.png), [scenario list](screenshots/m12-scenario-select.png)
- M13: [title menu](screenshots/m13-title-menu.png), [staff idle](screenshots/m13-staff-idle.png), [feeding](screenshots/m13-staff-feeding.png), [cleaning](screenshots/m13-staff-cleaning.png), [refilling](screenshots/m13-staff-refilling.png), [recapturing](screenshots/m13-staff-recapturing.png), [treating](screenshots/m13-staff-treating.png), [animal escaped](screenshots/m13-animal-escaped.png), [sedated](screenshots/m13-animal-sedated.png), [led home](screenshots/m13-animal-led-home.png), [gate swing](screenshots/m13-gate-sheet.png), [scenario list](screenshots/m13-scenario-list.png), and `m13-window-*.png` for each zoo window
- M15: [main view](screenshots/m15-m2-main-view.png), [pond and paths moving](screenshots/m15-water-frames.png), [finances in the open font](screenshots/m15-m13-window-finances.png), [scenario list](screenshots/m15-m12-scenario-select-1.png), [title menu](screenshots/m15-m13-title-menu.png)
- M14: [every sprite set alone, 4 views](screenshots/m14-sprites-z0.png), [gate poses, all rotations](screenshots/m14-gate-poses.png), [gate crossing](screenshots/m14-gate-sheet.png), [animal crops z0](screenshots/m14-crops-animals-z0.png), [fence crops z0](screenshots/m14-crops-fences-z0.png), [pen z0](screenshots/m14-pen-z0.png); z1 and z2 variants sit beside them
- Art and base graphics: [art sheet](screenshots/art-contact-sheet.png), [M5 art sheet](screenshots/m5-art-contact-sheet.png), [UI icons](screenshots/ui-icons-contact-sheet.png), [base park](screenshots/basegfx-minimal-park.png), [base park with animals](screenshots/basegfx-minimal-park-animals.png)

## 4. Broken, stubbed or deferred

**Open blockers** ([BLOCKERS](BLOCKERS.md))

| Id | Item |
|---|---|
| B-002 | Upstream test data may contain original RCT content (`volcania.sea`, `.sv6` saves). Left in place (D-402). |
| B-003 | Upstream `simulate` needs `ZOO_NO_RCT2=1` to run without data. |
| B-901 | Open-UI gaps remain: the g1 font (D-903 works around it) and the off-map void, which leaves stale pixels in screenshots. The zookeeper sprite no longer overflows the staff tab, but this was not re-checked. |

**Gameplay and art**
- ~~**Open graphics gaps without RCT2 data:**~~ Closed by M15 (B-001). the world sprites in `docs/zoo/audit/m15-backlog.json` (M15). Earlier notes: sand draws blank/white and pond water has no surface sprite. The flamingo and meerkat pens use sand. With RCT2 data both draw. Fix is entries in `tools/zoo-art/make_base_gfx.py`. No park entrance graphic either (M1-SIGNOFF). The blank tile and cliff seams are fixed (D-1816, D-1817).
- **Art polish:** the juvenile meerkat and tortoise look alike, zebra stripes are weak, the capybara silhouette does not read, and the stone wall comes out green-tinted.
- **No recapture:** an escaped animal is re-housed only if a recompute finds it inside a closed fence. Keepers do not catch it (D-1006, D-1012).
- **Unlimited water:** a trough in a pen gives water with no stock or refill (D-1003).
- **No vet or treatment loop:** animals have health but no treatment (M5 deferral).
- ~~**The gate does not animate**~~: resolved. The door swings with a crossing keeper or led animal (M13, D-2302), and since M14 its leaf is drawn in every camera rotation (D-2417, D-2418).
- **The staff window says "Walking"** during zoo tasks (feeding, cleaning).
- **Not built:** large-animal composite sprites, since every species is 1×1 (D-1411), and the favourite/goal lines in the windows (D-1509).
- **Scenarios are too easy:** Willow Meadow and Old Quarry complete within days under early completion. Old Quarry's welfare target sits at 192 while mean welfare swings 166–205, so other seeds may fail at the deadline (D-1712, D-1715).
- **Starter pens cannot breed**, so players cannot restock after year 2 (D-1912). D-1913 only stretches capybara and meerkat lifespans past the deadlines.
- **Removals proposed in PLAN.md** are still pending.
- **Secret to rotate:** `LEO_API_TOKEN` was printed by a subagent into its local transcript. Rotate it.
- **Other deferred (D-1713):** ~~an "Animals" research-priority checkbox~~ (done in M18), zoo objectives and animal research in the scenario editor, per-award icons.

**Deferred from M18** (D-2828)
- Open art for stalls and rides: open mode refuses rides without it (D-2808). ~~Stalls~~ (built in M20); rides are M22.
- ~~Refusing at build time low track over a pen and animal placement on a footing tile~~ (done in M19).
- ~~A per-frame fixture for the hanging drop on the suspended monorail and chairlift~~ (done in M19).

**Build and platform**
- **Windows MSBuild and Xcode project files** do not list the new files; the build is CMake only, which globs (D-006). Windows is untested.
- Multiplayer and replays: map transfer and replays are covered by M8 and M9 tests (D-1810). `kStreamVersion` is now 6 (D-1802, D-1903) and the zoo chunk is schema 7. The park format is v66 with minimum 66, so M6 and upstream builds refuse M7+ saves (D-1703).
- Windows MSBuild project files are missing every file added in M8–M10.

**Accepted review risks** (details in D-1412, D-1013, D-1715)
- Core registries are process-global, so "no modules" parity holds only if nothing registered first.
- `ScAnimal` setters bypass `AnimalRemoveAction`.
- The scenario editor's `RemoveSelectedObjectsFromResearch` had no animal case (fixed in M8, D-1808).
- M8, M9 and M10 review risks are logged in D-1815, D-1914 and D-2015; M18's (a mid-squeeze save, the whole-tile waypoint scan, the per-animal footing lookup at 0.109 ms a frame for 215 animals) in D-2828.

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
| D-1801/D-1803 | A zoo park is derived from loaded animal objects; one `hidesRides` seam feeds every ride gate. |
| D-1811 | Legacy import is off by default (`ZOO_LEGACY_IMPORT`); an explicit `game_path` still loads RCT2 graphics. |
| D-1903/D-1904 | Zoo chunk schema 7 holds the lifecycle; placement draws no randomness (sex is an action parameter). |
| D-1905/D-1906 | Pen capacity limits conception; death is from old age only. |
| D-1908 | Trading is selling, refunded by stage and welfare. |
| D-2001/D-2010 | Final models share one low-poly style; an art pass never moves an existing image index. |
| D-2009 | Fences are recolourable, with `colourSettings.defaultPrimary` as the starting colour. |
| D-2417 | A pen gate swings into its own tile (the backwards half of the door table), and the door frame provider is asked about the wall's own edge, not the camera-rotated one. |
| D-1711 | Scripted `ScenarioPlayer` drives scenarios through `ScriptedParkBuilder`. |

## 6. Look at first

1. **B-002 upstream encrypted test data.** `volcania.sea` is an encrypted RCT Classic scenario used by `S6ImportExportTests`. Decide whether to delete these fixtures and tests or replace them with zoo-made parks. Until then, "no RCT assets in git" is not true.
2. **D-1701 RCT2-derived screenshots in history.** `rct2-m5-*`, `rct2-m6-choice` and `rct2-overview` were committed in `91087824ed..2a8fa6d2fc` and untracked in `80496d312c`. They remain in history. This matters only if the fork is ever published, and history rewrite was ruled out.
3. **D-401 / D-801 balance.** The `m1-capybara` entrance fee has to stay at or below the pens' value (about £5); £10 gives about 0 guests (B-301 note). Pricing, guest numbers and welfare weights were tuned only on the harness scenarios. Scenarios are too easy and need a balance pass.
4. **M3 registry design and D-1412 risks.** The registries are process-global, and plugins can bypass the actions. M8 and M9 built on it unchanged; confirm it.
5. **Starter scenario names** (Willow Meadow, Bramble Hill, Old Quarry) and their descriptions are placeholders at the top of `StarterScenarios.cpp`.
6. **RCT2 data as a dev dependency.** It is only needed for the `rct2-*` scale checks and screenshots. Decide whether to keep that recipe (BUILD §RCT2 data) or drop it.
7. **Next milestone scope.** M8–M10 are done as planned. Pick from the open items in §4: a scenario balance pass plus breedable starter pens (D-1912), recapture, finite water and a vet, the gate animation and staff text, art polish, the Windows project files, and the pending PLAN.md removals.
8. **Rotate `LEO_API_TOKEN`.** A subagent printed it in its local transcript.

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
