/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "LayoutBuilder.h"

#include "../../Context.h"
#include "../../GameState.h"
#include "../../core/FileStream.h"
#include "../../paint/support/MetalSupports.h"
#include "../../ride/Ride.h"
#include "../../ride/Track.h"
#include "../../ride/TrackData.h"
#include "../../ride/TrackPaint.h"
#include "../../ride/ted/TrackElementDescriptor.h"
#include "../../management/Marketing.h"
#include "../../scenario/Scenario.h"
#include "../../world/Location.hpp"
#include "../../world/Map.h"
#include "../../world/TileElementsView.h"
#include "../../world/tile_element/PathElement.h"
#include "../../world/tile_element/SurfaceElement.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../MinimalPark.h"
#include "../harness/Scenarios.h"
#include "../rides/Footings.h"
#include "../scenario/StarterScenarios.h"
#include "LayoutInternal.h"
#include "SplitMix64.h"
#include "StartingCrowd.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
#include <set>
#include <string_view>

namespace OpenRCT2::Zoo::Layout
{
    using namespace Detail;

    namespace
    {
        // Runs build steps and remembers the JSON path of the first one after which the builder had failed. The builder
        // ignores every call once it has failed, so the first failure's path is the one that sticks.
        class StepTracker
        {
        public:
            explicit StepTracker(ScriptedParkBuilder& builder)
                : _builder(builder)
            {
            }

            template<typename Fn>
            void run(const std::string& path, Fn&& step)
            {
                if (_builder.failed())
                    return;
                step();
                if (_builder.failed())
                    _failedPath = path;
            }

            const std::string& failedPath() const
            {
                return _failedPath;
            }

        private:
            ScriptedParkBuilder& _builder;
            std::string _failedPath;
        };

        std::vector<std::string_view> Views(const std::vector<std::string>& strings)
        {
            return { strings.begin(), strings.end() };
        }

        TileCoordsXY Low(const TileRect& rect)
        {
            return { rect.x0, rect.y0 };
        }

        TileCoordsXY High(const TileRect& rect)
        {
            return { rect.x1, rect.y1 };
        }

        // ---- phases 1 to 4 ----
        void BuildGround(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            steps.run("$.map", [&] { builder.map(layout.width, layout.height); });
            steps.run("$.terrain", [&] { builder.terrain(layout.settledTerrain); });
        }

        void BuildAccess(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            if (layout.ownAll)
                steps.run("$.ownership", [&] { builder.ownAll(); });
            for (size_t i = 0; i < layout.unown.size(); i++)
                steps.run(IndexPath("$.ownership.unown", i), [&] { builder.unown(Low(layout.unown[i]), High(layout.unown[i])); });
            // Where a layout path crosses a net pen's barrier the net door goes in (D-3744). It goes in before the paths: a
            // wall cannot be built on an edge a footpath already connects across, but a path connects through a door.
            for (size_t i = 0; i < layout.pens.size(); i++)
            {
                const auto& pen = layout.pens[i];
                if (!pen.door.has_value())
                    continue;
                steps.run(IndexPath("$.pens", i) + ".door", [&] {
                    for (const auto& edge : NetCrossings(layout, pen))
                        builder.fence(edge.tile, edge.edge, pen.door->object);
                });
            }
            for (const auto& entrance : layout.entrances)
                steps.run(entrance.path, [&] { builder.parkEntrance(entrance.tile, entrance.facing); });
            for (size_t i = 0; i < layout.paths.size(); i++)
            {
                const auto& path = layout.paths[i];
                if (path.bridge.has_value())
                    continue; // laid in phase 4b, once the water it crosses is in
                steps.run(IndexPath("$.paths", i), [&] {
                    if (path.isQueue)
                        builder.queueLine(path.from, path.to);
                    else
                        builder.pathLine(path.from, path.to);
                });
            }
            for (size_t i = 0; i < layout.peepSpawns.size(); i++)
                steps.run(IndexPath("$.peepSpawns", i), [&] { builder.peepSpawn(layout.peepSpawns[i].tile, layout.peepSpawns[i].facing); });
        }

