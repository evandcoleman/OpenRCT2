# Replica v1: what is still guessed or not built

Written by `tools/zoo-layout/make_replica.py`. Zone numbers are REFERENCE.md section 4. Replaces the v0 list: M29 moved the paths, water and outlines onto OSM and added bridges, trees and footprints.

## Outlines (all guessed, marked L in REFERENCE)

OSM maps no exhibit outlines at the Bronx Zoo (0 `zoo=enclosure` ways). Each outlined zone is its REFERENCE guess box scaled to the published acreage (40.5 tiles an acre; Bison Range ~800 tiles). Tiles are what the pens hold now.

- Z8 Children's Zoo: 211 pen tiles for a target of 308 (69%), 4 pens (otter-pool, farmyard, anteater-yard, sloth-monkey-yard)
- Z11 Tiger Mountain: 161 pen tiles for a target of 238 (68%), 2 pens (tiger-mountain, pere-davids-deer)
- Z19 Gelada Reserve: 76 pen tiles for a target of 96 (79%), 1 pens (gelada-reserve)
- Z22 Big Bears: 48 pen tiles for a target of 35 (137%), 2 pens (big-bears, dholes)
- Z23 Himalayan Highlands: 85 pen tiles for a target of 80 (106%), 2 pens (snow-leopard, red-panda)
- Z24 Congo Gorilla Forest: 240 pen tiles for a target of 263 (91%), 4 pens (gorilla-yard, mandrill-yard, okapi-yard, river-hog-yard)
- Z25 African Plains: 891 pen tiles for a target of 925 (96%), 6 pens (wild-dogs, hyena, lions, nyala, giraffe-yard, zebra-yard); gave up 35 tiles to a smaller zone
- Z28 Wild Asia: 1437 pen tiles for a target of 1539 (93%), 5 pens (wild-asia-elephants, wild-asia-rhino, wild-asia-horse-gaur, wild-asia-1, wild-asia-2)
- Z29 Bison Range: 730 pen tiles for a target of 800 (91%), 3 pens (bison-range, bison-range-1, bison-range-2)

### How overlapping boxes were resolved

Zone boxes overlap (African Plains and Congo, Wild Asia with Tiger Mountain, Himalayan Highlands and Bison Range). The smaller zone keeps a contested tile (zones are taken by ascending target tiles, ties by zone number); the larger zone gives it up and grows outward over free ground nearest its centre until it is back at its target. Pens never touch (one tile apart), stay clear of paths by a tile, and stay two tiles off the water.

Wild Asia and Bison Range land east of about x=84 (up to the zoo box edge at x=96) because of this regrowth to their acreage, not because the guess boxes reach there: their boxes end near the Bronx River, and the rest of each zone's target was grown over free ground. That east part is a guess with no source.

### Pens that were split or added

- `bison-range-1` (Z29): empty fenced pen, 558 tiles: the part of Bison Range no v0 pen reaches
- `bison-range-2` (Z29): empty fenced pen, 112 tiles: the part of Bison Range no v0 pen reaches
- `wild-asia-1` (Z28): empty fenced pen, 885 tiles: the part of Wild Asia no v0 pen reaches
- `wild-asia-2` (Z28): empty fenced pen, 102 tiles: the part of Wild Asia no v0 pen reaches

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

