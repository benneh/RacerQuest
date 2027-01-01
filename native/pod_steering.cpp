// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_steering.hpp"
#include "pod_animation.hpp"
#include <initializer_list>
namespace rq {
namespace {
float smooth(float &previous, float target, float brakeTarget, float down, float up, float lo, float hi,
             uint32_t flags0, uint32_t flags1, double dt) {
    down = float(double(down) * dt);
    up = float(double(up) * dt);
    if (flags0 & 0x800000)
        target *= .5f;
    if (flags0 & 0x200) {
        up += up;
        target = brakeTarget;
    }
    float value = std::min(target, previous + up);
    value = std::max(value, previous - down);
    value = std::max(value, lo);
    value = std::min(value, hi);
    if (flags1 & 0x2000000)
        value = float((double(value) + previous) * .5);
    return previous = value;
}
} // namespace
PodSteeringPose updateOriginalPodSteering(PodSteeringState &s, const PodSteeringInput &in, double dt) {
    PodSteeringPose out;
    if (!in.detailed)
        return out;
    out.showPilot = (in.present & (uint64_t(1) << 59)) != 0;
    if (in.lodDistance > 75)
        return out;
    const double steering = std::clamp(double(in.turnRate) * -.05, -1., 1.);
    const float right = float((steering + 1) * -.5), left = float((1 - steering) * -.5);
    const float difference = left - right;
    auto step = [&](unsigned slot, float target, float brake, float down, float up, float lo, float hi) {
        return smooth(s.angles[slot], target, brake, down, up, lo, hi, in.flags0, in.flags1, dt);
    };
    const float control = step(0, difference * 40, 0, 75, 75, -40, 40);
    const float brake = step(1, 0, 45, 20, 50, 0, 30);
    const float leftFlap = in.airBrakes[0] < 0 ? right - left : in.airBrakes[0];
    const float rightFlap = in.airBrakes[1] < 0 ? difference : in.airBrakes[1];
    const float a = step(2, rightFlap * 30, 45, 20, 50, 0, 30);
    const float b = step(3, leftFlap * 30, 45, 20, 50, 0, 30);
    const float c = step(4, rightFlap * 30, 45, 80, 80, 0, 30);
    const float d = step(5, leftFlap * 30, 45, 80, 80, 0, 30);
    const float spinSpeed = std::clamp(in.speed + in.speed, 100.f, 700.f);
    double angle = double(s.rotor) + dt * spinSpeed;
    if (angle < -180)
        angle += 360;
    if (angle > 180)
        angle -= 360;
    s.rotor = float(angle);
    // Retail Euler arguments are heading(Z), pitch(X), bank(Y).
    auto rotate = [&](unsigned axis, float degrees, std::initializer_list<unsigned> nodes) {
        const Vec3 axes[] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
        const Mat4 m = originalPodPartRotation({}, degrees, axes[axis]);
        for (unsigned node : nodes)
            if (in.present & (uint64_t(1) << node)) {
                out.transforms[node] = m;
                out.written |= uint64_t(1) << node;
            }
    };
    switch (in.pilot) {
    case 0:
        rotate(1, a, {32, 33, 34});
        rotate(1, b, {18, 19, 20});
        rotate(0, -c, {35});
        rotate(0, c, {22, 47});
        rotate(0, -d, {21, 46});
        rotate(0, d, {36});
        break;
    case 1:
        rotate(2, s.rotor, {32, 18});
        rotate(1, -a, {33, 34});
        rotate(1, -b, {19, 20});
        rotate(0, control, {46, 47});
        break;
    case 2:
        rotate(1, -a, {32, 33});
        rotate(1, -b, {18, 19});
        break;
    case 3:
        rotate(2, s.rotor, {32, 18});
        rotate(1, a, {46});
        rotate(1, b, {47});
        rotate(0, control, {48, 49, 50, 51});
        break;
    case 4:
        rotate(0, -a, {32, 33});
        rotate(1, -a, {34, 35});
        rotate(0, -b, {18, 19});
        rotate(1, -b, {20, 21});
        rotate(2, -control, {46, 51});
        break;
    case 5:
        rotate(2, s.rotor, {32, 34, 35, 36, 18, 20, 21, 22});
        rotate(1, -b, {19, 22, 25});
        rotate(1, -a, {33, 36, 39});
        break;
    case 6:
        rotate(0, control, {50, 52});
        rotate(2, -control, {51, 53});
        break;
    case 7:
        rotate(1, a, {32});
        rotate(1, b, {18});
        break;
    case 8:
        rotate(2, s.rotor, {32, 18});
        rotate(1, -2 * b, {19, 20, 21});
        rotate(1, -2 * a, {33, 34, 35});
        break;
    case 10:
        rotate(0, -a, {32});
        rotate(0, a, {19});
        rotate(0, -b, {18});
        rotate(0, b, {33});
        rotate(0, brake, {50, 51});
        break;
    case 12:
        rotate(1, brake, {52, 54});
        rotate(1, control * .5f, {50, 53});
        rotate(1, -control * .5f, {51, 55});
        break;
    case 13:
        rotate(2, s.rotor, {32, 34, 18, 20});
        rotate(1, b, {19, 21});
        rotate(1, a, {33, 35});
        break;
    case 14:
        rotate(1, -a, {36, 37, 38, 39, 40, 41});
        rotate(1, -b, {22, 23, 24, 25, 26, 27});
        break;
    case 15:
        rotate(1, -a, {32, 33, 34, 35});
        rotate(1, -b, {18, 19, 20, 21});
        break;
    case 22:
        rotate(0, control, {48, 49});
        break;
    default:
        break;
    }
    return out;
}
void mergePodSteeringPose(PodSteeringPose &current, const PodSteeringPose &update) {
    for (unsigned i = 0; i < 60; ++i)
        if (update.written & (uint64_t(1) << i))
            current.transforms[i] = update.transforms[i];
    current.written |= update.written;
    current.showPilot |= update.showPilot;
}
void evaluatePodSteeringNodes(const std::vector<ModelTransformNode> &nodes, const PodSteeringPose &pose,
                              std::vector<Mat4> &transforms) {
    transforms.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto &node = nodes[i];
        const Mat4 local = node.header >= 0 && (pose.written & (uint64_t(1) << node.header))
                               ? pose.transforms[node.header]
                               : node.local;
        transforms[i] = node.parent < 0 ? local : transforms.at(node.parent) * local;
    }
}
Mat4 podSteeringMeshTransform(int node, const Mat4 &inverseBind, const std::vector<Mat4> &transforms) {
    return node < 0 ? Mat4{} : gameTransformToVR(transforms.at(node) * inverseBind);
}
} // namespace rq
