/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Habitat info (D-3490): the rows the pen window's Habitat tab and the species card show, from the same functions the
// welfare scoring uses (zoo/presentation/HabitatNeeds.h).

#include "ZooAnimalFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/harness/Scenarios.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <openrct2/zoo/presentation/HabitatNeeds.h>
#include <openrct2/zoo/welfare/Habitat.h>
#include <openrct2/zoo/welfare/HabitatScore.h>

#include <algorithm>
#include <optional>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

namespace
{
    constexpr ObjectEntryIndex kGrass = 0;
    constexpr ObjectEntryIndex kSand = 3;
    constexpr ObjectEntryIndex kSelf = 5;
    constexpr ObjectEntryIndex kOther = 6;
    const std::string kGrassId = "rct2.terrain_surface.grass";

    // A 25-tile pen: `grassTiles` grass and the rest sand.
    EnclosureHabitat Pen(
        uint16_t grassTiles, uint16_t foliageTiles = 0, uint16_t waterTiles = 0, uint16_t troughs = 0,
        ExhibitKind kind = ExhibitKind::pen)
    {
        EnclosureHabitat habitat;
        habitat.tiles = 25;
        habitat.foliageTiles = foliageTiles;
        habitat.shadeTiles = foliageTiles;
        habitat.waterTiles = waterTiles;
        habitat.troughs = troughs;
        habitat.kind = kind;
        if (grassTiles > 0)
            habitat.surfaces.push_back({ kGrass, grassTiles });
        if (grassTiles < 25)
            habitat.surfaces.push_back({ kSand, static_cast<uint16_t>(25 - grassTiles) });
        return habitat;
    }

    HabitatPreferences Grassland(uint8_t foliagePercent = 0)
    {
        HabitatPreferences prefs;
        prefs.preferredSurface = kGrassId;
        prefs.foliagePercent = foliagePercent;
        prefs.needsWater = false;
        return prefs;
    }

    bool AlwaysCompatible(ObjectEntryIndex, ObjectEntryIndex)
    {
        return true;
    }

    std::vector<HabitatNeedRow> Rows(
        const EnclosureHabitat& habitat, const HabitatPreferences& prefs, uint16_t animals = 1,
        std::vector<SpeciesHeadcount> others = {}, const CompatibilityLookup& compatible = AlwaysCompatible)
    {
        std::vector<SpeciesHeadcount> residents{ { EnclosureId::FromUnderlying(1), kSelf, animals } };
        residents.insert(residents.end(), others.begin(), others.end());
        return DescribePenNeeds(habitat, kSelf, prefs, kGrass, residents, compatible);
    }

    // A copy: the callers often pass a temporary vector.
    std::optional<HabitatNeedRow> Find(const std::vector<HabitatNeedRow>& rows, HabitatNeed need)
    {
        const auto it = std::find_if(rows.begin(), rows.end(), [need](const HabitatNeedRow& r) { return r.need == need; });
        return it == rows.end() ? std::nullopt : std::optional(*it);
    }
} // namespace

TEST(ZooHabitatNeeds, TerrainRowNamesTheSurfaceAndTheShareOfTilesThatHaveIt)
{
    const auto partial = Rows(Pen(10), Grassland());
    const auto row = Find(partial, HabitatNeed::terrain);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->surface, kGrassId);
    EXPECT_EQ(row->have, 40); // 10 of 25 tiles
    EXPECT_EQ(row->mark, NeedMark::unmet);

    const auto full = Rows(Pen(25), Grassland());
    EXPECT_EQ(Find(full, HabitatNeed::terrain)->have, 100);
    EXPECT_EQ(Find(full, HabitatNeed::terrain)->mark, NeedMark::met);
}

TEST(ZooHabitatNeeds, ASpeciesWithNoPreferredSurfaceHasNoTerrainRow)
{
    HabitatPreferences prefs;
    prefs.needsWater = false;
    EXPECT_FALSE(Find(Rows(Pen(0), prefs), HabitatNeed::terrain).has_value());
}