- Z3 `aquatic-bird-house` at (28, 27) facing north, house_bird, named "Aquatic Bird House": habitat_case: 6 tufted_puffin; habitat_case: 4 inca_tern; aviary_room: 3 scarlet_ibis; aviary_room: 2 roseate_spoonbill
- Z24 `gorilla-hall` at (8, 99) facing west, house_jungle, named "Congo Gorilla Forest": habitat_case: 1 gorilla
- Z27 `jungleworld` at (52, 129) facing west, house_jungle, named "JungleWorld": terrarium: 2 white_cheeked_gibbon; terrarium: 2 ebony_langur; terrarium: 1 malayan_tapir; terrarium: 1 indian_gharial; terrarium: 1 matschies_tree_kangaroo; aviary_room: 6 rodrigues_fruit_bat
- Z5 `madagascar` at (31, 44) facing south, house_jungle, named "Madagascar!": habitat_case: 3 ring_tailed_lemur + 2 red_ruffed_lemur; habitat_case: 2 coquerels_sifaka; terrarium: 1 fosa; terrarium: 2 radiated_tortoise; terrarium: 1 panther_chameleon; terrarium: 1 nile_crocodile
- Z16 `mouse-house` at (26, 82) facing west, house_small_mammal, named "Mouse House": habitat_case: 4 chinchilla; habitat_case: 2 giant_elephant_shrew; nocturnal_case: 2 giant_cloud_rat; nocturnal_case: 8 naked_mole_rat
- Z10 `world-of-birds` at (57, 43) facing west, house_bird, named "World of Birds": aviary_room: 3 andean_cock_of_the_rock; aviary_room: 2 nicobar_pigeon; aviary_room: 2 lettered_aracari; aviary_room: 4 white_throated_bee_eater; aviary_room: 2 maleo
- Z21 `world-of-darkness` at (42, 97) facing east, house_nocturnal, named "World of Darkness": nocturnal_case: 1 aye_aye; nocturnal_case: 1 slow_loris; nocturnal_case: 6 common_vampire_bat; nocturnal_case: 6 egyptian_fruit_bat; nocturnal_case: 1 sand_cat; nocturnal_case: 1 two_toed_sloth
- Z15 `world-of-reptiles` at (36, 78) facing east, house_reptile, named "World of Reptiles": terrarium: 1 green_anaconda; terrarium: 1 king_cobra; terrarium: 6 poison_dart_frog; terrarium: 2 fly_river_turtle; habitat_case: 2 eastern_hellbender; habitat_case: 2 blue_iguana
- Z9 `zoo-center` at (28, 56) facing north, house_reptile, named "Amazing Amphibians": terrarium: 2 komodo_dragon

## Queue lines (D-3794)

An RCT2 ride without a queue holds one waiting guest, and a guest turned away hides the ride, so a house on a bare path got under one visitor a day. Every house opens onto a queue line, as every RCT2 park builds one: a 3 to 8 tile queue from the entrance front to the walking network. It is a dead end (it touches walking path only at its join and beside the exit front), so wandering guests keep to the walking paths. The exit joins the network by its own path.

- `aquatic-bird-house`: 8 queue tiles from (28, 25) to (28, 18), joining at (28, 17)
- `gorilla-hall`: 4 queue tiles from (6, 101) to (4, 100), joining at (4, 99)
- `jungleworld`: 4 queue tiles from (50, 131) to (47, 131), joining at (46, 131)
- `madagascar`: 4 queue tiles from (33, 48) to (35, 49), joining at (36, 49)
- `mouse-house`: 4 queue tiles from (24, 84) to (23, 86), joining at (23, 87)
- `world-of-birds`: 4 queue tiles from (55, 45) to (52, 45), joining at (51, 45)
- `world-of-darkness`: 4 queue tiles from (46, 97) to (47, 99), joining at (46, 99)
- `world-of-reptiles`: 7 queue tiles from (40, 78) to (43, 81), joining at (43, 82)
- `zoo-center`: 4 queue tiles from (28, 54) to (30, 53), joining at (30, 54)
- Z3 `sea-bird-aviary`: walk-through net pen, 3 kookaburra, a path through its centre

## Footprints (M29: large scenery on the reserved flat pads, limestone and brick pieces)

21 reserved footprints are filled with palette pieces and walled; a reserved box that the water margin cut (Jungle World) keeps the largest clear rect.

## Moats (M26)

- `lions`: dry moat on its guest side, with a path along it
- `tiger-mountain`: dry moat on its guest side, with a path along it
- `zebra-yard`: water moat on its guest side, with a path along it

## Placed as plain footprints (no room)

- `giraffe-yard`: no side has room for a moat and a view path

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

## Bridges (M29)

