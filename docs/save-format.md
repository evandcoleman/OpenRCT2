# File

All strings are null terminated UTF-8.

Array32:
  length:       uint32
  element-size: uint32
  data:         blob

  An element-size of 0 indicates varying. E.g. for strings.

string-table:   []
  lcode:        string      (E.g. "en-GB")
  value:        string

## File

Header:
  magic:                uint32
  target-version:       uint32
  min-version:          uint32
  num-chunks:           uint32
  uncompressed-size:    uint64
  compression:          uint32
  sha1:                 byte[20]

Chunks:
  id:                   uint32
  offset:               uint64
  length:               uint64

## Chunks

Authoring:
  engine:               string              E.g. "openrct2 v0.1.2 (Linux)"
  authors:              string[]
  notes:                string
  date-started:         timestamp
  date-modified:        timestamp

Objects:                object[]
  type:                 uint16
  id:                   string
  version:              string

Scenario:
  category:                     uint32
  name:                         string-table
  park-name:                    string-table
  details:                      string-table
  objective-type:               uint32
  objective-year:               uint16
  objective-guests:             uint32
  objective-rating:             uint16
  objective-ride-excitement:    uint16
  objective-ride-length:        uint16
  objective-park-value:         money32
  objective-ride-profit:        money32
  objective-shop-profit:        money32
  completed-company-value:      money32
  completed-name:               string

General:
  ticks:                        uint32
  elapsed-months:               uint32
  current-day:                  uint16
  rand:                         uint32[2]
  initial-cash:                 money32
  guest-initial-cash:           money16
  guest-initial-hunger:         uint8
  guest-initial-thirst:         uint8
  guest-spawns:                 xyzd32
  land-price:                   money32
  construction-rights-price:    money32

Interface:
  main-viewport:
    x:                          uint16
    y:                          uint16
    zoom:                       uint8
    rotation:                   uint8
  last-entrance-style:          uint32

Climate:
    climate:                uint8
    climate-update-timer:   uint16
    current:
      weather:              uint8
      temperature:          uint8
      effect:               uint8
      gloom:                uint8
      rain-level:           uint8
    next:
      (same as above)

Park:
  name:                     string-id
  cash:                     money32
  loan:                     money32
  loan-max:                 money32
  interest:                 uint16
  flags:                    uint64
  entrance-fee:             money32
  rating:                   uint16
  rating-casualty-penalty:  uint16
  current-expenditure:      money32
  current-profit:           money32
  total-admissions:         uint32
  income-from-admissions:   money32
  handyman-colour:          uint8
  mechanic-colour:          uint8
  security-colour:          uint8
  campaigns:
    weeks-left:             uint16
    ride-index:             uint32
  research-funding:         uint8
  research-enabled:         uint32
  research-progress-stage:  uint8
  research-progress:        uint16
  research-last-item:       uint32
  research-next-item:       uint32

  rating-warning-days:      uint16
  peep-warning-throttle:    uint8[16]
  awards:


History:
  rating-history:           uint16[]
  guests-history:           uint32[]
  cash-history:             money32[]
  weekly-profit-history:    money32[]
  park-value-history:       money32[]
  expenditure-history:      money32[][]

Inventions:
  

Tiles:
  map-size:                 xy32
  tile-elements:            tile-element[]

Things:

Rides:

Banners:

Animations:

Staff:

Strings:                    string[]

Editor:
  step:                     uint8

Derived:
  park-size:                uint32
  guests-in-park:           uint32
  guests-heading-for-park:  uint32
  company-value:            money32
  park-value:               money32

