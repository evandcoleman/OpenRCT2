/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

/**
 * The M15 tour: start the game on a park with a pond (Duckweed Common) with ZOO_UI_SHOWCASE=<dir> and
 * ZOO_UI_SHOWCASE_TOUR=m15.
 *
 * Stalls (M15 review, D-2520): shops stand on wooden supports and plank floors whenever they are off flat ground. On a
 * free owned block it builds, as a player would with no money, a stall on every surface slope in both orientations, two
 * on raised ground and two raised over a footpath, then saves stalls/m15-stalls.png at zoom 0 once the view stands
 * still, so the sprite audit reaches every support and plank slot a shop can draw.
 *
 * Water (M15 step 14): it centres the main view at zoom 0 on the first water tile, lets the view settle, then saves
 * kFrames consecutive frames kEveryTicks apart as water/m15-water-f<n>.png, so the water animation and the guests on the
 * paths beside it can be watched moving. It exits 2 if the park has no water, no free block or a build fails.
 */

#include "ZooUiShowcaseTour.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/actions/terraform/LandSetHeightAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/drawing/Drawing.Screen.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/tile_element/Slope.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/zoo/harness/ScriptedParkBuilder.h>
#include <optional>
#include <string>
#include <vector>

namespace OpenRCT2::Ui::Windows::Showcase
{
    namespace
    {
        constexpr uint32_t kStartTicks = 60;
        constexpr uint32_t kViewSettleTicks = 120;  // the view eases in over about 40 ticks
        constexpr uint32_t kFrames = 16;
        constexpr uint32_t kEveryTicks = 2;

        constexpr std::string_view kStallObject = "rct2.ride.burgb";
        // Every surface slope: the fourteen with one to three corners raised (0b0001..0b1110) and the four steep
        // diagonals (kTileSlopeDiagonalFlag | three corners). WoodenSupportsPaintSetupCommon draws one slope piece for
        // each, and a second for a steep one.
        constexpr std::array<uint8_t, 18> kSlopes = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 23, 27, 29, 30 };
        // Directions 0 and 1 cover both support orientations (neSw, nwSe; rotatedWoodenSupportSubTypes).
        constexpr std::array<Direction, 2> kDirections = { 0, 1 };
        constexpr int32_t kColumns = 6;
        constexpr int32_t kSlopeRows = static_cast<int32_t>(kSlopes.size() * kDirections.size()) / kColumns;
        constexpr int32_t kRows = kSlopeRows + 1; // the last row: raised and over-path stalls
        // Stalls stand on every other tile, so each one's supports show clear of its neighbours.
        constexpr int32_t kSpacing = 2;
        constexpr int32_t kSpanX = (kColumns - 1) * kSpacing + 1;
        constexpr int32_t kSpanY = (kRows - 1) * kSpacing + 1;
        // Raised stalls stand three support steps up, so the tower has a full piece and a half piece.
        constexpr int32_t kRaisedZ = 3 * kLandHeightStep;

        enum class Cell : uint8_t
        {
            sloped,
            raised,
            overPath,
        };

        struct Stall
        {
            TileCoordsXY tile;
            Cell cell;
            uint8_t slope;
            Direction direction;
        };

        std::vector<Stall> Gallery(const TileCoordsXY& origin)
        {
            std::vector<Stall> out;
            for (size_t d = 0; d < kDirections.size(); d++)
            {
                for (size_t i = 0; i < kSlopes.size(); i++)
                {
                    const auto k = static_cast<int32_t>(d * kSlopes.size() + i);
                    out.push_back({ { origin.x + kSpacing * (k % kColumns), origin.y + kSpacing * (k / kColumns) },
                                    Cell::sloped, kSlopes[i], kDirections[d] });
                }
            }
            for (size_t d = 0; d < kDirections.size(); d++)
            {
                const auto x = origin.x + kSpacing * static_cast<int32_t>(d);
                const auto y = origin.y + kSpacing * kSlopeRows;
                out.push_back({ { x, y }, Cell::raised, 0, kDirections[d] });
                out.push_back({ { x + 2 * kSpacing, y }, Cell::overPath, 0, kDirections[d] });
            }
            return out;
        }

