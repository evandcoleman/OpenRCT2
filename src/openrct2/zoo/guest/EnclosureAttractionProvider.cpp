/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "EnclosureAttractionProvider.h"

#include "../../GameState.h"
#include "../../localisation/StringIds.h"
#include "../../entity/EntityList.h"
#include "../../entity/Guest.h"
#include "../../object/WallSceneryEntry.h"
#include "../../peep/GuestViewing.h"
#include "../../ride/ShopItem.h"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"
#include "../../world/tile_element/WallElement.h"
#include "../ZooState.h"
#include "../encounter/EncounterGuestQueue.h"
#include "../encounter/EncounterKiosk.h"
#include "../encounter/EncounterQueue.h"
#include "../encounter/EncounterSession.h"
#include "../entity/Animal.h"
#include "../welfare/DungLevel.h"
#include "EnclosureChoice.h"

#include <algorithm>
#include <map>

namespace OpenRCT2::Zoo
{
    namespace
    {
        // Guest eye band above the path surface, as ride watching uses it (Guest.cpp).
        constexpr int32_t kEyeBandBottom = 1 * kCoordsZStep;
        constexpr int32_t kEyeBandTop = 4 * kCoordsZStep;

        // True when a non-transparent wall on `tile`, facing `direction`, blocks the eye band at `eyeZ`.
        bool OpaqueWallOnEdge(const TileCoordsXY& tile, Direction direction, int32_t pathZ)
        {
            for (const auto* wall : TileElementsView<WallElement>(tile))
            {
                // Ghosts are build previews and never part of the simulation.
                if (wall->isGhost() || wall->getDirection() != direction)
                    continue;
                const auto* entry = wall->getEntry();
                if (entry == nullptr || entry->flags2.has(WallSceneryFlag2::isTransparent))
                    continue;
                if (pathZ + kEyeBandTop <= wall->getBaseZ() || pathZ + kEyeBandBottom >= wall->getClearanceZ())
                    continue;
                return true;
            }
            return false;
        }

        // D-120: the edge has no wall at eye height, or only transparent ones (checked on both sides).
        bool HasLineOfSight(const TileCoordsXYZ& pathTile, Direction edge)
        {
            const TileCoordsXY from{ pathTile.x, pathTile.y };
            const auto to = from + TileDirectionDelta[edge];
            const auto pathZ = pathTile.z * kCoordsZStep;
            return !OpaqueWallOnEdge(from, edge, pathZ) && !OpaqueWallOnEdge(to, DirectionReverse(edge), pathZ);
        }

