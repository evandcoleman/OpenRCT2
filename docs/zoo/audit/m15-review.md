# M15 native-pixel review: open mode vs RCT2 mode

Plan step 13 (`docs/plans/2026-11-18-zoo-m15.md`). Both modes played every tour (`run_audit_tours.sh`; RCT2 mode with
`ZOO_TOUR_RCT2=<install>`), and `compare_sheet.py` paired the 85 screens at native pixels. RCT2-mode captures and the
side-by-side sheets stay local (D-2308). Crops were inspected upscaled with nearest-neighbour. Committed open-mode
shots: `docs/zoo/screenshots/m15-*.png`, taken by the step 14 gate run after the fixes below.

## Gate result (step 14)

- `sprite_audit.py --widget-strict --world-strict` over every tour: exit 0. Widget misses 0; zoo-reached world misses
  0; blank open sprites 0. `m15-final.json` (world format) against the step 2 baseline `m15-baseline.json`: missing
  808 → 0, buckets 14 → 0, blank 0 → 0.
- Installed set (`ninja -C build install`) byte-equal to `data/zoo/g1-open` (manifest and every sheet, `cmp`).

## Screens

| Tour | Screens | Open vs RCT2 | Verdict |
|---|---|---|---|
| m2 | main view, animal, enclosure, staff, area-not-enclosed (7) | Same layout. Path, grass, fences and peeps sit where RCT2's do; open grass is a brighter, cooler green. The step 13 shots in both modes were caught while the camera eased in (see the review fixes below). | ok |
| m8 | title, toolbox, zoo main, new ride (+F5), stall, staff, objectives, research, everything park (11) | Window chrome, tabs and text line up pixel for pixel. Open sand (pens) is warmer and darker than RCT2's pale sand, but inside the M10 band (D-2519). | ok |
| m9 | pen, animal expecting / juvenile / sell, birth, enclosure, breeding off, finances (8) | Pond, banks, path and entrance read clearly at zoom 0; window text matches RCT2's wrapping. | ok |
| m10 | pen, fences, keeper at zoom 0/1/2; walk frames (9 + 24) | Every fence style and the keeper match RCT2 in position at all zooms. The map-edge cliff is a striped earth face, not RCT2's rock. | ok |
| m11 | vet z0/1/2, animal ill / treated / sedated / escaped, lead, staff vets, enclosure dry (10) | Same layout; staff figures carry the hi-vis vest (D-2519). | ok |
| m12 | scenario select 1-5 (5) | The open sprite font wraps every description at the same words and rows as RCT2's. | ok |
| m13 | title menu, scenario list, staff tasks (6), animal windows, every zoo window (19) | Text in every window is the open font (it was TrueType before the fix below). Title menu: the multiplayer button's helter-skelter is OpenRCT2's own g2 art (out of scope), more detailed than the flat open icons beside it. | ok, note |
| m14 | gate staged shut / half / open / background in four rotations, crossing (16 + 48) | Door leaf and posts match RCT2 positions in every rotation. | ok |
| m15 | stalls on every slope and raised (1), water frames (16) | Stalls stand on timber bents and plank floors with no gap (review fix P1); see also "Watched moving". | ok |

## Found and fixed during the review

| Finding | Fix | Guard (failed first) |
|---|---|---|
| Every window drew TrueType text in open mode: the language picks its font before the open set is installed. | Installing the open font re-picks the family (`24aef677ed`, D-2518). | `ZooFont.LoadingTheOpenSetRepicksTheFontTheLanguageChoseWithoutIt` |
| Bold (medium) window text: v read as u, m and M as rn, x as `:-:`, + as a dot. | Hand-drawn medium diagonals, composed medium accents, redrawn small v x m + (`24aef677ed`). | `test_font.py`: symmetric glyphs stay symmetric in bold, m's arch is closed, v converges |
| A dark seam across the path at every tile joint (the kerb ran along connected sides). | Kerb traced on the path continued into its neighbours (`4691a9a286`). | `test_path_surface.py`: connected tiles meet without a seam; open sides keep their kerb |

## Review fixes (fresh-context review, D-2520)

| Finding | Fix | Guard (failed first) |
|---|---|---|
| P1: a stall on a slope or raised floated over a blank gap: its supports and floor (g1 3390-3396, 3514-3557) were inside the out-of-scope supports range. | Range split around the 51 slots; the slots take the path supports' timber bents, plus new plank floors. | m15 `m15-stalls` gallery: `--world-strict` exit 1 (51 zoo-reached misses), then 0; `test_shop_supports.py` (reach derived from the engine tables, geometry against the tile column and slope ground) |
| (a) An undrawn character (Cyrillic typed in an open-font language) was an invisible glyph. | It shows the open '?' of its style. | `ZooFont.AnUndrawnCharacterShowsAsAQuestionMark` |
| (b) A font section for another glyph count would misplace every glyph. | The set loads without its font; TrueType everywhere. | `ZooBaseGraphics.AFontSectionForAnotherGlyphCountFallsBackToTrueType` |
| (c) m2 and m9 captured while the camera eased in (the "13 px offset"). | `settle()` waits for a still view. Settled, m2's pen sits at the viewport centre (640, 360); the step 13 open and RCT2 shots had it 71 and 61 px lower, so the offset was two mid-ease captures. | Tour run: m2, m9, m15 in open mode (`m15-m2-*`, `m15-m9-*` re-shot) |

Gate after the fixes: `--widget-strict --world-strict` exit 0 over m2, m9, m15 (rerun) and m8, m10-m14 (the step 14
gate's audits, untouched by the fixes); `m15-final.json` regenerated from that set, now including the m15 contexts.

## Watched moving

`ZOO_UI_SHOWCASE_TOUR=m15` (`ZooUiShowcaseM15.cpp`) centres zoom 0 on Duckweed Common's first pond and saves 16
consecutive frames, 2 ticks apart, after the view has settled. Per-frame diffs: every changed pixel lies in a pond or on
a moving animal or keeper; terrain, paths and fences never change (no seam flicker, no shift). The water changes
78-124 pixels per pond per frame in a four-frame cycle. Strip: `docs/zoo/screenshots/m15-water-frames.png` (frames
0, 3, 4, 8 at 3x). With the original 40-tick settle the first four frames were 1-2 px translations of the whole view
(the camera easing in, residual 0), so the settle is 120 ticks.

## Accepted, not fixed

- Open grass and sand are brighter and warmer than RCT2's. They sit in the M10 objects' band, which is the style
  target (PLAN §6 M15), not RCT2.
- The g2 helter-skelter on the title menu's multiplayer button is OpenRCT2's own art and out of scope.
