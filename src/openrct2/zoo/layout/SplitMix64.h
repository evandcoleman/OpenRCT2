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

namespace OpenRCT2::Zoo::Layout
{
    // A local splitmix64: layout plans (scatter, the starting crowd) draw from this, never from the game's RNG.
    class SplitMix64
    {
    public:
        explicit SplitMix64(uint64_t seed)
            : _state(seed)
        {
        }

        uint64_t next()
        {
            _state += 0x9E3779B97F4A7C15ULL;
            auto z = _state;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        }

    private:
        uint64_t _state;
    };
} // namespace OpenRCT2::Zoo::Layout
