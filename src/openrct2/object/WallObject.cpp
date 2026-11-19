/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "WallObject.h"

#include "../core/Guard.hpp"
#include "../core/IStream.hpp"
#include "../core/Json.hpp"
#include "../drawing/Drawing.h"
#include "../drawing/ScrollingText.h"
#include "../interface/Cursors.h"
#include "../interface/ScreenCoords.hpp"
#include "../localisation/Language.h"

#include <algorithm>
#include <limits>

namespace OpenRCT2
{
    static constexpr uint8_t kFlags2DoorSoundMask = 0b0110;
    static constexpr uint8_t kFlags2DoorSoundShift = 1;

    namespace
    {
        constexpr int64_t kMaxBarrierStrength = std::numeric_limits<uint8_t>::max();

        uint8_t DefaultBarrierStrength(WallSceneryFlags flags)
        {
            return flags.has(WallSceneryFlag::isDoor) ? 0 : 1;
        }

        // properties.barrierStrength: a number clamped to 0..255; absent or not a number keeps the default.
        uint8_t ReadBarrierStrength(IReadObjectContext* context, const json_t& properties, WallSceneryFlags flags)
        {
            const auto it = properties.find("barrierStrength");
            if (it == properties.end())
                return DefaultBarrierStrength(flags);
            if (!it->is_number())
            {
                context->LogWarning(ObjectError::invalidProperty, "barrierStrength must be a number.");
                return DefaultBarrierStrength(flags);
            }
            const auto value = it->is_number_float() ? static_cast<int64_t>(it->get<double>()) : it->get<int64_t>();
            return static_cast<uint8_t>(std::clamp<int64_t>(value, 0, kMaxBarrierStrength));
        }

        // Zoo fork (M21, D-3101): properties.zooBarrier, "fence" (the default), "glass" or "net". Anything else is an error:
        // a typo must not turn a net into a fence unseen.
        std::optional<Zoo::BarrierClass> ReadZooBarrier(IReadObjectContext* context, const json_t& properties)
        {
            const auto it = properties.find("zooBarrier");
            if (it == properties.end())
                return Zoo::BarrierClass::fence;
            const auto name = it->is_string() ? it->get<std::string>() : std::string{};
            if (name == "fence")
                return Zoo::BarrierClass::fence;
            if (name == "glass")
                return Zoo::BarrierClass::glass;
            if (name == "net")
                return Zoo::BarrierClass::net;
            context->LogError(ObjectError::invalidProperty, "zooBarrier must be \"fence\", \"glass\" or \"net\".");
            return std::nullopt;
        }

        // Zoo fork (M10, D-2009): properties.colourSettings.defaultPrimary, a colour name, is the primary colour the
        // wall starts in. Absent gives none (the builder then places black, the scenery tool keeps its colour); an
        // unknown name gives none with a warning.
        std::optional<Drawing::Colour> ReadDefaultPrimaryColour(IReadObjectContext* context, const json_t& properties)
        {
            const auto settings = properties.find("colourSettings");
            if (settings == properties.end() || !settings->is_object() || !settings->contains("defaultPrimary"))
                return std::nullopt;
            const auto colour = Drawing::colourFromString(Json::GetString(settings->at("defaultPrimary")), Drawing::kColourNull);
            if (colour == Drawing::kColourNull)
            {
                context->LogWarning(ObjectError::invalidProperty, "colourSettings.defaultPrimary is not a colour name.");
                return std::nullopt;
            }
            return colour;
        }
    } // namespace

    void WallObject::ReadLegacy(IReadObjectContext* context, IStream* stream)
    {
        stream->Seek(6, STREAM_SEEK_CURRENT);
        _legacyType.tool_id = static_cast<CursorID>(stream->ReadValue<uint8_t>());
        _legacyType.flags = static_cast<WallSceneryFlags>(stream->ReadValue<uint8_t>());
        _legacyType.height = stream->ReadValue<uint8_t>();
        auto combinedFlagsAndDoorSound = stream->ReadValue<uint8_t>();
        auto doorSound = (combinedFlagsAndDoorSound & kFlags2DoorSoundMask) >> kFlags2DoorSoundShift;
        auto flags2 = combinedFlagsAndDoorSound &= ~kFlags2DoorSoundMask;
        _legacyType.flags2.holder = flags2;
        _legacyType.doorSound = static_cast<Audio::DoorSoundType>(doorSound);
        _legacyType.price = stream->ReadValue<money16>();
        _legacyType.scenery_tab_id = kObjectEntryIndexNull;
        stream->Seek(1, STREAM_SEEK_CURRENT);
        _legacyType.scrolling_mode = stream->ReadValue<uint8_t>();
        _legacyType.barrierStrength = DefaultBarrierStrength(_legacyType.flags);
        _legacyType.zooBarrier = Zoo::BarrierClass::fence;
        _legacyType.defaultPrimaryColour = std::nullopt;

        GetStringTable().Read(context, stream, ObjectStringID::name);

        RCTObjectEntry sgEntry = stream->ReadValue<RCTObjectEntry>();
        SetPrimarySceneryGroup(ObjectEntryDescriptor(sgEntry));

        GetImageTable().Read(context, stream);

        // Validate properties
        if (_legacyType.price <= 0.00_GBP)
        {
            context->LogError(ObjectError::invalidProperty, "Price can not be free or negative.");
        }

        // Autofix this object (will be turned into an official object later).
        auto identifier = GetLegacyIdentifier();
        if (identifier == "XXWLBR03")
        {
            _legacyType.doorSound = Audio::DoorSoundType::door;
        }
    }

