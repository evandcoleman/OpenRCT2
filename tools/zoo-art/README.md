# zoo-art: Blender to open JSON objects

Procedural placeholder art (capybara, zookeeper, wooden fence) rendered to the game's projection and
packaged as repo-committed open objects under `data/zoo/objects/<id>/` (`object.json` + `images/*.png`,
no `$RCT2` or `$G1` references). Design: `docs/zoo/PLAN.md` section 5, D-115, D-116 and D-2xx entries.

Requirements: Blender (`/Applications/Blender.app`, override with `BLENDER=`) and `python3`. No Pillow:
PNG I/O is stdlib (`zoo_common.py`).

## One command

```sh
tools/zoo-art/make_all.sh                # calibrate, build .blend, render, package, verify, contact sheet
REBUILD=1 tools/zoo-art/make_all.sh      # also rebuild .blend files (after editing models/*.py; blend bytes are not reproducible, so otherwise committed ones are reused)
SKIP_BUILD=1 tools/zoo-art/make_all.sh   # never build .blend files
```

Verification only (after a render):

```sh
python3 -I tools/zoo-art/verify_sprites.py --calibrate                       # 1-tile cube vs analytic projection
python3 -I tools/zoo-art/verify_sprites.py --objects data/zoo/objects build/zoo-art/*/manifest.json
grep -r --include='*.json' '"\$' data/zoo/objects                            # must print nothing
```

On a loaded host wrap the batch: `heavy tools/zoo-art/make_all.sh` (about 7 s unloaded). Output is
deterministic: a second run leaves `git status` clean.

## Files

| File | Role |
|---|---|
| `models/<asset>.py` | `build()` creates the model in game units (1 unit = 1 px high, 32 = 1 tile). `pose(objs, anim, frame, frames)` poses it. |
| `build_models.py` | Writes `art/zoo/<asset>.blend` (`Blender -b -P`). |
| `render_sprites.py` | Fixed ortho camera, Workbench engine (hard alpha edge, no AA), footprint-marker pass, `manifest.json` with analytic geometry ground truth. `--calibrate` renders the cube. |
| `verify_sprites.py` | Absolute checks; exit 1 on failure. |
| `package_parkobj.py` | Crops to the opaque bbox, quantises to the game palette, writes `x`/`y` offsets and `object.json`; `--zip` makes a `.parkobj`. |
| `zoo_palette.py` | Parses `StandardPalette` from `src/openrct2/drawing/ImageImporter.h` and snaps opaque pixels to its "normal" (non-special, non-remap) entries. |
| `export_sprite_truth.py` | Writes per-image geometry ground truth (bbox, projected ground contacts) to `test/tests/testdata/zoo/sprite-truth/<id>.json` for the in-engine anchor test. |
| `contact_sheet.py` | Draws each packaged frame at anchor + offset over the footprint diamond into `docs/zoo/screenshots/art-contact-sheet.png`. |
| `art/zoo/<asset>.sprite.json`, `.object.json` | Render spec (animations, frame counts, optional `modelScale`, optional `juvenile: {modelScale}` for animals) and object template. |

## Conventions (verified in source)

- Projection: `screen = (y - x, ((x + y) >> 1) - z)`, `Viewport.cpp:1919` (`Translate3DTo2DWithZ`).
  Camera: ortho, elevation 30 deg, azimuth 135 deg (view direction (-1,-1)), model Z scaled by
  sqrt(2/3), `ortho_scale = W*sqrt(2)/64`. Renders are 128x128 and the anchor world point projects to the
  corner of pixel (64,64).
- Size: the camera never changes (it is the game projection). An asset is sized by `modelScale` in its
  `.sprite.json`: a number scales the model root uniformly, `[sx, sy, sz]` per axis (walls use `[1, 1, sz]` so the
  panel still spans the tile edge). Feet stay on z=0 and the `.blend` keeps its authored size. Scales are D-1601 to
  D-1602 (guest = 18 px).
- Directions: sprite index `d` shows the entity facing engine direction `d` (0 = -x, 1 = +y, 2 = +x,
  3 = -y). The model yaws by -90 deg * d while the camera stays fixed. The engine adds the viewport
  rotation to the facing before choosing `d` (`Paint.Peep.cpp:33-39`, `Duck.cpp`).
- Order: `index = offset + frame*4 + dir` (frame-major, direction-minor). Peep `hanging` is direction
  independent (`Paint.Peep.cpp` adds no direction term), so it has 1 image per frame.
- Offsets: peeps and animals are painted at the entity position with offset `{0,0,z}`
  (`Paint.Staff.cpp:37`, `Paint.Duck.cpp:29`), so anchor = projected feet point. `x = -(anchorX - cropX)`,
  `y = -(anchorY - cropY)` per `ImageImporter.cpp:443-460`. Alpha < 128 is transparent
  (`ImageImporter.cpp:377`).
