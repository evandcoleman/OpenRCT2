/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M15 step 11 (D-2518): in ZOO_NO_RCT2 mode the sprite font comes from the open set, not fonts.dat. Every character
// of every language the set lists maps, through the engine's own codepoint table, to an open glyph in all three
// styles; any other sprite-font language falls back to TrueType. The glyph art is guarded in test_font.py.

#include "ZooTestData.h"
#include "ZooTestFixture.h"

#include <array>

#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/CodepointView.hpp>
#include <openrct2/core/UnicodeChar.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/Font.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/interface/FontFamilies.h>
#include <openrct2/interface/Fonts.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/LocalisationService.h>
#include <openrct2/opendata/BaseGraphics.h>
#include <openrct2/opendata/OpenDataRuntime.h>
#include <algorithm>
#include <set>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::OpenData;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::ZooTest;

namespace
{
    class ScopedEnv
    {
    public:
        ScopedEnv(const char* name, const std::string& value)
            : _name(name)
        {
            if (const char* old = std::getenv(name))
                _old = old, _hadOld = true;
            setenv(name, value.c_str(), 1);
        }
        ~ScopedEnv()
        {
            if (_hadOld)
                setenv(_name, _old.c_str(), 1);
            else
                unsetenv(_name);
        }

    private:
        const char* _name;
        std::string _old;
        bool _hadOld{};
    };

    // Characters of a language file's strings, outside {FORMAT_TOKENS}.
    std::set<char32_t> LanguageCodepoints(const std::string& locale)
    {
        std::ifstream file(std::string(ZOO_SOURCE_DATA_DIR) + "/../language/" + locale + ".txt");
        EXPECT_TRUE(file.good()) << locale;
        std::set<char32_t> out;
        std::string line;
        while (std::getline(file, line))
        {
            const auto colon = line.find(':');
            if (line.rfind("STR_", 0) != 0 || colon == std::string::npos)
                continue;
            bool inToken = false;
            for (const char32_t cp : CodepointView(std::string_view(line).substr(colon + 1)))
            {
                if (cp == U'{')
                    inToken = true;
                else if (cp == U'}')
                    inToken = false;
                else if (!inToken && cp >= 0x20)
                    out.insert(cp);
            }
        }
        return out;
    }

    // Glyphs the format tokens insert ({UP}, {TICK}, ...), which language files never spell out.
    constexpr UnicodeChar kTokenGlyphs[] = {
        UnicodeChar::up,       UnicodeChar::down,      UnicodeChar::left,  UnicodeChar::right,
        UnicodeChar::smallUp,  UnicodeChar::smallDown, UnicodeChar::tick,  UnicodeChar::cross,
        UnicodeChar::road,     UnicodeChar::railway,   UnicodeChar::air,   UnicodeChar::water,
        UnicodeChar::eye,      UnicodeChar::euro,      UnicodeChar::bullet, UnicodeChar::quoteOpen,
        UnicodeChar::quoteClose,
    };

    bool IsSpace(char32_t cp)
    {
        return cp == U' ' || cp == 0xA0 || cp == 0x202F;
    }
} // namespace

class ZooFont : public ZooTestFixture
{
protected:
    void SetUp() override
    {
        ZooTestFixture::SetUp();
        gOpenRCT2NoGraphics = false;
    }
    void TearDown() override
    {
        GfxUnloadG2PalettesFontsTracks();
        GfxUnloadG1();
        gOpenRCT2NoGraphics = true;
        ZooTestFixture::TearDown();
    }

    void LoadOpenMode()
    {
        ASSERT_TRUE(GfxLoadG1(context->GetPlatformEnvironment()));
        GfxLoadG2PalettesFontsTracks();
        FontSpriteInitialiseCharacters();
    }
};

TEST_F(ZooFont, OpenModeTakesEveryGlyphFromTheOpenSet)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    size_t open_glyphs = 0;
    for (uint32_t offset = 0; offset < kFontsDatSpriteCount; offset++)
    {
        const G1Element* drawn = GfxGetG1Element(static_cast<ImageIndex>(SPR_FONTS_BEGIN + offset));
        ASSERT_NE(drawn, nullptr) << offset;
        if (const G1Element* glyph = FindOpenFontGlyph(offset))
        {
            open_glyphs++;
            EXPECT_EQ(drawn->offset, glyph->offset) << offset;
            EXPECT_EQ(drawn->width, glyph->width) << offset;
        }
        else
        {
            // Not in the set (Cyrillic): drawn as the open '?' of its style, never as a fonts.dat glyph.
            const auto style = offset / SPR_FONTS_GLYPH_COUNT;
            const G1Element* question = FindOpenFontGlyph(style * SPR_FONTS_GLYPH_COUNT + FontSpriteGetCodepointOffset('?'));
            ASSERT_NE(question, nullptr) << offset;
            EXPECT_EQ(drawn->offset, question->offset) << offset;
        }
    }
    EXPECT_GT(open_glyphs, 3u * 200u);
}