    void WallObject::Load()
    {
        GetStringTable().Sort();
        _legacyType.name = LanguageAllocateObjectString(GetName());
        _legacyType.image = LoadImages();
    }

    void WallObject::Unload()
    {
        LanguageFreeObjectString(_legacyType.name);
        UnloadImages();

        _legacyType.name = 0;
        _legacyType.image = 0;
    }

    void WallObject::DrawPreview(Drawing::RenderTarget& rt, int32_t width, int32_t height) const
    {
        auto screenCoords = ScreenCoordsXY{ width / 2, height / 2 };

        screenCoords.x += 14;
        screenCoords.y += (_legacyType.height * 2) + 16;

        auto imageId = ImageId(_legacyType.image, Drawing::Colour::bordeauxRed);
        if (_legacyType.flags.has(WallSceneryFlag::hasSecondaryColour))
        {
            imageId = imageId.WithSecondary(Drawing::Colour::yellow);
        }

        GfxDrawSprite(rt, imageId, screenCoords);

        if (_legacyType.flags.has(WallSceneryFlag::hasGlass))
        {
            auto glassImageId = imageId.WithTransparency(Drawing::Colour::bordeauxRed).WithIndexOffset(6);
            GfxDrawSprite(rt, glassImageId, screenCoords);
        }
        else if (_legacyType.flags.has(WallSceneryFlag::isDoor))
        {
            GfxDrawSprite(rt, imageId.WithIndexOffset(1), screenCoords);
        }
    }

    void WallObject::ReadJson(IReadObjectContext* context, json_t& root)
    {
        Guard::Assert(root.is_object(), "WallObject::ReadJson expects parameter root to be object");

        auto properties = root["properties"];

        if (properties.is_object())
        {
            _legacyType.tool_id = Cursor::FromString(Json::GetString(properties["cursor"]), CursorID::fenceDown);
            _legacyType.height = Json::GetNumber<uint8_t>(properties["height"]);
            _legacyType.price = Json::GetNumber<money64>(properties["price"]);

            _legacyType.scrolling_mode = Json::GetNumber<uint8_t>(properties["scrollingMode"], kScrollingModeNone);

            SetPrimarySceneryGroup(ObjectEntryDescriptor(Json::GetString(properties["sceneryGroup"])));

            // clang-format off
        _legacyType.flags = Json::GetFlagHolder<WallSceneryFlags, WallSceneryFlag>(
            properties,
            {
                { "hasPrimaryColour",       WallSceneryFlag::hasPrimaryColour,     Json::FlagType::normal },
                { "isAllowedOnSlope",       WallSceneryFlag::cannotBuildOnSlope,   Json::FlagType::inverted },
                { "hasSecondaryColour",     WallSceneryFlag::hasSecondaryColour,   Json::FlagType::normal },
                { "hasTertiaryColour",      WallSceneryFlag::hasTertiaryColour,    Json::FlagType::normal },
                { "hasTernaryColour",       WallSceneryFlag::hasTertiaryColour,    Json::FlagType::normal },
                { "hasGlass",               WallSceneryFlag::hasGlass,             Json::FlagType::normal },
                { "isBanner",               WallSceneryFlag::isDoubleSided,        Json::FlagType::normal },
                { "isDoubleSided",          WallSceneryFlag::isDoubleSided,        Json::FlagType::normal },
                { "isDoor",                 WallSceneryFlag::isDoor,               Json::FlagType::normal },
                { "isLongDoorAnimation",    WallSceneryFlag::hasLongDoorAnimation, Json::FlagType::normal },
            });
            // clang-format on

            _legacyType.flags2 = Json::GetFlagHolder<WallSceneryFlags2, WallSceneryFlag2>(
                properties,
                {
                    { "isTransparent", WallSceneryFlag2::isTransparent },
                    // Deprecated because it did the opposite of what the name implied.
                    { "isOpaque", WallSceneryFlag2::isTransparent },
                    { "isAnimated", WallSceneryFlag2::isAnimated },
                });

            // HACK WallSceneryFlag::hasPrimaryColour actually means, has any colour but we simplify the
            //      JSON and handle this on load. We should change code base in future to reflect the JSON.
            if (!_legacyType.flags.has(WallSceneryFlag::hasPrimaryColour))
            {
                if (_legacyType.flags.hasAny(WallSceneryFlag::hasSecondaryColour, WallSceneryFlag::hasTertiaryColour))
                {
                    _legacyType.flags.set(WallSceneryFlag::hasPrimaryColour);
                    _legacyType.flags2.set(WallSceneryFlag2::disablePrimaryColour);
                }
            }

            _legacyType.barrierStrength = ReadBarrierStrength(context, properties, _legacyType.flags);
            _legacyType.zooBarrier = ReadZooBarrier(context, properties).value_or(Zoo::BarrierClass::fence);
            _legacyType.defaultPrimaryColour = ReadDefaultPrimaryColour(context, properties);

            // Door sound
            auto jDoorSound = properties["doorSound"];
            if (jDoorSound.is_number())
            {
                auto doorSound = Json::GetNumber<uint8_t>(jDoorSound);
                _legacyType.doorSound = static_cast<Audio::DoorSoundType>(doorSound);
            }
        }

        PopulateTablesFromJson(context, root);
    }
} // namespace OpenRCT2
