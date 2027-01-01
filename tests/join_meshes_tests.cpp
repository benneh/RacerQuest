// SPDX-License-Identifier: AGPL-3.0-or-later
#include "join_meshes.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include <array>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace rq;
static void require(bool ok, const char *what) {
    if (!ok) throw std::runtime_error(what);
}
struct Drawn {
    size_t triangles = 0;
    std::map<std::array<int, 3>, double> sums; // Keyed by look: position and surface totals.
};
// Everything drawn, grouped by how it looks, with every movable node displaced.
static Drawn drawn(const Track &part) {
    PodSteeringPose pose;
    for (const auto &node : part.transformNodes)
        if (node.header >= 0) {
            pose.written |= uint64_t(1) << node.header;
            pose.transforms[node.header] = node.local * Mat4::translation({.7f * node.header, 3, -2}) * Mat4::yaw(.1f * node.header);
        }
    std::vector<Mat4> nodes;
    evaluatePodSteeringNodes(part.transformNodes, pose, nodes);
    Drawn result;
    for (const auto &mesh : part.meshes) {
        const auto world = podSteeringMeshTransform(mesh.transformNode, mesh.inverseBind, nodes);
        const int look = mesh.texture * 16 + mesh.courseMaterial.mode;
        for (const auto &vertex : mesh.vertices)
            require(length(vertex.p - mesh.center) <= mesh.radius * 1.001f + .01f, "Joined bounds miss a vertex");
        for (size_t i = 0; i < mesh.indices.size(); ++i) {
            const auto &vertex = mesh.vertices.at(mesh.indices[i]);
            const auto p = world.point(vertex.p);
            const std::array<double, 5> values{p.x, p.y, p.z, vertex.u, vertex.v};
            for (int k = 0; k < 5; ++k) {
                result.sums[{look, mesh.visibleFaces, k}] += values[k];
                result.sums[{look, mesh.visibleFaces, 5 + k}] += values[k] * values[k];
            }
        }
        result.triangles += mesh.indices.size() / 3;
    }
    return result;
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "join_meshes_tests executable assets");
        size_t before = 0, after = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[1], pilot);
            auto pod = loadPodModel(argv[2], ids.detailed);
            auto rival = loadOpponentModel(argv[2], ids.opponent);
            for (auto *part : {&pod.rightEngine, &pod.leftEngine, &pod.cockpit, &pod.rightSecondaryEngine,
                               &pod.leftSecondaryEngine, &rival.lod[0], &rival.lod[1]}) {
                size_t apart = 0, stillApart = 0;
                for (const auto &mesh : part->meshes) apart += !joinableMesh(mesh);
                const auto old = drawn(*part);
                const size_t pieces = part->meshes.size(), saved = joinPodMeshes(*part);
                const auto now = drawn(*part);
                for (const auto &mesh : part->meshes) stillApart += !joinableMesh(mesh);
                require(pieces == saved + part->meshes.size() && old.triangles == now.triangles, "Joining lost geometry");
                require(apart == stillApart, "Joined an animated or blended piece");
                require(old.sums.size() == now.sums.size(), "Joining changed a material");
                for (const auto &[key, value] : old.sums)
                    require(std::abs(value - now.sums.at(key)) <= 2e-4 * (std::abs(value) + old.triangles),
                            "Joining moved a piece");
                require(joinPodMeshes(*part) == 0, "Joining is not complete in one pass");
                before += pieces;
                after += part->meshes.size();
            }
        }
        require(after < before * 3 / 4, "Joining saved too little");
        std::cout << "PASS joined pod pieces keep geometry, motion and looks pilots=23 pieces=" << before << " after=" << after << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}