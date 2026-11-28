/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M26 (D-3742..D-3744): layout files may hold exhibit houses, moats and walk-through net pens; every refusal names its
// JSON path.

#include <algorithm>
#include <gtest/gtest.h>
#include <optional>
#include <openrct2/world/map_generator/HeightMap.hpp>
#include <openrct2/zoo/layout/LayoutParse.h>
#include <string>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::Zoo::Layout;
using OpenRCT2::World::MapGenerator::HeightMap;

namespace
{
    // A 32x32 park with one path along y = 10 (x 2..28). A house at (8,12) facing north stands on (8..10, 12..14), its
    // entrance on (8,11) and its exit on (10,11); the path runs in front of both.
    json_t BasePark()
    {
        return json_t::parse(R"({
          "schemaVersion": 1, "map": { "width": 32, "height": 32 },
          "paths": [ { "from": [2, 10], "to": [28, 10] } ] })");
    }

    json_t House(const char* object = "zoo.ride.house_reptile")
    {
        return json_t::parse(
            std::string(R"({ "object": ")") + object + R"(", "tile": [8, 12], "facing": "north",
              "displays": [ { "kind": "terrarium", "species": [ { "id": "zoo.animal.giant_tortoise", "count": 2 } ] },
                            { "kind": "habitat_case" } ] })");
    }

    ParsedLayout Parse(const json_t& document)
    {
        return ParseLayout(document, "/layouts", [](const std::string&) -> HeightMap { throw std::runtime_error("no PNG"); });
    }

    bool HasError(const ParsedLayout& parsed, const std::string& path, const std::string& messagePart = {})
    {
        return std::any_of(parsed.errors.begin(), parsed.errors.end(), [&](const LayoutError& e) {
            return e.path == path && e.message.find(messagePart) != std::string::npos;
        });
    }

    std::string Describe(const ParsedLayout& parsed)
    {
        std::string text;
        for (const auto& error : parsed.errors)
            text += "\n  " + FormatLayoutError("test.json", error);
        return text;
    }

    void ExpectRefusedAt(const json_t& document, const std::string& path, const std::string& messagePart = {})
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(HasError(parsed, path, messagePart)) << "expected an error at " << path << ", got:" << Describe(parsed);
    }

    void ExpectAccepted(const json_t& document)
    {
        const auto parsed = Parse(document);
        EXPECT_TRUE(parsed.errors.empty()) << Describe(parsed);
    }

    // A dry moat between a pen south of the path (rows 14..18) and the path (y = 10): moat rows 11..13 would be three
    // wide; `rows` picks how many, counted up from the pen.
    json_t MoatPark(int32_t moatRows, const char* kind = "dry")
    {
        auto doc = BasePark();
        const int32_t penTop = 15;
        const int32_t moatTop = penTop - moatRows;
        doc["moats"] = json_t::array(
            { { { "kind", kind }, { "rects", { { 8, moatTop, 14, penTop - 1 } } }, { "level", 14 } } });
        if (std::string(kind) == "dry")
            doc["moats"][0].erase("level");
        doc["pens"] = json_t::array({ { { "rects", { { 8, penTop, 14, 19 } } },
                                         { "barrier", "zoo.wall.fence_wood" },
                                         { "gate", { { "tile", { 8, 19 } }, { "edge", "south" } } } } });
        // The keeper's gate must reach a path: one along the pen's south side.
        doc["paths"].push_back({ { "from", { 2, 20 } }, { "to", { 20, 20 } } });
        // Guests reach the moat's far side from the north path; with fewer rows the path is nearer.
        doc["paths"][0] = { { "from", { 2, moatTop - 1 } }, { "to", { 28, moatTop - 1 } } };
        return doc;
    }
} // namespace