- Walls (`Paint.Wall.cpp:175-280`): flat non-door walls use image 0 for directions 1 and 3 (edge along x)
  and image 1 for directions 0 and 2 (edge along y). They are drawn at tile-local offsets (2,1), (1,31),
  (0,0) and (31,0). Anchors are `panel_x` = (2,1) and `panel_y` = (0,0), so one pair serves all four
  edges with at most 1 px skew.
- Bounds: `inferMaxAnimationDimensions` (`PeepAnimations.cpp:284`) draws into 200x200 around the anchor.
  The verifier asserts +/-100 px and no canvas clipping.
- Palette: the engine imports object PNGs in `ImportMode::standard`, which turns any colour that is not an
  exact `StandardPalette` entry transparent (`ImageImporter.cpp`, `CalculatePaletteIndex`). Packaging therefore
  quantises to the palette's "normal" entries (D-503); remap ranges are excluded until recolour masks (M10).
  `test/tests/zoo/ZooSpriteAnchorTests.cpp` loads the committed object in the engine and checks every image
  against the exported geometry truth (PLAN 5.4 #2).

## Juveniles (M9, D-1907)

An animal spec with `juvenile: {modelScale}` is rendered twice: once at `modelScale`, then once more at the
juvenile scale (absolute, not relative to the adult). The second pass uses the same animations, frames and
directions, and its images are named `juvenile_<anim>`. The packager appends the juvenile images after the adult
set and records `properties.juvenileAnimations`. The dung pile still comes last. The verifier runs every check
below on the juvenile frames, using the adult animation's centroid limit. It also requires the juvenile set to
mirror the adult one frame for frame, and the juvenile idle height (tallest view, the D-1601 measure) to be at
least 5 px. The truth export lists the juvenile entries too, so the engine anchor test covers them.

## What `verify_sprites.py` asserts (per image, tolerance 1 px)

1. The footprint marker (flat 1-tile quad rendered through the same camera) has diamond edges equal to
   the analytic projection of the tile corners relative to the anchor.
2. The sprite bbox equals the analytic projection of the model's vertices (from geometry, not the render),
   relative to the manifest anchor.
3. Lowest model z is within 0.6 units of the ground. Every ground-contact vertex is inside the footprint
   and has an opaque pixel at its projected position.
4. Centroid step between consecutive frames is at most 1 px (idle, eat) or 3 px (walk).
5. Packaged object: images drawn at `anchor + (x, y)` reproduce the same analytic bbox, with no `$`
   references.

Calibration (`--calibrate`) runs first: a 32x32x32-unit cube must give a 64x32 top diamond at rows
ay-48..ay-16 and 32 px vertical edges. With the common wrong elevation of 26.565 deg it fails.

## Small scenery (`kind: scenery`)

`water_trough`, `enrichment_log`: 4 images (index = direction 0..3, `Paint.SmallScenery.cpp:176`). Full-tile
without `vOffsetCentre` paints at tile-local offset {15,15} (`:140-141`), so the anchor is world (-1,-1) from the
tile centre (`paintOffset` in the sprite spec; the verifier asserts they agree) and the model is centred on
(0,0). Extra checks: ground contacts centred on the tile centre +-1 unit, lowest z on the terrain.

## Guest-service stalls (`kind: stall`, M20)

`stall_{food,drink,toilets,info,first_aid,gift}` package to `zoo.ride.*` ride objects. The image table follows
`RideObject.cpp`, `Shop.cpp` and `Facility.cpp`: slots 0-2 are the 112x112 build-window preview (raw, at 0,0, slot 0
used); a shop's body is slot 3 + view direction; a facility (toilets, first aid) holds directions 2, 3, 0, 1 in slots
3-6 and its door overlays in slots 7 (direction 2) and 8 (direction 1). The overlay is the whole facade drawn again
over the guest (D-3009). Stalls paint at the tile's top corner with `paintOffset` [0,0], so `anchorWorld` is
[-16,-16,0]; contacts are checked tile-centred (D-3011). Stalls render without Blender's output dither.

The model parts are plain data in `models/stall_parts.py`; `stall_concepts.py` draws the concept sheet from them
(`art/zoo/concepts/stalls/sheet.svg`). `make_all.sh` exports each stall's sign truth (`stall_guards.py export`: the
sign's glyph and field pixels per slot from a flat-colour mask render, and the model's projected ground extent) to
`test/tests/testdata/zoo/sign-truth/`. `test_stall_guards.py` measures readability and distinctness on the committed
PNGs (thresholds D-3010); `ZooStallAnchorTests` draws every view and overlay at the tile corner against that ground.

