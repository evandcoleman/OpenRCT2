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
#include "ZooTestData.h"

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

    // M26: a steel pen (tiles 4..9 x 4+shift..8+shift) with no fence on its south side. A moat `width` tiles wide (a pool
    // or a dry trench two land steps deep) runs north from the pen's edge, and a footpath lies along the far bank.
    static constexpr int32_t kFarBankRow(int32_t width, int32_t shift = 0)
    {
        return 3 + shift - width;
    }

    void buildMoatPen(bool isWater, int32_t width, int32_t shift = 0)
    {
        const TileCoordsXY penMin{ kExhibitMin.x, kExhibitMin.y + shift };
        const TileCoordsXY penMax{ kExhibitMax.x, kExhibitMax.y + shift };
        Zoo::ScriptedParkBuilder builder(gameState(), *context);
        builder.map(16, 16).flatLand(14).ownAll();
        for (int32_t row = 0; row < width; row++)
            for (int32_t x = penMin.x; x <= penMax.x; x++)
            {
                if (isWater)
                    builder.pool({ x, penMin.y - 1 - row }, 2);
                else
                    builder.trench({ x, penMin.y - 1 - row }, 2);
            }
        builder.pathLine({ 3, kFarBankRow(width, shift) }, { 10, kFarBankRow(width, shift) });
        builder.fenceRect(penMin, penMax, kSteelFenceId);
        for (int32_t x = penMin.x; x <= penMax.x; x++)
            builder.removeFence({ x, penMin.y }, kPathSide);
        auto result = builder.finish();
        ASSERT_TRUE(result.success) << result.error;
        loadSpecies();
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

// M26 B5 (D-3740): a view across a moat is worth the same quarter as a view across glass.
TEST_F(ZooExhibitViewing, AViewAcrossADryMoatIsAShowcase)
{
    buildMoatPen(false, 1);
    populate(kCapybaraObjectId, { 6, 6 }, 3);
    placeGuest({ 5, kFarBankRow(1) });
    const auto base = baseSatisfaction();
    ASSERT_GT(base, 0);

    EXPECT_EQ(provider().findViewable(gameState(), { 5, kFarBankRow(1), kGroundPathZ }, kTowardExhibit), ref());
    EXPECT_EQ(satisfactionFrom({ 5, kFarBankRow(1) }, kTowardExhibit), base * kShowcaseViewPercent / 100);
}

TEST_F(ZooExhibitViewing, AViewAcrossAWaterMoatIsAShowcase)
{
    buildMoatPen(true, 2);
    populate(kCapybaraObjectId, { 6, 6 }, 3);
    placeGuest({ 5, kFarBankRow(2) });
    const auto base = baseSatisfaction();
    ASSERT_GT(base, 0);

    EXPECT_EQ(provider().findViewable(gameState(), { 5, kFarBankRow(2), kGroundPathZ }, kTowardExhibit), ref());
    EXPECT_EQ(satisfactionFrom({ 5, kFarBankRow(2) }, kTowardExhibit), base * kShowcaseViewPercent / 100);
}

TEST_F(ZooExhibitViewing, AMoatWiderThanTheReachHasNoView)
{
    buildMoatPen(false, 3, 2);
    populate(kCapybaraObjectId, { 6, 8 }, 3);

    EXPECT_FALSE(provider().findViewable(gameState(), { 5, kFarBankRow(3, 2), kGroundPathZ }, kTowardExhibit).has_value());
    EXPECT_TRUE(enclosure(home)->viewEdges.empty());
}

TEST_F(ZooExhibitViewing, AMoatViewIsNeverAGate)
{
    buildMoatPen(false, 1);
    populate(kCapybaraObjectId, { 6, 6 }, 3);

    const auto* pen = enclosure(home);
    ASSERT_NE(pen, nullptr);
    EXPECT_FALSE(pen->viewEdges.empty());
    EXPECT_TRUE(pen->gates.empty());
}

TEST_F(ZooExhibitViewing, AMoatPenIsFedFromAPathBesideItNotAcrossTheMoat)
{
    buildMoatPen(false, 1);
    populate(kCapybaraObjectId, { 6, 6 }, 3);

    const auto* pen = enclosure(home);
    ASSERT_NE(pen, nullptr);
    EXPECT_FALSE(pen->feedPoint.has_value()) << "the only path is across the moat: no keeper feeds from there";
}