Zoo (chunk 0x40, zoo fork, park version 64+; written by the zoo sim module after every core chunk):
  zoo-schema-version:       uint32              12 (M24). A newer value makes the load fail
                                                (UnsupportedZooSchemaException). Fields marked "Schema N+" are
                                                only present from that schema on; older files load with the
                                                defaults given.
  next-enclosure-id:        uint16              Next id to try; ids are never reused in a game.
  enclosures:               enclosure[]         Sorted by id, ids unique and not null.
    id:                     uint16
    tiles:                  tile-xy[]           Row-major (y, then x).
    view-edges:             view-edge[]         Path tiles facing the fence, sorted (y, x, z, edge).
      path-tile:            tile-xyz
      edge:                 uint8
    has-feed-point:         bool
    feed-point:             view-edge           Only when has-feed-point.
    food-stock:             uint16              Rations waiting at the feed point.
    views:                  uint32              Completed guest views.
    satisfaction-sum:       int32               Sum of view satisfactions.
    goals-chosen:           uint32              Schema 5+. Guests who chose the pen as their goal (D-1504).
    goal-arrivals:          uint32              Schema 5+. Of those, how many viewed it from the goal edge.
    breeding-allowed:       uint8               Schema 7+. 0 or 1; any other value refuses the file. Older
                                                files load with breeding on (D-1910).
  view-cooldowns:           cooldown[]          Schema 2+. Sorted by (guest, enclosure).
    guest:                  uint16              Entity id of the guest.
    enclosure:              uint16
    until-tick:             uint32              First tick the guest may view that enclosure again.
  animal-welfare:           welfare[]           Schema 3+. In entity id order; ids that are not animals are
                                                skipped, more than 1000 records refuses the file (D-1005).
    animal:                 uint16              Entity id.
    health:                 uint8               Older files: full.
    habitat:                uint8               Schema 4+. Older files: full (D-14xx).
    social:                 uint8               Schema 4+. Older files: full.
  guests-scared:            uint32              Schema 3+. Guests frightened by escaped animals, whole game.
  view-histories:           history[]           Schema 5+. Sorted by guest; each list a sorted set (D-1508).
    guest:                  uint16
    peep-id:                uint32
    viewed-pens:            uint16[]
    seen-species:           uint16[]
    gave-up-pens:           uint16[]
    favourite-species:      uint16
    favourite-rating:       uint8
  attraction-goals:         goal[]              Schema 5+. Sorted by guest; goals that no longer lead to a
                                                pen's view edge are dropped.
    guest:                  uint16
    peep-id:                uint32
    kind:                   uint8
    ref:                    uint16
    tile:                   tile-xyz
    edge:                   uint8
    chosen-tick:            uint32
  rides-enabled:            uint8               Schema 6+ (see M8 below).
  animal-lifecycle:         lifecycle[]         Schema 7+ (M9, D-1903). Strictly sorted by entity id (unsorted
                                                or repeated ids refuse the file), at most 1000 records; ids
                                                that are not animals are skipped.
    animal:                 uint16              Entity id.
    sex:                    uint8               0 female, 1 male; any other value refuses the file.
    age-days:               uint16
    lifespan-days:          uint16              0 = unset (a species without a lifecycle).
    pregnancy-days:         uint16              Clamped to the species' gestation on load.
    litter:                 uint8               Young expected; 0 = not pregnant (pregnancy-days then reads 0).
    cooldown-days:          uint16              A mother's rest after a birth.
  lifecycle-totals:                             Schema 7+. Over the whole game.
    births:                 uint32
    deaths:                 uint32
    sales:                  uint32
  Schema 6 and older have no lifecycle: on load every animal of a species with one becomes a young adult
  (age = maturity, lifespan from its entity id), and sexes alternate in list order within each pen and
  species, female first; no randomness is drawn.
  animal-care:              care[]              Schema 8+ (M11, D-2104). Strictly sorted by entity id (unsorted
                                                or repeated ids refuse the file), at most 1000 records; ids
                                                that are not animals are skipped.
    animal:                 uint16              Entity id.
    condition:              uint8               0 none, 1 ill, 2 injured; any other value refuses the file.
    condition-days:         uint16              Days since the condition began; read as 0 with no condition.
    carer:                  uint16              Entity id of the keeper or vet working on it, or null. Cleared on
                                                load unless it is a staff member at work off the path
                                                (tending); a sedated or led animal then is loose where it
                                                stands and one being treated goes idle.
    home-x:                 int32               Tile where it was last housed; -1, -1 when never.
    home-y:                 int32
    escaped-days:           uint16              Days loose; 0 while housed.
  trough-levels:            trough[]            Schema 8+. Strictly sorted by (x, y, base-z), at most 1000.
    tile:                   tile-xy             The trough's tile.
    base-z:                 int32               Base z of its scenery element (world units).
    level:                  uint16              Drinks left; clamped to a full trough (4) on load. A trough with
                                                no record starts full.
  care-totals:                                  Schema 8+. Over the whole game.
    illnesses:              uint32
    injuries:               uint32
    treatments:             uint32
    illness-deaths:         uint32
    recaptures:             uint32
    escapees-removed:       uint32
  Schema 7 and older have no care: on load every animal is healthy with no carer, a housed animal's home
  is the tile it stands on (others have none), and every trough is full.

  Animals (`EntityType::animal`) are not in this chunk: they follow Duck in the entities
  chunk (version 64+) with the common entity fields and then species, enclosure, state,
  sub-state, animation, frame, frame-timer, destination, state-timer, fullness, thirst,
  space, enrichment, welfare, flags, birth-date, name-index, route-from, route-direction and
  feed-retry-timer. Zookeepers are staff type 4; their feeds count in the first statistic.
  Chunk ids 0x40-0x7F are left for sim modules. Version 64 is also the minimum version, so
  builds without animals refuse these files.

