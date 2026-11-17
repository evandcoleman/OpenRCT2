/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Attraction.h"

namespace OpenRCT2::Sim
{
    void AttractionRegistry::add(IAttractionProvider& provider)
    {
        _providers.push_back(&provider);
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
} // namespace OpenRCT2::Sim
