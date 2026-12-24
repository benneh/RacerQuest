// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
namespace rq {
// Retail Smok fields 0x80..0xef. Named indices retain the original layout for
// direct comparison while keeping pointers/scene ownership out of native state.
enum SmokeParameter {
    FadeIn,
    FadeOut,
    WidthStart,
    WidthEnd,
    LengthStart,
    LengthEnd,
    SpinStart,
    SpinEnd,
    ScrollStart,
    ScrollEnd,
    Duration,
    ReservedA,
    ReservedB,
    RedStart,
    GreenStart,
    BlueStart,
    AlphaStart,
    RedEnd,
    GreenEnd,
    BlueEnd,
    AlphaEnd,
    WindowTail,
    WindowFront,
    Spin0,
    Spin1,
    Spin2,
    Spin3,
    Spin4,
    SmokeParameterCount
};
struct SmokeState {
    int type = 0, count = 0;
    uint32_t flags = 0;
    bool active = false;
    float lifetime = 0;
    Mat4 transform;
    Vec3 velocity;
    std::array<float, SmokeParameterCount> values{};
};
struct SmokeParticle {
    Mat4 transform;
    std::array<int, 4> colour{};
    float scroll = 0;
    bool written = false, materialWritten = false, visible = false;
};
// Original 0x46a5f0, 0x469ed0 and 0x469fb0 for supported Smok types 2,3,6,8.
SmokeState spawnOriginalSmoke(int type, uint32_t flags, float lifetime, Vec3 position, float scale);
void tickOriginalSmoke(SmokeState &state, double dt);
std::array<SmokeParticle, 5> animateOriginalSmoke(SmokeState &state, double dt, uint8_t present = 31,
                                                  uint8_t materials = 31);
struct DamageSmokeInput {
    unsigned pilot = 0;
    bool detailed = true;
    uint32_t flags0 = 0, flags1 = 0;
    std::array<uint32_t, 6> status{};
    std::array<Mat4, 2> engines; // Right, left, in world game coordinates.
};
// Engine-damage portion of 0x46f9a0; Sebulba's flame attack is separate.
void updateOriginalDamageSmoke(std::array<SmokeState, 2> &smoke, const DamageSmokeInput &input);
struct PodEffectMaterial;
void updateSmokeMaterial(PodEffectMaterial &material, const SmokeParticle &particle);
struct SmokeHandle {
    int slot = -1;
    uint32_t generation = 0;
};
// Retail allocates eight Smok objects, using the first free slot. Expired owner
// handles cannot refer to a subsequent burst that reuses the same slot.
struct SmokePool {
    static constexpr unsigned capacity = 8;
    std::array<SmokeState, capacity> states;
    std::array<uint32_t, capacity> generations{};
    SmokeHandle spawn(int type, uint32_t flags, float lifetime, Vec3 position, float scale);
    SmokeState *get(SmokeHandle handle);
    void tick(double dt);
};
void updateOriginalDamageSmoke(SmokePool &pool, std::array<SmokeHandle, 2> &owners,
                               const DamageSmokeInput &input);
// Original 0x4741d0 emits two type-3 bursts at the selected engine's world point.
void spawnOriginalExplosionSmoke(SmokePool &pool, Vec3 position);
struct ExplosionSmokeEvents {
    std::array<Vec3, 4> positions{};
    unsigned count = 0, dropped = 0;
    void emit(Vec3 position) {
        if (count < positions.size())
            positions[count++] = position;
        else
            ++dropped;
    }
};
} // namespace rq
