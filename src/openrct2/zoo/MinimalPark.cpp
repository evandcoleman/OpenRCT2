/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "MinimalPark.h"

#include "../Context.h"
#include "../GameState.h"
#include "../OpenRCT2.h"
#include "../actions/footpath/FootpathPlaceAction.h"
#include "../object/DefaultObjects.h"
#include "../object/ObjectManager.h"
#include "../world/Footpath.h"
#include "../world/Map.h"
#include "../world/tile_element/SurfaceElement.h"
#include "aquarium/HouseResearch.h"

#include <array>
#include <string_view>

namespace OpenRCT2::Zoo
{
    // Everything a blank park needs beyond kMinimumRequiredObjects. All of these ship in
    // OpenRCT2's open objects package or with the zoo; with no graphics none of their images are read.
    // The entertainer costumes give the staff window's entertainer tab someone to hire (M17, D-2712); without RCT2's
    // graphics they have no sprites, and the window hides the tab.
    constexpr std::array<std::string_view, 47> kMinimalParkExtraObjects = {
        kPathSurfaceObject,
        kPathRailingsObject,
        "rct2.peep_names.original",
        "rct2.peep_animations.guest",
        "rct2.peep_animations.handyman",
        "rct2.peep_animations.mechanic",
        "rct2.peep_animations.security",
        "rct2.peep_animations.entertainer_panda",
        "rct2.peep_animations.entertainer_elephant",
        "rct2.peep_animations.entertainer_tiger",
        "rct2.peep_animations.entertainer_astronaut",
        "rct2.peep_animations.entertainer_bandit",
        "rct2.peep_animations.entertainer_gorilla",
        "rct2.peep_animations.entertainer_knight",
        "rct2.peep_animations.entertainer_pirate",
        "rct2.peep_animations.entertainer_roman",
        "rct2.peep_animations.entertainer_sheriff",
        "rct2.peep_animations.entertainer_snowman",
        // The scenery window's zoo tabs and everything in them, so every zoo park offers all of its scenery
        // (M17, D-2713).
        "zoo.scenery_group.plants",
        "zoo.scenery_group.fences",
        "zoo.scenery_group.care",
        "zoo.scenery_small.bush",
        "zoo.scenery_small.rock",
        "zoo.scenery_small.tall_grass",
        "zoo.scenery_small.tree",
        "zoo.scenery_small.enrichment_log",
        "zoo.scenery_small.water_trough",
        "zoo.wall.fence_wood",
        "zoo.wall.fence_gate",
        "zoo.wall.fence_steel",
        "zoo.wall.fence_rope",
        "zoo.wall.fence_stone",
        "zoo.wall.fence_bamboo",
        // M21 (D-3112): the exhibits tab: glass and net walls, perches and the shade rock.
        "zoo.scenery_group.exhibits",
        "zoo.scenery_small.perch_branch",
        "zoo.scenery_small.perch_post",
        "zoo.scenery_small.shade_rock",
        "zoo.wall.glass",
        "zoo.wall.net",
        "zoo.wall.net_door",
        // M23 (D-3315): the encounter hatch and its one-member group.
        "zoo.scenery_group.encounters",
        "zoo.wall.encounter_kiosk",
        // M24 (D-3415): the aquarium and its tank species.
        "zoo.ride.aquarium",
        "zoo.animal.clownfish",
        "zoo.animal.moon_jelly",
        "zoo.animal.giant_pacific_octopus",
        "zoo.animal.blacktip_reef_shark",
    };

    // Construction outside owned land is only free and unrestricted in the editor
    // scene; hold it for the duration of the build and always restore afterwards.
    class ScopedEditorScene
    {
    public:
        ScopedEditorScene()
        {
            gLegacyScene = LegacyScene::scenarioEditor;
        }
        ~ScopedEditorScene()
        {
            gLegacyScene = LegacyScene::playing;
        }
        ScopedEditorScene(const ScopedEditorScene&) = delete;
        ScopedEditorScene& operator=(const ScopedEditorScene&) = delete;
    };

