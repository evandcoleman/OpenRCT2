/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "BarrierSecurity.h"

#include <map>
#include <utility>

namespace OpenRCT2::Zoo
{
    std::vector<EnclosureId> UnhouseWhereBarriersAreTooWeak(
        const IEnclosureMapView& view, const EnclosureRegistry& enclosures, std::span<const EnclosureId> assignment,
        std::span<const uint8_t> strengths, const DetectorOptions& options)
    {
        std::vector<EnclosureId> result(assignment.begin(), assignment.end());
        std::map<std::pair<EnclosureId, uint8_t>, bool> secure; // one flood fill per (enclosure, strength)
        for (size_t i = 0; i < result.size() && i < strengths.size(); i++)
        {
            const auto strength = strengths[i];
            if (result[i].IsNull() || strength <= options.minBarrierStrength)
                continue;
            const auto key = std::pair{ result[i], strength };
            auto it = secure.find(key);
            if (it == secure.end())
            {
                const auto* enclosure = enclosures.get(result[i]);
                auto strong = options;
                strong.minBarrierStrength = strength;
                const bool closed = enclosure != nullptr && !enclosure->tiles.empty()
                    && DetectRegion(view, enclosure->tiles.front(), strong).enclosed;
                it = secure.emplace(key, closed).first;
            }
            if (!it->second)
                result[i] = EnclosureId::GetNull();
        }
        return result;
    }

    std::vector<EnclosureId> UnhouseWhereMoatsDoNotHold(
        const IEnclosureMapView& view, const EnclosureRegistry& enclosures, std::span<const EnclosureId> assignment,
        std::span<const uint8_t> isSwimmer, const DetectorOptions& options)
    {
        std::vector<EnclosureId> result(assignment.begin(), assignment.end());
        auto swimmersCross = options;
        swimmersCross.moats = MoatMode::blockDryOnly;
        std::map<EnclosureId, bool> holds; // one flood fill per enclosure
        for (size_t i = 0; i < result.size() && i < isSwimmer.size(); i++)
        {
            if (result[i].IsNull() || isSwimmer[i] == 0 || options.moats != MoatMode::blockAll)
                continue;
            auto it = holds.find(result[i]);
            if (it == holds.end())
            {
                const auto* enclosure = enclosures.get(result[i]);
                const bool closed = enclosure != nullptr && !enclosure->tiles.empty()
                    && DetectRegion(view, enclosure->tiles.front(), swimmersCross).enclosed;
                it = holds.emplace(result[i], closed).first;
            }
            if (!it->second)
                result[i] = EnclosureId::GetNull();
        }
        return result;
    }

    std::vector<EnclosureId> UnhouseFliersOutsideAviaries(
        const EnclosureRegistry& enclosures, std::span<const EnclosureId> assignment, std::span<const uint8_t> isFlier)
    {
        std::vector<EnclosureId> result(assignment.begin(), assignment.end());
        for (size_t i = 0; i < result.size() && i < isFlier.size(); i++)
        {
            if (result[i].IsNull() || isFlier[i] == 0)
                continue;
            const auto* enclosure = enclosures.get(result[i]);
            if (enclosure == nullptr || enclosure->kind != ExhibitKind::aviary)
                result[i] = EnclosureId::GetNull();
        }
        return result;
    }
} // namespace OpenRCT2::Zoo
