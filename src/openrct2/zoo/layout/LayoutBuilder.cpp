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
#include "../../scenario/Scenario.h"
#include "../enclosure/EnclosureDetector.h"
#include "../enclosure/EnclosureMapView.h"
#include "../harness/Scenarios.h"
#include "../scenario/StarterScenarios.h"
#include "LayoutInternal.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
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
            if (layout.entrance.has_value())
                steps.run("$.entrance", [&] { builder.parkEntrance(layout.entrance->tile, layout.entrance->facing); });
            for (size_t i = 0; i < layout.paths.size(); i++)
            {
                const auto& path = layout.paths[i];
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
            for (size_t i = 0; i < layout.objects.size(); i++)
                steps.run(IndexPath("$.objects", i), [&] { builder.loadObject(layout.objects[i]); });
            for (size_t i = 0; i < layout.sceneryGroups.size(); i++)
                steps.run(IndexPath("$.sceneryGroups", i), [&] { builder.loadSceneryGroup(layout.sceneryGroups[i]); });
        }

        void BuildWater(ScriptedParkBuilder& builder, StepTracker& steps, const ParkLayout& layout)
        {
            for (size_t i = 0; i < layout.water.size(); i++)
            {
                const auto& body = layout.water[i];
                steps.run(IndexPath("$.water", i), [&] {
                    for (const auto& tile : PenTiles(body.rects))
                        builder.water(tile, static_cast<uint8_t>(body.level));
                });
            }
        }

        // ---- phase 5: pens ----
        std::vector<PenRect> PenRects(const LayoutPen& pen)
        {
            std::vector<PenRect> rects;
            for (const auto& rect : pen.rects)
                rects.push_back({ Low(rect), High(rect) });
            return rects;
        }

        void Fence(ScriptedParkBuilder& builder, const LayoutPen& pen, const PenLayout& laidOut)
        {
            if (pen.pool.has_value() && pen.pool->glass.has_value())
                builder.exhibitRect(laidOut.min, laidOut.max, pen.barrier, kLayoutGlassObject, *pen.pool->glass);
            else if (pen.rects.size() == 1)
                builder.fenceRect(laidOut.min, laidOut.max, pen.barrier);
            else
                for (const auto& edge : PenBoundaryEdges(PenTiles(pen.rects)))
                    builder.fence(edge.tile, edge.edge, pen.barrier);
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
            steps.run(path + ".barrier", [&] { Fence(builder, pen, laidOut); });
            steps.run(path + ".habitat", [&] { PlaceHabitat(builder, laidOut, pen.surface); });
            uint32_t placed = 0;
            for (size_t i = 0; i < pen.animals.size(); i++)
            {
                const auto& animals = pen.animals[i];
                steps.run(IndexPath(path + ".animals", i), [&] {
                    PlaceAnimals(builder, laidOut, placed, animals.count, animals.species, animals.sex);
                });
                placed += animals.count;
            }
            if (pen.gate.has_value())
                steps.run(path + ".gate", [&] {
                    builder.removeFence(pen.gate->tile, pen.gate->edge).fence(pen.gate->tile, pen.gate->edge, pen.gate->object);
                });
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
    } // namespace

    LayoutBuildResult BuildLayoutPark(GameState_t& gameState, IContext& context, const ParkLayout& layout)
    {
        // Hiring places keepers with ScenarioRand.
        ScenarioRandSeed(layout.seed[0], layout.seed[1]);
        ScriptedParkBuilder builder(gameState, context);
        StepTracker steps(builder);

        BuildGround(builder, steps, layout);
        BuildAccess(builder, steps, layout);
        BuildScenario(builder, steps, layout);
        BuildWater(builder, steps, layout);
        for (size_t i = 0; i < layout.pens.size(); i++)
            BuildPen(builder, steps, layout, layout.pens[i], i);
        BuildFurnishings(builder, steps, layout);
        BuildStaff(builder, steps, layout.staff);
        BuildResearch(builder, steps, layout);
        BuildFinish(builder, steps, layout);

        LayoutBuildResult result;
        result.park = builder.finish();
        if (!result.park.success)
        {
            result.errorPath = steps.failedPath().empty() ? "$" : steps.failedPath();
            return result;
        }
        if (const auto problem = CheckPensEnclosed(layout))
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

        const auto built = BuildLayoutPark(getGameState(), context, parsed.layout);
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
