# M29: Replica fidelity (real outlines, bridges, water, paths, trees)

Status: direction approved by Evan, 2026-11-28 ("b", after the M28 digest offered fidelity before walking outdoor species). Product calls are logged as D-3770 and up, open to veto. The monorail is a separate follow-up (M30), because the layout format has no ride section yet.

## Why
Replica v0 reads as a grid of boxes. Its zones are hand-typed rectangles, and most outdoor zones are a fraction of their real size: Wild Asia's pens cover 248 tiles against about 1,540, and Bison has 40 tiles against about 800. Paths are A* staircases. The Bronx River has no crossing. There are no trees. The layout format can't express bridges, scattered scenery or non-rect water (exploration, 2026-11-28).

## Decisions
- **D-3770 Sources.** Outlines, paths and water come from OSM (ODbL; attribution goes in REFERENCE.md and the layout's `credits`), plus the official map's labelled points and published acreages. Esri imagery is a local visual check only. Nothing is traced from it, and the PNG leaves the repo before any push.
- **D-3771 Paths follow OSM footways.** The generator snaps the ~350 OSM footways to the tile grid, joins them into a connected network and prunes dead ends. It uses diagonal-free runs with no staircase jitter (a line-of-sight simplification pass). A* stays only as a fallback to join pieces.
- **D-3772 Exhibit outlines.** Each outdoor zone's pens become multi-rect approximations of the zone polygon (OSM polygon where it exists, otherwise the REFERENCE guess box scaled to the published acreage). Every enclosed region stays at or under 1,024 tiles; a bigger zone is split into neighbouring pens along real internal barriers. Guessed outlines stay marked L in REFERENCE.

## Scope
1. **Layout schema v1 additions.** Additive, so old layouts load unchanged.
   - `water[].polygons`: vertex lists in tile units, rasterised by the engine (a tile is wet when its centre is inside).
   - Shore smoothing: land tiles next to water get the engine's own slopes, so banks are not cliffs.
   - `paths[].bridge`: a run over water or a dip is built as an elevated path at a stated height, with supports. The deck connects at both ends. Validation names the JSON path when a bridge has no landing at either end, or crosses a pen.
   - `scatter[]`: region (rects or a polygon), object list with weights, density, seed, and an avoid list (paths, pens, houses, water, a margin). Placement is deterministic from the seed. Pens may also take a `scatter` block, which fixes the lost foliage on sloped pens by using objects that are allowed on slopes.
   - `footprints[]`: a reserved building footprint filled with scenery-only buildings or walls, so big footprints are no longer a bare 3×3 shell.
2. **Objects.** RCT2-mode trees, shrubs and building pieces the scatter and footprints can use. Prefer stock RCT2 objects (RCT2 mode is the primary mode); zoo objects only where none fit. The planner lists the exact ids.
3. **Generator.** `make_replica.py` uses D-3770..D-3772. The river and lakes come from OSM water polygons, with real crossings as bridges (at least the Bronx River crossings on the main paths and the Wild Asia approach). Woods, lawns and plazas are scattered from OSM landuse/natural tags.
4. **Replica.** Regenerate `bronx-v0` (or v1, the planner decides) and its tests. Every existing pen keeps its species and an enclosure. Update `bronx-v0.todo.md`.

## Done
- Tests are green: polygon water rasterisation, shore slopes, bridge build and validation, scatter determinism and avoidance, footprints, and an old-layout parity pin.
- The full suite, long tests and RCT2 audit tours pass. The replica builds and passes 30 days of `zoo-sim --check` with 0 deaths and every guest path connected.
- RCT2-mode captures go to `~/.leo/agents/zoo-screenshots/m29/`, never committed: a whole-park overview, a Bronx River bridge, Wild Asia, and a wooded path. Each is checked against the OSM render of the same area.
- Decisions are logged.

## Out of scope
The monorail and other rides (M30). New species. Walking outdoor species. Interior building art.
