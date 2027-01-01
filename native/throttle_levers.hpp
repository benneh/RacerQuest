// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "player_cockpit.hpp"
#include "pod_view.hpp"
#include "throttle_steering.hpp"
namespace rq {
// The drawn HOTAS throttles: a sideways ribbed grip with a bullet-shaped outer
// end and a button block on the inner end, on a curved arm that pivots out of a
// small console. Metres, seat axes, with the pivot at the origin.
namespace throttle_model {
using Colour = std::array<uint8_t, 3>;
constexpr Colour silver{226, 228, 230}, steel{178, 181, 184}, rubber{34, 34, 36}, groove{16, 16, 18},
    body{142, 145, 150}, plate{52, 53, 57}, black{20, 20, 22}, brass{186, 148, 74}, red{196, 34, 30},
    blue{40, 92, 176}, green{52, 190, 84};
constexpr float gripHeight = .24f;

inline void face(Mesh &mesh, const std::array<Vec3, 4> &corners, const std::array<Vec3, 4> &normals, const Colour &colour) {
    const unsigned first = unsigned(mesh.vertices.size());
    for (unsigned i = 0; i < 4; ++i) {
        Vertex v{corners[i]};
        v.normal = normals[i];
        std::copy(colour.begin(), colour.end(), v.color);
        mesh.vertices.push_back(v);
    }
    for (const unsigned i : {0u, 1u, 2u, 0u, 2u, 3u})
        mesh.indices.push_back(first + i);
}
// A flat face whose normal points away from `inside`.
inline void flat(Mesh &mesh, const std::array<Vec3, 4> &p, Vec3 inside, const Colour &colour) {
    Vec3 n = normalize(cross(p[2] - p[0], p[3] - p[1]));
    if (dot(n, (p[0] + p[1] + p[2] + p[3]) * .25f - inside) < 0)
        n = n * -1;
    face(mesh, p, {n, n, n, n}, colour);
}
// Eight corners: the near four in order around, then the far four.
inline void solid(Mesh &mesh, const std::array<Vec3, 8> &p, const Colour &colour) {
    Vec3 middle;
    for (const Vec3 corner : p)
        middle = middle + corner * .125f;
    flat(mesh, {p[0], p[1], p[2], p[3]}, middle, colour);
    flat(mesh, {p[4], p[5], p[6], p[7]}, middle, colour);
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned next = (i + 1) % 4;
        flat(mesh, {p[i], p[next], p[next + 4], p[i + 4]}, middle, colour);
    }
}
struct Ring {
    float along, radius;
    Colour colour; // Of the band from this ring to the next.
};
// Rings around `axis`, seen from `origin`. Flat shading gives a faceted block.
inline void turned(Mesh &mesh, Vec3 origin, Vec3 axis, const std::vector<Ring> &rings, unsigned sides = 16, bool facets = false) {
    axis = normalize(axis);
    const Vec3 u = normalize(cross(axis, std::abs(axis.y) < .9f ? Vec3{0, 1, 0} : Vec3{0, 0, 1})), v = cross(axis, u);
    const auto around = [&](float s) {
        const float angle = 6.2831853f * (s + (facets ? .5f : 0)) / sides;
        return u * std::cos(angle) + v * std::sin(angle);
    };
    for (size_t i = 0; i + 1 < rings.size(); ++i) {
        const auto &a = rings[i], &b = rings[i + 1];
        const float run = b.along - a.along, rise = b.radius - a.radius;
        if (run == 0 && rise == 0)
            continue;
        const auto normal = [&](Vec3 outward) { return normalize(outward * std::abs(run) - axis * (run < 0 ? -rise : rise)); };
        for (unsigned s = 0; s < sides; ++s) {
            const Vec3 p = around(float(s)), q = around(float(s + 1)), middle = around(s + .5f);
            face(mesh, {origin + axis * a.along + p * a.radius, origin + axis * a.along + q * a.radius,
                        origin + axis * b.along + q * b.radius, origin + axis * b.along + p * b.radius},
                 {normal(facets ? middle : p), normal(facets ? middle : q), normal(facets ? middle : q), normal(facets ? middle : p)},
                 a.colour);
        }
    }
}
inline Mesh sided(Mesh mesh, unsigned hand) {
    mesh.lit = true;
    // The course light comes from above, and these faces mostly look back at the
    // player. Lifting the normals a little keeps the metal from going dark.
    for (auto &v : mesh.vertices)
        v.normal = normalize(v.normal + Vec3{0, .45f, 0});
    if (!hand) // Modelled for the right hand.
        for (auto &v : mesh.vertices) {
            v.p.x = -v.p.x;
            v.normal.x = -v.normal.x;
        }
    return mesh;
}
} // namespace throttle_model
// Everything that swings with the lever.
inline Mesh throttleLeverMesh(unsigned hand) {
    using namespace throttle_model;
    Mesh mesh;
    // The arm sweeps outwards in a soft S, from the pivot to the outer collar.
    std::array<Vec3, 4> last{};
    constexpr unsigned steps = 12;
    for (unsigned i = 0; i <= steps; ++i) {
        const float t = float(i) / steps, x = -.05f + .05f * t * t * (3 - 2 * t), y = gripHeight * t;
        const float half = .018f - .004f * t, deep = .009f;
        const std::array<Vec3, 4> ring{Vec3{x - half, y, -deep}, Vec3{x + half, y, -deep}, Vec3{x + half, y, deep}, Vec3{x - half, y, deep}};
        if (i) {
            Vec3 middle;
            for (unsigned c = 0; c < 4; ++c)
                middle = middle + (ring[c] + last[c]) * .125f;
            for (unsigned c = 0; c < 4; ++c)
                flat(mesh, {last[c], last[(c + 1) % 4], ring[(c + 1) % 4], ring[c]}, middle, silver);
        }
        last = ring;
    }
    turned(mesh, {}, {1, 0, 0}, {{-.082f, 0, steel}, {-.082f, .026f, steel}, {-.018f, .026f, steel}, {-.018f, 0, steel}}, 20);
    const Vec3 centre{0, gripHeight, 0};
    // Outer end: a collar around the arm, then the bullet.
    turned(mesh, centre, {1, 0, 0},
           {{-.022f, 0, silver}, {-.022f, .021f, silver}, {.030f, .021f, steel}, {.030f, .0185f, silver}, {.044f, .0175f, silver},
            {.056f, .0145f, silver}, {.066f, .010f, silver}, {.073f, .005f, silver}, {.075f, 0, silver}}, 20);
    std::vector<Ring> ribs;
    for (unsigned i = 0; i < 9; ++i) {
        const float x = -.022f - .0112f * i;
        ribs.insert(ribs.end(), {{x, .0135f, groove}, {x - .0016f, .0160f, rubber}, {x - .0096f, .0160f, rubber}, {x - .0112f, .0135f, groove}});
    }
    turned(mesh, centre, {1, 0, 0}, ribs, 18);
    // Inner end: a faceted block with a thumb button and two lamps.
    turned(mesh, centre, {1, 0, 0}, {{-.122f, 0, silver}, {-.122f, .0215f, silver}, {-.146f, .0215f, silver}, {-.152f, .017f, silver}, {-.152f, 0, silver}}, 8, true);
    const Vec3 button{-.134f, gripHeight, .0198f};
    turned(mesh, button, {0, 0, 1}, {{0, .0105f, steel}, {.003f, .0105f, steel}, {.003f, 0, steel}}, 6, true);
    turned(mesh, button, {0, 0, 1}, {{.003f, .0072f, black}, {.008f, .0066f, black}, {.0095f, 0, black}}, 14);
    for (unsigned lamp = 0; lamp < 2; ++lamp)
        turned(mesh, {lamp ? -.140f : -.128f, gripHeight + .0198f, 0}, {0, 1, 0},
               {{0, .0028f, lamp ? green : red}, {.002f, .0024f, lamp ? green : red}, {.0032f, 0, red}}, 10);
    // Braided cable from the collar down to the pivot, behind the arm.
    const Vec3 from{-.012f, gripHeight - .012f, -.012f}, bend{-.02f, .10f, -.085f}, to{-.05f, .012f, -.022f};
    const auto cable = [&](float t) { return from * ((1 - t) * (1 - t)) + bend * (2 * t * (1 - t)) + to * (t * t); };
    for (unsigned i = 0; i < 10; ++i) {
        const Vec3 a = cable(i * .1f), b = cable((i + 1) * .1f);
        turned(mesh, a, b - a, {{0, .0062f, black}, {length(b - a), .0062f, black}}, 8);
    }
    return sided(std::move(mesh), hand);
}
// The console the lever swings in.
inline Mesh throttleConsoleMesh(unsigned hand) {
    using namespace throttle_model;
    Mesh mesh;
    constexpr float inner = -.135f, outer = .045f, top = .008f, bottom = -.095f, back = -.060f, topFront = .052f, front = .088f;
    solid(mesh, {Vec3{inner + .008f, top, back}, Vec3{outer - .008f, top, back}, Vec3{outer - .008f, top, topFront}, Vec3{inner + .008f, top, topFront},
                 Vec3{inner, bottom, back - .012f}, Vec3{outer, bottom, back - .012f}, Vec3{outer, bottom, front}, Vec3{inner, bottom, front}}, body);
    flat(mesh, {Vec3{-.088f, top + .001f, -.046f}, Vec3{-.012f, top + .001f, -.046f}, Vec3{-.012f, top + .001f, .042f}, Vec3{-.088f, top + .001f, .042f}},
         {0, bottom, 0}, groove);
    for (const float x : {inner + .022f, outer - .022f})
        turned(mesh, {x, top, .036f}, {0, 1, 0}, {{0, .0055f, silver}, {.004f, .0055f, silver}, {.004f, 0, silver}}, 6, true);
    // The sloping front carries two dark plates of switches and knobs.
    const Vec3 slope = normalize(Vec3{0, bottom - top, front - topFront}), out = normalize(Vec3{0, front - topFront, top - bottom});
    const auto on = [&](float x, float down, float height) { return Vec3{x, top, topFront} + slope * down + out * height; };
    for (unsigned side = 0; side < 2; ++side) {
        const float a = inner + .016f + side * .076f, b = a + .070f;
        solid(mesh, {on(a, .022f, .003f), on(b, .022f, .003f), on(b, .066f, .003f), on(a, .066f, .003f),
                     on(a, .022f, -.002f), on(b, .022f, -.002f), on(b, .066f, -.002f), on(a, .066f, -.002f)}, plate);
    }
    const auto knob = [&](float x, float down, float radius, float height, const Colour &rim, const Colour &cap) {
        turned(mesh, on(x, down, .003f), out, {{0, radius, rim}, {height, radius * .92f, cap}, {height, 0, cap}}, 16);
    };
    const float first = inner + .016f, second = first + .076f;
    knob(first + .020f, .044f, .0125f, .012f, hand ? steel : brass, silver);
    knob(first + .050f, .044f, .0095f, .010f, hand ? black : silver, hand ? black : silver);
    if (hand) {
        for (unsigned row = 0; row < 2; ++row) {
            const float down = .034f + .018f * row;
            solid(mesh, {on(second + .005f, down - .007f, .008f), on(second + .019f, down - .007f, .008f), on(second + .019f, down + .007f, .008f), on(second + .005f, down + .007f, .008f),
                         on(second + .005f, down - .007f, .002f), on(second + .019f, down - .007f, .002f), on(second + .019f, down + .007f, .002f), on(second + .005f, down + .007f, .002f)}, red);
            knob(second + .031f, down, .0070f, .006f, blue, blue);
        }
        knob(second + .054f, .044f, .0100f, .013f, brass, brass);
    } else {
        turned(mesh, on(second + .020f, .038f, .003f), out, {{0, .006f, steel}, {.003f, .006f, steel}, {.003f, .002f, silver}, {.017f, .003f, silver}, {.017f, 0, silver}}, 10);
        solid(mesh, {on(second + .006f, .055f, .005f), on(second + .034f, .055f, .005f), on(second + .034f, .062f, .005f), on(second + .006f, .062f, .005f),
                     on(second + .006f, .055f, .002f), on(second + .034f, .055f, .002f), on(second + .034f, .062f, .002f), on(second + .006f, .062f, .002f)}, red);
        knob(second + .052f, .044f, .0105f, .008f, black, black);
    }
    return sided(std::move(mesh), hand);
}
// The lever's swing shows the whole slide, however short that slide is.
inline Mat4 throttleSwing(float value) {
    const float angle = -.42f * std::clamp(value, -1.f, 1.f), c = std::cos(angle), s = std::sin(angle);
    Mat4 swing;
    swing.m[5] = c; swing.m[6] = s;
    swing.m[9] = -s; swing.m[10] = c;
    return swing;
}
// Call after preparePlayerCockpit(). The levers belong to the pod: where its own
// handles are known, the grips cover those at full power. Other pods get a small
// console beside the seat.
inline ThrottleMount throttleMount(const PodModel &pod, unsigned pilot) {
    ThrottleMount mount;
    std::array<Vec3, 2> handles;
    mount.console = !cockpitHandholds(pod, pilot, handles);
    for (unsigned hand = 0; hand < 2; ++hand) {
        const float side = hand ? 1.f : -1.f;
        if (mount.console) {
            const Vec3 fromEye{side * .30f, -.54f, -.50f};
            mount.pivot[hand] = pod.seatedEye + Vec3{0, 0, pod.seatLift} + vrToGame(fromEye * (1 / drivingRenderScale));
        } else {
            const Vec3 grip = throttleSwing(1).point({side * -.07f, throttle_model::gripHeight, 0});
            mount.pivot[hand] = handles[hand] - vrToGame(grip * (1 / drivingRenderScale));
        }
    }
    return mount;
}
// Real metres to the cockpit's own space. Multiply by the cockpit's pose.
inline Mat4 throttleConsolePose(const ThrottleMount &mount, unsigned hand) {
    return Mat4::translation(gameToVR(mount.pivot.at(hand))) * uniformScale(1 / drivingRenderScale);
}
inline Mat4 throttleLeverPose(const ThrottleMount &mount, unsigned hand, float value) {
    return throttleConsolePose(mount, hand) * throttleSwing(value);
}
} // namespace rq