        // A path inside an aviary looks at the birds on the open tiles beside it (M21, D-3111).
        bool IsInteriorView(const Enclosure& enclosure, const ViewEdge& viewEdge)
        {
            if (enclosure.kind != ExhibitKind::aviary)
                return false;
            const auto& paths = enclosure.interiorPaths;
            if (std::find(paths.begin(), paths.end(), viewEdge.pathTile) == paths.end())
                return false;
            const TileCoordsXY facing = TileCoordsXY{ viewEdge.pathTile.x, viewEdge.pathTile.y } + TileDirectionDelta[viewEdge.edge];
            return std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), facing, TileOrder{});
        }

        // A view across a moat (M26, D-3740): the edge looks at moat, not at a tile of the enclosure.
        bool IsMoatView(const Enclosure& enclosure, const ViewEdge& viewEdge)
        {
            const TileCoordsXY facing = TileCoordsXY{ viewEdge.pathTile.x, viewEdge.pathTile.y } + TileDirectionDelta[viewEdge.edge];
            return !std::binary_search(enclosure.tiles.begin(), enclosure.tiles.end(), facing, TileOrder{})
                && std::find(enclosure.viewEdges.begin(), enclosure.viewEdges.end(), viewEdge) != enclosure.viewEdges.end();
        }

        const Enclosure* EnclosureFacing(const ZooState& zoo, const ViewEdge& viewEdge)
        {
            for (const auto& enclosure : zoo.enclosures.all())
            {
                if (std::find(enclosure.viewEdges.begin(), enclosure.viewEdges.end(), viewEdge) != enclosure.viewEdges.end()
                    || IsInteriorView(enclosure, viewEdge))
                    return &enclosure;
            }
            return nullptr;
        }

        bool GlassOnEdge(const TileCoordsXY& tile, Direction direction)
        {
            for (const auto* wall : TileElementsView<WallElement>(tile))
            {
                if (wall->isGhost() || wall->getDirection() != direction)
                    continue;
                const auto* entry = wall->getEntry();
                if (entry != nullptr && entry->zooBarrier == BarrierClass::glass)
                    return true;
            }
            return false;
        }

        // What the guest looks through or stands in, as GuestFinishViewing set it up: its path tile and view edge.
        int32_t ViewPercentFor(const Enclosure& enclosure, const Guest& guest)
        {
            const TileCoordsXYZ pathTile{ guest.nextLoc };
            const auto edge = static_cast<Direction>(guest.var37 & 3);
            if (IsInteriorView(enclosure, { pathTile, edge }) || IsMoatView(enclosure, { pathTile, edge }))
                return kShowcaseViewPercent;
            const TileCoordsXY from{ pathTile.x, pathTile.y };
            if (enclosure.kind == ExhibitKind::water
                && (GlassOnEdge(from, edge) || GlassOnEdge(from + TileDirectionDelta[edge], DirectionReverse(edge))))
                return kShowcaseViewPercent;
            return 100;
        }

        // A pleasing view of a pen with an open kiosk is worth a tenth more, after the showcase multiplier (D-3313).
        int32_t WithKioskPercent(int32_t percent, bool hasOpenKiosk)
        {
            return hasOpenKiosk ? percent * kKioskViewPercent / 100 : percent;
        }

        // The pen's satisfaction as the park rating and the guests' choice see it: the kiosk's tenth on a pleasing pen.
        int16_t PenSatisfaction(const ZooState& zoo, const EnclosureId pen, const EnclosureAudience& audience)
        {
            const auto satisfaction = ViewSatisfaction(audience);
            if (satisfaction <= 0)
                return satisfaction;
            return static_cast<int16_t>(WithKioskPercent(satisfaction, HasOpenKiosk(zoo, pen)));
        }

        bool HasAnimal(EnclosureId enclosure)
        {
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->enclosure == enclosure)
                    return true;
            }
            return false;
        }

        Sim::AttractionRef RefTo(EnclosureId id)
        {
            return { Sim::AttractionKind::enclosure, id.ToUnderlying() };
        }

        EnclosureId EnclosureOf(Sim::AttractionRef ref)
        {
            return ref.kind == Sim::AttractionKind::enclosure ? EnclosureId::FromUnderlying(ref.id) : EnclosureId::GetNull();
        }

        // Guests only view from a flat path tile, across an edge with no path connection (GuestTryViewAttraction).
        bool IsViewingSpot(const ViewEdge& edge)
        {
            const auto* path = MapGetPathElementAt(edge.pathTile);
            return path != nullptr && !path->isSloped() && !(path->getEdges() & (1u << edge.edge));
        }

        bool HasSeenAll(const GuestViewRecord* record, const std::vector<ObjectEntryIndex>& species)
        {
            return record != nullptr
                && std::all_of(species.begin(), species.end(), [record](ObjectEntryIndex s) { return record->hasSeen(s); });
        }

        // Goals that end with the pen out of reach (D-1512). Offering it again could hold the guest in the park
        // for good, since a guest with a goal does not leave. A superseded goal says nothing about the pen.
        bool IsGivingUp(Sim::GoalEnd reason)
        {
            return reason == Sim::GoalEnd::unreachable || reason == Sim::GoalEnd::timedOut
                || reason == Sim::GoalEnd::invalid;
        }
    } // namespace

    int16_t ViewSatisfaction(const EnclosureAudience& audience)
    {
        if (audience.animals == 0)
            return 0;
        // Mean appeal x (mean welfare - neutral), in exact integer maths over the sums.
        const int64_t n = audience.animals;
        const int64_t neutral = kWelfareNeutral + audience.dungPenalty / 2;
        const int64_t numerator = int64_t{ audience.appealSum } * (int64_t{ audience.welfareSum } - neutral * n);
        return static_cast<int16_t>(numerator / (kViewScale * n * n));
    }

    uint32_t AttractionValue(const EnclosureAudience& audience)
    {
        if (audience.animals == 0)
            return 0;
        const uint64_t n = audience.animals;
        return static_cast<uint32_t>((uint64_t{ audience.appealSum } * audience.welfareSum) / (n * n * Animal::kMaxNeed));
    }

    EnclosureAttractionProvider::EnclosureAttractionProvider(SpeciesLookup speciesLookup)
        : _speciesLookup(std::move(speciesLookup))
    {
    }

    std::optional<Sim::AttractionRef> EnclosureAttractionProvider::findViewable(
        const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr || zoo->enclosures.all().empty())
            return std::nullopt;
        const auto* enclosure = EnclosureFacing(*zoo, ViewEdge{ pathTile, edge });
        if (enclosure == nullptr || !HasAnimal(enclosure->id) || !HasLineOfSight(pathTile, edge))
            return std::nullopt;
        return RefTo(enclosure->id);
    }

    int16_t EnclosureAttractionProvider::viewSatisfaction(
        const GameState_t& gameState, Sim::AttractionRef ref, const Guest& guest) const
    {
        const auto satisfaction = ViewSatisfaction(audienceOf(EnclosureOf(ref)));
        const auto* zoo = gameState.modules.find<ZooState>();
        const auto* enclosure = zoo == nullptr ? nullptr : zoo->enclosures.get(EnclosureOf(ref));
        // Only a pleasing view is made better: an unhappy animal behind glass is no more upsetting than behind a fence.
        if (satisfaction <= 0 || enclosure == nullptr)
            return satisfaction;
        const auto percent = WithKioskPercent(ViewPercentFor(*enclosure, guest), HasOpenKiosk(*zoo, enclosure->id));
        return static_cast<int16_t>(satisfaction * percent / 100);
    }

    bool EnclosureAttractionProvider::canView(const GameState_t& gameState, Sim::AttractionRef ref, const Guest& guest) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        return zoo == nullptr || !zoo->viewCooldowns.isCoolingDown(guest.id, EnclosureOf(ref), gameState.currentTicks);
    }

    void EnclosureAttractionProvider::onViewed(
        GameState_t& gameState, Sim::AttractionRef ref, Guest& guest, int16_t satisfaction)
    {
        auto& zoo = GetZooState(gameState);
        const auto enclosure = EnclosureOf(ref);
        zoo.enclosures.recordView(enclosure, satisfaction);
        zoo.viewCooldowns.start(guest.id, enclosure, gameState.currentTicks);
        recordInHistory(zoo.viewHistory.recordFor(guest.id, guest.peepId), enclosure, guest, satisfaction);

        // Guests say what they made of the animals (D-1007).
        const auto audience = audienceOf(enclosure);
        if (audience.animals == 0)
            return;
        // The thought names the species that clearly leads the pen, else "the animals" (D-2707).
        const auto leader = leadingSpecies(enclosure);
        const auto subject = leader.has_value() ? static_cast<uint16_t>(*leader) : kPeepThoughtItemNone;
        switch (ViewReactionFor(static_cast<uint8_t>(audience.welfareSum / audience.animals)))
        {
            case ViewReaction::happy:
                guest.insertNewThought(PeepThoughtType::animalsHappy, subject);
                break;
            case ViewReaction::sad:
                guest.insertNewThought(PeepThoughtType::animalsUnhappy, subject);
                break;
            case ViewReaction::none:
                break;
        }
    }

    bool EnclosureAttractionProvider::queueAfterView(GameState_t& gameState, Sim::AttractionRef, Guest& guest)
    {
        return TryQueueGuest(gameState, guest);
    }

    bool EnclosureAttractionProvider::holdsViewer(const GameState_t& gameState, const Guest& guest) const
    {
        return IsGuestHeld(gameState, guest);
    }

    std::optional<Sim::ViewingText> EnclosureAttractionProvider::queueingText(const GameState_t& gameState, const Guest& guest) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return std::nullopt;
        const auto at = FindKioskAt(*zoo, TileCoordsXYZ{ guest.nextLoc }, static_cast<Direction>(guest.var37 & 3));
        const auto offer = at.has_value() ? PenOffer(at->enclosure) : std::nullopt;
        const auto* species = offer.has_value() ? _speciesLookup(offer->species) : nullptr;
        if (species == nullptr || species->getPluralStringId() == kStringIdNone)
            return std::nullopt;
        const bool isFeeding = offer->kind == EncounterKind::feed;
        // The front guest of a running session is no longer waiting: it is feeding or meeting (D-3338).
        const auto place = PlaceOf(zoo->encounters, guest.id);
        const auto* record = place.has_value() ? FindRecord(zoo->encounters, place->kiosk) : nullptr;
        if (place.has_value() && place->slot == 0 && record != nullptr && record->phase == EncounterPhase::inSession)
            return Sim::ViewingText{ isFeeding ? STR_ZOO_FEEDING_SPECIES : STR_ZOO_MEETING_SPECIES,
                                     isFeeding ? STR_ZOO_GUESTS_FEEDING_SPECIES : STR_ZOO_GUESTS_MEETING_SPECIES,
                                     species->getPluralStringId() };
        return Sim::ViewingText{ isFeeding ? STR_ZOO_WAITING_TO_FEED_SPECIES : STR_ZOO_WAITING_TO_MEET_SPECIES,
                                 isFeeding ? STR_ZOO_GUESTS_WAITING_TO_FEED_SPECIES : STR_ZOO_GUESTS_WAITING_TO_MEET_SPECIES,
                                 species->getPluralStringId() };
    }

    bool EnclosureAttractionProvider::viewFromRide(GameState_t& gameState, EnclosureId enclosure, Guest& guest)
    {
        const auto ref = RefTo(enclosure);
        if (!canView(gameState, ref, guest))
            return false;
        const auto audience = audienceOf(enclosure);
        if (audience.animals == 0)
            return false;
        const auto satisfaction = static_cast<int16_t>(ViewSatisfaction(audience) / kRideViewShare);
        guest.happinessTarget = static_cast<uint8_t>(
            std::clamp<int32_t>(guest.happinessTarget + satisfaction, 0, kPeepMaxHappiness));
        onViewed(gameState, ref, guest, satisfaction);
        return true;
    }

    void EnclosureAttractionProvider::recordInHistory(
        GuestViewRecord& record, EnclosureId enclosure, const Guest& guest, int16_t satisfaction) const
    {
        const auto species = residentSpecies(enclosure);
        // Like GuestUpdateFavouriteRide: rated draw / 4 + satisfaction, with the draw as the guest saw it before
        // this view. A pen that didn't please the guest can't be its favourite.
        const auto draw = EnclosureDraw(satisfaction, HasSeenAll(&record, species));
        const auto rating = static_cast<uint8_t>(std::clamp<int32_t>(draw / 4 + satisfaction, 0, kPeepMaxHappiness));
        if (satisfaction > 0 && !species.empty() && rating >= record.favouriteRating && guest.happiness >= kFavouriteHappiness
            && guest.happinessTarget >= kFavouriteHappiness)
        {
            record.favouriteRating = rating;
            record.favouriteSpecies = mostAppealing(species);
        }
        record.addViewedPen(enclosure);
        for (const auto s : species)
            record.addSeenSpecies(s);
    }

    ObjectEntryIndex EnclosureAttractionProvider::mostAppealing(const std::vector<ObjectEntryIndex>& species) const
    {
        ObjectEntryIndex best = kObjectEntryIndexNull;
        int32_t bestAppeal = -1;
        for (const auto s : species)
        {
            const auto* object = _speciesLookup(s);
            const int32_t appeal = object != nullptr ? object->getSpecies().appeal : 0;
            if (appeal > bestAppeal)
            {
                bestAppeal = appeal;
                best = s;
            }
        }
        return best;
    }

    std::vector<ObjectEntryIndex> EnclosureAttractionProvider::residentSpecies(EnclosureId enclosure) const
    {
        std::vector<ObjectEntryIndex> species;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure != enclosure)
                continue;
            const auto it = std::lower_bound(species.begin(), species.end(), animal->speciesIndex);
            if (it == species.end() || *it != animal->speciesIndex)
                species.insert(it, animal->speciesIndex);
        }
        return species;
    }

    void EnclosureAttractionProvider::appendCandidates(
        const GameState_t& gameState, Guest& guest, std::vector<Sim::AttractionCandidate>& out) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr || zoo->enclosures.all().empty())
            return;
        const auto* record = zoo->viewHistory.find(guest.id, guest.peepId);
        if (record != nullptr && record->isFull())
            return;
        const TileCoordsXY from{ CoordsXY{ guest.x, guest.y } };
        const bool hasMap = guest.hasItem(ShopItem::map);
        std::vector<ViewEdge> spots;
        for (const auto& enclosure : zoo->enclosures.all())
        {
            if (record != nullptr && (record->hasViewed(enclosure.id) || record->hasGivenUp(enclosure.id)))
                continue;
            const auto satisfaction = PenSatisfaction(*zoo, enclosure.id, audienceOf(enclosure.id));
            if (satisfaction <= 0)
                continue;
            spots.clear();
            for (const auto& edge : enclosure.viewEdges)
            {
                if (IsViewingSpot(edge) && findViewable(gameState, edge.pathTile, edge.edge) == RefTo(enclosure.id))
                    spots.push_back(edge);
            }
            // A willing guest comes for the kiosk, so its goal is the hatch's edge, not the nearest fence (D-3306).
            if (auto kioskSpots = KioskGoalEdges(gameState, guest, enclosure.id, spots); !kioskSpots.empty())
                spots = std::move(kioskSpots);
            const bool isKnown = hasMap || std::any_of(spots.begin(), spots.end(), [&from](const ViewEdge& edge) {
                return IsWithinSight(from, { edge.pathTile.x, edge.pathTile.y });
            });
            const auto goal = NearestViewEdge(spots, from);
            if (!isKnown || !goal.has_value())
                continue;
            const auto draw = EnclosureDraw(satisfaction, HasSeenAll(record, residentSpecies(enclosure.id)));
            out.push_back({ nullptr, RefTo(enclosure.id), draw, goal->pathTile, goal->edge });
        }
    }

    void EnclosureAttractionProvider::setGoal(GameState_t& gameState, Guest& guest, const Sim::AttractionCandidate& candidate)
    {
        auto& zoo = GetZooState(gameState);
        const auto enclosure = EnclosureOf(candidate.ref);
        if (zoo.enclosures.get(enclosure) == nullptr)
            return;
        zoo.attractionGoals.set(
            guest.id, guest.peepId, { candidate.ref, candidate.goalTile, candidate.goalEdge, gameState.currentTicks });
        zoo.enclosures.recordGoalChosen(enclosure);
        guest.resetPathfindGoal();
        guest.windowInvalidateFlags |= PEEP_INVALIDATE_PEEP_ACTION;
    }

    std::optional<Sim::AttractionGoal> EnclosureAttractionProvider::goalOf(const GameState_t& gameState, const Guest& guest) const
    {
        const auto* zoo = gameState.modules.find<ZooState>();
        return zoo == nullptr ? std::nullopt : zoo->attractionGoals.find(guest.id, guest.peepId);
    }

    void EnclosureAttractionProvider::clearGoal(GameState_t& gameState, const Guest& guest, Sim::GoalEnd reason)
    {
        auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return;
        const auto goal = zoo->attractionGoals.find(guest.id, guest.peepId);
        if (!goal.has_value())
            return;
        zoo->attractionGoals.clear(guest.id);
        const auto pen = EnclosureOf(goal->ref);
        if (reason == Sim::GoalEnd::arrived)
            zoo->enclosures.recordGoalArrival(pen);
        else if (IsGivingUp(reason))
            zoo->viewHistory.recordFor(guest.id, guest.peepId).addGaveUpPen(pen);
    }

    bool EnclosureAttractionProvider::moveGoal(GameState_t& gameState, Guest& guest)
    {
        auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return false;
        const auto goal = zoo->attractionGoals.find(guest.id, guest.peepId);
        const auto* enclosure = goal.has_value() ? zoo->enclosures.get(EnclosureOf(goal->ref)) : nullptr;
        if (enclosure == nullptr)
            return false;
        std::vector<ViewEdge> spots;
        for (const auto& edge : enclosure->viewEdges)
        {
            const bool isCurrent = edge.pathTile == goal->tile && edge.edge == goal->edge;
            if (!isCurrent && IsViewingSpot(edge) && findViewable(gameState, edge.pathTile, edge.edge) == goal->ref
                && HasFreeViewSlot(edge.pathTile, edge.edge))
                spots.push_back(edge);
        }
        const auto next = NearestViewEdge(spots, TileCoordsXY{ CoordsXY{ guest.x, guest.y } });
        if (!next.has_value())
            return false;
        zoo->attractionGoals.set(guest.id, guest.peepId, { goal->ref, next->pathTile, next->edge, goal->chosenTick });
        guest.resetPathfindGoal();
        return true;
    }

    std::optional<ObjectEntryIndex> EnclosureAttractionProvider::leadingSpecies(EnclosureId enclosure) const
    {
        std::map<ObjectEntryIndex, uint32_t> heads;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure == enclosure)
                heads[animal->speciesIndex]++;
        }
        const auto leader = std::max_element(
            heads.begin(), heads.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        if (leader == heads.end()
            || std::count_if(heads.begin(), heads.end(), [&leader](const auto& h) { return h.second == leader->second; }) != 1)
            return std::nullopt;
        return leader->first;
    }

    std::optional<StringId> EnclosureAttractionProvider::thoughtSubject(uint16_t item) const
    {
        const auto* species = _speciesLookup(static_cast<ObjectEntryIndex>(item));
        if (species == nullptr || species->getPluralStringId() == kStringIdNone)
            return std::nullopt;
        return species->getPluralStringId();
    }

    std::optional<Sim::ViewingText> EnclosureAttractionProvider::viewingText(const GameState_t&, Sim::AttractionRef ref) const
    {
        const auto leader = leadingSpecies(EnclosureOf(ref));
        const auto* species = leader.has_value() ? _speciesLookup(*leader) : nullptr;
        if (species != nullptr && species->getPluralStringId() != kStringIdNone)
            return Sim::ViewingText{ STR_ZOO_WATCHING_SPECIES, STR_ZOO_GUESTS_WATCHING_SPECIES, species->getPluralStringId() };
        return Sim::ViewingText{ STR_ZOO_WATCHING_ANIMALS, STR_ZOO_GUESTS_WATCHING_ANIMALS, kStringIdNone };
    }

    EnclosureAudience EnclosureAttractionProvider::audienceOf(EnclosureId enclosure) const
    {
        return AudienceOf(enclosure, _speciesLookup);
    }

    EnclosureAudience AudienceOf(EnclosureId enclosure, const SpeciesLookup& speciesLookup)
    {
        EnclosureAudience audience;
        if (enclosure.IsNull())
            return audience;
        for (const auto* animal : EntityList<Animal>())
        {
            if (animal->enclosure != enclosure)
                continue;
            const auto* species = speciesLookup(animal->speciesIndex);
            audience.animals++;
            audience.appealSum += species != nullptr ? species->getSpecies().appeal : 0;
            audience.welfareSum += animal->welfare;
        }
        if (audience.animals > 0)
        {
            const auto* zoo = getGameState().modules.find<ZooState>();
            const auto* pen = zoo != nullptr ? zoo->enclosures.get(enclosure) : nullptr;
            if (pen != nullptr)
                audience.dungPenalty = DungPenalty(DungIn(CountDungByEnclosure(zoo->enclosures), enclosure), pen->tiles.size());
        }
        return audience;
    }

    Sim::AttractionContribution EnclosureAttractionProvider::contribution(const GameState_t& gameState) const
    {
        Sim::AttractionContribution total;
        const auto* zoo = gameState.modules.find<ZooState>();
        if (zoo == nullptr)
            return total;
        for (const auto& enclosure : zoo->enclosures.all())
        {
            const auto audience = audienceOf(enclosure.id);
            if (audience.animals == 0)
                continue;
            const auto value = AttractionValue(audience);
            total.count++;
            total.guestCapacity += value;
            total.valueForMoney += value * kValueForMoneyPerPoint;
            total.ratingPoints += kRatingPerSatisfactionPoint * PenSatisfaction(*zoo, enclosure.id, audience);
        }
        return total;
    }
} // namespace OpenRCT2::Zoo
