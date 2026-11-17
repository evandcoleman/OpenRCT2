/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooParkChunk.h"

#include "../../GameState.h"
#include "../../core/OrcaStream.hpp"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../park/ParkFile.h"
#include "../ZooState.h"
#include "../actions/AnimalPlaceAction.h"
#include "../entity/Animal.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        enum class ZooChunk : uint32_t
        {
            zoo = kZooParkChunkId,
        };

        // File data is untrusted: the registry relies on unique, sorted, non-null ids.
        bool AreIdsValid(const std::vector<Enclosure>& enclosures)
        {
            for (size_t i = 0; i < enclosures.size(); i++)
            {
                if (enclosures[i].id.IsNull() || (i > 0 && !(enclosures[i - 1].id < enclosures[i].id)))
                    return false;
            }
            return true;
        }

        void ReadWriteViewEdge(OrcaStream::ChunkStream& cs, ViewEdge& edge)
        {
            cs.readWrite(edge.pathTile);
            cs.readWrite(edge.edge);
        }

        void ReadWriteEnclosure(OrcaStream::ChunkStream& cs, Enclosure& enclosure)
        {
            cs.readWrite(enclosure.id);
            cs.readWriteVector(enclosure.tiles, [&cs](TileCoordsXY& tile) { cs.readWrite(tile); });
            cs.readWriteVector(enclosure.viewEdges, [&cs](ViewEdge& edge) { ReadWriteViewEdge(cs, edge); });

            bool hasFeedPoint = enclosure.feedPoint.has_value();
            cs.readWrite(hasFeedPoint);
            ViewEdge feedPoint = enclosure.feedPoint.value_or(ViewEdge{});
            if (hasFeedPoint)
                ReadWriteViewEdge(cs, feedPoint);
            enclosure.feedPoint = hasFeedPoint ? std::optional{ feedPoint } : std::nullopt;

            cs.readWrite(enclosure.foodStock);
            cs.readWrite(enclosure.stats.views);
            cs.readWrite(enclosure.stats.satisfactionSum);
        }
        struct CooldownRecord
        {
            EntityId guest;
            EnclosureId enclosure;
            uint32_t until{};
        };

        // Written as a flat array in key order; returns what was read (or the written entries).
        ViewCooldowns::Entries ReadWriteViewCooldowns(
            OrcaStream::ChunkStream& cs, const ViewCooldowns& cooldowns, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaViewCooldowns)
                return {};
            std::vector<CooldownRecord> records;
            for (const auto& [key, until] : cooldowns.entries())
                records.push_back({ key.first, key.second, until });
            cs.readWriteVector(records, [&cs](CooldownRecord& r) {
                cs.readWrite(r.guest);
                cs.readWrite(r.enclosure);
                cs.readWrite(r.until);
            });
            ViewCooldowns::Entries entries;
            for (const auto& r : records)
                entries[{ r.guest, r.enclosure }] = r.until;
            return entries;
        }

        struct AnimalWelfareRecord
        {
            EntityId animal;
            uint8_t health{};
            uint8_t habitat{ Animal::kMaxNeed };
            uint8_t social{ Animal::kMaxNeed };
        };

        // Animal state the entities chunk doesn't hold (D-1005), in entity list order.
        std::vector<AnimalWelfareRecord> ReadWriteAnimalWelfare(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaAnimalWelfare)
                return {};
            std::vector<AnimalWelfareRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                    records.push_back({ animal->id, animal->health, animal->habitat, animal->social });
            }
            cs.readWriteVector(records, [&cs, schemaVersion](AnimalWelfareRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.health);
                if (schemaVersion >= kZooSchemaHabitatNeeds)
                {
                    cs.readWrite(r.habitat);
                    cs.readWrite(r.social);
                }
            });
            return records;
        }

        // File data is untrusted: records for ids that aren't animals are ignored.
        void ApplyAnimalWelfare(GameState_t& gameState, const std::vector<AnimalWelfareRecord>& records)
        {
            if (records.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more animal records than animals allowed");
            for (const auto& record : records)
            {
                if (auto* animal = gameState.entities.getEntity<Animal>(record.animal))
                {
                    animal->health = record.health;
                    animal->habitat = record.habitat;
                    animal->social = record.social;
                }
            }
        }
    } // namespace

    UnsupportedZooSchemaException::UnsupportedZooSchemaException(uint32_t version)
        : std::runtime_error(
              "Park was saved with zoo data version " + std::to_string(version) + "; this build reads up to "
              + std::to_string(kZooSchemaVersion))
        , schemaVersion(version)
    {
    }

    void ReadWriteZooParkChunk(OrcaStream& os, ZooState& state, GameState_t& gameState)
    {
        const bool found = os.readWriteChunk(ZooChunk::zoo, [&state, &gameState](OrcaStream::ChunkStream& cs) {
            uint32_t schemaVersion = kZooSchemaVersion;
            cs.readWrite(schemaVersion);
            if (schemaVersion > kZooSchemaVersion)
                throw UnsupportedZooSchemaException(schemaVersion);

            uint16_t nextId = state.enclosures.nextId();
            cs.readWrite(nextId);
            auto enclosures = state.enclosures.all();
            cs.readWriteVector(enclosures, [&cs](Enclosure& enclosure) { ReadWriteEnclosure(cs, enclosure); });

            auto cooldowns = ReadWriteViewCooldowns(cs, state.viewCooldowns, schemaVersion);
            const auto welfare = ReadWriteAnimalWelfare(cs, schemaVersion);
            uint32_t guestsScared = state.guestsScared;
            if (schemaVersion >= kZooSchemaAnimalWelfare)
                cs.readWrite(guestsScared);

            if (cs.getMode() != OrcaStream::Mode::reading)
                return;
            // Each live enclosure holds an animal; more than that is corrupt (and could exhaust ids).
            if (enclosures.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more enclosures than animals allowed");
            if (!AreIdsValid(enclosures))
                throw std::runtime_error("Park file has corrupt zoo data: enclosure ids are not unique and sorted");
            state.enclosures = EnclosureRegistry(std::move(enclosures), nextId);
            state.viewCooldowns = ViewCooldowns(std::move(cooldowns));
            state.guestsScared = guestsScared;
            ApplyAnimalWelfare(gameState, welfare);
        });
        // Every build that writes v64+ files writes this chunk. Without it the file came from
        // somewhere else (an upstream v64 means something else), so its animals can't be trusted.
        if (os.getMode() == OrcaStream::Mode::reading && !found
            && os.getHeader().targetVersion >= kAnimalEntitiesVersion)
            throw std::runtime_error("Park file has no zoo data although its version requires it");
    }
} // namespace OpenRCT2::Zoo
