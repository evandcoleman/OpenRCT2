# Bronx Zoo replica — species roster and gap list

Research only (no code). Pairs with [REFERENCE.md](REFERENCE.md); zone numbers (Z#) are the row numbers in its section 4. Compiled 2026-11-27.

**Our 25 species** (from `ls data/zoo/objects | grep zoo.animal`): blacktip_reef_shark, capybara, clownfish, elephant, flamingo, giant_pacific_octopus, giant_tortoise, giraffe, gorilla, hippo, humboldt_penguin, kookaburra, lion, meerkat, moon_jelly, nile_crocodile, otter, polar_bear, red_kangaroo, red_panda, ring_tailed_lemur, scarlet_macaw, tiger, white_rhino, zebra.

## How to read the tables

- **Status**: `HAVE` = exact species. `HAVE†` = one of our ids stands in for a close relative (the note says which). `MISSING` = no usable id. `HAVE (display)` (M27) = exact species as a display-only object shown in a house, never a walking entity.
- **Size** (MISSING only): small (under ~10 kg, fits a 2×2 tile footprint), medium (10–200 kg), large (over 200 kg, or a long animal like a gharial).
- **Habitat** (MISSING only): `land`, `swim`, `wade`, `climb`, `fly` (can be combined). Swim and wade need a pen pool, climb needs perch or rock, fly needs a net-roofed pen or aviary.
- **Tier**: `H` = headline (the ~70 the scope asks for), `T` = long-tail representative set for the indoor houses.
- **Reskin** = an existing sprite family that could be recoloured or rescaled as a first pass.
- **Conf**: `conf` = named in the exhibit's text on bronxzoo.com; `map` = named in the official map's exhibit → animal list; `img` = only seen in an image filename or a secondary page (treat as a guess).
- Sources for every row: the exhibit pages at `https://bronxzoo.com/things-to-do/exhibits/<slug>` (slugs: african-plains, congo-gorilla-forest, jungleworld, madagascar, world-of-birds, childrens-zoo, wild-asia-monorail-seasonal, himalayan-highlands, aquatic-birds, world-of-reptiles, world-of-darkness, mouse-house, birds-of-prey, big-bears, gelada-reserve, tiger-mountain, butterfly-garden, sea-lion-pool, american-bison, carter-giraffe-building), plus the official map feed at https://map.bronxzoo.com/ . Wikipedia ([Bronx Zoo](https://en.wikipedia.org/wiki/Bronx_Zoo)) for history only.

## 1. Roster by zone

### Z4 Sea Lion Pool · Z9 Zoo Center · Z5 Madagascar!

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 1 | California sea lion | Z4 | H | MISSING | medium | swim, land | map. Needs a large pool; reskin base: none (otter is too small) |
| 2 | Aldabra tortoise | Z9 | H | HAVE† | | | map. `giant_tortoise` |
| 3 | Komodo dragon | Z9 | H | HAVE (display) | medium | land | map |
| 4 | White rhinoceros | Z9 | H | HAVE | | | map ("Rhinoceros, White" under Zoo Center) |
| 5 | Ring-tailed lemur | Z5 | H | HAVE | | | map (page also names collared and red-ruffed lemurs) |
| 6 | Red-ruffed lemur | Z5 | H | HAVE (display) | small | climb | conf. Reskin of ring_tailed_lemur |
| 7 | Coquerel's sifaka | Z5 | H | HAVE (display) | small | climb | conf. Leaps; needs tall perches |
| 8 | Fosa | Z5 | H | HAVE (display) | medium | land, climb | conf |
| 9 | Nile crocodile | Z5 | H | HAVE | | | conf |
| 10 | Radiated tortoise | Z5 | H | HAVE (display) | small | land | conf. Reskin of giant_tortoise |
| 11 | Panther chameleon | Z5 | H | HAVE (display) | small | climb | conf |

### Z8 Children's Zoo · Z14 Flamingo pond

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 12 | Prairie dog | Z8 | H | MISSING | small | land | conf. Colony pen, burrow art |
| 13 | Giant anteater | Z8 | H | MISSING | medium | land | conf |
| 14 | Two-toed sloth | Z8, Z21 | H | HAVE (display) | small | climb | conf (also in World of Darkness) |
| 15 | Fennec fox | Z8 | H | MISSING | small | land | conf. Reskin of meerkat |
| 16 | Squirrel monkey | Z8 | H | MISSING | small | climb | conf |
| 17 | Coatimundi | Z8 | H | MISSING | small | land, climb | conf |
| 18 | Asian small-clawed otter | Z8, Z27 | H | HAVE† | | | conf. `otter` |
| 19 | Farmyard set (Nubian goat, sheep, donkey, zebu) | Z8 | H | MISSING | small–medium | land | map. Needs the petting-zoo exhibit type; goat+sheep are small, donkey+zebu medium |
| 20 | American / Chilean flamingo | Z14, Z3 | H | HAVE | | | map. `flamingo` |

### Z3 Aquatic Bird House · Sea Bird Aviary · Z12 Northern Ponds

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 21 | Humboldt / Magellanic penguin | Z3 | H | HAVE† | | | conf (page names Magellanic and little blue; map says "Penguins"). `humboldt_penguin` |
| 22 | Inca tern | Z3 | H | HAVE (display) | small | fly, wade | conf |
| 23 | Tufted puffin | Z3 | H | HAVE (display) | small | fly, swim | conf |
| 24 | Scarlet ibis | Z3 | H | HAVE (display) | small | fly, wade | conf. Reskin of flamingo (shrunk, red) |
| 25 | Roseate spoonbill ("spoonbill") | Z3 | H | HAVE (display) | small | fly, wade | conf. Reskin of flamingo |
| 26 | Laughing kookaburra | Z3 | H | HAVE | | | conf |
| 27 | White-naped crane | Z12, Z23 | H | MISSING | medium | wade, fly | conf. Reskin of flamingo (taller, white) |
| 28 | Grey crowned crane | Z12, Z25 | H | MISSING | medium | wade, fly | conf |

### Z10 World of Birds · Z18 Budgie Landing · Z7 Birds of Prey

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 29 | Scarlet macaw | Z10 | H | HAVE† | | | conf for "parrots" on the map; macaw itself not named. `scarlet_macaw` |
| 30 | Andean cock-of-the-rock | Z10 | H | HAVE (display) | small | fly | conf |
| 31 | Nicobar pigeon | Z10, Z27 | H | HAVE (display) | small | fly | conf (two exhibits) |
| 32 | Lettered aracari | Z10 | T | HAVE (display) | small | fly | conf. Reskin of scarlet_macaw |
| 33 | White-throated bee-eater | Z10 | T | HAVE (display) | small | fly | conf |
| 34 | Maleo | Z10 | T | HAVE (display) | small | land | conf |
| 35 | Budgerigar | Z18 | H | MISSING | small | fly | map/Wikipedia. Walk-through aviary, swarm of ~10 |
| 36 | Bald eagle | Z7 | H | MISSING | medium | fly, land | map |
| 37 | Andean condor | Z7 | H | MISSING | large | fly, land | conf |
| 38 | Snowy owl | Z7 | H | MISSING | medium | fly, land | conf |
| 39 | Turkey vulture | Z7 | T | MISSING | medium | fly, land | conf. Reskin of condor |

### Z25 African Plains (+ Carter Giraffe Building) · Z24 Congo Gorilla Forest

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 40 | African lion | Z25 | H | HAVE | | | conf |
| 41 | Reticulated giraffe | Z25 | H | HAVE | | | conf |
| 42 | Grevy's zebra | Z25 | H | HAVE† | | | conf. `zebra` |
| 43 | African painted dog | Z25 | H | MISSING | medium | land | conf |
| 44 | Spotted hyena | Z25 | H | MISSING | medium | land | conf. Reskin of lion (smaller) |
| 45 | Nyala | Z25 | H | MISSING | medium | land | conf |
| 46 | Ostrich | Z25 | H | MISSING | large | land | conf |
| 47 | Slender-horned gazelle | Z25 | T | MISSING | medium | land | conf |
| 48 | Aardvark | Z25 | T | MISSING | medium | land | conf (Carter Giraffe Building) |
| 49 | Dwarf mongoose | Z25 | T | MISSING | small | land | conf. Reskin of meerkat |
| 50 | Western lowland gorilla | Z24 | H | HAVE | | | conf |
| 51 | Okapi | Z24 | H | MISSING | large | land | conf. Reskin of giraffe (shrunk, striped) |
| 52 | Mandrill | Z24 | H | MISSING | medium | land, climb | conf |
| 53 | Red river hog | Z24 | H | MISSING | medium | land | conf |

### Z19 Gelada Reserve · Z23 Himalayan Highlands · Z11 Tiger Mountain · Z22 Big Bears · Z29 Bison Range

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 54 | Gelada | Z19 | H | MISSING | medium | land, climb | conf |
| 55 | Nubian ibex | Z19 | H | MISSING | medium | land, climb | conf |
| 56 | Rock hyrax | Z19 | H | MISSING | small | land, climb | conf |
| 57 | Snow leopard | Z23 | H | MISSING | medium | land, climb | conf. Reskin of tiger |
| 58 | Red panda | Z23 | H | HAVE | | | conf |
| 59 | Amur / Malayan tiger | Z11 | H | HAVE† | | | conf. `tiger` |
| 60 | Père David's deer | Z11 | H | MISSING | medium | land | map (herd faces Tiger Mountain entrance) |
| 61 | Brown / grizzly bear | Z22 | H | MISSING | large | land, swim | conf. Reskin of polar_bear |
| 62 | Dhole | Z22 | H | MISSING | medium | land | conf. Reskin of the painted dog |
| 63 | American bison | Z29 | H | MISSING | large | land | conf |

### Z28 Wild Asia

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 64 | Asian elephant | Z28 | H | HAVE | | | conf. The zoo is down to one (see REFERENCE §4 note); optional |
| 65 | Greater one-horned rhinoceros | Z28 | H | MISSING | large | land, wade | conf. Reskin of white_rhino |
| 66 | Przewalski's horse | Z28 | H | MISSING | medium | land | conf. Reskin of zebra |
| 67 | Gaur | Z28 | H | MISSING | large | land | conf |
| 68 | Babirusa | Z28 | T | MISSING | medium | land | conf |
| 69 | Turkmenian markhor | Z28 | T | MISSING | medium | land, climb | conf |
| 70 | Tufted deer | Z28 | T | MISSING | small | land | conf |

### Z27 JungleWorld

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 71 | White-cheeked gibbon | Z27 | H | HAVE (display) | medium | climb | conf. Brachiating; needs aerial branches |
| 72 | Ebony langur | Z27 | H | HAVE (display) | medium | climb | conf |
| 73 | Malayan tapir | Z27 | H | HAVE (display) | large | land, wade, swim | conf |
| 74 | Indian gharial | Z27 | H | HAVE (display) | large | swim, land | conf. Reskin of nile_crocodile |
| 75 | Matschie's tree kangaroo | Z27 | H | HAVE (display) | medium | climb | conf. Reskin of red_kangaroo |
| 76 | Rodrigues fruit bat | Z27 | H | HAVE (display) | small | fly | conf |

### Z15 World of Reptiles

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 77 | Cuban crocodile | Z15 | H | HAVE† | | | conf. `nile_crocodile` |
| 78 | Green anaconda ("Anaconda") | Z15 | H | HAVE (display) | large | swim, land | conf |
| 79 | King cobra | Z15 | T | HAVE (display) | medium | land | img (file name only; map says "Cobras") |
| 80 | Blue iguana | Z15 | T | HAVE (display) | small | land | conf |
| 81 | Fly River turtle | Z15 | T | HAVE (display) | medium | swim | conf |
| 82 | Eastern hellbender | Z15 | T | HAVE (display) | small | swim | conf |
| 83 | Poison dart frog | Z15 | T | HAVE (display) | small | land, climb | conf |
| 84 | American alligator | Z15 | T | MISSING | large | swim, land | map. Reskin of nile_crocodile |

### Z21 World of Darkness · Z16 Mouse House · Z17 Butterfly Garden

| # | Species | Zone | Tier | Status | Size | Habitat | Note |
|---|---|---|---|---|---|---|---|
| 85 | Aye-aye | Z21 | H | HAVE (display) | small | climb | conf |
| 86 | Slow loris | Z21 | T | HAVE (display) | small | climb | conf |
| 87 | Common vampire bat | Z21 | T | HAVE (display) | small | fly | conf |
| 88 | Egyptian fruit bat | Z21 | T | HAVE (display) | small | fly | conf |
| 89 | Sand cat | Z21 | T | HAVE (display) | small | land | conf |
| 90 | Naked mole rat | Z21, Z16 | T | HAVE (display) | small | land | conf. Tunnel-tube display |
| 91 | Giant cloud rat | Z16 | T | HAVE (display) | small | climb | conf |
| 92 | Chinchilla | Z16 | T | HAVE (display) | small | land | map |
| 93 | Giant elephant shrew | Z16 | T | HAVE (display) | small | land | conf |
| 94 | Monarch butterfly | Z17 | H | MISSING | small | fly | map |
| 95 | Zebra longwing | Z17 | T | MISSING | small | fly | conf |

**Tally** (counted from the tables): 95 rows. 70 are tier H (headline): 10 HAVE, 7 HAVE†, 53 MISSING. 25 are tier T (long-tail representatives), all MISSING. 16 of our 25 species appear in the real zoo (the 17 HAVE/HAVE† rows reuse them; the otter covers two zones); the other 9 are listed in §2.

## 2. Our species that the real zoo does not show (as far as the sources say)

Not found in any bronxzoo.com page or the official map's animal list: capybara, clownfish, blacktip reef shark, giant Pacific octopus, moon jelly, hippo, red kangaroo (Matschie's tree kangaroo is the real exhibit animal), meerkat, polar bear (last one died 2017, per Wikipedia). The zoo has no aquarium building in OSM or on its pages. The replica can keep them as extras, or as reskin bases: `polar_bear` → brown bear, `red_kangaroo` → tree kangaroo, `meerkat` → dwarf mongoose/fennec.

