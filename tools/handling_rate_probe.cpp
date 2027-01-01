// SPDX-License-Identifier: AGPL-3.0-or-later
// Drives the same manoeuvres at several step rates. At 30 steps a second the
// port is the original's own arithmetic, so other rates should match that column.
#include "vehicle.hpp"
#include <cstdio>
#include <cstdlib>
using namespace rq;
namespace {
constexpr float rad = 57.29578f;
PodStats stats;
PodVisualOffsets offsets;
void quad(std::vector<CollisionTriangle> &out, Vec3 a, Vec3 b, Vec3 c, Vec3 d, int mesh) {
    auto add = [&](Vec3 x, Vec3 y, Vec3 z) { out.push_back({gameToVR(x), gameToVR(y), gameToVR(z), 0, 3, 0, uint32_t(mesh), 0, 0}); };
    add(a, b, c); add(a, c, d);
}
std::vector<CollisionTriangle> flat(float from = -4000, float to = 40000, float z = 0, int mesh = 1) {
    std::vector<CollisionTriangle> t;
    quad(t, {-20000, from, z}, {20000, from, z}, {20000, to, z}, {-20000, to, z}, mesh);
    return t;
}
struct Run {
    CollisionWorld world; TrackQueries road; PracticeVehicle car; int hz;
    Run(std::vector<CollisionTriangle> t, int rate, float z = 20) : world(t), road(world), car(stats, offsets), hz(rate) {
        if (!car.reset(road, {0, 0, z}, {0, 1, 0})) throw std::runtime_error("spawn");
    }
    void drive(DrivingInput in, double seconds) {
        for (int n = 0; n < int(std::lround(seconds * hz)); ++n) car.step(road, in, 1. / hz);
    }
    float bank() const { return std::asin(std::clamp(cross(car.forward, car.up).z, -1.f, 1.f)) * rad; }
    float pitch() const { return std::asin(std::clamp(car.forward.z, -1.f, 1.f)) * rad; }
};
DrivingInput full() { DrivingInput in; in.throttle = 1; return in; }
}
int main(int argc, char **argv) {
    const unsigned pod = argc > 2 ? std::atoi(argv[2]) : 0;
    stats = readPodStats(argv[1], pod); offsets = readPodVisualOffsets(argv[1], pod);
    std::printf("pod %u\n", pod);
    for (int hz : {30, 60, 120}) {
        std::printf("---- %d Hz\n", hz);
        { Run r(flat(), hz); std::printf("speed 1,2,4,8 s:");
          for (double s : {1., 1., 2., 4.}) { r.drive(full(), s); std::printf(" %.1f", r.car.speed); }
          auto in = full(); in.brake = true; in.throttle = 0; r.drive(in, .5); std::printf(" | brake .5s %.1f", r.car.speed);
          r.drive(in, .5); std::printf(" 1s %.1f\n", r.car.speed); }
        { Run r(flat(), hz); r.drive(full(), 6); auto in = full(); in.pitch = 1; r.drive(in, 1.3); in.boost = true; r.drive(in, .1); in.boost=false; in.pitch=0;
          r.drive(in, 1); std::printf("boost: speed after 1s %.1f", r.car.speed); r.drive(in, 1.5); std::printf(" 2.5s %.1f heat %.1f boosts %u\n", r.car.speed, r.car.heatState().temperature, r.car.boostEvents); }
        { Run r(flat(), hz); r.drive(full(), 4); auto in = full(); in.manualTilt = 1; std::printf("roll held .1 .2 .4 1 s:");
          for (double s : {.1, .1, .2, .6}) { r.drive(in, s); std::printf(" %.1f", r.bank()); }
          std::printf(" | released .1 .2 .4:"); for (double s : {.1, .1, .2}) { r.drive(full(), s); std::printf(" %.1f", r.bank()); } std::puts(""); }
        { Run r(flat(), hz); r.drive(full(), 4); auto in = full(); in.steering = 1; std::printf("turn bank .1 .2 .4 1 s:");
          for (double s : {.1, .1, .2, .6}) { r.drive(in, s); std::printf(" %.1f", r.bank()); }
          std::printf(" | pos %.1f %.1f heading %.1f speed %.1f\n", r.car.position.x, r.car.position.y, std::atan2(-r.car.forward.x, r.car.forward.y) * rad, r.car.speed); }
        { // 12 degree climb, then a crest back to level.
          const float rise = std::tan(12 / rad) * 1200; auto t = flat(-4000, 3000);
          quad(t, {-20000, 3000, 0}, {20000, 3000, 0}, {20000, 4200, rise}, {-20000, 4200, rise}, 2);
          auto top = flat(4200, 40000, rise, 3); t.insert(t.end(), top.begin(), top.end());
          Run r(t, hz); double time = 0; while (r.car.position.y < 3000 && time < 20) { r.drive(full(), 1. / hz); time += 1. / hz; }
          std::printf("ramp at y=3000 t %.2f pitch .1.. :", time);
          for (int n = 0; n < 12; ++n) { r.drive(full(), .2); std::printf(" %.0f:%.1f/%.1f", r.car.position.y, r.pitch(), r.car.position.z); }
          std::printf(" damage %.3f\n", r.car.damageState().totalDamage); }
        for (float nose : {0.f, -1.f, 1.f}) { // 300 unit drop
          auto t = flat(-4000, 3000, 300); auto low = flat(3000, 60000, 0, 2); t.insert(t.end(), low.begin(), low.end());
          Run r(t, hz, 320);
          auto in = full(); double time = 0; while (r.car.position.y < 3000 && time < 20) { r.drive(in, 1. / hz); time += 1. / hz; }
          in.pitch = nose; std::printf("drop nose %+.0f height/pitch:", nose);
          for (int n = 0; n < 10; ++n) { r.drive(in, .3); std::printf(" %.0f/%.0f", r.car.position.z, r.pitch()); }
          std::printf(" y %.0f damage %.3f\n", r.car.position.y, r.car.damageState().totalDamage); }
        { // Sideways slope, 15 degrees
          std::vector<CollisionTriangle> t; const float k = std::tan(15 / rad);
          quad(t, {-20000, -4000, -20000 * k}, {20000, -4000, 20000 * k}, {20000, 40000, 20000 * k}, {-20000, 40000, -20000 * k}, 1);
          Run r(t, hz); r.drive(full(), 3); std::printf("side slope 3s x %.1f y %.1f heading %.1f speed %.1f", r.car.position.x, r.car.position.y, std::atan2(-r.car.forward.x, r.car.forward.y) * rad, r.car.speed);
          std::printf(" slopeV %.2f\n", length(r.car.motionState().slopeVelocity)); }
        for (float angle : {3.f, 8.f, 15.f, 25.f, 35.f, 50.f, 90.f}) for (int held = 0; held < (angle < 20 ? 2 : 1); ++held) {
          float damage = 0, speed = 0, minimum = 0; int crash = 0, events = 0; const int trials = 24;
          for (int n = 0; n < trials; ++n) {
            auto t = flat(); const float s = std::sin(angle / rad), c = std::cos(angle / rad), y = 2500 + n * 2.3f;
            const Vec3 a{s * 9000, y + c * 9000, -500}, b{-s * 9000, y - c * 9000, -500}; const Vec3 up{0, 0, 3000};
            quad(t, a, b, b + up, a + up, 9);
            Run r(t, hz); double time = 0; while (!r.car.wallEvents && time < 12 && !r.car.needsReset) { r.drive(full(), 1. / hz); time += 1. / hz; }
            float low = r.car.speed; auto in = full(); in.steering = held ? .25f : 0;
            for (int k = 0; k < hz; ++k) { if (r.car.needsReset) break; r.car.step(r.road, in, 1. / hz); low = std::min(low, r.car.speed); }
            crash += r.car.crashed || r.car.needsReset || (r.car.motionState().speed.flags1 & 0x4000); damage += r.car.damageState().totalDamage; speed += r.car.speed; minimum += low; events += r.car.wallEvents;
          }
          std::printf("wall %2.0f deg%s: damage %.3f speed@1s %.0f lowest %.0f crash %d/%d contacts %.1f\n", angle, held ? " steering in" : "", damage / trials, speed / trials, minimum / trials, crash, trials, events / float(trials)); }
    }
}
