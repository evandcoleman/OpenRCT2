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
#include <map>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct IStream;
}

namespace OpenRCT2::ZooTest
{
    // The authoring chunk holds the build date, so pins that compare generated parks skip it.
    constexpr uint32_t kAuthoringChunkId = 0x01;

    // Every chunk of a park file by id, decompressed (header and table layout as OrcaStream writes them).
    std::map<uint32_t, std::vector<uint8_t>> ParkChunks(IStream& stream);

    // Expects two parks' chunks (from ParkChunks) to be byte-identical, apart from the authoring chunk. Reports the chunk
    // count and every chunk id that differs or is missing on one side, each message starting with `label` and ending
    // with `hint` (what to do about it).
    void ExpectSameParkChunks(
        std::map<uint32_t, std::vector<uint8_t>> expected, std::map<uint32_t, std::vector<uint8_t>> actual,
        const std::string& label = {}, const std::string& hint = {});
} // namespace OpenRCT2::ZooTest
