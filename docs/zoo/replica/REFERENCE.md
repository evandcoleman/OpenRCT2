# Bronx Zoo replica — zone map reference

Research only (no code). Goal: recreate the Bronx Zoo (WCS, Bronx NY, ~265 acres / 107 ha) as a preloaded park. Pairs with [ROSTER.md](ROSTER.md).
Compiled 2026-11-27. Every block states its **confidence** (H = measured from a dataset, M = derived or cross-checked, L = guess) and **source**.

## 1. Grid and projection (H)

- North is up. 1 tile = 10 m. Grid 160 × 160, tile (0,0) is the top-left (NW) corner, x grows east, y grows south.
- Origin: `lat 40.8566, lon -73.8830` is tile (0,0). `x = (lon + 73.8830) / 0.0001186`, `y = (40.8566 − lat) / 0.00008983` (equirectangular, 10 m per step at lat 40.85°).
- The zoo outline (OSM `way/38839347`, tagged `tourism=zoo`) measures **108.4 ha**, matching the official ~107 ha. It spans **x 2–96, y 0–155**, so it is tall and narrow (about 940 m E–W by 1,540 m N–S inside the grid). It fits 160×160 at exactly 10 m/tile with no scaling. Columns 97–159 are spare: pad them with Bronx Park woodland or shift everything east by about 32 columns to centre it.
- Two places run past the grid: the Bronx River south of the 182nd Street dam (y > 160, outside the zoo) and a spike of the outline at the NW corner (the Fordham Rd / Southern Blvd corner, y 0–6).
- Raw per-feature tile boxes: [sources/osm-exhibit-tiles.tsv](sources/osm-exhibit-tiles.tsv). Whole-map raster: [sources/ascii-map.txt](sources/ascii-map.txt) (section 9).

## 2. Sources and method

