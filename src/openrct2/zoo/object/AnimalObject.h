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
#include "../aquarium/AquariumRules.h"
#include "../care/Care.h"
#include "../enclosure/ExhibitKind.h"
#include "../encounter/EncounterSpec.h"
#include "../entity/WaterAccess.h"
#include "../lifecycle/Lifecycle.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Zoo
{
    enum class AnimalAnimation : uint8_t
    {
        walk,
        idle,
        eat,
        swim, // M21: optional in the JSON; a species without it swims with its walk frames (placeholder art)
        fly,  // M21: likewise, flies with its walk frames
        count,
    };

    // The animations every species must declare; the rest (swim, fly) fall back to the walk frames (D-3104).
    constexpr size_t kRequiredAnimationCount = static_cast<size_t>(AnimalAnimation::swim);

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

    // Barrier strengths a species can ask for (wall `properties.barrierStrength`, D-14xx).
    constexpr uint8_t kMinBarrierStrength = 1;
    constexpr uint8_t kMaxBarrierStrength = 3;

    // `habitat.water`: a pool the species needs. `minDeepTiles` tiles at least two land steps deep, and between
    // landShareMin and landShareMax percent of the exhibit's tiles dry land.
    struct WaterNeeds
    {
        uint8_t minDeepTiles{};
        uint8_t landShareMin{};
        uint8_t landShareMax{ 100 };

        bool operator==(const WaterNeeds&) const = default;
    };

    /**
     * Where a species likes to live (`properties.habitat`, M5). Optional in the JSON: an object
     * without it, or with values out of range, loads with the defaults below and a warning.
     */
    struct HabitatPreferences
    {
        std::string preferredSurface;  // terrain surface object id; empty = no preference
        uint8_t foliagePercent{};      // 0-100: share of tiles that should carry foliage-tagged scenery
        bool needsWater{ true };       // wants a water source in the enclosure
        bool needsFloodedWater{};      // `waterDepth` 1: a flooded tile, not just a trough
        bool wades{};                  // D-3590: stands in shallow flooded tiles (the flamingo), in its wade pose (D-3652)
        uint8_t barrierStrength{ kMinBarrierStrength }; // weakest wall that holds it (1-3)
        std::vector<std::string> compatibilityGroups;   // sorted, unique; empty = mixes with anyone
        // D-3622: shares an enclosure only with its own species, and with a species that lists one of its groups.
        // Without it, a species with no groups mixes with anyone; with it, an empty list does not. The lion and the kangaroo.
        bool exclusive{};
        // M21 (D-3104): the exhibit kinds it lives in (`exhibitKinds`; sorted, unique, never empty; a pen by default),
        // what a water exhibit must offer it, the share of tiles that must be shade (percent), and how many of its own
        // kind make a group (0 = no group need).
        std::vector<ExhibitKind> exhibitKinds{ ExhibitKind::pen };
        std::optional<WaterNeeds> water;
        uint8_t shadeShare{};
        uint8_t groupMin{};
        uint8_t groupMax{};

        [[nodiscard]] bool acceptsKind(ExhibitKind kind) const
        {
            return std::find(exhibitKinds.begin(), exhibitKinds.end(), kind) != exhibitKinds.end();
        }

        bool operator==(const HabitatPreferences&) const = default;
    };

    // Q16 fixed point: 65536 is one world unit. Gaits are world units per tick (D-2701).
    constexpr uint32_t kAnimalQ16One = 1u << 16;

    // The stride a species without `walkStride` gets: 4 world units a walk cycle (D-2702).
    constexpr uint32_t kDefaultWalkStride = 4 * kAnimalQ16One;

    struct AnimalGaits
    {
        uint32_t amble{}; // wandering
        uint32_t walk{};  // purposeful: to food or water, or led by a keeper
        uint32_t run{};   // escaped
        uint32_t swim{};  // M21: in deep water; 0 = cannot swim
        uint32_t fly{};   // M21: between perches; 0 = cannot fly

        bool operator==(const AnimalGaits&) const = default;

        // Whole world units the fastest gait can move in one tick: the no-teleport bound.
        [[nodiscard]] int32_t maxStepPerTick() const
        {
            const auto fastest = std::max({ amble, walk, run, swim, fly });
            return static_cast<int32_t>((fastest + kAnimalQ16One - 1) >> 16);
        }
    };

    struct AnimalSpecies
    {
        uint8_t appeal{};               // 0-100, how much guests enjoy watching
        money64 price{};                // purchase price, raw money64
        AnimalGaits gaits;              // ground speed per behaviour (D-2701)
        uint32_t walkStride{};          // Q16 world units covered per walk cycle, measured from the rig (D-2702)
        int32_t standingHeight{};       // world z an adult stands above the ground; ride track clears it (D-2805)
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
        HabitatPreferences habitat;
        [[nodiscard]] bool canSwim() const
        {
            return gaits.swim > 0;
        }
        [[nodiscard]] bool canFly() const
        {
            return gaits.fly > 0;
        }
        // D-3590: which flooded tiles it may stand on. Only a swimmer enters the deep, only a swimmer or a wader the shallow.
        [[nodiscard]] WaterAccess waterAccess() const
        {
            if (canSwim())
                return WaterAccess::swim;
            return habitat.wades ? WaterAccess::wade : WaterAccess::dry;
        }
        std::optional<uint32_t> dungImage; // relative image of a dung pile (D-1408); none draws nothing
        // Relative image of the ground shadow a flier casts (M21c); none: no shadow. Drawn through the darken palette.
        std::optional<uint32_t> shadowImage;
        // `properties.lifecycle` (M9, D-1902); none: the species neither ages nor breeds.
        std::optional<LifecycleParams> lifecycle;
        // `properties.care` (M11, D-2103); none: the species never falls ill or gets hurt.
        std::optional<CareParams> care;
        // `properties.encounter` (M23, D-3304); none: the species has no paid encounters.
        std::optional<EncounterSpec> encounter;
        // `properties.display` (M26, D-3733) on an entity species, or the legacy `properties.aquarium` (M24, D-3405) of a
        // tank-only species; set: the species can be stocked in a house display of those kinds.
        std::optional<DisplaySpeciesTraits> display;
        // Set by the legacy `aquarium` block (a tank species) or `properties.displayOnly` (M27, D-3750): a species that
        // lives only in a house display, never an entity, with no animations, gaits or footprint. Its `display.icon`
        // image is its icon.
        bool displayOnly{};

        [[nodiscard]] bool isDisplayOnly() const
        {
            return displayOnly;
        }
    };

    using AnimalAnimationSet = std::array<AnimalAnimationFrames, static_cast<size_t>(AnimalAnimation::count)>;

    /**
     * An animal species (ObjectType::animal). Images are frame-major, direction-minor:
     * image(anim, frame, view) = offset(anim) + frameOffsets[frame] * 4 + view, where view
     * is the facing direction 0-3 after viewport rotation (tools/zoo-art/README.md).
     * `properties.juvenileAnimations` (M9, D-1907) is an optional second set for juveniles with the adult's frame
     * counts; without a valid one, juveniles draw with the adult set. Elders always do.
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
        [[nodiscard]] const AnimalAnimationFrames& getAnimation(
            AnimalAnimation animation, LifeStage stage = LifeStage::adult) const;
        // The same for every stage: a juvenile set only loads with the adult's frame counts.
        [[nodiscard]] uint8_t getFrameCount(AnimalAnimation animation) const;
        [[nodiscard]] bool hasJuvenileImages() const
        {
            return _juvenileAnimations.has_value();
        }
        // Images the animations reference: one past the highest image index used.
        [[nodiscard]] uint32_t getRequiredImageCount() const;
        // Image index relative to the object's first image. frame wraps; view is 0-3.
        [[nodiscard]] uint32_t getRelativeImage(
            AnimalAnimation animation, uint8_t frame, uint8_t view, LifeStage stage = LifeStage::adult) const;
        // Absolute image index once loaded with images, otherwise kImageIndexUndefined.
        [[nodiscard]] ImageIndex getImage(
            AnimalAnimation animation, uint8_t frame, uint8_t view, LifeStage stage = LifeStage::adult) const;
        // Absolute image of the species' dung pile, or kImageIndexUndefined.
        [[nodiscard]] ImageIndex getDungImage() const;
        // Absolute image of the species' flier shadow, or kImageIndexUndefined.
        [[nodiscard]] ImageIndex getShadowImage() const;
        // The species name as a string id while loaded (research items and news name it; D-1704).
        [[nodiscard]] StringId getNameStringId() const
        {
            return _nameStringId;
        }
        // The species' plural as the object's strings hold it ("jellyfish"); empty when it has none.
        [[nodiscard]] std::string getPlural() const
        {
            return GetString(ObjectStringID::plural);
        }
        // The species' plural ("zebras") as a string id while loaded; kStringIdNone when the object has none.
        [[nodiscard]] StringId getPluralStringId() const
        {
            return _pluralStringId;
        }

        // Absolute image of the icon the Displays page draws (D-3419, D-3733): a tank species' image 0, or the
        // `display.icon` image of an entity species. kImageIndexUndefined for a species with no display.
        [[nodiscard]] ImageIndex getIconImage() const
        {
            if (!_species.display.has_value() || _baseImageIndex == kImageIndexUndefined)
                return kImageIndexUndefined;
            return _baseImageIndex + _species.display->icon;
        }

    private:
        void ReadDisplayOnlySpecies(
            IReadObjectContext* context, json_t& root, const json_t& properties, bool isLegacyAquarium);

        AnimalSpecies _species;
        AnimalAnimationSet _animations;
        std::optional<AnimalAnimationSet> _juvenileAnimations;
        ImageIndex _baseImageIndex{ kImageIndexUndefined };
        StringId _nameStringId{ kStringIdNone };
        StringId _pluralStringId{ kStringIdNone };
    };
} // namespace OpenRCT2::Zoo
