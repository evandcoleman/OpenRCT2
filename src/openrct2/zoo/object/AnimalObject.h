/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"
#include "../../object/Object.h"

#include <array>
#include <functional>
#include <cstdint>
#include <vector>

namespace OpenRCT2::Zoo
{
    enum class AnimalAnimation : uint8_t
    {
        walk,
        idle,
        eat,
        count,
    };

    struct AnimalAnimationFrames
    {
        // Index of the animation's first image, relative to the object's first image.
        uint32_t offset{};
        // Per frame, the image group to draw; each group holds one image per view.
        std::vector<uint8_t> frameOffsets;
    };

    // Species tuning read from the object's "properties" (all integer sim state).
    class AnimalObject;
    // Resolves a loaded species object by entry index; null when not loaded.
    using SpeciesLookup = std::function<const AnimalObject*(ObjectEntryIndex)>;

    struct AnimalSpecies
    {
        uint8_t appeal{};               // 0-100, how much guests enjoy watching
        money64 price{};                // purchase price, raw money64
        uint8_t walkSpeed{};            // world units moved per tick while walking (1-2; the loader clamps)
        uint8_t foodDecayPer128Ticks{}; // fullness lost per needs update
        uint8_t mealSize{};             // fullness gained per meal
        uint8_t hungryThreshold{};      // goes to eat below this fullness
        uint8_t thirstDecayPer128Ticks{}; // water need lost per needs update (D-1002)
        uint8_t drinkSize{};              // water need regained per drink
        uint8_t thirstyThreshold{};       // goes to drink below this water need
        uint8_t spacePerAnimal{};         // enclosure tiles each animal wants (0 = no space need)
        uint8_t enrichmentWanted{};       // enrichment items the enclosure should hold (0 = none needed)
        money64 feedCostPerRation{};      // raw money64 paid per ration a keeper delivers
        uint8_t footprintX{ 1 };        // tiles
        uint8_t footprintY{ 1 };        // tiles
    };

    /**
     * An animal species (ObjectType::animal). Images are frame-major, direction-minor:
     * image(anim, frame, view) = offset(anim) + frameOffsets[frame] * 4 + view, where view
     * is the facing direction 0-3 after viewport rotation (tools/zoo-art/README.md).
     */
    class AnimalObject final : public Object
    {
    public:
        static constexpr ObjectType kObjectType = ObjectType::animal;
        static constexpr uint8_t kNumViews = 4;

        void ReadJson(IReadObjectContext* context, json_t& root) override;
        void Load() override;
        void Unload() override;
        void DrawPreview(Drawing::RenderTarget& rt, int32_t width, int32_t height) const override;

        [[nodiscard]] const AnimalSpecies& getSpecies() const
        {
            return _species;
        }
        [[nodiscard]] const AnimalAnimationFrames& getAnimation(AnimalAnimation animation) const;
        [[nodiscard]] uint8_t getFrameCount(AnimalAnimation animation) const;
        // Images the animations reference: one past the highest image index used.
        [[nodiscard]] uint32_t getRequiredImageCount() const;
        // Image index relative to the object's first image. frame wraps; view is 0-3.
        [[nodiscard]] uint32_t getRelativeImage(AnimalAnimation animation, uint8_t frame, uint8_t view) const;
        // Absolute image index once loaded with images, otherwise kImageIndexUndefined.
        [[nodiscard]] ImageIndex getImage(AnimalAnimation animation, uint8_t frame, uint8_t view) const;

    private:
        AnimalSpecies _species;
        std::array<AnimalAnimationFrames, static_cast<size_t>(AnimalAnimation::count)> _animations;
        ImageIndex _baseImageIndex{ kImageIndexUndefined };
    };
} // namespace OpenRCT2::Zoo
