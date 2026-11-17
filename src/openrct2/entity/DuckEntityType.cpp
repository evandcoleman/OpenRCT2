/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The duck through the entity-type descriptor registry: the first type ported off the core's
// per-type switches (PLAN 1.6 M3). Each hook does exactly what the switch case it replaces did.

#include "../GameStateSnapshots.h"
#include "../core/DataSerialiser.h"
#include "../paint/entity/Paint.Duck.h"
#include "Duck.h"
#include "EntityTypeRegistry.h"

namespace OpenRCT2
{
    namespace
    {
        void UpdateDuck(EntityBase& entity)
        {
            static_cast<Duck&>(entity).update();
        }

        void PaintDuckEntity(PaintSession& session, const EntityBase& entity, int32_t imageDirection)
        {
            PaintDuck(session, static_cast<const Duck&>(entity), imageDirection);
        }

        void SerialiseDuck(EntityBase& entity, DataSerialiser& stream)
        {
            static_cast<Duck&>(entity).serialise(stream);
        }

        void CompareDuck(const EntityBase& base, const EntityBase& cmp, GameStateSpriteChange& changeData)
        {
            const auto& spriteBase = static_cast<const Duck&>(base);
            const auto& spriteCmp = static_cast<const Duck&>(cmp);
            GAME_STATE_COMPARE_FIELD(Duck, frame);
            GAME_STATE_COMPARE_FIELD(Duck, targetX);
            GAME_STATE_COMPARE_FIELD(Duck, targetY);
            GAME_STATE_COMPARE_FIELD(Duck, state);
        }

        void ShiftDuck(EntityBase& entity, const CoordsXY& amount)
        {
            auto& duck = static_cast<Duck&>(entity);
            duck.targetX += amount.x;
            duck.targetY += amount.y;
        }

        bool IsDuckFloating(const EntityBase& entity)
        {
            return static_cast<const Duck&>(entity).isFlying();
        }

        void ReadWriteDuck(OrcaStream&, OrcaStream::ChunkStream& cs, EntityBase& entity)
        {
            auto& duck = static_cast<Duck&>(entity);
            cs.readWrite(duck.frame);
            cs.readWrite(duck.targetX);
            cs.readWrite(duck.targetY);
            cs.readWrite(duck.state);
        }

        constexpr EntityTypeDescriptor kDuckDescriptor{
            .type = EntityType::duck,
            .size = sizeof(Duck),
            .snapshotName = "Misc: Duck",
            .scriptName = "duck",
            .isMisc = true,
            .isTweened = false,
            .isChecksummed = false,
            .invalidateMaxZoom = 1,
            .parkFileMinVersion = 0,
            .update = UpdateDuck,
            .paint = PaintDuckEntity,
            .serialise = SerialiseDuck,
            .compareSnapshot = CompareDuck,
            .shiftLocation = ShiftDuck,
            .isFloating = IsDuckFloating,
            .readWriteParkFile = ReadWriteDuck,
        };
    } // namespace

    const EntityTypeDescriptor& GetDuckEntityTypeDescriptor()
    {
        return kDuckDescriptor;
    }
} // namespace OpenRCT2
