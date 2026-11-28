# M25 — Data-driven park layouts (replica groundwork)

Status: approved direction (Evan, 2026-11-27: "every exhibit area with its headline species", builder groundwork first). Autonomous overnight run; product calls logged as D-37xx for veto.

## Why
The long-term target is a preloaded replica of a large real zoo (~107 ha, ~20 zones, ~70 headline species). Today every park is hand-written C++ on flat land with pens capped at 9×9. This milestone makes a park buildable from a declarative file, with real terrain and big pens, at replica scale. No new species or exhibit types.

## Scope
1. **Layout file** (JSON, `schemaVersion: 1`) read by a loader that drives the existing `ScriptedParkBuilder` (every placement still goes through a GameAction). Covers: map size, base land height, terrain, water, paths/queues, pens (species, count, barrier type, surface, troughs/enrichment/foliage/pools), standalone scenery, path additions, shops/kiosks, park entrance, peep spawns, finances, objective. Rides are optional in v1 (include them only if the builder's existing `ride`/`track` calls map cleanly).
2. **Validation at the boundary:** unknown keys, out-of-map coordinates, overlapping pens, unknown object ids, bad species and bad numbers all fail with a message naming the JSON path. No partial park gets saved.
3. **Terrain:** per-tile land height through the builder (rect or region raise/lower, slopes handled by the engine's own actions), plus an optional greyscale PNG heightmap input. Reuse `PngTerrainGenerator` logic where it fits, and do not fork it.
4. **Water:** water bodies at a stated water level over the terrain (lakes, river strips), separate from pen pools.
5. **Big pens:** raise the pen cap from 9 to at least 32 per side, in line with the 1024-tile enclosure flood fill. Pens may be L-shaped or multi-rect if the detector already supports it; otherwise rect-only and log it.
6. **CLI:** `openrct2-cli zoo buildpark <layout.json> <out.park>`.
7. **Parity proof:** port one existing starter scenario to a layout file. The test asserts the park built from the file matches the C++-built one, using the same comparison as `CommittedParksMatchTheBuilder`.
8. **Scale proof:** a 160×160 fixture layout with varied terrain, a river, about 20 pens up to 32×32, and paths connecting them. Test: it builds, saves, reloads, and `zoo-sim --check` passes for a short run. Record build and sim runtime in DECISIONS. The test must stay fast, so the long run is a long test only.

## Out of scope
New species, indoor houses, walk-through aviaries, moats, tracing the real zoo, trademark naming, and the art pipeline.

## Done
The tests above pass. The full zoo suite stays green. The RCT2 audit tour still passes (gate 6). A screenshot of the 160×160 fixture in RCT2 mode goes to the orchestrator. Decisions are logged.