TEST(ZooHabitatNeeds, FoliageRowComparesTheShareOfTilesWithWhatTheSpeciesWants)
{
    const auto enough = Rows(Pen(25, 10), Grassland(40)); // 10 of 25 tiles = 40 %
    const auto row = Find(enough, HabitatNeed::foliage);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->wanted, 40);
    EXPECT_EQ(row->have, 40);
    EXPECT_EQ(row->mark, NeedMark::met);

    const auto short_ = Rows(Pen(25, 5), Grassland(40));
    EXPECT_EQ(Find(short_, HabitatNeed::foliage)->have, 20);
    EXPECT_EQ(Find(short_, HabitatNeed::foliage)->mark, NeedMark::unmet);

    EXPECT_FALSE(Find(Rows(Pen(25, 5), Grassland(0)), HabitatNeed::foliage).has_value());
}

TEST(ZooHabitatNeeds, AShadeSpeciesGetsOneShadeRowAgainstTheLargerOfItsWants)
{
    auto prefs = Grassland(10);
    prefs.shadeShare = 40;
    auto pen = Pen(25, 0);
    pen.shadeTiles = 5; // a shade rock gives shade without foliage
    const auto rows = Rows(pen, prefs);
    EXPECT_FALSE(Find(rows, HabitatNeed::foliage).has_value());
    const auto shade = Find(rows, HabitatNeed::shade);
    ASSERT_TRUE(shade.has_value());
    EXPECT_EQ(shade->wanted, 40);
    EXPECT_EQ(shade->have, 20);
    EXPECT_EQ(shade->mark, NeedMark::unmet);

    pen.shadeTiles = 10;
    EXPECT_EQ(Find(Rows(pen, prefs), HabitatNeed::shade)->mark, NeedMark::met);
}

TEST(ZooHabitatNeeds, WaterRowSaysWhatIsWantedAndWhatThePenHas)
{
    auto prefs = Grassland();
    prefs.needsWater = true;

    const auto dry = Find(Rows(Pen(25), prefs), HabitatNeed::water);
    ASSERT_TRUE(dry.has_value());
    EXPECT_EQ(dry->wanted, static_cast<uint16_t>(WaterWanted::anySource));
    EXPECT_EQ(dry->have, static_cast<uint16_t>(WaterHave::none));
    EXPECT_EQ(dry->mark, NeedMark::unmet);

    EXPECT_EQ(Find(Rows(Pen(25, 0, 0, 1), prefs), HabitatNeed::water)->mark, NeedMark::met);
    EXPECT_EQ(Find(Rows(Pen(25, 0, 2, 0), prefs), HabitatNeed::water)->mark, NeedMark::met);

    prefs.needsFloodedWater = true;
    const auto trough = Find(Rows(Pen(25, 0, 0, 1), prefs), HabitatNeed::water);
    EXPECT_EQ(trough->wanted, static_cast<uint16_t>(WaterWanted::flooded));
    EXPECT_EQ(trough->have, static_cast<uint16_t>(WaterHave::trough));
    EXPECT_EQ(trough->mark, NeedMark::unmet); // a trough only half satisfies it
    const auto flooded = Find(Rows(Pen(25, 0, 3, 1), prefs), HabitatNeed::water);
    EXPECT_EQ(flooded->have, static_cast<uint16_t>(WaterHave::flooded));
    EXPECT_EQ(flooded->mark, NeedMark::met);
}

TEST(ZooHabitatNeeds, ASpeciesThatNeedsNoWaterSaysSoAndIsMet)
{
    const auto row = Find(Rows(Pen(25), Grassland()), HabitatNeed::water);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->wanted, static_cast<uint16_t>(WaterWanted::none));
    EXPECT_EQ(row->mark, NeedMark::met);
}

