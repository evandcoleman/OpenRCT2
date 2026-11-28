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

## Reserved, flat and path-connected, with no building

- Z5 `madagascar` (29, 40, 34, 47): indoor house: lemurs (HAVE ring-tailed lemur), Nile crocodile, fosa, sifaka
- Z6 `monkey-house` (37, 45, 40, 49): indoor house, closed in the real zoo
- Z10 `world-of-birds` (57, 43, 63, 49): two-floor indoor bird house; HAVE† scarlet macaw stands for the parrots
- Z3 `aquatic-bird-house` (28, 27, 30, 33): indoor bird house: Humboldt penguins (HAVE†), puffins, terns
- Z3 `sea-bird-aviary` (33, 26, 35, 30): walk-through aviary: kookaburra (HAVE), terns, ibis
- Z15 `world-of-reptiles` (33, 78, 38, 80): indoor terrarium hall: Cuban crocodile (HAVE† Nile crocodile), anaconda, cobra
- Z16 `mouse-house` (26, 82, 28, 87): indoor small-mammal house
- Z21 `world-of-darkness` (42, 96, 45, 99): nocturnal house: aye-aye, bats, sand cat
- Z27 `jungleworld` (51, 128, 60, 139): indoor jungle house: gibbons, langurs, tapir, gharial
- Z25 `giraffe-house` (21, 105, 26, 109): giraffe house (indoor winter quarters); the yard is the Z25 giraffe pen
- Z24 `gorilla-hall` (7, 95, 13, 104): indoor gorilla hall and trail; the outdoor yard is the Z24 gorilla pen
- Z9 `zoo-center` (28, 55, 32, 58): indoor house (ex Elephant House): Komodo dragon; the rhino yard is the Z9 pen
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

- `bison-range`: 8 planned, 3 placed

## Species we have that wait for a house (not placed: their zone is indoors)

- Z5 Madagascar!: ring-tailed lemur, Nile crocodile
- Z3 Aquatic Bird House and Sea Bird Aviary: Humboldt penguin (HAVE†), kookaburra, flamingo (placed in Z14)
- Z10 World of Birds: scarlet macaw (HAVE†)
- Z15 World of Reptiles: Cuban crocodile (HAVE† Nile crocodile)
- Z24 Congo Gorilla Forest: the indoor hall; the outdoor yard already holds the gorillas


## Not modelled

- Z11 Tiger Valley Pavilion (50, 59): no room between the Northern Ponds and the Tiger Mountain pen.
- Z31 Mitsubishi Riverwalk: it runs on the far bank of the Bronx River, outside the fence.
- Bridges: the river has no crossing, so the east bank and the Bronx River Gate are not in the park.
- Moats, the monorail route, rides and trees.
