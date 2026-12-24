// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ride_smoothing.hpp"
#include "vehicle.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool result, const char *message) {
    if (!result)
        throw std::runtime_error(message);
}
struct MotionCheck {
    RideSmoothing ride;
    PodVisualOffsets offsets;
    Vec3 eye{.000609f, -.184844f, .40784f};
    float raw = 0, smooth = 0, rawVelocity = 0, smoothVelocity = 0, maxRawKick = 0, maxSmoothKick = 0,
          maxOffset = 0;
    void reset(const PracticeVehicle &car) {
        raw = smooth = seatedViewPosition(podBodyPose(car.position, car.forward, car.up), offsets, eye).y;
        ride.reset(raw);
    }
    void step(const PracticeVehicle &car) {
        auto body = podBodyPose(car.position, car.forward, car.up);
        float next = seatedViewPosition(body, offsets, eye).y;
        ride.step(next, 1. / 120, 2);
        auto rendered = ride.apply(body, offsets, eye, 1);
        float filtered = seatedViewPosition(rendered, offsets, eye).y;
        require(rendered.m[12] == body.m[12] && rendered.m[14] == body.m[14],
                "Suspension changed horizontal travel");
        for (int i = 0; i < 12; ++i)
            require(rendered.m[i] == body.m[i], "Suspension changed steering/body rotation");
        float rv = (next - raw) * 120, sv = (filtered - smooth) * 120;
        maxRawKick = std::max(maxRawKick, std::abs(rv - rawVelocity) * 50);
        maxSmoothKick = std::max(maxSmoothKick, std::abs(sv - smoothVelocity) * 50);
        maxOffset = std::max(maxOffset, std::abs(next - filtered) * 50);
        raw = next;
        smooth = filtered;
        rawVelocity = rv;
        smoothVelocity = sv;
    }
};
int main(int argc, char **argv) {
    try {
        if (argc < 2)
            throw std::runtime_error("Expected game executable");
        auto stats = readPodStats(argv[1], 0);
        std::cout << "hover=" << stats.hoverHeight << " radius=" << stats.intersectRadius << '\n';
        for (float slope : {0.f, .01f, .03f, .05f, .1f, -.01f, -.03f, -.05f, -.1f}) {
            std::vector<CollisionTriangle> triangles;
            auto quad = [&](float y0, float z0, float y1, float z1) {
                Vec3 a = gameToVR({-10000, y0, z0}), b = gameToVR({10000, y0, z0}),
                     c = gameToVR({10000, y1, z1}), d = gameToVR({-10000, y1, z1});
                triangles.push_back({a, b, c, 0, 3});
                triangles.push_back({a, c, d, 0, 3});
            };
            quad(-10000, 0, 2000, 0);
            quad(2000, 0, 3000, 1000 * slope);
            quad(3000, 1000 * slope, 10000, 1000 * slope);
            CollisionWorld world(std::move(triangles));
            TrackQueries query(world);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            car.reset(query, {0, 0, 20}, {0, 1, 0});
            float maxDrop = 0, maxZKick = 0, lastVz = 0;
            int peakStep = 0;
            MotionCheck view;
            view.offsets = readPodVisualOffsets(argv[1], 0);
            view.reset(car);
            for (int i = 0; i < 2400 && !car.needsReset && car.position.y < 5000; ++i) {
                auto p = car.position;
                float speed = car.speed;
                car.step(query, {1, 0, false}, 1. / 120);
                view.step(car);
                float vz = (car.position.z - p.z) * 120, kick = std::abs(vz - lastVz);
                if (kick > maxZKick) {
                    maxZKick = kick;
                    peakStep = i;
                }
                maxDrop = std::max(maxDrop, speed - car.speed);
                lastVz = vz;
            }
            std::cout << "slope=" << slope << " wall_events=" << car.wallEvents
                      << " damage=" << car.damageState().totalDamage << " reset=" << car.needsReset
                      << " speed_drop=" << maxDrop << " vertical_kick=" << maxZKick
                      << " peak_step=" << peakStep << " y=" << car.position.y << '\n';
            std::cout << " eye_velocity_step_mps=" << view.maxRawKick << " smoothed=" << view.maxSmoothKick
                      << " suspension_offset_m=" << view.maxOffset << '\n';
            require(!car.needsReset && car.wallEvents == 0 && car.damageState().totalDamage == 0,
                    "Gentle road transition generated a crash/wall hit");
            require(view.maxSmoothKick < view.maxRawKick * .6f,
                    "Suspension failed to soften slope transition");
            require(view.maxOffset < .6f, "Gentle road suspension displaced pod too far");
        }
        if (argc > 2) {
            auto track = loadTrack(argv[2]);
            CollisionWorld world(std::move(track.collision));
            TrackQueries query(world);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            auto start = track.spline.front();
            car.reset(query, vrToGame(start.p), vrToGame(start.out - start.p));
            MotionCheck view;
            view.offsets = readPodVisualOffsets(argv[1], 0);
            view.reset(car);
            for (int i = 0; i < 3600 && !car.needsReset; ++i) {
                car.step(query, {1, 0, false}, 1. / 120);
                view.step(car);
            }
            std::cout << "Boonta straight-input sample: eye_velocity_step_mps=" << view.maxRawKick
                      << " smoothed=" << view.maxSmoothKick << " offset_m=" << view.maxOffset
                      << " wall_events=" << car.wallEvents << '\n';
            require(view.maxSmoothKick < view.maxRawKick * .6f,
                    "Boonta sample did not reduce vertical jolts");
        }
        // Off/reset and a sustained slope must not cause drift or a permanent seat-height change.
        RideSmoothing filter;
        filter.reset(123.5f);
        require(filter.interpolatedHeight(0) == 123.5f && filter.interpolatedHeight(1) == 123.5f,
                "Reset retained old suspension state");
        filter.step(124, 1. / 120, 0);
        require(filter.interpolatedHeight(1) == 124, "Off did not follow target exactly");
        for (int i = 1; i <= 1200; ++i)
            filter.step(124 + i / 120.f, 1. / 120, 2);
        require(std::abs(filter.interpolatedHeight(1) - 134) < .0001f, "Suspension lags a sustained climb");
        for (int i = 0; i < 1200; ++i)
            filter.step(134, 1. / 120, 2);
        require(std::abs(filter.interpolatedHeight(1) - 134) < .0001f,
                "Suspension changed stationary eye height");
        std::cout << "Road transition and ride suspension tests passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
