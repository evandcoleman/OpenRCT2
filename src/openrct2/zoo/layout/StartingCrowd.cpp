/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "StartingCrowd.h"

#include "SplitMix64.h"

#include <algorithm>
#include <tuple>

namespace OpenRCT2::Zoo::Layout
{
    namespace
    {
        // Keeps the crowd's stream apart from the scatter's, which is seeded from the layout's other values.
        constexpr uint64_t kCrowdSalt = 0x43524F5744ULL; // "CROWD"

        bool RowMajorBefore(const TileCoordsXYZ& a, const TileCoordsXYZ& b)
        {
            return std::tie(a.y, a.x, a.z) < std::tie(b.y, b.x, b.z);
        }

        bool SameNode(const TileCoordsXYZ& a, const TileCoordsXYZ& b)
        {
            return a.x == b.x && a.y == b.y && a.z == b.z;
        }
    } // namespace

    std::vector<CrowdSpot> PlanStartingCrowd(
        std::span<const TileCoordsXYZ> candidates, uint32_t count, const std::array<uint32_t, 2>& seed)
    {
        std::vector<TileCoordsXYZ> nodes(candidates.begin(), candidates.end());
        std::sort(nodes.begin(), nodes.end(), RowMajorBefore);
        nodes.erase(std::unique(nodes.begin(), nodes.end(), SameNode), nodes.end());
        if (nodes.empty())
            return {};

        SplitMix64 random((static_cast<uint64_t>(seed[0]) << 32 | seed[1]) ^ kCrowdSalt);
        // Fisher-Yates, from the end.
        for (size_t i = nodes.size() - 1; i > 0; i--)
            std::swap(nodes[i], nodes[random.next() % (i + 1)]);

        std::vector<CrowdSpot> spots;
        spots.reserve(count);
        for (uint32_t i = 0; i < count; i++)
        {
            const auto offsetX = static_cast<int32_t>(random.next() % kCrowdOffsetSpan);
            const auto offsetY = static_cast<int32_t>(random.next() % kCrowdOffsetSpan);
            spots.push_back({ nodes[i % nodes.size()], kCrowdOffsetMin + offsetX, kCrowdOffsetMin + offsetY });
        }
        return spots;
    }
} // namespace OpenRCT2::Zoo::Layout
