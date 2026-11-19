/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

// M22b: the zoo monorail train, sampled every tick for the vehicle-anchor test (ZooVehicleAnchorTests) and the m22b
// tour. A sample is what the game says (the car's position, heading, pitch and the track piece it rides) and what it
// draws: the car is painted through the engine's own vehicle painter into a PaintCallRecorder, the image it names is
// decoded from the loaded object, and the lowest pixel of its bogies is measured, relative to the screen anchor the
// painter draws the image at. The checks compare those numbers with absolute truth only: the engine's path table
// (docs/zoo/audit/m22b-monorail-paint-truth.json) and the engine's projection, never one sprite with another.

#include "../../ride/Ride.h"
#include "../../ride/ted/TrackElemType.h"
#include "../../world/Location.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2::Zoo
{
    // The bogies' contact patch in the car's frame (x forward, y left, game units): the same numbers as
    // tools/zoo-art/models/monorail_car_parts.py (BOGIE_X, BOGIE_HALF_LENGTH, BOGIE_HALF_WIDTH), whose running faces
    // lie RAIL_TOP_BELOW_PATH (tools/zoo-art/zoo_common.py, D-3225) under the car's engine path point.
    constexpr double kBogieX = 10.0;
    constexpr double kBogieHalfLength = 4.0;
    constexpr double kBogieHalfWidth = 3.0;
    constexpr int32_t kRailTopBelowPath = 0;

    // The palette ramp the bogies alone use (models/monorail_car_parts.py BOGIE_RAMP; tools/zoo-art/zoo_palette.py
    // RAMP_FIRST 10, 12 shades a ramp): palette indices kBogieFirstIndex..kBogieFirstIndex + 11.
    constexpr uint8_t kBogieRamp = 9;
    constexpr uint8_t kBogieFirstIndex = 10 + 12 * kBogieRamp;
    constexpr uint8_t kBogieShades = 12;

    constexpr uint8_t kYawFrames = 32;
    constexpr uint8_t kNoGroup = 255;

    // The car's image groups, in the order the object lays them out.
    enum class CarGroup : uint8_t
    {
        flat,
        slopes12,
        slopes25,
    };

    struct CarSample
    {
        uint32_t tick{};
        uint16_t car{};          // index along the train
        uint8_t rotation{};      // view rotation painted
        CoordsXYZ position;      // where the game has the car
        uint8_t yaw{};           // the car's own heading, 0..31
        uint8_t pitch{};         // VehiclePitch
        int32_t velocity{};      // Vehicle::velocity
        CoordsXYZ trackLocation; // the piece's origin and base z
        uint16_t trackType{};    // TrackElemType
        uint8_t trackDirection{};
        uint16_t trackProgress{};
        bool drawn{};             // the painter drew one of the car's images
        uint32_t image{};         // its offset from the car's first image
        uint8_t group{ kNoGroup }; // CarGroup, from the offset
        uint8_t rank{};            // 0 or 1 within the group (up / down)
        uint8_t paintedYaw{};      // the image's heading in 32 frames, view rotation included
        int32_t anchorZ{};         // the z the painter drew the image at
        // The lowest pixel of the image drawn in the bogie ramp, in screen rows below the anchor (negative: above);
        // nothing when no bogie pixel is visible.
        std::optional<int32_t> bogieBottomRow;
    };

    // The engine's path table for the monorail (the paint-truth file's "paths").
    struct TruthPathPoint
    {
        int32_t x{}, y{}, z{}, yaw{}, pitch{};
    };

    class MonorailTruth
    {
    public:
        // Reads the paint-truth file; nothing when it is missing or malformed.
        static std::optional<MonorailTruth> Load(const std::string& path);

        const std::vector<TruthPathPoint>* path(TrackElemType piece, uint8_t direction) const;
        // The mean climb, degrees, of the path segments that leave a point at engine pitch `pitch` (VehiclePitch).
        double climbDegrees(uint8_t pitch) const;
        // The heading, degrees, of a car at yaw frame `yaw` (0..31) in world atan2(y, x).
        double headingDegrees(int32_t yaw) const;

    private:
        std::map<std::string, std::vector<TruthPathPoint>> _paths;
        std::map<uint8_t, double> _climb;
        double _yaw0{};
        int32_t _yawSense{ 1 };
        friend struct MonorailTruthBuilder;
    };

    // Paints and measures every car of `ride`'s first train in view rotation `rotation`. Needs graphics on
    // (gOpenRCT2NoGraphics false when the objects were loaded), so the object's images exist.
    std::vector<CarSample> SampleTrain(const Ride& ride, uint32_t tick, uint8_t rotation);

    // Where the bogie bottoms should be: the lowest screen row below the anchor whose pixel centre lies on the bogies'
    // contact patches, posed on the truth's path point for the car's piece, direction and progress at the heading and
    // pitch of the image drawn (the patches' quads, projected with the engine's projection). The anchor is where the
    // painter drew the image (the car's position, the recorded z). Nothing when the truth has no path for it.
    std::optional<int32_t> ExpectedBogieBottomRow(const MonorailTruth& truth, const CarSample& sample);

    // The engine's path point for the car's piece, direction and progress, in world units.
    std::optional<CoordsXYZ> TruthPosition(const MonorailTruth& truth, const CarSample& sample);

    // Trace checks, over one train's samples per tick (each inner vector is one tick's cars, in train order, ticks in
    // order but not necessarily consecutive). Each returns the violations it found, empty when it holds.
    //   - every car is drawn every tick, and none goes visible, hidden, visible;
    //   - a car moves at most what its velocity covers in the ticks between two samples;
    //   - a car's yaw changes by at most one frame per tick.
    std::vector<std::string> TrainTraceViolations(const std::vector<std::vector<CarSample>>& ticks);

    // Absolute checks of one sample against the truth: the car sits on the engine's path point within `positionTolerance`
    // units, and its bogies' lowest pixel is within `rowTolerance` screen rows of ExpectedBogieBottomRow. `errorRow`
    // receives the signed row error when measured.
    std::vector<std::string> TrainAnchorViolations(
        const MonorailTruth& truth, const CarSample& sample, int32_t positionTolerance, int32_t rowTolerance,
        std::optional<int32_t>* errorRow = nullptr);

    // The most world units a car moves along any axis in one tick at `velocity`, rounded up
    // (Vehicle.TrackMotion.cpp: (velocity >> 10) * 42 distance units a tick, at least 6554 to a path step).
    int32_t UnitsPerTick(int32_t velocity);
} // namespace OpenRCT2::Zoo
