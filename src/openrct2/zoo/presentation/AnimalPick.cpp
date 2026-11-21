/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalPick.h"

#include "../../Context.h"
#include "../../drawing/Drawing.Sprite.h"
#include "../../drawing/G1Element.h"
#include "../../drawing/RenderTarget.h"
#include "../../entity/EntityBase.h"
#include "../../entity/EntityList.h"
#include "../../object/ObjectManager.h"
#include "../entity/Animal.h"
#include "../object/AnimalObject.h"

#include <algorithm>
#include <optional>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // PaintAnimal draws nothing beyond this zoom, so there is nothing to pick.
        constexpr ZoomLevel kMaxPickZoom{ 2 };
        // A sprite no larger than this on both sides is "small": a meerkat is 6x9 px, a capybara 34x31.
        constexpr int32_t kSmallAnimalSpan = 24;
        // How far past a small animal's sprite a click still picks it, in pixels on screen (D-3581).
        constexpr int32_t kSmallAnimalMarginPx = 4;

        enum class PickKind : uint8_t
        {
            margin,
            pixel,
        };

        struct Candidate
        {
            Animal* animal;
            PickKind kind;
            int32_t depth; // the sprite's screen y: larger is nearer the camera
        };

        // Whether an upstream hit of this entity may be taken over by an animal: nothing, or a guest or staff member.
        [[nodiscard]] bool animalMayTakeOver(const InteractionInfo& info)
        {
            if (info.interactionType == ViewportInteractionItem::none)
                return true;
            if (info.interactionType != ViewportInteractionItem::entity || info.Entity == nullptr)
                return false;
            return info.Entity->type == EntityType::guest || info.Entity->type == EntityType::staff;
        }

        [[nodiscard]] std::optional<Candidate> CandidateFor(
            Animal& animal, const Drawing::RenderTarget& rt, uint8_t rotation, const SpritePixelTest& hasPixel)
        {
            if (animal.x == kLocationNull || animal.isHeld())
                return std::nullopt;
            const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
            if (species == nullptr)
                return std::nullopt;

            // The image and position PaintAnimal draws.
            const int32_t imageDirection = ((rotation << 3) + animal.orientation) & 0x1F;
            const auto image = animal.getImage(*species, imageDirection);
            if (image == kImageIndexUndefined)
                return std::nullopt;
            const auto* g1 = GfxGetG1Element(image);
            if (g1 == nullptr || g1->width <= 0 || g1->height <= 0)
                return std::nullopt;
            const auto pos = Translate3DTo2DWithZ(rotation, animal.getLocation());

            if (hasPixel(ImageId(image), pos))
                return Candidate{ &animal, PickKind::pixel, pos.y };

            if (std::max(g1->width, g1->height) > kSmallAnimalSpan)
                return std::nullopt;
            const auto cursor = ScreenCoordsXY{ rt.WorldX(), rt.WorldY() };
            const auto margin = rt.zoom_level.ApplyTo(kSmallAnimalMarginPx);
            const auto left = pos.x + g1->xOffset - margin;
            const auto top = pos.y + g1->yOffset - margin;
            const auto right = pos.x + g1->xOffset + g1->width + margin;
            const auto bottom = pos.y + g1->yOffset + g1->height + margin;
            if (cursor.x < left || cursor.x >= right || cursor.y < top || cursor.y >= bottom)
                return std::nullopt;
            return Candidate{ &animal, PickKind::margin, pos.y };
        }

        // The better pick: a pixel under the cursor beats the margin around a sprite; then the nearer to the camera.
        [[nodiscard]] bool Better(const Candidate& a, const Candidate& b)
        {
            if (a.kind != b.kind)
                return a.kind == PickKind::pixel;
            if (a.depth != b.depth)
                return a.depth > b.depth;
            return a.animal->id.ToUnderlying() < b.animal->id.ToUnderlying();
        }
    } // namespace

    InteractionInfo PreferAnimal(
        const InteractionInfo& info, const Drawing::RenderTarget& rt, uint8_t rotation, const SpritePixelTest& hasPixel)
    {
        if (!animalMayTakeOver(info) || rt.zoom_level > kMaxPickZoom)
            return info;

        std::optional<Candidate> best;
        for (auto* animal : EntityList<Animal>())
        {
            const auto candidate = CandidateFor(*animal, rt, rotation, hasPixel);
            if (candidate.has_value() && (!best.has_value() || Better(*candidate, *best)))
                best = candidate;
        }
        if (!best.has_value())
            return info;

        InteractionInfo picked{};
        picked.Entity = best->animal;
        picked.Loc = CoordsXY{ best->animal->x, best->animal->y };
        picked.interactionType = ViewportInteractionItem::entity;
        return picked;
    }
} // namespace OpenRCT2::Zoo
