/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// The aquarium's Tanks page (M24b, D-3418): what each row says, how full its bars are and which buttons work, built
// from the record with no game context.

#include <array>
#include <gtest/gtest.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/zoo/aquarium/AquariumCare.h>
#include <openrct2/zoo/aquarium/AquariumView.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    constexpr ObjectEntryIndex kClownfish = 10;
    constexpr ObjectEntryIndex kJelly = 11;
    constexpr ObjectEntryIndex kOctopus = 12;
    constexpr ObjectEntryIndex kShark = 13;
    constexpr ObjectEntryIndex kMacaw = 14;

    // D-3405's four species, all researched.
    std::vector<TankSpeciesEntry> Species()
    {
        return {
            { kClownfish,
              { .kinds = DisplayKindBit(DisplayKind::reef),
                .size = 2,
                .temperature = TemperatureBit(WaterTemperature::tropical),
                .groupMin = 2 },
              true,
              400 },
            { kJelly,
              { .kinds = DisplayKindBit(DisplayKind::jellyfish),
                .size = 2,
                .temperature = static_cast<TemperatureBands>(
                    TemperatureBit(WaterTemperature::temperate) | TemperatureBit(WaterTemperature::cold)),
                .groupMin = 4 },
              true,
              300 },
            { kOctopus,
              { .kinds = DisplayKindBit(DisplayKind::octopusDen),
                .size = 4,
                .temperature = TemperatureBit(WaterTemperature::cold),
                .groupMin = 1,
                .maxPerDisplay = 1,
                .escapeArtist = true },
              true,
              15000 },
            { kShark,
              { .kinds = DisplayKindBit(DisplayKind::sharkTunnel),
                .size = 10,
                .temperature = TemperatureBit(WaterTemperature::tropical),
                .groupMin = 1 },
              true,
              30000 },
        };
    }

    AquariumTank Tank(DisplayKind kind, std::vector<TankStockRow> stock = {})
    {
        AquariumTank tank;
        tank.kind = kind;
        tank.stock = std::move(stock);
        return tank;
    }

    AquariumRecord Record(std::vector<AquariumTank> tanks)
    {
        AquariumRecord record;
        record.ride = RideId::FromUnderlying(3);
        record.tanks = std::move(tanks);
        return record;
    }

    StockLineView Line(const TankRowView& row, ObjectEntryIndex species)
    {
        for (const auto& line : row.lines)
        {
            if (line.species == species)
                return line;
        }
        throw std::runtime_error("no line for the species");
    }

    constexpr AquariumMoneyInput kRich{ .parkHasMoney = true, .cash = 1'000'000, .ticketPrice = 0 };
} // namespace

TEST(ZooAquariumView, AnAquariumWithNoRecordHasNoRowsAndOffersEveryTank)
{
    const auto species = Species();
    const auto view = BuildAquariumView(nullptr, species, kRich);

    EXPECT_TRUE(view.rows.empty());
    EXPECT_TRUE(view.canAddTank);
    EXPECT_EQ(view.addRefusal, kStringIdNone);
    EXPECT_EQ(view.addOptions[0].kind, DisplayKind::reef);
    EXPECT_EQ(view.addOptions[0].cost, GetTankSpec(DisplayKind::reef).cost);
    EXPECT_EQ(view.addOptions[2].kind, DisplayKind::sharkTunnel);
    EXPECT_EQ(view.addOptions[2].name, STR_ZOO_TANK_SHARK_TUNNEL);
    for (const auto& option : view.addOptions)
        EXPECT_TRUE(option.affordable);
}

TEST(ZooAquariumView, ARowNamesItsTankItsWaterAndWhatLivesInIt)
{
    const auto species = Species();
    auto reef = Tank(DisplayKind::reef, { { kClownfish, 6 } });
    reef.water = 200;
    reef.food = 100;
    const auto record = Record({ reef });

    const auto view = BuildAquariumView(&record, species, kRich);

    ASSERT_EQ(view.rows.size(), 1u);
    const auto& row = view.rows[0];
    EXPECT_EQ(row.kind, DisplayKind::reef);
    EXPECT_EQ(row.name, STR_ZOO_TANK_REEF);
    EXPECT_EQ(row.temperature, STR_ZOO_WATER_TROPICAL);
    EXPECT_EQ(row.load, 12u);
    EXPECT_EQ(row.capacity, 24);
    ASSERT_EQ(row.stock.size(), 1u);
    EXPECT_EQ(row.stock[0].species, kClownfish);
    EXPECT_EQ(row.stock[0].count, 6);
    ASSERT_TRUE(row.welfare.has_value());
    // Food below the service line drags welfare under a fully cared-for tank's.
    auto fed = reef;
    fed.food = kTankFull;
    fed.water = kTankFull;
    const auto fedRecord = Record({ fed });
    EXPECT_LT(*row.welfare, *BuildAquariumView(&fedRecord, species, kRich).rows[0].welfare);
}

