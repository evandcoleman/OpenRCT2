/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/EnumUtils.hpp"
#include "../core/OrcaStream.hpp"
#include "EntityBase.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

struct PaintSession;
struct GameStateSpriteChange;

namespace OpenRCT2
{
    class DataSerialiser;

    /**
     * Everything the core needs to know about one entity type without naming its struct
     * (PLAN 1.6, ARCHITECTURE 14.1). The core's original types (vehicle .. balloon, litter)
     * keep their switch cases; a type with a descriptor is handled through it at every site
     * that used to switch on the type: invalidation, misc updates, paint, desync checksum and
     * snapshots, park files, map shifts, tweening and the plugin API.
     *
     * Every hook receives an entity whose `type` equals `type`, so it may cast to its struct.
     */
    struct EntityTypeDescriptor
    {
        EntityType type{ EntityType::null };
        // sizeof the struct, written by the desync snapshot's size check.
        uint16_t size{};
        // Shown in desync reports ("Misc: Duck").
        const char* snapshotName{};
        // The plugin API's entity.type ("duck").
        std::string_view scriptName{};
        // Counts toward kMaxMiscEntities and is updated by updateAllMiscEntities (needs update).
        bool isMisc{};
        // Interpolated between ticks by EntityTweener.
        bool isTweened{};
        // Serialised into the network entity checksum (needs serialise).
        bool isChecksummed{};
        // Most zoomed-out level at which invalidating the entity redraws viewports (ZoomLevel value).
        int8_t invalidateMaxZoom{};
        // Park files from this version on carry the type's block in the entities chunk.
        uint32_t parkFileMinVersion{};

        void (*update)(EntityBase& entity){};
        void (*paint)(PaintSession& session, const EntityBase& entity, int32_t imageDirection){};
        void (*serialise)(EntityBase& entity, DataSerialiser& stream){};
        // Optional: field-level diff for desync reports.
        void (*compareSnapshot)(const EntityBase& base, const EntityBase& cmp, GameStateSpriteChange& changeData){};
        // Optional: shifts coordinates beyond the location when the map is moved.
        void (*shiftLocation)(EntityBase& entity, const CoordsXY& amount){};
        // Optional: "remove floating objects" also removes this entity.
        bool (*isFloating)(const EntityBase& entity){};
        // Reads or writes the type's own fields; the core has already done the common ones.
        void (*readWriteParkFile)(OrcaStream& os, OrcaStream::ChunkStream& cs, EntityBase& entity){};
    };

    /**
     * Entity types with a descriptor, indexed by their fixed EntityType id. Ids are part of the
     * park-file format, so a module fills a reserved slot rather than allocating one. Iteration
     * is in id order, which keeps every hook-driven loop deterministic.
     */
    class EntityTypeRegistry
    {
    public:
        // Throws std::logic_error if the slot already holds a different descriptor.
        void add(const EntityTypeDescriptor& descriptor);
        [[nodiscard]] const EntityTypeDescriptor* find(EntityType type) const;
        [[nodiscard]] const std::vector<const EntityTypeDescriptor*>& all() const
        {
            return _ordered;
        }

    private:
        std::array<const EntityTypeDescriptor*, EnumValue(EntityType::count)> _byType{};
        std::vector<const EntityTypeDescriptor*> _ordered;
    };

    // Process-wide, because entity ids and storage are: the core types are present from the
    // start and sim modules add theirs when they are registered with a Context.
    EntityTypeRegistry& GetEntityTypeRegistry();

    // Shorthand for GetEntityTypeRegistry().find(type).
    const EntityTypeDescriptor* FindEntityTypeDescriptor(EntityType type);
} // namespace OpenRCT2
