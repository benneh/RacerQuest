// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "controller_visuals.hpp"
#include <array>

namespace rq {
// One beam per OpenXR aim pose. All distances below are in tracking-space
// metres, so scaling a menu never scales the laser or its bend.
struct MenuBeam {
    static constexpr unsigned samples = 18;
    Vec3 start, end, forward, right, up;
    int row = -1;
    bool visible = false, onPanel = false;
    double sampleTime = 0, nextSwing = 0;
    float swing = 0;
    bool armed = true, pressed = false;
    Vec3 sweepDelta{};
    float sweepSeconds = 0;
    float hover = 0, wobble = 0, phase = 0;

    void update(const Mat4 &aim, bool panel, Vec3 hit, int option, double time,
                Vec3 target, bool held, bool edge, float frameDt, float wavePhase) {
        if (!std::isfinite(time)) { *this = {}; return; }
        for (float x : aim.m) if (!std::isfinite(x)) { *this = {}; return; }
        const Vec3 origin = aim.point({});
        const Vec3 direction = normalize(aim.point({0,0,-1}) - origin);
        // Measure sideways travel 80 cm along the physical aim ray. Neither
        // changes in panel distance nor button snap and wobble count as motion.
        swing = 0;
        const double dt = time - sampleTime;
        if (visible && dt > 0 && dt <= .05) {
            const Vec3 axis = normalize(direction + forward);
            const Vec3 move = origin - start;
            const Vec3 step = move - axis*dot(move,axis) + (direction-forward)*.8f;
            const float speed = length(step)/float(dt);
            if (speed < 1.15f) armed = true;
            // About 40 degrees of wrist rotation, or an equivalent arm swing.
            // Count net travel so jitter and short reversals cannot add up.
            constexpr float minSpeed = 4.f, maxSpeed = 16.f, minTravel = .55f, minSeconds = .06f;
            const bool sweeping = armed && speed >= minSpeed && speed <= maxSpeed;
            if (!sweeping || dot(step,sweepDelta) < 0) {
                sweepDelta = {};
                sweepSeconds = 0;
            }
            if (sweeping) {
                sweepDelta = sweepDelta + step;
                sweepSeconds += float(dt);
                const float travel = length(sweepDelta);
                if (sweepSeconds >= minSeconds && travel >= minTravel) {
                    if (time >= nextSwing) {
                        swing = std::min(7.f, travel/sweepSeconds);
                        nextSwing = time + .30;
                    }
                    armed = false;
                }
            }
        } else {
            sweepDelta = {};
            sweepSeconds = 0;
            armed = true;
            nextSwing = 0;
        }
        sampleTime = time;
        start = origin;
        forward = direction;
        right = normalize(aim.point({1,0,0}) - start);
        up = normalize(aim.point({0,1,0}) - start);
        onPanel = panel;
        const bool active = option >= 0;
        Vec3 desired = panel ? hit : start + forward * 2.5f;
        if (active) {
            const Vec3 pull = target - hit;
            desired = hit + pull * std::min(1.f, .13f / std::max(.0001f, length(pull)));
        }
        // Follow the same control smoothly but never delay a click or a new target.
        if (!visible || !active || row != option || edge) end = desired;
        else end = end + (desired-end) * (1.f-std::exp(-24.f*frameDt));
        if (row != option) wobble = 0;
        else if (pressed && !held) wobble = std::max(.72f, wobble);
        pressed = active && held && (edge || (pressed && row == option));
        if (active && edge) wobble = 1;
        wobble = std::max(0.f, wobble - 3.2f*frameDt);
        hover = active ? std::min(1.f, hover + 9.f*frameDt) : 0.f;
        phase = wavePhase;
        row = option;
        visible = true;
    }

    std::array<Vec3, samples> curve() const {
        std::array<Vec3, samples> points;
        const Vec3 chord = end - start, dir = normalize(chord);
        Vec3 bend{};
        const float alignment = dot(dir, forward);
        if (row >= 0 && alignment > .001f) {
            const Vec3 miss = forward * (length(chord)/alignment) - chord;
            bend = normalize(miss) * std::min(length(miss), pressed ? .24f : .12f);
        }
        Vec3 vertical = Vec3{0,1,0} - dir*dir.y;
        vertical = length(vertical) < .032f ? up : normalize(vertical);
        points.front() = start;
        points.back() = end;
        for (unsigned i=1; i+1<samples; ++i) {
            const float t = float(i)/(samples-1);
            const float wave = wobble*(.012f+.042f*hover)*std::sin(t*3.14159265f);
            points[i] = start + chord*t + bend*(2*t*(1-t)) +
                (right*std::sin(phase+t*18.22124f) + vertical*(.55f*std::cos(.73f*phase+t*13.19469f)))*wave;
        }
        return points;
    }
};

// In the animated grip mesh the two faceplates are centred 7 mm
// either side of the grip axis. Start inside the front lip above the trigger.
// Only the rendered path moves. Button picking still uses OpenXR aim space.
inline Vec3 menuBeamEmitter(unsigned hand, const Mat4 &grip,
                            const Mat4 &alignment = controllerModelAlignment()) {
    return (grip * alignment).point({hand ? -.007f : .007f, -.004f, -.020f});
}

// Concentric, capped tubes, rendered outside-in so the white core remains
// bright. Both eyes share the same vertices, independent of head orientation.
struct MenuBeamGeometry {
    static constexpr unsigned samples = MenuBeam::samples, sides = 16, layers = 3;
    static constexpr unsigned domeRings = 3, rings = samples + domeRings;
    static constexpr unsigned tube = rings*sides + 2, stride = layers*tube;
    static constexpr float radius = .00525f;
    std::vector<Vertex> vertices = std::vector<Vertex>(2*stride);