        void BuildScenario(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            if (layout.scenario.has_value())
            {
                const auto& scenario = *layout.scenario;
                steps.run("$.scenario", [&] { builder.scenarioInfo(scenario.name, scenario.details, scenario.category); });
                if (scenario.objective.kind != ZooObjectiveKind::none)
                    steps.run("$.scenario.objective", [&] { builder.objective(MakeZooObjective(scenario.objective)); });
            }
            const auto species = Views(layout.unloadSpecies);
            steps.run("$.unloadSpecies", [&] { builder.unloadSpecies(species); });
            // D-3831: RCT2's queue lines open in every layout park, whatever its recipe lists, so the Footpath window always
            // offers a queue (the starters do the same, D-3530).
            for (const auto surface : kQueueSurfaceObjects)
                steps.run("$.objects", [&] { builder.loadObject(surface); });
            for (size_t i = 0; i < layout.objects.size(); i++)
                steps.run(IndexPath("$.objects", i), [&] { builder.loadObject(layout.objects[i]); });
            for (size_t i = 0; i < layout.sceneryGroups.size(); i++)
                steps.run(IndexPath("$.sceneryGroups", i), [&] { builder.loadSceneryGroup(layout.sceneryGroups[i]); });
        }

        void BuildWater(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            // A water moat's trench was cut with the terrain; the water fills it to its level (D-3743).
            for (size_t i = 0; i < layout.moats.size(); i++)
            {
                const auto& moat = layout.moats[i];
                if (moat.kind != MoatKind::water)
                    continue;
                steps.run(IndexPath("$.moats", i), [&] {
                    for (const auto& tile : PenTiles(moat.rects))
                        builder.water(tile, static_cast<uint8_t>(moat.level));
                });
            }
            for (size_t i = 0; i < layout.water.size(); i++)
            {
                const auto& body = layout.water[i];
                steps.run(IndexPath("$.water", i), [&] {
                    for (const auto& tile : WaterTiles(body, layout.width, layout.height))
                        builder.water(tile, static_cast<uint8_t>(body.level));
                });
            }
        }

        // ---- phase 4b: bridges (D-3776) ----
        void BuildBridges(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            for (size_t i = 0; i < layout.paths.size(); i++)
            {
                const auto& path = layout.paths[i];
                if (!path.bridge.has_value())
                    continue;
                steps.run(IndexPath("$.paths", i), [&] {
                    builder.bridgeLine(path.from, path.to, static_cast<uint8_t>(path.bridge->height));
                });
            }
        }

        // ---- M29: scatter (D-3777) ----
        // The flat-only flags of a scatter's objects, in order; reading them loads each object.
        std::vector<ScatterObjectSpec> ScatterObjects(ScriptedParkBuilder& builder, const LayoutScatterSpec& spec)
        {
            std::vector<ScatterObjectSpec> objects;
            for (const auto& object : spec.objects)
                objects.push_back({ object.weight, builder.sceneryNeedsFlatGround(object.id) });
            return objects;
        }

        void PlaceScatter(ScriptedParkBuilder& builder, const LayoutScatterSpec& spec, const std::vector<ScatterItem>& items)
        {
            for (const auto& item : items)
                builder.sceneryOnGround(item.tile, spec.objects[item.object].id, item.facing, item.quadrant);
        }

        void BuildScatter(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            for (size_t i = 0; i < layout.scatter.size(); i++)
            {
                const auto& scatter = layout.scatter[i];
                steps.run(IndexPath("$.scatter", i), [&] {
                    const auto objects = ScatterObjects(builder, scatter.spec);
                    if (!builder.failed())
                        PlaceScatter(builder, scatter.spec, PlanRegionScatter(layout, scatter, objects));
                });
            }
        }

        // ---- M29: footprints (D-3778) ----
        void BuildFootprint(ScriptedParkBuilder& builder, const ParkLayout& layout, const LayoutFootprint& footprint)
        {
            std::vector<FootprintShape> shapes;
            for (const auto& piece : footprint.pieces)
                shapes.push_back(builder.largeSceneryTiles(piece));
            if (builder.failed())
                return;
            const auto plan = PlanLayoutFootprint(layout, footprint, shapes);
            for (const auto& placement : plan.pieces)
                builder.largeScenery(placement.tile, footprint.pieces[placement.piece], footprint.facing, footprint.colours);
            if (!footprint.wall.empty())
                for (const auto& wall : plan.walls)
                    builder.fence(wall.tile, wall.edge, footprint.wall, footprint.wallColours.has_value() ? footprint.wallColours : footprint.colours);
        }

        // ---- phase 5: pens ----
        std::vector<PenRect> PenRects(const LayoutPen& pen)
        {
            std::vector<PenRect> rects;
            for (const auto& rect : pen.rects)
                rects.push_back({ Low(rect), High(rect) });
            return rects;
        }

