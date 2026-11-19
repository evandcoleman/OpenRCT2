/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M21a (D-3111): what guests make of the new exhibits. A view across glass, or from a path inside an aviary, is worth a
// quarter more than a view across a fence; a pen that is only watched through a fence gets no bonus. The guest window
// names the species ("Watching the otters").

#include "ZooExhibitFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/peep/GuestViewing.h>
#include <openrct2/peep/PeepActionFormat.h>
#include <openrct2/sim/Attraction.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/world/Map.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/guest/EnclosureAttractionProvider.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr int32_t kGroundPathZ = 14; // flatLand(14): paths lie on the ground, z in land steps
    constexpr TileCoordsXY kViewTile{ 5, 3 }; // on the path along y = 3, facing the exhibit across its +y edge
    constexpr Direction kTowardExhibit = 1;
    constexpr uint32_t kMaxTicksToStartViewing = 600;

    std::string ActionText(const Guest& guest)
    {
        Formatter ft;
        formatPeepActionTo(guest, ft, false);
        return FormatStringIDLegacy(STR_STRINGID, ft.Data());
    }
} // namespace

class ZooExhibitViewing : public ZooExhibitFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();
    EntityId guestId = EntityId::GetNull();

    void SetUp() override
    {
        ZooExhibitFixture::SetUp();
        context->GetSimModules().attractions().setViewAttemptChance(Sim::AttractionRegistry::kViewAttemptAlways);
    }

    // `count` sated animals of `speciesId` in the exhibit around `inside`.
    void populate(std::string_view speciesId, const TileCoordsXY& inside, int count)
    {
        const auto species = loadSpeciesObject(speciesId);
        ASSERT_NE(species, kObjectEntryIndexNull);
        home = encloseAround(inside);
        ASSERT_FALSE(home.IsNull());
        for (int i = 0; i < count; i++)
        {
            auto* animal = spawnAnimal(inside, home, species);
            ASSERT_NE(animal, nullptr);
            animal->welfare = Animal::kMaxNeed;
        }
        clearDung();
    }

    void placeGuest(const TileCoordsXY& tile)
    {
        const auto location = tileCentre(tile);
        auto* guest = Guest::generate(location);
        ASSERT_NE(guest, nullptr);
        guest->outsideOfPark = false;
        ASSERT_EQ(guest->place(TileCoordsXYZ(location), true).error, GameActions::Status::ok);
        guestId = guest->id;
    }

    Guest& guest()
    {
        return *gameState().entities.getEntity<Guest>(guestId);
    }

    bool tickUntilViewing()
    {
        const auto viewing = [this] {
            return guest().state == PeepState::watching && (guest().currentSeat & kSeatFlagAttraction) != 0;
        };
        for (uint32_t i = 0; i < kMaxTicksToStartViewing && !viewing(); i++)
            tick(1);
        return viewing();
    }

    EnclosureAttractionProvider provider()
    {
        return EnclosureAttractionProvider([this](ObjectEntryIndex index) {
            return context->GetObjectManager().GetLoadedObject<AnimalObject>(index);
        });
    }

    Sim::AttractionRef ref() const
    {
        return { Sim::AttractionKind::enclosure, home.ToUnderlying() };
    }

    int16_t baseSatisfaction()
    {
        return ViewSatisfaction(provider().audienceOf(home));
    }

    // Satisfaction of the guest standing on `pathTile`, looking across `edge`, as GuestFinishViewing asks for it.
    int16_t satisfactionFrom(const TileCoordsXY& pathTile, Direction edge)
    {
        guest().nextLoc = TileCoordsXYZ{ pathTile.x, pathTile.y, kGroundPathZ }.toCoordsXYZ();
        guest().var37 = edge;
        return provider().viewSatisfaction(gameState(), ref(), guest());
    }
};

TEST_F(ZooExhibitViewing, AViewAcrossGlassIsWorthAQuarterMoreThanAFence)
{
    buildWaterExhibit(2);
    populate(kOtterId, { 6, 6 }, 3);
    placeGuest(kViewTile);
    const auto base = baseSatisfaction();
    ASSERT_GT(base, 0);
    EXPECT_EQ(satisfactionFrom(kViewTile, kTowardExhibit), base * kShowcaseViewPercent / 100) << "across the glass pane";
    // Round the back, a fence stands between the path and the otters: the plain view.
    const TileCoordsXY backPath{ 6, 9 };
    EXPECT_EQ(satisfactionFrom(backPath, 3), base) << "across a fence";
}

TEST_F(ZooExhibitViewing, APenWatchedThroughAFenceGetsNoBonus)
{
    buildPen();
    populate("zoo.animal.capybara", { 6, 6 }, 1);
    placeGuest(kViewTile);
    const auto base = baseSatisfaction();
    ASSERT_GT(base, 0);
    EXPECT_EQ(satisfactionFrom(kViewTile, kTowardExhibit), base);
}

TEST_F(ZooExhibitViewing, AGuestOnAPathInsideTheAviaryIsAViewerAtAQuarterMore)
{
    buildAviary(true);
    populate(kMacawId, { 4, 5 }, 2);
    placeGuest({ 6, 5 });
    auto viewing = provider();
    const TileCoordsXYZ onPath{ 6, 5, kGroundPathZ };
    EXPECT_TRUE(viewing.findViewable(gameState(), onPath, 0).has_value()) << "west, onto open aviary floor";
    EXPECT_TRUE(viewing.findViewable(gameState(), onPath, 2).has_value()) << "east";
    const auto base = baseSatisfaction();
    ASSERT_GT(base, 0);
    EXPECT_EQ(satisfactionFrom({ 6, 5 }, 0), base * kShowcaseViewPercent / 100);
}

TEST_F(ZooExhibitViewing, ThePathBesideAPenIsNotAnInteriorView)
{
    buildPen();
    populate("zoo.animal.capybara", { 6, 6 }, 1);
    // No path inside a pen, so nothing is viewable from where a path would stand inside it.
    EXPECT_FALSE(provider().findViewable(gameState(), TileCoordsXYZ{ 6, 5, kGroundPathZ }, 0).has_value());
}

TEST_F(ZooExhibitViewing, GuestsWatchingOttersThroughTheGlassSayWatchingTheOtters)
{
    buildWaterExhibit(2);
    populate(kOtterId, { 6, 6 }, 3);
    placeGuest(kViewTile);
    ASSERT_TRUE(tickUntilViewing());
    EXPECT_EQ(ActionText(guest()), "Watching the otters");
}