TEST(ZooAquariumView, BarsShowTheLevelsAndCallAKeeperWhenLow)
{
    const auto species = Species();
    auto den = Tank(DisplayKind::octopusDen, { { kOctopus, 1 } });
    den.water = kServiceWaterBelow;
    den.food = kServiceFoodBelow - 1;
    den.denSecurity = 40;
    const auto record = Record({ Tank(DisplayKind::reef), den });

    const auto view = BuildAquariumView(&record, species, kRich);

    const auto& reefRow = view.rows[0];
    EXPECT_EQ(reefRow.water.level, kTankFull);
    EXPECT_FALSE(reefRow.water.low);
    EXPECT_FALSE(reefRow.den.has_value()) << "only the octopus den has a security bar";
    EXPECT_FALSE(reefRow.welfare.has_value()) << "an empty tank has no welfare";

    const auto& denRow = view.rows[1];
    EXPECT_EQ(denRow.water.level, kServiceWaterBelow);
    EXPECT_FALSE(denRow.water.low) << "at the line itself the keeper does not come yet";
    EXPECT_EQ(denRow.food.level, kServiceFoodBelow - 1);
    EXPECT_TRUE(denRow.food.low);
    ASSERT_TRUE(denRow.den.has_value());
    EXPECT_EQ(denRow.den->level, 40);
    EXPECT_TRUE(denRow.den->low);
}

TEST(ZooAquariumView, EveryTankListsEverySpeciesAndAWrongTankSaysWhy)
{
    const auto species = Species();
    const auto record = Record({ Tank(DisplayKind::reef) });

    const auto row = BuildAquariumView(&record, species, kRich).rows[0];

    ASSERT_EQ(row.lines.size(), species.size());
    EXPECT_TRUE(Line(row, kClownfish).canAdd);
    EXPECT_EQ(Line(row, kClownfish).price, 400);
    EXPECT_FALSE(Line(row, kClownfish).canRemove) << "nothing to take out yet";
    EXPECT_FALSE(Line(row, kJelly).canAdd);
    EXPECT_EQ(Line(row, kJelly).addRefusal, STR_ZOO_WRONG_TANK_KIND);
    EXPECT_FALSE(Line(row, kShark).canAdd);
    EXPECT_EQ(Line(row, kShark).addRefusal, STR_ZOO_WRONG_TANK_KIND);
}

TEST(ZooAquariumView, AWrongTemperatureIsRefusedWithItsOwnReason)
{
    // A jelly that only takes tropical water, in a jellyfish tank (temperate): the kind fits, the water does not.
    auto species = Species();
    species[1].traits.temperature = TemperatureBit(WaterTemperature::tropical);
    const auto record = Record({ Tank(DisplayKind::jellyfish) });

    const auto& line = Line(BuildAquariumView(&record, species, kRich).rows[0], kJelly);

    EXPECT_FALSE(line.canAdd);
    EXPECT_EQ(line.addRefusal, STR_ZOO_WRONG_WATER_TEMPERATURE);
}

TEST(ZooAquariumView, AFullTankRefusesMoreButLetsThemOut)
{
    const auto species = Species();
    // 12 clownfish of size 2 fill a reef tank's 24.
    const auto record = Record({ Tank(DisplayKind::reef, { { kClownfish, 12 } }) });

    const auto& line = Line(BuildAquariumView(&record, species, kRich).rows[0], kClownfish);

    EXPECT_EQ(line.count, 12);
    EXPECT_FALSE(line.canAdd);
    EXPECT_EQ(line.addRefusal, STR_ZOO_TANK_FULL);
    EXPECT_TRUE(line.canRemove);
}

