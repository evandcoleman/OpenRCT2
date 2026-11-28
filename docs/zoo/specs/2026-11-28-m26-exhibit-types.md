# M26: Exhibit types for the replica (indoor houses, moats, walk-through aviaries in layouts)

Status: direction approved by Evan, 2026-11-28 (the M26 proposal in the overnight digest). Product calls are logged as D-3730 and up, open to veto.

## Why
Replica v0 leaves 23 footprints reserved and several zones fenced where the real zoo uses open moats. Exploration on 2026-11-28 ranked the payoff with species we already have:
- Indoor houses unlock 7 zones: the jungle, bird, reptile and gorilla halls, Madagascar!, Zoo Center and Aquatic Birds.
- Moats unlock African Plains and Tiger Mountain.
- Walk-through aviaries already work in the engine (D-3103, D-3129). Only layout support is missing.

## Key decision (D-3730)
**Indoor house species are displays, like aquarium tanks, not walking entities.** The M24 aquarium (`RIDE_TYPE_AQUARIUM`, a walk-in ride with tank data, D-3403..D-3436) generalises into an *exhibit house*. A house holds displays (terrarium, habitat case, nocturnal case, aviary room). A species joins a house through a `display` block. A display species needs icon art only, not animation. That makes most of the 53 missing species cheap. Species that already exist as entities (gorilla, croc, lemur, macaw, penguin, flamingo, tortoise) can also get a display block.

## Scope
1. **Exhibit house.**
   - Generalise the aquarium into a house family with themes: aquarium (unchanged), reptile, bird, nocturnal, small mammal, jungle. Each theme is a ride object with its own art and an allowed display set.
   - Existing aquariums and saves must load and behave identically. Pin this with a save round-trip and the existing aquarium tests.
   - Welfare, ratings, cycle length and research follow the aquarium model, parameterised by display count.
   - The house window's "Tanks" page becomes "Displays".
2. **Display species.**
   - Generalise `TankSpeciesTraits` into a display block with: allowed display kinds, a care band (temperature/humidity/light, reduced to what welfare actually uses), and an icon.
   - Add display blocks to the existing species where the real zoo shows them indoors.
   - No new species in this milestone. The display-only species batches are the next milestone.
3. **Moat barrier.**
   - A *dry moat* is a trench at least 2 land steps below both sides. A *water moat* is a flooded strip at least N tiles wide (the planner picks N from the engine's depth rules).
   - Either kind closes an enclosure edge for species that cannot cross it. Swimmers ignore water moats, and climbing species ignore dry moats, using the existing gait and climb data.
   - The guest side needs no fence. Viewing across a moat counts as open (D-3111, a quarter bonus like glass).
   - The EnclosureDetector treats moat tiles as a boundary. Escape rules respect moats.
4. **Layout schema.**
   - `houses`: theme, tile, facing, displays and species.
   - `moats`: rects or polylines, kind, depth or water level. Pen edges may be moats instead of fences.
   - Aviary pens (all-net barrier) may contain path tiles for a walk-through.
   - Validation keeps naming JSON paths.
5. **Replica.**
   - Place houses in the reserved footprints, with display species where we have them.
   - Moat the guest-facing side of African Plains and Tiger Mountain.
   - Make the Sea Bird Aviary a walk-through with kookaburras.
   - Update `bronx-v0.todo.md`.

## Art
House exteriors are original art, made in the existing Blender pipeline. Start with one 3×3 shell with theme signage and colour per theme. Bigger replica footprints are filled with the shell plus scenery. Display icons follow the existing tank-icon style. Art goes to `implement.design`.

## Done
- Tests are green, including aquarium parity, moat enclosure and escape, and layout validation.
- The full suite, the long tests and the RCT2 audit tours pass.
- `bronx-v0` builds and passes 30 days of `--check`.
- RCT2-mode captures of a moat plains view, one of each house theme, and the walk-through aviary are in `~/.leo/agents/zoo-screenshots/m26/`.
- The decisions are logged.

## Out of scope
New species (the next milestone, display batches first), sloped gates, the monorail, and cliff pens.