TEST(ZooLayoutParse, AHouseAndMoatsReadEveryField)
{
    auto doc = MoatPark(2, "water");
    doc["houses"] = json_t::array({ House() });
    doc["houses"][0]["tile"] = { 20, 15 };
    doc["paths"].push_back({ { "from", { 19, 13 } }, { "to", { 23, 13 } } });
    const auto parsed = Parse(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);

    ASSERT_EQ(parsed.layout.houses.size(), 1u);
    const auto& house = parsed.layout.houses[0];
    EXPECT_EQ(house.object, "zoo.ride.house_reptile");
    EXPECT_EQ(house.tile, TileCoordsXY(20, 15));
    EXPECT_EQ(house.facing, 3);
    ASSERT_EQ(house.displays.size(), 2u);
    EXPECT_EQ(house.displays[0].kind, DisplayKind::terrarium);
    ASSERT_EQ(house.displays[0].species.size(), 1u);
    EXPECT_EQ(house.displays[0].species[0].species, "zoo.animal.giant_tortoise");
    EXPECT_EQ(house.displays[0].species[0].count, 2u);
    EXPECT_EQ(house.displays[1].kind, DisplayKind::habitatCase);
    EXPECT_TRUE(house.displays[1].species.empty());

    ASSERT_EQ(parsed.layout.moats.size(), 1u);
    EXPECT_EQ(parsed.layout.moats[0].kind, MoatKind::water);
    EXPECT_EQ(parsed.layout.moats[0].level, 14);
    EXPECT_EQ(parsed.layout.moats[0].depth, 2) << "a moat is two steps deep unless it says otherwise";
}

// M28 (D-3763): a house may carry a `name`, which the builder gives the ride through the game's rename action.
namespace
{
    json_t TwoHouseDocument()
    {
        auto doc = BasePark();
        doc["houses"] = json_t::array({ House(), House() });
        doc["houses"][1]["tile"] = { 14, 12 };
        return doc;
    }

    // 32 characters is the most the ride rename window takes (it truncates to 32 code points).
    constexpr size_t kMaxNameCharacters = 32;
} // namespace

TEST(ZooLayoutParse, AHouseNameIsReadAndOptional)
{
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = "Madagascar!";
    const auto parsed = Parse(doc);
    ASSERT_TRUE(parsed.errors.empty()) << Describe(parsed);
    ASSERT_EQ(parsed.layout.houses.size(), 2u);
    EXPECT_EQ(parsed.layout.houses[0].name, std::optional<std::string>("Madagascar!"));
    EXPECT_FALSE(parsed.layout.houses[1].name.has_value()) << "an unnamed house keeps the game's default name";
}

TEST(ZooLayoutParse, AHouseNameMustNotBeEmptyOrBlank)
{
    for (const char* name : { "", "   ", "\t" })
    {
        SCOPED_TRACE(std::string("name '") + name + "'");
        auto doc = TwoHouseDocument();
        doc["houses"][1]["name"] = name;
        ExpectRefusedAt(doc, "$.houses[1].name", "empty");
    }
}

TEST(ZooLayoutParse, AHouseNameMustBeAString)
{
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = 7;
    ExpectRefusedAt(doc, "$.houses[0].name");
}

TEST(ZooLayoutParse, AHouseNameMustFitTheRideNameLimit)
{
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = std::string(kMaxNameCharacters, 'a');
    ExpectAccepted(doc);

    doc["houses"][0]["name"] = std::string(kMaxNameCharacters + 1, 'a');
    ExpectRefusedAt(doc, "$.houses[0].name", "at most 32");
}

TEST(ZooLayoutParse, TheNameLimitCountsCharactersNotBytes)
{
    // 32 two-byte characters are 64 bytes, and the rename window takes them: it counts code points.
    std::string accented;
    for (size_t i = 0; i < kMaxNameCharacters; i++)
        accented += "\xC3\xA9";
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = accented;
    ExpectAccepted(doc);

    doc["houses"][0]["name"] = accented + "\xC3\xA9";
    ExpectRefusedAt(doc, "$.houses[0].name", "at most 32");
}

TEST(ZooLayoutParse, AHouseNameMustNotHoldControlCharacters)
{
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = "World\nof Birds";
    ExpectRefusedAt(doc, "$.houses[0].name", "control");
}

TEST(ZooLayoutParse, TwoHousesMayNotShareAName)
{
    auto doc = TwoHouseDocument();
    doc["houses"][0]["name"] = "World of Birds";
    doc["houses"][1]["name"] = "World of Birds";
    ExpectRefusedAt(doc, "$.houses[1].name", "$.houses[0].name");
    EXPECT_FALSE(HasError(Parse(doc), "$.houses[0].name")) << "only the later house is blamed";

    doc["houses"][1]["name"] = "World of Reptiles";
    ExpectAccepted(doc);
}