        // An owned tile with nothing on it but flat, dry land.
        bool IsFree(const TileCoordsXY& tile)
        {
            const auto* first = MapGetFirstElementAt(tile);
            const auto* surface = MapGetSurfaceElementAt(tile);
            return first != nullptr && surface != nullptr && first->isLastForTile()
                && surface->getOwnership().has(OwnershipFlag::landOwned) && surface->getSlope() == kTileSlopeFlat
                && surface->getWaterHeight() == 0;
        }

        std::optional<TileCoordsXY> FreeBlock()
        {
            const auto& size = getGameState().mapSize;
            for (int32_t y = 1; y + kSpanY < size.y - 1; y++)
            {
                for (int32_t x = 1; x + kSpanX < size.x - 1; x++)
                {
                    bool free = true;
                    for (int32_t dy = 0; free && dy < kSpanY; dy++)
                        for (int32_t dx = 0; free && dx < kSpanX; dx++)
                            free = IsFree({ x + dx, y + dy });
                    if (free)
                        return TileCoordsXY{ x, y };
                }
            }
            return std::nullopt;
        }

        // Runs a game action now, as the player's click would on this tick.
        template<typename TAction>
        GameActions::Result Run(const TAction& action)
        {
            const bool wasInUpdateCode = gInUpdateCode;
            gInUpdateCode = true;
            auto result = GameActions::Execute(&action, getGameState());
            gInUpdateCode = wasInUpdateCode;
            return result;
        }

        std::optional<CoordsXYZ> FirstWater()
        {
            const auto& size = getGameState().mapSize;
            for (int32_t y = 1; y < size.y - 1; y++)
            {
                for (int32_t x = 1; x < size.x - 1; x++)
                {
                    const auto at = TileCoordsXY{ x, y }.toCoordsXY();
                    const auto* surface = MapGetSurfaceElementAt(at);
                    if (surface != nullptr && surface->getWaterHeight() > surface->getBaseZ())
                        return CoordsXYZ{ at.toTileCentre(), surface->getWaterHeight() };
                }
            }
            return std::nullopt;
        }

        class M15Tour final : public ITour
        {
        public:
            explicit M15Tour(std::filesystem::path outDir)
                : _outDir(std::move(outDir))
            {
            }

            void tick() override
            {
                if (_wait > 0)
                {
                    _wait--;
                    return;
                }
                if (!_stallsBuilt)
                    return buildStalls();
                if (!_stallsSaved)
                {
                    if (!_still.tick())
                        return;
                    SaveScreenshot(_outDir / "stalls", "m15-stalls.png");
                    _stallsSaved = true;
                    return;
                }
                if (!_viewed)
                    return view();
                if (_frame >= kFrames)
                    return QuitShowcase();
                SaveScreenshot(_outDir / "water", "m15-water-f" + std::to_string(_frame++) + ".png");
                Drawing::GfxInvalidateScreen();
                _wait = kEveryTicks - 1;
            }

        private:
            std::filesystem::path _outDir;
            uint32_t _wait{ kStartTicks };
            bool _stallsBuilt{};
            bool _stallsSaved{};
            StillView _still;
            bool _viewed{};
            uint32_t _frame{};

            [[noreturn]] static void violation(const std::string& what)
            {
                Log("VIOLATION " + what);
                std::fflush(nullptr);
                std::_Exit(2);
            }

