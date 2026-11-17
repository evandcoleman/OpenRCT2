/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Money.hpp"
#include "../world/Location.hpp"

#include <cstdint>

namespace OpenRCT2
{
    struct GameState_t;
    struct Guest;
} // namespace OpenRCT2

namespace OpenRCT2::Sim
{
    class AttractionRegistry;
}

/**
 * Guests viewing an attraction (a zoo enclosure, ...) from the footpath next to it (D-106).
 * Viewing reuses PeepState::watching: the guest stands at one of the watching slots on the
 * edge facing the attraction, with currentRide null and kSeatFlagAttraction set. Which
 * attraction it was is re-resolved from (tile, edge) when the view ends, so a fence or
 * enclosure removed meanwhile yields no effect.
 */
namespace OpenRCT2
{
    // Spare currentSeat bit marking a watching guest as viewing an attraction. currentSeat
    // shares storage with standingFlags while watching: bit 0 (new ride), bit 1 (tall ride)
    // and bit 7 (stand timer) are taken; bit 2 is unused by core.
    constexpr uint8_t kSeatFlagAttraction = 1 << 2;

    // Whether a flat path spot has a free watching position across `edge` (benches leave two of the four).
    [[nodiscard]] bool HasFreeViewSlot(const TileCoordsXYZ& pathTile, Direction edge);

    // D-1507: a guest who enjoyed a view from a donation-box tile gives this much per point of satisfaction
    // (raw money, so 10p), capped at the cash in its pocket.
    constexpr money64 kDonationPerSatisfactionPoint = 1;

    // Where a watching guest stands on its path tile, indexed by `var37 & 0x1F`
    // (`edge | position << 2`). Moved here from Guest.cpp so viewing shares the slots.
    /** rct2: 0x00981F4C, 0x00981F4E */
    // clang-format off
    inline constexpr CoordsXY kWatchingPositionOffsets[32] = {
        {  7,  5 },
        {  5, 25 },
        { 25,  5 },
        {  5,  7 },
        {  7,  9 },
        {  9, 25 },
        { 25,  9 },
        {  9,  7 },
        {  7, 23 },
        { 23, 25 },
        { 25, 23 },
        { 23,  7 },
        {  7, 27 },
        { 27, 25 },
        { 25, 27 },
        { 27,  7 },
        {  7,  0 },
        {  0, 25 },
        { 25,  0 },
        {  0,  7 },
        {  7,  0 },
        {  0, 25 },
        { 25,  0 },
        {  0,  7 },
        {  7,  0 },
        {  0, 25 },
        { 25,  0 },
        {  0,  7 },
        {  7,  0 },
        {  0, 25 },
        { 25,  0 },
        {  0,  7 },
    };
    // clang-format on

    /**
     * From Guest::updateWalking at a waypoint, before the ride-watching happiness gate
     * (D-107). Starts viewing when the guest is fit to (not leaving, nausea and toilet
     * <= 140), stands on a flat path tile with a free edge facing a viewable attraction,
     * wins the registry's view chance and finds a free slot on that edge. Consumes no
     * ScenarioRand unless an attraction is in view, so parks without any are unaffected.
     * True when the guest is now watching.
     */
    bool GuestTryViewAttraction(Guest& guest);
    bool GuestTryViewAttraction(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState);

    // From Guest::updateWatching when the view ends: applies the attraction's satisfaction
    // to happinessTarget and records the view; a pleased guest on a donation-box tile donates
    // (D-1507, no ScenarioRand). Clears kSeatFlagAttraction.
    void GuestFinishViewing(Guest& guest);
    void GuestFinishViewing(Guest& guest, Sim::AttractionRegistry& attractions, GameState_t& gameState);
} // namespace OpenRCT2
