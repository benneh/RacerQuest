// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "racer_data.hpp"
namespace rq {
struct EnginePlumeProfile {
    Vec3 anchor;
    float width = 0;
};
EnginePlumeProfile readEnginePlumeProfile(const std::string &executable, unsigned pilot);
struct EnginePlumeInput {
    std::array<Mat4, 2> engines;
    EnginePlumeProfile profile;
    float speed = 0, turn = 0, temperature = 100;
    std::array<float, 6> damage{};
    std::array<uint32_t, 6> status{};
    uint32_t flags1 = 0;
    uint8_t present = 15, materials = 3;
    bool detailed = true, enabled = true;
};
struct EnginePlumePose {
    // Headers 67/68 anchor in world game space; 69/70 scale beneath them.
    std::array<Mat4, 4> transforms;
    std::array<std::array<int, 4>, 2> colour{};
    float scroll = 0;
    uint8_t written = 0, materialWritten = 0, visible = 0;
};
// Plume portion of 0x471760. Binder, cable and ground dust dispatch are separate.
EnginePlumePose originalEnginePlume(const EnginePlumeInput &input, double dt);
Mat4 enginePlumeMeshTransform(const PodModel::Plume &asset, const EnginePlumePose &pose, unsigned side,
                              Vec3 cameraPosition);
void updateEnginePlumeMaterial(PodEffectMaterial &material, const EnginePlumePose &pose, unsigned side);
} // namespace rq
