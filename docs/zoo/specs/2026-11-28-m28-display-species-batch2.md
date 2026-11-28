# M28: Display species, batch 2 (nocturnal, small mammal, jungle) and named houses

Status: covered by Evan's "Keep going", 2026-11-28, which continues the batches the M26 digest proposed. Decisions start at D-3760 and are open to veto. It repeats M27 (D-3750..D-3759), so the spec includes the steps.

## Species
About 20 display-only species, each one taken from `docs/zoo/replica/ROSTER.md` (ROSTER wins on names and on zone):
- **Madagascar! (Z5, jungle house):** red-ruffed lemur, Coquerel's sifaka, fosa, radiated tortoise, panther chameleon.
- **JungleWorld (Z27, jungle):** white-cheeked gibbon (or the ROSTER gibbon), silvered langur, Malayan tapir, gharial, Matschie's tree kangaroo, Rodrigues fruit bat.
- **Mouse House (Z16, small mammal):** elephant shrew, cloud rat, chinchilla, naked mole-rat.
- **World of Darkness (Z21, nocturnal):** aye-aye, slow loris, the two ROSTER bats, sand cat, two-toed sloth. The naked mole-rat may also appear here.

Adjust the list to whatever ROSTER actually holds, and log every change. Animals that are big enough to have outdoor yards in the real zoo (okapi, mandrill, red river hog) stay out. They are future entity species.

## Scope
1. One object per species, following M27's display-only pattern: a `display` block whose kinds fit the animal (nocturnalCase is used for the first time here), plausible numbers within the existing bands, research after its house, and names.
2. One icon per species, drawn by `implement.design` and staged with a manifest using the final ROSTER ids, so there are no name mismatches this time. Wire them in at merge.
3. **Named houses.** The layout `houses[i]` gains an optional `name` that is set through the game's ride-rename action. The replica names every house after its zone ("World of Reptiles", "Madagascar!", …). Validation: the name must be non-empty, must fit the engine's ride-name length, and must not duplicate another name.
4. **Replica.** Stock Madagascar!, JungleWorld, Mouse House and World of Darkness. Replace the stand-ins in those houses and update the todo.

## Steps
- **S1 (implement):** scope items 1, 3 and 4, test-first.
- **S2 (implement.design, in parallel):** scope item 2.
- **Merge:** wire the icons, review each branch, then run the full gate.

## Done
- Tests pass: display-only refusals, fit by kind, research order, house naming (valid, too long, duplicate), and the replica build.
- The full suite, long tests and RCT2 audit tours pass, and the replica passes 30 days of `--check`.
- RCT2-mode captures of the four houses' Displays pages, showing their zone names, plus the icon contact sheet, saved to `~/.leo/agents/zoo-screenshots/m28/` and not committed.
- Decisions are logged.

## Pinned species and ids (from ROSTER, 2026-11-28). Both S1 and S2 use exactly these ids.

| Common name | Proposed id | Zone(s) | Icon tell (key colour, silhouette) |
|---|---|---|---|
| Red-ruffed lemur | red_ruffed_lemur | Z5 | Rusty red fur, black-and-white face, long tail, clinging upright |
| Coquerel's sifaka | coquerels_sifaka | Z5 | Cream-white body, dark crown, long-legged upright leap |
| Fosa | fosa | Z5 | Tawny brown, cat-like low body, long tail |
| Radiated tortoise | radiated_tortoise | Z5 | Dark domed shell with yellow star lines, small head |
| Panther chameleon | panther_chameleon | Z5 | Vivid green and turquoise, curled prehensile tail, casque head |
| White-cheeked gibbon | white_cheeked_gibbon | Z27 | Black body, white cheeks, long arms, hanging pose |
| Ebony langur | ebony_langur | Z27 | Glossy black, long tail, slim limbs |
| Malayan tapir | malayan_tapir | Z27 | Black front and rear with white saddle, short trunk, bulky body |
| Indian gharial | indian_gharial | Z27 | Olive-grey, very long thin snout, pale underside |
| Matschie's tree kangaroo | matschies_tree_kangaroo | Z27 | Reddish-brown, long tail, upright tree-climbing stance |
| Rodrigues fruit bat | rodrigues_fruit_bat | Z27 | Dark brown-grey, spread wings, fox-like face |
| Naked mole-rat | naked_mole_rat | Z16, Z21 | Pink wrinkled hairless skin, buck teeth, tube-shaped body |
| Giant cloud rat | giant_cloud_rat | Z16 | Coarse grey-brown fur, round body, bushy tail |
| Chinchilla | chinchilla | Z16 | Soft silver-grey fur, large round ears, bushy tail |
| Giant elephant shrew | giant_elephant_shrew | Z16 | Grey-brown, long flexible snout, large ears |
| Aye-aye | aye_aye | Z21 | Dark brown-black, huge ears, long bony middle finger |
| Slow loris | slow_loris | Z21 | Tan-grey, dark eye rings, round face, clinging pose |
| Common vampire bat | common_vampire_bat | Z21 | Dark brown, folded wings, small pointed ears |
| Egyptian fruit bat | egyptian_fruit_bat | Z21 | Tan-brown, large dog-like face, spread wings |
| Sand cat | sand_cat | Z21 | Sandy beige, dark-tipped ears, small fluffy body |
| Two-toed sloth | two_toed_sloth | Z8, Z21 | Brown-grey shaggy fur, dark face mask, hanging from branch |
