# Replica v0: what is not built yet

Written by `tools/zoo-layout/make_replica.py`. Zone numbers are REFERENCE.md section 4.

## Fenced and empty (every species missing, or its exhibit type not built)

- Z8 `farmyard`: goats, sheep, donkey, zebu (petting zoo)
- Z8 `anteater-yard`: prairie dog, giant anteater, fennec fox
- Z8 `sloth-monkey-yard`: sloth, squirrel monkey, coatimundi
- Z7 `birds-of-prey`: bald eagle, snowy owl, condor (aviary)
- Z4 `sea-lion-pool`: California sea lion
- Z11 `pere-davids-deer`: Pere David's deer
- Z12 `pheasant-cranes`: white-naped and grey crowned cranes, pheasants
- Z22 `big-bears`: brown bear
- Z22 `dholes`: dhole
- Z23 `snow-leopard`: snow leopard
- Z19 `gelada-reserve`: gelada, Nubian ibex, rock hyrax
- Z24 `mandrill-yard`: mandrill
- Z24 `okapi-yard`: okapi
- Z24 `river-hog-yard`: red river hog
- Z25 `wild-dogs`: African painted dog
- Z25 `hyena`: spotted hyena
- Z25 `nyala`: nyala, ostrich
- Z28 `wild-asia-rhino`: one-horned rhino
- Z28 `wild-asia-horse-gaur`: Przewalski's horse, gaur
- Z29 `bison-range`: American bison

## Exhibit houses placed (M26: a 3x3 house on the flat footprint, its doors on the cheapest side to reach)

- Z3 `aquatic-bird-house` at (28, 28) facing east, house_bird, named "Aquatic Bird House": habitat_case: 6 tufted_puffin; habitat_case: 4 inca_tern; aviary_room: 3 scarlet_ibis; aviary_room: 2 roseate_spoonbill
- Z24 `gorilla-hall` at (11, 95) facing east, house_jungle, named "Congo Gorilla Forest": habitat_case: 1 gorilla
- Z27 `jungleworld` at (51, 128) facing west, house_jungle, named "JungleWorld": terrarium: 2 white_cheeked_gibbon; terrarium: 2 ebony_langur; terrarium: 1 malayan_tapir; terrarium: 1 indian_gharial; terrarium: 1 matschies_tree_kangaroo; aviary_room: 6 rodrigues_fruit_bat
- Z5 `madagascar` at (32, 45) facing south, house_jungle, named "Madagascar!": habitat_case: 3 ring_tailed_lemur + 2 red_ruffed_lemur; habitat_case: 2 coquerels_sifaka; terrarium: 1 fosa; terrarium: 2 radiated_tortoise; terrarium: 1 panther_chameleon; terrarium: 1 nile_crocodile
- Z16 `mouse-house` at (26, 82) facing west, house_small_mammal, named "Mouse House": habitat_case: 4 chinchilla; habitat_case: 2 giant_elephant_shrew; nocturnal_case: 2 giant_cloud_rat; nocturnal_case: 8 naked_mole_rat
- Z10 `world-of-birds` at (57, 43) facing north, house_bird, named "World of Birds": aviary_room: 3 andean_cock_of_the_rock; aviary_room: 2 nicobar_pigeon; aviary_room: 2 lettered_aracari; aviary_room: 4 white_throated_bee_eater; aviary_room: 2 maleo
- Z21 `world-of-darkness` at (42, 97) facing south, house_nocturnal, named "World of Darkness": nocturnal_case: 1 aye_aye; nocturnal_case: 1 slow_loris; nocturnal_case: 6 common_vampire_bat; nocturnal_case: 6 egyptian_fruit_bat; nocturnal_case: 1 sand_cat; nocturnal_case: 1 two_toed_sloth
- Z15 `world-of-reptiles` at (33, 78) facing west, house_reptile, named "World of Reptiles": terrarium: 1 green_anaconda; terrarium: 1 king_cobra; terrarium: 6 poison_dart_frog; terrarium: 2 fly_river_turtle; habitat_case: 2 eastern_hellbender; habitat_case: 2 blue_iguana
- Z9 `zoo-center` at (30, 55) facing east, house_reptile, named "Amazing Amphibians": terrarium: 2 komodo_dragon
- Z3 `sea-bird-aviary`: walk-through net pen, 3 kookaburra, a path through its centre

Footprints larger than the 3x3 house stay flat and bare: the layout has no scenery-only element yet.

## Moats (M26)

- `giraffe-yard`: water moat on its guest side, with a path along it
- `lions`: dry moat on its guest side, with a path along it
- `tiger-mountain`: dry moat on its guest side, with a path along it
- `zebra-yard`: water moat on its guest side, with a path along it

## Reserved, flat and path-connected, with no building

- Z6 `monkey-house` (37, 45, 40, 49): indoor house, closed in the real zoo
- Z25 `giraffe-house` (21, 105, 26, 109): giraffe house (indoor winter quarters); the yard is the Z25 giraffe pen
- Z32 `health-center` (13, 43, 18, 46): back of house: vet hospital
- Z32 `classrooms` (19, 43, 21, 47): back of house
- Z32 `admin-south` (10, 58, 14, 64): back of house
- Z32 `admin-west` (35, 33, 38, 37): back of house
- Z32 `admin-east` (43, 37, 45, 39): back of house
- Z18 `budgie-landing` (25, 89, 26, 91): walk-through aviary: budgerigars
- Z13 `bug-carousel` (26, 79, 27, 81): ride: Bug Carousel (rides have no declarative form yet, D-3708)
- Z17 `butterfly-garden` (31, 86, 35, 88): butterfly conservatory (seasonal)
- Z26 `nature-trek` (43, 119, 45, 122): kids' play trail
- Z30 `treetop` (71, 55, 74, 57): Treetop Adventure ropes course
- Z28 `monorail-station` (71, 65, 73, 66): Wild Asia Monorail station (the route is not published)

## Pens on slopes: foliage cut to the flat ground free for it (small scenery needs flat tiles)

- `river-hog-yard`: 4 planned, 0 placed
- `bison-range`: 8 planned, 3 placed

## Species still missing from the houses

- Z3 Aquatic Bird House: the Magellanic penguin (no object; the Humboldt penguin† is not in this house)
- Z10 World of Birds: the parrots (no object; the macaw† is not in this house)
- Z15 World of Reptiles: the Cuban crocodile (no object; the Nile crocodile† is not in this house)
- Z9 Amazing Amphibians: the Aldabra tortoise (giant_tortoise† is not in this house)
- Z24 Congo Gorilla Forest: the hall holds one gorilla; the outdoor yard holds the rest
- Z21 World of Darkness: the naked mole-rat is in the Mouse House (six displays a house); the nocturnal case would take it too


## Not modelled

- Z6 Monkey House, Z25 Carter Giraffe Building: houses kept as footprints (closed or indoor winter quarters only).
- Z11 Tiger Valley Pavilion (50, 59): no room between the Northern Ponds and the Tiger Mountain pen.
- Z31 Mitsubishi Riverwalk: it runs on the far bank of the Bronx River, outside the fence.
- Bridges: the river has no crossing, so the east bank and the Bronx River Gate are not in the park.
- The monorail route, rides and trees. Moats are on four pens only.
