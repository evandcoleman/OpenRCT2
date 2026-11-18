/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M13 step 3 (D-2125, D-2306): the animal window's home and thought rows for an escapee that is being taken back.
// The window formats what these functions decide, so the decision is tested without a UI.

#include "ZooAnimalFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/presentation/AnimalLifeSummary.h>
#include <openrct2/zoo/presentation/AnimalWindowLines.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooAnimalWindowLines : public ZooAnimalFixture
{
protected:
    static constexpr TileCoordsXY kHomeTile{ 5, 5 };

    const AnimalObject* species()
    {
        return context->GetObjectManager().GetLoadedObject<AnimalObject>(capybara);
    }

    const EnclosureRegistry& enclosures()
    {
        return GetZooState(gameState()).enclosures;
    }

    // An animal housed in a pen at kHomeTile, then let out the way an escape leaves it: no enclosure, home tile kept.
    Animal* escapee(AnimalState state)
    {
        const auto pen = encloseAround(kHomeTile);
        auto* animal = spawnAnimal(kHomeTile, pen);
        if (animal == nullptr)
            return nullptr;
        pen_ = pen;
        animal->homeTile = kHomeTile;
        animal->enclosure = EnclosureId::GetNull();
        animal->state = state;
        return animal;
    }

    EscapeStatus escapeOf(const Animal& animal)
    {
        return SummariseAnimalLife(animal, species(), true).escape;
    }

    EnclosureId pen_{ EnclosureId::GetNull() };
};

TEST_F(ZooAnimalWindowLines, LedEscapeeShowsHomeAndGoingHome)
{
    buildPark();
    auto* animal = escapee(AnimalState::led);
    ASSERT_NE(animal, nullptr);
    const auto escape = escapeOf(*animal);
    ASSERT_EQ(escape, EscapeStatus::ledHome);

    const auto home = HomeLineOf(*animal, escape, enclosures());
    EXPECT_EQ(home.kind, HomeLineKind::takenBackToPen);
    EXPECT_EQ(home.pen, pen_);
    const auto thoughts = WindowThoughtsOf(*animal, species(), escape);
    ASSERT_EQ(thoughts.size(), 1u);
    EXPECT_EQ(thoughts[0].kind, WindowThoughtKind::ledHome);
}

TEST_F(ZooAnimalWindowLines, SedatedEscapeeShowsTakenBack)
{
    buildPark();
    auto* animal = escapee(AnimalState::sedated);
    ASSERT_NE(animal, nullptr);
    const auto escape = escapeOf(*animal);
    ASSERT_EQ(escape, EscapeStatus::sedated);

    EXPECT_EQ(HomeLineOf(*animal, escape, enclosures()).kind, HomeLineKind::takenBackToPen);
    const auto thoughts = WindowThoughtsOf(*animal, species(), escape);
    ASSERT_EQ(thoughts.size(), 1u);
    EXPECT_EQ(thoughts[0].kind, WindowThoughtKind::sedated);

    // A park saved while it was loose has no home tile: still taken back, just not to a named pen.
    animal->homeTile = kUnknownHomeTile;
    EXPECT_EQ(HomeLineOf(*animal, escape, enclosures()).kind, HomeLineKind::takenBack);
}

TEST_F(ZooAnimalWindowLines, LooseEscapeeStillFree)
{
    buildPark();
    auto* animal = escapee(AnimalState::unhoused);
    ASSERT_NE(animal, nullptr);
    const auto escape = escapeOf(*animal);
    ASSERT_EQ(escape, EscapeStatus::escaped);

    EXPECT_EQ(HomeLineOf(*animal, escape, enclosures()).kind, HomeLineKind::none);
    const auto thoughts = WindowThoughtsOf(*animal, species(), escape);
    ASSERT_FALSE(thoughts.empty());
    EXPECT_EQ(thoughts[0].kind, WindowThoughtKind::need);
    EXPECT_EQ(thoughts[0].thought, AnimalThought::escaped);
}

TEST_F(ZooAnimalWindowLines, HousedAnimalShowsItsPen)
{
    buildPark();
    const auto pen = encloseAround(kHomeTile);
    auto* animal = spawnAnimal(kHomeTile, pen);
    ASSERT_NE(animal, nullptr);

    const auto home = HomeLineOf(*animal, escapeOf(*animal), enclosures());
    EXPECT_EQ(home.kind, HomeLineKind::pen);
    EXPECT_EQ(home.pen, pen);
}