Zoo fork, park version 66 (M7; minimum version 66, so M6 and upstream builds refuse the file; D-1703).
No chunk changes layout; three existing fields gain values:
  research items:           Entry type 2 (`EntryType::animal`): the entry index is the species object's
                            index. Category 7 (`ResearchCategory::module`). A species not in the uninvented
                            list counts as invented, so older saves keep every species. Items that no sim
                            module supports are dropped on load (D-1704).
  objective-type:           12 (`ObjectiveType::module`). The kind is in bits 0-7 of the objective currency
                            and its argument in bits 8-15; the target is objective-guests and the deadline
                            objective-year. Zoo kinds: 1 animals by, 2 species count, 3 average welfare by
                            (argument = welfare 0-255). An unknown objective type loads as none (D-1706).
  award types:              17-31 are sim-module awards (zoo: 17 best zoo, 18 best animal care, 19 worst
                            animal care, 20 best animal variety, 21 most loved animals). Unknown types are
                            dropped on load (D-1708).
  The network stream version is 4.

Zoo fork, M8 (park version stays 66; zoo chunk schema 6, D-1802). The zoo chunk gains one field at its end:
  rides-enabled:            uint8               Schema 6+. 0 or 1 (stored as uint32 like every small integer);
                                                any other value refuses the file. Schema 5 and older load
                                                with rides off. Whether a park is a zoo park is not saved: it
                                                is one when any species (animal object) is loaded (D-1801).
  The network stream version is 5.

Zoo fork, M9 (park version stays 66; zoo chunk schema 7, D-1903). The entities chunk is unchanged. Each enclosure
gains its breeding flag, and the animal lifecycle records and lifecycle totals follow rides-enabled (above).
The animal's network/desync serialisation gains sex, litter, age, lifespan, pregnancy and cooldown.
  The network stream version is 6.

Zoo fork, M11 (park version stays 66; zoo chunk schema 8, D-2104). The entities chunk is unchanged; the animal
state byte gains values 7 sedated, 8 led and 9 being treated (older builds read them as idle). The animal care
records, trough levels and care totals follow the lifecycle totals (above). The animal's network/desync
serialisation gains condition, condition days, carer, home tile and escaped days.
  The network stream version is 7.

Zoo fork, M21 (park version stays 66; zoo chunk schema 10, D-3109). The entities chunk is unchanged; the animal state
byte gains value 10 flying (older builds read it as idle). After the schema-9 motion records the zoo chunk holds the
flight records, one per animal in the air in entity list (id) order: `uint16 count`, then per record the animal id
(`uint16`), the segment's from and to positions (six `int32`: x, y, z each), the ceiling (`int32`), the ticks flown and
the ticks of the segment (two `uint16`), the arc (`int16`) and the landing purpose (`uint8`: 1 roaming, 2 going to food,
5 going to water). Records must be sorted by id and no more than the animals allowed; one that is not a followable
segment is dropped and the bird stands where it is. A schema-9 or older park has none. Like the motion records, the
flight fields stay out of the animal's desync serialisation, so the network stream version stays 7 (D-2706).
Exhibit kind, swimming and perches are derived from the map and species and are never saved.

Zoo fork, M23 (park version stays 66; zoo chunk schema 11, D-3331). The entities chunk is unchanged. After the schema-10
flight records the zoo chunk holds the encounter state, in this order:
  animal encounter records:   uint32 count, then per record the animal id (`uint16`), encounters-today (`uint8`) and
                              stress (`uint8`). Non-zero rows only, sorted by id, no repeats, at most 1000. Stress above
                              32 is clamped on load. `Animal::encountersToday` and `Animal::stress` live here, not in
                              the entities chunk.
  kiosk records:              uint32 count (at most 4096), then per record, sorted by key (tile y, tile x, z, edge)
                              with no repeats: tile x and y (`int32`), base z (`int32`), edge (`uint8`, 0-3), the
                              queue (`uint32` count of at most 4, then the guest ids, `uint16`, front first; the
                              order is the queue and is never sorted), phase (`uint8`: 0 idle, 1 waiting for animal,
                              2 in session), phase ticks (`uint16`), host keeper id (`uint16`, null when none),
                              serving animal id (`uint16`, null when none) and stint (`uint8`).
  served guests:              uint32 count, then guest ids (`uint16`), sorted, no repeats: guests who have had an
                              encounter this visit.
  totals:                     encounters sold and host ticks (two `uint32`).
