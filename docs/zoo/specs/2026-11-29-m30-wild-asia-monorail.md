# M30: Wild Asia Monorail in the replica

Status: approved in direction by Evan on 2026-11-29 ("go with your recs, but keep working"; M30 = monorail was the recommendation after M29). Product calls are logged as D-3784 and up, open to veto.

## Why
The real Bronx Zoo's best-known ride is the Wild Asia Monorail, a guided loop over the Wild Asia exhibits. The replica has no rides, and the layout format can't express one: `ReadDocument` rejects any unknown top-level key (LayoutJson.cpp:184). The engine can already build and run a monorail in zoo mode. The ride-through harness (`harness/RideThroughExhibit.h`, `ZooRideThroughTests`) builds an `rct2.ride.mono1` loop over a pen and rides guests on it, so this milestone is about format, generator and route, not new ride code.

## Decisions
- **D-3784 Layout `rides[]` (schema v1, additive).** Each ride has these fields:
  - `object`: the ride object id;
  - `name`;
  - `track`: start tile, z and direction, plus an ordered list of track pieces with stations inline;
  - `entrance` and `exit` tiles;
  - `price`;
  - `open`.

  The generator plans the pieces. The engine only places them, through the same actions `ScriptedParkBuilder` uses (RideCreate, TrackPlace, RideEntranceExitPlace, RideSetPrice/Status/Name). On failure, validation names the JSON path of the first piece that won't place. Old layouts load unchanged.
- **D-3785 Layout rides operate without the player ride menu.** Rides built from a layout run, and guests ride them, whether or not `features.ridesEnabled` is set. The player's build menu stays as it is.
- **D-3786 Route.**
  - First add a railway/monorail query to `fetch_osm.py`.
  - If OSM has no way, which is likely (no source documents the route; REFERENCE.md:206), the route is a guess marked L in REFERENCE. It is a single-station loop through Wild Asia, alongside the Bronx River and the Jungleworld service road, passing over or beside the Wild Asia pens.
  - Length: as long as Wild Asia's real footprint allows at replica scale. Sources disagree, from about 1 to about 2 miles.
- **D-3787 Clearances.**
  - The track keeps the existing 16-unit headroom over pens.
  - It never stands on underwater ground (TrackPlaceAction refuses that).
  - It crosses guest paths and the river only on supports placed on dry land.
  - The station has an entrance and an exit connected to the main path network.
- **D-3788 Seasonality is out of scope.** The monorail is open all year. The real ride runs May to October; that gap is noted in the todo list.

## Scope
1. The loader, builder and validation for `rides[]`, with tests:
   - a fixture loop builds and opens;
   - a blocked piece names its JSON path;
   - a v0 layout is unchanged (pin).
2. Generator: a Python track planner that turns a tile route into monorail pieces, using straights, quarter turns, gentle slopes and a station. It checks headroom over pens and water, and has unit tests.
3. Replica: add the Wild Asia Monorail to bronx-v1, update REFERENCE.md and bronx-v1.todo.md, and regenerate.

## Done
- Tests are green.
- The full suite, long tests, RCT2 audit tours and pre-M29 pins pass.
- bronx-v1 builds with the monorail open. Guests ride it within the first 10 sim days. 30 days of `zoo-sim --check` pass with 0 deaths and every guest path connected.
- RCT2-mode captures go to `~/.leo/agents/zoo-screenshots/m30/`, never committed: the monorail over Wild Asia, the station, and a close-up of a train with riders.
- Decisions are logged in DECISIONS.md.

## Out of scope
Other rides. Seasonal opening. A narrated tour. New ride art. The player's ride menu in zoo mode.
