# Spec: six new species

Status: Evan asked for this on 2026-11-21 ("you can add some more animals. you can work autonomously overnight").
The orchestrator chose the species; per the brief, picks are logged and the work goes ahead without stopping to ask.

## Species
Each species fills a gap in the current roster:

| Species | Gap it fills |
|---|---|
| Giraffe | Savanna |
| African lion | Big cat; the first carnivore |
| Ring-tailed lemur | Primate |
| Red panda | Cool forest |
| Red kangaroo | Australian grassland |
| Asian elephant | Flagship, needs a lot of space |

1. **Giraffe** (pen)
   - Wants grass and sparse trees.
   - Group of 3–6.
   - Can share a pen with zebra.
   - A tall sprite.
   - Allows encounters ("Giraffe feeding", which joins the M23 encounter species).
2. **African lion** (pen)
   - Wants grass or sand, shade and rocks.
   - Pride of 2–5.
   - Can't share a pen with anything else.
   - Needs the strongest barrier available; the planner picks the existing barrier tier. If there is no tier system, the planner documents a simple rule.
   - Meat diet if the food system supports diets cheaply. Otherwise use the existing feed and log it.
3. **Ring-tailed lemur** (pen)
   - Wants high foliage and climbing scenery.
   - Group of 4–10.
   - Allows encounters ("Lemur walk").
4. **Red panda** (pen)
   - Wants high foliage and a lot of shade.
   - Solitary or a pair (1–2).
   - Shy: a small number of viewers is fine.
5. **Red kangaroo** (pen)
   - Wants grass.
   - Mob of 3–10.
   - A hopping walk gait.
   - Can share a pen with emu-type birds if any exist; otherwise solitary-species rules apply.
6. **Asian elephant** (pen)
   - Wants a large pen and water. A pool helps; a trough is acceptable.
   - Group of 2–5.
   - The largest sprite and the highest price and upkeep.
   - The top guest draw.

## Each species ships with
- **Art.** Original art from the M10/M14 Blender pipeline: adult and juvenile, every animation the roster uses (idle, walk, graze or eat, drink, sleep, swim where it applies), and all 4 views.
- **Art guards.** Distinctness and readability guards against every existing species, the same way the M21 species did.
- **Data.** Habitat needs, social group, compatibility, exhibit kinds, needs decay, lifespan, breeding, price, attraction, and the Habitat tab and species card rows. These come for free from the HabitatPreferences data.
- **Research.** The species is added to Animals research after all existing items, so that no existing research day moves. The planner may give one starter an early unlock only if balance holds.
- **Balance.** The `*Long.*` gate stays 7/7 on seeds {1,2,3}. Changing seeds is not allowed.

## Constraints
- **Assets.** No RCT2 or web assets.
- **Determinism.** Saves stay deterministic, and upstream parks, ReplayTests and ZooFormatPin stay unchanged. Any pin that moves gets a logged reason.
- **Tall and large sprites.**
  - The giraffe and elephant must paint correctly: no clipping by the tile in front, and a correct sort order against fences, guests and scenery.
  - Check them absolutely against their footprint tile.
  - Add a fixture that catches a clipped head.
- **Order of work.** Ship species one at a time, or in pairs. Each step leaves the build green, so partial progress overnight is still shippable.

## Acceptance (for each species)
- **Scripted fixture covering:**
  - placement in a valid pen;
  - refusal in the wrong exhibit kind;
  - welfare responding to its needs;
  - a breeding birth;
  - no-teleport motion traces;
  - guests viewing it ("Watching the giraffes").
- **RCT2-mode capture.** The species is placed in a pen, watched moving, and inspected at native pixels.
- **Clean checks.** The sprite audit and art suite are clean.
