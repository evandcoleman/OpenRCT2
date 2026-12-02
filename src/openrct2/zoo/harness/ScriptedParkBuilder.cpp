/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ScriptedParkBuilder.h"

#include "../../Context.h"
#include "../../Game.h"
#include "../../GameState.h"
#include "../../OpenRCT2.h"
#include "../../actions/GameActionRunner.h"
#include "../../actions/footpath/FootpathAdditionPlaceAction.h"
#include "../../actions/footpath/FootpathPlaceAction.h"
#include "../../actions/general/ScenarioSetSettingAction.h"
#include "../../actions/park/LandSetRightsAction.h"
#include "../../actions/park/ParkEntrancePlaceAction.h"
#include "../../actions/park/ParkMarketingAction.h"
#include "../../actions/park/ParkSetEntranceFeeAction.h"
#include "../../actions/park/ParkSetParameterAction.h"
#include "../../actions/park/ParkSetResearchFundingAction.h"
#include "../../actions/peep/PeepSpawnPlaceAction.h"
#include "../../actions/peep/StaffHireNewAction.h"
#include "../../actions/scenery/LargeSceneryPlaceAction.h"
#include "../../actions/scenery/SmallSceneryPlaceAction.h"
#include "../../actions/scenery/WallPlaceAction.h"
#include "../../actions/scenery/WallRemoveAction.h"
#include "../../actions/terraform/LandSetHeightAction.h"
#include "../../actions/terraform/SurfaceSetStyleAction.h"
#include "../../actions/terraform/WaterSetHeightAction.h"
#include "../../core/EnumUtils.hpp"
#include "../../entity/EntityList.h"
#include "../../interface/Viewport.h"
#include "../../management/Research.h"
#include "../../object/Object.h"
#include "../../object/ObjectEntryManager.h"
#include "../../object/ObjectLimits.h"
#include "../../object/LargeSceneryEntry.h"
#include "../../object/LargeSceneryObject.h"
#include "../../object/SceneryGroupEntry.h"
#include "../../object/SceneryGroupObject.h"
#include "../../object/SmallSceneryObject.h"
#include "../../object/ObjectManager.h"
#include "../../ride/Ride.h"
#include "../../ride/RideData.h"
#include "../../object/WallObject.h"
#include "../../object/WallSceneryEntry.h"
#include "../../scenario/Scenario.h"
#include "../../scenario/ScenarioCategory.h"
#include "../../scenario/ScenarioObjective.h"
#include "../../world/Footpath.h"
#include "../../world/Map.h"
#include "../../world/Scenery.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"
#include "../../world/tile_element/SmallSceneryElement.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../MinimalPark.h"
#include "../ZooState.h"
#include "../actions/AnimalPlaceAction.h"
#include "../actions/AnimalSellAction.h"
#include "../care/Care.h"
#include "../care/WaterSupply.h"
#include "../entity/Animal.h"
#include "../entity/Dung.h"
#include "../aquarium/AquariumRide.h"
#include "../research/AnimalResearch.h"
#include "../research/HouseResearchGate.h"
#include "../welfare/Habitat.h"

