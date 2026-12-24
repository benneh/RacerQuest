// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "racer_data.hpp"
namespace rq {
struct PodCableTemplate {
    std::array<Vec3, 6> positions;
    std::array<std::array<float, 4>, 6> colors;
};
PodCableTemplate readPodCableTemplate(const std::string &executable);
struct PodCableGeometry {
    std::array<Vec3, 27> positions{};
    std::array<std::array<float, 4>, 27> colors{};
    std::array<std::array<uint32_t, 3>, 48> faces{};
    std::array<Vec3, 48> normals{};
    unsigned vertexCount = 0, faceCount = 0;
};
// Original 0x481c30's converted-mesh branch. The far-distance branch only
// restores six positions; it deliberately preserves the other existing state.
void deformOriginalPodCable(PodCableGeometry &mesh, const PodCableTemplate &data, float bend, float distance,
                            float maximumDistance);
Mesh podCableRenderMesh(const PodCableGeometry &geometry);
// Player presentation: primary cables use retail deformation; Ben's secondary
// pair retains its authored mesh, as the racing animator does in the original.
struct PlayerPodCables {
    PodCableTemplate data;
    PodCableAttachments anchors;
    std::array<PodCableGeometry, 2> geometry;
    std::array<Mat4, 4> transforms;
    std::array<Mesh, 4> meshes;
    std::array<std::vector<Vec3>, 2> secondaryVertices;
    std::array<float, 2> lastBend{{-1, -1}};
    bool enabled = false;
    std::array<bool, 2> update(float turnRate);
    // World-game poses; rebuild attachment frames against world up, then bake
    // vertices in world render coordinates. No allocation after preparation.
    std::array<bool, 4> update(float turnRate, const std::array<Mat4, 5> &parts);
};
PlayerPodCables preparePlayerPodCables(const std::string &executable, unsigned pilot, const PodModel &pod);
} // namespace rq