Small integers are stored as 32 bits, as in the older schemas. A queue over four, an unknown phase or edge, unsorted or repeated records, or more animal records than animals allowed
refuses the file. After the read, guests who have left are dropped from queues (and a guest queued twice keeps its first
place) and from the served set, a host that is not a living zookeeper or a serving animal that no longer exists is
cleared, a session that lost its host, its animal or its queue falls back to idle with its clock reset, and a kiosk left
with no queue and no host is dropped. A schema-10 or older park has no encounter state. Like the motion remainder, none
of this is in the animal's desync serialisation, so the network stream version stays 7 (D-2706).

Zoo fork, M24 (park version stays 66; zoo chunk schema 12, D-3417). The entities and rides chunks are unchanged; the
aquarium building is an ordinary ride. After the schema-11 encounter totals the zoo chunk holds the aquarium records:
  aquarium records:           uint32 count (at most 1000), then per record, sorted by ride id with no repeats: ride id
                              (`uint16`), service keeper id (`uint16`, null when none), service tick (`uint32`, the tick the keeper's
                              current tank started), visits (`uint32`), donations
                              (`int64`, tenths of a pound), escapes (`uint32`), then the tanks (`uint32` count of at
                              most 6, in the order they were added). Each tank: kind (`uint8`: 0 reef, 1 jellyfish,
                              2 shark tunnel, 3 octopus den), water, food and den security (`uint8` each, 255 full),
                              then the stock rows (`uint32` count, then per row the species object index (`uint16`)
                              and count (`uint16`)), sorted by species with no repeats and no zero counts.
An unsorted or repeated record, an unknown kind, more than six tanks, an unsorted, repeated or empty stock row, or a
tank stocked past its capacity (from the loaded species' sizes) refuses the file. After the read, a record whose ride
is gone or is not an aquarium is dropped, stock rows naming anything but a loaded tank species are dropped, and a
service keeper that is not a zookeeper in `servicingTanks` is cleared. A schema-11 or older park has no aquarium state. None of this is in
the desync snapshot (D-2706); the new tank and stock game actions move the network stream version to 8.


## Tile Element

tile-element-base:
  type:                     uint8
  flags:                    uint8
  base-z:                   uint8
  clear-z:                  uint8

surface-element:
  slope:                    uint8
  water-height:             uint8
  ownership:                uint8
  grass-length:             uint8
  surface-object-id:        uint8
  edge-object-id:           uint8
  (spare: 6)

footpath-element:
  object-id:                uint16
  edges:                    uint8
  flags2:                   uint8
  addition:                 uint16
  addition-status:          uint8
  station-index:            uint8
  ride-index:               uint32
  (spare: -2)

track-element:
  type:                     uint16          (straight, 25 deg up, brakes etc.)
  sequence:                 uint8
  style:                    uint8           (wooden, intamin, b&m etc.)
  station-index:            uint8
  colour:                   uint8
  flags:                    uint8           (station / on-ride)
  (spare: 5)

track-element (maze):
  type:                     uint16
  maze-entry:               uint16
  (spare: 8)

entrance-element:
  object-id:                uint16
  footpath-object-id:       uint16
  ride-index:               uint32
  station-index:            uint8
  type:                     uint8
  (spare: 2)

scenery-element:
  object-id:                uint32
  age:                      uint8
  colours:                  uint8[2]
  (spare: 5)

scenery-large-element:
  object-id:                uint32
  colour:                   uint8[3]

wall-element:
  object-id:                uint32
  colours:                  uint8[3]
  animation:                uint8
  banner-index:             uint32
  (spare: 0)

banner-element:
  object-id:                uint16
  index:                    uint32
  flags:                    uint8
  position:                 uint8
  (spare: 4)


## Limits

Ride index:                     uint32
Banner index:                   uint32
Station index:                  uint8

Ride object index:              uint16
Terrain (surface) object index: uint8
Terrain (edge) object index:    uint8
Entrance object index:          uint16 (can be for each type if necessary)
Footpath object index:          uint16
Footpath addition object index: uint16
Scenery object index:           uint32
Scenery (large) object index:   uint32
Wall object index:              uint32
Banner object index:            uint16
