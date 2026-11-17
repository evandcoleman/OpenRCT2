/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalObject.h"

#include "../../core/Json.hpp"
#include "../../drawing/Drawing.h"
#include "../../interface/ScreenCoords.hpp"

#include <algorithm>
#include <string>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::array<const char*, static_cast<size_t>(AnimalAnimation::count)> kAnimationNames = {
            "walk",
            "idle",
            "eat",
        };

        constexpr int32_t kMaxAppeal = 100;
        constexpr uint8_t kMaxWalkSpeed = 2; // world units per tick (the no-teleport bound)
        constexpr int64_t kMaxSpacePerAnimal = 64;       // tiles
        constexpr int64_t kMaxEnrichmentWanted = 16;     // items
        constexpr int64_t kMaxFeedCostPerRation = 10000; // £1,000 a ration

        void LogError(IReadObjectContext* context, const std::string& message)
        {
            context->LogError(ObjectError::invalidProperty, message.c_str());
        }

        // The member `name` of `object`, or nullptr when `object` is not an object or lacks it.
        // Never use const operator[] on loaded JSON: a missing key is an assert / UB in nlohmann.
        const json_t* FindMember(const json_t& object, const char* name)
        {
            if (!object.is_object())
                return nullptr;
            const auto it = object.find(name);
            return it == object.end() ? nullptr : &*it;
        }

        // Reads an integer property that must be present and within [min, max].
        template<typename T>
        T ReadRequired(IReadObjectContext* context, const json_t& properties, const char* name, int64_t min, int64_t max)
        {
            const auto it = properties.find(name);
            if (it == properties.end() || !it->is_number_integer())
            {
                LogError(context, std::string("Animal property '") + name + "' is missing or not an integer.");
                return T{};
            }
            const auto value = it->get<int64_t>();
            if (value < min || value > max)
            {
                LogError(context, std::string("Animal property '") + name + "' is out of range.");
                return T{};
            }
            return static_cast<T>(value);
        }

        bool ReadAnimation(IReadObjectContext* context, const json_t& animations, const char* name, AnimalAnimationFrames& out)
        {
            const auto it = animations.find(name);
            if (it == animations.end() || !it->is_object())
            {
                LogError(context, std::string("Animal animation '") + name + "' is missing.");
                return false;
            }
            const auto& animation = *it;
            const auto offset = animation.find("offset");
            const auto frames = animation.find("frameOffsets");
            if (offset == animation.end() || !offset->is_number_unsigned() || frames == animation.end() || !frames->is_array()
                || frames->empty())
            {
                LogError(context, std::string("Animal animation '") + name + "' needs an offset and frameOffsets.");
                return false;
            }
            out.offset = offset->get<uint32_t>();
            out.frameOffsets.clear();
            for (const auto& frame : *frames)
            {
                if (!frame.is_number_unsigned() || frame.get<uint32_t>() > std::numeric_limits<uint8_t>::max())
                {
                    LogError(context, std::string("Animal animation '") + name + "' has an invalid frame offset.");
                    return false;
                }
                out.frameOffsets.push_back(frame.get<uint8_t>());
            }
            return true;
        }
    } // namespace

    void AnimalObject::ReadJson(IReadObjectContext* context, json_t& root)
    {
        const auto* propertiesMember = FindMember(root, "properties");
        if (propertiesMember == nullptr || !propertiesMember->is_object())
        {
            LogError(context, "Animal object has no properties.");
            return;
        }
        const auto& properties = *propertiesMember;

        _species.appeal = ReadRequired<uint8_t>(context, properties, "appeal", 0, kMaxAppeal);
        _species.price = ReadRequired<money64>(context, properties, "price", 0, std::numeric_limits<int32_t>::max());
        _species.walkSpeed = ReadRequired<uint8_t>(context, properties, "walkSpeed", 1, 16);
        if (_species.walkSpeed > kMaxWalkSpeed)
        {
            // Animals move one axis per tick; above 2 units a tick they would visibly jump.
            context->LogWarning(ObjectError::invalidProperty, "Animal walkSpeed is above 2 and was clamped to 2.");
            _species.walkSpeed = kMaxWalkSpeed;
        }
        _species.foodDecayPer128Ticks = ReadRequired<uint8_t>(context, properties, "foodDecayPer128Ticks", 0, 255);
        _species.mealSize = ReadRequired<uint8_t>(context, properties, "mealSize", 1, 255);
        _species.hungryThreshold = ReadRequired<uint8_t>(context, properties, "hungryThreshold", 0, 255);
        // M4 needs (D-1002).
        _species.thirstDecayPer128Ticks = ReadRequired<uint8_t>(context, properties, "thirstDecayPer128Ticks", 0, 255);
        _species.drinkSize = ReadRequired<uint8_t>(context, properties, "drinkSize", 1, 255);
        _species.thirstyThreshold = ReadRequired<uint8_t>(context, properties, "thirstyThreshold", 0, 255);
        _species.spacePerAnimal = ReadRequired<uint8_t>(context, properties, "spacePerAnimal", 0, kMaxSpacePerAnimal);
        _species.enrichmentWanted = ReadRequired<uint8_t>(context, properties, "enrichmentWanted", 0, kMaxEnrichmentWanted);
        _species.feedCostPerRation = ReadRequired<money64>(context, properties, "feedCostPerRation", 0, kMaxFeedCostPerRation);

        const auto* footprint = FindMember(properties, "footprint");
        if (footprint != nullptr && footprint->is_array() && footprint->size() == 2 && footprint->at(0).is_number_unsigned()
            && footprint->at(1).is_number_unsigned() && footprint->at(0).get<uint32_t>() >= 1
            && footprint->at(1).get<uint32_t>() >= 1)
        {
            // M1 animals are one tile; larger species come with multi-part painting (M5).
            _species.footprintX = static_cast<uint8_t>(std::min<uint32_t>(footprint->at(0).get<uint32_t>(), 255));
            _species.footprintY = static_cast<uint8_t>(std::min<uint32_t>(footprint->at(1).get<uint32_t>(), 255));
        }
        else
        {
            LogError(context, "Animal property 'footprint' must be [x, y] with both at least 1.");
        }

        const auto* animations = FindMember(properties, "animations");
        if (animations == nullptr || !animations->is_object())
        {
            LogError(context, "Animal object has no animations.");
            return;
        }
        for (size_t i = 0; i < kAnimationNames.size(); i++)
        {
            if (!ReadAnimation(context, *animations, kAnimationNames[i], _animations[i]))
                return;
        }

        PopulateTablesFromJson(context, root);

        // Without images loaded the table is empty; the count is checked whenever it is real.
        if (context->ShouldLoadImages() && GetImageTable().GetCount() < getRequiredImageCount())
        {
            context->LogError(ObjectError::badImageTable, "Animal object has fewer images than its animations use.");
        }
    }

    void AnimalObject::Load()
    {
        GetStringTable().Sort();
        _baseImageIndex = LoadImages();
    }

    void AnimalObject::Unload()
    {
        UnloadImages();
        _baseImageIndex = kImageIndexUndefined;
    }

    void AnimalObject::DrawPreview(Drawing::RenderTarget& rt, int32_t width, int32_t height) const
    {
        const auto image = getImage(AnimalAnimation::idle, 0, 2);
        if (image == kImageIndexUndefined)
            return;
        GfxDrawSprite(rt, ImageId(image), ScreenCoordsXY{ width / 2, (height / 2) + 8 });
    }

    const AnimalAnimationFrames& AnimalObject::getAnimation(AnimalAnimation animation) const
    {
        return _animations[static_cast<size_t>(animation)];
    }

    uint8_t AnimalObject::getFrameCount(AnimalAnimation animation) const
    {
        return static_cast<uint8_t>(getAnimation(animation).frameOffsets.size());
    }

    uint32_t AnimalObject::getRequiredImageCount() const
    {
        uint32_t required = 0;
        for (const auto& animation : _animations)
        {
            for (auto frame : animation.frameOffsets)
                required = std::max(required, animation.offset + (frame + 1u) * kNumViews);
        }
        return required;
    }

    uint32_t AnimalObject::getRelativeImage(AnimalAnimation animation, uint8_t frame, uint8_t view) const
    {
        const auto& frames = getAnimation(animation);
        if (frames.frameOffsets.empty())
            return frames.offset;
        const auto group = frames.frameOffsets[frame % frames.frameOffsets.size()];
        return frames.offset + group * kNumViews + (view % kNumViews);
    }

    ImageIndex AnimalObject::getImage(AnimalAnimation animation, uint8_t frame, uint8_t view) const
    {
        if (_baseImageIndex == kImageIndexUndefined)
            return kImageIndexUndefined;
        return _baseImageIndex + getRelativeImage(animation, frame, view);
    }
} // namespace OpenRCT2::Zoo
