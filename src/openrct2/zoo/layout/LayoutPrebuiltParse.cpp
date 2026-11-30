/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M31 (D-3803): the optional keys that hand a player a rundown zoo (ill animals, low needs, dung).

#include "LayoutInternal.h"

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        constexpr int64_t kMaxNeed = 255;

        std::optional<LayoutAnimalNeeds> ParseNeeds(const json_t& json, const std::string& path, ErrorSink& errors)
        {
            ObjectReader reader(json, path, errors);
            LayoutAnimalNeeds needs;
            const auto read = [&](std::string_view key, std::optional<uint8_t>& field) {
                if (const auto value = reader.integer(key, 0, kMaxNeed))
                    field = static_cast<uint8_t>(*value);
            };
            read("food", needs.food);
            read("water", needs.water);
            read("space", needs.space);
            read("enrichment", needs.enrichment);
            read("habitat", needs.habitat);
            read("social", needs.social);
            reader.finish();
            if (!reader.isValid())
                return std::nullopt;
            return needs;
        }
    } // namespace

    std::optional<LayoutAnimalState> ParseAnimalState(const json_t& json, const std::string& path, uint32_t count, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        LayoutAnimalState state;
        const auto ill = reader.integer("ill", 0, count);
        const auto health = reader.integer("health", 1, kMaxNeed);
        if (ill)
            state.ill = static_cast<uint32_t>(*ill);
        if (health)
            state.health = static_cast<uint8_t>(*health);
        if (const auto* needs = reader.get("needs"))
            state.needs = ParseNeeds(*needs, reader.pathOf("needs"), errors);
        reader.finish();
        if (!reader.isValid() || (reader.has("ill") && !ill) || (reader.has("health") && !health)
            || (reader.has("needs") && !state.needs))
            return std::nullopt;
        return state;
    }

    void CheckPenDung(const LayoutPen& pen, const std::string& path, ErrorSink& errors)
    {
        if (pen.dung > 0 && pen.animals.empty())
            errors.add(KeyPath(path, "dung"), "dung needs an animal entry to name the species");
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
