# M27: Display species, batch 1 (reptile and bird houses)

Status: approved by Evan, 2026-11-28 ("Keep going", after the M26 digest proposed reptile and bird houses first). Product calls go in as D-3750 and up, open to veto. This repeats existing patterns (M24 tank-only species, M26 display blocks and icon art), so the spec includes the steps and there is no separate plan.

## Goal
Fill the replica's reptile and bird houses with their real headline species, replacing the † stand-ins. Every species in this batch is **display-only**: an object with a `display` block and an icon, with no walking entity and no animation art. This is the D-3730 model, and it works the way tank-only species already do (D-3405).

## Species (16, taken from docs/zoo/replica/ROSTER.md)
- **Reptile and amphibian (7), shown in World of Reptiles (Z15) and Zoo Center (Z9):** green anaconda, king cobra, blue iguana, Fly River (pig-nosed) turtle, eastern hellbender, poison dart frog, Komodo dragon.
- **Bird (9), shown in World of Birds (Z10) and the Aquatic Bird House (Z3):** Andean cock-of-the-rock, Nicobar pigeon, collared aracari, carmine bee-eater, maleo, Inca tern, Atlantic puffin, roseate spoonbill, scarlet ibis.

The implementer checks ROSTER for exact names and zones. If ROSTER disagrees with this list, ROSTER wins; log the difference.

## Scope
1. **A display-only flag.** Generalise the tank-only rule (`isTankSpecies`, `tankOnly`) to any display-only species. Display-only species are never entities. Placement refuses them, and so do the animal list, habitat, awards and breeding, exactly as tanks do today. Tank species must behave identically, and the existing aquarium tests are the pin.
2. **Objects.** One `zoo.animal.<id>` object per species. Each has a `display` block (allowed kinds, chosen from terrarium / habitatCase / aviaryRoom / nocturnalCase as fits the animal, plus size, temperature, group size and max per display), a price, a research category and a name. Numbers must be plausible and kept inside the existing balance bands. Every species must fit every kind it allows.
3. **Research.** Add each species to the Animals research category so that it unlocks after its house theme.
4. **Icons.** One display icon per species, in the established icon style. Work goes to `implement.design`, staged with a manifest and wired at merge (the M26 pattern).
5. **Replica.** `make_replica.py` stocks the reptile and bird houses with the real species and drops the † stand-ins in those houses. Update `bronx-v0.todo.md`.

## Steps
- **S1 (implement):** scope items 1–3 and 5, test-first, with placeholder icon index 0.
- **S2 (implement.design, runs in parallel with S1):** scope item 4.
- **Merge:** S1 merges S2 and wires the icons. Then a review of each branch, then the final gate.

## Done
- Tests pass: display-only refusals, every species fits its kinds, the aquarium pin, and the replica build.
- The full suite, the long tests and the RCT2 audit tours pass. The replica passes 30 days with `--check`.
- RCT2-mode captures go to `~/.leo/agents/zoo-screenshots/m27/` and are never committed: the Displays page of each replica reptile and bird house, plus the icon contact sheet.
- Decisions are logged.

## Out of scope
Walking versions of these birds (the Sea Bird Aviary keeps its kookaburras). Nocturnal, small-mammal and jungle species are later batches.