        // The pen's barrier, except on the edges that face a moat (D-3743), which stay open, and where a path crosses a net
        // pen, which gets its door instead (D-3744: a wall cannot stand on a footpath edge).
        void Fence(ScriptedParkBuilder& builder, const ParkLayout& layout, const LayoutPen& pen, const PenLayout& laidOut)
        {
            auto skipped = MoatEdges(layout, pen);
            if (pen.door.has_value())
                for (const auto& edge : NetCrossings(layout, pen))
                    skipped.push_back(edge);
            if (pen.pool.has_value() && pen.pool->glass.has_value())
                builder.exhibitRect(laidOut.min, laidOut.max, pen.barrier, kLayoutGlassObject, *pen.pool->glass);
            else if (pen.rects.size() == 1 && skipped.empty())
                builder.fenceRect(laidOut.min, laidOut.max, pen.barrier);
            else
                for (const auto& edge : PenBoundaryEdges(PenTiles(pen.rects)))
                    if (std::find(skipped.begin(), skipped.end(), edge) == skipped.end())
                        builder.fence(edge.tile, edge.edge, pen.barrier);
        }

        // ---- M31 (D-3803): a rundown zoo ----
        // The animals an entry just placed are the ids that were not there before it; their state goes on afterwards.
        void ApplyAnimalState(ScriptedParkBuilder& builder, const std::vector<EntityId>& before, const LayoutAnimalState& state)
        {
            std::vector<EntityId> placed;
            for (const auto id : builder.animalIds())
                if (std::find(before.begin(), before.end(), id) == before.end())
                    placed.push_back(id);
            if (state.health.has_value())
                builder.animalHealth(placed, *state.health);
            if (state.needs.has_value())
                builder.animalNeeds(
                    placed, { state.needs->food, state.needs->water, state.needs->space, state.needs->enrichment,
                              state.needs->habitat, state.needs->social });
            builder.animalIllness(placed, state.ill);
        }

        // `pen.dung` piles on seeded pen tiles (every tile once before any repeats), the first entry's species'.
        void PlaceDung(ScriptedParkBuilder& builder, const LayoutPen& pen, const PenLayout& laidOut, size_t penIndex)
        {
            auto tiles = laidOut.tiles;
            if (tiles.empty())
                for (int32_t y = laidOut.min.y; y <= laidOut.max.y; y++)
                    for (int32_t x = laidOut.min.x; x <= laidOut.max.x; x++)
                        tiles.emplace_back(x, y);
            SplitMix64 random(0xD06D06ULL + penIndex);
            for (size_t i = tiles.size(); i > 1; i--)
                std::swap(tiles[i - 1], tiles[random.next() % i]);
            for (uint32_t i = 0; i < pen.dung && !tiles.empty(); i++)
                builder.dung(tiles[i % tiles.size()], pen.animals.front().species);
        }

        void BuildPen(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout, const LayoutPen& pen, size_t index)
        {
            const auto path = IndexPath("$.pens", index);
            const auto poolTiles = pen.pool.has_value() ? PenTiles(pen.pool->rects) : std::vector<TileCoordsXY>{};
            const PenSpec spec{
                {}, 0, pen.habitat.troughs, pen.habitat.enrichment, pen.habitat.foliage, pen.habitat.ponds, pen.surface
            };
            const auto laidOut = LayOutShapedPen(
                PenRects(pen), spec, pen.gate.has_value() ? std::optional(pen.gate->tile) : std::nullopt,
                HabitatAvoidTiles(layout, pen));

            // Flooding strips a tile's walls, so the pool goes in before the fence.
            if (pen.pool.has_value())
                steps.run(path + ".pool", [&] {
                    for (const auto& tile : poolTiles)
                        builder.pool(tile, pen.pool->depth);
                });
            steps.run(path + ".barrier", [&] { Fence(builder, layout, pen, laidOut); });
            steps.run(path + ".habitat", [&] { PlaceHabitat(builder, laidOut, pen.surface); });
            if (pen.scatter.has_value())
                steps.run(path + ".scatter", [&] {
                    const auto objects = ScatterObjects(builder, *pen.scatter);
                    if (!builder.failed())
                        PlaceScatter(builder, *pen.scatter, PlanPenScatter(layout, pen, laidOut, objects));
                });
            uint32_t placed = 0;
            for (size_t i = 0; i < pen.animals.size(); i++)
            {
                const auto& animals = pen.animals[i];
                steps.run(IndexPath(path + ".animals", i), [&] {
                    const auto before = animals.state.has_value() ? builder.animalIds() : std::vector<EntityId>{};
                    PlaceAnimals(builder, laidOut, placed, animals.count, animals.species, animals.sex);
                    if (animals.state.has_value())
                        ApplyAnimalState(builder, before, *animals.state);
                });
                placed += animals.count;
            }
            if (pen.dung > 0)
                steps.run(path + ".dung", [&] { PlaceDung(builder, pen, laidOut, index); });
            if (pen.gate.has_value())
                steps.run(path + ".gate", [&] {
                    builder.removeFence(pen.gate->tile, pen.gate->edge).fence(pen.gate->tile, pen.gate->edge, pen.gate->object);
                });
        }

