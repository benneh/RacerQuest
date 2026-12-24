// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include "pod_steering.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("pod_steering_tests fixture executable assets");
        std::ifstream in(argv[1]);
        unsigned count = 0, failures = 0;
        float maxState = 0, maxMatrix = 0;
        PodSteeringInput input;
        int detailed;
        double dt;
        while (in >> input.pilot >> detailed >> input.present >> input.lodDistance >> input.flags0 >>
               input.flags1 >> input.turnRate >> input.speed >> dt) {
            input.detailed = detailed;
            PodSteeringState state, expected;
            for (auto &v : state.angles)
                in >> v;
            in >> state.rotor;
            for (auto &v : expected.angles)
                in >> v;
            in >> expected.rotor;
            bool show;
            uint64_t written;
            in >> show >> written;
            const auto pose = updateOriginalPodSteering(state, input, dt);
            bool bad = pose.showPilot != show || pose.written != written;
            for (unsigned i = 0; i < 7; ++i) {
                const float error = std::abs((i == 6 ? state.rotor : state.angles[i]) -
                                             (i == 6 ? expected.rotor : expected.angles[i]));
                maxState = std::max(maxState, error);
                bad |= !std::isfinite(error) || error > .00004f;
            }
            for (unsigned node = 0; node < 60; ++node)
                if (written & (uint64_t(1) << node))
                    for (unsigned i = 0; i < 16; ++i) {
                        float value;
                        in >> value;
                        float error = std::abs(value - pose.transforms[node].m[i]);
                        maxMatrix = std::max(maxMatrix, error);
                        bad |= !std::isfinite(error) || error > .000003f;
                    }
            if (!in)
                throw std::runtime_error("Truncated steering fixture");
            if (bad && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " pilot=" << input.pilot << " mask=" << pose.written
                          << '/' << written << '\n';
            ++count;
        }
        std::cout << count << " original steering animation cases; state error=" << maxState
                  << " matrix error=" << maxMatrix << " failures=" << failures << '\n';
        if (count != 4600 || failures)
            throw std::runtime_error("Steering animation comparison failed");
        const auto models = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        unsigned checked = 0, animated = 0;
        float maxVertex = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[2], pilot);
            const auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            const auto pod = parsePodModel(model, textures);
            for (int side : {-1, 0, 1}) {
                PodSteeringState state;
                PodSteeringPose pose;
                PodSteeringInput input;
                input.pilot = pilot;
                input.speed = 400;
                input.turnRate = float(side * 120);
                input.flags0 = side ? 0x22 : 0x222;
                for (int step = 0; step < 120; ++step)
                    mergePodSteeringPose(pose, updateOriginalPodSteering(state, input, 1. / 120));
                Bytes changed = model;
                for (unsigned header = 0; header < 60; ++header) {
                    const uint32_t node = model.u32(4 + header * 4);
                    if (!node || !(pose.written & (uint64_t(1) << header)))
                        continue;
                    for (unsigned c = 0; c < 4; ++c)
                        for (unsigned r = 0; r < 3; ++r) {
                            uint32_t bits;
                            std::memcpy(&bits, &pose.transforms[header].m[c * 4 + r], 4);
                            for (unsigned b = 0; b < 4; ++b)
                                changed.data.at(node + 28 + (c * 3 + r) * 4 + b) =
                                    uint8_t(bits >> (24 - b * 8));
                        }
                }
                // Independent reference: replace authored node matrices, then
                // reparse/bake the model instead of applying runtime corrections.
                const auto reference = parsePodModel(changed, textures);
                const Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit,
                                        &pod.rightSecondaryEngine, &pod.leftSecondaryEngine};
                const Track *expected[] = {&reference.rightEngine, &reference.leftEngine, &reference.cockpit,
                                           &reference.rightSecondaryEngine, &reference.leftSecondaryEngine};
                for (unsigned part = 0; part < 5; ++part) {
                    std::vector<Mat4> transforms;
                    evaluatePodSteeringNodes(parts[part]->transformNodes, pose, transforms);
                    const auto *buffer = transforms.data();
                    evaluatePodSteeringNodes(parts[part]->transformNodes, pose, transforms);
                    if (buffer != transforms.data())
                        throw std::runtime_error("Pose evaluation reallocates");
                    if (parts[part]->meshes.size() != expected[part]->meshes.size())
                        throw std::runtime_error("Steering changed model layout");
                    for (size_t m = 0; m < parts[part]->meshes.size(); ++m) {
                        const auto &mesh = parts[part]->meshes[m];
                        const auto matrix =
                            podSteeringMeshTransform(mesh.transformNode, mesh.inverseBind, transforms);
                        for (size_t v = 0; v < mesh.vertices.size(); ++v) {
                            const auto want = expected[part]->meshes[m].vertices.at(v).p;
                            const float error = length(matrix.point(mesh.vertices[v].p) - want);
                            maxVertex = std::max(maxVertex, error);
                            if (!std::isfinite(error) || error > .00001f)
                                throw std::runtime_error("Hierarchy/hinge mismatch pilot=" +
                                                         std::to_string(pilot));
                            animated += length(want - mesh.vertices[v].p) > .00001f;
                            ++checked;
                        }
                    }
                }
            }
        }
        if (!animated)
            throw std::runtime_error("No animated vertices checked");
        std::cout << checked << " hierarchy vertex comparisons, " << animated
                  << " moved; max vertex error=" << maxVertex << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
