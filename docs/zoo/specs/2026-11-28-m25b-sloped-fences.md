# M25b: Sloped zoo fences

Status: approved by Evan, 2026-11-28 ("we should support sloped fences"). This reverses the slope limit in D-1411/D-3713. Scope is small and the exploration already pinned the files, so this spec doubles as the plan (see Steps).

## Goal
Players and layout files can fence pens across sloped land. Hillside pens no longer have to be terraced.

## Facts (from exploration, 2026-11-28)
- A wall's frame comes from `getSlope()` in `PaintWallWall` (`src/openrct2/paint/tile_element/Paint.Wall.cpp:194-290`). Flat walls use images 0–1. Slope 1 uses 2–4 and slope 2 uses 3–5. A double-sided wall adds 6, and glass panes sit at index+6, so sloped panes go at 8–11.
- Zoo fences ship 2 flat images each, plus `isAllowedOnSlope: false`. Glass has 8 slots, but its slope slots are copies of the flat frame. Art comes from Blender models in `tools/zoo-art/models/*.py`, built by `make_all.sh`. Every image is original (D-3206).
- `PaintWallDoor` ignores slope entirely.
- The EnclosureDetector already handles sloped edges geometrically.

## Scope
1. **Art.** Draw sloped frames for the solid fences: bamboo, wood, rope, steel, stone, net and kiosk. That is 4 new frames each, 28 in total. Glass gets 4 real slope frames plus 4 sloped panes. Rails and posts follow the slope; they must not step or float. The new frames must match the flat frames' style, colours and outline. Primary-colour remapping must still work.
2. **Objects.** Set `isAllowedOnSlope: true` on those 8 fences once their frames exist. Gates and net doors stay flat only. The engine has no sloped door frames, so the edge a gate sits on must be flat.
3. **Engine and tests.**
   - A fixture places each fence on slope-1 and slope-2 edges in all 4 directions. It asserts that placement succeeds, that the expected image index is used, and that the EnclosureDetector sees a sloped pen (interior on a ramp) as exactly one enclosure.
   - Replace the D-1411 "refused on a slope" pin.
   - `test_scenery_gfx.py` passes for every changed wall.
4. **Layouts.**
   - The validator allows pens on slopes. Its new rule: a gate edge must be flat, and a gate on a sloped edge is an error that names the JSON path.
   - `make_replica.py` drops the pen terracing and lets pens follow the terrain. Keep terracing only where a pool, trough, enrichment or ponds need flat tiles.
   - Regenerate `bronx-v0`, `scale-160` and their tests.
5. **Decisions.** Write D-3714 onward.

## Done
- Tests are green.
- `test_scenery_gfx` passes.
- The full suite passes, and the RCT2 audit tours pass (gate 6).
- An RCT2-mode screenshot shows fences on slopes in all 4 directions at native pixels, with posts touching the ground at every edge, plus a regenerated replica view. Both go to `~/.leo/agents/zoo-screenshots/m25b/`.

## Out of scope
Sloped gates and doors. Other replica fidelity work.

## Steps
- **S1 (implement):** art, objects, and the engine tests (scope items 1–3).
- **S2 (implement, after S1 merges):** layouts and replica (scope item 4).
- Each step is reviewed before it merges. The final gate runs after S2.