## 3. Proposed art and behaviour batches

Each batch is 8–10 species that share a sprite family and a behaviour need, so one pass of art plus one behaviour feature unlocks them together. Ordered by the number of zones whose headline roster becomes complete or mostly complete with that batch (a zone counts if the batch adds at least one of its headline species). Batches are disjoint and together cover all 53 headline MISSING plus most long-tail rows.

| Batch | Species | Behaviour/art need | Zones touched | Count |
|---|---|---|---|---|
| **B1 Water and top predators** (9) | California sea lion, brown bear, dhole, snow leopard, fosa, white-naped crane, grey crowned crane, roseate spoonbill, Malayan tapir | swim and wade pools, one big-pool pen, carnivore reskins (tiger, polar bear, painted dog), flamingo reskins for the waders | Z4, Z22, Z23, Z5, Z12, Z25, Z27, Z3 | **8** |
| **B2 Climbers and primates** (9) | red-ruffed lemur, Coquerel's sifaka, squirrel monkey, two-toed sloth, white-cheeked gibbon, ebony langur, Matschie's tree kangaroo, mandrill, gelada | climb behaviour, tall perches and aerial branches, shared with the existing lemur and gorilla code | Z5, Z8, Z27, Z24, Z19, Z21 | **6** |
| **B3 Fliers** (10) | Inca tern, tufted puffin, scarlet ibis, budgerigar, Nicobar pigeon, bald eagle, Andean condor, snowy owl, Andean cock-of-the-rock, monarch butterfly | fly behaviour, net-roofed pen, walk-through aviary and butterfly house (see §4) | Z3, Z10, Z7, Z18, Z27, Z17 | **6** |
| **B4 Asian and Eurasian hoofstock** (8) | greater one-horned rhino, Przewalski's horse, gaur, Père David's deer, Nubian ibex, American bison, babirusa, markhor | large open paddock pens, moat barrier, rhino and zebra reskins | Z28, Z11, Z19, Z29 | **4** |
| **B5 Small mammals and farm** (8) | prairie dog, giant anteater, fennec fox, coatimundi, farmyard set, rock hyrax, chinchilla, naked mole rat | small footprint pens, petting zoo type, indoor small-mammal house | Z8, Z19, Z16, Z21 | **4** |
| **B6 Reptiles and amphibians** (10) | Komodo dragon, radiated tortoise, panther chameleon, Indian gharial, green anaconda, king cobra, blue iguana, Fly River turtle, eastern hellbender, poison dart frog (alligator, Cuban crocodile as reskins of nile_crocodile) | land-and-water terrarium pens, reptile house, crocodile reskins | Z15, Z9, Z5, Z27 | **4** |
| **B7 African savanna and forest** (8) | nyala, ostrich, African painted dog, spotted hyena, slender-horned gazelle, okapi, red river hog, aardvark (plus dwarf mongoose) | moat barrier, mixed-species plains pen; reskins of lion, giraffe, meerkat | Z25, Z24 | **2** (plus Carter Giraffe, Z25) |
| **B8 Nocturnal and bats** (9) | aye-aye, slow loris, vampire bat, Egyptian fruit bat, Rodrigues fruit bat, sand cat, giant cloud rat, giant elephant shrew, zebra longwing | nocturnal house (dim lighting, day/night swap), bats reuse the fly behaviour from B3 | Z21, Z16, Z27, Z17 | **4** |

