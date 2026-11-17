/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M5: every species has a scripted pen built for its habitat (harness/Scenarios.cpp).

#include "ZooTestFixture.h"

#include <openrct2/GameState.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    struct SpeciesCase
    {
        std::string_view scenario;
        std::string_view species;
        size_t animals;
        std::string_view surface;
    };

    constexpr SpeciesCase kSpeciesCases[] = {
        { "m5-capybara", "zoo.animal.capybara", 3, "rct2.terrain_surface.grass" },
        { "m5-flamingo", "zoo.animal.flamingo", 3, "rct2.terrain_surface.sand" },
        { "m5-giant-tortoise", "zoo.animal.giant_tortoise", 2, "rct2.terrain_surface.grass" },
        { "m5-meerkat", "zoo.animal.meerkat", 4, "rct2.terrain_surface.sand" },
        { "m5-zebra", "zoo.animal.zebra", 3, "rct2.terrain_surface.grass" },
    };

    std::string CaseName(const testing::TestParamInfo<SpeciesCase>& info)
    {
        std::string name(info.param.species.substr(info.param.species.rfind('.') + 1));
        return name;
    }
} // namespace

class ZooSpeciesScenario : public ZooTestFixture, public testing::WithParamInterface<SpeciesCase>
{
protected:
    void build()
    {
        const auto* scenario = FindScriptedScenario(GetParam().scenario);
        ASSERT_NE(scenario, nullptr);
        seed();
        const auto built = scenario->build(gameState(), *context, scenario->defaults);
        ASSERT_TRUE(built.success) << built.error;
        tick(1); // the first zoo tick recomputes enclosures and scans habitats
    }

    std::string_view speciesOf(const Animal& animal)
    {
        const auto* object = context->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        return object == nullptr ? std::string_view{} : object->GetIdentifier();
    }
};

TEST_P(ZooSpeciesScenario, BuildsAHousedPenOfTheSpecies)
{
    build();
    size_t count = 0;
    for (const auto* animal : EntityList<Animal>())
    {
        EXPECT_EQ(speciesOf(*animal), GetParam().species);
        EXPECT_TRUE(animal->isHoused());
        count++;
    }
    EXPECT_EQ(count, GetParam().animals);

    const auto& enclosures = GetZooState(gameState()).enclosures.all();
    ASSERT_EQ(enclosures.size(), 1u);
    const auto surfaceIndex = context->GetObjectManager().GetLoadedObjectEntryIndex(GetParam().surface);
    ASSERT_NE(surfaceIndex, kObjectEntryIndexNull);
    for (const auto& tile : enclosures.front().tiles)
        EXPECT_EQ(MapGetSurfaceElementAt(tile)->getSurfaceObjectIndex(), surfaceIndex);
}

// Each scripted pen is built to the species' habitat (foliage, terrain, water), so it scores full marks.
TEST_P(ZooSpeciesScenario, PenMeetsTheSpeciesHabitatInFull)
{
    build();
    const auto& zoo = GetZooState(gameState());
    ASSERT_EQ(zoo.enclosures.all().size(), 1u);
    const auto species = context->GetObjectManager().GetLoadedObjectEntryIndex(GetParam().species);
    const auto* targets = zoo.findWelfareTargets(zoo.enclosures.all().front().id, species);
    ASSERT_NE(targets, nullptr);
    EXPECT_EQ(targets->habitat, (HabitatScore{ 255, 255, 255, 255 }));
    EXPECT_EQ(targets->social, 255);
}

INSTANTIATE_TEST_SUITE_P(EverySpecies, ZooSpeciesScenario, testing::ValuesIn(kSpeciesCases), CaseName);