#include <algorithm>
#include <array>
#include <vector>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::string_view kParkEntranceObject = "rct2.park_entrance.pkent1";
        constexpr std::string_view kOpaqueFenceObject = "rct2.scenery_wall.wfw1";
        constexpr std::array<std::string_view, 5> kBuilderObjects = {
            kParkEntranceObject,
            ScriptedParkBuilder::kDefaultFenceObject,
            kOpaqueFenceObject,
            "zoo.peep_animations.zookeeper",
            "zoo.peep_animations.vet",
        };

        std::string TileName(const TileCoordsXY& tile)
        {
            return std::to_string(tile.x) + "," + std::to_string(tile.y);
        }

        // GameActions::Execute only enqueues top-level actions issued outside the game
        // update (it assumes they came from the UI). The builder plays the role of the
        // update loop, so it marks itself as such for the duration of one action.
        class ScopedInUpdateCode
        {
        public:
            ScopedInUpdateCode()
                : _previous(gInUpdateCode)
            {
                gInUpdateCode = true;
            }
            ~ScopedInUpdateCode()
            {
                gInUpdateCode = _previous;
            }
            ScopedInUpdateCode(const ScopedInUpdateCode&) = delete;
            ScopedInUpdateCode& operator=(const ScopedInUpdateCode&) = delete;

        private:
            bool _previous;
        };

        bool HasPath(const TileCoordsXY& tile)
        {
            for (auto* el : TileElementsView<PathElement>(tile))
            {
                if (el != nullptr)
                    return true;
            }
            return false;
        }

        // gameStateInitAll leaves the previous park's saved state that it does not overwrite: older months of
        // finances, ride-rating progress, weather, research, the saved view, the scenario's file name. Reset it
        // to what a fresh process holds, so a built park never depends on what ran before it (D-1714).
        void ResetPreviousParkState(GameState_t& gameState)
        {
            gameState.park = {};
            gameState.scenarioOptions = {};
            gameState.pluginStorage.clear();
            gameState.weatherCurrent = {};
            gameState.weatherNext = {};
            gameState.weatherUpdateTimer = 0;
            gameState.scenarioCompanyValueRecord = 0;
            gameState.editorStep = {};
            gameState.scenarioFileName.clear();
            gameState.rideRatingUpdateStates = {};
            gameState.peepSpawns.clear();
            gameState.grassSceneryTileLoopPosition = 0;
            gameState.widePathTileLoopPosition = {};
            gameState.researchFundingLevel = 0;
            gameState.researchPriorities = 0;
            gameState.researchProgress = 0;
            gameState.researchProgressStage = RESEARCH_STAGE_INITIAL_RESEARCH;
            gameState.researchExpectedMonth = 0;
            gameState.researchExpectedDay = 0;
            gameState.researchLastItem = std::nullopt;
            gameState.researchNextItem = std::nullopt;
            gameState.researchItemsUninvented.clear();
            gameState.researchItemsInvented.clear();
            gameState.researchUncompletedCategories = 0;
            gameState.savedView = {};
            gameState.savedViewRotation = 0;
            gameState.savedViewZoom = {};
            gameState.lastEntranceStyle = 0;
        }
    } // namespace

    ScriptedParkBuilder::ScriptedParkBuilder(GameState_t& gameState, IContext& context, Mode mode)
        : _gameState(gameState)
        , _context(context)
        , _mode(mode)
    {
        if (_mode == Mode::build)
            gLegacyScene = LegacyScene::scenarioEditor;
    }

    ScriptedParkBuilder::~ScriptedParkBuilder()
    {
        if (_mode == Mode::build)
            gLegacyScene = LegacyScene::playing;
    }

    bool ScriptedParkBuilder::canContinue() const
    {
        return _error.empty() && !_finished;
    }

    void ScriptedParkBuilder::fail(std::string message)
    {
        if (_error.empty())
            _error = std::move(message);
    }

    bool ScriptedParkBuilder::execute(const GameActions::GameAction& action, std::string_view what)
    {
        ScopedInUpdateCode inUpdate;
        auto result = GameActions::Execute(&action, _gameState);
        if (result.error == GameActions::Status::ok)
            return true;
        fail(std::string(what) + " failed: " + result.getErrorTitle() + " / " + result.getErrorMessage());
        return false;
    }

    int32_t ScriptedParkBuilder::surfaceZ(const TileCoordsXY& tile)
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        if (surface == nullptr)
        {
            fail("no surface at tile " + TileName(tile));
            return 0;
        }
        return surface->getBaseZ();
    }

    ScriptedParkBuilder& ScriptedParkBuilder::map(int32_t width, int32_t height)
    {
        if (!canContinue())
            return *this;
        if (_mode == Mode::attach)
        {
            fail("map() would reset the attached park");
            return *this;
        }
        constexpr int32_t kMinMapSize = 8;
        if (width < kMinMapSize || height < kMinMapSize || width > kMaximumMapSizeTechnical
            || height > kMaximumMapSizeTechnical)
        {
            fail("map size out of range");
            return *this;
        }
        // Includes research progress: a game that ran out of research ("finished all", funding forced to none)
        // would otherwise leak into this one (D-803).
        ResetPreviousParkState(_gameState);
        gameStateInitAll(_gameState, { width, height });
        std::vector<std::string_view> objects(kBuilderObjects.begin(), kBuilderObjects.end());
        objects.insert(objects.end(), kSpeciesObjects.begin(), kSpeciesObjects.end());
        if (auto err = LoadMinimalParkObjects(_context.GetObjectManager(), objects); !err.empty())
        {
            fail(err);
            return *this;
        }
        _context.ResetSubsystems();
        // Park::Initialise starts every new map with noMoney set (the editor default).
        execute(GameActions::ScenarioSetSettingAction(GameActions::ScenarioSetSetting::noMoney, 0), "enable money");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::flatLand(uint8_t landHeight)
    {
        const auto size = _gameState.mapSize;
        for (int32_t y = 1; y < size.y - 1 && canContinue(); y++)
        {
            for (int32_t x = 1; x < size.x - 1 && canContinue(); x++)
            {
                const TileCoordsXY tile{ x, y };
                const auto* surface = MapGetSurfaceElementAt(tile);
                if (surface == nullptr)
                {
                    fail("no surface at tile " + TileName(tile));
                    break;
                }
                if (surface->baseHeight == landHeight && surface->getSlope() == 0)
                    continue;
                execute(GameActions::LandSetHeightAction(tile.toCoordsXY(), landHeight, 0), "flatten " + TileName(tile));
            }
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::terrain(const Layout::TerrainGrid& grid)
    {
        if (!canContinue())
            return *this;
        const auto size = _gameState.mapSize;
        if (grid.height.width != size.x || grid.height.height != size.y)
        {
            fail(
                "terrain grid is " + std::to_string(grid.height.width) + "x" + std::to_string(grid.height.height)
                + " but the map is " + std::to_string(size.x) + "x" + std::to_string(size.y));
            return *this;
        }
        for (int32_t y = 1; y < size.y - 1 && canContinue(); y++)
        {
            for (int32_t x = 1; x < size.x - 1 && canContinue(); x++)
            {
                const TileCoordsXY tile{ x, y };
                const auto* surface = MapGetSurfaceElementAt(tile);
                if (surface == nullptr)
                {
                    fail("no surface at tile " + TileName(tile));
                    break;
                }
                const auto landHeight = grid.height.at(tile);
                const auto slope = grid.slopeAt(tile);
                if (surface->baseHeight == landHeight && surface->getSlope() == slope)
                    continue;
                execute(GameActions::LandSetHeightAction(tile.toCoordsXY(), landHeight, slope), "terrain at " + TileName(tile));
            }
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::water(const TileCoordsXY& tile, uint8_t level)
    {
        if (!canContinue())
            return *this;
        const auto* surface = MapGetSurfaceElementAt(tile);
        if (surface == nullptr)
        {
            fail("no surface at tile " + TileName(tile));
            return *this;
        }
        if (surface->baseHeight >= level)
            return *this;
        execute(GameActions::WaterSetHeightAction(tile.toCoordsXY(), level), "water at " + TileName(tile));
        return *this;
    }

    bool ScriptedParkBuilder::failed() const
    {
        return !_error.empty();
    }

    ScriptedParkBuilder& ScriptedParkBuilder::ownAll()
    {
        if (!canContinue())
            return *this;
        const auto size = _gameState.mapSize;
        const MapRange range{ kCoordsXYStep, kCoordsXYStep, (size.x - 2) * kCoordsXYStep, (size.y - 2) * kCoordsXYStep };
        execute(
            GameActions::LandSetRightsAction(
                range, GameActions::LandSetRightSetting::setOwnershipWithChecks, OwnershipFlags{ OwnershipFlag::landOwned }),
            "own land");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::unown(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        if (!canContinue())
            return *this;
        const MapRange range{ std::min(from.x, to.x) * kCoordsXYStep, std::min(from.y, to.y) * kCoordsXYStep,
                              std::max(from.x, to.x) * kCoordsXYStep, std::max(from.y, to.y) * kCoordsXYStep };
        execute(GameActions::LandSetRightsAction(range, GameActions::LandSetRightSetting::unownLand), "unown land");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::parkEntrance(const TileCoordsXY& tile, Direction direction)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        execute(
            GameActions::ParkEntrancePlaceAction(
                { tile.toCoordsXY(), z, direction }, objectManager.GetLoadedObjectEntryIndex(kPathSurfaceObject),
                objectManager.GetLoadedObjectEntryIndex(kParkEntranceObject), false),
            "park entrance at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::peepSpawn(const TileCoordsXY& tile, Direction direction)
    {
        if (!canContinue())
            return *this;
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        // A path on the map border outside the park gets a spawn automatically, and the
        // action toggles: placing on a tile that has one removes it. Clear it first so the
        // result is exactly one spawn here, facing `direction`.
        const GameActions::PeepSpawnPlaceAction place({ tile.toCoordsXY(), z, direction });
        const auto hasSpawn = [&] {
            return std::any_of(_gameState.peepSpawns.begin(), _gameState.peepSpawns.end(), [&](const PeepSpawn& spawn) {
                return TileCoordsXY(spawn) == tile;
            });
        };
        if (hasSpawn())
            execute(place, "clear peep spawn at " + TileName(tile));
        if (canContinue())
            execute(place, "peep spawn at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::pathLine(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        return layPath(from, to, kPathSurfaceObject);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::queueLine(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        return layPath(from, to, kQueueSurfaceObject);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::bridgeLine(const TileCoordsXY& from, const TileCoordsXY& to, uint8_t deckHeight)
    {
        if (!canContinue())
            return *this;
        if (from.x != to.x && from.y != to.y)
        {
            fail("bridgeLine must be straight: " + TileName(from) + " -> " + TileName(to));
            return *this;
        }
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(kPathSurfaceObject) == nullptr)
        {
            fail("missing object: " + std::string(kPathSurfaceObject));
            return *this;
        }
        const auto surfaceIndex = objectManager.GetLoadedObjectEntryIndex(kPathSurfaceObject);
        const auto railingsIndex = objectManager.GetLoadedObjectEntryIndex(kPathRailingsObject);
        const TileCoordsXY step{ (to.x > from.x) - (to.x < from.x), (to.y > from.y) - (to.y < from.y) };
        const auto length = std::max(std::abs(to.x - from.x), std::abs(to.y - from.y));
        for (int32_t i = 0; i <= length && canContinue(); i++)
        {
            const TileCoordsXY tile{ from.x + step.x * i, from.y + step.y * i };
            execute(
                GameActions::FootpathPlaceAction(
                    { tile.toCoordsXY(), deckHeight * kCoordsZStep }, FootpathSlope{ FootpathSlopeType::flat, 0 }, surfaceIndex,
                    railingsIndex, kInvalidDirection, PathConstructFlags{}),
                "bridge at " + TileName(tile));
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::layPath(
        const TileCoordsXY& from, const TileCoordsXY& to, std::string_view surfaceObject)
    {
        if (!canContinue())
            return *this;
        if (from.x != to.x && from.y != to.y)
        {
            fail("pathLine must be straight: " + TileName(from) + " -> " + TileName(to));
            return *this;
        }
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(surfaceObject) == nullptr)
        {
            fail("missing object: " + std::string(surfaceObject));
            return *this;
        }
        const auto surfaceIndex = objectManager.GetLoadedObjectEntryIndex(surfaceObject);
        const auto railingsIndex = objectManager.GetLoadedObjectEntryIndex(kPathRailingsObject);
        const TileCoordsXY step{ (to.x > from.x) - (to.x < from.x), (to.y > from.y) - (to.y < from.y) };
        const auto length = std::max(std::abs(to.x - from.x), std::abs(to.y - from.y));

        // M25 (D-3707): check the whole run against the ground first, so a refused run lays nothing.
        struct Placement
        {
            TileCoordsXY tile;
            FootpathPlacementResult onTerrain;
        };
        std::vector<Placement> placements;
        for (int32_t i = 0; i <= length; i++)
        {
            const TileCoordsXY tile{ from.x + step.x * i, from.y + step.y * i };
            if (!MapIsLocationValid(tile.toCoordsXY()))
            {
                fail("path tile off map: " + TileName(tile));
                return *this;
            }
            if (HasPath(tile))
                continue;
            const auto onTerrain = FootpathGetOnTerrainPlacement(tile);
            if (onTerrain.baseZ <= 0)
            {
                fail("no surface at tile " + TileName(tile));
                return *this;
            }
            if (onTerrain.slope.type != FootpathSlopeType::flat && onTerrain.slope.type != FootpathSlopeType::sloped)
            {
                fail("path on uneven ground at " + TileName(tile) + " (a corner or valley slope)");
                return *this;
            }
            // A sloped piece joins its neighbours along the slope only.
            const bool isRunAlongX = step.x != 0;
            const bool isSlopeAlongX = (onTerrain.slope.direction & 1) == 0;
            if (onTerrain.slope.type == FootpathSlopeType::sloped && length > 0 && isRunAlongX != isSlopeAlongX)
            {
                fail("path crosses a slope sideways at " + TileName(tile));
                return *this;
            }
            placements.push_back({ tile, onTerrain });
        }
        for (const auto& placement : placements)
        {
            if (!canContinue())
                break;
            execute(
                GameActions::FootpathPlaceAction(
                    { placement.tile.toCoordsXY(), placement.onTerrain.baseZ }, placement.onTerrain.slope, surfaceIndex,
                    railingsIndex, kInvalidDirection,
                    surfaceObject == kQueueSurfaceObject ? PathConstructFlag::IsQueue : PathConstructFlags{}),
                "path at " + TileName(placement.tile));
        }
        return *this;
    }

    // The wall tool's auto height: WallPlaceAction takes the tile's surface, lifted one land step on a ridge edge (M25,
    // D-3713). A fixed z would put the wall under the ground on a ridge.
    constexpr int32_t kAutoWallHeight = 0;

    int32_t ScriptedParkBuilder::wallZ(const TileCoordsXY& tile, Direction edge)
    {
        const auto* element = MapGetFirstElementAt(tile.toCoordsXY());
        if (element != nullptr)
        {
            do
            {
                if (element->getType() == TileElementType::wall && element->getDirection() == edge && !element->isGhost())
                    return element->getBaseZ();
            } while (!(element++)->isLastForTile());
        }
        return surfaceZ(tile);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::fence(
        const TileCoordsXY& tile, Direction edge, std::string_view wallObject, std::optional<std::array<uint8_t, 3>> colours)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(wallObject) == nullptr)
        {
            fail("missing object: " + std::string(wallObject));
            return *this;
        }
        const auto wallIndex = objectManager.GetLoadedObjectEntryIndex(wallObject);
        // The wall's default colour (M10, D-2009), so a recolourable fence keeps its look; black for any other wall.
        const auto* wallEntry = OpenRCT2::ObjectEntryManager::GetObjectEntry<WallSceneryEntry>(wallIndex);
        const auto primary = colours.has_value()
            ? static_cast<Drawing::Colour>((*colours)[0])
            : (wallEntry != nullptr ? wallEntry->defaultPrimaryColour.value_or(Drawing::Colour::black) : Drawing::Colour::black);
        const auto secondary = colours.has_value() ? static_cast<Drawing::Colour>((*colours)[1]) : Drawing::Colour::black;
        const auto tertiary = colours.has_value() ? static_cast<Drawing::Colour>((*colours)[2]) : Drawing::Colour::black;
        execute(
            GameActions::WallPlaceAction(wallIndex, { tile.toCoordsXY(), kAutoWallHeight }, edge, primary, secondary, tertiary),
            "fence at " + TileName(tile) + " edge " + std::to_string(edge));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::removeFence(const TileCoordsXY& tile, Direction edge)
    {
        if (!canContinue())
            return *this;
        const auto z = wallZ(tile, edge);
        if (!canContinue())
            return *this;
        execute(
            GameActions::WallRemoveAction({ tile.toCoordsXY(), z, edge }),
            "remove fence at " + TileName(tile) + " edge " + std::to_string(edge));
        return *this;
    }

    bool ScriptedParkBuilder::sceneryNeedsFlatGround(std::string_view sceneryObject)
    {
        if (!canContinue())
            return false;
        auto* object = dynamic_cast<SmallSceneryObject*>(_context.GetObjectManager().LoadObject(sceneryObject));
        if (object == nullptr)
        {
            fail("not a small scenery object: " + std::string(sceneryObject));
            return false;
        }
        return static_cast<const SmallSceneryEntry*>(object->GetLegacyData())->flags.has(SmallSceneryFlag::requiresFlatSurface);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::scenery(const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction)
    {
        return placeScenery(tile, sceneryObject, direction, 0, false);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::sceneryOnGround(
        const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction, uint8_t quadrant)
    {
        return placeScenery(tile, sceneryObject, direction, quadrant, true);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::placeScenery(
        const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction, uint8_t quadrant, bool isOnGround)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        auto* loaded = objectManager.LoadObject(sceneryObject);
        if (loaded == nullptr)
        {
            fail("missing object: " + std::string(sceneryObject));
            return *this;
        }
        const auto z = isOnGround ? 0 : surfaceZ(tile);
        if (!canContinue())
            return *this;
        const auto index = objectManager.GetLoadedObjectEntryIndex(sceneryObject);
        // A full-tile object has no quadrant to stand in; leave it 0 as it always was.
        const auto* entry = dynamic_cast<SmallSceneryObject*>(loaded) != nullptr
            ? static_cast<const SmallSceneryEntry*>(loaded->GetLegacyData())
            : nullptr;
        const uint8_t placedQuadrant = entry != nullptr && entry->flags.has(SmallSceneryFlag::occupiesFullTile) ? 0 : quadrant;
        execute(
            GameActions::SmallSceneryPlaceAction(
                { tile.toCoordsXY(), z, direction }, placedQuadrant, index, Drawing::Colour::black, Drawing::Colour::black,
                Drawing::Colour::black),
            std::string(sceneryObject) + " at " + TileName(tile));
        return *this;
    }

    std::vector<TileCoordsXY> ScriptedParkBuilder::largeSceneryTiles(std::string_view sceneryObject)
    {
        if (!canContinue())
            return {};
        auto* object = dynamic_cast<LargeSceneryObject*>(_context.GetObjectManager().LoadObject(sceneryObject));
        if (object == nullptr)
        {
            fail("not a large scenery object: " + std::string(sceneryObject));
            return {};
        }
        std::vector<TileCoordsXY> tiles;
        for (const auto& tile : static_cast<const LargeSceneryEntry*>(object->GetLegacyData())->tiles)
            tiles.emplace_back(tile.offset.x / kCoordsXYStep, tile.offset.y / kCoordsXYStep);
        return tiles;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::largeScenery(
        const TileCoordsXY& tile, std::string_view sceneryObject, Direction direction,
        std::optional<std::array<uint8_t, 3>> colours)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (dynamic_cast<LargeSceneryObject*>(objectManager.LoadObject(sceneryObject)) == nullptr)
        {
            fail("not a large scenery object: " + std::string(sceneryObject));
            return *this;
        }
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        // Neutral stone colours, for the pieces that take a remap colour, unless the layout names its own.
        const auto primary = colours.has_value() ? static_cast<Drawing::Colour>((*colours)[0]) : Drawing::Colour::white;
        const auto secondary = colours.has_value() ? static_cast<Drawing::Colour>((*colours)[1]) : Drawing::Colour::grey;
        const auto tertiary = colours.has_value() ? static_cast<Drawing::Colour>((*colours)[2]) : Drawing::Colour::white;
        execute(
            GameActions::LargeSceneryPlaceAction(
                { tile.toCoordsXY(), z, direction }, objectManager.GetLoadedObjectEntryIndex(sceneryObject), primary, secondary,
                tertiary),
            std::string(sceneryObject) + " at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::pathAddition(const TileCoordsXY& tile, std::string_view additionObject)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(additionObject) == nullptr)
        {
            fail("missing object: " + std::string(additionObject));
            return *this;
        }
        const PathElement* path = nullptr;
        for (const auto* el : TileElementsView<PathElement>(tile))
        {
            path = el;
            break;
        }
        if (path == nullptr)
        {
            fail("no path for " + std::string(additionObject) + " at " + TileName(tile));
            return *this;
        }
        execute(
            GameActions::FootpathAdditionPlaceAction(
                { tile.toCoordsXY(), path->getBaseZ() }, objectManager.GetLoadedObjectEntryIndex(additionObject)),
            std::string(additionObject) + " at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::surface(
        const TileCoordsXY& from, const TileCoordsXY& to, std::string_view surfaceObject)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(surfaceObject) == nullptr)
        {
            fail("missing object: " + std::string(surfaceObject));
            return *this;
        }
        const MapRange range{ std::min(from.x, to.x) * kCoordsXYStep, std::min(from.y, to.y) * kCoordsXYStep,
                              std::max(from.x, to.x) * kCoordsXYStep, std::max(from.y, to.y) * kCoordsXYStep };
        execute(
            GameActions::SurfaceSetStyleAction(
                range, objectManager.GetLoadedObjectEntryIndex(surfaceObject), kObjectEntryIndexNull, Drawing::Colour::black,
                Drawing::Colour::black),
            std::string(surfaceObject) + " from " + TileName(from) + " to " + TileName(to));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::pond(const TileCoordsXY& tile)
    {
        return pool(tile, 1);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::pool(const TileCoordsXY& tile, uint8_t depthSteps)
    {
        if (!canContinue())
            return *this;
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        // Dug land steps into the ground and filled to the old surface, so the water lies level with the pen
        // around it instead of standing a step above it (M17). Lowering the land removes any wall on the tile.
        trench(tile, depthSteps);
        if (!canContinue())
            return *this;
        const auto waterHeight = static_cast<uint8_t>(z / kCoordsZStep);
        execute(GameActions::WaterSetHeightAction(tile.toCoordsXY(), waterHeight), "pond at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::trench(const TileCoordsXY& tile, uint8_t depthSteps)
    {
        if (!canContinue())
            return *this;
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        constexpr int32_t kLandStepZ = 2 * kCoordsZStep;
        const auto bedHeight = static_cast<uint8_t>((z - depthSteps * kLandStepZ) / kCoordsZStep);
        execute(GameActions::LandSetHeightAction(tile.toCoordsXY(), bedHeight, 0), "pond bed at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::fenceRect(
        const TileCoordsXY& from, const TileCoordsXY& to, std::string_view wallObject)
    {
        const TileCoordsXY lo{ std::min(from.x, to.x), std::min(from.y, to.y) };
        const TileCoordsXY hi{ std::max(from.x, to.x), std::max(from.y, to.y) };
        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        for (int32_t y = lo.y; y <= hi.y; y++)
        {
            fence({ lo.x, y }, 0, wallObject);
            fence({ hi.x, y }, 2, wallObject);
        }
        for (int32_t x = lo.x; x <= hi.x; x++)
        {
            fence({ x, lo.y }, 3, wallObject);
            fence({ x, hi.y }, 1, wallObject);
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::exhibitRect(
        const TileCoordsXY& from, const TileCoordsXY& to, std::string_view fenceObject, std::string_view glassObject,
        Direction glassSide)
    {
        const TileCoordsXY lo{ std::min(from.x, to.x), std::min(from.y, to.y) };
        const TileCoordsXY hi{ std::max(from.x, to.x), std::max(from.y, to.y) };
        const auto wallFor = [&](Direction edge) { return edge == glassSide ? glassObject : fenceObject; };
        // Direction: 0 = -x, 1 = +y, 2 = +x, 3 = -y.
        for (int32_t y = lo.y; y <= hi.y; y++)
        {
            fence({ lo.x, y }, 0, wallFor(0));
            fence({ hi.x, y }, 2, wallFor(2));
        }
        for (int32_t x = lo.x; x <= hi.x; x++)
        {
            fence({ x, lo.y }, 3, wallFor(3));
            fence({ x, hi.y }, 1, wallFor(1));
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::entranceFee(money64 fee)
    {
        // Zoos charge at the gate (D-118): switch the park to pay-for-entry, then set the fee.
        constexpr uint32_t kChargeForEntryOnly = 1;
        if (canContinue())
            execute(
                GameActions::ScenarioSetSettingAction(GameActions::ScenarioSetSetting::parkChargeMethod, kChargeForEntryOnly),
                "charge method");
        if (canContinue())
            execute(GameActions::ParkSetEntranceFeeAction(fee), "entrance fee");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::openPark()
    {
        if (canContinue())
            execute(GameActions::ParkSetParameterAction(GameActions::ParkParameter::open), "open park");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animal(
        const TileCoordsXY& tile, std::string_view species, std::optional<AnimalSex> sex)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(species) == nullptr)
        {
            fail("missing object: " + std::string(species));
            return *this;
        }
        execute(
            AnimalPlaceAction(
                tile.toCoordsXY(), objectManager.GetLoadedObjectEntryIndex(species),
                sex ? static_cast<uint8_t>(*sex) : AnimalPlaceAction::kAutoSex),
            std::string(species) + " at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::zookeeper()
    {
        if (canContinue())
            execute(
                GameActions::StaffHireNewAction(true, StaffType::zookeeper, kObjectEntryIndexNull, 0), "hire zookeeper");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::vet()
    {
        if (canContinue())
            execute(GameActions::StaffHireNewAction(true, StaffType::vet, kObjectEntryIndexNull, 0), "hire vet");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::mechanic()
    {
        if (canContinue())
            execute(GameActions::StaffHireNewAction(true, StaffType::mechanic, kObjectEntryIndexNull, 0), "hire mechanic");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::researchAnimals(
        std::span<const std::string_view> invented, std::span<const std::string_view> uninvented)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        const auto place = [&](std::string_view id, bool researched) {
            if (objectManager.LoadObject(id) == nullptr)
            {
                fail("missing object: " + std::string(id));
                return;
            }
            const auto item = AnimalResearchItem(objectManager.GetLoadedObjectEntryIndex(id));
            std::erase(_gameState.researchItemsInvented, item);
            std::erase(_gameState.researchItemsUninvented, item);
            (researched ? _gameState.researchItemsInvented : _gameState.researchItemsUninvented).push_back(item);
        };
        for (auto id : invented)
            place(id, true);
        for (auto id : uninvented)
            place(id, false);
        _gameState.researchPriorities |= EnumToFlag(ResearchCategory::module);
        ResearchUpdateUncompletedTypes();
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::unloadSpecies(std::span<const std::string_view> species)
    {
        if (!canContinue() || species.empty())
            return *this;
        if (_mode == Mode::attach)
        {
            fail("unloadSpecies() would change the attached park's objects");
            return *this;
        }
        auto& objectManager = _context.GetObjectManager();
        std::vector<ObjectEntryDescriptor> unloaded;
        for (auto id : species)
        {
            const auto index = objectManager.GetLoadedObjectEntryIndex(id);
            if (index == kObjectEntryIndexNull)
                continue;
            for (const auto* animal : EntityList<Animal>())
            {
                if (animal->speciesIndex == index)
                {
                    fail("cannot unload a species with animals in the park: " + std::string(id));
                    return *this;
                }
            }
            const auto item = AnimalResearchItem(index);
            std::erase(_gameState.researchItemsInvented, item);
            std::erase(_gameState.researchItemsUninvented, item);
            unloaded.emplace_back(id);
        }
        objectManager.UnloadObjects(unloaded);
        ResearchUpdateUncompletedTypes();
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::researchFunding(uint8_t level)
    {
        if (canContinue())
            execute(
                GameActions::ParkSetResearchFundingAction(_gameState.researchPriorities, level), "set research funding");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::scenarioInfo(
        std::string_view name, std::string_view details, Scenario::Category category)
    {
        if (!canContinue())
            return *this;
        if (name.size() > kScenarioNameMaxLength || details.size() > kScenarioDetailsNameMaxLength)
        {
            fail("scenario name or details too long: " + std::string(name));
            return *this;
        }
        _gameState.scenarioOptions.name = name;
        _gameState.scenarioOptions.details = details;
        _gameState.scenarioOptions.category = category;
        _gameState.park.name = name;
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::objective(const Scenario::Objective& objective)
    {
        if (canContinue())
            _gameState.scenarioOptions.objective = objective;
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::finances(money64 cash, money64 loan, money64 maxLoan)
    {
        using GameActions::ScenarioSetSetting;
        using GameActions::ScenarioSetSettingAction;
        if (canContinue())
            execute(ScenarioSetSettingAction(ScenarioSetSetting::maximumLoanSize, static_cast<uint32_t>(maxLoan)), "loan limit");
        if (canContinue())
            execute(ScenarioSetSettingAction(ScenarioSetSetting::initialLoan, static_cast<uint32_t>(loan)), "loan");
        if (canContinue())
            execute(ScenarioSetSettingAction(ScenarioSetSetting::initialCash, static_cast<uint32_t>(cash)), "cash");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::marketing(int32_t type, int32_t item, int32_t weeks)
    {
        if (!canContinue())
            return *this;
        // Building runs in the scenario editor, where every action is free; a campaign is paid for as in play, so a park
        // that cannot afford it refuses it.
        const auto scene = gLegacyScene;
        gLegacyScene = LegacyScene::playing;
        execute(GameActions::ParkMarketingAction(type, item, weeks), "marketing campaign " + std::to_string(type));
        gLegacyScene = scene;
        return *this;
    }

    std::optional<RideId> ScriptedParkBuilder::builtRide(size_t index) const
    {
        if (index >= _rides.size())
            return std::nullopt;
        return _rides[index];
    }

    ScriptedParkBuilder& ScriptedParkBuilder::dung(const TileCoordsXY& tile, std::string_view species)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        if (objectManager.LoadObject(species) == nullptr)
        {
            fail("missing object: " + std::string(species));
            return *this;
        }
        const auto centre = tile.toCoordsXY().toTileCentre();
        const CoordsXYZ position{ centre, surfaceZ(tile) };
        if (Dung::create(_gameState, position, objectManager.GetLoadedObjectEntryIndex(species), _gameState.currentTicks)
            == nullptr)
            fail("no room for dung at " + TileName(tile));
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animalCondition(const AnimalNeeds& needs)
    {
        if (!canContinue())
            return *this;
        const auto welfare = ComputeWelfare(needs).welfare;
        for (auto* animal : EntityList<Animal>())
        {
            animal->fullness = needs.food;
            animal->thirst = needs.water;
            animal->space = needs.space;
            animal->enrichment = needs.enrichment;
            animal->health = needs.health;
            animal->habitat = needs.habitat;
            animal->social = needs.social;
            animal->welfare = welfare;
        }
        return *this;
    }

    std::vector<EntityId> ScriptedParkBuilder::animalIds() const
    {
        std::vector<EntityId> ids;
        for (auto* animal : EntityList<Animal>())
            ids.push_back(animal->id);
        std::sort(ids.begin(), ids.end(), [](EntityId a, EntityId b) { return a.ToUnderlying() < b.ToUnderlying(); });
        return ids;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animalHealth(std::span<const EntityId> animals, uint8_t health)
    {
        if (!canContinue())
            return *this;
        for (const auto id : animals)
            if (auto* animal = _gameState.entities.tryGetEntity<Animal>(id))
            {
                animal->health = health;
                animal->welfare = ComputeWelfare(animal->needs()).welfare;
            }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animalIllness(std::span<const EntityId> animals, uint32_t ill)
    {
        if (!canContinue())
            return *this;
        std::vector<EntityId> ordered(animals.begin(), animals.end());
        std::sort(ordered.begin(), ordered.end(), [](EntityId a, EntityId b) { return a.ToUnderlying() < b.ToUnderlying(); });
        for (size_t i = 0; i < ordered.size() && i < ill; i++)
            if (auto* animal = _gameState.entities.tryGetEntity<Animal>(ordered[i]))
            {
                animal->condition = AnimalCondition::ill;
                animal->conditionDays = 0;
            }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animalNeeds(std::span<const EntityId> animals, const AnimalNeedsPatch& needs)
    {
        if (!canContinue())
            return *this;
        for (const auto id : animals)
            if (auto* animal = _gameState.entities.tryGetEntity<Animal>(id))
            {
                animal->fullness = needs.food.value_or(animal->fullness);
                animal->thirst = needs.water.value_or(animal->thirst);
                animal->space = needs.space.value_or(animal->space);
                animal->enrichment = needs.enrichment.value_or(animal->enrichment);
                animal->habitat = needs.habitat.value_or(animal->habitat);
                animal->social = needs.social.value_or(animal->social);
                animal->welfare = ComputeWelfare(animal->needs()).welfare;
            }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::sellAnimal(EntityId animal)
    {
        if (canContinue())
            execute(AnimalSellAction(animal), "sell an animal");
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::animalCare(
        std::string_view species, uint32_t count, AnimalCondition condition)
    {
        if (!canContinue())
            return *this;
        const auto index = _context.GetObjectManager().GetLoadedObjectEntryIndex(species);
        std::vector<Animal*> well;
        for (auto* animal : EntityList<Animal>())
        {
            if (index != kObjectEntryIndexNull && animal->speciesIndex == index && animal->condition == AnimalCondition::none)
                well.push_back(animal);
        }
        if (well.size() < count)
        {
            fail("fewer than " + std::to_string(count) + " animals without a condition: " + std::string(species));
            return *this;
        }
        std::sort(well.begin(), well.end(), [](const Animal* a, const Animal* b) {
            return a->id.ToUnderlying() < b->id.ToUnderlying();
        });
        for (uint32_t i = 0; i < count; i++)
        {
            well[i]->condition = condition;
            well[i]->conditionDays = 0;
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::dryTroughs(const TileCoordsXY& from, const TileCoordsXY& to)
    {
        if (!canContinue())
            return *this;
        auto& zoo = GetZooState(_gameState);
        uint32_t dried = 0;
        for (int32_t y = std::min(from.y, to.y); y <= std::max(from.y, to.y); y++)
        {
            for (int32_t x = std::min(from.x, to.x); x <= std::max(from.x, to.x); x++)
            {
                const TileCoordsXY tile{ x, y };
                for (const auto* scenery : TileElementsView<SmallSceneryElement>(tile))
                {
                    if (scenery->isGhost() || !LoadedSceneryHasTag(scenery->getEntryIndex(), kWaterTag))
                        continue;
                    const TroughLevel dry{ tile, scenery->getBaseZ(), 0 };
                    auto& levels = zoo.troughLevels;
                    const auto it = std::lower_bound(levels.begin(), levels.end(), dry, TroughBefore);
                    if (it != levels.end() && it->key() == dry.key())
                        it->level = 0;
                    else
                        levels.insert(it, dry);
                    dried++;
                }
            }
        }
        if (dried == 0)
            fail("no trough between " + TileName(from) + " and " + TileName(to));
        zoo.habitatsDirty = true;
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::escapee(std::string_view species, const TileCoordsXY& to)
    {
        if (!canContinue())
            return *this;
        const auto index = _context.GetObjectManager().GetLoadedObjectEntryIndex(species);
        Animal* loose = nullptr;
        for (auto* animal : EntityList<Animal>())
        {
            if (index != kObjectEntryIndexNull && animal->speciesIndex == index
                && (loose == nullptr || animal->id.ToUnderlying() > loose->id.ToUnderlying()))
                loose = animal;
        }
        if (loose == nullptr)
        {
            fail("no animal to let out: " + std::string(species));
            return *this;
        }
        const auto z = surfaceZ(to);
        if (!canContinue())
            return *this;
        loose->homeTile = TileCoordsXY{ CoordsXY{ loose->x, loose->y } };
        loose->moveTo({ to.toCoordsXY().toTileCentre(), z });
        loose->enclosure = EnclosureId::GetNull();
        GetZooState(_gameState).enclosuresDirty = true;
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::loadObject(std::string_view objectId)
    {
        if (canContinue() && _context.GetObjectManager().LoadObject(objectId) == nullptr)
            fail("missing object: " + std::string(objectId));
        return *this;
    }

    // An upstream door is a wall of strength 0, which the enclosure detector reads as an open edge (D-1406): in a pen's
    // fence it lets the animals out. The zoo's own gate is the only door a pen can have.
    static bool IsUpstreamDoor(IObjectManager& objectManager, std::string_view identifier)
    {
        const auto temp = objectManager.LoadTempObject(identifier, false);
        auto* wall = dynamic_cast<WallObject*>(temp.get());
        return wall != nullptr && static_cast<const WallSceneryEntry*>(wall->GetLegacyData())->flags.has(WallSceneryFlag::isDoor);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::loadSceneryGroup(std::string_view groupId)
    {
        if (!canContinue())
            return *this;
        auto& objectManager = _context.GetObjectManager();
        const auto* group = dynamic_cast<const SceneryGroupObject*>(objectManager.LoadObject(groupId));
        if (group == nullptr)
        {
            fail("missing scenery group: " + std::string(groupId));
            return *this;
        }
        // Copied: loading a member updates the group's own tables.
        const auto items = group->GetItems();
        for (const auto& item : items)
        {
            if (!canContinue())
                break;
            const auto name = item.GetName();
            if (name.find(".scenery_wall.") != std::string_view::npos && IsUpstreamDoor(objectManager, name))
                continue;
            if (objectManager.LoadObject(name) == nullptr)
                fail("missing object: " + std::string(name) + " (member of " + std::string(groupId) + ")");
        }
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::ridesEnabled(bool enabled)
    {
        if (canContinue())
            GetZooState(_gameState).features.ridesEnabled = enabled;
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::openArtOnly(bool enabled)
    {
        if (canContinue())
            GetZooState(_gameState).features.openArtOnly = enabled;
        return *this;
    }

    // Zoo (M17, D-2713): a zoo park researches animals, not scenery, so it starts with every scenery group it carries
    // invented, and with it the group's members. A loaded park rebuilds what is invented from the research lists, so
    // the groups go on the invented list rather than only into the live tables.
    void ScriptedParkBuilder::inventSceneryGroups()
    {
        for (ObjectEntryIndex index = 0; index < kMaxSceneryGroupObjects; index++)
        {
            const auto* group = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(index);
            if (group == nullptr)
                continue;
            const auto* object = _context.GetObjectManager().GetLoadedObject(ObjectType::sceneryGroup, index);
            const bool invented = object == nullptr
                || std::find(_uninventedGroups.begin(), _uninventedGroups.end(), object->GetIdentifier())
                    == _uninventedGroups.end();
            ResearchInsertSceneryGroupEntry(index, invented);
            for (const auto& member : group->SceneryEntries)
            {
                if (invented)
                    ScenerySetInvented(member);
                else
                    ScenerySetNotInvented(member);
            }
        }
    }

    // M24 (D-3415): a park that loads the aquarium has it invented unless it waits in the research list.
    void ScriptedParkBuilder::inventAquarium()
    {
        const auto entry = _context.GetObjectManager().GetLoadedObjectEntryIndex(kAquariumRideObject);
        const auto* rideEntry = entry == kObjectEntryIndexNull ? nullptr : GetRideEntryByIndex(entry);
        if (rideEntry == nullptr)
            return;
        const auto isAquarium = [entry](const ResearchItem& item) {
            return item.type == Research::EntryType::ride && item.entryIndex == entry;
        };
        if (std::ranges::any_of(_gameState.researchItemsUninvented, isAquarium))
            return;
        const auto type = rideEntry->GetFirstNonNullRideType();
        ResearchInsertRideEntry(type, entry, GetRideTypeDescriptor(type).GetResearchCategory(), true);
        RideTypeSetInvented(type);
        RideEntrySetInvented(entry);
    }

    ScriptedParkBuilder& ScriptedParkBuilder::uninventedSceneryGroup(std::string_view groupId)
    {
        _uninventedGroups.emplace_back(groupId);
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::openOn(const TileCoordsXY& tile)
    {
        if (!canContinue())
            return *this;
        const auto z = surfaceZ(tile);
        if (!canContinue())
            return *this;
        _gameState.savedViewRotation = 0;
        _gameState.savedViewZoom = {};
        _gameState.savedView = Translate3DTo2DWithZ(_gameState.savedViewRotation, { tile.toCoordsXY().toTileCentre(), z });
        return *this;
    }

    ScriptedParkBuilder& ScriptedParkBuilder::gateHouseResearch()
    {
        _gateHouses = true;
        return *this;
    }

    void ScriptedParkBuilder::applyHouseGate()
    {
        auto& objects = _context.GetObjectManager();
        const auto plan = PlanHouseResearch(CollectHouseGateInput(objects, _gameState));
        if (!plan.stranded.empty())
            fail("a species waits in research that no animal house can hold");
        ApplyHouseGate(objects, _gameState, plan);
    }

    ScriptedParkResult ScriptedParkBuilder::finish()
    {
        _finished = true;
        if (_mode == Mode::build)
        {
            if (_gateHouses && _error.empty())
                applyHouseGate();
            inventSceneryGroups();
            inventAquarium();
            gLegacyScene = LegacyScene::playing;
        }
        return { _error.empty(), _error, _rides, _riders };
    }
} // namespace OpenRCT2::Zoo