Order by zone count: B1 (8), then B2, B3 (6 each), then B4, B5, B6, B8 (4 each), then B7 (2). Recommendation, for a different reason than count: build **B7 early anyway**, because it unlocks African Plains and Congo, two of the largest areas on the map, and most of B7 is reskins of species we already have (lion, giraffe, meerkat). B3 should come before B8 because B8's bats need B3's fly behaviour. B1 is first by count but is the most behaviour-heavy (two pool types), so it is also the riskiest.

Not covered by any batch: the T-tier aracari, bee-eater, maleo, tufted deer, turkey vulture and American alligator, which are palette swaps once B3, B4 and B6 exist.

## 4. Exhibit types we lack, and the zones that need them

The M25 spec lists indoor houses, walk-through aviaries and moats as out of scope, so they do not exist yet. Our object list has net and glass walls (`zoo.wall.net`, `zoo.wall.net_door`, `zoo.wall.glass`), a carousel, a monorail ride and an aquarium ride. I did not audit the simulation code for guest-inside-pen or barrier-type support; treat "lack" as "no spec or object for it".

| Exhibit type | Zones that need it | Real examples |
|---|---|---|
| **Indoor reptile house** (terrarium hall) | Z15 World of Reptiles; part of Z5 Madagascar!, Z9 Zoo Center (Komodo), Z27 JungleWorld | long hall of glass terraria, croc and gharial pools |
| **Indoor bird house** | Z10 World of Birds (two floors, biome rooms); Z3 Aquatic Bird House | free-flight rooms, penguin and puffin pools |
| **Nocturnal house** (reversed day/night) | Z21 World of Darkness | bats, aye-aye, sand cat |
| **Indoor small-mammal house** | Z16 Mouse House; part of Z21 | rodent and shrew terraria |
| **Butterfly conservatory** (greenhouse, guests inside, seasonal Apr–Oct) | Z17 Butterfly Garden | monarch, zebra longwing, luna moth |
| **Walk-through aviary** (guests inside the net) | Z3 Sea Bird Aviary (replaced the 1899 De Jur Aviary, 1997); Z18 Budgie Landing; part of Z10 and Z27 | free-flying terns and budgies |
| **Moat / ditch barrier** (no fence) | Z25 African Plains (lions, painted dogs, hyenas, zebras and giraffes in one open view); Z28 Wild Asia paddocks; Z29 Bison Range; Z11 Tiger Mountain; Z22 Big Bears; Z24 Congo outdoor gorilla yard | the zoo's "cage-free" 1941 plains concept |
| **Petting / contact zoo** | Z8 Children's Zoo farmyard (feed and pet goats, sheep, donkey) | Nubian goats and zebu |
| **Mixed-species immersive indoor jungle** (several species in one room, walk-through path) | Z27 JungleWorld, Z5 Madagascar!, Z24 Congo | gharial and tapir pools, gibbons overhead |
| **Cliff / rock-face pen** (steep rock, multiple levels) | Z19 Gelada Reserve, Z23 Himalayan Highlands, Z22 Big Bears | geladas, ibex, snow leopard |
| **Sea lion pool with underwater viewing** | Z4 | sea lions |
| **Ride routes through animal paddocks** | Z28 Wild Asia Monorail (the monorail ride object exists; the route is not documented in any source I found) | |