TEST(ZooLayoutParse, AHouseNeedsAKnownDisplayKindAtMostSixTimes)
{
    auto doc = BasePark();
    doc["houses"] = json_t::array({ House() });
    doc["houses"][0]["displays"][1]["kind"] = "swimming_pool";
    ExpectRefusedAt(doc, "$.houses[0].displays[1].kind");

    auto crowded = BasePark();
    crowded["houses"] = json_t::array({ House() });
    for (int i = 0; i < 5; i++)
        crowded["houses"][0]["displays"].push_back({ { "kind", "terrarium" } });
    ExpectRefusedAt(crowded, "$.houses[0].displays", "at most 6");
}

TEST(ZooLayoutParse, AHouseOverAPenIsRefused)
{
    auto doc = BasePark();
    doc["houses"] = json_t::array({ House() });
    doc["pens"] = json_t::array({ { { "rects", { { 10, 13, 14, 17 } } }, { "barrier", "zoo.wall.fence_wood" } } });
    ExpectRefusedAt(doc, "$.houses[0].tile", "$.pens[0]");
}

TEST(ZooLayoutParse, AHouseWithoutAPathAtItsEntranceIsRefused)
{
    auto exitSide = BasePark();
    exitSide["houses"] = json_t::array({ House() });
    exitSide["paths"] = json_t::array({ { { "from", { 2, 10 } }, { "to", { 9, 10 } } } });
    ExpectRefusedAt(exitSide, "$.houses[0]", "exit");

    auto entranceSide = BasePark();
    entranceSide["houses"] = json_t::array({ House() });
    entranceSide["paths"] = json_t::array({ { { "from", { 10, 10 } }, { "to", { 28, 10 } } } });
    ExpectRefusedAt(entranceSide, "$.houses[0]", "entrance");
}

TEST(ZooLayoutParse, AHouseFootprintMustBeFlatAndFreeOfPathsAndOtherHouses)
{
    auto sloped = BasePark();
    sloped["houses"] = json_t::array({ House() });
    sloped["terrain"] = { { "regions", { { { "rect", { 9, 13, 9, 13 } }, { "raise", 2 } } } } };
    ExpectRefusedAt(sloped, "$.houses[0].tile", "flat");

    auto twin = BasePark();
    twin["houses"] = json_t::array({ House(), House() });
    twin["houses"][1]["tile"] = { 10, 12 };
    ExpectRefusedAt(twin, "$.houses[1].tile", "$.houses[0]");
}

TEST(ZooLayoutParse, ADryMoatShallowerThanTwoStepsIsRefused)
{
    auto doc = MoatPark(2);
    doc["moats"][0]["depth"] = 1;
    ExpectRefusedAt(doc, "$.moats[0].depth");
}

TEST(ZooLayoutParse, ATrenchWithALowFarSideIsRefused)
{
    auto doc = MoatPark(2);
    // The ground north of the moat falls away two steps: the far bank stands no higher than the trench floor.
    doc["terrain"] = { { "regions", { { { "rect", { 1, 1, 30, 12 } }, { "raise", -4 } } } } };
    doc["paths"][0] = { { "from", { 2, 11 } }, { "to", { 7, 11 } } };
    ExpectRefusedAt(doc, "$.moats[0]", "steps");
}

TEST(ZooLayoutParse, AWaterMoatTooShallowIsRefused)
{
    auto doc = MoatPark(2, "water");
    doc["moats"][0]["depth"] = 1;
    ExpectRefusedAt(doc, "$.moats[0].depth");
}

TEST(ZooLayoutParse, AWaterMoatNeedsALevelAndABankAboveIt)
{
    auto missing = MoatPark(2, "water");
    missing["moats"][0].erase("level");
    ExpectRefusedAt(missing, "$.moats[0].level", "required");

    auto sunken = MoatPark(2, "water");
    sunken["moats"][0]["level"] = 16; // water two steps above the banks
    ExpectRefusedAt(sunken, "$.moats[0]", "bank");
}