        // ---- M26: exhibit houses ----
        // The house on its 3x3 footprint, entrance and exit on the front side, open at no charge, then each display and its
        // stock bought through the game actions (D-3742).
        void BuildHouse(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout, const LayoutHouse& house, size_t index)
        {
            const auto path = IndexPath("$.houses", index);
            const auto doors = DoorsOf(house);
            const TileCoordsXY centre{ house.tile.x + 1, house.tile.y + 1 };
            // The 3x3 piece faces the way the doors do: direction 0 has them on the -y side, which is edge 3.
            const Direction trackDirection = (house.facing + 1) % 4;
            const int32_t groundZ = layout.settledTerrain.height.at(centre) * kCoordsZStep;
            steps.run(path, [&] {
                builder.ride(house.object)
                    .track(TrackElemType::flatTrack3x3, centre, trackDirection, groundZ)
                    .rideEntrance(doors.entrance)
                    .rideExit(doors.exit)
                    .openRide();
            });
            // M28 (D-3763): the name goes through the game's rename action, so the game's own checks apply to it.
            if (house.name.has_value())
                steps.run(path + ".name", [&] { builder.rideName(*house.name); });
            for (size_t d = 0; d < house.displays.size(); d++)
            {
                const auto& display = house.displays[d];
                steps.run(IndexPath(path + ".displays", d), [&] {
                    builder.aquariumTank(display.kind);
                    for (const auto& species : display.species)
                        builder.stockTank(static_cast<uint8_t>(d), species.species, static_cast<int16_t>(species.count));
                });
            }
        }

        // ---- phase 5c: rides (D-3784) ----
        // After the pens, so a piece low over a pen is refused as a player's would be; each piece is its own step, so a
        // piece that will not place names its JSON path.
        void BuildRide(ScriptedParkBuilder& builder, StepTracker& steps, const LayoutRide& ride, size_t index)
        {
            const auto path = IndexPath("$.rides", index);
            steps.run(path + ".object", [&] { builder.ride(ride.object); });
            const auto laid = LayTrack(ride.track);
            for (size_t k = 0; k < laid.size(); k++)
            {
                const auto& piece = laid[k];
                steps.run(IndexPath(path + ".track.pieces", k), [&] {
                    builder.track(
                        piece.type, TileCoordsXY(piece.cursor.position), piece.cursor.direction, TrackPieceBaseZ(piece.type, piece.cursor));
                });
            }
            steps.run(path + ".entrance", [&] { builder.rideEntrance(ride.entrance); });
            steps.run(path + ".exit", [&] { builder.rideExit(ride.exit); });
            if (ride.name.has_value())
                steps.run(path + ".name", [&] { builder.rideName(*ride.name); });
            steps.run(path + ".price", [&] { builder.ridePrice(ride.price); });
            if (ride.isOpen)
                steps.run(path + ".open", [&] { builder.openRide(ride.price); });
        }

        // ---- phases 6 to 9 ----
        void BuildFurnishings(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            for (size_t i = 0; i < layout.scenery.size(); i++)
            {
                const auto& item = layout.scenery[i];
                steps.run(IndexPath("$.scenery", i), [&] { builder.scenery(item.tile, item.object, item.facing); });
            }
            for (size_t i = 0; i < layout.pathAdditions.size(); i++)
            {
                const auto& item = layout.pathAdditions[i];
                steps.run(IndexPath("$.pathAdditions", i), [&] { builder.pathAddition(item.tile, item.object); });
            }
            for (size_t i = 0; i < layout.shops.size(); i++)
            {
                const auto& shop = layout.shops[i];
                steps.run(IndexPath("$.shops", i), [&] { builder.shop(shop.object, shop.tile, shop.facing); });
            }
        }

