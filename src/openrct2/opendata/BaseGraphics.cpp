/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "BaseGraphics.h"

#include "../Diagnostic.h"
#include "../PlatformEnvironment.h"
#include "../SpriteIds.h"
#include "../core/Imaging.h"
#include "../core/Json.hpp"
#include "../core/Path.hpp"
#include "../drawing/ImageImporter.h"

#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace OpenRCT2::OpenData
{
    namespace
    {
        // A sprite imported but not yet placed: `offset` is into the shared pixel pool.
        struct ImportedSprite
        {
            G1Element element;
            size_t offset{};
        };

        class SpriteImporter
        {
        public:
            explicit SpriteImporter(const u8string& directory)
                : _directory(directory)
            {
            }

            const ImportedSprite& import(const std::string& id, json_t& record)
            {
                if (auto it = _imported.find(id); it != _imported.end())
                    return it->second;

                const auto sheetName = Json::GetString(record["sheet"]);
                if (sheetName.empty())
                    throw std::runtime_error("sprite '" + id + "' names no sheet");
                const auto& sheet = loadSheet(sheetName);

                auto meta = Drawing::createImageImportMetaFromJson(record);
                // Zoomed variants point at other g1 slots and "keep" reads the RGBA sheet as indices: neither
                // is meaningful for generated sprites, so a manifest asking for them is malformed.
                if (meta.zoomedOffset != 0)
                    throw std::runtime_error("sprite '" + id + "' sets a zoom offset");
                if (meta.palette != Drawing::Palette::openRCT2)
                    throw std::runtime_error("sprite '" + id + "' sets a palette mode");
                requireRectInsideSheet(id, meta, sheet);
                const auto result = Drawing::ImageImporter{}.Import(sheet, meta);

                ImportedSprite sprite;
                sprite.element = result.Element;
                sprite.offset = _pool.size();
                _pool.insert(_pool.end(), result.Buffer.begin(), result.Buffer.end());
                return _imported.emplace(id, sprite).first->second;
            }

            std::unique_ptr<uint8_t[]> releasePool()
            {
                auto pixels = std::make_unique<uint8_t[]>(_pool.empty() ? 1 : _pool.size());
                std::copy(_pool.begin(), _pool.end(), pixels.get());
                return pixels;
            }

        private:
            // ImageImporter::GetPixels does no bounds checking, so a manifest rect is validated here.
            // A zero size means "the rest of the sheet", as in the importer.
            static void requireRectInsideSheet(const std::string& id, const Drawing::ImageImportMeta& meta, const Image& sheet)
            {
                const int64_t x = meta.srcOffset.x;
                const int64_t y = meta.srcOffset.y;
                const int64_t width = meta.srcSize.width == 0 ? static_cast<int64_t>(sheet.Width) : meta.srcSize.width;
                const int64_t height = meta.srcSize.height == 0 ? static_cast<int64_t>(sheet.Height) : meta.srcSize.height;
                if (x < 0 || y < 0 || meta.srcSize.width < 0 || meta.srcSize.height < 0 || x + width > sheet.Width
                    || y + height > sheet.Height)
                    throw std::runtime_error("sprite '" + id + "' has a source rectangle outside its sheet");
            }

            const Image& loadSheet(const std::string& name)
            {
                if (auto it = _sheets.find(name); it != _sheets.end())
                    return it->second;
                // The manifest is data from disk: keep sheets inside the directory.
                if (name.find("..") != std::string::npos || name.empty() || name.front() == '/')
                    throw std::runtime_error("sheet path '" + name + "' escapes the base graphics directory");
                auto image = Imaging::ReadFromFile(Path::Combine(_directory, name), ImageFormat::png32);
                return _sheets.emplace(name, std::move(image)).first->second;
            }

            const u8string& _directory;
            std::map<std::string, Image> _sheets;
            std::map<std::string, ImportedSprite> _imported;
            std::vector<uint8_t> _pool;
        };

        // Calls fn(index, spriteId) for every non-null slot and onBlank(index) for every null one of a `[{"start": n, "sprites": [...]}]` list.
        template<typename Fn, typename BlankFn>
        void ForEachSlot(const json_t& ranges, Fn&& fn, BlankFn&& onBlank)
        {
            if (!ranges.is_array())
                throw std::runtime_error("expected an array of {start, sprites} ranges");
            for (const auto& range : ranges)
            {
                if (!range.is_object() || !range.contains("start") || !range.at("start").is_number_integer()
                    || !range.contains("sprites") || !range.at("sprites").is_array())
                    throw std::runtime_error("range needs an integer start and a sprites array");
                const auto start = range.at("start").get<int32_t>();
                if (start < 0)
                    throw std::runtime_error("range start must not be negative");
                int32_t index = start;
                for (const auto& id : range.at("sprites"))
                {
                    if (id.is_string())
                        fn(index, id.get<std::string>());
                    else
                        onBlank(index);
                    index++;
                }
            }
        }

        // The manifest's `fonts` section (D-2518): {"glyphCount": n, "ranges": [...], "languages": ["en-GB", ...]}.
        // Offsets index fonts.dat (style * glyphCount + slot) and must stay inside its three styles.
        template<typename SpriteFor>
        void ReadFonts(
            const json_t& section, SpriteFor&& spriteFor, std::vector<std::pair<uint32_t, ImportedSprite>>& fonts,
            uint32_t& glyphCount, std::vector<std::string>& languages)
        {
            constexpr int32_t kStyles = 3;
            if (!section.is_object() || !section.contains("glyphCount") || !section.at("glyphCount").is_number_integer()
                || !section.contains("ranges") || !section.contains("languages") || !section.at("languages").is_array())
                throw std::runtime_error("fonts needs an integer glyphCount, ranges and a languages array");
            const auto count = section.at("glyphCount").get<int32_t>();
            if (count <= 0 || count > 0xFFFF)
                throw std::runtime_error("fonts glyphCount is out of range");
            glyphCount = static_cast<uint32_t>(count);
            ForEachSlot(
                section.at("ranges"),
                [&](int32_t offset, const std::string& id) {
                    if (offset >= count * kStyles)
                        throw std::runtime_error("font glyph offset is past the third style");
                    fonts.emplace_back(static_cast<uint32_t>(offset), spriteFor(id));
                },
                [](int32_t) {});
            for (const auto& language : section.at("languages"))
            {
                if (!language.is_string() || language.get<std::string>().empty())
                    throw std::runtime_error("fonts languages must be locale names");
                languages.push_back(language.get<std::string>());
            }
        }

        std::shared_ptr<const OpenBaseGraphics> _installed;
    } // namespace

    OpenBaseGraphics LoadOpenBaseGraphics(const u8string& directory)
    {
        auto manifest = Json::ReadFromFile(Path::Combine(directory, "manifest.json"));
        if (!manifest.is_object() || !manifest.contains("sprites") || !manifest["sprites"].is_object())
            throw std::runtime_error("manifest.json has no sprites object");

        SpriteImporter importer(directory);
        auto& sprites = manifest["sprites"];
        auto spriteFor = [&](const std::string& id) -> const ImportedSprite& {
            auto it = sprites.find(id);
            if (it == sprites.end())
                throw std::runtime_error("manifest references unknown sprite '" + id + "'");
            return importer.import(id, *it);
        };

        std::vector<std::pair<uint32_t, ImportedSprite>> g1;
        if (!manifest.contains("g1"))
            throw std::runtime_error("manifest.json has no g1 ranges");
        std::vector<uint32_t> blankG1;
        ForEachSlot(
            manifest.at("g1"),
            [&](int32_t index, const std::string& id) { g1.emplace_back(static_cast<uint32_t>(index), spriteFor(id)); },
            [&](int32_t index) { blankG1.push_back(static_cast<uint32_t>(index)); });
        std::vector<std::pair<std::pair<std::string, int32_t>, ImportedSprite>> objData;
        if (manifest.contains("objdata") && manifest["objdata"].is_object())
        {
            for (auto& [file, ranges] : manifest["objdata"].items())
            {
                ForEachSlot(
                    ranges,
                    [&](int32_t index, const std::string& id) {
                        objData.emplace_back(std::make_pair(file, index), spriteFor(id));
                    },
                    [](int32_t) {});
            }
        }

        std::vector<std::pair<uint32_t, ImportedSprite>> fonts;
        uint32_t fontGlyphCount = 0;
        std::vector<std::string> fontLanguages;
        if (manifest.contains("fonts"))
            ReadFonts(manifest["fonts"], spriteFor, fonts, fontGlyphCount, fontLanguages);
        if (manifest.contains("fonts") && fontGlyphCount != SPR_FONTS_GLYPH_COUNT)
        {
            // Built for another sprite-font layout, every glyph would land in the wrong slot: load the set without its
            // font, so every language falls back to TrueType (M15 review, D-2520).
            LOG_WARNING(
                "open base graphics: font glyphCount %u is not the engine's %u; using TrueType", fontGlyphCount,
                static_cast<uint32_t>(SPR_FONTS_GLYPH_COUNT));
            fonts.clear();
            fontLanguages.clear();
            fontGlyphCount = 0;
        }

        OpenBaseGraphics result;
        result.pixels = importer.releasePool();
        auto place = [&](const ImportedSprite& sprite) {
            auto element = sprite.element;
            element.offset = result.pixels.get() + sprite.offset;
            return element;
        };
        for (const auto& [index, sprite] : g1)
            result.g1[index] = place(sprite);
        // A slot a later range fills is not blank, whatever an earlier one said.
        for (const auto index : blankG1)
        {
            if (result.g1.count(index) == 0)
                result.blankG1.insert(index);
        }
        for (const auto& [key, sprite] : objData)
            result.objData[key] = place(sprite);
        for (const auto& [offset, sprite] : fonts)
            result.fonts[offset] = place(sprite);
        result.fontGlyphCount = fontGlyphCount;
        result.fontLanguages = std::move(fontLanguages);
        return result;
    }

    u8string FindOpenBaseGraphicsDirectory(const IPlatformEnvironment& env)
    {
        if (const char* override = std::getenv(kEnvG1OpenPath); override != nullptr && override[0] != '\0')
            return u8string{ override };
        return Path::Combine(env.GetDirectoryPath(DirBase::openrct2), "zoo", "g1-open");
    }

    void InstallOpenBaseGraphics(std::shared_ptr<const OpenBaseGraphics> graphics)
    {
        _installed = std::move(graphics);
    }

    void ClearOpenBaseGraphics()
    {
        _installed.reset();
    }

    bool IsOpenG1(uint32_t index)
    {
        return _installed != nullptr && _installed->g1.count(index) != 0;
    }

    bool IsIntentionallyBlank(uint32_t index)
    {
        return _installed != nullptr && _installed->blankG1.count(index) != 0;
    }

    const G1Element* FindOpenFontGlyph(uint32_t offset)
    {
        if (_installed == nullptr)
            return nullptr;
        auto it = _installed->fonts.find(offset);
        return it == _installed->fonts.end() ? nullptr : &it->second;
    }

    std::vector<std::string> OpenFontLanguages()
    {
        return _installed == nullptr ? std::vector<std::string>{} : _installed->fontLanguages;
    }

    const G1Element* FindObjDataImage(std::string_view file, int32_t index)
    {
        if (_installed == nullptr)
            return nullptr;
        auto it = _installed->objData.find({ std::string(file), index });
        return it == _installed->objData.end() ? nullptr : &it->second;
    }
} // namespace OpenRCT2::OpenData
