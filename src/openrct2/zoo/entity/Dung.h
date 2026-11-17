/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../entity/EntityBase.h"
#include "../../object/ObjectTypes.h"
#include "../../world/Location.hpp"

#include <cstdint>

namespace OpenRCT2
{
    struct EntityTypeDescriptor;
    struct GameState_t;
} // namespace OpenRCT2

namespace OpenRCT2::Zoo
{
    /**
     * A dung pile an animal left in its pen (D-1408). It lowers the pen's habitat score and its
     * appeal to guests until a keeper cleans it up. Not updated per tick: it only sits there.
     */
    struct Dung : EntityBase
    {
        static constexpr auto kEntityType = EntityType::dung;

        ObjectEntryIndex speciesIndex; // whose dung: picks the image
        uint32_t droppedTick;

        static Dung* create(GameState_t& gameState, const CoordsXYZ& position, ObjectEntryIndex species, uint32_t tick);
        void remove(GameState_t& gameState);
        void serialise(DataSerialiser& stream);
    };

    // The dung pile's entry in the core entity-type registry; ZooModule registers it.
    const EntityTypeDescriptor& GetDungEntityTypeDescriptor();
} // namespace OpenRCT2::Zoo
