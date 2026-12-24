// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <array>

namespace rq {

struct ControllerModelInput {
    float button1 = 0, button2 = 0, button3 = 0;
    float joyX = 0, joyY = 0;
    float trigger = 0, grip = 0;
};

struct ControllerModel {
    Mesh mesh;
    std::array<std::vector<Vec3>, 9> positions;
    std::array<std::vector<Vec3>, 9> normals;
};

ControllerModel readControllerModel(const Bytes &);
Texture readControllerTexture(const Bytes &);
std::vector<Vertex> animateControllerModel(const ControllerModel &, const ControllerModelInput &);
void animateControllerModel(const ControllerModel &, const ControllerModelInput &, std::vector<Vertex> &);

} // namespace rq
