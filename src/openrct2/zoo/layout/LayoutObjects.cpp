/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../../object/ObjectRepository.h"
#include "../../object/ObjectTypes.h"
#include "LayoutInternal.h"

#include <optional>
#include <string_view>

namespace OpenRCT2::Zoo::Layout
{
    using namespace Detail;

    namespace
    {
        constexpr std::string_view kSpeciesPrefix = "zoo.animal.";

        class ObjectChecker
        {
        public:
            explicit ObjectChecker(const IObjectRepository& repository)
                : _repository(repository)
            {
            }

            // The object at `path` must exist and, when `type` is given, be of that type.
            void check(const std::string& path, const std::string& id, std::optional<ObjectType> type, std::string_view what)
            {
                const auto* item = _repository.FindObject(id);
                if (item == nullptr)
                    add(path, "unknown object \"" + id + "\"");
                else if (type.has_value() && item->Type != *type)
                    add(path, "\"" + id + "\" is not " + std::string(what));
            }

            void checkSpecies(const std::string& path, const std::string& id)
            {
                const auto* item = _repository.FindObject(id);
                if (item == nullptr)
                    add(path, "unknown species \"" + id + "\"");
                else if (item->Type != ObjectType::animal || id.rfind(kSpeciesPrefix, 0) != 0)
                    add(path, "\"" + id + "\" is not an animal species (zoo.animal.*)");
            }

            void checkSpeciesList(const std::string& path, const std::vector<std::string>& ids)
            {
                for (size_t i = 0; i < ids.size(); i++)
                    checkSpecies(IndexPath(path, i), ids[i]);
            }

            void checkEach(
                const std::string& path, const std::vector<std::string>& ids, ObjectType type, std::string_view what)
            {
                for (size_t i = 0; i < ids.size(); i++)
                    check(IndexPath(path, i), ids[i], type, what);
            }

            std::vector<LayoutError> take()
            {
                return std::move(_errors);
            }

        private:
            void add(const std::string& path, std::string message)
            {
                if (_errors.size() < kMaxLayoutErrors)
                    _errors.push_back({ path, std::move(message) });
            }

            const IObjectRepository& _repository;
            std::vector<LayoutError> _errors;
        };

        void CheckPens(const ParkLayout& layout, ObjectChecker& checker)
        {
            for (size_t i = 0; i < layout.pens.size(); i++)
            {
                const auto& pen = layout.pens[i];
                const auto path = IndexPath("$.pens", i);
                checker.check(path + ".barrier", pen.barrier, ObjectType::walls, "a wall");
                if (pen.gate.has_value())
                    checker.check(path + ".gate.object", pen.gate->object, ObjectType::walls, "a wall");
                if (!pen.surface.empty())
                    checker.check(path + ".surface", pen.surface, ObjectType::terrainSurface, "a terrain surface");
                if (pen.pool.has_value() && pen.pool->glass.has_value())
                    checker.check(path + ".pool.glass", kLayoutGlassObject, ObjectType::walls, "a wall");
                for (size_t a = 0; a < pen.animals.size(); a++)
                    checker.checkSpecies(IndexPath(path + ".animals", a) + ".species", pen.animals[a].species);
            }
        }

        void CheckResearch(const ParkLayout& layout, ObjectChecker& checker)
        {
            checker.checkEach(
                "$.research.uninventedSceneryGroups", layout.research.uninventedSceneryGroups, ObjectType::sceneryGroup,
                "a scenery group");
            for (size_t i = 0; i < layout.research.steps.size(); i++)
            {
                const auto& step = layout.research.steps[i];
                const auto path = IndexPath("$.research.steps", i) + (step.isAnimals ? ".animals" : ".rides");
                if (step.isAnimals)
                {
                    checker.checkSpeciesList(path + ".invented", step.invented);
                    checker.checkSpeciesList(path + ".uninvented", step.uninvented);
                }
                else
                {
                    checker.checkEach(path + ".invented", step.invented, ObjectType::ride, "a ride or stall");
                    checker.checkEach(path + ".uninvented", step.uninvented, ObjectType::ride, "a ride or stall");
                }
            }
        }
    } // namespace

    std::vector<LayoutError> CheckLayoutObjects(const ParkLayout& layout, const IObjectRepository& repository)
    {
        ObjectChecker checker(repository);
        checker.checkSpeciesList("$.unloadSpecies", layout.unloadSpecies);
        for (size_t i = 0; i < layout.objects.size(); i++)
            checker.check(IndexPath("$.objects", i), layout.objects[i], std::nullopt, "");
        checker.checkEach("$.sceneryGroups", layout.sceneryGroups, ObjectType::sceneryGroup, "a scenery group");
        CheckPens(layout, checker);
        for (size_t i = 0; i < layout.scenery.size(); i++)
            checker.check(IndexPath("$.scenery", i) + ".object", layout.scenery[i].object, ObjectType::smallScenery, "a small scenery object");
        for (size_t i = 0; i < layout.pathAdditions.size(); i++)
            checker.check(
                IndexPath("$.pathAdditions", i) + ".object", layout.pathAdditions[i].object, ObjectType::pathAdditions,
                "a footpath addition");
        for (size_t i = 0; i < layout.shops.size(); i++)
            checker.check(IndexPath("$.shops", i) + ".object", layout.shops[i].object, ObjectType::ride, "a ride or stall");
        CheckResearch(layout, checker);
        return checker.take();
    }
} // namespace OpenRCT2::Zoo::Layout
