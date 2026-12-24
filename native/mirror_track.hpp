#pragma once
#include "racer_data.hpp"
namespace rq {
inline Vec3 reflectTrack(Vec3 p) {
    return {-p.x, p.y, p.z};
}
// Reflect the decoded world before building collision acceleration/route caches.
// Reverse triangle winding so one-sided surfaces retain their physical front.
// Pod models are loaded separately and retain their original handedness.
inline void mirrorTrack(Track &track) {
    track.animationMirrored = !track.animationMirrored;
    for(auto &point:track.lightStreaks)if(point.valid)point.position=reflectTrack(point.position);
    for (auto &[source, trigger] : track.triggers) {
        trigger.center = reflectTrack(trigger.center);
        trigger.direction = reflectTrack(trigger.direction);
    }
    for (auto &[source, bounds] : track.nodeFirstMeshBounds)
        for (auto &point : bounds)
            point = reflectTrack(point);
    for (auto &[mesh, binding] : track.terrainLights) {
        binding.light.direction = reflectTrack(binding.light.direction);
        binding.light.stripeAxis = reflectTrack(binding.light.stripeAxis);
    }
    for (auto &mesh : track.meshes) {
        for (auto &v : mesh.vertices) {
            v.p = reflectTrack(v.p);
            v.normal = reflectTrack(v.normal);
        }
        mesh.center = reflectTrack(mesh.center);
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    }
    for (auto &t : track.collision) {
        t.a = reflectTrack(t.a);
        auto b = reflectTrack(t.b);
        t.b = reflectTrack(t.c);
        t.c = b;
        for (auto &v : t.gameVertices)
            v = reflectTrack(v);
        std::swap(t.gameVertices[1], t.gameVertices[2]);
    }
    for (auto &p : track.spline) {
        p.p = reflectTrack(p.p);
        p.in = reflectTrack(p.in);
        p.out = reflectTrack(p.out);
    }
    for (auto &p : track.route.points) {
        p.position = reflectTrack(p.position);
        p.up = reflectTrack(p.up);
        p.handleIn = reflectTrack(p.handleIn);
        p.handleOut = reflectTrack(p.handleOut);
    }
    // Conjugation keeps any later hierarchy evaluation in the reflected frame.
    Mat4 reflection;
    reflection.m[0] = -1;
    for (auto &node : track.transformNodes) {
        node.local = reflection * node.local * reflection;
        node.pivot = reflectTrack(node.pivot);
    }
    for (auto &mesh : track.meshes) {
        mesh.inverseBind = reflection * mesh.inverseBind * reflection;
        mesh.referenceInverseBind = reflection * mesh.referenceInverseBind * reflection;
    }
    for (auto &triangle : track.collision)
        triangle.inverseBind = reflection * triangle.inverseBind * reflection;
    for (auto &matrix : track.animatedWorldTransforms)
        matrix = reflection * matrix * reflection;
}
} // namespace rq