TEST(ZooAquariumView, ASecondOctopusIsRefused)
{
    const auto species = Species();
    const auto record = Record({ Tank(DisplayKind::octopusDen, { { kOctopus, 1 } }) });

    const auto& line = Line(BuildAquariumView(&record, species, kRich).rows[0], kOctopus);

    EXPECT_FALSE(line.canAdd);
    EXPECT_EQ(line.addRefusal, STR_ZOO_TOO_MANY_OF_SPECIES);
}

TEST(ZooAquariumView, AnUninventedSpeciesCantGoInEvenWhereItFits)
{
    auto species = Species();
    species[0].invented = false;
    const auto record = Record({ Tank(DisplayKind::reef) });

    const auto& line = Line(BuildAquariumView(&record, species, kRich).rows[0], kClownfish);

    EXPECT_FALSE(line.canAdd);
    EXPECT_EQ(line.addRefusal, STR_ZOO_SPECIES_NOT_RESEARCHED);
}

TEST(ZooAquariumView, AFullBuildingOffersNoMoreTanks)
{
    const auto species = Species();
    std::vector<AquariumTank> tanks(kMaxTanksPerAquarium, Tank(DisplayKind::reef));
    const auto record = Record(tanks);

    const auto view = BuildAquariumView(&record, species, kRich);

    EXPECT_EQ(view.rows.size(), kMaxTanksPerAquarium);
    EXPECT_FALSE(view.canAddTank);
    EXPECT_EQ(view.addRefusal, STR_ZOO_AQUARIUM_NO_ROOM);
}

TEST(ZooAquariumView, ATankThePlayerCantAffordIsMarked)
{
    const auto species = Species();
    const AquariumMoneyInput poor{ .parkHasMoney = true, .cash = GetTankSpec(DisplayKind::reef).cost, .ticketPrice = 0 };
    const AquariumMoneyInput noMoney{ .parkHasMoney = false, .cash = 0, .ticketPrice = 0 };

    const auto view = BuildAquariumView(nullptr, species, poor);
    const auto free = BuildAquariumView(nullptr, species, noMoney);

    EXPECT_TRUE(view.addOptions[0].affordable) << "exactly the cost is enough";
    EXPECT_FALSE(view.addOptions[2].affordable);
    for (const auto& option : free.addOptions)
        EXPECT_TRUE(option.affordable) << "a park without money builds anything";
}

TEST(ZooAquariumView, TheFooterShowsTheTicketOrTheDonations)
{
    const auto species = Species();
    auto record = Record({ Tank(DisplayKind::reef) });
    record.totals.donations = 1234;
    record.totals.visits = 56;

    const auto free = BuildAquariumView(&record, species, kRich).footer;
    const auto paid = BuildAquariumView(&record, species, { .parkHasMoney = true, .cash = 0, .ticketPrice = 20 }).footer;
    const auto none = BuildAquariumView(&record, species, { .parkHasMoney = false, .cash = 0, .ticketPrice = 0 }).footer;

    EXPECT_EQ(free.kind, AquariumFooter::donations);
    EXPECT_EQ(free.donations, 1234);
    EXPECT_EQ(free.visits, 56u);
    EXPECT_EQ(paid.kind, AquariumFooter::ticket);
    EXPECT_EQ(paid.ticketPrice, 20);
    EXPECT_EQ(none.kind, AquariumFooter::noMoney);
}

// M26 capture bug: the Displays page listed four species and read every size from those four, so a fifth species fell back
// to the largest size (40) and the aviary room showed "40/32 full" with one macaw in it.
namespace
{
    constexpr size_t kPageLines = 4;

    std::vector<TankSpeciesEntry> FiveSpecies()
    {
        auto species = Species();
        species.push_back(
            { kMacaw,
              { .kinds = DisplayKindBit(DisplayKind::aviaryRoom),
                .size = 4,
                .temperature = TemperatureBit(WaterTemperature::tropical),
                .groupMin = 2 },
              true,
              650 });
        return species;
    }

    constexpr std::array<DisplayKind, 5> kAllKinds{ DisplayKind::reef, DisplayKind::jellyfish, DisplayKind::sharkTunnel,
                                                    DisplayKind::octopusDen, DisplayKind::aviaryRoom };
} // namespace

