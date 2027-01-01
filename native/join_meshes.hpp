// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <algorithm>
#include <cmath>

namespace rq {
// Pod models arrive as dozens of pieces of about a dozen triangles. Eleven detailed
// rivals then cost the headset some 1800 draws a frame, far more than their pixels do.
// Join opaque pieces that share a material and always move together. Vertices are
// untouched, and pieces that animate, blend or ignore depth keep their own draw.
struct MeshMotion {
    int anchor = -1; // Nearest node that a pose may move, or -1 for the part itself.
    Mat4 offset;     // Fixed placement below that node.
};
inline MeshMotion meshMotion(const Track &part, const Mesh &mesh) {
    MeshMotion motion;
    if (mesh.transformNode < 0) return motion;
    motion.offset = mesh.inverseBind;
    for (int node = mesh.transformNode; node >= 0;) {
        const auto &source = part.transformNodes.at(size_t(node));
        if (source.header >= 0 || source.animationTarget >= 0) {
            motion.anchor = node;
            break;
        }
        motion.offset = source.local * motion.offset;
        node = source.parent;
    }
    return motion;
}
inline bool joinableMesh(const Mesh &mesh) {
    const auto &effect = mesh.effect;
    const auto &material = mesh.courseMaterial;
    return !mesh.translucent && !mesh.sharedVertices && !mesh.sky && effect.part < 0 && !effect.animated &&
           !effect.plume && !effect.smoke && !effect.debris && !material.blend && material.depthWrite &&
           material.depthTest && !mesh.indices.empty();
}
inline bool sameMeshLook(const Mesh &a, const Mesh &b) {
    const auto &x = a.courseMaterial, &y = b.courseMaterial;
    return a.texture == b.texture && a.textureMirror == b.textureMirror && a.textureOffset == b.textureOffset &&
           a.lit == b.lit && a.visibleFaces == b.visibleFaces && a.pilotPart == b.pilotPart && x.mode == y.mode &&
           x.cutout == y.cutout && x.primitive == y.primitive && x.primitiveAlpha == y.primitiveAlpha;
}
inline bool sameMeshMotion(const MeshMotion &a, const MeshMotion &b) {
    if (a.anchor != b.anchor) return false;
    for (unsigned i = 0; i < 16; ++i)
        if (std::abs(a.offset.m[i] - b.offset.m[i]) > (i >= 12 && i < 15 ? 1e-3f : 1e-5f)) return false;
    return true;
}
// Returns how many draws were saved. Pieces join the first matching one, in order.
inline size_t joinPodMeshes(Track &part) {
    std::vector<Mesh> joined;
    std::vector<MeshMotion> motions;
    std::vector<bool> open;
    for (auto &mesh : part.meshes) {
        const bool joinable = joinableMesh(mesh);
        const auto motion = joinable ? meshMotion(part, mesh) : MeshMotion{};
        size_t into = joined.size();
        if (joinable)
            for (size_t i = 0; i < joined.size(); ++i)
                if (open[i] && sameMeshLook(joined[i], mesh) && sameMeshMotion(motions[i], motion)) {
                    into = i;
                    break;
                }
        if (into == joined.size()) {
            joined.push_back(std::move(mesh));
            motions.push_back(motion);
            open.push_back(joinable);
            continue;
        }
        auto &target = joined[into];
        const auto base = uint32_t(target.vertices.size());
        target.vertices.insert(target.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        for (const auto index : mesh.indices) target.indices.push_back(base + index);
        // The smallest sphere around both pieces' spheres keeps every bound conservative.
        const Vec3 between = mesh.center - target.center;
        const float distance = length(between);
        if (distance + mesh.radius > target.radius) {
            if (distance + target.radius <= mesh.radius) {
                target.center = mesh.center;
                target.radius = mesh.radius;
            } else {
                const float radius = (distance + target.radius + mesh.radius) * .5f;
                target.center = target.center + between * ((radius - target.radius) / distance);
                target.radius = radius;
            }
        }
    }
    const size_t saved = part.meshes.size() - joined.size();
    part.meshes = std::move(joined);
    return saved;
}
} // namespace rq