        void BuildStaff(ScriptedParkBuilder& builder, StepTracker& steps, const LayoutStaff& staff)
        {
            steps.run("$.staff.zookeepers", [&] {
                for (uint32_t i = 0; i < staff.zookeepers; i++)
                    builder.zookeeper();
            });
            steps.run("$.staff.vets", [&] {
                for (uint32_t i = 0; i < staff.vets; i++)
                    builder.vet();
            });
            // D-3789: only a layout that asks for mechanics hires any (each hire draws on ScenarioRand).
            if (staff.mechanics > 0)
                steps.run("$.staff.mechanics", [&] {
                    for (uint32_t i = 0; i < staff.mechanics; i++)
                        builder.mechanic();
                });
        }

        void BuildResearch(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            if (layout.entranceFee.has_value())
                steps.run("$.entranceFee", [&] { builder.entranceFee(*layout.entranceFee); });
            for (size_t i = 0; i < layout.research.uninventedSceneryGroups.size(); i++)
                steps.run(IndexPath("$.research.uninventedSceneryGroups", i), [&] {
                    builder.uninventedSceneryGroup(layout.research.uninventedSceneryGroups[i]);
                });
            for (size_t i = 0; i < layout.research.steps.size(); i++)
            {
                const auto& step = layout.research.steps[i];
                const auto invented = Views(step.invented);
                const auto uninvented = Views(step.uninvented);
                steps.run(IndexPath("$.research.steps", i), [&] {
                    if (step.isAnimals)
                        builder.researchAnimals(invented, uninvented);
                    else
                        builder.researchRides(invented, uninvented);
                });
            }
            steps.run("$.research.funding", [&] { builder.researchFunding(layout.research.funding); });
        }

        void BuildFinish(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            if (layout.finances.has_value())
                steps.run("$.finances", [&] {
                    builder.finances(layout.finances->cash, layout.finances->loan, layout.finances->maxLoan);
                });
            if (layout.isOpen)
                steps.run("$.open", [&] { builder.openPark(); });
        }

        // ---- D-3793: opening marketing ----
        // After the finances, so a campaign is paid from the layout's cash; a campaign the cash cannot pay for fails the build
        // at its entry.
        void BuildMarketing(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            for (size_t i = 0; i < layout.marketing.size(); i++)
            {
                const auto& campaign = layout.marketing[i];
                steps.run(IndexPath("$.marketing", i), [&] {
                    int32_t item = 0;
                    if (campaign.ride.has_value())
                    {
                        const auto ride = builder.builtRide(*campaign.ride);
                        if (!ride.has_value())
                            return;
                        item = ride->ToUnderlying();
                    }
                    else if (campaign.item.has_value())
                        item = *campaign.item;
                    builder.marketing(campaign.type, item, campaign.weeks);
                });
            }
        }

        // ---- D-3792: the starting crowd ----
        // Last of all, so a layout without one builds exactly as before: each guest draws its looks from ScenarioRand.
        void BuildStartingCrowd(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            if (layout.startingGuests == 0)
                return;
            steps.run("$.startingGuests", [&] {
                std::vector<CoordsXYZ> positions;
                for (const auto& spot : PlanStartingCrowd(CrowdCandidates(layout), layout.startingGuests, layout.seed))
                    positions.push_back({ spot.node.x * kCoordsXYStep + spot.offsetX, spot.node.y * kCoordsXYStep + spot.offsetY,
                                          spot.node.z * kCoordsZStep });
                builder.startingGuests(positions);
            });
        }

        // D-3706: a pen has to come out as one enclosure of exactly its own tiles. A fence that strays, a gate on the
        // wrong edge or a pen of 1025 tiles would otherwise only show up as animals that are not housed.
        std::optional<LayoutError> CheckPensEnclosed(const ParkLayout& layout)
        {
            const EnclosureMapView view;
            for (size_t i = 0; i < layout.pens.size(); i++)
            {
                const auto tiles = PenTiles(layout.pens[i].rects);
                const auto region = DetectRegion(view, tiles.front());
                if (!region.enclosed)
                    return LayoutError{ IndexPath("$.pens", i), "the pen is not enclosed (reason " + std::to_string(static_cast<int>(region.reason)) + "; 0 enclosed, 1 leak, 2 outside the park, 3 path inside, 4 track inside, 5 entrance inside, 6 over 1024 tiles)" };
                if (region.tiles != tiles)
                    return LayoutError{ IndexPath("$.pens", i), "the pen's enclosure covers " + std::to_string(region.tiles.size()) + " tiles but the pen has " + std::to_string(tiles.size()) + ": its fence does not follow its rectangles" };
            }
            return std::nullopt;
        }