## Notes for downstream steps

- `AnimalObject` (M1 step 6) reads `appeal` (0-100), `price` (raw money64), `walkSpeed` (world units per tick,
  1-16), `foodDecayPer128Ticks`, `mealSize`, `hungryThreshold`, `footprint` and the `walk`/`idle`/`eat`
  animations from the template; the pipeline only writes `offset`, `frameOffsets` and `images`.
- The game finds zoo objects through the install step (`ninja -C build install` copies `data/zoo/objects/` to
  `share/openrct2/object/zoo/`). Rerun it after packaging, before any in-game check (rebuild means reimport).
- `"peepType": "zookeeper"` and the animation names `walking, watchRide, hanging, drowning,
  staffWatering` follow PLAN 5.3. The engine side (`animationPeepTypeMap`) is not in this tree yet.

## M5 assets (species, habitat scenery, gate, steel fence)

Species `flamingo`, `giant_tortoise`, `meerkat`, `zebra` (1 tile each) use the capybara animation set exactly: walk 8,
idle 4, eat 6 frames, 4 directions. The capybara object has no `drink` animation (`AnimalObject.cpp` loads only
walk/idle/eat), so none is rendered. Small scenery `bush`, `tall_grass`, `rock` (tag `rock`) and `tree` (tags
`foliage` except the rock) follow `water_trough`. Walls: `fence_steel` (height 4, `isTransparent`) and `fence_gate`.

`fence_gate` is a door wall (`isDoor`). `PaintWallDoor` (`Paint.Wall.cpp`) draws image `o` and `o+1` for each door
state, where `o = DirectionToDoorImageOffset[direction][animationFrame]`, so a door object needs 36 images. Offsets 0
(edge along x) and 2 (edge along y) are closed; 4k / 4k+2, k = 1..4, are the swing steps 20/45/70/90 degrees to side A and
k = 5..8 the same to side B. Image `o` is posts + leaf, `o+1` posts + lintel (the low and high bounding boxes of
the `cannotBuildOnSlope` split). `art/zoo/fence_gate.sprite.json` lists the 36 variants in image order.
Which side the engine calls "forward" is per direction (the tables differ), so a gate may open to the other side
than drawn; both sides are present.

### Habitat schema (proposed schema, consumed in M5)

The loaders ignore unknown keys (`AnimalObject::ReadJson` and `WallObject` only look up the keys they know), so the
new fields live under `properties.habitat` for animals and `properties.barrierStrength` for walls. Applies to the
capybara too.

| Field | Meaning |
|---|---|
| `habitat.preferredSurface` | terrain surface object id the species prefers (e.g. `rct2.terrain_surface.grass`, `.sand`) |
| `habitat.foliageDensity` | 0-1 fraction of enclosure tiles that should carry `foliage`-tagged scenery |
| `habitat.needsWater` | bool: needs drinking water (trough or flooded tile) |
| `habitat.waterDepth` | 0 = a trough is enough, 1 = needs a flooded tile |
| `habitat.barrierStrength` | 0-3 minimum barrier strength the species is held by |
| `habitat.compatibilityGroups` | tags; the engine decides which groups may share an enclosure |
| `habitat.exclusive` | bool, default false: shares only with its own species and with species that list one of its groups. Without it a species with no groups mixes with anyone (D-3622) |
| wall `properties.barrierStrength` | strength a wall provides: wood fence 1, gate 1, steel fence 3 |

Space per animal (tiles) and enrichment count already exist as the top-level `spacePerAnimal` and `enrichmentWanted`
(M4), so they are not repeated under `habitat`.

## M10 art pass (D-2001..D-2014)

- **Zoom-level sprites (D-2004).** `zoom_sprites.py render` box-filters every zoom-0 render of an animal, juvenile
  and the keeper to zoom 1 and 2 (a pixel is opaque when any sample of its block is, so thin legs and bills stay
  drawn). `package` appends them after every existing image and links each image to its variant through the
  engine's signed `zoom` offset. Scenery and fences keep the engine's own downscale. Existing indices never move
  (D-2010).
- **Recolour masks (D-2003, D-2012).** A model material made with `material(name, rgb, remap="primary")` is
  recolourable. `render_sprites.py` renders each such frame a second time with every material flat in its mask
  colour (`mask_<file>`); the packager puts the masked pixels on the remap ramp (primary 243-254, secondary 202-213,
  tertiary 46-57), choosing the shade from the colour render's luma. Only the keeper's shirt and cap and the fence
  rails, paint and gate frame are masked; animals are not, because a species' colours are its identity. A wall object
  with `hasPrimaryColour` sets its starting colour in `colourSettings.defaultPrimary` (D-2009).
