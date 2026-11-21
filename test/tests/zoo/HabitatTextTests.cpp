/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Which string and arguments each habitat row becomes (zoo/presentation/HabitatText.h).

#include <fstream>
#include <gtest/gtest.h>
#include <openrct2/zoo/presentation/HabitatStringIds.h>
#include <openrct2/zoo/presentation/HabitatText.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    const HabitatTextNames kNames{
        [](ObjectEntryIndex index) { return "species" + std::to_string(index); },
        [](const std::string& id) { return "surface:" + id; },
        [](StringId id) { return "text" + std::to_string(id); },
    };

    HabitatNeedRow Row(HabitatNeed need, NeedMark mark, uint16_t wanted = 0, uint16_t have = 0, uint16_t wantedMax = 0)
    {
        HabitatNeedRow row;
        row.need = need;
        row.mark = mark;
        row.wanted = wanted;
        row.have = have;
        row.wantedMax = wantedMax;
        return row;
    }
} // namespace

TEST(ZooHabitatText, AFoliageRowShowsWhatIsWantedThenWhatThePenHas)
{
    const auto line = DescribeLine(Row(HabitatNeed::foliage, NeedMark::unmet, 40, 20), kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_FOLIAGE);
    EXPECT_EQ(line.numbers, (std::vector<uint16_t>{ 40, 20 }));
    EXPECT_EQ(line.mark, NeedMark::unmet);
}

TEST(ZooHabitatText, ATerrainRowNamesTheSurface)
{
    auto row = Row(HabitatNeed::terrain, NeedMark::met, 0, 100);
    row.surface = "rct2.terrain_surface.grass";
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_GROUND);
    EXPECT_EQ(line.strings, (std::vector<std::string>{ "surface:rct2.terrain_surface.grass" }));
    EXPECT_EQ(line.numbers, (std::vector<uint16_t>{ 100 }));
}

TEST(ZooHabitatText, AWaterRowNamesWhatThePenHas)
{
    const auto line = DescribeLine(
        Row(HabitatNeed::water, NeedMark::unmet, static_cast<uint16_t>(WaterWanted::flooded),
            static_cast<uint16_t>(WaterHave::trough)),
        kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_WATER_FLOODED);
    EXPECT_EQ(line.strings, (std::vector<std::string>{ "text" + std::to_string(STR_ZOO_HABITAT_HAVE_TROUGH) }));
}

TEST(ZooHabitatText, PenMatesNameTheSpeciesItClashesWith)
{
    auto row = Row(HabitatNeed::penMates, NeedMark::unmet);
    row.species = { 4, 7 };
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_MATES_CLASH);
    EXPECT_EQ(line.strings, (std::vector<std::string>{ "species4, species7" }));
    EXPECT_EQ(DescribeLine(Row(HabitatNeed::penMates, NeedMark::met), kNames).format, STR_ZOO_HABITAT_MATES_OK);
}

TEST(ZooHabitatText, ALongListOfSpeciesNamesTheFirstFewAndCountsTheRest)
{
    auto row = Row(HabitatNeed::penMates, NeedMark::target);
    row.species = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_CARD_MATES_MORE);
    EXPECT_EQ(line.strings, (std::vector<std::string>{ "species1, species2, species3" }));
    EXPECT_EQ(line.numbers, (std::vector<uint16_t>{ 5 }));
}

TEST(ZooHabitatText, AListAtTheCapIsNotTrimmed)
{
    auto row = Row(HabitatNeed::penMates, NeedMark::target);
    row.species = { 1, 2, 3 };
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_CARD_MATES);
    EXPECT_TRUE(line.numbers.empty());
}

TEST(ZooHabitatText, APenClashListIsTrimmedToo)
{
    auto row = Row(HabitatNeed::penMates, NeedMark::unmet);
    row.species = { 1, 2, 3, 4 };
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_MATES_CLASH_MORE);
    EXPECT_EQ(line.numbers, (std::vector<uint16_t>{ 1 }));
}

TEST(ZooHabitatText, ExhibitKindsAreJoinedWithOr)
{
    auto row = Row(HabitatNeed::exhibitKind, NeedMark::unmet);
    row.kinds = { ExhibitKind::pen, ExhibitKind::aviary };
    row.haveKind = ExhibitKind::water;
    const auto line = DescribeLine(row, kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_EXHIBIT);
    ASSERT_EQ(line.strings.size(), 2u);
    EXPECT_EQ(
        line.strings[0],
        "text" + std::to_string(STR_ZOO_HABITAT_KIND_PEN) + " text" + std::to_string(STR_ZOO_HABITAT_OR) + " text"
            + std::to_string(STR_ZOO_HABITAT_KIND_AVIARY));
    EXPECT_EQ(line.strings[1], "text" + std::to_string(STR_ZOO_HABITAT_KIND_WATER));
}

TEST(ZooHabitatText, ACardRowIsATargetWithNoHaveValue)
{
    const auto line = DescribeLine(Row(HabitatNeed::group, NeedMark::target, 3, 0, 8), kNames);
    EXPECT_EQ(line.format, STR_ZOO_HABITAT_CARD_GROUP);
    EXPECT_EQ(line.numbers, (std::vector<uint16_t>{ 3, 8 }));
}

TEST(ZooHabitatText, ACardSaysAnyoneWhenTheSpeciesMixesWithEveryone)
{
    auto row = Row(HabitatNeed::penMates, NeedMark::target);
    row.anyone = true;
    EXPECT_EQ(DescribeLine(row, kNames).format, STR_ZOO_HABITAT_CARD_MATES_ANY);
}

TEST(ZooHabitatText, EveryHabitatStringHasAnEnglishEntry)
{
    // A source scan: each id the header declares is a line of en-GB.txt, so the tab never shows "(undefined string)".
    std::ifstream file(std::string(ZOO_SOURCE_DATA_DIR) + "/../language/en-GB.txt");
    ASSERT_TRUE(file.is_open());
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    for (const StringId id : { STR_ZOO_HABITAT_TAB_OVERVIEW, STR_ZOO_HABITAT_TAB_HABITAT, STR_ZOO_HABITAT_NO_ANIMALS,
                               STR_ZOO_HABITAT_SPECIES_HEADER, STR_ZOO_HABITAT_GROUND, STR_ZOO_HABITAT_OR,
                               STR_ZOO_HABITAT_CARD_MATES_NONE, STR_ZOO_HABITAT_CARD_MATES_MORE,
                               STR_ZOO_HABITAT_MATES_CLASH_MORE })
        EXPECT_NE(text.find("STR_" + std::to_string(id) + "    :"), std::string::npos) << id;
}
