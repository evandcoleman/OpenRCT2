/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M17 (part G, D-2715): the finances window draws each expenditure row label as its string formats it, and upstream's
// labels open with the window's label colour. The zoo's rows must too, or they draw in the default colour and look
// disabled.

#include "ZooTestFixture.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/localisation/LocalisationService.h>
#include <openrct2-ui/UiStringIds.h>
#include <openrct2/localisation/StringIds.h>
#include <string>
#include <string_view>

using namespace OpenRCT2;
using namespace OpenRCT2::ZooTest;

class ZooFinances : public ZooTestFixture
{
};

TEST_F(ZooFinances, ZooExpenditureLabelsUseTheUpstreamLabelColour)
{
    const auto& strings = context->GetLocalisationService();
    const std::string upstream = strings.GetString(STR_FINANCES_SUMMARY_LOAN_INTEREST);
    const auto colour = upstream.substr(0, upstream.find('}') + 1);
    ASSERT_EQ(colour, "{WINDOW_COLOUR_2}") << upstream;
    for (const auto id : { STR_ZOO_FINANCES_SUMMARY_ANIMAL_FEED, STR_ZOO_FINANCES_SUMMARY_DONATIONS,
                           STR_ZOO_FINANCES_SUMMARY_ANIMAL_TRADE })
    {
        const std::string label = strings.GetString(id);
        EXPECT_TRUE(label.starts_with(colour)) << label;
    }
}
