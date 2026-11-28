/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// D-3653: the swimmer set and the walker set are computed from the committed objects (data/zoo/objects/zoo.animal.*), so
// a species that gains a swim gait, or a new walker, is covered by the sprite and soak checks without anyone editing a
// list. The hand-kept lists in ZooTestData.h must match (ZooSwimRoster).

#include "ZooTestData.h"

#include <algorithm>
#include <filesystem>
#include <openrct2/core/Json.hpp>
#include <openrct2/zoo/object/AnimalObject.h>
#include <string>
#include <vector>

namespace OpenRCT2::ZooTest
{
    struct RosterEntry
    {
        std::string id;
        bool isDisplayOnly{}; // the legacy `aquarium` block or `displayOnly` (M27)
        bool flies{};
        bool swims{};
        bool wades{}; // `habitat.wades` (D-3590)
    };

    // Every committed zoo.animal.* object, read straight from its object.json (usable at static-init time, so gtest
    // parameter lists can be derived from it); sorted by id. An unreadable object is left out, and the roster tests that
    // compare it with the hand-kept lists then fail.
    inline std::vector<RosterEntry> CommittedAnimalRoster()
    {
        std::vector<RosterEntry> roster;
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(std::string(ZOO_SOURCE_DATA_DIR) + "/objects", error))
        {
            const auto id = entry.path().filename().string();
            if (id.rfind("zoo.animal.", 0) != 0)
                continue;
            try
            {
                const auto root = Json::ReadFromFile(CommittedObjectJsonPath(id));
                const auto& properties = root.at("properties");
                const auto gait = [&](const char* name) {
                    return properties.contains("gaits") ? properties["gaits"].value(name, 0.0) : 0.0;
                };
                const bool wades = properties.contains("habitat") && properties["habitat"].value("wades", false);
                roster.push_back({ id, properties.contains("aquarium") || properties.value("displayOnly", false), gait("fly") > 0, gait("swim") > 0, wades });
            }
            catch (const std::exception&)
            {
            }
        }
        std::sort(roster.begin(), roster.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        return roster;
    }

    // The committed species that walk: not display-only, not fliers.
    inline std::vector<std::string> WalkerIdsFromData()
    {
        std::vector<std::string> ids;
        for (const auto& entry : CommittedAnimalRoster())
            if (!entry.isDisplayOnly && !entry.flies)
                ids.push_back(entry.id);
        return ids;
    }

    // The committed species with a swim gait.
    inline std::vector<std::string> SwimmerIdsFromData()
    {
        std::vector<std::string> ids;
        for (const auto& entry : CommittedAnimalRoster())
            if (entry.swims)
                ids.push_back(entry.id);
        return ids;
    }

    // D-3652: the committed species that wade, with no swim gait (a swimmer that wades is a swimmer). Their swim slot holds
    // the wade pose they show standing in shallows, so it needs art of its own as a swimmer's does.
    inline std::vector<std::string> WaderIdsFromData()
    {
        std::vector<std::string> ids;
        for (const auto& entry : CommittedAnimalRoster())
            if (entry.wades && !entry.swims)
                ids.push_back(entry.id);
        return ids;
    }

    // The animation frames per age and view of a swimmer: eight frames, appended with its own art (D-3660).
    constexpr uint8_t kSwimFrames = 8;

    // Why a species' swim frames are not its own, empty when they are. A species whose object has no swim block silently
    // gets its walk frames in the swim slot (D-3104); that is right for a non-swimmer and a flier, and a defect for a
    // swimmer, which would swim on walk frames drawn on top of the water.
    inline std::vector<std::string> SwimFallbackProblems(const Zoo::AnimalObject& animal)
    {
        std::vector<std::string> problems;
        for (const auto stage : { Zoo::LifeStage::adult, Zoo::LifeStage::juvenile })
        {
            const auto age = stage == Zoo::LifeStage::adult ? "adult" : "juvenile";
            if (animal.getFrameCount(Zoo::AnimalAnimation::swim) != kSwimFrames)
                problems.push_back(std::string(age) + ": swim has " + std::to_string(animal.getFrameCount(Zoo::AnimalAnimation::swim)) + " frames");
            for (uint8_t frame = 0; frame < kSwimFrames; frame++)
            {
                for (uint8_t view = 0; view < Zoo::AnimalObject::kNumViews; view++)
                {
                    if (animal.getRelativeImage(Zoo::AnimalAnimation::swim, frame, view, stage)
                        == animal.getRelativeImage(Zoo::AnimalAnimation::walk, frame, view, stage))
                    {
                        problems.push_back(
                            std::string(age) + " frame " + std::to_string(frame) + " view " + std::to_string(view)
                            + ": the swim image is the walk image");
                    }
                }
            }
        }
        return problems;
    }
} // namespace OpenRCT2::ZooTest