| Source | What it gave | URL |
|---|---|---|
| OpenStreetMap via Overpass (queried with a generic User-Agent, contact bots@blackpaw.studio) | Zoo outline, ~15 named exhibit polygons or points, ~600 building footprints, ~350 footways, water, river, gates. **Exhibit polygons mostly do not exist**: the big outdoor exhibits (African Plains, Tiger Mountain, Wild Asia, Congo trail, Children's Zoo, Bison) are not mapped as areas, only their buildings and a few points. | https://overpass-api.de/api/interpreter, https://www.openstreetmap.org/way/38839347 |
| Official interactive map (map.bronxzoo.com) | Its public GraphQL feed has the map's 4 georeference points, ~50 labelled locations, and the exhibit → species parent list. The map art is a stylised Holiday Lights overlay rotated 90° (up = west). I fit an affine transform to the 4 points (residual < 0.3 tile) and checked it against OSM. | https://map.bronxzoo.com/ |
| Esri World Imagery (satellite) | Visual check of river, ponds, woods, open lawns. | https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer ; local copy [sources/esri-world-imagery-bronx-zoo.png](sources/esri-world-imagery-bronx-zoo.png) (bbox lon −73.8830…−73.8700, lat 40.8410…40.8566, 520×780 px) |
| USGS 3DEP 1 m bare-earth elevation (EPQS point service) | All elevations and water levels below. | https://epqs.nationalmap.gov/v1/json |
| bronxzoo.com exhibit pages | Species, seasons, indoor/outdoor hints. | https://bronxzoo.com/exhibits and `…/things-to-do/exhibits/<slug>` |
| Wikipedia "Bronx Zoo" | Spatial relations (Astor Court, Zoo Center, Bison Range, Lake Agassiz, Cope Lake), opening dates. | https://en.wikipedia.org/wiki/Bronx_Zoo |

Calibration check: the official-map fit puts World of Reptiles at tile (33.7, 78.6), and OSM's footprint is x33–39 y78–81. Fountain Circle fits at (42, 33) against OSM x42–47 y28–33. Gates agree within about 3 tiles, except the Bronx River Gate (official ≈ 8 tiles south of OSM; I use OSM).

Not verified: the Wild Asia paddock boundaries, the Dinosaur Safari and Pheasant Aviary sites. The official pages say the monorail "is arranged geographically" but publish no route, and the zoo's own map page did not render the exhibit list to a plain fetch. OSM maps the monorail line itself (M30, [osm-railway.geojson](sources/osm-railway.geojson); section 6).

### Committed OSM extract (M29, D-3781)

Fetched 2026-11-28 from Overpass (`out geom`, bbox S 40.8422 W -73.8830 N 40.8566 E -73.8640) by `tools/zoo-layout/fetch_osm.py`, UA `zoo-layout/1.0 (bots@blackpaw.studio)`. Overpass returned 502/504 on some queries, so the orchestrator re-ran each affected query by hand, one at a time, with a pause after each failure. The generator reads these files offline.

| File | Features |
|---|---|
| [osm-footways.geojson](sources/osm-footways.geojson) | 708 |
| [osm-water.geojson](sources/osm-water.geojson) | 31 |
| [osm-landuse.geojson](sources/osm-landuse.geojson) | 158 |
| [osm-exhibits.geojson](sources/osm-exhibits.geojson) | 18 (0 `zoo=enclosure`; 18 `barrier=fence\|wall` lines, all unnamed) |
| [osm-railway.geojson](sources/osm-railway.geojson) | 7, all `railway=monorail` (fetched 2026-11-29 for M30, same bbox and UA): main line ways 129147026 and 129147029 (named "Wild Asia Monorail"), bridges 129147027 and 129147028, sidings 232723897–99. No station node or platform is tagged. |

Data © OpenStreetMap contributors, licensed under the [Open Database License (ODbL) 1.0](https://www.openstreetmap.org/copyright). Derived layouts must credit OpenStreetMap and keep this notice.

## 3. Gates and entrances

| Gate | Tile (x, y) | Conf | Source / note |
|---|---|---|---|
| Fordham Road Gate (north; Rockefeller Fountain just inside) | (47, 18) | H | OSM node `Fordham Road Gate`. Fountain Circle at x42–47 y28–33 (OSM service loop) |
| Southern Boulevard Gate (west, "Gate C", most accessible) | (10, 56) | H | OSM node; official map label ≈ (7, 53) |
| Main ticketing / "Zoo Entrance" (customers only) | (19, 61) | H | OSM node plus 2 `Ticket Booth` buildings at x19–20 y61–62 |
| Main entrance door of the Astor Court / Children's Zoo block | (30, 47) | M | OSM `entrance=main` |
| Bronx River Gate (east, "Gate B", off Bronx River Pkwy exit 6) | (72, 40) | H | OSM; official map puts it about (70, 51). Eco-Restroom at ≈ (77, 36) |
| Bronx River parking lot | (83, 45) | M | official-map fit; entrance gate (88, 31), exit gate (90, 46) are OSM nodes |
| Asia Gate (south, "Gate A", beside JungleWorld) | (49, 135) | H | OSM node `Asia Gate`; Asia Plaza and café at its feet |
| Asia parking | (53, 115) | H | OSM parking aisles; official-map fit (53, 121) |
| Southern Blvd parking | (11, 80) | M | official-map fit only |
| Service gates (about 25 locked or `delivery=no` gates around the perimeter) | along the outline | H | OSM `barrier=gate`; ignore for visitors |

Replica v1 builds two of these as park entrances (D-3790): the Fordham Road Gate (47, 18), facing south, and the Asia Gate (49, 135), facing north into Asia Plaza. Each has a two-tile unowned approach outside it, where guests spawn (`tools/zoo-layout/replica/tables.py` `GATES`). The Asia Gate puts guests beside the monorail station; with only the Fordham Road Gate, the first guest reached the station on day 27. No other path runs on or beside an approach, so the OSM footway that ran south past the Asia Gate (x 48) is cut there.

## 4. Zones and exhibits

Tile boxes are `x0–x1, y0–y1`. "OSM bld" = a building footprint in OSM (H). A box marked *guess* is my estimate of a pen or paddock that OSM does not map. Species lists come from official pages and the map's parent list; see ROSTER.md for the full roster and what we have.

| # | Zone / exhibit | Tile box | In/out | Kind | Key species | Terrain | Conf · basis |
|---|---|---|---|---|---|---|---|
| 1 | Fountain Circle + Fordham approach | x41–48, y17–34 | out | services / plaza | none | gentle slope, ~16 m | H · OSM loop; gate (47,18) |
| 2 | Cope Lake (NW pond near Fordham Rd × Southern Blvd) | x25–38, y20–27 | out | water | waterfowl | ~15–17 m, pond | **L** · satellite plus Wikipedia text; not in OSM |
| 3 | Aquatic Bird House + Sea Bird Aviary | house x28–31 y27–34; aviary x33–36 y26–31 | house in; aviary out | indoor house + **walk-through aviary** | Humboldt/Magellanic and little blue penguins, tufted puffin, Inca tern, spoonbill, scarlet ibis, kookaburra, flamingo | pond beside it at ~16–19 m | H · OSM bld |
| 4 | Sea Lion Pool (Astor Court core) | around (39, 40), x34–44 y36–46 | out | water pool, viewing | California sea lion | flat court ~18 m | M · OSM sea-lion node; pool extent guess |
| 5 | Astor Court / Madagascar! (former Lion House, 1903) | x29–35, y40–48 | in | indoor house | ring-tailed, collared and red-ruffed lemurs, Coquerel's sifaka, fosa, Nile crocodile, radiated tortoise, panther chameleon | flat | H · OSM bld |
| 6 | Monkey House (closed, near Fordham) | x37–41, y45–50 | in | indoor house (closed) | none now | flat | H · OSM bld; Wikipedia says the old capuchin cages are behind it |
| 7 | Birds of Prey | x23–28, y37–41 (cages) | out | aviary (cages) | bald eagle, snowy owl, Andean condor, king and turkey vulture, golden eagle | flat ~20 m | H · OSM bld; small pond nearby |
| 8 | Children's Zoo + Farmyard | x14–28, y46–68 (guess); Farmyard ≈ (24, 47) | out | petting / mixed pens | prairie dog, giant anteater, sloth, fennec fox, squirrel monkey, coatimundi, small-clawed otter, goats, sheep, donkey, zebu | ridge ~20–23 m | M · official-map label, OSM gift shop (24,54); extent guess |
| 9 | Zoo Center (former Elephant House, 1908) | x27–33, y55–59 | in | indoor house + rhino yard | Aldabra tortoise, Komodo dragon, white rhino ("rhino path" restroom ≈ (30, 67)) | ~20 m | H · OSM bld (tagged "Amazing Amphibians") matches the official-map fit (29, 58) |
| 10 | World of Birds | x57–64, y43–50 | in | indoor house, 2 floors | cock-of-the-rock, Nicobar pigeon, lettered aracari, bee-eaters, maleo, hornbills | river-valley edge ~14 m | H · OSM bld |
| 11 | Tiger Mountain | ≈ x44–58, y55–72 (guess); pavilion x50–51 y59–62 | out | pen (large, viewing glass) | Amur and Malayan tiger; Père David's deer herd faces its entrance | rocky slope, ~13–16 m | M · OSM pavilion; extent guess |
| 12 | Northern Ponds + Pheasant Aviary | ponds x46–50, y53–77 (OSM chain); aviary site unknown | out | water | waterfowl, white-naped and grey crowned cranes, pheasants | ponds at ~15 m, chained by streams | H (ponds) · L (aviary) |
| 13 | Dining / retail axis (Dancing Crane Café, Bronx Zoo Store, Bug Carousel) | café x18–23 y73–79; store x23–27 y69–73; carousel x26–28 y79–82 | mixed | services | none (Bug Carousel is a ride) | flat | H · OSM |
| 14 | Flamingo pond | x16–22, y79–88 | out | water (shallow) | American and Chilean flamingo | ~20–25 m | H · OSM polygon |
| 15 | World of Reptiles | x33–39, y78–81 | in | indoor house (long terrarium hall) | Cuban crocodile, anaconda, king cobra, blue iguana, Fly River turtle, hellbender, poison dart frogs, alligator, Kihansi spray toad | ~19 m | H · OSM bld |
| 16 | Mouse House | x26–29, y82–88 | in | indoor small-mammal house | giant elephant shrew, giant cloud rat, chinchilla, degu, mole rats | ~20 m | H · OSM bld |
| 17 | Butterfly Garden (seasonal Apr–Oct, ex-Great Ape House site) | x31–35, y86–88 | in/out | **butterfly conservatory** (greenhouse + meadow) | monarch, zebra longwing, luna moth, malachite; koi, red-footed tortoise, finches | ~20 m | H · OSM bld |
| 18 | Budgie Landing (paid, since 2023) | x25–27, y89–92 | in/out | **walk-through aviary** | budgerigar | ~21 m | H · OSM bld |
| 19 | Gelada Reserve (OSM mislabels "Baboons") | x32–40, y88–100 | out | cliff-and-grass pen | gelada, Nubian ibex, rock hyrax | grass bowl, ~17–21 m | H · OSM grassland polygon |
| 20 | Somba Village (outdoor dining) | x34–40, y98–103 | out | services | none | ~20 m | H · OSM pedestrian area |
| 21 | World of Darkness (reopened 12 Jul 2025) | x42–46, y96–100 | in | **nocturnal house** | aye-aye, slow loris, vampire and fruit bats, blood python, sand cat, naked mole rat, sloth | ~19 m | H · OSM bld |
| 22 | Big Bears + Dholes (ex-polar-bear rock, dholes added 2019) | bears x43–48 y84–90; dholes x48–50 y82–84 | out | rock pen | brown/grizzly bear, dhole | rock outcrop, ~21 m | H · OSM rock polygons |
| 23 | Himalayan Highlands (1986) | x50–58, y82–92 (guess); core OSM x51–54 y85–88 | out | rock/forest pens | snow leopard, red panda, white-naped crane | steep wooded slope, ~12–20 m | M · OSM points; extent guess |
| 24 | Congo Gorilla Forest (6.5 acres, 1999) | x4–22, y85–110 (guess); OSM bld x7–14 y95–105 and x16–17 y94–95 | in (house) + out (trail) | immersive trail + indoor gorilla hall | western lowland gorilla, okapi, mandrill, red river hog, hornbills | high plateau ~22–25 m, steep hill, stream | M · OSM bld, "Edge of the Forest" node (15, 92); trail extent guess |
| 25 | African Plains (1941) incl. Carter Giraffe Building | x15–52, y100–125 (guess); giraffe house x21–27 y105–110; lions (45, 109); nyala (46, 113); wild dogs (20, 103) | out + house | **moat/ditch plains** (cage-free) | lion, giraffe, Grevy's zebra, nyala, ostrich, painted dog, spotted hyena, slender-horned gazelle, grey crowned crane; aardvark and dwarf mongoose indoors | open lawn, slopes ~15–22 m | M · OSM points; extent guess |
| 26 | Nature Trek (SW corner of old Plains) | ≈ x43–45, y118–127 | out | kids' play trail | none | ~15 m | H · OSM bld and node, which disagree by ~9 tiles |
| 27 | JungleWorld (1985) | x51–60, y128–140 | in | indoor house (jungle, water, bats) | white-cheeked gibbon, ebony and silvered langurs, Malayan tapir, Indian gharial, Matschie's tree kangaroo, Rodrigues bats, otters | valley floor ~9–12 m | H · OSM bld |
| 28 | Wild Asia (38 acres, 1977) + Monorail (seasonal May–Oct) | ≈ x55–84, y49–140 (guess); monorail line x56–95, y72–156 (OSM) | out | **big paddocks viewed from a ride** | one-horned rhino, Przewalski's horse, gaur, babirusa, markhor, tufted deer, red panda; the zoo's last Asian elephant (see note) | wooded valley west and north of the river bend, ~7–16 m | **L** · size from official pages; layout from satellite plus Jungleworld Road (x48–71, y49–140). Monorail line **H** · OSM; replica route **L** (section 6, Monorail route) |
| 29 | Bison Range (1899) | ≈ x56–86, y22–50 (guess) | out | large paddock | American bison | NE corner, river terraces ~7–14 m | **L** · Wikipedia "northeast corner"; satellite |
| 30 | Treetop Adventure | (73, 56) | out | ropes course | none | ~13 m | H · OSM node |
| 31 | Mitsubishi Riverwalk | x71–82, y24–34 | out | trail on opposite bank | none | river terrace | H · OSM way |
| 32 | Wildlife Health Center + admin + classrooms | health x13–19 y43–47; classrooms x19–22 y43–48; admin x10–15 y58–65, x35–39 y33–38, x43–46 y37–40 | in | back-of-house | none | ~21–23 m | H · OSM bld |

Note on elephants: a May 2026 news report says Happy died and Patty is now the only elephant, and that she will be the last ([Gothamist via search, May 2026](https://tollbit.gothamist.com/news/bronx-zoo-considers-moving-its-last-elephant-to-sanctuary)). I did not open that report myself. The official monorail page still lists elephants and rhinos. Decision for the replica: elephants are optional.

Closed or lost: Skyfari, Rare Animal Range and the 4-D Theater (OSM building at x28–30 y93–95) are closed, per Wikipedia.

## 5. Water

Water levels are the 1 m DEM surface in metres above sea level, and "relative" is metres above the river's flat middle reach (7.0 m = 0). The DEM is bare-earth lidar, so a value over open water is a surface estimate (±1 m) (M).

**Bronx River centreline** (OSM `waterway=river`, H; flows north → south through the zoo; the mid-reach is a ~15–25 m wide channel in a wooded valley):

`(50,1) → (51,7) → (54,20) → (58,27) → (63,31) → (64,31)` [upper river and Lake Agassiz reach, above the dams]
`→ twin dams (weirs) at (66–67, 30–32) and (69–70, 26–27)` [OSM `Bronx Zoo Twin Dams`, ~130 years obsolete; a second channel loops around them]
`→ (69,30) → (71,34) → (76,45) → (80,59) → (79,83) → (74,99) → (64,128) → (55,146)` [mid-reach]
`→ 182nd Street Dam at (52–55, 146–147)` → continues `(52,153) → (41,181)` (south of the grid).

| Reach | Surface (m) | Relative | Conf · source |
|---|---|---|---|
| Upper river at (58,27) and (64,31), above twin dams | 10.1–10.2 | **+3** | M · 3DEP |
| Below twin dams, (71,34) down to (64,128) | 7.0–7.2 | **0** | M · 3DEP, flat to ±0.2 m over ~100 tiles |
| (55,145), just above 182nd St Dam | 7.7 | +1 (pooled) | M · 3DEP |
| Below 182nd St Dam, (52,153) | 2.3 | **−5** | M · 3DEP; a ~5 m drop at the dam |

River banks sit 5–15 m above the water in the mid-reach (valley walls), e.g. ground 11.1 m at (88,81) and 14.8 m at (75,121). The river is the lowest ground in the zoo.

**Still water** (tile bbox; surface height from 3DEP; relative to the river mid-reach):

| Water | Tile bbox | Surface (m) | Relative | Conf · source |
|---|---|---|---|---|
| Lake Agassiz (river widening above the twin dams; ~3 acres lost to the bison range in 1971, originally ~6 acres) | x52–68, y20–32 | ~10 | +3 | **L** · Wikipedia text; extent from satellite; not mapped in OSM |
| Cope Lake (NW corner, near Fordham × Southern Blvd; once an ice-harvest pond) | x25–38, y20–27 | ~15–17 | +8..+10 | **L** · Wikipedia; satellite dark patch; not in OSM |
| Flamingo pond | x16–22, y79–88 | ~20 | +13 | H · OSM `natural=water` (24 tiles²) |
| Northern Ponds (3 ponds chained by streams and culverts) | x46–50, y53–77 | ~14–15 | +7.5 | H · OSM `water=pond` (stream tags show the chain flows N → S into the river) |
| Pond by Aquatic Bird House | x30–32, y31–34 | ~16 | +9 | H · OSM |
| Pond east of Madagascar! | x37–41, y40–42 | ~18–20 | +11..+13 | H · OSM |
| Small ponds near Tiger Mountain, Gelada, Bears | x46–49 y53–59; x44–46 y110–112; x32–34 y111–112 | 14–20 | n/a | H · OSM (each < 8 tiles²) |
| Stream from Gelada to Northern Ponds | (32,95) → (38,80) → (49,77) → (48,61) | falling ~4 m | | H · OSM streams |

Seasonal/engineered features not worth modelling: sea lion pool, penguin and otter pools (use pen pools).

## 6. Path network

Main visitor paths as tile polylines, taken from the longest OSM footways (Douglas–Peucker simplified, 2.5-tile tolerance), H for geometry, M for "this is the main route" (my judgement). Zoo Center Path is OSM-tagged 15 m wide (≈ 1.5 tiles); the rest are ~3–6 m, so draw them 1 tile wide.

| Path | Polyline | Role |
|---|---|---|
| Fordham approach | (47,18) → Fountain Circle ring x42–47 y28–33 → (47,36) | entry axis from the north gate |
| West perimeter loop | (8,49) → (16,51) → (23,63) → (4,94) → (6,99) | Southern Blvd Gate → Congo Gorilla Forest (OSM way 322784402) |
| Zoo Center Path (15 m) | (26,64) → (30,83) → (27,95) → (34,101) → (40,99) and (29,58) → (22,72) → (37,82) | the wide central promenade through Children's Zoo, café, reptiles to Gelada/Somba |
| Fountain → Tiger spine | (55,39) → (47,61) → (44,66) → (48,81) → (55,89) → (48,126) | long N–S central path, Tiger Mountain → Big Bears → Himalayan Highlands → Asia Gate |
| Africa loop | (48,126) → (45,134) → (36,121) → (17,106) → (20,96) → (14,88) → (24,73) | around African Plains and up the west side past Congo (OSM way 1133176495, 92 tiles) |
| Bear connector | (60,106) → (40,100) → (40,83) and (47,121) → (48,109) → (39,100) | crosses Plains to Somba/Gelada |
| Astor Court links | (26,64) → (25,56) → (30,47) and (35,54) → (44,63) | Zoo Center ↔ Astor Court ↔ Tiger |
| River gate approach | (54,43) → (60,41) → (63,33) → (69,35); (73,43) → (66,34) → (59,38) | Bronx River Gate ↔ Fountain Circle |
| East service / Wild Asia road | (72,49) → (74,59) → (70,68) → (69,95); "Jungleworld Road" (private, service) x48–71, y49–140 | Wild Asia track corridor; the monorail rides alongside |
| Riverwalk (outside the fence) | (82,34) → (73,29) → (72,24) | Mitsubishi Riverwalk |

Elsewhere: ~350 short footways in OSM (see section 9 raster); `Bryant Avenue` x26–38 y139–149 is a city street outside the zoo.

### Monorail route (M30, D-3786)

OSM draws the Wild Asia Monorail as one loop (osm-railway.geojson). Way 129147026 runs from (71, 96) west to (64, 97), then south along the Bronx River's west bank at x 61–64 to y 131. Two bridges carry it over the river (129147027 at (61, 130)–(64, 133), 129147028 at (71, 96)–(77, 97)), and way 129147029 closes the loop round the east bank (x 56–95, y 72–156). Sidings 232723897–99 sit at x 69–81, y 146–153. OSM tags no station.

The replica keeps the west-bank part only. Its river is 3 to 6 tiles wide through Wild Asia, with no one-tile span, and a straight over two or more wet tiles needs a support in the water (D-3787). So the loop never crosses the river. The track planner lays straight runs and three-tile quarter turns only, so curves are squared off.

| Part | Replica tiles | Confidence |
|---|---|---|
| East leg | x 62, y 77–126, following way 129147026 snapped to one column | H · OSM |
| Station | six tiles (55, 118)–(55, 123), entrance (54, 119) and exit (54, 122) onto the Asia Gate spine at x 53 | M · the zoo's map lists the monorail at Asia Plaza; OSM tags no station |
| Northern turn over the elephants, return leg at x 59 (y 77–110), connector at y 110, x 55 into the station, the turn at (55–62, 126) | as listed | **L** · a guess that closes the loop on the west bank |

The loop is 112 route tiles (`tools/zoo-layout/replica/tables.py` `MONORAIL`). Seasonality (May–October) is not modelled (D-3788); see `data/zoo/replica/bronx-v1.todo.md`.

## 7. Elevation sketch

Source: USGS 3DEP 1 m bare-earth DEM, point queries at cell centres (H for each sample, M for the interpolation). The grid is **8 columns × 8 rows**; each cell is 12 tiles wide × 20 tiles tall; the cell centre is at x = 6 + 12 i, y = 10 + 20 j. Raw data: [sources/elevation-8x8.json](sources/elevation-8x8.json). Values are metres above sea level.

```
        x=6   x=18  x=30  x=42  x=54  x=66  x=78  x=90
y=10   27.0  24.2  15.1  16.5  11.2  17.8  16.6  20.3
y=30   23.2  21.2  16.1  16.2  11.1  10.8  15.3  11.0
y=50   23.2  19.8  20.8  15.9  19.9  23.6   7.2  13.9
y=70   25.7  23.6  21.3  20.7  24.9  16.8   7.3  14.6
y=90   25.6  20.0  25.1  21.8  15.0  13.8   6.9  14.3
y=110  23.4  24.7  17.5  17.5  11.0   9.9  15.1  18.5
y=130  22.8  24.2  21.0  16.2  12.6   9.2  26.0  18.8
y=150  19.3  15.4  14.0  10.1   2.7   8.7   8.8  16.6
```

Reading it:
- **West plateau** x ≤ 30, y 30–140 is the high ground at 20–26 m (Congo, Children's Zoo, reptile/house axis, Southern Blvd side).
- **River valley** is the low spine: it runs from (54,20) at ~10 m down through (80,59–99) at ~7 m and swings back SW to the dam; the south end (x 54, y 150) reads 2.7 m below the dam (and is outside the zoo).
- **Central ridge** around (54–42, 70–90) at 21–25 m separates Tiger Mountain / Himalayan Highlands from the river.
- East of the river the land is 13–20 m (Wild Asia plateau and parkway embankment). The 26.0 at (78,130) is probably an embankment or the zoo's SE service area; treat as an outlier (L).
- Total relief inside the zoo is ~23 m (7 m river to ~27 m NW corner), so about 2 m of rise per 100 tiles of walk, with 10 m valley walls beside the river. Vertical exaggeration will be needed in the game.
- A full-resolution heightmap can be generated later for the M25 PNG heightmap input by sampling 3DEP on a 160×160 grid (25,600 point queries, or the 3DEP WCS raster).

## 8. Confidence summary

| Block | Confidence |
|---|---|
| Grid, outline, gates | **High** (OSM-measured; outline area matches the official figure) |
| Indoor house footprints (about 18 buildings) | **High** |
| Outdoor exhibit pens and paddocks (African Plains, Tiger Mountain, Wild Asia, Bison, Children's Zoo, Congo trail, Himalayan) | **Low–Medium**: point positions are measured, the extents are my estimates |
| Bronx River, ponds with OSM polygons | **High** |
| Lake Agassiz, Cope Lake | **Low** (named in Wikipedia, not mapped; extents estimated from one satellite image) |
| Main path network | **High** geometry, **Medium** on which paths are "main" |
| Elevation and water levels | **High** per sample, **Medium** as an 8×8 interpolation |
| Monorail route | **High** for the OSM line; **Low** for the replica's west-bank loop (section 6) |

## 9. Raster of the OSM data (for orientation)

One character is 1 tile wide by 2 tiles tall. Columns count tiles (x); the left number is the row's first y. Legend: `░` outside the zoo outline, `#` building, `~` river, stream or pond, `.` footway, `,` service road, `^` bare rock, `"` grassland polygon, `G` named gate. It is for orientation, not for tracing; pens and the monorail (osm-railway.geojson, drawn after the raster was made) are blank. The raster is in [sources/ascii-map.txt](sources/ascii-map.txt) (10 KB, kept out of this page so the tables stay readable).