- **Exposure (D-2013).** An optional `exposure` (0-2 stops) in `.sprite.json` brightens the colour pass only; the
  mask pass renders at 0. Animals and the keeper use 0.8, stone and bamboo 0.5, the other walls 0.
- **Readability (D-2008).** `verify_sprites.py` checks one idle frame of each animal, juvenile and the keeper at every
  zoom: it must be at least 8, 4 and 2 px tall at zoom 0, 1 and 2, show at least 2 tone groups (a palette ramp's
  third) that each cover 15% of its pixels, and span at least 64 in luma. Every asset passes; the known-failure list
  is gone.
- **Fences (D-2009).** `fence_rope` (low post and rope, primary rope), `fence_stone` (dry stone, no mask) and
  `fence_bamboo` (lashed poles, primary lashing) join wood, steel and the gate, with the barrier strength of the
  weakest fence and no other gameplay property.
- **Review in game.** `ZOO_UI_SHOWCASE_TOUR=m10` and `showcase_crops.py` make the in-game screenshots and the 4x
  nearest-neighbour crops (docs/zoo/BUILD.md, "M10 art walk").

## M26 exhibit houses (D-3746)

- **One shell, five themes.** `models/house_parts.py` is the aquarium's 3 x 3 shell (`aquarium_parts.py`) dressed per
  theme: an identity ramp, a sign glyph rasterised on the sign's unit grid, a window motif and a roof (temple steps,
  glass dome, flat with parapet, thatched gable, glass gable with palms). `models/house_<theme>.py` are the assets.
  A sloped face crossing a tile seam must not have a slope of exactly 1/2: its cut lines then run along pixel
  boundaries and the cut's cap faces win the ties.
- **Merged, not templated.** A house's spec says `"package": "merge"`: its images become the first images of its
  theme object (track A's `data/zoo/objects/zoo.ride.house_<theme>`), which keeps every other field. While that object
  does not exist, the art is staged in `art/zoo/staged/<id>/` (PNGs and a stub `object.json`), and
  `art/zoo/staged/manifest.json` (`staged_manifest.py`) lists which images go to which object in which order. Once the
  object exists, `make_all.sh house_reptile house_bird house_nocturnal house_small_mammal house_jungle house_icons`
  packages into it; then delete the stage.
- **Icons.** `models/house_icon_parts.py`: four display-kind icons (24 x 24, appended to each theme in its D-3732
  order) and six species display icons (20 x 20, appended after every other image of the species, `display.icon`
  set by the packager once the species has a display block). Rebuilding a species alone (`make_all.sh gorilla`)
  drops its display icon, as `make_all.sh aquarium` drops the tank icons: re-run `house_icons` after it.
- **Guards.** `test_house_guards.py` (tiling, sign readability, identity ramps apart, stall silhouettes, shape) and
  `test_house_icon_guards.py` (placement, cell, kind hues and silhouettes, species silhouettes, page contrast).
- **Review.** `house_sheet.py --out sheet.png --scale 3 <ids>` composes each house's four views as the engine draws
  them and its icons, on grass and the window page colour. Sheets are not committed.

## M27 display species icons (D-3755, D-3756)

- **Sixteen display-only species.** `models/display_icon_parts.py` holds the icons of the M27 reptile, amphibian and
  bird species (spec `docs/zoo/specs/2026-11-28-m27-display-species-reptiles-birds.md`), in the M26 species style:
  the same part constructors, 20 x 20 cell, side-on camera (turned per species), outline and ramp allowlists.
  `models/display_icons.py` is the asset (`display_icons` in `assets.txt`).
- **Image 0.** A display-only species has no walking art, so its icon is its only image, as a tank species' is
  (slot `image0`), and its `display.icon` is 0. The packager replaces the object's images with the icon and drops a
  `placeholderArt` flag; it does not set `display.icon`, which the species object carries.
- **Staged until the species exist.** While `zoo.animal.<id>` does not exist the icon goes to
  `art/zoo/staged/zoo.animal.<id>/`, and `art/zoo/staged/manifest.json` maps each species to its icon (`displayIcons`:
  path, index and the staged file). Once the objects exist, `make_all.sh display_icons` packages into them; then
  delete the stages and re-run `staged_manifest.py`.
- **Guards.** `test_house_icon_guards.py` covers these icons with the M26 ones (`house_icon_guards.ALL_ICONS`): cell,
  page contrast, colours, placement (last image, `display.icon` once the block exists) and one species-silhouette
  rule across all 22 species. `Contract` pins the icons to the spec's species ids.