    std::string LoadMinimalParkObjects(IObjectManager& objectManager, std::span<const std::string_view> extra)
    {
        objectManager.UnloadAll();
        auto load = [&](std::string_view id) -> std::string {
            return objectManager.LoadObject(id) == nullptr ? "missing object: " + std::string(id) : std::string{};
        };
        for (auto id : kMinimumRequiredObjects)
        {
            if (auto err = load(id); !err.empty())
                return err;
        }
        for (auto id : kMinimalParkExtraObjects)
        {
            if (auto err = load(id); !err.empty())
                return err;
        }
        // M27 (D-3751): the reptile and bird houses and their display species.
        for (const auto& step : kHouseResearchOrder)
        {
            if (auto err = load(step.house); !err.empty())
                return err;
            for (auto id : step.species)
            {
                if (auto err = load(id); !err.empty())
                    return err;
            }
        }
        for (auto id : extra)
        {
            if (auto err = load(id); !err.empty())
                return err;
        }
        return {};
    }

    static std::vector<TileCoordsXY> PathLine(const MinimalParkOptions& options)
    {
        // Straight east-west line through the middle, clear of the map edge.
        std::vector<TileCoordsXY> tiles;
        const int32_t y = options.mapSize.y / 2;
        for (int32_t i = 0; i < options.pathLength; i++)
            tiles.emplace_back(2 + i, y);
        return tiles;
    }

    static std::string PlacePaths(
        IObjectManager& objectManager, GameState_t& gameState, const std::vector<TileCoordsXY>& tiles)
    {
        const auto surface = objectManager.GetLoadedObjectEntryIndex(kPathSurfaceObject);
        const auto railings = objectManager.GetLoadedObjectEntryIndex(kPathRailingsObject);
        for (const auto& tile : tiles)
        {
            const auto* surfaceElement = MapGetSurfaceElementAt(tile);
            if (surfaceElement == nullptr)
                return "no surface at tile " + std::to_string(tile.x) + "," + std::to_string(tile.y);

            const CoordsXYZ loc{ tile.toCoordsXY(), surfaceElement->getBaseZ() };
            const FootpathSlope flat{ FootpathSlopeType::flat, 0 };
            auto action = GameActions::FootpathPlaceAction(loc, flat, surface, railings);
            // Call Query/Execute directly: GameActions::Execute outside the update loop only
            // enqueues the action for the next tick (same approach as ScenarioPatcher).
            auto query = action.Query(gameState, gameState.park);
            auto result = query.error == GameActions::Status::ok ? action.Execute(gameState, gameState.park) : query;
            if (result.error != GameActions::Status::ok)
                return "footpath placement failed at tile " + std::to_string(tile.x) + "," + std::to_string(tile.y);
        }
        return {};
    }

    static std::string ValidateOptions(const MinimalParkOptions& options)
    {
        constexpr int32_t kMinMapSize = 8;
        if (options.mapSize.x < kMinMapSize || options.mapSize.y < kMinMapSize || options.mapSize.x > kMaximumMapSizeTechnical
            || options.mapSize.y > kMaximumMapSizeTechnical)
            return "map size out of range";
        if (options.pathLength < 0 || options.pathLength > options.mapSize.x - 4)
            return "path length does not fit on the map";
        return {};
    }

    MinimalParkResult CreateMinimalPark(IContext& context, GameState_t& gameState, const MinimalParkOptions& options)
    {
        if (auto err = ValidateOptions(options); !err.empty())
            return { false, err, {} };

        ScopedEditorScene editorScene;
        gameStateInitAll(gameState, options.mapSize);

        auto& objectManager = context.GetObjectManager();
        if (auto err = LoadMinimalParkObjects(objectManager); !err.empty())
            return { false, err, {} };
        context.ResetSubsystems();

        auto tiles = PathLine(options);
        if (auto err = PlacePaths(objectManager, gameState, tiles); !err.empty())
            return { false, err, {} };

        return { true, {}, std::move(tiles) };
    }
} // namespace OpenRCT2::Zoo