TEST(ZooHabitatNeeds, APoolSpeciesWantsDeepWaterAndDryLandInItsBand)
{
    auto prefs = Grassland();
    prefs.water = WaterNeeds{ 4, 30, 60 };
    auto pen = Pen(25, 0, 10, 0); // 10 of 25 tiles flooded: 60 % dry
    pen.deepWaterTiles = 3;
    auto rows = Rows(pen, prefs);
    EXPECT_FALSE(Find(rows, HabitatNeed::water).has_value());
    const auto deep = Find(rows, HabitatNeed::deepWater);
    ASSERT_TRUE(deep.has_value());
    EXPECT_EQ(deep->wanted, 4);
    EXPECT_EQ(deep->have, 3);
    EXPECT_EQ(deep->mark, NeedMark::unmet);
    const auto dry = Find(rows, HabitatNeed::dryLand);
    ASSERT_TRUE(dry.has_value());
    EXPECT_EQ(dry->wanted, 30);
    EXPECT_EQ(dry->wantedMax, 60);
    EXPECT_EQ(dry->have, 60);
    EXPECT_EQ(dry->mark, NeedMark::met);

    pen.deepWaterTiles = 4;
    pen.waterTiles = 4; // 84 % dry: past the band
    rows = Rows(pen, prefs);
    EXPECT_EQ(Find(rows, HabitatNeed::deepWater)->mark, NeedMark::met);
    EXPECT_EQ(Find(rows, HabitatNeed::dryLand)->have, 84);
    EXPECT_EQ(Find(rows, HabitatNeed::dryLand)->mark, NeedMark::unmet);
}

TEST(ZooHabitatNeeds, GroupRowCountsItsOwnKindAgainstTheGroupBand)
{
    auto prefs = Grassland();
    prefs.groupMin = 3;
    prefs.groupMax = 8;
    const auto count = [&](uint16_t animals) { return *Find(Rows(Pen(25), prefs, animals), HabitatNeed::group); };
    EXPECT_EQ(count(2).mark, NeedMark::unmet);
    EXPECT_EQ(count(2).have, 2);
    EXPECT_EQ(count(2).wanted, 3);
    EXPECT_EQ(count(2).wantedMax, 8);
    EXPECT_EQ(count(5).mark, NeedMark::met);
    EXPECT_EQ(count(9).mark, NeedMark::unmet); // crowded past the maximum
    EXPECT_FALSE(Find(Rows(Pen(25), Grassland(), 2), HabitatNeed::group).has_value());
}

TEST(ZooHabitatNeeds, AnIncompatiblePenMateIsNamed)
{
    const auto picky = [](ObjectEntryIndex, ObjectEntryIndex) { return false; };
    const auto rows = Rows(Pen(25), Grassland(), 1, { { EnclosureId::FromUnderlying(1), kOther, 2 } }, picky);
    const auto mates = Find(rows, HabitatNeed::penMates);
    ASSERT_TRUE(mates.has_value());
    EXPECT_EQ(mates->species, (std::vector<ObjectEntryIndex>{ kOther }));
    EXPECT_EQ(mates->mark, NeedMark::unmet);
}

TEST(ZooHabitatNeeds, PenMatesAreMetWhenEveryoneGetsOn)
{
    const auto rows = Rows(Pen(25), Grassland(), 1, { { EnclosureId::FromUnderlying(1), kOther, 2 } });
    const auto mates = Find(rows, HabitatNeed::penMates);
    ASSERT_TRUE(mates.has_value());
    EXPECT_TRUE(mates->species.empty());
    EXPECT_EQ(mates->mark, NeedMark::met);
}

TEST(ZooHabitatNeeds, ExhibitKindRowIsUnmetInTheWrongKindOfExhibit)
{
    auto prefs = Grassland();
    prefs.exhibitKinds = { ExhibitKind::aviary };
    const auto wrong = Find(Rows(Pen(25), prefs), HabitatNeed::exhibitKind);
    ASSERT_TRUE(wrong.has_value());
    EXPECT_EQ(wrong->kinds, (std::vector<ExhibitKind>{ ExhibitKind::aviary }));
    EXPECT_EQ(wrong->haveKind, ExhibitKind::pen);
    EXPECT_EQ(wrong->mark, NeedMark::unmet);
    EXPECT_EQ(Find(Rows(Pen(25, 0, 0, 0, ExhibitKind::aviary), prefs), HabitatNeed::exhibitKind)->mark, NeedMark::met);
}

