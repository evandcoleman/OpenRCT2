/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Dung.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/DataSerialiser.h"
#include "../../entity/EntityRegistry.h"
#include "../../entity/EntityTypeRegistry.h"
#include "../../object/ObjectManager.h"
#include "../../paint/Paint.h"
#include "../../park/ParkFile.h"
#include "../object/AnimalObject.h"

namespace OpenRCT2
{
    template<>
    bool EntityBase::is<Zoo::Dung>() const
    {
        return type == EntityType::dung;
    }
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr ZoomLevel kMaxDungZoom{ 1 };
        constexpr int32_t kDungHalfExtent = 4;
        constexpr int32_t kDungHeight = 4;

        void PaintDung(PaintSession& session, const EntityBase& entity, int32_t)
        {
            if (session.rt.zoom_level > kMaxDungZoom)
                return;
            const auto& dung = static_cast<const Dung&>(entity);
            const auto* species = GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(dung.speciesIndex);
            if (species == nullptr)
                return;
            const auto image = species->getDungImage();
            if (image == kImageIndexUndefined)
                return;
            PaintAddImageAsParent(
                session, ImageId(image), { 0, 0, dung.z },
                { { -kDungHalfExtent, -kDungHalfExtent, dung.z }, { 2 * kDungHalfExtent, 2 * kDungHalfExtent, kDungHeight } });
        }

        void SerialiseDung(EntityBase& entity, DataSerialiser& stream)
        {
            static_cast<Dung&>(entity).serialise(stream);
        }

        void ReadWriteDung(OrcaStream&, OrcaStream::ChunkStream& cs, EntityBase& entity)
        {
            auto& dung = static_cast<Dung&>(entity);
            cs.readWrite(dung.speciesIndex);
            cs.readWrite(dung.droppedTick);
        }

        constexpr EntityTypeDescriptor kDungDescriptor{
            .type = EntityType::dung,
            .size = sizeof(Dung),
            .snapshotName = "Dung",
            .scriptName = "dung",
            .isMisc = false,
            .isTweened = false,
            .isChecksummed = true,
            .invalidateMaxZoom = 1,
            .parkFileMinVersion = kDungEntitiesVersion,
            .update = nullptr,
            .paint = PaintDung,
            .serialise = SerialiseDung,
            .compareSnapshot = nullptr,
            .shiftLocation = nullptr,
            .isFloating = nullptr,
            .readWriteParkFile = ReadWriteDung,
        };
    } // namespace

    static_assert(sizeof(Dung) <= 512, "Dung must fit in an entity slot (Entity_t is 512 bytes)");

    Dung* Dung::create(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, uint32_t tick)
    {
        auto* dung = gameState.entities.createEntity<Dung>();
        if (dung == nullptr)
            return nullptr;
        dung->spriteData.width = 8;
        dung->spriteData.heightMin = 2;
        dung->spriteData.heightMax = 6;
        dung->speciesIndex = species;
        dung->droppedTick = tick;
        dung->orientation = 0;
        dung->moveTo(position);
        return dung;
    }

    void Dung::remove(GameState_t& gameState)
    {
        invalidate();
        gameState.entities.entityRemove(this);
    }

    void Dung::serialise(DataSerialiser& stream)
    {
        EntityBase::serialise(stream);
        stream << speciesIndex << droppedTick;
    }

    const EntityTypeDescriptor& GetDungEntityTypeDescriptor()
    {
        return kDungDescriptor;
    }
} // namespace OpenRCT2::Zoo
