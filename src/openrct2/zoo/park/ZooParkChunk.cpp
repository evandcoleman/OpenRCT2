/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooParkChunk.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/OrcaStream.hpp"
#include "../../entity/EntityList.h"
#include "../../entity/EntityRegistry.h"
#include "../../object/ObjectManager.h"
#include "../../park/ParkFile.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../actions/AnimalPlaceAction.h"
#include "../aquarium/AquariumLoad.h"
#include "../aquarium/AquariumRide.h"
#include "../encounter/EncounterState.h"
#include "../entity/Animal.h"

#include <algorithm>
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

        void ReadWriteEnclosure(OrcaStream::ChunkStream& cs, Enclosure& enclosure, uint32_t schemaVersion)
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
            if (schemaVersion >= kZooSchemaGuestChoice)
            {
                cs.readWrite(enclosure.stats.goalsChosen);
                cs.readWrite(enclosure.stats.goalArrivals);
            }
            if (schemaVersion >= kZooSchemaLifecycle)
            {
                uint8_t breedingAllowed = enclosure.breedingAllowed ? 1 : 0;
                cs.readWrite(breedingAllowed);
                if (breedingAllowed > 1)
                    throw std::runtime_error("Park file has corrupt zoo data: a breeding flag is not 0 or 1");
                enclosure.breedingAllowed = breedingAllowed == 1;
            }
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

        struct LifecycleRecord
        {
            EntityId animal;
            uint8_t sex{};
            uint16_t ageDays{};
            uint16_t lifespanDays{};
            uint16_t pregnancyDays{};
            uint8_t litter{};
            uint16_t cooldownDays{};
        };

        // Schema 7 (D-1903): the lifecycle the entities chunk doesn't hold, in entity list (id) order.
        std::vector<LifecycleRecord> ReadWriteLifecycle(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaLifecycle)
                return {};
            std::vector<LifecycleRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                {
                    records.push_back({ animal->id, static_cast<uint8_t>(animal->sex), animal->ageDays, animal->lifespanDays,
                                        animal->pregnancyDays, animal->litter, animal->breedCooldownDays });
                }
            }
            cs.readWriteVector(records, [&cs](LifecycleRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.sex);
                cs.readWrite(r.ageDays);
                cs.readWrite(r.lifespanDays);
                cs.readWrite(r.pregnancyDays);
                cs.readWrite(r.litter);
                cs.readWrite(r.cooldownDays);
            });
            return records;
        }

        // File data is untrusted: the records must be sorted by id with no repeats and a known sex. Records for ids
        // that aren't animals are skipped; a record with no litter is not pregnant. Pregnancy is clamped to the
        // species' gestation on post-load, where the species is known.
        void ApplyLifecycle(GameState_t& gameState, const std::vector<LifecycleRecord>& records)
        {
            if (records.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more lifecycle records than animals allowed");
            for (size_t i = 0; i < records.size(); i++)
            {
                if (i > 0 && !(records[i - 1].animal < records[i].animal))
                    throw std::runtime_error("Park file has corrupt zoo data: lifecycle records are not sorted by animal");
                if (records[i].sex >= static_cast<uint8_t>(AnimalSex::count))
                    throw std::runtime_error("Park file has corrupt zoo data: an animal's sex is not 0 or 1");
            }
            for (const auto& record : records)
            {
                auto* animal = gameState.entities.getEntity<Animal>(record.animal);
                if (animal == nullptr)
                    continue;
                animal->sex = static_cast<AnimalSex>(record.sex);
                animal->ageDays = record.ageDays;
                animal->lifespanDays = record.lifespanDays;
                animal->litter = record.litter;
                animal->pregnancyDays = record.litter > 0 ? record.pregnancyDays : 0;
                animal->breedCooldownDays = record.cooldownDays;
            }
        }

        LifecycleTotals ReadWriteLifecycleTotals(
            OrcaStream::ChunkStream& cs, const LifecycleTotals& totals, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaLifecycle)
                return {};
            auto result = totals;
            cs.readWrite(result.births);
            cs.readWrite(result.deaths);
            cs.readWrite(result.sales);
            return result;
        }

        struct AnimalCareRecord
        {
            EntityId animal;
            uint8_t condition{};
            uint16_t conditionDays{};
            EntityId carer;
            int32_t homeX{};
            int32_t homeY{};
            uint16_t escapedDays{};
        };

        // Schema 8 (D-2104): the care state the entities chunk doesn't hold, in entity list (id) order.
        std::vector<AnimalCareRecord> ReadWriteAnimalCare(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaCare)
                return {};
            std::vector<AnimalCareRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                {
                    records.push_back({ animal->id, static_cast<uint8_t>(animal->condition), animal->conditionDays,
                                        animal->carerId, animal->homeTile.x, animal->homeTile.y, animal->escapedDays });
                }
            }
            cs.readWriteVector(records, [&cs](AnimalCareRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.condition);
                cs.readWrite(r.conditionDays);
                cs.readWrite(r.carer);
                cs.readWrite(r.homeX);
                cs.readWrite(r.homeY);
                cs.readWrite(r.escapedDays);
            });
            return records;
        }

        // File data is untrusted: the records must be sorted by id with no repeats and a known condition. Records for ids
        // that aren't animals are skipped. Older files: healthy, no carer, home where a housed animal stands. Carers are
        // checked on post-load (ReleaseAbandonedCare), once every entity is known.
        void ApplyAnimalCare(GameState_t& gameState, const std::vector<AnimalCareRecord>& records, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaCare)
            {
                for (auto* animal : EntityList<Animal>())
                {
                    animal->clearCare();
                    if (animal->isHoused())
                        animal->homeTile = TileCoordsXY{ CoordsXY{ animal->x, animal->y } };
                }
                return;
            }
            if (records.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more care records than animals allowed");
            for (size_t i = 0; i < records.size(); i++)
            {
                if (i > 0 && !(records[i - 1].animal < records[i].animal))
                    throw std::runtime_error("Park file has corrupt zoo data: care records are not sorted by animal");
                if (records[i].condition >= static_cast<uint8_t>(AnimalCondition::count))
                    throw std::runtime_error("Park file has corrupt zoo data: an animal's condition is unknown");
            }
            for (const auto& record : records)
            {
                auto* animal = gameState.entities.getEntity<Animal>(record.animal);
                if (animal == nullptr)
                    continue;
                animal->condition = static_cast<AnimalCondition>(record.condition);
                animal->conditionDays = animal->condition == AnimalCondition::none ? uint16_t{ 0 } : record.conditionDays;
                animal->carerId = record.carer;
                animal->homeTile = { record.homeX, record.homeY };
                animal->escapedDays = record.escapedDays;
            }
        }

        struct AnimalMotionRecord
        {
            EntityId animal;
            uint16_t moveRemainder{};
            uint32_t strideProgress{};
        };

        // Schema 9 (D-2706): the sub-unit motion the entities chunk doesn't hold, in entity list (id) order.
        std::vector<AnimalMotionRecord> ReadWriteAnimalMotion(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaMotion)
                return {};
            std::vector<AnimalMotionRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                    records.push_back({ animal->id, animal->moveRemainder, animal->strideProgress });
            }
            cs.readWriteVector(records, [&cs](AnimalMotionRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.moveRemainder);
                cs.readWrite(r.strideProgress);
            });
            return records;
        }

        // Untrusted like the care records: sorted by id with no repeats; ids that aren't animals are skipped. Any
        // remainder and progress are safe (the walk frame wraps). Older files keep the zeroes sanitiseLoaded set.
        void ApplyAnimalMotion(GameState_t& gameState, const std::vector<AnimalMotionRecord>& records)
        {
            if (records.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more motion records than animals allowed");
            for (size_t i = 1; i < records.size(); i++)
            {
                if (!(records[i - 1].animal < records[i].animal))
                    throw std::runtime_error("Park file has corrupt zoo data: motion records are not sorted by animal");
            }
            for (const auto& record : records)
            {
                auto* animal = gameState.entities.getEntity<Animal>(record.animal);
                if (animal == nullptr)
                    continue;
                animal->moveRemainder = record.moveRemainder;
                animal->strideProgress = record.strideProgress;
            }
        }

        struct AnimalFlightRecord
        {
            EntityId animal;
            int32_t fromX{}, fromY{}, fromZ{};
            int32_t toX{}, toY{}, toZ{};
            int32_t ceiling{};
            uint16_t step{};
            uint16_t steps{};
            int16_t arc{};
            uint8_t purpose{};
        };

        // Schema 10 (D-3109): the flight segment of every bird in the air, in entity list (id) order. Only flying animals
        // have a record, so a park without birds adds a count of zero.
        std::vector<AnimalFlightRecord> ReadWriteAnimalFlight(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaFlight)
                return {};
            std::vector<AnimalFlightRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->state != AnimalState::flying)
                        continue;
                    records.push_back(
                        { animal->id, animal->flightFrom.x, animal->flightFrom.y, animal->flightFrom.z, animal->flightTo.x,
                          animal->flightTo.y, animal->flightTo.z, animal->flightCeiling, animal->flightStep,
                          animal->flightSteps, animal->flightArc, static_cast<uint8_t>(animal->flightPurpose) });
                }
            }
            cs.readWriteVector(records, [&cs](AnimalFlightRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.fromX);
                cs.readWrite(r.fromY);
                cs.readWrite(r.fromZ);
                cs.readWrite(r.toX);
                cs.readWrite(r.toY);
                cs.readWrite(r.toZ);
                cs.readWrite(r.ceiling);
                cs.readWrite(r.step);
                cs.readWrite(r.steps);
                cs.readWrite(r.arc);
                cs.readWrite(r.purpose);
            });
            return records;
        }

        // Untrusted like the motion records. A record that does not describe a followable segment is dropped: the bird
        // then stands where it is (Animal::updateFlying).
        void ApplyAnimalFlight(GameState_t& gameState, const std::vector<AnimalFlightRecord>& records)
        {
            if (records.size() > kMaxAnimalsInPark)
                throw std::runtime_error("Park file has corrupt zoo data: more flight records than animals allowed");
            for (size_t i = 1; i < records.size(); i++)
            {
                if (!(records[i - 1].animal < records[i].animal))
                    throw std::runtime_error("Park file has corrupt zoo data: flight records are not sorted by animal");
            }
            for (const auto& record : records)
            {
                auto* animal = gameState.entities.getEntity<Animal>(record.animal);
                if (animal == nullptr || animal->state != AnimalState::flying)
                    continue;
                animal->flightFrom = { record.fromX, record.fromY, record.fromZ };
                animal->flightTo = { record.toX, record.toY, record.toZ };
                animal->flightCeiling = record.ceiling;
                animal->flightStep = record.step;
                animal->flightSteps = record.steps;
                animal->flightArc = record.arc;
                animal->flightPurpose = static_cast<AnimalState>(record.purpose);
                if (!animal->hasValidFlight())
                    animal->clearFlight();
            }
        }

        // Schema 11 (D-3331): per-animal encounter fields, non-zero rows only, in entity list (id) order.
        std::vector<AnimalEncounterRecord> ReadWriteAnimalEncounters(OrcaStream::ChunkStream& cs, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaEncounters)
                return {};
            std::vector<AnimalEncounterRecord> records;
            if (cs.getMode() != OrcaStream::Mode::reading)
            {
                for (const auto* animal : EntityList<Animal>())
                {
                    if (animal->encountersToday != 0 || animal->stress != 0)
                        records.push_back({ animal->id, animal->encountersToday, animal->stress });
                }
            }
            cs.readWriteVector(records, [&cs](AnimalEncounterRecord& r) {
                cs.readWrite(r.animal);
                cs.readWrite(r.encountersToday);
                cs.readWrite(r.stress);
            });
            return records;
        }

        // Untrusted like the other per-animal records; ids that aren't animals are skipped. Stress past its cap is clamped,
        // so ApplyStress never sees more than a full tank.
        void ApplyAnimalEncounters(GameState_t& gameState, const std::vector<AnimalEncounterRecord>& records)
        {
            ValidateAnimalEncounterRecords(records);
            for (const auto& record : records)
            {
                auto* animal = gameState.entities.getEntity<Animal>(record.animal);
                if (animal == nullptr)
                    continue;
                animal->encountersToday = record.encountersToday;
                animal->stress = std::min(record.stress, kMaxStress);
            }
        }

        // Schema 11 (D-3331): kiosks at work, the guests served this visit and the totals. Older files have none.
        EncounterState ReadWriteEncounterState(
            OrcaStream::ChunkStream& cs, const EncounterState& state, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaEncounters)
                return {};
            auto result = state;
            cs.readWriteVector(result.kiosks, [&cs](KioskRecord& kiosk) {
                cs.readWrite(kiosk.key.tile);
                cs.readWrite(kiosk.key.z);
                cs.readWrite(kiosk.key.edge);
                cs.readWriteVector(kiosk.queue, [&cs](EntityId& guest) { cs.readWrite(guest); });
                auto phase = static_cast<uint8_t>(kiosk.phase);
                cs.readWrite(phase);
                kiosk.phase = static_cast<EncounterPhase>(phase);
                cs.readWrite(kiosk.phaseTicks);
                cs.readWrite(kiosk.host);
                cs.readWrite(kiosk.animal);
                cs.readWrite(kiosk.stint);
            });
            cs.readWriteVector(result.servedGuests, [&cs](EntityId& guest) { cs.readWrite(guest); });
            cs.readWrite(result.totals.sold);
            cs.readWrite(result.totals.hostTicks);
            return result;
        }

        // Schema 12 (D-3417): each aquarium's tanks, stock, service keeper and totals. Older files have none.
        AquariumState ReadWriteAquariumState(OrcaStream::ChunkStream& cs, const AquariumState& state, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaAquarium)
                return {};
            auto result = state;
            cs.readWriteVector(result.aquariums, [&cs](AquariumRecord& record) {
                cs.readWrite(record.ride);
                cs.readWrite(record.serviceKeeper);
                cs.readWrite(record.serviceTick);
                cs.readWrite(record.totals.visits);
                cs.readWrite(record.totals.donations);
                cs.readWrite(record.totals.escapes);
                cs.readWriteVector(record.tanks, [&cs](AquariumTank& tank) {
                    auto kind = static_cast<uint8_t>(tank.kind);
                    cs.readWrite(kind);
                    tank.kind = static_cast<DisplayKind>(kind);
                    cs.readWrite(tank.water);
                    cs.readWrite(tank.food);
                    cs.readWrite(tank.denSecurity);
                    cs.readWriteVector(tank.stock, [&cs](TankStockRow& row) {
                        cs.readWrite(row.species);
                        cs.readWrite(row.count);
                    });
                });
            });
            return result;
        }

        // The loaded animal objects' tank traits, for checking loaded stock. Objects load before the park's chunks.
        TankSpeciesLookup LoadedTankSpecies()
        {
            auto* context = GetContext();
            if (context == nullptr)
                return [](ObjectEntryIndex) -> const DisplaySpeciesTraits* { return nullptr; };
            auto& objects = context->GetObjectManager();
            return TankSpeciesFrom([&objects](ObjectEntryIndex index) { return objects.GetLoadedObject<AnimalObject>(index); });
        }

        std::vector<TroughLevel> ReadWriteTroughLevels(
            OrcaStream::ChunkStream& cs, const std::vector<TroughLevel>& levels, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaCare)
                return {};
            auto result = levels;
            cs.readWriteVector(result, [&cs](TroughLevel& trough) {
                cs.readWrite(trough.tile);
                cs.readWrite(trough.baseZ);
                cs.readWrite(trough.level);
            });
            return result;
        }

        // File data is untrusted: troughs are binary-searched by key, so they must be a sorted set; levels above a full
        // trough are clamped.
        std::vector<TroughLevel> SanitiseTroughLevels(std::vector<TroughLevel> levels)
        {
            if (levels.size() > kMaxTroughRecords)
                throw std::runtime_error("Park file has corrupt zoo data: too many trough records");
            for (size_t i = 1; i < levels.size(); i++)
            {
                if (!TroughBefore(levels[i - 1], levels[i]))
                    throw std::runtime_error("Park file has corrupt zoo data: trough records are not sorted");
            }
            for (auto& trough : levels)
                trough.level = std::min(trough.level, kTroughCapacityDrinks);
            return levels;
        }

        CareTotals ReadWriteCareTotals(OrcaStream::ChunkStream& cs, const CareTotals& totals, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaCare)
                return {};
            auto result = totals;
            cs.readWrite(result.illnesses);
            cs.readWrite(result.injuries);
            cs.readWrite(result.treatments);
            cs.readWrite(result.illnessDeaths);
            cs.readWrite(result.recaptures);
            cs.readWrite(result.escapeesRemoved);
            return result;
        }

        struct HistoryRow
        {
            EntityId guest;
            GuestViewRecord record;
        };

        std::vector<HistoryRow> ReadWriteViewHistory(
            OrcaStream::ChunkStream& cs, const GuestViewHistory& history, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaGuestChoice)
                return {};
            std::vector<HistoryRow> rows;
            for (const auto& [guest, record] : history.records())
                rows.push_back({ guest, record });
            cs.readWriteVector(rows, [&cs](HistoryRow& row) {
                cs.readWrite(row.guest);
                cs.readWrite(row.record.peepId);
                cs.readWriteVector(row.record.viewedPens, [&cs](EnclosureId& pen) { cs.readWrite(pen); });
                cs.readWriteVector(row.record.seenSpecies, [&cs](ObjectEntryIndex& species) { cs.readWrite(species); });
                cs.readWriteVector(row.record.gaveUpPens, [&cs](EnclosureId& pen) { cs.readWrite(pen); });
                cs.readWrite(row.record.favouriteSpecies);
                cs.readWrite(row.record.favouriteRating);
            });
            return rows;
        }

        struct GoalRow
        {
            EntityId guest;
            uint32_t peepId{};
            uint8_t kind{};
            uint16_t ref{};
            TileCoordsXYZ tile;
            Direction edge{};
            uint32_t chosenTick{};
        };

        std::vector<GoalRow> ReadWriteAttractionGoals(
            OrcaStream::ChunkStream& cs, const AttractionGoals& goals, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaGuestChoice)
                return {};
            std::vector<GoalRow> rows;
            for (const auto& [guest, entry] : goals.entries())
            {
                rows.push_back({ guest, entry.peepId, static_cast<uint8_t>(entry.goal.ref.kind), entry.goal.ref.id,
                                 entry.goal.tile, entry.goal.edge, entry.goal.chosenTick });
            }
            cs.readWriteVector(rows, [&cs](GoalRow& row) {
                cs.readWrite(row.guest);
                cs.readWrite(row.peepId);
                cs.readWrite(row.kind);
                cs.readWrite(row.ref);
                cs.readWrite(row.tile);
                cs.readWrite(row.edge);
                cs.readWrite(row.chosenTick);
            });
            return rows;
        }

        // Schema 6 (D-1802). Older files load with rides off; a flag byte other than 0 or 1 is corrupt.
        constexpr uint8_t kFeatureRidesEnabled = 1 << 0;
        constexpr uint8_t kFeatureOpenArtOnly = 1 << 1;

        ZooFeatureFlags ReadWriteFeatureFlags(
            OrcaStream::ChunkStream& cs, const ZooFeatureFlags& features, uint32_t schemaVersion)
        {
            if (schemaVersion < kZooSchemaFeatureFlags)
                return {};
            // Bit 0 rides enabled, bit 1 open art only (D-2825); a park without open-art-only writes the byte as before.
            uint8_t flags = (features.ridesEnabled ? kFeatureRidesEnabled : 0) | (features.openArtOnly ? kFeatureOpenArtOnly : 0);
            cs.readWrite(flags);
            if ((flags & ~(kFeatureRidesEnabled | kFeatureOpenArtOnly)) != 0)
                throw std::runtime_error("Park file has corrupt zoo data: unknown zoo feature flags");
            return { (flags & kFeatureRidesEnabled) != 0, (flags & kFeatureOpenArtOnly) != 0 };
        }

        // The maps behind both lists rely on unique, sorted guest ids.
        template<typename TRow>
        void CheckGuestIds(const std::vector<TRow>& rows, const char* what)
        {
            if (rows.size() > kMaxGuestRecords)
                throw std::runtime_error(std::string("Park file has corrupt zoo data: too many ") + what);
            for (size_t i = 0; i < rows.size(); i++)
            {
                if (rows[i].guest.IsNull() || (i > 0 && !(rows[i - 1].guest < rows[i].guest)))
                    throw std::runtime_error(std::string("Park file has corrupt zoo data: ") + what + " are not sorted by guest");
            }
        }

        template<typename T>
        bool IsSortedSet(const std::vector<T>& list, size_t cap)
        {
            return list.size() <= cap && std::adjacent_find(list.begin(), list.end(), [](const T& a, const T& b) {
                                             return !(a < b);
                                         }) == list.end();
        }

        // File data is untrusted: history lists are binary-searched, so they must be sorted sets.
        GuestViewHistory::Records SanitiseViewHistory(std::vector<HistoryRow> rows)
        {
            CheckGuestIds(rows, "guest view histories");
            GuestViewHistory::Records records;
            for (auto& row : rows)
            {
                if (!IsSortedSet(row.record.viewedPens, kMaxViewedPensPerGuest)
                    || !IsSortedSet(row.record.seenSpecies, kMaxSeenSpeciesPerGuest)
                    || !IsSortedSet(row.record.gaveUpPens, kMaxGaveUpPensPerGuest))
                    throw std::runtime_error("Park file has corrupt zoo data: a guest view history is not a sorted set");
                records.emplace_hint(records.end(), row.guest, std::move(row.record));
            }
            return records;
        }

        // A goal must still lead to a view edge of a pen on the map; others are dropped (the guest picks again).
        AttractionGoals::Entries SanitiseAttractionGoals(
            const std::vector<GoalRow>& rows, const EnclosureRegistry& enclosures, const GameState_t& gameState)
        {
            CheckGuestIds(rows, "attraction goals");
            AttractionGoals::Entries entries;
            for (const auto& row : rows)
            {
                const auto pen = EnclosureId::FromUnderlying(row.ref);
                const bool onMap = row.tile.x >= 0 && row.tile.y >= 0 && row.tile.x < gameState.mapSize.x
                    && row.tile.y < gameState.mapSize.y;
                if (row.kind != static_cast<uint8_t>(Sim::AttractionKind::enclosure) || enclosures.get(pen) == nullptr
                    || row.edge >= kNumOrthogonalDirections || !onMap)
                    continue;
                const Sim::AttractionGoal goal{ { Sim::AttractionKind::enclosure, row.ref }, row.tile, row.edge, row.chosenTick };
                entries.emplace_hint(entries.end(), row.guest, GuestGoal{ row.peepId, goal });
            }
            return entries;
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
            cs.readWriteVector(
                enclosures, [&cs, schemaVersion](Enclosure& enclosure) { ReadWriteEnclosure(cs, enclosure, schemaVersion); });

            auto cooldowns = ReadWriteViewCooldowns(cs, state.viewCooldowns, schemaVersion);
            const auto welfare = ReadWriteAnimalWelfare(cs, schemaVersion);
            uint32_t guestsScared = state.guestsScared;
            if (schemaVersion >= kZooSchemaAnimalWelfare)
                cs.readWrite(guestsScared);
            auto history = ReadWriteViewHistory(cs, state.viewHistory, schemaVersion);
            const auto goals = ReadWriteAttractionGoals(cs, state.attractionGoals, schemaVersion);
            const auto features = ReadWriteFeatureFlags(cs, state.features, schemaVersion);
            const auto lifecycle = ReadWriteLifecycle(cs, schemaVersion);
            const auto totals = ReadWriteLifecycleTotals(cs, state.lifecycleTotals, schemaVersion);
            const auto care = ReadWriteAnimalCare(cs, schemaVersion);
            auto troughs = ReadWriteTroughLevels(cs, state.troughLevels, schemaVersion);
            const auto careTotals = ReadWriteCareTotals(cs, state.careTotals, schemaVersion);
            const auto motion = ReadWriteAnimalMotion(cs, schemaVersion);
            const auto flight = ReadWriteAnimalFlight(cs, schemaVersion);
            const auto animalEncounters = ReadWriteAnimalEncounters(cs, schemaVersion);
            auto encounters = ReadWriteEncounterState(cs, state.encounters, schemaVersion);
            auto aquariums = ReadWriteAquariumState(cs, state.aquariums, schemaVersion);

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
            state.features = features;
            state.lifecycleTotals = totals;
            state.lifecycleFromLegacyPark = schemaVersion < kZooSchemaLifecycle;
            ApplyAnimalWelfare(gameState, welfare);
            ApplyLifecycle(gameState, lifecycle);
            ApplyAnimalCare(gameState, care, schemaVersion);
            ApplyAnimalMotion(gameState, motion);
            ApplyAnimalFlight(gameState, flight);
            ApplyAnimalEncounters(gameState, animalEncounters);
            state.troughLevels = SanitiseTroughLevels(std::move(troughs));
            state.careTotals = careTotals;
            state.viewHistory = GuestViewHistory(SanitiseViewHistory(std::move(history)));
            state.attractionGoals = AttractionGoals(SanitiseAttractionGoals(goals, state.enclosures, gameState));
            // Guests are already loaded (entities chunk): records of guests who have left go now.
            state.viewHistory.pruneDeparted(gameState);
            state.attractionGoals.pruneDeparted(gameState);
            // Kiosk work in flight is checked against the entities the same way (D-3331).
            ValidateEncounterState(encounters);
            state.encounters = SanitiseEncounterState(std::move(encounters), gameState);
            // Rides are already loaded (rides chunk): a record whose aquarium is gone goes now (D-3417).
            ValidateAquariumState(aquariums, schemaVersion);
            state.aquariums = SanitiseAquariumState(std::move(aquariums), gameState, LoadedTankSpecies());
        });
        // Every build that writes v64+ files writes this chunk. Without it the file came from
        // somewhere else (an upstream v64 means something else), so its animals can't be trusted.
        if (os.getMode() == OrcaStream::Mode::reading && !found
            && os.getHeader().targetVersion >= kAnimalEntitiesVersion)
            throw std::runtime_error("Park file has no zoo data although its version requires it");
    }
} // namespace OpenRCT2::Zoo