TEST(ZooAquariumView, ASpeciesBeyondTheLineLimitStillLoadsItsTankAtItsRealSize)
{
    const auto species = FiveSpecies();
    const auto record = Record({ Tank(DisplayKind::aviaryRoom, { { kMacaw, 1 } }) });

    const auto view = BuildAquariumView(&record, species, kRich, kAllKinds, kPageLines);

    EXPECT_EQ(view.rows[0].load, 4u) << "one macaw loads its own size, not the largest size";
    EXPECT_LE(view.rows[0].load, view.rows[0].capacity);
}

TEST(ZooAquariumView, ARowListsTheSpeciesThatFitItsTankFirstWithinTheLineLimit)
{
    const auto species = FiveSpecies();
    const auto record = Record({ Tank(DisplayKind::aviaryRoom) });

    const auto row = BuildAquariumView(&record, species, kRich, kAllKinds, kPageLines).rows[0];

    ASSERT_EQ(row.lines.size(), kPageLines);
    EXPECT_EQ(row.lines[0].species, kMacaw) << "the macaw lives in an aviary room, so it leads that room's list";
    EXPECT_TRUE(row.lines[0].canAdd);
}

// M27: a display's species list pages, so a kind with more species than the page has lines (a terrarium holds eight, an
// aviary room eight) still offers every one of them.
namespace
{
    // `count` species that all live in an aviary room, ids 100.., in that order.
    std::vector<TankSpeciesEntry> AviarySpecies(size_t count)
    {
        std::vector<TankSpeciesEntry> species;
        for (size_t i = 0; i < count; i++)
        {
            species.push_back(
                { static_cast<ObjectEntryIndex>(100 + i),
                  { .kinds = DisplayKindBit(DisplayKind::aviaryRoom),
                    .size = 1,
                    .temperature = TemperatureBit(WaterTemperature::tropical),
                    .groupMin = 1 },
                  true,
                  100 });
        }
        return species;
    }

    constexpr size_t kLinesPerPage = 4;

    TankRowView RowAtPage(const std::vector<TankSpeciesEntry>& species, size_t page)
    {
        const auto record = Record({ Tank(DisplayKind::aviaryRoom) });
        return BuildAquariumView(&record, species, kRich, kAllKinds, kLinesPerPage, page).rows[0];
    }

    std::vector<ObjectEntryIndex> SpeciesOfLines(const TankRowView& row)
    {
        std::vector<ObjectEntryIndex> ids;
        for (const auto& line : row.lines)
            ids.push_back(line.species);
        return ids;
    }
} // namespace

TEST(ZooAquariumView, EightEligibleSpeciesAreAllReachableAcrossPages)
{
    const auto species = AviarySpecies(8);

    const auto first = RowAtPage(species, 0);
    const auto second = RowAtPage(species, 1);

    EXPECT_EQ(first.pageCount, 2u);
    EXPECT_EQ(first.totalLines, 8u);
    auto reached = SpeciesOfLines(first);
    const auto more = SpeciesOfLines(second);
    reached.insert(reached.end(), more.begin(), more.end());
    EXPECT_EQ(reached, (std::vector<ObjectEntryIndex>{ 100, 101, 102, 103, 104, 105, 106, 107 }))
        << "every species once, in order";
}

TEST(ZooAquariumView, PagesBreakAtTheLineLimitAndTheLastPageHoldsTheRest)
{
    const auto species = AviarySpecies(9);

    EXPECT_EQ(SpeciesOfLines(RowAtPage(species, 0)), (std::vector<ObjectEntryIndex>{ 100, 101, 102, 103 }));
    EXPECT_EQ(SpeciesOfLines(RowAtPage(species, 1)), (std::vector<ObjectEntryIndex>{ 104, 105, 106, 107 }));
    const auto last = RowAtPage(species, 2);
    EXPECT_EQ(SpeciesOfLines(last), (std::vector<ObjectEntryIndex>{ 108 }));
    EXPECT_EQ(last.pageCount, 3u);
}

TEST(ZooAquariumView, ASpeciesCountThatFillsPagesExactlyAddsNoEmptyPage)
{
    EXPECT_EQ(RowAtPage(AviarySpecies(8), 0).pageCount, 2u);
    EXPECT_EQ(RowAtPage(AviarySpecies(4), 0).pageCount, 1u);
    EXPECT_EQ(RowAtPage(AviarySpecies(0), 0).pageCount, 1u) << "an empty list is still one (empty) page";
}