        // ---- M30 (D-3787): what stands under a ride ----
        bool IsWet(const TileCoordsXY& tile)
        {
            const auto* surface = MapGetSurfaceElementAt(tile);
            return surface != nullptr && surface->getWaterHeight() > surface->getBaseZ();
        }

        bool HoldsPath(const TileCoordsXY& tile)
        {
            auto paths = TileElementsView<PathElement>(tile);
            return paths.begin() != paths.end();
        }

        // The tiles of the pens with animals in them: the ones the game makes enclosures, where only footings stand.
        std::set<std::pair<int32_t, int32_t>> AnimalPenTiles(const ParkLayout& layout)
        {
            std::set<std::pair<int32_t, int32_t>> tiles;
            for (const auto& pen : layout.pens)
            {
                const bool hasAnimals = std::any_of(pen.animals.begin(), pen.animals.end(), [](const LayoutAnimals& a) { return a.count > 0; });
                if (hasAnimals)
                    for (const auto& tile : PenTiles(pen.rects))
                        tiles.insert({ tile.x, tile.y });
            }
            return tiles;
        }

        bool IsStationPiece(TrackElemType type)
        {
            return type == TrackElemType::beginStation || type == TrackElemType::middleStation
                || type == TrackElemType::endStation;
        }

        // Where the monorail's painter (paint/track/transport/Monorail.cpp) puts a support, which the generic
        // SupportPaints over-counts (M30 review P1s):
        // - a station with a platform paints DrawSupportsSideBySide under every tile, whatever its parity (461-468);
        // - every other piece paints only its metal support, never the wooden one in its track data (the 5-tile turns
        //   paint sequences 0 and 6, 639-642 and 693-699; the 3-tile turns 0 and 3, 849-851 and 875-879);
        // - a support that alternates paints on the tiles TrackPaintUtilShouldPaintSupports picks (flat 433-435, 25Up
        //   507-509, FlatTo25Up 550-552, 25UpToFlat 593-595; the down pieces mirror these).
        // A layout ride keeps its default station style, which has platforms (TrackPaintUtilDrawStation returns true).
        bool MonorailSupportPaints(TrackElemType type, uint8_t sequence, const TileCoordsXY& tile)
        {
            if (IsStationPiece(type))
                return true;
            const auto& sequences = TrackMetadata::GetTrackElementDescriptor(type).sequenceData;
            if (sequence >= sequences.numSequences)
                return false;
            const auto& metal = sequences.sequences[sequence].metalSupports;
            if (metal.place == MetalSupportPlace::none)
                return false;
            return !metal.alternates || TrackPaintUtilShouldPaintSupports(tile.toCoordsXY());
        }

        // Whether a support of the ride of `rideType` stands under this block: where its piece paints one, outside an
        // animal pen (TrackSupportStands); inside one, only where a footing is. Only the monorail has its own rule.
        bool SupportStands(ride_type_t rideType, TrackElemType type, uint8_t sequence, const TileCoordsXY& tile, bool isInPen)
        {
            if (rideType != RIDE_TYPE_MONORAIL)
                return isInPen ? IsFootingTile(type, sequence, tile) : SupportPaints(type, sequence, tile);
            return MonorailSupportPaints(type, sequence, tile) && (!isInPen || IsFootingTile(type, sequence, tile));
        }

