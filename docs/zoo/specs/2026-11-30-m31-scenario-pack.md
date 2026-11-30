# M31–M32: RCT2-shaped zoo scenario pack

Status: draft for Evan's approval. Direction was chosen in Leo Chat on 2026-11-30: the full RCT2 shape, built by a recipe-driven generator. Product calls are logged as D-3795 and up, and Evan can veto any of them.

## Why
The zoo tab lists 6 scenarios. Five are 32×32 starters, and the tiers are lopsided (1 beginner, 1 challenging, 3 expert). Bronx Zoo is the only big map. Original RCT2 shipped about two dozen scenarios across Beginner, Challenging and Expert, plus a Real Parks group. Most were on larger maps, and many came with part of a park already built. The goal is a list that feels like that.

## Decisions
- **D-3795 Shape.** 18 fictional zoos, 6 per tier: the 5 existing starters plus 13 new ones. Bronx Zoo moves to a **Real Zoos** group, which uses the engine's `real` category.
- **D-3796 Authoring.** A recipe-driven generator in `tools/zoo-layout/fictional/` reuses the replica pipeline: terrain, paths, pens, houses, stalls, queues, dead-end pruning, emit, and `zoo buildpark`.
  - Each scenario is one recipe file in `data/zoo/recipes/<id>.json` with these fields:
    - id, name, blurb and tier;
    - map size (64, 96 or 128);
    - terrain style: `meadow`, `valley-river`, `forest`, `coast`, `island`, `quarry`, `highland` or `delta`;
    - seed;
    - prebuilt level: `empty`, `rundown` or `working`;
    - starting cash, loan and loan cap;
    - available species and research list;
    - objective: one of the 4 existing kinds (`animalsBy`, `speciesCount`, `avgWelfareBy`, `birthsBy`).
  - Output is deterministic for a given recipe and seed.
- **D-3797 Prebuilt levels.**
  - `empty`: an entrance, a main path and staff budget only.
  - `rundown`: a few small pens that are poorly sized or in poor condition, sick or unhappy animals, debt, and dated stalls.
  - `working`: a functioning small zoo with guests (`startingGuests`) that the player grows.
- **D-3798 The 13 new scenarios.** Names and themes are open to veto.
  - **Beginner:**
    - Cobble Green (meadow, empty)
    - Pinecrest Woods (forest, working)
    - Lantern Bay (coast, working)
    - Heathermoor Plains (meadow, empty, speciesCount)
    - Riverbend Gardens (valley-river, rundown)
  - **Challenging:**
    - Sandpiper Isle (island, empty, tight land)
    - Ironworks Wildlife Park (quarry, rundown)
    - Redcliff Canyon (highland, empty)
    - Kelp Point (coast, working, aquarium tanks)
    - Mistral Fells (highland, working, avgWelfareBy)
  - **Expert:**
    - Thornfield Estate (forest, rundown, heavy debt, avgWelfareBy)
    - Frostfell Ridge (highland, empty, birthsBy)
    - Grand Delta (delta, 128×128, empty, speciesCount high)
- **D-3799 Tiers.** The existing starters keep their builders and their tiers:
  - Beginner: Duckweed + 5 new = 6.
  - Challenging: Harebell + 5 new = 6.
  - Expert: Slatefall, Fernley and Marshlight + 3 new = 6.
- **D-3800 Winnability.** Every scenario must be beatable:
  - A generic auto-player runs in zoo-sim. It buys affordable species, builds pens sized by the species' needs, hires staff and keeps cash above zero. It is built by generalising the existing `ScenarioPlayers`, not by writing a new one for each scenario.
  - Beginner and challenging scenarios must reach their objective under the auto-player on 2 seeds.
  - Expert scenarios must reach at least 60% of their objective target by the deadline. Their full win is checked by Evan's playtest.
  - Every scenario that starts with animals must also pass 30 days of `zoo-sim --check` with 0 deaths and every path connected.
- **D-3801 Packaging fix.** `tools/zoo-package-mac.sh` clears the installed `scenario/zoo` folder before install, so retired parks (bramble-hill, willow-meadow, old-quarry) stop shipping.

## Milestones
- **M31: generator and first 3.** Includes the packaging fix, the Real Zoos group for Bronx, recipe schema and validation, and the fictional generator covering every terrain style and prebuilt level. Ships 3 scenarios, one per tier: Cobble Green, Ironworks Wildlife Park and Frostfell Ridge. Also delivers the generic auto-player and the winnability tests.
- **M32: the remaining 10.** These are recipes only. Generator fixes they need come with their own tests. Ends with a screenshot of the full list.

## Done (each milestone)
- **Tests:** Python unit tests for the generator. Every recipe emits a layout with no non-queue dead ends, every pen reachable and viewable, and every stall an `rct2.ride.*` object.
- **Builder pins:** a C++ check that each shipped `.park` matches the builder output (as `ZooReplicaScenario.ShippedParkMatchesTheBuilder` does) and appears in the scenario index with the right category.
- **Verification:** D-3800 winnability passes. The full suite, the long tests and gate 6 pass.
- **Screenshots:** RCT2-mode captures of each new scenario's opening view and of the scenario list go to `~/.leo/agents/zoo-screenshots/m31/` (and `m32/`) and are never committed.
- **Docs:** DECISIONS.md is updated and BUILD.md documents the recipe schema.
- **Build:** a Mac build is shared with Evan.

## Out of scope
- More real-zoo replicas: each is its own milestone, and trademark questions apply.
- New objective kinds.
- New species or art.
- Scenario-editor support for recipes.
- Campaign unlock order: RCT2 had every scenario unlocked.
- Changes to sim balance. The fidelity bar applies, so recipes are tuned and the engine is not.