Per-zone count of missing exhibit types, for scheduling: Z27 JungleWorld 3 (indoor house, immersive, aviary), Z25 African Plains 1 (moat), Z28 Wild Asia 2 (moat, monorail route), Z3 2 (bird house, walk-through aviary), Z10 2 (bird house, aviary), Z5 and Z24 2 each.

## 5. Gaps in this data

- The official exhibits page lists 21 exhibits; I read species from 20 of the individual pages and the map's animal list. Bison, Pheasant Aviary and Northern Ponds have little or no species text. The map feed does not list every animal (for example Wild Asia shows only elephant and rhino).
- The monorail route is not published anywhere I could reach. Wild Asia, African Plains and the Congo trail have no mapped boundaries (REFERENCE §4 gives guess boxes).
- Species marked `img` (king cobra and a few more) are known only from image file names.
- I did not check the 2026 changes beyond the elephant news (for example, whether the Zoo Center rhino and the Komodo dragon are still on display, or which Wild Asia species have moved).
- Counts: the scope called for about 70 headline species and about 20 zones. This roster has 70 H rows spread over 22 zones (23 including Z16, which has only T rows). The other 9 of the 32 numbered areas in REFERENCE §4 hold no species: Z1, Z2, Z6, Z13, Z20, Z26, Z30, Z31, Z32.
