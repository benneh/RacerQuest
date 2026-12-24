// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fireball.hpp"
#include "pod_animation.hpp"
#include "recovery.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 5)
            throw std::runtime_error("fireball_tests fixture animation-fixture assets dispatch-fixture");
        std::ifstream file(argv[1]);
        char kind;
        unsigned count = 0, failures = 0;
        float maximum = 0, rotationError = 0;
        while (file >> kind) {
            bool bad = false;
            if (kind == 'A') {
                std::vector<float> times(2);
                std::vector<AxisAngle> values(2);
                float time;
                AxisAngle expected;
                for (auto &v : times)
                    file >> v;
                for (auto &a : values)
                    for (auto &v : a)
                        file >> v;
                file >> time;
                for (auto &v : expected)
                    file >> v;
                auto actual = originalAnimationAxisAngle(times, values, time, 0);
                // Axis-angle has equivalent sign/360-degree representations; compare the rotation it
                // produces.
                auto a = originalPodPartRotation(Mat4{}, actual[3], {actual[0], actual[1], actual[2]});
                auto e =
                    originalPodPartRotation(Mat4{}, expected[3], {expected[0], expected[1], expected[2]});
                for (unsigned k = 0; k < 16; ++k) {
                    float error = std::abs(a.m[k] - e.m[k]);
                    rotationError = std::max(rotationError, error);
                    bad |= !std::isfinite(error) || error > .0002f;
                }
            } else {
                bool available, done;
                int engine;
                OriginalRandom random;
                float scale;
                std::array<Vec3, 3> anchors;
                Vec3 pos;
                FireballState state;
                file >> available >> done >> engine >> random.state >> scale;
                for (auto &p : anchors)
                    file >> p.x >> p.y >> p.z;
                file >> pos.x >> pos.y >> pos.z >> state.visible;
                state.engine = engine;
                for (auto &v : state.transform.m)
                    file >> v;
                uint32_t seed;
                int resultEngine;
                bool visible, written;
                Mat4 expected;
                file >> seed >> resultEngine >> visible >> written;
                for (auto &v : expected.m)
                    file >> v;
                if (kind == 'S')
                    bad = spawnOriginalFireball(state, random, available, done, engine, anchors, pos,
                                                scale) != written;
                else
                    updateOriginalFireball(state, available, done, anchors);
                bad |= random.state != seed || state.engine != resultEngine || state.visible != visible;
                for (unsigned k = 0; k < 16; ++k) {
                    float error = std::abs(state.transform.m[k] - expected.m[k]);
                    maximum = std::max(maximum, error);
                    bad |= !std::isfinite(error) || error > .00001f;
                }
            }
            if (!file)
                throw std::runtime_error("Truncated fireball fixture");
            if (bad) {
                if (failures < 8)
                    std::cerr << "Mismatch " << kind << ' ' << count << '\n';
                ++failures;
            }
            ++count;
        }
        std::cout << count << " fireball/rotation cases; matrix error=" << maximum
                  << " rotation error=" << rotationError << " failures=" << failures << '\n';
        if (count != 5400 || failures)
            throw std::runtime_error("Fireball comparison failed");
        const auto models = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        auto asset = parseFireballAsset(models.asset(318, 2, 1), textures);
        std::ifstream animation(argv[2]);
        bool restart;
        unsigned frames = 0;
        float maximumAnimation = 0, maximumTime = 0;
        while (animation >> restart) {
            double dt;
            animation >> dt;
            if (restart)
                restartOriginalFireballAnimation(asset);
            const auto pose = updateOriginalFireballAnimation(asset, dt);
            bool bad = pose.written != 255;
            for (unsigned i = 0; i < 8; ++i) {
                uint32_t flags;
                float time;
                int key;
                animation >> flags >> time >> key;
                const auto &clock = asset.channels[i].clock;
                float te = std::abs(time - clock.time);
                maximumTime = std::max(maximumTime, te);
                bad |= clock.flags != flags || clock.key != key || te > .000003f;
                for (unsigned k = 0; k < 16; ++k) {
                    float expected;
                    animation >> expected;
                    float error = std::abs(pose.transforms[i].m[k] - expected);
                    maximumAnimation = std::max(maximumAnimation, error);
                    bad |= !std::isfinite(error) || error > .0002f;
                }
            }
            bool done;
            animation >> done;
            bad |= originalFireballAnimationDone(asset) != done;
            if (!animation)
                throw std::runtime_error("Truncated fireball animation fixture");
            if (bad && failures++ < 8)
                std::cerr << "Debris animation mismatch frame=" << frames << '\n';
            ++frames;
        }
        std::cout << frames << " debris frames / " << frames * 8
                  << " channel updates; matrix error=" << maximumAnimation << " time error=" << maximumTime
                  << " failures=" << failures << '\n';
        if (frames != 1800 || failures)
            throw std::runtime_error("Fireball animation comparison failed");
        // Every reused mesh instance must inherit its channel transform.
        restartOriginalFireballAnimation(asset);
        auto pose = updateOriginalFireballAnimation(asset, 0);
        pose = updateOriginalFireballAnimation(asset, .1);
        std::vector<Mat4> transforms;
        evaluatePodSteeringNodes(asset.geometry.transformNodes, pose, transforms);
        unsigned moving = 0;
        for (const auto &mesh : asset.geometry.meshes) {
            const auto matrix = podSteeringMeshTransform(mesh.transformNode, mesh.inverseBind, transforms);
            float displacement = 0;
            for (const auto &v : mesh.vertices)
                displacement = std::max(displacement, length(matrix.point(v.p) - v.p));
            if (displacement > .0001f)
                ++moving;
        }
        if (moving != 40)
            throw std::runtime_error("Not all debris instances animate");
        std::cout << "All 40 debris mesh instances inherit animated transforms\n";
        std::ifstream dispatch(argv[4]);
        uint32_t flags0;
        unsigned dispatchCount = 0;
        while (dispatch >> flags0) {
            unsigned side, expectedSounds;
            bool ready;
            OriginalRandom random;
            uint32_t expectedFlags0, expectedFlags1, expectedRandom;
            float expectedTimer;
            int expectedEngine;
            dispatch >> side >> ready >> random.state >> expectedFlags0 >> expectedFlags1 >> expectedTimer >>
                expectedRandom >> expectedEngine >> expectedSounds;
            SpeedState speed;
            speed.flags0 = flags0;
            FireballState debris;
            float timer = 0;
            auto event = startOriginalExplosion(
                speed, timer, side, random, {}, [&](int engine, float scale, OriginalRandom &rng) {
                    spawnOriginalFireball(debris, rng, true, ready, engine,
                                          {{{}, {11, 12, 13}, {21, 22, 23}}}, {}, scale);
                });
            bool bad = speed.flags0 != expectedFlags0 || speed.flags1 != expectedFlags1 ||
                       std::abs(timer - expectedTimer) > .000001f || random.state != expectedRandom ||
                       debris.engine != expectedEngine ||
                       (event.started && event.side ? 2u : 0u) != expectedSounds;
            for (unsigned i = 0; i < expectedSounds; ++i) {
                unsigned sound;
                float pitch;
                dispatch >> sound >> pitch;
                bad |= event.sounds.at(i) != sound || std::abs(event.pitches.at(i) - pitch) > .000001f;
            }
            if (!dispatch || bad)
                throw std::runtime_error("Combined explosion/debris/RNG mismatch");
            ++dispatchCount;
        }
        if (dispatchCount != 128)
            throw std::runtime_error("Missing debris dispatch cases");
        auto require = [](bool ok, const char *message) {
            if (!ok)
                throw std::runtime_error(message);
        };
        SharedFireball shared;
        OriginalRandom random;
        const auto seed = random.state;
        std::array<Vec3, 3> anchors{{{}, {1, 2, 3}, {-1, 2, 3}}};
        require(!shared.spawn(0, 1, anchors, {}, .3f, random) && random.state == seed,
                "Unavailable debris consumed random values");
        shared.load(parseFireballAsset(models.asset(318, 2, 1), textures));
        require(!shared.spawn(0, 1, anchors, {}, .3f, random), "Initial animation gate bypassed");
        for (int i = 0; i < 400; ++i)
            shared.advance(1. / 120);
        require(shared.spawn(0, 1, anchors, {}, .3f, random), "Completed effect was unavailable");
        const auto afterSpawn = random.state;
        require(!shared.spawn(1, 2, anchors, {}, .3f, random) && random.state == afterSpawn &&
                    shared.owner() == 0,
                "Active effect stolen or RNG consumed");
        shared.advance(1. / 120);
        require(shared.asset.channels[0].clock.time == 0, "Spawn skipped time-zero sample");
        anchors[1] = {4, 5, 6};
        shared.follow(1, anchors);
        require(length(shared.state.transform.point({}) - Vec3{1, 2, 3}) == 0, "Non-owner moved debris");
        shared.follow(0, anchors);
        require(length(shared.state.transform.point({}) - anchors[1]) == 0, "Owner anchor not followed");
        for (int i = 0; i < 400; ++i)
            shared.advance(1. / 120);
        require(!shared.state.visible && shared.owner() == -1, "Completed effect retained ownership");
        require(shared.spawn(1, 2, anchors, {}, .3f, random), "Effect not reusable");
        shared.follow(0, anchors);
        require(length(shared.state.transform.point({}) - anchors[2]) == 0, "Stale owner changed new burst");
        std::cout << "PASS 128 combined debris/sound/RNG cases; shared ownership, gate, anchor and reuse\n";
        SpeedState hotSpeed;
        hotSpeed.flags0 = 0x800000;
        HeatState heat;
        heat.temperature = -1;
        PodStats stats{};
        stats.heatRate = 1;
        OriginalRandom heatRandom, expectedHeatRandom;
        for (int i = 0; i < 16; ++i)
            expectedHeatRandom.next();
        unsigned heatBursts = 0;
        auto fire = [&](int engine, float scale, OriginalRandom &rng) {
            require((engine == 1 || engine == 2) && scale == .1f && (hotSpeed.flags0 & 0x800000),
                    "Heat debris dispatch ordering/parameters");
            ++heatBursts;
            for (int i = 0; i < 15; ++i)
                rng.next();
        };
        auto event = updateOriginalHeat(hotSpeed, heat, stats, 1. / 120, heatRandom, fire);
        require(heatBursts == 1 && heatRandom.state == expectedHeatRandom.state && event.damagedPart >= 0 &&
                    (heat.engineStatus[event.damagedPart] & 8),
                "Heat onset did not dispatch debris");
        heat.engineStatus.fill(8);
        heat.temperature = -1;
        updateOriginalHeat(hotSpeed, heat, stats, 1. / 120, heatRandom, fire);
        require(heatBursts == 1, "Existing engine fire replayed debris");
        unsigned palettes = 0, variants = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(std::string(argv[3]) + "/SWEP1RCR.EXE", pilot);
            for (unsigned detailed = 0; detailed < 2; ++detailed) {
                auto source = detailed ? mergeAlternateModel(models.asset(ids.detailed, 2, 1),
                                                             models.asset(ids.alternate, 2, 1),
                                                             models.asset(ids.alternate, 2, 0))
                                       : models.asset(ids.opponent, 2, 1);
                auto palette = appendFireballMaterials(shared.asset, source, textures, detailed ? 1 : 0);
                require(!palette.empty() && palette.size() <= 10, "Missing/bloated pilot debris palette");
                for (unsigned i = 0; i < 400; ++i)
                    shared.advance(1. / 120);
                require(shared.spawn(int(pilot), 1, anchors, {}, .3f, random, palette),
                        "Palette spawn failed");
                auto first = std::find(palette.begin(), palette.end(), unsigned(shared.materialSelection[0]));
                require(first != palette.end(), "Wrong source pilot material");
                for (unsigned i = 0; i < 5; ++i)
                    require(unsigned(shared.materialSelection[i]) ==
                                palette[(size_t(first - palette.begin()) + i) % palette.size()],
                            "Debris round-robin order changed");
                for (unsigned mesh = 0; mesh < 40; ++mesh) {
                    const auto material = shared.materialForMesh(mesh);
                    require(material.effect.debris && material.texture >= 0 &&
                                size_t(material.texture) < shared.asset.geometry.textures.size(),
                            "Invalid debris GPU material reference");
                    require(material.textureMirror ==
                                shared.asset.geometry.textures.at(material.texture).mirror,
                            "Debris palette lost texture addressing");
                }
                variants += unsigned(palette.size());
                ++palettes;
            }
        }
        shared.reset();
        require(shared.owner() == -1 && !shared.state.visible, "Restart retained debris");
        std::cout << "PASS " << palettes << " detailed/opponent palettes, " << variants
                  << " material variants and shared mesh assignments\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
