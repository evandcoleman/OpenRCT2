# Spec: animal list tab

Status: Evan approved on 2026-11-20.

## Behaviour
- **The tab.** In a zoo park, the rides and stalls list window (src/openrct2-ui/windows/RideList.cpp) gets an
  "Animals" tab beside the rides and shops tabs. The tab icon reuses an existing animal sprite. Upstream parks don't
  get the tab.
- **Rows.** One row per animal in the park: its name, its species and its pen name. Aquarium tank species are out of
  scope.
- **Stat column.** An information dropdown works like the ride list's. It picks one stat for the right-hand column,
  and the list sorts by that stat, worst first. The stats are:
  - welfare
  - health
  - hunger (fullness)
  - age
  - sex
  - status: pregnant, juvenile or adult
- **Opening an animal.** Clicking a row opens that animal's window (ZooAnimal.cpp).
- **Live updates.** The list refreshes like the ride list does: animals that are born, sold or moved appear and
  disappear.

## Constraints
- UI only, with no simulation change. The save format, upstream parks, ReplayTests and ZooFormatPin all stay
  unchanged.
- Strings go in en-GB.txt. Other branches are adding strings in parallel, so pick an id block well clear of the
  current maximum and of the blocks used for the habitat-info and animal-move work. State the range you use.

## Acceptance
- gtest coverage of the sorting and row model. The list builder is a pure function of the game state, and sorting is
  worst first for each stat.
- A native-pixel capture in RCT2 mode of the tab, with several species, and with the dropdown open. Text is readable
  and nothing is clipped.