    static Mesh mesh() {
        Mesh m;
        m.visibleFaces = 1; // cull the back wall, avoiding doubled alpha
        m.translucent = true;
        m.vertices.resize(2*stride);
        for (unsigned base : {0u, stride}) {
            for (unsigned layer=0; layer<layers; ++layer) {
                const unsigned first = base + layer*tube, last = first + (rings-1)*sides;
                const unsigned startCap = last+sides, endCap = startCap+1;
                for (unsigned j=0; j<sides; ++j) {
                    const unsigned k = (j+1)%sides;
                    for (unsigned ring=first; ring<last; ring+=sides) {
                        const unsigned a=ring+j, b=ring+k;
                        m.indices.insert(m.indices.end(), {a,b,a+sides, b,b+sides,a+sides});
                    }
                    m.indices.insert(m.indices.end(), {startCap,first+k,first+j, endCap,last+j,last+k});
                }
            }
        }
        return m;
    }

    void set(unsigned hand, const MenuBeam &beam) {
        auto *out = vertices.data() + hand*stride;
        if (!beam.visible || length(beam.end-beam.start)<.0001f) {
            for (unsigned i=0; i<stride; ++i) out[i].p = {};
            return;
        }
        static const auto circle = [] {
            std::array<Vec3,sides> result{};
            for (unsigned j=0; j<sides; ++j) {
                const float a = j*6.2831853f/sides;
                result[j] = {std::cos(a),std::sin(a),0};
            }
            return result;
        }();
        auto path = beam.curve();
        // The contact point is the pole of the outer hemisphere. All three
        // layers round off at the same equator, with no separate reticle.
        const Vec3 axis = normalize(path.back()-path[samples-2]);
        const float inset = std::min(radius, .5f*length(beam.end-beam.start));
        for (unsigned i=1; i<samples; ++i)
            path[i] = path[i] - axis*(inset*float(i)/(samples-1));
        const float radii[layers] = {radius,.68f*radius,.36f*radius};
        constexpr float opacity[layers] = {.95f,.82f,1.f};
        constexpr Vec3 outline{0x2E,0x67,0xF8};
        Vec3 side = beam.right;
        for (unsigned i=0; i<samples; ++i) {
            // Carry the previous ring's axis along the curve. Projecting it
            // into each new cross-section avoids flips at vertical tangents.
            Vec3 tangent = normalize(path[std::min(i+1,samples-1)] - path[i ? i-1 : 0]);
            if (length(tangent)<.5f) tangent = normalize(beam.end-beam.start);
            Vec3 across = cross(tangent,side);
            if (length(across)<.001f)
                across = cross(tangent, std::abs(tangent.y)<.9f ? Vec3{0,1,0} : Vec3{1,0,0});
            across = normalize(across);
            side = cross(across,tangent);
            const float t = float(i)/(samples-1);
            for (unsigned layer=0; layer<layers; ++layer) {
                const Vec3 c = layer == 2 ? Vec3{255,250+5*t,240+15*t} : outline;
                auto *shell = out + layer*tube;
                const Vertex center{path[i],0,0,{uint8_t(c.x),uint8_t(c.y),uint8_t(c.z),uint8_t(255*.88f*opacity[layer])}};
                if (i==0) shell[tube-2] = center;
                for (unsigned j=0; j<sides; ++j) {
                    auto &v = shell[i*sides+j];
                    v = center;
                    const Vec3 spoke = (side*circle[j].x + across*circle[j].y)*radii[layer];
                    v.p = center.p + spoke;
                    if (i != samples-1) continue;
                    for (unsigned k=1; k<=domeRings; ++k) {
                        const float angle = k*1.57079633f/(domeRings+1);
                        auto &dome = shell[(i+k)*sides+j];
                        dome = center;
                        dome.p = center.p + spoke*std::cos(angle) + axis*(radii[layer]*std::sin(angle));
                    }
                }
                if (i==samples-1) {
                    shell[tube-1] = center;
                    shell[tube-1].p = center.p + axis*radii[layer];
                }
            }
        }
    }
};
} // namespace rq
