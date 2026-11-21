# Spec: zoo awards update

Status: Evan approved this direction on 2026-11-21 ("yeah go ahead").

## Current state
- **Zoo awards (D-1708, D-1709).** The zoo has five awards: best zoo, best and worst animal care, best animal
  variety, and most loved animals. They share upstream's 4 award slots and are offered one per month in a
  round-robin.
- **Hidden upstream awards (D-1804).** Upstream's ride and value awards are hidden in zoo parks.
- **Not covered.** Nothing from M9 onwards earns an award: breeding, the M21 exhibit kinds, encounters and aquariums.

## Behaviour
1. **New zoo awards.** Each has a positive threshold, and a negative counterpart only where it reads naturally.
   - Best breeding programme: births in the last 12 months, across several species.
   - Best aquarium: an aquarium with varied, well-kept tanks.
   - Best animal encounters: encounter sessions held, with guest satisfaction and the welfare cap respected.
   - Best walk-through exhibits: aviaries or water exhibits with high welfare and many viewers.
   - Conservation award: only if species data already carries, or can cheaply carry, a conservation status.
     Otherwise drop it and log why.
2. **Gentle-ride awards.** Bring back the upstream ride awards that suit a zoo's gentle rides, such as best gentle
   ride. Leave the coaster, thrill and water awards and the value awards hidden. Keep D-1804's rule that awards are
   filtered after upstream's draw, so the RNG is unchanged.
3. **Icons.** Give every zoo award its own procedural icon in the M10 style. First check whether M10 already did
   this. The icons must be distinct from one another and readable at award-window size.
4. **Rotation.** With more zoo awards, the fixed round-robin offers each one less often. Rework the offer so a
   deserving zoo still hears within a few months. For example, rotate only over the awards whose condition currently
   holds. It must stay deterministic and use no RNG.
5. **Thresholds.** Tune thresholds on the starter scenarios and log them. Each new award must be earnable by a
   competent player in at least one starter.

## Constraints
- **Unchanged.** Upstream parks, ReplayTests and the save format stay unchanged. Award ids stay in the module range.
  Unknown ids are dropped on load, as now.
- **Balance and goldens.** The `*Long.*` balance gate must pass 7/7. Re-pin goldens with logged reasons.
- **Captures.** Take captures in RCT2 mode only.

## Acceptance
- **Tests.**
  - A scripted fixture for each award, granted when its condition holds and withheld when it doesn't.
  - A test that the rotation offers an earned award within N months.
  - A test that the gentle-ride award appears in a zoo with a carousel while the coaster awards stay hidden.
- **Visual check.** A native-pixel capture of the awards window showing several zoo award icons.
