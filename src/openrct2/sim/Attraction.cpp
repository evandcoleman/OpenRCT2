/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Attraction.h"

#include <algorithm>

namespace OpenRCT2::Sim
{
    void AttractionRegistry::add(IAttractionProvider& provider)
    {
        _providers.push_back(&provider);
    }

    void AttractionRegistry::addFirst(IAttractionProvider& provider)
    {
        _providers.insert(_providers.begin(), &provider);
    }

    std::optional<ViewableAttraction> AttractionRegistry::findViewable(
        const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const
    {
        for (auto* provider : _providers)
        {
            if (auto ref = provider->findViewable(gameState, pathTile, edge); ref.has_value())
                return ViewableAttraction{ provider, *ref };
        }
        return std::nullopt;
    }

    std::optional<ViewingText> AttractionRegistry::viewingText(
        const GameState_t& gameState, const TileCoordsXYZ& pathTile, Direction edge) const
    {
        const auto viewed = findViewable(gameState, pathTile, edge);
        return viewed.has_value() ? viewed->provider->viewingText(gameState, viewed->ref) : std::nullopt;
    }

    bool AttractionRegistry::holdsViewer(const GameState_t& gameState, const Guest& guest) const
    {
        return std::any_of(_providers.begin(), _providers.end(), [&](const IAttractionProvider* provider) {
            return provider->holdsViewer(gameState, guest);
        });
    }

    std::optional<ViewingText> AttractionRegistry::queueingText(const GameState_t& gameState, const Guest& guest) const
    {
        for (const auto* provider : _providers)
        {
            if (auto text = provider->queueingText(gameState, guest); text.has_value())
                return text;
        }
        return std::nullopt;
    }

    std::optional<StringId> AttractionRegistry::thoughtSubject(uint16_t item) const
    {
        for (auto* provider : _providers)
        {
            if (auto subject = provider->thoughtSubject(item); subject.has_value())
                return subject;
        }
        return std::nullopt;
    }

    std::optional<AttractionCandidate> AttractionRegistry::pickBest(const GameState_t& gameState, Guest& guest) const
    {
        std::optional<AttractionCandidate> best;
        std::vector<AttractionCandidate> candidates;
        for (auto* provider : _providers)
        {
            candidates.clear();
            provider->appendCandidates(gameState, guest, candidates);
            for (auto& candidate : candidates)
            {
                if (candidate.draw <= 0 || (!_viewGoalsEnabled && candidate.ref.kind != AttractionKind::ride))
                    continue;
                candidate.provider = provider;
                // A later provider only wins with a strictly higher draw; within one, the lower id wins ties.
                const bool isBetter = !best.has_value() || candidate.draw > best->draw
                    || (candidate.draw == best->draw && best->provider == candidate.provider
                        && candidate.ref.id < best->ref.id);
                if (isBetter)
                    best = candidate;
            }
        }
        return best;
    }

    std::optional<AttractionGoal> AttractionRegistry::goalOf(const GameState_t& gameState, const Guest& guest) const
    {
        for (const auto* provider : _providers)
        {
            if (auto goal = provider->goalOf(gameState, guest); goal.has_value())
                return goal;
        }
        return std::nullopt;
    }

    void AttractionRegistry::clearGoal(GameState_t& gameState, const Guest& guest, GoalEnd reason) const
    {
        for (auto* provider : _providers)
            provider->clearGoal(gameState, guest, reason);
    }

    bool AttractionRegistry::moveGoal(GameState_t& gameState, Guest& guest) const
    {
        return std::any_of(
            _providers.begin(), _providers.end(), [&](IAttractionProvider* provider) { return provider->moveGoal(gameState, guest); });
    }
} // namespace OpenRCT2::Sim
