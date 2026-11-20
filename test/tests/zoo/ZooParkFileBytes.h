/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// Byte-level access to a saved park in memory, for save tests that rewrite a field (a schema word) and reseal the file.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <openrct2/core/Crypt.h>
#include <openrct2/core/MemoryStream.h>

namespace OpenRCT2::ZooTest
{
    inline uint8_t* MutableBytes(MemoryStream& ms)
    {
        return static_cast<uint8_t*>(const_cast<void*>(ms.GetData()));
    }

    // Offset of a chunk's entry in the chunk table, or 0 when absent.
    inline size_t FindChunkEntry(const MemoryStream& ms, uint32_t chunkId)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20;
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        uint32_t numChunks{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        for (uint32_t i = 0; i < numChunks; i++)
        {
            const size_t entry = kHeaderSize + i * kChunkEntrySize;
            uint32_t id{};
            std::memcpy(&id, bytes + entry, sizeof(id));
            if (id == chunkId)
                return entry;
        }
        return 0;
    }

    // Offset of a chunk's data inside an uncompressed park file, or 0 when absent.
    inline size_t FindChunkData(const MemoryStream& ms, uint32_t chunkId)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20; // id u32, offset u64, length u64
        const auto entry = FindChunkEntry(ms, chunkId);
        if (entry == 0)
            return 0;
        const auto* bytes = static_cast<const uint8_t*>(ms.GetData());
        uint32_t numChunks{};
        uint64_t offset{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        std::memcpy(&offset, bytes + entry + sizeof(uint32_t), sizeof(offset));
        return kHeaderSize + numChunks * kChunkEntrySize + offset;
    }

    inline void WriteWord(MemoryStream& ms, size_t offset, uint32_t value)
    {
        std::memcpy(MutableBytes(ms) + offset, &value, sizeof(value));
    }

    inline uint32_t ReadWord(const MemoryStream& ms, size_t offset)
    {
        uint32_t value{};
        std::memcpy(&value, static_cast<const uint8_t*>(ms.GetData()) + offset, sizeof(value));
        return value;
    }

    // Rewrites the FNV-1a checksum in the header after the payload has been patched.
    inline void ResealParkFile(MemoryStream& ms)
    {
        constexpr size_t kHeaderSize = 64;
        constexpr size_t kNumChunksOffset = 12;
        constexpr size_t kChunkEntrySize = 20;
        constexpr size_t kChecksumOffset = 36; // after magic, versions, chunk count, sizes, compression
        auto* bytes = MutableBytes(ms);
        uint32_t numChunks{};
        std::memcpy(&numChunks, bytes + kNumChunksOffset, sizeof(numChunks));
        const size_t dataStart = kHeaderSize + numChunks * kChunkEntrySize;
        const auto checksum = Crypt::FNV1a(bytes + dataStart, ms.GetLength() - dataStart);
        std::memcpy(bytes + kChecksumOffset, checksum.data(), checksum.size());
    }
} // namespace OpenRCT2::ZooTest
