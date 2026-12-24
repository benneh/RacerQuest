#include "collision.hpp"
#include "mirror_track.hpp"
#include "racer_data.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
unsigned checkCollision(Track &track, CollisionWorld &world) {
    world.updateTransforms(track.animatedWorldTransforms);
    auto posed = track.collision;
    std::vector<unsigned> moving;
    for (unsigned i = 0; i < posed.size(); ++i) {
        auto &t = posed[i];
        if (t.transformNode < 0)
            continue;
        const auto matrix = track.animatedWorldTransforms.at(t.transformNode) * t.inverseBind;
        for (auto &v : t.gameVertices)
            v = matrix.point(v);
        t.a = gameToVR(t.gameVertices[0]);
        t.b = gameToVR(t.gameVertices[1]);
        t.c = gameToVR(t.gameVertices[2]);
        t.transformNode = -1;
        moving.push_back(i);
    }
    if (moving.empty())
        return 0;
    CollisionWorld rebuilt(std::move(posed), 0);
    unsigned checked = 0;
    for (unsigned i : moving) {
        const auto &t = track.collision[i];
        const auto m = track.animatedWorldTransforms.at(t.transformNode) * t.inverseBind;
        const Vec3 a = m.point(t.gameVertices[0]), b = m.point(t.gameVertices[1]),
                   c = m.point(t.gameVertices[2]);
        const Vec3 n = normalize(cross(b - a, c - a)), center = (a + b + c) * (1.f / 3);
        if (length(n) < .5f)
            continue;
        const auto expected = rebuilt.raycastGame(center + n * 100, n * -1, 200, true, t.meshId);
        const auto actual = world.raycastGame(center + n * 100, n * -1, 200, true, t.meshId);
        if (expected.hit != actual.hit ||
            (expected.hit && (std::abs(expected.distance - actual.distance) > .01f ||
                              length(expected.normal - actual.normal) > .001f)))
            throw std::runtime_error("Animated BVH differs from independently rebuilt geometry");
        if (expected.hit)
            ++checked;
        const auto expectedSphere = rebuilt.sphereGame(center + n, 2, {0, 0, 1});
        const auto actualSphere = world.sphereGame(center + n, 2, {0, 0, 1});
        if (expectedSphere.surface.hit != actualSphere.surface.hit)
            throw std::runtime_error("Animated sphere query differs");
    }
    return checked;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("track_animation_tests assets oracle");
        std::ifstream in(argv[2]);
        Track track;
        std::unique_ptr<CollisionWorld> collision;
        unsigned collisionChecks = 0;
        unsigned model, source, flags, previousModel = 0, count = 0, channels = 0, meshes = 0, collisions = 0;
        int step, key, previousStep = -1;
        double dt;
        float time, maxError = 0;
        while (in >> model >> step >> dt >> source >> flags >> time >> key) {
            if (model != previousModel) {
                const TrackEntry *entry = nullptr;
                for (const auto &e : trackCatalog)
                    if (e.model == model)
                        entry = &e;
                if (!entry)
                    throw std::runtime_error("Unknown course");
                track = loadTrack(argv[1], model, entry->spline);
                collision = std::make_unique<CollisionWorld>(track.collision, 0);
                previousModel = model;
                previousStep = -1;
                channels += unsigned(track.transformAnimations.size());
                // Every captured render/collision bind must reproduce the decoded rest frame.
                auto checkBind = [&](int node, const Mat4 &inverse) {
                    if (node < 0)
                        return;
                    const auto identity = track.animatedWorldTransforms.at(node) * inverse;
                    for (unsigned k = 0; k < 16; ++k)
                        if (std::abs(identity.m[k] - float(k % 5 == 0)) > .02f)
                            throw std::runtime_error("Bad course inverse bind");
                };
                for (const auto &m : track.meshes) {
                    checkBind(m.transformNode, m.inverseBind);
                    meshes += m.transformNode >= 0;
                }
                for (const auto &t : track.collision) {
                    checkBind(t.transformNode, t.inverseBind);
                    collisions += t.transformNode >= 0;
                }
            }
            if (step != previousStep) {
                updateTrackTransformAnimations(track, dt);
                collisionChecks += checkCollision(track, *collision);
                previousStep = step;
            }
            const CourseTransformAnimation *a = nullptr;
            for (const auto &candidate : track.transformAnimations)
                if (candidate.source == source)
                    a = &candidate;
            if (!a || a->clock.flags != flags || a->clock.key != key ||
                std::abs(a->clock.time - time) > 1e-5f)
                throw std::runtime_error("Course clock mismatch");
            const auto &matrix = track.animationTargets.at(a->target).local;
            for (unsigned k = 0; k < 16; ++k) {
                float expected;
                if (!(in >> expected))
                    throw std::runtime_error("Truncated oracle");
                const float error = std::abs(matrix.m[k] - expected);
                maxError = std::max(maxError, error);
                if (error > 1e-4f * std::max(1.f, std::abs(expected)))
                    throw std::runtime_error(
                        "Course matrix mismatch model=" + std::to_string(model) +
                        " source=" + std::to_string(source) + " component=" + std::to_string(k) +
                        " actual=" + std::to_string(matrix.m[k]) + " expected=" + std::to_string(expected));
            }
            ++count;
        }
        if (count != 3732 || channels != 622)
            throw std::runtime_error("Missing course cases");
        if (!collisionChecks)
            throw std::runtime_error("No moving collision coverage");
        // Mirroring must commute with a subsequent animation update.
        auto mirrored = track;
        mirrorTrack(mirrored);
        updateTrackTransformAnimations(track, .125);
        updateTrackTransformAnimations(mirrored, .125);
        Mat4 reflect;
        reflect.m[0] = -1;
        for (unsigned i = 0; i < track.animatedWorldTransforms.size(); ++i) {
            const auto expected = reflect * track.animatedWorldTransforms[i] * reflect;
            for (unsigned k = 0; k < 16; ++k)
                if (std::abs(expected.m[k] - mirrored.animatedWorldTransforms[i].m[k]) > 1e-4f)
                    throw std::runtime_error("Mirrored animation mismatch");
        }
        std::cout << "PASS " << count << " original course transform/clock cases, " << channels
                  << " channels; binds=" << meshes << " render/" << collisions
                  << " collision; moving_ray_checks=" << collisionChecks << "; max_error=" << maxError
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
