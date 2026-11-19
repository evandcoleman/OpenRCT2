/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../../core/Money.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace OpenRCT2::Zoo
{
    /**
     * Paid animal encounters (M23, D-3306, D-3311, D-3314). Pure integer rules with no game context and no
     * randomness: callers build the inputs from guests and animals and apply what comes back.
     */

    // What a guest brings to the offer.
    struct GuestOffer
    {
        money64 cash{};
        int32_t satisfaction{};            // the guest's happiness, 0-255
        bool hadEncounterThisVisit{};
    };

    // Raw money64 a guest is willing to pay per satisfaction point (D-3306).
    constexpr money64 kPricePerSatisfactionPoint = 3;

    // Willing: not yet had an encounter this visit, cash covers the price, and satisfaction x 3 does too.
    [[nodiscard]] bool IsWilling(const GuestOffer& guest, money64 price);

    // An animal that might serve a session, as the caller found it.
    struct ServerCandidate
    {
        uint32_t id{};
        uint8_t welfare{};
        uint8_t encountersToday{};
        bool isHoused{ true };
        bool hasCondition{};
        bool isInCare{};
        bool isFlying{};
        bool isSwimming{};
    };

    // An animal under this welfare is not put in front of guests.
    constexpr uint8_t kServerMinWelfare = 96;

    // Housed, healthy, not in care, on its feet and at or above kServerMinWelfare (D-3311).
    [[nodiscard]] bool IsEligibleServer(const ServerCandidate& animal);

    // The animal that serves the next session (D-3311): among the eligible, the one used least today, then the
    // lowest id. Returns its id, or nothing when no animal is eligible.
    [[nodiscard]] std::optional<uint32_t> PickServer(std::span<const ServerCandidate> animals);

    // Stress (D-3314): +8 per session over the daily allowance, -8 a day, in 0..kMaxStress.
    constexpr uint8_t kStressStep = 8;
    constexpr uint8_t kMaxStress = 32;

    // The day pass: the stress an animal starts tomorrow with, given today's sessions and its species' allowance.
    [[nodiscard]] uint8_t NextStress(uint8_t stress, uint8_t encountersToday, uint8_t dailyPerAnimal);

    // The welfare an animal shows under `stress`: the D-1001 capped welfare less the stress (at most kMaxStress),
    // never below 0. Never above the welfare it is given.
    [[nodiscard]] uint8_t ApplyStress(uint8_t cappedWelfare, uint8_t stress);
} // namespace OpenRCT2::Zoo