        // No ride support may stand in water or on a path (D-3787). Read from the built map. The layout's rides are the
        // first the builder made (phase 5c, before any house or shop), so `rides[i]` is `layout.rides[i]`.
        std::optional<LayoutError> CheckRideSupports(const ParkLayout& layout, const std::vector<RideId>& rides)
        {
            const auto penTiles = AnimalPenTiles(layout);
            for (size_t i = 0; i < layout.rides.size() && i < rides.size(); i++)
            {
                const auto* ride = GetRide(rides[i]);
                const auto rideType = ride != nullptr ? ride->type : kRideTypeNull;
                const auto laid = LayTrack(layout.rides[i].track);
                for (size_t k = 0; k < laid.size(); k++)
                {
                    for (const auto& block : TrackPieceBlocks(laid[k].type, laid[k].cursor))
                    {
                        const bool isInPen = penTiles.contains({ block.tile.x, block.tile.y });
                        const bool stands = SupportStands(rideType, laid[k].type, block.sequence, block.tile, isInPen);
                        if (!stands)
                            continue;
                        const auto path = IndexPath(IndexPath("$.rides", i) + ".track.pieces", k);
                        if (IsWet(block.tile))
                            return LayoutError{ path, "a support of this piece would stand in the water at tile " + TileName(block.tile) };
                        if (HoldsPath(block.tile))
                            return LayoutError{ path, "a support of this piece would stand on the path at tile " + TileName(block.tile) };
                    }
                }
            }
            return std::nullopt;
        }
    } // namespace

    LayoutBuildResult BuildLayoutPark(
        GameState_t& gameState, IContext& context, const ParkLayout& layout, bool openOnEntrance)
    {
        // Hiring places keepers with ScenarioRand.
        ScenarioRandSeed(layout.seed[0], layout.seed[1]);
        ScriptedParkBuilder builder(gameState, context);
        StepTracker steps(builder);

        BuildGround(builder, steps, layout);
        BuildAccess(builder, steps, layout);
        BuildScenario(builder, steps, layout);
        BuildWater(builder, steps, layout);
        BuildBridges(builder, steps, layout);
        for (size_t i = 0; i < layout.pens.size(); i++)
            BuildPen(builder, steps, layout, layout.pens[i], i);
        for (size_t i = 0; i < layout.rides.size(); i++)
            BuildRide(builder, steps, layout.rides[i], i);
        BuildFurnishings(builder, steps, layout);
        BuildScatter(builder, steps, layout);
        BuildStaff(builder, steps, layout.staff);
        BuildResearch(builder, steps, layout);
        // Stocking a display needs its species researched, so the houses come after the research lists are set.
        for (size_t i = 0; i < layout.houses.size(); i++)
            BuildHouse(builder, steps, layout, layout.houses[i], i);
        for (size_t i = 0; i < layout.footprints.size(); i++)
            steps.run(IndexPath("$.footprints", i), [&] { BuildFootprint(builder, layout, layout.footprints[i]); });
        BuildFinish(builder, steps, layout);
        if (layout.gateHouses)
            builder.gateHouseResearch();
        if (openOnEntrance && !layout.entrances.empty())
            steps.run(layout.entrances.front().path, [&] { builder.openOn(layout.entrances.front().tile); });
        BuildMarketing(builder, steps, layout);
        BuildStartingCrowd(builder, steps, layout);

        LayoutBuildResult result;
        result.park = builder.finish();
        if (!result.park.success)
        {
            result.errorPath = steps.failedPath().empty() ? "$" : steps.failedPath();
            return result;
        }
        auto problem = CheckPensEnclosed(layout);
        if (!problem.has_value() && !layout.rides.empty())
            problem = CheckRideSupports(layout, result.park.rides);
        if (problem.has_value())
        {
            result.park.success = false;
            result.park.error = problem->message;
            result.errorPath = problem->path;
        }
        return result;
    }

    std::vector<LayoutError> WriteLayoutPark(IContext& context, const std::string& layoutPath, const std::string& outPath)
    {
        auto parsed = ParseLayoutFile(layoutPath);
        if (!parsed.errors.empty())
            return parsed.errors;
        if (auto errors = CheckLayoutObjects(parsed.layout, context.GetObjectRepository()); !errors.empty())
            return errors;

        const auto built = BuildLayoutPark(getGameState(), context, parsed.layout, true);
        if (!built.success())
            return { { built.errorPath.empty() ? "$" : built.errorPath, built.park.error } };

        const auto tempPath = outPath + ".tmp";
        std::error_code ignored;
        try
        {
            {
                FileStream stream(tempPath, FileMode::write);
                ExportStarterScenario(getGameState(), stream);
            }
            std::filesystem::rename(tempPath, outPath);
        }
        catch (const std::exception& e)
        {
            std::filesystem::remove(tempPath, ignored);
            return { { "$", "could not write " + outPath + ": " + e.what() } };
        }
        return {};
    }
} // namespace OpenRCT2::Zoo::Layout