TEST(ZooAquariumView, APagePastTheEndShowsTheLastPage)
{
    const auto species = AviarySpecies(9);

    const auto row = RowAtPage(species, 99);

    EXPECT_EQ(row.page, 2u);
    EXPECT_EQ(SpeciesOfLines(row), (std::vector<ObjectEntryIndex>{ 108 }));
}

TEST(ZooAquariumView, SpeciesThatFitTheKindFillTheEarlyPagesBeforeAnyThatDoNot)
{
    auto species = AviarySpecies(6);
    // two species that cannot live in an aviary room, listed first in the order given
    species.insert(
        species.begin(),
        { { 200, { .kinds = DisplayKindBit(DisplayKind::reef), .temperature = TemperatureBit(WaterTemperature::tropical) }, true, 1 },
          { 201, { .kinds = DisplayKindBit(DisplayKind::reef), .temperature = TemperatureBit(WaterTemperature::tropical) }, true, 1 } });

    EXPECT_EQ(SpeciesOfLines(RowAtPage(species, 0)), (std::vector<ObjectEntryIndex>{ 100, 101, 102, 103 }));
    EXPECT_EQ(SpeciesOfLines(RowAtPage(species, 1)), (std::vector<ObjectEntryIndex>{ 104, 105, 200, 201 }));
}

TEST(ZooAquariumView, EachPagedLineCarriesItsOwnSpeciesAndStock)
{
    const auto species = AviarySpecies(8);
    const auto record = Record({ Tank(DisplayKind::aviaryRoom, { { 105, 3 } }) });

    const auto row = BuildAquariumView(&record, species, kRich, kAllKinds, kLinesPerPage, 1).rows[0];

    ASSERT_EQ(row.lines.size(), 4u);
    EXPECT_EQ(row.lines[1].species, 105u);
    EXPECT_EQ(row.lines[1].count, 3u);
    EXPECT_TRUE(row.lines[1].canRemove);
    EXPECT_FALSE(row.lines[0].canRemove);
}

// D-3768: on a house's page the species of the house's theme come first, then the others that fit the row's kind, then
// those that don't fit; the order inside a group is the order given.
TEST(ZooAquariumView, ASpeciesOfTheHousesThemeListsBeforeAnotherThatFits)
{
    const auto habitat = DisplayKindBit(DisplayKind::habitatCase);
    const auto temperate = TemperatureBit(WaterTemperature::temperate);
    const auto make = [&](ObjectEntryIndex index, DisplayKindSet kinds, HouseThemeSet themes) {
        return TankSpeciesEntry{ index, { .kinds = kinds, .temperature = temperate, .themes = themes }, true, 100 };
    };
    constexpr ObjectEntryIndex kOtherFits = 20, kThemeFits = 21, kThemeWrongKind = 22, kNoneFits = 23, kThemeFits2 = 24;
    const std::vector<TankSpeciesEntry> species{
        make(kOtherFits, habitat, HouseThemeBit(HouseTheme::reptile)),
        make(kThemeWrongKind, DisplayKindBit(DisplayKind::aviaryRoom), HouseThemeBit(HouseTheme::smallMammal)),
        make(kThemeFits, habitat, HouseThemeBit(HouseTheme::smallMammal)),
        make(kNoneFits, DisplayKindBit(DisplayKind::aviaryRoom), HouseThemeBit(HouseTheme::bird)),
        make(kThemeFits2, habitat, HouseThemeBit(HouseTheme::smallMammal) | HouseThemeBit(HouseTheme::jungle)),
    };
    const auto record = Record({ Tank(DisplayKind::habitatCase) });

    const auto row = BuildAquariumView(
        &record, species, kRich, DisplayKindsOf(HouseTheme::smallMammal), 10, 0, HouseTheme::smallMammal).rows[0];

    std::vector<ObjectEntryIndex> order;
    for (const auto& line : row.lines)
        order.push_back(line.species);
    EXPECT_EQ(order, (std::vector<ObjectEntryIndex>{ kThemeFits, kThemeFits2, kOtherFits, kThemeWrongKind, kNoneFits }));
}

TEST(ZooAquariumView, WithoutAThemeTheOrderIsTheKindOrderAsBefore)
{
    const auto species = Species();
    const auto record = Record({ Tank(DisplayKind::jellyfish) });
    const auto row = BuildAquariumView(&record, species, kRich).rows[0];
    ASSERT_EQ(row.lines.size(), species.size());
    EXPECT_EQ(row.lines[0].species, kJelly) << "the species that fits the kind is still first";
}
