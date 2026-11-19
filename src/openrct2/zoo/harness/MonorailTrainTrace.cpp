/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "MonorailTrainTrace.h"

#include "../../GameState.h"
#include "../../core/Json.hpp"
#include "../../drawing/Drawing.Sprite.h"
#include "../../drawing/G1Element.h"
#include "../../drawing/PaletteMap.h"
#include "../../drawing/RenderTarget.h"
#include "../../entity/EntityRegistry.h"
#include "../../interface/Viewport.h"
#include "../../paint/Paint.h"
#include "../../paint/PaintCallRecorder.h"
#include "../../paint/entity/Paint.Vehicle.h"
#include "../../ride/CarEntry.h"
#include "../../ride/RideEntry.h"
#include "../../ride/Vehicle.h"
#include "../../ride/VehicleSubpositionData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr double kYawDegrees = 360.0 / kYawFrames;
        constexpr double kYawFitToleranceDeg = 2.0;
        constexpr int32_t kCanvas = 200;
        constexpr int32_t kAnchor = kCanvas / 2;
        constexpr uint8_t kPitchUp12 = 1;
        constexpr uint8_t kPitchUp25 = 2;
        // A tick spends (velocity >> 10) * 42 distance units (Vehicle.TrackMotion.cpp) and every path step costs at
        // least 6554 (VehicleGeometry.cpp kSubpositionTranslationDistances: one unit straight up), and moves at most
        // one unit along each axis: so a tick moves a car at most distance / 6554 units on any axis. Whole steps are
        // bought with a carried remainder, and the step onto the next piece skips its predecessor's last point (a car
        // moved 190 to 192 over the turn's end): two more units than the velocity covers.
        constexpr int32_t kCheapestStepCost = 6554;
        constexpr int32_t kStepCarrySlack = 2;
        // Pieces by the paint-truth file's names.
        struct PieceName
        {
            TrackElemType piece;
            std::string_view name;
        };
        constexpr std::array<PieceName, 12> kPieceNames = { {
            { TrackElemType::beginStation, "beginStation" },
            { TrackElemType::middleStation, "middleStation" },
            { TrackElemType::endStation, "endStation" },
            { TrackElemType::flat, "flat" },
            { TrackElemType::leftQuarterTurn3Tiles, "leftQuarterTurn3Tiles" },
            { TrackElemType::rightQuarterTurn3Tiles, "rightQuarterTurn3Tiles" },
            { TrackElemType::flatToUp25, "flatToUp25" },
            { TrackElemType::up25, "up25" },
            { TrackElemType::up25ToFlat, "up25ToFlat" },
            { TrackElemType::flatToDown25, "flatToDown25" },
            { TrackElemType::down25, "down25" },
            { TrackElemType::down25ToFlat, "down25ToFlat" },
        } };

        std::optional<std::string> PathKey(TrackElemType piece, uint8_t direction)
        {
            for (const auto& entry : kPieceNames)
                if (entry.piece == piece)
                    return std::string(entry.name) + "/" + std::to_string(direction & 3);
            return std::nullopt;
        }

        double CircularMeanDeg(const std::vector<double>& angles)
        {
            double s = 0, c = 0;
            for (const auto a : angles)
            {
                s += std::sin(a * std::numbers::pi / 180.0);
                c += std::cos(a * std::numbers::pi / 180.0);
            }
            return std::atan2(s, c) * 180.0 / std::numbers::pi;
        }

        double AngleGapDeg(double a, double b)
        {
            return std::abs(std::fmod(std::fmod(a - b + 180.0, 360.0) + 360.0, 360.0) - 180.0);
        }

        // The decoded image: which group and rank it is, and its heading in 32 frames.
        struct DecodedImage
        {
            uint8_t group{ kNoGroup };
            uint8_t rank{};
            uint8_t yaw{};
        };

        DecodedImage DecodeImage(const CarEntry& car, uint32_t offset)
        {
            constexpr std::array<std::pair<CarGroup, SpriteGroupType>, 3> kGroups = { {
                { CarGroup::flat, SpriteGroupType::slopeFlat },
                { CarGroup::slopes12, SpriteGroupType::slopes12 },
                { CarGroup::slopes25, SpriteGroupType::slopes25 },
            } };
            const uint32_t image = car.baseImageId + offset;
            for (const auto& [group, type] : kGroups)
            {
                if (!car.groupEnabled(type))
                    continue;
                const uint32_t rotations = car.numRotationSprites(type);
                const uint32_t ranks = group == CarGroup::flat ? 1 : 2;
                const uint32_t first = car.groupImageId(type);
                const uint32_t count = car.baseNumFrames * rotations * ranks;
                if (image < first || image >= first + count)
                    continue;
                const uint32_t slot = (image - first) / car.baseNumFrames;
                return { static_cast<uint8_t>(group), static_cast<uint8_t>(slot / rotations),
                         static_cast<uint8_t>((slot % rotations) * (kYawFrames / rotations)) };
            }
            return {};
        }

        struct Canvas
        {
            std::array<std::array<Drawing::PaletteIndex, kCanvas>, kCanvas> bits{};
        };

        // The lowest row, relative to the anchor, of a pixel in the bogie ramp when `image` is drawn at the anchor.
        std::optional<int32_t> BogieBottomRow(uint32_t image)
        {
            auto canvas = std::make_unique<Canvas>();
            Drawing::RenderTarget rt = {
                .bits = &canvas->bits[0][0],
                .x = -kAnchor,
                .y = -kAnchor,
                .width = kCanvas,
                .height = kCanvas,
                .pitch = 0,
                .zoom_level = ZoomLevel{ 0 },
            };
            // The identity palette: the bogie ramp is quantised art, not a remap range (disablePainting).
            GfxDrawSpritePaletteSetSoftware(rt, ImageId(image), { 0, 0 }, Drawing::PaletteMap::GetDefault());
            std::optional<int32_t> lowest;
            for (int32_t y = 0; y < kCanvas; y++)
            {
                for (int32_t x = 0; x < kCanvas; x++)
                {
                    const auto index = static_cast<uint8_t>(canvas->bits[y][x]);
                    if (index >= kBogieFirstIndex && index < kBogieFirstIndex + kBogieShades)
                        lowest = y - kAnchor;
                }
            }
            return lowest;
        }

        // The projection's linear part for a view rotation, from the engine's own function (exact at 1024 units).
        struct Basis
        {
            double xx, xy, yx, yy, zy;
        };

        Basis BasisOf(int32_t rotation)
        {
            constexpr int32_t kUnit = 1024;
            const auto x = Translate3DTo2DWithZ(rotation, { kUnit, 0, 0 });
            const auto y = Translate3DTo2DWithZ(rotation, { 0, kUnit, 0 });
            const auto z = Translate3DTo2DWithZ(rotation, { 0, 0, kUnit });
            return { double(x.x) / kUnit, double(x.y) / kUnit, double(y.x) / kUnit, double(y.y) / kUnit,
                     double(z.y) / kUnit };
        }

        double ScreenRow(const Basis& basis, double x, double y, double z)
        {
            return basis.xy * x + basis.yy * y + basis.zy * z;
        }

        double Radians(double degrees)
        {
            return degrees * std::numbers::pi / 180.0;
        }

        // The lowest pixel row whose centre lies inside the convex `quad` (screen units, anchor relative), the way a
        // raster fills it: row r covers [r, r + 1) and its centre samples y = r + 0.5.
        std::optional<int32_t> LowestPixelRowInside(const std::array<std::pair<double, double>, 4>& quad)
        {
            double top = std::numeric_limits<double>::infinity(), bottom = -top;
            for (const auto& [x, y] : quad)
            {
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
            for (auto row = static_cast<int32_t>(std::floor(bottom)); row >= static_cast<int32_t>(std::floor(top)); row--)
            {
                const double y = row + 0.5;
                double left = std::numeric_limits<double>::infinity(), right = -left;
                for (size_t i = 0; i < quad.size(); i++)
                {
                    const auto& [x0, y0] = quad[i];
                    const auto& [x1, y1] = quad[(i + 1) % quad.size()];
                    if ((y0 <= y) == (y1 <= y))
                        continue;
                    const double x = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
                // A pixel centre inside [left, right] on this row.
                if (left <= right && std::ceil(left - 0.5) <= std::floor(right - 0.5))
                    return row;
            }
            return std::nullopt;
        }
    } // namespace

    // ---- the truth ----

    std::optional<MonorailTruth> MonorailTruth::Load(const std::string& path)
    {
        json_t root;
        try
        {
            root = Json::ReadFromFile(path);
        }
        catch (const std::exception&)
        {
            return std::nullopt;
        }
        if (!root.is_object() || !root.contains("paths") || !root["paths"].is_object())
            return std::nullopt;
        MonorailTruth truth;
        for (const auto& [key, points] : root["paths"].items())
        {
            if (!points.is_array())
                return std::nullopt;
            auto& out = truth._paths[key];
            for (const auto& p : points)
            {
                if (!p.is_array() || p.size() != 5)
                    return std::nullopt;
                out.push_back({ p[0].get<int32_t>(), p[1].get<int32_t>(), p[2].get<int32_t>(), p[3].get<int32_t>(),
                                p[4].get<int32_t>() });
            }
        }

        // The mean climb of the segments leaving a point at each engine pitch (the packager's measure).
        std::map<uint8_t, std::pair<double, int32_t>> climbs;
        for (const auto& [key, points] : truth._paths)
        {
            for (size_t i = 0; i + 1 < points.size(); i++)
            {
                const double run = std::hypot(points[i + 1].x - points[i].x, points[i + 1].y - points[i].y);
                if (run == 0)
                    continue;
                auto& [sum, n] = climbs[static_cast<uint8_t>(points[i].pitch)];
                sum += (points[i + 1].z - points[i].z) / run;
                n++;
            }
        }
        for (const auto& [pitch, acc] : climbs)
            truth._climb[pitch] = std::atan(acc.first / acc.second) * 180.0 / std::numbers::pi;

        // The yaw frame from the four flat pieces: heading = yaw0 + sense * 11.25 * yaw.
        std::vector<std::pair<int32_t, double>> runs;
        for (uint8_t d = 0; d < 4; d++)
        {
            const auto it = truth._paths.find("flat/" + std::to_string(d));
            if (it == truth._paths.end() || it->second.size() < 2)
                return std::nullopt;
            const auto& p = it->second;
            runs.emplace_back(p.front().yaw, std::atan2(p.back().y - p.front().y, p.back().x - p.front().x) * 180.0 / std::numbers::pi);
        }
        int32_t fits = 0;
        for (const int32_t sense : { 1, -1 })
        {
            std::vector<double> offsets;
            for (const auto& [yaw, heading] : runs)
                offsets.push_back(heading - sense * kYawDegrees * yaw);
            const double mean = CircularMeanDeg(offsets);
            if (std::all_of(offsets.begin(), offsets.end(), [&](double o) { return AngleGapDeg(o, mean) <= kYawFitToleranceDeg; }))
            {
                truth._yaw0 = mean;
                truth._yawSense = sense;
                fits++;
            }
        }
        if (fits != 1)
            return std::nullopt;
        return truth;
    }

    const std::vector<TruthPathPoint>* MonorailTruth::path(TrackElemType piece, uint8_t direction) const
    {
        const auto key = PathKey(piece, direction);
        if (!key.has_value())
            return nullptr;
        const auto it = _paths.find(*key);
        return it == _paths.end() ? nullptr : &it->second;
    }

    double MonorailTruth::climbDegrees(uint8_t pitch) const
    {
        const auto it = _climb.find(pitch);
        return it == _climb.end() ? 0.0 : it->second;
    }

    double MonorailTruth::headingDegrees(int32_t yaw) const
    {
        return _yaw0 + _yawSense * kYawDegrees * yaw;
    }

    // ---- sampling ----

    std::vector<CarSample> SampleTrain(const Ride& ride, uint32_t tick, uint8_t rotation)
    {
        std::vector<CarSample> out;
        auto& entities = getGameState().entities;
        const auto* entry = ride.getRideEntry();
        auto session = std::make_unique<PaintSession>();
        uint16_t index = 0;
        for (auto* vehicle = entities.getEntity<Vehicle>(ride.vehicles[0]); vehicle != nullptr;
             vehicle = vehicle->next_vehicle_on_train.IsNull() ? nullptr : entities.getEntity<Vehicle>(vehicle->next_vehicle_on_train))
        {
            CarSample s;
            s.tick = tick;
            s.car = index++;
            s.rotation = rotation;
            s.position = vehicle->getLocation();
            s.yaw = vehicle->orientation;
            s.pitch = static_cast<uint8_t>(vehicle->pitch);
            s.velocity = vehicle->velocity;
            s.trackLocation = vehicle->TrackLocation;
            s.trackType = static_cast<uint16_t>(vehicle->GetTrackType());
            s.trackDirection = vehicle->GetTrackDirection();
            s.trackProgress = vehicle->track_progress;

            if (entry != nullptr && vehicle->vehicle_type < std::size(entry->Cars))
            {
                const auto& car = entry->Cars[vehicle->vehicle_type];
                PaintCallRecorder recorder;
                session->rt.x = -100000;
                session->rt.y = -100000;
                session->rt.height = 200000;
                session->rt.width = 200000;
                session->CurrentRotation = rotation;
                session->QuadrantBackIndex = std::numeric_limits<uint32_t>::max();
                session->Recorder = &recorder;
                session->CurrentlyDrawnEntity = vehicle;
                session->SpritePosition = { s.position.x, s.position.y };
                session->InteractionType = ViewportInteractionItem::entity;
                PaintVehicle(*session, *vehicle, ((rotation << 3) + vehicle->orientation) & (kYawFrames - 1));
                session->Recorder = nullptr;
                for (const auto& call : recorder.calls())
                {
                    if (call.imageIndex < car.baseImageId || call.imageIndex >= car.baseImageId + car.numCarImages)
                        continue;
                    s.drawn = true;
                    s.image = call.imageIndex - car.baseImageId;
                    s.anchorZ = call.z;
                    const auto decoded = DecodeImage(car, s.image);
                    s.group = decoded.group;
                    s.rank = decoded.rank;
                    s.paintedYaw = decoded.yaw;
                    s.bogieBottomRow = BogieBottomRow(call.imageIndex);
                    break;
                }
            }
            out.push_back(s);
        }
        return out;
    }

    // ---- truth checks ----

    std::optional<CoordsXYZ> TruthPosition(const MonorailTruth& truth, const CarSample& sample)
    {
        const auto* path = truth.path(static_cast<TrackElemType>(sample.trackType), sample.trackDirection);
        if (path == nullptr || sample.trackProgress >= path->size())
            return std::nullopt;
        const auto& p = (*path)[sample.trackProgress];
        return CoordsXYZ{ sample.trackLocation.x + p.x, sample.trackLocation.y + p.y, sample.trackLocation.z + p.z };
    }

    std::optional<int32_t> ExpectedBogieBottomRow(const MonorailTruth& truth, const CarSample& sample)
    {
        const auto position = TruthPosition(truth, sample);
        if (!position.has_value() || sample.group == kNoGroup)
            return std::nullopt;
        double pitchDeg = 0.0;
        if (sample.group == static_cast<uint8_t>(CarGroup::slopes12))
            pitchDeg = truth.climbDegrees(kPitchUp12);
        else if (sample.group == static_cast<uint8_t>(CarGroup::slopes25))
            pitchDeg = truth.climbDegrees(kPitchUp25);
        if (sample.rank == 1)
            pitchDeg = -pitchDeg;
        // The image's own heading, taken out of the view rotation, is the car's heading in the world.
        const int32_t worldYaw = (sample.paintedYaw - 8 * sample.rotation + 4 * kYawFrames) % kYawFrames;
        const double heading = Radians(truth.headingDegrees(worldYaw));
        const double pitch = Radians(pitchDeg);
        const auto basis = BasisOf(sample.rotation);
        const double anchorRow = ScreenRow(basis, sample.position.x, sample.position.y, sample.anchorZ);

        const double anchorX = basis.xx * sample.position.x + basis.yx * sample.position.y;
        const double railZ = -static_cast<double>(kRailTopBelowPath);
        std::optional<int32_t> lowest;
        for (const double centre : { kBogieX, -kBogieX })
        {
            // The bogie's contact patch, posed on the path point and projected: a convex quad on screen.
            std::array<std::pair<double, double>, 4> quad{};
            size_t corner = 0;
            for (const auto& [along, across] : { std::pair{ -kBogieHalfLength, -kBogieHalfWidth },
                                                 std::pair{ kBogieHalfLength, -kBogieHalfWidth },
                                                 std::pair{ kBogieHalfLength, kBogieHalfWidth },
                                                 std::pair{ -kBogieHalfLength, kBogieHalfWidth } })
            {
                const double x = centre + along;
                const double px = x * std::cos(pitch) - railZ * std::sin(pitch);
                const double pz = x * std::sin(pitch) + railZ * std::cos(pitch);
                const double wx = position->x + px * std::cos(heading) - across * std::sin(heading);
                const double wy = position->y + px * std::sin(heading) + across * std::cos(heading);
                const double wz = position->z + pz;
                quad[corner++] = { basis.xx * wx + basis.yx * wy - anchorX, ScreenRow(basis, wx, wy, wz) - anchorRow };
            }
            if (const auto row = LowestPixelRowInside(quad); row.has_value())
                lowest = lowest.has_value() ? std::max(*lowest, *row) : *row;
        }
        return lowest;
    }

    std::vector<std::string> TrainAnchorViolations(
        const MonorailTruth& truth, const CarSample& sample, int32_t positionTolerance, int32_t rowTolerance,
        std::optional<int32_t>* errorRow)
    {
        std::vector<std::string> out;
        const std::string where = "tick " + std::to_string(sample.tick) + " car " + std::to_string(sample.car) + " rotation "
            + std::to_string(sample.rotation) + ": ";
        const auto position = TruthPosition(truth, sample);
        if (!position.has_value())
        {
            out.push_back(where + "no truth path for piece " + std::to_string(sample.trackType) + "/"
                          + std::to_string(sample.trackDirection) + " progress " + std::to_string(sample.trackProgress));
            return out;
        }
        const auto step = std::max(
            { std::abs(position->x - sample.position.x), std::abs(position->y - sample.position.y),
              std::abs(position->z - sample.position.z) });
        if (step > positionTolerance)
            out.push_back(where + "the car is " + std::to_string(step) + " units off the engine's path point");
        if (!sample.drawn)
            return out;
        if (!sample.bogieBottomRow.has_value())
        {
            out.push_back(where + "no bogie pixel in the image drawn");
            return out;
        }
        const auto expected = ExpectedBogieBottomRow(truth, sample);
        if (!expected.has_value())
            return out;
        const int32_t error = *sample.bogieBottomRow - *expected;
        if (errorRow != nullptr)
            *errorRow = error;
        if (std::abs(error) > rowTolerance)
            out.push_back(
                where + "bogie bottom at row " + std::to_string(*sample.bogieBottomRow) + ", the rail line puts it at "
                + std::to_string(*expected));
        return out;
    }

    // ---- the trace ----

    int32_t UnitsPerTick(int32_t velocity)
    {
        const int32_t distance = ((std::abs(velocity) >> 10) * 42);
        return distance / kCheapestStepCost + kStepCarrySlack;
    }

    std::vector<std::string> TrainTraceViolations(const std::vector<std::vector<CarSample>>& ticks)
    {
        constexpr size_t kMaxReported = 8;
        std::vector<std::string> out;
        const auto report = [&out](std::string message) {
            if (out.size() < kMaxReported)
                out.push_back(std::move(message));
        };
        std::map<uint16_t, bool> everDrawn;
        std::map<uint16_t, bool> hiddenSince; // drawn, then not drawn: a later drawing is a flicker
        for (size_t t = 0; t < ticks.size(); t++)
        {
            for (const auto& s : ticks[t])
            {
                const std::string where = "tick " + std::to_string(s.tick) + " car " + std::to_string(s.car) + ": ";
                if (!s.drawn)
                    report(where + "not drawn");
                if (s.drawn && everDrawn[s.car] && hiddenSince[s.car])
                    report(where + "visible, hidden, visible");
                if (!s.drawn && everDrawn[s.car])
                    hiddenSince[s.car] = true;
                everDrawn[s.car] = everDrawn[s.car] || s.drawn;
                if (t == 0 || s.car >= ticks[t - 1].size())
                    continue;
                const auto& before = ticks[t - 1][s.car];
                const int32_t dt = static_cast<int32_t>(s.tick - before.tick);
                if (dt <= 0)
                    continue;
                const auto step = std::max(
                    { std::abs(s.position.x - before.position.x), std::abs(s.position.y - before.position.y),
                      std::abs(s.position.z - before.position.z) });
                // Only the leading car integrates a velocity; the others follow it at their spacing.
                const auto fastest = std::max(UnitsPerTick(ticks[t][0].velocity), UnitsPerTick(ticks[t - 1][0].velocity));
                if (step > dt * fastest)
                    report(where + "moved " + std::to_string(step) + " units in " + std::to_string(dt) + " ticks, at most "
                           + std::to_string(dt * fastest) + " at its velocity");
                const int32_t turn = std::abs(s.yaw - before.yaw);
                const int32_t turnWrapped = std::min(turn, kYawFrames - turn);
                if (turnWrapped > dt)
                    report(where + "yaw turned " + std::to_string(turnWrapped) + " frames in " + std::to_string(dt) + " ticks");
            }
        }
        return out;
    }
} // namespace OpenRCT2::Zoo
