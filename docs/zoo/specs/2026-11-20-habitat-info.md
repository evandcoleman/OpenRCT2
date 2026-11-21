# Spec: show what each species likes

Status: Evan approved this on 2026-11-20.

## Problem
Every species already declares its habitat preferences in `AnimalObject::HabitatPreferences`:
- the surface it prefers
- the share of foliage it wants
- the share of shade it wants
- its water needs
- its group size (min and max)
- which compatibility groups it can mix with
- which exhibit kinds it accepts

The player can't see any of this. The pen window shows only the aggregate satisfaction, space and welfare.

## Behaviour
1. **Habitat tab in the pen (enclosure) window.** For each species in the pen, show one row per need:
   - what the species wants
   - what the pen currently has
   - a met or unmet mark: a green tick or a red cross, readable in RCT2-mode palettes

   Needs that cover:
   - Terrain: the preferred surface and the share of tiles that have it.
   - Foliage %, against what it wants.
   - Shade %, against what it wants.
   - Water: none, a trough, flooded tiles, or a deep pool with its minimum number of tiles.
   - Group: how many of this species the pen holds, against its min and max.
   - Pen-mates: any species in the pen that are incompatible are named.
   - Exhibit kind: whether this kind is accepted.

   The values must come from the same functions the welfare and satisfaction scoring uses, so the tab can never disagree with the score. If that means extracting a shared helper, extract one; don't duplicate the logic.

   If the pen has no animals, the tab says so.
2. **Species card when buying.** The window used to choose and place an animal shows the selected species' needs: terrain, foliage, shade, water, group size, compatible species and exhibit kinds. It shows the targets only, since no pen is selected yet.
3. **RCT2 scenery counts.** In RCT2 mode, check whether RCT2 trees, shrubs and flowers count toward foliage and shade.
   - If the scoring only recognises zoo-tagged scenery, make sensible RCT2 small scenery count:
     - trees count for foliage and shade
     - shrubs and flowers count for foliage only
   - Choose the classification rule (for example by object id list or a scenery flag) and log it.
   - Upstream parks don't change.
   - The starter-scenario balance has to stay at 7/7. If the parks' scores move, log why.

## Constraints
- The save format doesn't change.
- Upstream parks, ReplayTests and ZooFormatPin don't change.
- Text goes through string ids in en-GB.txt. Check for id collisions; other branches are adding strings in parallel, so pick a block well clear of the current maximum and note the range you used.

## Acceptance
- gtest fixtures:
  - A pen with known terrain, foliage, shade and water produces the expected met and unmet rows for each species.
  - The rows agree with the scoring inputs.
  - An incompatible pen-mate is flagged.
  - RCT2 trees raise foliage and shade, if item 3 needed a change.
- A native-pixel check of the Habitat tab and the species card in RCT2 mode: readable, nothing clipped, fits the window.
