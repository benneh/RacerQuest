// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_exhaust.hpp"
#include "racer_data.hpp"
#include "smoke.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static SmokeState read(std::istream &in) {
    SmokeState s;
    s.active = true;
    in >> s.type >> s.flags >> s.lifetime >> s.count;
    for (auto &v : s.transform.m)
        in >> v;
    in >> s.velocity.x >> s.velocity.y >> s.velocity.z;
    for (auto &v : s.values)
        in >> v;
    return s;
}
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("smoke_tests fixture damage-fixture assets");
        std::ifstream in(argv[1]);
        char kind;
        unsigned count = 0, failures = 0;
        float maxMatrix = 0, maxState = 0, maxScroll = 0;
        while (in >> kind) {
            bool bad = false;
            auto equal = [&](float a, float b, float tolerance, float &maximum) {
                float e = std::abs(a - b);
                maximum = std::max(maximum, e);
                bad |= !std::isfinite(e) || e > tolerance;
            };
            if (kind == 'S') {
                int type;
                uint32_t flags;
                float life, scale;
                Vec3 pos;
                in >> type >> flags >> life >> scale >> pos.x >> pos.y >> pos.z;
                const auto actual = spawnOriginalSmoke(type, flags, life, pos, scale), expected = read(in);
                bad = actual.type != expected.type || actual.flags != expected.flags ||
                      actual.count != expected.count || actual.lifetime != expected.lifetime;
                for (unsigned i = 0; i < 16; ++i)
                    equal(actual.transform.m[i], expected.transform.m[i], 0, maxMatrix);
                equal(length(actual.velocity - expected.velocity), 0, 0, maxState);
                for (unsigned i = 0; i < SmokeParameterCount; ++i)
                    equal(actual.values[i], expected.values[i], 0, maxState);
            } else if (kind == 'T') {
                auto actual = read(in);
                double dt;
                int active;
                float life, tail, front;
                in >> dt >> active >> life >> tail >> front;
                tickOriginalSmoke(actual, dt);
                bad = actual.active != bool(active);
                equal(actual.lifetime, life, 0, maxState);
                equal(actual.values[WindowTail], tail, 0, maxState);
                equal(actual.values[WindowFront], front, 0, maxState);
            } else if (kind == 'A') {
                auto state = read(in);
                double dt;
                unsigned present, materials;
                in >> dt >> present >> materials;
                const auto result = animateOriginalSmoke(state, dt, present, materials);
                for (unsigned i = 0; i < 5; ++i) {
                    float v;
                    in >> v;
                    equal(state.values[Spin0 + i], v, .0001f, maxState);
                }
                for (unsigned i = 0; i < 5; ++i) {
                    const auto &p = result[i];
                    bad |= p.written != bool(present & (1 << i));
                    if (!(present & (1 << i)))
                        continue;
                    int visible;
                    in >> visible;
                    bad |= p.visible != bool(visible);
                    for (unsigned k = 0; k < 16; ++k) {
                        float v;
                        in >> v;
                        equal(p.transform.m[k], v, .00002f, maxMatrix);
                    }
                    if (materials & (1 << i)) {
                        for (unsigned c = 0; c < 4; ++c) {
                            int v;
                            in >> v;
                            if (p.colour[c] != v) {
                                if (failures < 5)
                                    std::cerr << "Colour " << count << ' ' << i << ' ' << c << " want=" << v
                                              << " got=" << p.colour[c] << '\n';
                                bad = true;
                            }
                        }
                        float v;
                        in >> v;
                        equal(p.scroll, v, .0000001f, maxScroll);
                    }
                }
            } else
                throw std::runtime_error("Unknown smoke fixture kind");
            if (!in)
                throw std::runtime_error("Truncated smoke fixture");
            if (bad) {
                if (failures < 5)
                    std::cerr << "Mismatch " << kind << ' ' << count << '\n';
                ++failures;
            }
            ++count;
        }
        std::cout << count << " original smoke cases; matrix error=" << maxMatrix
                  << " state error=" << maxState << " scroll error=" << maxScroll << " failures=" << failures
                  << '\n';
        if (count != 6000 || failures)
            throw std::runtime_error("Smoke comparison failed");
        std::ifstream damage(argv[2]);
        DamageSmokeInput input;
        unsigned damageCount = 0;
        float damageError = 0;
        auto readAttachment = [&](SmokeState &s) {
            damage >> s.active >> s.lifetime;
            for (unsigned k = 12; k < 15; ++k)
                damage >> s.transform.m[k];
            damage >> s.velocity.x >> s.velocity.y >> s.velocity.z;
        };
        while (damage >> input.pilot) {
            damage >> input.detailed >> input.flags0 >> input.flags1;
            for (auto &s : input.status)
                damage >> s;
            for (auto &m : input.engines)
                for (auto &v : m.m)
                    damage >> v;
            std::array<SmokeState, 2> actual, expected;
            for (auto &s : actual)
                readAttachment(s);
            for (auto &s : expected)
                readAttachment(s);
            if (!damage)
                throw std::runtime_error("Truncated damage smoke fixture");
            updateOriginalDamageSmoke(actual, input);
            for (unsigned side = 0; side < 2; ++side) {
                auto &a = actual[side];
                const auto &e = expected[side];
                if (a.active != e.active || a.lifetime != e.lifetime)
                    throw std::runtime_error("Smoke ownership/lifetime mismatch");
                float error = length(a.velocity - e.velocity);
                for (unsigned k = 12; k < 15; ++k)
                    error = std::max(error, std::abs(a.transform.m[k] - e.transform.m[k]));
                damageError = std::max(damageError, error);
                if (!std::isfinite(error) || error > .00001f)
                    throw std::runtime_error("Smoke attachment mismatch");
            }
            ++damageCount;
        }
        if (damageCount != 2400)
            throw std::runtime_error("Missing damage smoke cases");
        std::cout << damageCount << " original damage smoke cases; attachment error=" << damageError << '\n';
        const auto models = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        auto asset = parseSmokeAsset(models.asset(147, 2, 1), textures);
        if (asset.meshes.size() != 1 || !asset.meshes[0].effect.smoke)
            throw std::runtime_error("Missing smoke geometry/material");
        const auto &texture = asset.textures.at(asset.meshes[0].texture);
        unsigned transparent = 0, opaque = 0;
        for (size_t p = 3; p < texture.rgba.size(); p += 4) {
            transparent += texture.rgba[p] == 0;
            opaque += texture.rgba[p] > 0;
        }
        if (!transparent || !opaque)
            throw std::runtime_error("Smoke opacity lost");
        // Continuous fire stays alive; repair lets its final particles fade away.
        std::array<SmokeState, 2> smoke;
        auto material = asset.meshes[0].effect;
        input = {};
        input.status[0] = 8;
        input.status[3] = 8;
        unsigned visible = 0;
        for (unsigned i = 0; i < 1200; ++i) {
            for (auto &s : smoke)
                tickOriginalSmoke(s, 1. / 120);
            updateOriginalDamageSmoke(smoke, input);
            for (auto &s : smoke)
                for (const auto &p : animateOriginalSmoke(s, 1. / 120)) {
                    visible += p.visible;
                    updateSmokeMaterial(material, p);
                    if (material.colour.x != p.colour[0] / 255.f || material.alpha != p.colour[3] / 255.f)
                        throw std::runtime_error("Smoke material did not follow particle");
                }
        }
        if (!smoke[0].active || !smoke[1].active || !visible)
            throw std::runtime_error("Continuous smoke failed");
        input.status = {};
        for (unsigned i = 0; i < 720; ++i) {
            for (auto &s : smoke)
                tickOriginalSmoke(s, 1. / 120);
            updateOriginalDamageSmoke(smoke, input);
            for (auto &s : smoke)
                animateOriginalSmoke(s, 1. / 120);
        }
        if (smoke[0].active || smoke[1].active)
            throw std::runtime_error("Repaired smoke did not expire");
        auto saved = material;
        updateSmokeMaterial(material, {});
        if (material.offset != saved.offset || material.alpha != saved.alpha)
            throw std::runtime_error("Inactive smoke modified material");
        resetPodExhaustMaterial(material);
        if (material.offset != material.initialOffset || material.alpha != material.initialAlpha ||
            length(material.colour - material.initialColour) != 0)
            throw std::runtime_error("Smoke material reset failed");
        input.status[0] = 8;
        updateOriginalDamageSmoke(smoke, input);
        input.flags0 = 0x4000;
        updateOriginalDamageSmoke(smoke, input);
        tickOriginalSmoke(smoke[0], 1. / 120);
        if (smoke[0].active)
            throw std::runtime_error("Crash smoke cancellation failed");
        std::cout << "Smoke geometry/texture alpha; continuous fire and repair decay passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
