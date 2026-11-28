/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Json.hpp"
#include "../../world/map_generator/HeightMap.hpp"
#include "ParkLayout.h"

#include <functional>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct IObjectRepository;
}

namespace OpenRCT2::Zoo::Layout
{
    // Reads the heightmap PNG at `absolutePath` into a height map; throws on any failure.
    using HeightmapReader = std::function<World::MapGenerator::HeightMap(const std::string& absolutePath)>;

    // The default reader: decodes a PNG with the engine's imaging code. Refuses a path whose real location (symlinks
    // resolved) is outside `layoutDir`.
    HeightmapReader PngHeightmapReader(const std::string& layoutDir);

    struct ParsedLayout
    {
        ParkLayout layout;
        // Empty when the layout is valid. At most kMaxLayoutErrors, in the order found.
        std::vector<LayoutError> errors;
    };

    /**
     * Schema v1 (D-3700): reads a layout document, and checks everything that needs no game objects. Strict: an unknown
     * key, a wrong type or an out-of-range number is an error naming its JSON path. Every error is collected, not only the
     * first. The semantic checks (overlaps, pen limits, terrain under paths, water) run once the whole document has read
     * cleanly; `readHeightmap` is called at most once, for the file's heightmap, with an absolute path that stays inside
     * `layoutDir`.
     */
    [[nodiscard]] ParsedLayout ParseLayout(
        const json_t& document, const std::string& layoutDir, const HeightmapReader& readHeightmap);

    // Parses with the PNG reader for `layoutDir`.
    [[nodiscard]] ParsedLayout ParseLayout(const json_t& document, const std::string& layoutDir);

    // Reads the file and parses it. A file that cannot be read or is not JSON is one error with the path `$`.
    [[nodiscard]] ParsedLayout ParseLayoutFile(const std::string& layoutPath);

    // "<file>: <json path>: <message>", the CLI's and the tests' form.
    [[nodiscard]] std::string FormatLayoutError(const std::string& file, const LayoutError& error);

    /**
     * The object pass (D-3710): every object id in the layout must exist in the repository with the type its place
     * needs (a species is a `zoo.animal.*` animal object, a barrier a wall, a surface a terrain surface, a shop a ride,
     * and so on). Pure schema errors come from ParseLayout; this needs the object repository. Every error is collected.
     */
    [[nodiscard]] std::vector<LayoutError> CheckLayoutObjects(const ParkLayout& layout, const IObjectRepository& repository);
} // namespace OpenRCT2::Zoo::Layout
