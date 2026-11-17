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
}

namespace OpenRCT2::Zoo
{
    struct ZooState;

    // Park-file chunk holding ZooState (D-112). Animals themselves live in the core entities chunk.
    constexpr uint32_t kZooParkChunkId = 0x40;
    // Bumped whenever the chunk layout changes; independent of kParkFileCurrentVersion.
    // 1: next enclosure id, then enclosures (id, tiles, view edges, feed point, food stock, stats).
    // 2: then guest view cooldowns (guest, enclosure, until tick), D-805.
    constexpr uint32_t kZooSchemaVersion = 2;
    constexpr uint32_t kZooSchemaViewCooldowns = 2;

    // Thrown while loading a park saved by a newer build whose zoo chunk this build cannot read.
    class UnsupportedZooSchemaException final : public std::runtime_error
    {
    public:
        explicit UnsupportedZooSchemaException(uint32_t schemaVersion);

        uint32_t schemaVersion;
    };

    /**
     * Reads or writes the zoo chunk, depending on the stream's mode. Reading replaces the
     * enclosure registry and view cooldowns (schema 1 files have none); a pre-v64 park without the chunk (upstream or pre-zoo) leaves the
     * fresh state the tiles chunk's gameStateInitAll created; a v64+ park without it is rejected.
     */
    void ReadWriteZooParkChunk(OrcaStream& os, ZooState& state);
} // namespace OpenRCT2::Zoo
