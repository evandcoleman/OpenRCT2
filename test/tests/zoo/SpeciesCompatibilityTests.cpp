/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M5 compatibility: which species may share an enclosure, and the social need it sets (pure).

#include <gtest/gtest.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/welfare/Compatibility.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;

namespace
{
    HabitatPreferences Groups(std::vector<std::string> groups)
    {
        HabitatPreferences prefs;
        prefs.compatibilityGroups = std::move(groups); // sorted, as the loader leaves them
        return prefs;
    }

    // The committed species' groups (data/zoo/objects/zoo.animal.*).
    const auto kCapybara = Groups({ "herbivore", "south_america" });
    const auto kZebra = Groups({ "african_savanna", "herbivore" });
    const auto kMeerkat = Groups({ "african_savanna", "burrower" });
    const auto kFlamingo = Groups({ "bird", "wetland" });
    const auto kTortoise = Groups({ "reptile", "tropical_island" });

    constexpr ObjectEntryIndex kA = 0;
    constexpr ObjectEntryIndex kB = 1;
    constexpr ObjectEntryIndex kC = 2;
    const EnclosureId kPen = EnclosureId::FromUnderlying(4);
} // namespace

TEST(ZooCompatibility, SpeciesSharingAGroupGetOn)
{
    EXPECT_TRUE(AreCompatible(kZebra, kMeerkat));  // african_savanna
    EXPECT_TRUE(AreCompatible(kZebra, kCapybara)); // herbivore
    EXPECT_FALSE(AreCompatible(kFlamingo, kCapybara));
    EXPECT_FALSE(AreCompatible(kTortoise, kZebra));
    EXPECT_FALSE(AreCompatible(kMeerkat, kCapybara));
}

TEST(ZooCompatibility, ASpeciesWithoutGroupsGetsOnWithAnyone)
{
    EXPECT_TRUE(AreCompatible(Groups({}), kFlamingo));
    EXPECT_TRUE(AreCompatible(kTortoise, Groups({})));
}

TEST(ZooCompatibility, SocialTargetIsTheShareOfCompatibleHousemates)
{
    const auto compatible = [](ObjectEntryIndex a, ObjectEntryIndex b) { return a == b || (a != kC && b != kC); };
    const std::vector<SpeciesHeadcount> pen{ { kPen, kA, 3 }, { kPen, kB, 1 }, { kPen, kC, 2 } };

    // A sees 2 A + 1 B (fine) and 2 C (not): 3 of 5 others.
    EXPECT_EQ(SocialTarget(kA, pen, compatible), 255 * 3 / 5);
    // C sees 1 C (fine) and 4 others (not): 1 of 5.
    EXPECT_EQ(SocialTarget(kC, pen, compatible), 255 * 1 / 5);
}

TEST(ZooCompatibility, AloneOrAmongItsOwnKindIsAtEase)
{
    const auto never = [](ObjectEntryIndex a, ObjectEntryIndex b) { return a == b; };
    EXPECT_EQ(SocialTarget(kA, std::vector<SpeciesHeadcount>{ { kPen, kA, 1 } }, never), 255);
    EXPECT_EQ(SocialTarget(kA, std::vector<SpeciesHeadcount>{ { kPen, kA, 6 } }, never), 255);
}

// M21 (D-3106): a colony species is only at ease among enough of its own, and not crowded past its limit.
TEST(ZooCompatibility, GroupScoreRisesToTheMinimumAndFallsPastTheMaximum)
{
    EXPECT_EQ(GroupScore(1, 0, 0), 255) << "no group need";
    EXPECT_EQ(GroupScore(1, 3, 6), 85);
    EXPECT_EQ(GroupScore(2, 3, 6), 170);
    EXPECT_EQ(GroupScore(3, 3, 6), 255);
    EXPECT_EQ(GroupScore(6, 3, 6), 255);
    EXPECT_EQ(GroupScore(12, 3, 6), 127);
}

// D-3622: a species with no groups mixes with anyone, which would let a lion share a pen with it. `exclusive` takes the
// wildcard away from the species that sets it, and from the partner it would have met.
TEST(SpeciesCompatibility, ExclusiveRefusesWildcardPartner)
{
    auto lion = Groups({ "big_cat" });
    lion.exclusive = true;
    auto loner = Groups({}); // exclusive, and lists no group at all
    loner.exclusive = true;
    const auto wildcard = Groups({}); // a species with no groups

    EXPECT_FALSE(AreCompatible(lion, wildcard));
    EXPECT_FALSE(AreCompatible(wildcard, lion));
    EXPECT_FALSE(AreCompatible(loner, wildcard));
    EXPECT_FALSE(AreCompatible(wildcard, loner));
    EXPECT_FALSE(AreCompatible(lion, kZebra));
    EXPECT_FALSE(AreCompatible(kZebra, loner));
    EXPECT_FALSE(AreCompatible(lion, loner));

    // its own kind is not a stranger, with a group or without one
    EXPECT_TRUE(AreCompatible(lion, lion));
    EXPECT_TRUE(AreCompatible(loner, loner));
    // and the wildcard still mixes with everyone else
    EXPECT_TRUE(AreCompatible(wildcard, kZebra));
    EXPECT_TRUE(AreCompatible(wildcard, wildcard));
}