// The rows are the scoring's own verdicts: a row is met exactly when its part of the score is full.
TEST(ZooHabitatNeeds, RowsAgreeWithTheScoringInputs)
{
    auto prefs = Grassland(40);
    prefs.needsWater = true;
    prefs.needsFloodedWater = true;
    for (uint16_t grass = 0; grass <= 25; grass += 5)
        for (uint16_t foliage = 0; foliage <= 25; foliage += 5)
            for (uint16_t water = 0; water <= 2; water++)
                for (uint16_t troughs = 0; troughs <= 1; troughs++)
                {
                    const auto pen = Pen(grass, foliage, water, troughs);
                    const auto rows = Rows(pen, prefs);
                    const auto score = ScoreHabitat(pen, prefs, kGrass);
                    EXPECT_EQ(Find(rows, HabitatNeed::foliage)->mark == NeedMark::met, score.foliage == 255);
                    EXPECT_EQ(Find(rows, HabitatNeed::water)->mark == NeedMark::met, score.water == 255);
                    EXPECT_EQ(Find(rows, HabitatNeed::terrain)->mark == NeedMark::met, score.surface >= kSurfaceMetScore);
                }
}

TEST(ZooHabitatNeeds, SpeciesCardListsTheTargetsAndNoVerdicts)
{
    HabitatPreferences prefs = Grassland(40);
    prefs.needsWater = true;
    prefs.needsFloodedWater = true;
    prefs.groupMin = 3;
    prefs.groupMax = 8;
    prefs.compatibilityGroups = { "bird" };
    const auto rows = DescribeSpeciesTargets(prefs, kSelf, {}, {});
    for (const auto& row : rows)
        EXPECT_EQ(row.mark, NeedMark::target);
    EXPECT_EQ(Find(rows, HabitatNeed::terrain)->surface, kGrassId);
    EXPECT_EQ(Find(rows, HabitatNeed::foliage)->wanted, 40);
    EXPECT_EQ(Find(rows, HabitatNeed::water)->wanted, static_cast<uint16_t>(WaterWanted::flooded));
    EXPECT_EQ(Find(rows, HabitatNeed::group)->wantedMax, 8);
    EXPECT_EQ(Find(rows, HabitatNeed::exhibitKind)->kinds, (std::vector<ExhibitKind>{ ExhibitKind::pen }));
    EXPECT_TRUE(Find(rows, HabitatNeed::penMates).has_value());
}

// D-3622: an exclusive species with no groups does not mix with anyone, so its card must not say it does.
TEST(ZooHabitatNeeds, AnExclusiveSpeciesWithNoGroupsDoesNotMixWithAnyone)
{
    HabitatPreferences prefs = Grassland(40);
    prefs.compatibilityGroups = {};
    EXPECT_TRUE(Find(DescribeSpeciesTargets(prefs, kSelf, {}, {}), HabitatNeed::penMates)->anyone);
    prefs.exclusive = true;
    EXPECT_FALSE(Find(DescribeSpeciesTargets(prefs, kSelf, {}, {}), HabitatNeed::penMates)->anyone);
}

// The window's data, from a real pen.
class ZooEnclosureNeeds : public ZooAnimalFixture
{
protected:
    EnclosureId home = EnclosureId::GetNull();

    void buildPen()
    {
        buildPark();
        home = encloseAround({ 5, 5 });
        ASSERT_FALSE(home.IsNull());
    }

    void place(const TileCoordsXY& tile, std::string_view object)
    {
        auto result = ScriptedParkBuilder(gameState(), *context).scenery(tile, object).finish();
        ASSERT_TRUE(result.success) << result.error;
    }

    const EnclosureHabitat* habitat()
    {
        return GetZooState(gameState()).findHabitat(home);
    }
};

TEST_F(ZooEnclosureNeeds, AnEmptyPenHasNoRows)
{
    buildPen();
    tick(1);
    EXPECT_TRUE(DescribeEnclosureNeeds(gameState(), home).empty());
    EXPECT_TRUE(DescribeEnclosureNeeds(gameState(), EnclosureId::FromUnderlying(99)).empty());
}