- Northern Pond, upper crossing at 47,56: deck (45, 56) to (51, 56), height 24, over 1 wet tiles at level 20; OSM footway crossing, straightened
- Bronx River below the dams crossing at 76,43: deck (72, 41) to (79, 41), height 14, over 1 wet tiles at level 10; OSM footway crossing, straightened
- Wild Asia approach: deck (77, 61) to (84, 61), height 14, over 2 wet tiles at level 10; hand-placed (not in OSM)

OSM has one footway over the Bronx River (the Bronx River Gate approach). The Wild Asia approach deck is hand placed: REFERENCE section 6 puts the Wild Asia road on the river's east side, OSM draws no crossing, and the far bank carries a short loop so the deck lands on a path. The northern ponds are water (M29b), so the footway that crossed the upper one is a short deck.

The OSM river is 1 to 2 tiles wide, so where it runs along the tile diagonal it rasterises to a one-tile staircase that reads as a chain of puddles. Each diagonal step is widened to a 2x2 block (water.widen_diagonals), any corner-only join left is closed on the lower ground, and lone wet tiles are dropped. Added water keeps clear of the pens, reserved footprints, other water bodies (the shore rings need the room) and, for the widening, the OSM footways.

## Park entrances (D-3790)

- Fordham Road Gate: entrance at (47, 18) facing south (H, the OSM gate node, REFERENCE section 3); guests spawn at (47, 16) on an unowned two-tile approach and walk in.
- Asia Gate: entrance at (49, 135) facing north (H, the OSM gate node, REFERENCE section 3); guests spawn at (49, 137) on an unowned two-tile approach and walk in.
- The approaches are a stand-in for the street outside: the park owns the whole map, so a spawn stands two tiles outside its gate, not on the map edge. No other path runs on or beside an approach, so the OSM footway that ran south past the Asia Gate is cut there and the paths south of it join the network further west.
- The other gates (Southern Boulevard, Bronx River) are not built. Gate placement still measures walks from the Fordham Road Gate.

## Wild Asia Monorail (M30)

- One rct2.ride.mono1 loop, open all year at no charge: 112 route tiles, 100 pieces (21 slope pieces), 118 tiles under the track, highest base z 34. It passes over `wild-asia-elephants`, `wild-asia-horse-gaur`, `wild-asia-rhino`.
- Station: six tiles (55, 118) to (55, 123) at z 18, by Asia Plaza on the Asia Gate path; entrance (54, 119), exit (54, 122), both opening west onto that path.
- Route (L, REFERENCE section 6): OSM maps the line (ways 129147026 and 129147029, osm-railway.geojson). The east leg along x 62 follows it (H); the station is placed from the zoo map (M); the turns, the x 59 return leg and the connector at y 110 are a guess (L). The track planner lays straight runs and three-tile quarter turns only, so the real line's curves are squared off.
- The Bronx River: the real line crosses it twice on bridges (OSM 129147027, 129147028). The replica river is three to six tiles wide through Wild Asia, with no one-tile span to bridge, so the loop keeps to the west bank.
- Seasonality (D-3788): the real monorail runs May to October only; the replica's runs all year.
- Pens do not grow onto the station or its approaches (14 route tiles each side, where the track is low); elsewhere the track runs over the pens with the 16-unit headroom, and no foliage or scatter stands under it.

### Follow-ups (seen in the sim, D-3791; not fixed)

- Guests never choose the monorail as a destination: `guestHeadingToRideId` stays 0 for it (traced to day 15, seed 1). The first riders get on because they walk past its entrance.
- The park opens with 300 guests on its paths (D-3792, `startingGuests`, placed by the layout seed). New guests still arrive at only about 4 to 5 a day across both gates: the game's per-tick ceiling, whatever the rating. The start is the replica's crowd, not growth.

## Pens on slopes: habitat foliage cut to the flat ground free for it (the pen's own scatter covers the slopes)

- `river-hog-yard`: 4 planned, 2 placed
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
- Rides other than the Wild Asia Monorail (the Bug Carousel, REFERENCE row 13). Moats are on four pens only. Small OSM ponds (flamingos, sea lions, Fountain Circle) are not water bodies: their pens keep their own pools.
