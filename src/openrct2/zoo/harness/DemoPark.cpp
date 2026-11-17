/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "DemoPark.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../actions/GameActionRunner.h"
#include "../../actions/peep/StaffHireNewAction.h"
#include "../../entity/Staff.h"
#include "../../object/ObjectManager.h"
#include "../../world/Map.h"
#include "../ZooState.h"
#include "../enclosure/EnclosureMapView.h"
#include "../entity/Animal.h"
#include "ScriptedParkBuilder.h"

#include <array>
#include <string_view>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::string_view kSpeciesObject = "zoo.animal.capybara";
        constexpr std::string_view kFenceObject = "zoo.wall.fence_wood";
        constexpr std::string_view kStaffAnimationsObject = "rct2.peep_animations.handyman";
        constexpr TileCoordsXY kEnclosureMin{ 10, 14 };
        constexpr TileCoordsXY kEnclosureMax{ 14, 18 };
        constexpr std::array<TileCoordsXY, 3> kAnimalTiles = { { { 11, 15 }, { 13, 16 }, { 12, 17 } } };
        constexpr uint8_t kLandHeight = 14;
    } // namespace

    DemoParkResult CreateDemoPark(IContext& context, GameState_t& gameState)
    {
        // Spawn path (1..2,16) -> entrance (3,16) -> stub (4..8,16) -> path loop (8..16, 12..20) round the enclosure.
        auto built = ScriptedParkBuilder(gameState, context)
                         .map(32, 32)
                         .flatLand(kLandHeight)
                         .ownAll()
                         .unown({ 1, 16 }, { 2, 16 })
                         .parkEntrance({ 3, 16 }, 2)
                         .pathLine({ 1, 16 }, { 2, 16 })
                         .peepSpawn({ 1, 16 }, 0)
                         .pathLine({ 4, 16 }, { 8, 16 })
                         .pathLine({ 8, 12 }, { 16, 12 })
                         .pathLine({ 16, 12 }, { 16, 20 })
                         .pathLine({ 16, 20 }, { 8, 20 })
                         .pathLine({ 8, 20 }, { 8, 12 })
                         .fenceRect(kEnclosureMin, kEnclosureMax, kFenceObject)
                         .entranceFee(0)
                         .openPark()
                         .finish();
        if (!built.success)
            return { false, built.error, 0, 0 };

        auto& objectManager = context.GetObjectManager();
        if (objectManager.LoadObject(kSpeciesObject) == nullptr)
            return { false, "missing object: " + std::string(kSpeciesObject), 0, 0 };
        if (objectManager.LoadObject(kStaffAnimationsObject) == nullptr)
            return { false, "missing object: " + std::string(kStaffAnimationsObject), 0, 0 };
        const auto species = objectManager.GetLoadedObjectEntryIndex(kSpeciesObject);

        const auto enclosure = GetZooState(gameState).enclosures.createForRegion(EnclosureMapView{}, kAnimalTiles[0]);
        if (!enclosure.has_value())
            return { false, "the fenced area is not an enclosure", 0, 0 };

        DemoParkResult result{ true, {}, 0, 0 };
        for (const auto& tile : kAnimalTiles)
        {
            const auto centre = tile.toCoordsXY().toTileCentre();
            if (Animal::create(gameState, { centre, TileElementHeight(centre) }, species, *enclosure) != nullptr)
                result.animals++;
        }

        // Stand-in keeper: the zookeeper staff type is not in the engine yet, so hire a handyman.
        const auto costume = objectManager.GetLoadedObjectEntryIndex(kStaffAnimationsObject);
        GameActions::StaffHireNewAction hire(true, StaffType::handyman, costume, 0);
        auto hired = GameActions::ExecuteNested(&hire, gameState);
        if (hired.error == GameActions::Status::ok)
            result.staff++;
        return result;
    }
} // namespace OpenRCT2::Zoo