TEST_F(ZooEnclosureNeeds, ListsEachSpeciesWithItsHeadcountAndRows)
{
    buildPen();
    spawnAnimal({ 4, 4 }, home);
    spawnAnimal({ 5, 4 }, home);
    place({ 7, 7 }, kTroughObject);
    tick(1);

    const auto needs = DescribeEnclosureNeeds(gameState(), home);
    ASSERT_EQ(needs.size(), 1u);
    EXPECT_EQ(needs[0].species, capybara);
    EXPECT_EQ(needs[0].animals, 2);
    // The capybara: grass underfoot (all 16 tiles), 40 % foliage (none), a flooded tile (only a trough).
    const auto terrain = Find(needs[0].rows, HabitatNeed::terrain);
    ASSERT_TRUE(terrain.has_value());
    EXPECT_EQ(terrain->have, 100);
    EXPECT_EQ(terrain->mark, NeedMark::met);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::foliage)->mark, NeedMark::unmet);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::water)->have, static_cast<uint16_t>(WaterHave::trough));
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::water)->mark, NeedMark::unmet);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::penMates)->mark, NeedMark::met);
}

TEST_F(ZooEnclosureNeeds, RowsAgreeWithTheWelfareTargetsOfARealPen)
{
    buildPen();
    spawnAnimal({ 4, 4 }, home);
    place({ 7, 7 }, kTroughObject);
    place({ 5, 5 }, kFoliageObjects[0]);
    tick(1);

    const auto* targets = GetZooState(gameState()).findWelfareTargets(home, capybara);
    ASSERT_NE(targets, nullptr);
    const auto needs = DescribeEnclosureNeeds(gameState(), home);
    ASSERT_EQ(needs.size(), 1u);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::foliage)->mark == NeedMark::met, targets->habitat.foliage == 255);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::water)->mark == NeedMark::met, targets->habitat.water == 255);
    EXPECT_EQ(Find(needs[0].rows, HabitatNeed::terrain)->mark == NeedMark::met, targets->habitat.surface >= kSurfaceMetScore);
}

TEST_F(ZooEnclosureNeeds, AnIncompatibleSpeciesInThePenIsFlaggedForBoth)
{
    buildPen();
    const auto meerkat = loadSpeciesObject("zoo.animal.meerkat");
    ASSERT_NE(meerkat, kObjectEntryIndexNull);
    spawnAnimal({ 4, 4 }, home);
    spawnAnimal({ 5, 4 }, home, meerkat);
    tick(1);

    const auto needs = DescribeEnclosureNeeds(gameState(), home);
    ASSERT_EQ(needs.size(), 2u);
    for (const auto& species : needs)
    {
        const auto mates = Find(species.rows, HabitatNeed::penMates);
        ASSERT_TRUE(mates.has_value());
        EXPECT_EQ(mates->mark, NeedMark::unmet);
        ASSERT_EQ(mates->species.size(), 1u);
        EXPECT_EQ(mates->species[0], species.species == capybara ? meerkat : capybara);
    }
}

TEST_F(ZooEnclosureNeeds, TheCardNamesTheSpeciesAnAnimalCanLiveWith)
{
    buildPen();
    const auto zebra = loadSpeciesObject("zoo.animal.zebra");
    const auto meerkat = loadSpeciesObject("zoo.animal.meerkat");
    ASSERT_NE(zebra, kObjectEntryIndexNull);
    ASSERT_NE(meerkat, kObjectEntryIndexNull);
    const auto lookup = [](ObjectEntryIndex index) {
        return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(index);
    };
    const std::vector<ObjectEntryIndex> all{ capybara, zebra, meerkat };
    const auto rows = DescribeSpeciesTargets(lookup(capybara)->getSpecies().habitat, capybara, all, lookup);
    const auto mates = Find(rows, HabitatNeed::penMates);
    ASSERT_TRUE(mates.has_value());
    // The capybara shares "herbivore" with the zebra and nothing with the meerkat.
    EXPECT_EQ(mates->species, (std::vector<ObjectEntryIndex>{ zebra }));
    EXPECT_FALSE(mates->anyone);
}