// M15 review (a): a character the sprite font has a slot for but the open set does not draw (a Cyrillic park name
// typed in an open-font language) shows upstream's '?' in every style, with its width, not an invisible glyph.
TEST_F(ZooFont, AnUndrawnCharacterShowsAsAQuestionMark)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    constexpr char32_t kZhe = 0x0416; // Cyrillic capital Zhe
    const auto zheOffset = FontSpriteGetCodepointOffset(kZhe);
    ASSERT_NE(zheOffset, FontSpriteGetCodepointOffset('?')) << "the sprite font has a slot for it";
    for (const auto style : kFontStyles)
    {
        const auto base = EnumValue(style) * SPR_FONTS_GLYPH_COUNT;
        ASSERT_EQ(FindOpenFontGlyph(base + zheOffset), nullptr) << "the open set draws no Cyrillic";
        const G1Element* zhe = GfxGetG1Element(FontSpriteGetCodepointSprite(style, kZhe));
        const G1Element* question = GfxGetG1Element(FontSpriteGetCodepointSprite(style, '?'));
        ASSERT_NE(zhe, nullptr);
        ASSERT_NE(question, nullptr);
        EXPECT_EQ(zhe->offset, question->offset) << EnumValue(style);
        EXPECT_EQ(FontSpriteGetCodepointWidth(style, kZhe), FontSpriteGetCodepointWidth(style, '?')) << EnumValue(style);
    }
}

TEST_F(ZooFont, ListedLanguagesDrawEveryCharacterWithOpenGlyphs)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    const auto languages = OpenFontLanguages();
    ASSERT_NE(std::find(languages.begin(), languages.end(), "en-GB"), languages.end());
    for (const auto& locale : languages)
    {
        auto codepoints = LanguageCodepoints(locale);
        for (const auto token : kTokenGlyphs)
            codepoints.insert(EnumValue(token));
        for (const char32_t cp : codepoints)
        {
            const auto slot = FontSpriteGetCodepointOffset(static_cast<int32_t>(cp));
            EXPECT_TRUE(cp == U'?' || slot != U'?' - 32) << locale << ": U+" << std::hex << +cp << " has no slot";
            for (const auto style : kFontStyles)
            {
                const auto offset = static_cast<uint32_t>(EnumValue(style) * SPR_FONTS_GLYPH_COUNT + slot);
                const G1Element* glyph = FindOpenFontGlyph(offset);
                EXPECT_NE(glyph, nullptr) << locale << ": U+" << std::hex << +cp << " style " << +EnumValue(style);
                if (glyph != nullptr && !IsSpace(cp))
                    EXPECT_GT(FontSpriteGetCodepointWidth(style, static_cast<int32_t>(cp)), 1) << std::hex << +cp;
            }
        }
    }
}

TEST_F(ZooFont, GlyphPixelsAreTheTextPaletteRoles)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    for (const auto style : kFontStyles)
    {
        PaletteIndex bits[32 * 32];
        std::fill(std::begin(bits), std::end(bits), PaletteIndex::transparent);
        RenderTarget rt;
        rt.bits = bits;
        rt.width = 32;
        rt.height = 32;
        GfxDrawSpriteSoftware(rt, ImageId(FontSpriteGetCodepointSprite(style, 'A').GetIndex()), { 8, 8 });
        std::set<uint8_t> seen;
        for (const auto px : bits)
            if (px != PaletteIndex::transparent)
                seen.insert(EnumValue(px));
        EXPECT_EQ(seen, (std::set<uint8_t>{ 1, 2, 3 })) << "style " << +EnumValue(style);
    }
}

TEST_F(ZooFont, NoRct2ModeUsesTheSpriteFontOnlyForListedLanguages)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    EXPECT_EQ(FontFamilyForLanguage(kFamilyOpenRCT2Sprite, "en-GB"), kFamilyOpenRCT2Sprite);
    EXPECT_EQ(FontFamilyForLanguage(kFamilyOpenRCT2Sprite, "ru-RU"), &TTFFamilySansSerif);
    EXPECT_EQ(FontFamilyForLanguage(&TTFFamilyJapanese, "ja-JP"), &TTFFamilyJapanese);
}

TEST_F(ZooFont, LoadingTheOpenSetRepicksTheFontTheLanguageChoseWithoutIt)
{
    // The app opens the language (and picks its font) before LoadBaseGraphics installs the open set. Without the
    // set the language list is empty, so the pick falls back to TrueType; installing the font must undo that.
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    auto& localisation = context->GetLocalisationService();
    localisation.OpenLanguage(LANGUAGE_ENGLISH_UK);
    localisation.UseTrueTypeFont(true);
    LoadOpenMode();
    EXPECT_FALSE(localisation.UseTrueTypeFont());
}

TEST_F(ZooFont, StandardModeKeepsTheLanguageFamily)
{
    EXPECT_EQ(FontFamilyForLanguage(kFamilyOpenRCT2Sprite, "ru-RU"), kFamilyOpenRCT2Sprite);
}

// M20: unloading the graphics leaves no element behind. The unload functions cleared each table's elements but kept its
// header's entry count, and GfxGetG1Element bounds-checks against that count, so after an unload it handed back a
// pointer into an empty table: the next ride object loaded with graphics on (RideObject::Load measures its car sprites,
// reading remap palette 0) crashed on it, in whichever test came after this suite.
TEST_F(ZooFont, UnloadingTheGraphicsLeavesNoStaleElement)
{
    ScopedEnv noRct2(kEnvNoRCT2, "1");
    ScopedEnv open(kEnvG1OpenPath, G1OpenPath());
    LoadOpenMode();
    // Not a table's first entry: &elements[0] of an emptied table is null anyway, so only a later one shows the fault.
    const std::array<ImageIndex, 4> images = { SPR_G2_BEGIN + 1, SPR_PALETTE_BLACK, SPR_FONTS_BEGIN + 1, SPR_TRACKS_BEGIN + 1 };
    for (const auto image : images)
        ASSERT_NE(GfxGetG1Element(image), nullptr) << "loaded: " << image;
    GfxUnloadG2PalettesFontsTracks();
    GfxUnloadG1();
    for (const auto image : images)
        EXPECT_EQ(GfxGetG1Element(image), nullptr) << "unloaded: " << image;
    EXPECT_EQ(GfxGetG1Element(1), nullptr);
}
