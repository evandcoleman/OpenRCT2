/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalEntityType.h"

#include "../../core/DataSerialiser.h"
#include "../../entity/EntityTypeRegistry.h"
#include "../../park/ParkFile.h"
#include "../actions/AnimalHolds.h"
#include "../paint/Paint.Animal.h"
#include "Animal.h"

namespace OpenRCT2::Zoo
{
    namespace
    {
        void PaintAnimalEntity(PaintSession& session, const EntityBase& entity, int32_t imageDirection)
        {
            PaintAnimal(session, static_cast<const Animal&>(entity), imageDirection);
        }

        void SerialiseAnimal(EntityBase& entity, DataSerialiser& stream)
        {
            static_cast<Animal&>(entity).serialise(stream);
        }

        void ShiftAnimal(EntityBase& entity, const CoordsXY& amount)
        {
            auto& destination = static_cast<Animal&>(entity).destination;
            if (!destination.isNull())
                destination += amount;
        }

        void ReadWriteAnimal(OrcaStream& os, OrcaStream::ChunkStream& cs, EntityBase& entity)
        {
            auto& animal = static_cast<Animal&>(entity);
            cs.readWrite(animal.speciesIndex);
            cs.readWrite(animal.enclosure);
            cs.readWrite(animal.state);
            cs.readWrite(animal.subState);
            cs.readWrite(animal.anim);
            cs.readWrite(animal.frame);
            cs.readWrite(animal.frameTimer);
            cs.readWrite(animal.destination);
            cs.readWrite(animal.stateTimer);
            cs.readWrite(animal.fullness);
            cs.readWrite(animal.thirst);
            cs.readWrite(animal.space);
            cs.readWrite(animal.enrichment);
            cs.readWrite(animal.welfare);
            cs.readWrite(animal.flags);
            cs.readWrite(animal.birthDate);
            cs.readWrite(animal.nameIndex);
            cs.readWrite(animal.routeFrom);
            cs.readWrite(animal.routeDirection);
            cs.readWrite(animal.feedRetryTimer);
            if (os.getMode() == OrcaStream::Mode::reading)
                animal.sanitiseLoaded(HoldSurvivesLoadIn(CurrentNetworkMode()));
        }

        // Not misc: ZooModule updates animals in its own tick, so there is no update hook.
        constexpr EntityTypeDescriptor kAnimalDescriptor{
            .type = EntityType::animal,
            .size = sizeof(Animal),
            .snapshotName = "Animal",
            .scriptName = "animal",
            .isMisc = false,
            .isTweened = true,
            .isChecksummed = true,
            .invalidateMaxZoom = 2,
            .parkFileMinVersion = kAnimalEntitiesVersion,
            .update = nullptr,
            .paint = PaintAnimalEntity,
            .serialise = SerialiseAnimal,
            .compareSnapshot = nullptr,
            .shiftLocation = ShiftAnimal,
            .isFloating = nullptr,
            .readWriteParkFile = ReadWriteAnimal,
        };
    } // namespace

    const EntityTypeDescriptor& GetAnimalEntityTypeDescriptor()
    {
        return kAnimalDescriptor;
    }
} // namespace OpenRCT2::Zoo
