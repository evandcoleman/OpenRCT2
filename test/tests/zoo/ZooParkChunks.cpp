/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooParkChunks.h"

#include <array>
#include <gtest/gtest.h>
#include <cstring>
#include <openrct2/core/Compression.h>
#include <openrct2/core/IStream.hpp>
#include <openrct2/core/MemoryStream.h>

namespace OpenRCT2::ZooTest
{
    std::map<uint32_t, std::vector<uint8_t>> ParkChunks(IStream& stream)
    {
        constexpr size_t kHeaderSize = 64;
        std::array<uint8_t, kHeaderSize> header{};
        stream.Read(header.data(), header.size());
        uint32_t numChunks{};
        uint64_t uncompressedSize{};
        uint32_t compression{};
        uint64_t compressedSize{};
        std::memcpy(&numChunks, header.data() + 12, sizeof(numChunks));
        std::memcpy(&uncompressedSize, header.data() + 16, sizeof(uncompressedSize));
        std::memcpy(&compression, header.data() + 24, sizeof(compression));
        std::memcpy(&compressedSize, header.data() + 28, sizeof(compressedSize));

        struct Entry
        {
            uint32_t id;
            uint64_t offset;
            uint64_t length;
        };
        std::vector<Entry> entries;
        for (uint32_t i = 0; i < numChunks; i++)
        {
            Entry e{};
            stream.Read(&e.id, sizeof(e.id));
            stream.Read(&e.offset, sizeof(e.offset));
            stream.Read(&e.length, sizeof(e.length));
            entries.push_back(e);
        }

        MemoryStream data;
        constexpr uint32_t kGzip = 1;
        constexpr uint32_t kZstd = 2;
        if (compression == kZstd)
            Compression::zstdDecompress(stream, compressedSize, data, uncompressedSize);
        else if (compression == kGzip)
            Compression::zlibDecompress(stream, compressedSize, data, uncompressedSize, Compression::ZlibHeaderType::gzip);
        else
            data.CopyFromStream(stream, uncompressedSize);

        std::map<uint32_t, std::vector<uint8_t>> chunks;
        const auto* bytes = static_cast<const uint8_t*>(data.GetData());
        for (const auto& e : entries)
        {
            if (e.offset + e.length <= data.GetLength())
                chunks[e.id] = { bytes + e.offset, bytes + e.offset + e.length };
        }
        return chunks;
    }

    void ExpectSameParkChunks(
        std::map<uint32_t, std::vector<uint8_t>> expected, std::map<uint32_t, std::vector<uint8_t>> actual,
        const std::string& label, const std::string& hint)
    {
        expected.erase(kAuthoringChunkId);
        actual.erase(kAuthoringChunkId);
        ASSERT_FALSE(expected.empty()) << label;
        EXPECT_EQ(expected.size(), actual.size()) << label;
        for (const auto& [id, bytes] : expected)
        {
            EXPECT_TRUE(actual.contains(id) && actual.at(id) == bytes)
                << label << ": chunk 0x" << std::hex << id << " differs" << (hint.empty() ? "" : "; ") << hint;
        }
        for (const auto& entry : actual)
            EXPECT_TRUE(expected.contains(entry.first)) << label << ": chunk 0x" << std::hex << entry.first << " is extra";
    }
} // namespace OpenRCT2::ZooTest