            void buildStalls()
            {
                const auto origin = FreeBlock();
                if (!origin.has_value())
                    violation("no free block for the stall gallery");
                const auto stalls = Gallery(*origin);

                auto& flags = getGameState().park.flags;
                const bool hadNoMoney = flags.has(ParkFlag::noMoney);
                const bool hadForbidLand = flags.has(ParkFlag::forbidLandscapeChanges);
                flags.set(ParkFlag::noMoney);
                flags.set(ParkFlag::forbidLandscapeChanges, false);
                {
                    Zoo::ScriptedParkBuilder builder(
                        getGameState(), *GetContext(), Zoo::ScriptedParkBuilder::Mode::attach);
                    for (const auto& stall : stalls)
                        if (stall.cell == Cell::overPath)
                            builder.pathLine(stall.tile, stall.tile);
                    const auto result = builder.finish();
                    if (!result.success)
                        violation("path: " + result.error);
                }
                for (const auto& stall : stalls)
                    placeStall(stall);
                flags.set(ParkFlag::noMoney, hadNoMoney);
                flags.set(ParkFlag::forbidLandscapeChanges, hadForbidLand);

                const auto centre = TileCoordsXY{ origin->x + kSpanX / 2, origin->y + kSpanY / 2 }.toCoordsXY();
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, { centre.toTileCentre(), MapGetSurfaceElementAt(centre)->getBaseZ() });
                }
                std::filesystem::create_directories(_outDir / "stalls");
                Drawing::GfxInvalidateScreen();
                _still.reset();
                _stallsBuilt = true;
            }

            void placeStall(const Stall& stall)
            {
                const auto at = stall.tile.toCoordsXY();
                const auto* surface = MapGetSurfaceElementAt(at);
                const auto baseZ = surface->getBaseZ();
                int32_t z = baseZ + kRaisedZ;
                if (stall.cell == Cell::sloped)
                {
                    const GameActions::LandSetHeightAction land(at, surface->baseHeight, stall.slope);
                    if (const auto result = Run(land); result.error != GameActions::Status::ok)
                        violation("slope " + std::to_string(stall.slope) + " at " + std::to_string(stall.tile.x) + ","
                                  + std::to_string(stall.tile.y));
                    // The stall stands on the slope's highest corner: one step up, two for a steep diagonal.
                    z = baseZ + ((stall.slope & kTileSlopeDiagonalFlag) ? 2 : 1) * kLandHeightStep;
                }

                auto& objectManager = GetContext()->GetObjectManager();
                if (objectManager.LoadObject(kStallObject) == nullptr)
                    violation("stall object");
                const auto entryIndex = objectManager.GetLoadedObjectEntryIndex(kStallObject);
                const auto* entry = GetRideEntryByIndex(entryIndex);
                if (entry == nullptr)
                    violation("stall entry");
                const auto rideType = entry->GetFirstNonNullRideType();
                const GameActions::RideCreateAction create(rideType, entryIndex, 0, 0, 0, RideInspection::every30Minutes);
                const auto created = Run(create);
                if (created.error != GameActions::Status::ok)
                    violation("ride create");
                const GameActions::TrackPlaceAction place(
                    created.getData<RideId>(), TrackElemType::flatTrack1x1A, rideType, { at, z, stall.direction }, 0, 0, 0,
                    {}, false);
                if (const auto result = Run(place); result.error != GameActions::Status::ok)
                    violation("stall at " + std::to_string(stall.tile.x) + "," + std::to_string(stall.tile.y));
            }

            void view()
            {
                const auto water = FirstWater();
                if (!water.has_value())
                    violation("the park has no water");
                if (auto* main = WindowGetMain(); main != nullptr)
                {
                    WindowZoomSet(*main, ZoomLevel{ 0 }, false);
                    WindowScrollToLocation(*main, *water);
                }
                std::filesystem::create_directories(_outDir / "water");
                Drawing::GfxInvalidateScreen();
                _viewed = true;
                _wait = kViewSettleTicks;
            }
        };
    } // namespace

    std::unique_ptr<ITour> CreateM15Tour(std::filesystem::path outDir)
    {
        return std::make_unique<M15Tour>(std::move(outDir));
    }
} // namespace OpenRCT2::Ui::Windows::Showcase