// The trench floor is `depth` steps below the water, and the map has no land below kMinimumLandHeight (2).
TEST(ZooLayoutParse, AWaterMoatThatWouldBeCutBelowTheLowestLandIsRefused)
{
    auto tooLow = MoatPark(2, "water");
    tooLow["moats"][0]["level"] = 4; // floor at 4 - 2 x 2 = 0
    ExpectRefusedAt(tooLow, "$.moats[0].level", "lowest");

    auto deep = MoatPark(2, "water");
    deep["moats"][0]["level"] = 8;
    deep["moats"][0]["depth"] = 4; // floor at 8 - 2 x 4 = 0
    ExpectRefusedAt(deep, "$.moats[0].level", "lowest");

    auto exact = MoatPark(2, "water");
    exact["moats"][0]["level"] = 6; // floor at 2: the lowest land there is
    ExpectAccepted(exact);
}

TEST(ZooLayoutParse, AMoatInsideAPenIsRefused)
{
    auto doc = MoatPark(2);
    doc["moats"][0]["rects"] = { { 10, 14, 11, 16 } }; // reaches into the pen (rows 15..19)
    ExpectRefusedAt(doc, "$.moats[0].rects[0]", "$.pens[0]");
}

TEST(ZooLayoutParse, AMoatWiderThanTheViewReachIsRefused)
{
    ExpectAccepted(MoatPark(2));
    ExpectRefusedAt(MoatPark(3), "$.pens[0]", "view reach");
}

TEST(ZooLayoutParse, AMoatPenKeepsAFencedSideWithAGateOnAPath)
{
    auto noGate = MoatPark(2);
    noGate["pens"][0].erase("gate");
    ExpectRefusedAt(noGate, "$.pens[0]", "gate");

    auto gateOnTheMoat = MoatPark(2);
    gateOnTheMoat["pens"][0]["gate"] = { { "tile", { 8, 15 } }, { "edge", "north" } };
    ExpectRefusedAt(gateOnTheMoat, "$.pens[0].gate", "moat");

    auto gateAwayFromAPath = MoatPark(2);
    gateAwayFromAPath["paths"].erase(1);
    ExpectRefusedAt(gateAwayFromAPath, "$.pens[0].gate", "path");
}

TEST(ZooLayoutParse, APoolTouchingTheMoatWaterIsRefused)
{
    auto doc = MoatPark(2, "water");
    doc["pens"][0]["pool"] = { { "rects", { { 9, 15, 10, 17 } } }, { "depth", 2 } };
    ExpectRefusedAt(doc, "$.pens[0].pool", "moat");
}

// A pool in a pen that has no moat edge of its own can still touch moat water at a corner.
TEST(ZooLayoutParse, APoolTouchingTheMoatWaterAtACornerIsRefusedWhateverPenHoldsIt)
{
    auto doc = MoatPark(2, "water");
    doc["moats"][0]["rects"][0][2] = 15;
    doc["pens"].push_back({ { "rects", { { 16, 15, 20, 19 } } },
                            { "barrier", "zoo.wall.fence_wood" },
                            { "gate", { { "tile", { 20, 19 } }, { "edge", "south" } } },
                            { "pool", { { "rects", { { 16, 15, 17, 16 } } }, { "depth", 2 } } } });
    ExpectRefusedAt(doc, "$.pens[1].pool", "moat");

    doc["pens"][1]["pool"]["rects"] = json_t::array({ { 18, 16, 19, 18 } });
    ExpectAccepted(doc);
}

TEST(ZooLayoutParse, APathInsideANetPenIsAllowed)
{
    auto doc = BasePark();
    doc["pens"] = json_t::array({ { { "rects", { { 12, 8, 16, 12 } } },
                                     { "barrier", "zoo.wall.net" },
                                     { "door", { { "object", "zoo.wall.net_door" } } } } });
    ExpectAccepted(doc);
}

TEST(ZooLayoutParse, ANetPenPathWithoutADoorIsRefused)
{
    auto doc = BasePark();
    doc["pens"] = json_t::array({ { { "rects", { { 12, 8, 16, 12 } } }, { "barrier", "zoo.wall.net" } } });
    ExpectRefusedAt(doc, "$.pens[0]", "door");
}

TEST(ZooLayoutParse, AFencedPenStillRefusesAPath)
{
    auto doc = BasePark();
    doc["pens"] = json_t::array({ { { "rects", { { 12, 8, 16, 12 } } },
                                     { "barrier", "zoo.wall.fence_wood" },
                                     { "door", { { "object", "zoo.wall.net_door" } } } } });
    ExpectRefusedAt(doc, "$.paths[0]", "inside $.pens[0]");
}
