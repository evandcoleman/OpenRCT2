/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>
#include <stdexcept>

namespace OpenRCT2
{
    class OrcaStream;
    struct GameState_t;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    struct ZooState;

    // Park-file chunk holding ZooState (D-112). Animals themselves live in the core entities chunk.
    constexpr uint32_t kZooParkChunkId = 0x40;
    // Bumped whenever the chunk layout changes; independent of kParkFileCurrentVersion.
    // 1: next enclosure id, then enclosures (id, tiles, view edges, feed point, food stock, stats).
    // 2: then guest view cooldowns (guest, enclosure, until tick), D-805.
    // 3: then per-animal welfare records (entity id, health) and the guests-scared counter, D-1005.
    // 4: each welfare record also holds the M5 habitat and social needs, D-14xx.
    // 5: enclosure stats gain goals chosen and arrivals; then guest view histories and attraction goals, D-1508.
    // 6: then the park's feature flags (rides-enabled, uint8 0 or 1), D-1802.
    // 7: each enclosure ends with its breeding flag (uint8 0 or 1); then per-animal lifecycle records (entity id, sex,
    //    age, lifespan, pregnancy, litter, cooldown; sorted by id) and the births, deaths and sales totals, D-1903.
    // 8: then per-animal care records (entity id, condition, condition days, carer, home x, home y, escaped days; sorted
    //    by id), trough levels (x, y, base z, level; sorted by tile and z) and the care totals, D-2104.
    // 9: then per-animal motion records (entity id, Q16 move remainder, Q16 stride progress; sorted by id), D-2706.
    // 10: then per-animal flight records (birds in the air only; sorted by id), D-3109.
    // 11: then per-animal encounter records (entity id, encounters today, stress; non-zero rows, sorted by id), the
    //     encounter kiosk records (key, queue, phase, phase ticks, host, animal, stint; sorted by key), the guests
    //     served this visit (sorted) and the encounter totals, D-3331.
    // 12: then the aquarium records (ride id, service keeper, service tick, visits, donations, escapes, then up to six tanks of kind,
    //     water, food, den security and stock rows of species and count sorted by species; records sorted by ride id),
    //     D-3417.
    // 13: the aquarium record bytes are unchanged, but a tank's kind may now be any display kind the ride's house theme
    //     allows (M26, D-3734). Builds before this one refuse the file instead of misreading a terrarium as a tank. The
    //     theme is never saved: it comes from the ride's object.
    constexpr uint32_t kZooSchemaVersion = 13;
    constexpr uint32_t kZooSchemaViewCooldowns = 2;
    constexpr uint32_t kZooSchemaAnimalWelfare = 3;
    constexpr uint32_t kZooSchemaHabitatNeeds = 4;
    constexpr uint32_t kZooSchemaGuestChoice = 5;
    constexpr uint32_t kZooSchemaFeatureFlags = 6;
    constexpr uint32_t kZooSchemaLifecycle = 7;
    constexpr uint32_t kZooSchemaCare = 8;
    constexpr uint32_t kZooSchemaMotion = 9;
    constexpr uint32_t kZooSchemaFlight = 10;
    constexpr uint32_t kZooSchemaEncounters = 11;
    constexpr uint32_t kZooSchemaAquarium = 12;
    constexpr uint32_t kZooSchemaHouses = 13;
    // More trough records than this refuses the file.
    constexpr size_t kMaxTroughRecords = 1000;

    // Thrown while loading a park saved by a newer build whose zoo chunk this build cannot read.
    class UnsupportedZooSchemaException final : public std::runtime_error
    {
    public:
        explicit UnsupportedZooSchemaException(uint32_t schemaVersion);

        uint32_t schemaVersion;
    };

    /**
     * Reads or writes the zoo chunk, depending on the stream's mode. Reading replaces the
     * enclosure registry and view cooldowns (schema 1 files have none), and applies saved animal
     * health to the animals the entities chunk already loaded (schema 2 and older: animals keep the
     * full health Animal::sanitiseLoaded gave them; schema 3 and older leave habitat and social full; schema
     * 4 and older have no guest histories or goals; schema 5 and older load with rides off; schema 6 and older
     * leave every animal's lifecycle unset, for ZooModule::onPostLoad to fill in, and breeding on; schema 7 and older
     * load every animal healthy with no carer, its home where it stands if housed, and every trough full; schema 10 and older
     * load with no encounter state and every animal's encounters and stress at 0; the encounter state is cleaned of
     * guests, keepers and animals that are gone, D-3331). Guest records whose guest has left are dropped, and
     * so are goals that no longer point at a pen view edge on the map. A pre-v64 park without the chunk (upstream or
     * pre-zoo) leaves the fresh state the tiles chunk's gameStateInitAll created; a v64+ park
     * without it is rejected.
     */
    void ReadWriteZooParkChunk(OrcaStream& os, ZooState& state, GameState_t& gameState);
} // namespace OpenRCT2::Zoo
