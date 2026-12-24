// SPDX-License-Identifier: AGPL-3.0-or-later
#include "energy_binder.hpp"
#include "player_pod_motion.hpp"
#include "pod_cables.hpp"
#include "pod_view.hpp"
#include "vehicle.hpp"
#include <iostream>
using namespace rq;
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
float difference(const Mat4 &a, const Mat4 &b) {
    float error = 0;
    for (unsigned i = 0; i < 16; ++i) {
        require(std::isfinite(a.m[i]) && std::isfinite(b.m[i]), "Non-finite pod pose");
        error = std::max(error, std::abs(a.m[i] - b.m[i]));
    }
    return error;
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "player_pod_motion_tests executable assets");
        auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        auto binder = parseEnergyBinderAsset(models.asset(146, 2, 1), textures);
        updateEnergyBinderAnimation(binder, 0);
        unsigned frames = 0, moved = 0;
        float maximumRelativeError = 0, maximumAttachmentError = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            auto ids = readPodModelIds(argv[1], pilot);
            auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            auto pod = parsePodModel(model, textures);
            auto motion = preparePlayerPodMotion(argv[1], pilot, pod);
            auto cables = preparePlayerPodCables(argv[1], pilot, pod);
            const auto binderAnchor = readEnergyBinderAttachment(argv[1], pilot);
            const auto expectedOffsets = readPodVisualOffsets(argv[1], pilot);
            std::array<const Vertex *, 4> buffers;
            for (unsigned c = 0; c < 4; ++c)
                buffers[c] = cables.meshes[c].vertices.data();
            PodPoseInput input;
            input.motion.flags0 = 0x22;
            for (unsigned frame = 0; frame < 360; ++frame) {
                const float t = frame * .012f;
                input.body =
                    originalPodPartRotation(Mat4::translation({100 * std::sin(t), 25 * t, 10 + std::sin(t)}),
                                            30 * std::sin(t), {0, 0, 1});
                input.body = originalPodPartRotation(input.body, 8 * std::sin(t * 3), {1, 0, 0});
                input.body = originalPodPartRotation(input.body, 20 * std::sin(t * 2), {0, 1, 0});
                require(difference(vrTransformToGame(gameTransformToVR(input.body)), input.body) < .0001f,
                        "Pose coordinate conversion lost body alignment");
                input.motion.speed = frame < 20 ? 0 : 400 + 200 * std::sin(t);
                input.motion.bank = 30 * std::sin(t * 2);
                input.motion.pitch = -.4f;
                input.motion.wallVelocity = frame % 50 == 0 ? Vec3{1, -1, .3f} : Vec3{};
                input.groundHeight = input.body.m[14] - 2;
                if (frame == 180)
                    motion.recover();
                motion.update(input, frame % 2 ? 1. / 120 : 1. / 90);
                for (bool stable : {false, true}) {
                    motion.present(input.body, stable);
                    const auto cockpit = input.body * Mat4::translation(motion.restOffsets[2]);
                    const Vec3 eye{.1f, -.2f, .8f};
                    const auto renderBody = gameTransformToVR(input.body);
                    const auto seat = playerPodView(motion, renderBody, eye, .4f, stable);
                    const auto expectedEye =
                        stable ? seatedViewPosition(renderBody, expectedOffsets, eye)
                               : gameToVR(motion.parts[2].point(
                                     eye + (motion.layout.cockpitOffset - motion.restOffsets[2]) +
                                     Vec3{0, 0, .4f}));
                    require(length(seat.position - expectedEye) == 0,
                            "Animated seat detached from its selected cockpit");
                    const auto immersive = immersivePodView(motion, eye, .4f);
                    require(length(Vec3{immersive.m[12], immersive.m[13], immersive.m[14]} - expectedEye) < .000001f,
                            "Immersive camera detached from the animated pilot position");
                    const auto cockpitVr = gameTransformToVR(motion.parts[2]);
                    for (unsigned c = 0; c < 3; ++c)
                        for (unsigned row = 0; row < 3; ++row)
                            require(immersive.m[c * 4 + row] == cockpitVr.m[c * 4 + row],
                                    "Immersive camera lost cockpit pitch, roll or yaw");
                    const float expectedYaw = stable
                                                  ? std::atan2(renderBody.m[8], renderBody.m[10])
                                                  : std::atan2(-motion.parts[2].m[4], motion.parts[2].m[5]);
                    require(seat.yaw == expectedYaw, "Animated seat heading does not match its cockpit");
                    require(difference(motion.parts[2], stable ? cockpit : motion.originalParts[2]) == 0,
                            "Cockpit preference did not retain its exact reference");
                    for (unsigned p = 0; p < 5; ++p) {
                        const auto relative = inverseRigid(motion.parts[2]) * motion.parts[p];
                        const auto original = inverseRigid(motion.originalParts[2]) * motion.originalParts[p];
                        maximumRelativeError = std::max(maximumRelativeError, difference(relative, original));
                        require(difference(relative, original) < .001f,
                                "Stabilization changed relative assembly");
                    }
                    if (pilot == 14)
                        require(difference(motion.parts[0], motion.parts[2]) == 0 &&
                                    difference(motion.parts[1], motion.parts[2]) == 0,
                                "Neva shared body split");
                    const auto rawState = motion.state;
                    const auto firstPose = motion.parts;
                    motion.present(input.body, stable);
                    require(motion.state.wobble.phase == rawState.wobble.phase &&
                                difference(firstPose[0], motion.parts[0]) == 0,
                            "Second eye advanced animation");
                    cables.update(120 * std::sin(t), motion.parts);
                    for (unsigned c = 0; c < 4; ++c) {
                        const auto &mesh = cables.meshes[c];
                        require(buffers[c] == mesh.vertices.data(), "Animation allocated a new cable buffer");
                        if (mesh.vertices.empty())
                            continue;
                        const float side = c % 2 ? -1.f : 1.f, level = c < 2 ? 1.f : -1.f;
                        const Vec3 a =
                            motion.parts[2].point({cables.anchors.cockpit.x * side, cables.anchors.cockpit.y,
                                                   cables.anchors.cockpit.z});
                        const Vec3 b = motion.parts[c < 2 ? c : c + 1].point(
                            {cables.anchors.engine.x * side, cables.anchors.engine.y,
                             cables.anchors.engine.z * level});
                        const float error = std::max(length(cables.transforms[c].point({}) - a),
                                                     length(cables.transforms[c].point({0, -100, 0}) - b));
                        maximumAttachmentError = std::max(maximumAttachmentError, error);
                        require(error < .001f, "Moving cable detached from a pod part");
                        for (unsigned v = 0; v < mesh.vertices.size(); ++v) {
                            const auto local =
                                c < 2 ? cables.geometry[c].positions[v] : cables.secondaryVertices[c - 2][v];
                            require(length(mesh.vertices[v].p - gameToVR(cables.transforms[c].point(local))) <
                                        .00001f,
                                    "Cable vertices lagged behind their attachment frame");
                        }
                    }
                    require(cables.update(120 * std::sin(t), motion.parts) == std::array<bool, 4>{},
                            "Unchanged attachment geometry rebuilt");
                    if (pilot != 14) {
                        const auto endpoints = energyBinderEndpoints(binderAnchor, motion.parts, pilot == 19);
                        for (unsigned beam = 0; beam < (pilot == 19 ? 2u : 1u); ++beam) {
                            EnergyBinderPose pose;
                            float clock = 1000;
                            updateOriginalEnergyBinder(pose, clock, 0, 2, endpoints[beam][0],
                                                       endpoints[beam][1]);
                            const auto transforms =
                                energyBinderMeshTransforms(binder, pose, motion.parts[2].point({0, 0, 1}));
                            for (unsigned m = 0; m < 2; ++m) {
                                const auto error =
                                    std::max(length(transforms[m].point({0, 0, 10}) - endpoints[beam][0]),
                                             length(transforms[m].point({0, 0, -10}) - endpoints[beam][1]));
                                maximumAttachmentError = std::max(maximumAttachmentError, error);
                                require(error < .001f, "Moving binder detached from an engine");
                            }
                        }
                    }
                }
                moved +=
                    difference(motion.parts[0], input.body * Mat4::translation(motion.restOffsets[0])) > .01f;
                ++frames;
            }
        }
        // Snapshot bridge does not change physics, and has valid ground at spawn.
        CollisionTriangle floor{
            gameToVR({-1000, -1000, 0}), gameToVR({1000, -1000, 0}), gameToVR({0, 1000, 0}), 1, 3, 0, 0};
        CollisionWorld world({floor});
        PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
        require(car.reset(TrackQueries(world), {0, 0, 5}, {0, 1, 0}), "Vehicle pose test spawn failed");
        require(car.animationInput().groundHeight == 0,
                "Animation spawn used an uninitialized ground matrix");
        for (unsigned i = 0; i < 120; ++i) {
            car.step(TrackQueries(world), {}, 1. / 120);
            const auto a = car.animationInput();
            require(difference(gameTransformToVR(a.body), podBodyPose(car.position, car.forward, car.up)) <
                        .0001f,
                    "Animation and vehicle body diverged");
            require(a.motion.flags0 == car.motionState().speed.flags0 && a.motion.speed == car.speed &&
                        std::isfinite(a.groundHeight),
                    "Animation snapshot lost live physics state");
        }
        require(moved > 7000, "Independent engine movement missing");
        std::cout << "PASS " << frames
                  << " animated frames across 23 pods, both cockpit modes, recovery, buffer reuse and stereo "
                     "freeze; relative error="
                  << maximumRelativeError << " attachment error=" << maximumAttachmentError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
