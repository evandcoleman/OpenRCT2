/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/StringTypes.h"
#include "../drawing/G1Element.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>

namespace OpenRCT2
{
    struct IPlatformEnvironment;
}

namespace OpenRCT2::OpenData
{
    constexpr const char* kEnvG1OpenPath = "ZOO_G1_OPEN_PATH";

    /**
     * Open, generated stand-ins for the RCT2 base sprites (g1 entries and `$RCT2:OBJDATA/<file>[i]` images)
     * that a minimal park draws. Produced by tools/zoo-art/make_base_gfx.py into data/zoo/g1-open and used
     * only in ZOO_NO_RCT2 mode. Every G1Element points into `pixels`, which the set owns.
     */
    struct OpenBaseGraphics
    {
        std::unique_ptr<uint8_t[]> pixels;
        std::unordered_map<uint32_t, G1Element> g1;
        // g1 slots the manifest lists as null: nothing to draw there on purpose (edge-on surfaces).
        std::unordered_set<uint32_t> blankG1;
        std::map<std::pair<std::string, int32_t>, G1Element> objData;
        // Sprite-font glyphs by fonts.dat offset (style * fontGlyphCount + slot), and the languages whose every
        // character they draw (D-2518). Empty when the manifest has no fonts section.
        std::unordered_map<uint32_t, G1Element> fonts;
        uint32_t fontGlyphCount{};
        std::vector<std::string> fontLanguages;
    };

    /**
     * Reads `<directory>/manifest.json` and the sprite sheets it names.
     * @throws std::runtime_error on a missing or malformed manifest or sheet.
     */
    OpenBaseGraphics LoadOpenBaseGraphics(const u8string& directory);

    /** $ZOO_G1_OPEN_PATH if set, otherwise `<openrct2 data dir>/zoo/g1-open`. */
    u8string FindOpenBaseGraphicsDirectory(const IPlatformEnvironment& env);

    /** Makes `graphics` the process-wide set that FindObjDataImage serves; replaces any previous set. */
    void InstallOpenBaseGraphics(std::shared_ptr<const OpenBaseGraphics> graphics);
    void ClearOpenBaseGraphics();

    /** The installed set has a sprite for g1[index]. False when no set is installed. */
    bool IsOpenG1(uint32_t index);
    /** The installed set lists g1[index] as deliberately empty. */
    bool IsIntentionallyBlank(uint32_t index);

    /** The installed set's glyph at fonts.dat `offset`, or nullptr when it has none. */
    const G1Element* FindOpenFontGlyph(uint32_t offset);
    /** Languages the installed set's font draws completely; empty when no set (or no font) is installed. */
    std::vector<std::string> OpenFontLanguages();

    /** The open replacement for `$RCT2:OBJDATA/<file>[index]`, or nullptr when there is none. */
    const G1Element* FindObjDataImage(std::string_view file, int32_t index);
} // namespace OpenRCT2::OpenData
