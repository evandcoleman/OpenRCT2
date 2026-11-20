# Spec: move an animal to another pen

Status: Evan approved on 2026-11-20.

## Behaviour
- The animal window gets a pick-up button, in the same style as the staff window's.
  - Clicking it picks the animal up. It disappears from the world and follows the cursor, the way upstream picks up staff.
  - Clicking a tile drops it there.
  - Esc or a right-click cancels, and the animal goes back exactly where it was.
- A drop goes through the same validation as buying and placing an animal: a pen interior tile, a valid enclosure, the right exhibit kind for the species (land, water or aviary), and no footing. If the drop fails, the game shows the usual refusal message and the animal stays picked up.
- A move keeps the animal's identity and everything attached to it: age, sex, health and parent/offspring links. The animal joins the new pen's social group, which counts toward breeding.
- Each move adds a small amount of welfare stress through the existing stress or welfare path. Log the size you pick in DECISIONS.md.
- An animal can't be picked up while it is in a paid encounter, or while a keeper or vet is treating or servicing it. The button is disabled and its tooltip says why.

## Constraints
- The move is a GameAction, so it works in multiplayer and replays and stays deterministic.
- The save format doesn't change, unless that proves unavoidable. If it does, the change is versioned and logged.
- Upstream parks, ReplayTests and ZooFormatPin don't change.
- Out of scope:
  - Moving several animals at once.
  - Aquarium tank species, which are managed from the Tanks page.

## Acceptance
- Scripted fixtures cover:
  - Moving an animal between two valid pens. Its identity is kept, its stress goes up, and it counts in the new pen.
  - A wrong-kind drop being refused.
  - A cancel restoring the animal to its original position.
  - Pickup being refused during an encounter or care.
- A trace shows no teleport flicker apart from the pickup itself: the animal is visible, then picked up, then visible at the new spot.
- A native-pixel check of the animal window with the new button.
