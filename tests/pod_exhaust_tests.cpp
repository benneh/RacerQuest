// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_exhaust.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("pod_exhaust_tests fixture executable assets");
        std::ifstream in(argv[1]);
        char kind;
        unsigned count = 0, uvCount = 0, failures = 0;
        float maxState = 0, maxMatrix = 0;
        while (in >> kind) {
            if (kind == 'U') {
                int old, res, want;
                float amount;
                in >> old >> res >> amount >> want;
                if (advanceOriginalTextureOffset(int16_t(old), int16_t(res), amount) != want)
                    throw std::runtime_error("Texture offset mismatch");
                ++uvCount;
                continue;
            }
            if (kind != 'E')
                throw std::runtime_error("Unknown exhaust fixture");
            PodExhaustInput input;
            PodExhaustState state, expected;
            OriginalRandom rng;
            int live, detailed, present, materials, debug, written, materialWritten;
            uint32_t expectedRandom;
            in >> input.pilot >> live >> detailed >> present >> materials >> input.flags0 >> input.flags1;
            for (auto &v : input.engineStatus)
                in >> v;
            in >> input.throttle >> input.time >> input.displayPower[0] >> input.displayPower[1] >>
                state.power[0] >> state.power[1] >> rng.state >> debug >> expected.power[0] >>
                expected.power[1] >> expectedRandom >> written >> materialWritten;
            input.livePod = live;
            input.detailed = detailed;
            input.present = uint8_t(present);
            input.materials = uint8_t(materials);
            input.debugFullPower = debug;
            const auto pose = updateOriginalPodExhaust(state, input, rng);
            bool bad = pose.written != written || pose.materialWritten != materialWritten ||
                       rng.state != expectedRandom;
            for (unsigned i = 0; i < 2; ++i) {
                float e = std::abs(state.power[i] - expected.power[i]);
                maxState = std::max(maxState, e);
                bad |= !std::isfinite(e) || e > .000001f;
            }
            for (unsigned part = 0; part < 4; ++part)
                if (written & (1 << part)) {
                    int alpha;
                    in >> alpha;
                    bad |= alpha != pose.alpha[part];
                    for (unsigned i = 0; i < 16; ++i) {
                        float v;
                        in >> v;
                        float e = std::abs(v - pose.transforms[part].m[i]);
                        maxMatrix = std::max(maxMatrix, e);
                        bad |= !std::isfinite(e) || e > .000003f;
                    }
                }
            if (!in)
                throw std::runtime_error("Truncated exhaust fixture");
            if (bad && failures++ < 10)
                std::cerr << "Exhaust mismatch=" << count << " pilot=" << input.pilot << '\n';
            ++count;
        }
        std::cout << count << " original exhaust/RNG cases, " << uvCount
                  << " exact texture offsets; state error=" << maxState << " matrix error=" << maxMatrix
                  << " failures=" << failures << '\n';
        if (count != 4600 || uvCount != 2000 || failures)
            throw std::runtime_error("Exhaust verification failed");
        const auto models = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        unsigned checked = 0, animated = 0, effectMeshes = 0;
        float maxVertex = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[2], pilot);
            const auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            const auto pod = parsePodModel(model, textures);
            for (int side : {-1, 0, 1}) {
                PodExhaustState state;
                OriginalRandom rng;
                PodSteeringPose pose;
                PodExhaustInput input;
                input.pilot = pilot;
                // A nonzero idle keeps the independently rebaked reference's
                // inverse bind invertible; exact zero is covered by the oracle.
                input.throttle = side ? 1.f : .1f;
                input.flags0 = side == 1 ? 0x800022 : 0x22;
                input.engineStatus[0] = side == -1 ? 4 : 0;
                std::vector<PodExhaustPose> frames;
                for (int step = 0; step < 120; ++step) {
                    input.time = (step + 1) / 120.;
                    frames.push_back(updateOriginalPodExhaust(state, input, rng));
                    mergePodExhaustTransforms(pose, frames.back());
                }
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
                        throw std::runtime_error("Exhaust changed model layout");
                    for (size_t m = 0; m < parts[part]->meshes.size(); ++m) {
                        const auto &mesh = parts[part]->meshes[m];
                        if (mesh.effect.part >= 0) {
                            auto effect = mesh.effect;
                            if (!mesh.translucent || effect.initialAlpha != 64.f / 255 ||
                                effect.resolution[0] <= 0 || effect.resolution[1] <= 0)
                                throw std::runtime_error("Invalid exhaust material metadata");
                            for (const auto &frame : frames)
                                updatePodExhaustMaterial(effect, frame);
                            int16_t expectedOffset = effect.initialOffset[0];
                            if (effect.animated && effect.part >= 2)
                                for (unsigned step = 0; step < frames.size(); ++step) {
                                    expectedOffset =
                                        int16_t(int(double(effect.resolution[0]) * .11f + expectedOffset));
                                    if (expectedOffset > effect.resolution[0])
                                        expectedOffset -= effect.resolution[0];
                                    if (expectedOffset < 0)
                                        expectedOffset += effect.resolution[0];
                                }
                            const float expectedAlpha =
                                effect.animated ? uint8_t(frames.back().alpha[effect.part]) / 255.f
                                                : effect.initialAlpha;
                            if (effect.offset[0] != expectedOffset ||
                                effect.offset[1] != effect.initialOffset[1] || effect.alpha != expectedAlpha)
                                throw std::runtime_error("Exhaust material animation mismatch");
                            resetPodExhaustMaterial(effect);
                            if (effect.offset != effect.initialOffset || effect.alpha != effect.initialAlpha)
                                throw std::runtime_error("Exhaust material reset mismatch");
                            ++effectMeshes;
                        }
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
        // Merged player models include Ben's secondary engines: 108 meshes.
        if (effectMeshes != 108 * 3)
            throw std::runtime_error("Unexpected exhaust mesh count: " + std::to_string(effectMeshes));
        if (!animated)
            throw std::runtime_error("No animated vertices checked");
        std::cout << checked << " hierarchy vertex comparisons, " << animated << " moved; " << effectMeshes
                  << " material checks; max vertex error=" << maxVertex << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
