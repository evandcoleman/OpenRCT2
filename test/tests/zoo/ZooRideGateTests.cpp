/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// M8 ride gates (PLAN 3, D-1801..D-1806): what a zoo park with rides off hides, and that nothing is
// hidden outside a zoo park.

#include "../TestData.h"
#include "ZooTestFixture.h"

#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/sim/RideGate.h>
#include <openrct2/sim/SimModule.h>
#include <openrct2/zoo/ZooPark.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Zoo;
using namespace OpenRCT2::ZooTest;

class ZooRideGate : public ZooTestFixture
{
protected:
    // EverythingPark: an upstream park with every ride type and no species (run from build/).
    bool loadEverythingPark()
    {
        return context->LoadParkFromFile(TestData::GetParkPath("EverythingPark.park"));
    }

    // Turns the loaded park into a zoo park, as a player selecting a species would, with rides on or off.
    void makeZooPark(bool ridesEnabled)
    {
        auto result = ScriptedParkBuilder(gameState(), *context, ScriptedParkBuilder::Mode::attach)
                          .loadObject(ScriptedParkBuilder::kDefaultSpecies)
                          .ridesEnabled(ridesEnabled)
                          .finish();
        ASSERT_TRUE(result.success) << result.error;
    }
};

TEST_F(ZooRideGate, HiddenOnlyInZooParkWithRidesOff)
{
    ASSERT_TRUE(loadEverythingPark()) << "could not load EverythingPark.park";
    EXPECT_FALSE(IsZooPark());
    EXPECT_FALSE(Sim::RidesHidden(gameState()));

    makeZooPark(false);
    EXPECT_TRUE(IsZooPark());
    EXPECT_TRUE(Sim::RidesHidden(gameState()));

    makeZooPark(true);
    EXPECT_TRUE(IsZooPark());
    EXPECT_FALSE(Sim::RidesHidden(gameState()));
}
