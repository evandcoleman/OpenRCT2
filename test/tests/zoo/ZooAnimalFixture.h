/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "ZooTestFixture.h"

#include <openrct2/object/ObjectTypes.h>
#include <openrct2/world/Location.hpp>
#include <openrct2/zoo/ZooIdentifiers.h>
#include <string_view>

namespace OpenRCT2::Zoo
{
    struct Animal;
    struct Enclosure;
} // namespace OpenRCT2::Zoo

namespace OpenRCT2::ZooTest
{
    // The capybara's walk gait, 0.23 tiles a game-second (D-2705): a tile in about 174 ticks.
    constexpr uint32_t kCapybaraTicksPerTile = 175;

    /**
     * A 16x16 park with one fenced 4x4 region (tiles 4..7, 4..7) and a footpath along the
     * fence's north side (y = 3, x = 3..8), plus the capybara species loaded.
     */
    class ZooAnimalFixture : public ZooTestFixture
    {
    protected:
        static constexpr TileCoordsXY kEnclosureMin{ 4, 4 };
        static constexpr TileCoordsXY kEnclosureMax{ 7, 7 };

        ObjectEntryIndex capybara = kObjectEntryIndexNull;

        void buildPark();
        // Loads the capybara and seeds the RNG; buildPark calls it, custom parks call it after building.
        void loadSpecies();
        // Loads another species object (by identifier) and returns its entry index (null if it failed to load).
        ObjectEntryIndex loadSpeciesObject(std::string_view objectId);
        // Tile centre at surface height.
        CoordsXYZ tileCentre(const TileCoordsXY& tile);
        // Creates (or finds) the enclosure around `tile` directly in the registry.
        Zoo::EnclosureId encloseAround(const TileCoordsXY& tile);
        Zoo::Animal* spawnAnimal(const TileCoordsXY& tile, Zoo::EnclosureId enclosure);
        Zoo::Animal* spawnAnimal(const TileCoordsXY& tile, Zoo::EnclosureId enclosure, ObjectEntryIndex species);
        const Zoo::Enclosure* enclosure(Zoo::EnclosureId id);
    };
} // namespace OpenRCT2::ZooTest
