/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooAnimalFixture.h"

#include "ZooTestData.h"

#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

namespace OpenRCT2::ZooTest
{
    void ZooAnimalFixture::buildPark()
    {
        auto result = Zoo::ScriptedParkBuilder(gameState(), *context)
                          .map(16, 16)
                          .flatLand(14)
                          .ownAll()
                          .fenceRect(kEnclosureMin, kEnclosureMax)
                          .pathLine({ 3, 3 }, { 8, 3 })
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
    }

    void ZooAnimalFixture::loadSpecies()
    {
        auto& objectManager = context->GetObjectManager();
        ASSERT_NE(objectManager.LoadObject(kCapybaraObjectId), nullptr);
        capybara = objectManager.GetLoadedObjectEntryIndex(kCapybaraObjectId);
        ASSERT_NE(capybara, kObjectEntryIndexNull);
        seed();
    }

    ObjectEntryIndex ZooAnimalFixture::loadSpeciesObject(std::string_view objectId)
    {
        auto& objectManager = context->GetObjectManager();
        if (objectManager.LoadObject(objectId) == nullptr)
            return kObjectEntryIndexNull;
        return objectManager.GetLoadedObjectEntryIndex(objectId);
    }

    CoordsXYZ ZooAnimalFixture::tileCentre(const TileCoordsXY& tile)
    {
        const auto centre = tile.toCoordsXY().toTileCentre();
        return { centre, TileElementHeight(centre) };
    }

    Zoo::EnclosureId ZooAnimalFixture::encloseAround(const TileCoordsXY& tile)
    {
        auto id = Zoo::GetZooState(gameState()).enclosures.createForRegion(Zoo::EnclosureMapView{}, tile);
        return id.value_or(Zoo::EnclosureId::GetNull());
    }

    Zoo::Animal* ZooAnimalFixture::spawnAnimal(const TileCoordsXY& tile, Zoo::EnclosureId enclosureId)
    {
        return spawnAnimal(tile, enclosureId, capybara);
    }

    Zoo::Animal* ZooAnimalFixture::spawnAnimal(
        const TileCoordsXY& tile, Zoo::EnclosureId enclosureId, ObjectEntryIndex species)
    {
        return Zoo::Animal::create(gameState(), tileCentre(tile), species, enclosureId);
    }

    const Zoo::Enclosure* ZooAnimalFixture::enclosure(Zoo::EnclosureId id)
    {
        return Zoo::GetZooState(gameState()).enclosures.get(id);
    }
} // namespace OpenRCT2::ZooTest
