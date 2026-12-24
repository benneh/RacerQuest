// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vehicle.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "explosion_smoke_tests fixture executable");
        std::ifstream in(argv[1]);
        SpeedState speed;
        unsigned count = 0, emitted = 0;
        while (in >> speed.flags0 >> speed.flags1) {
            float timer;
            unsigned side, expected;
            OriginalRandom random;
            std::array<Vec3, 2> positions;
            in >> timer >> side >> random.state;
            for (auto &p : positions)
                in >> p.x >> p.y >> p.z;
            in >> expected;
            const auto event = startOriginalExplosion(speed, timer, side, random);
            SmokePool pool;
            if (event.started && event.side)
                spawnOriginalExplosionSmoke(pool, positions[event.side == 2 ? 0 : 1]);
            unsigned active = 0;
            for (const auto &s : pool.states)
                active += s.active;
            require(active == expected, "Explosion smoke dispatch gate mismatch");
            for (unsigned p = 0; p < expected; ++p) {
                int type;
                uint32_t flags;
                float life, scale;
                Vec3 point;
                in >> type >> flags >> life >> scale >> point.x >> point.y >> point.z;
                const auto &s = pool.states[p];
                require(s.type == type && s.flags == flags && s.lifetime == life &&
                            s.transform.m[0] == scale && length(s.transform.point({}) - point) == 0,
                        "Explosion burst parameters/location mismatch");
                ++emitted;
            }
            require(bool(in), "Truncated explosion-smoke fixture");
            ++count;
        }
        require(count == 2400 && emitted > 0, "Missing explosion smoke cases");
        // Pool pressure, first-free reuse, stale ownership and two-request partial allocation.
        SmokePool pool;
        std::array<SmokeHandle, 2> owners;
        DamageSmokeInput damage;
        damage.status[0] = damage.status[3] = 8;
        updateOriginalDamageSmoke(pool, owners, damage);
        require(owners[0].slot == 0 && owners[1].slot == 1, "Damage pool allocation order");
        auto stale = owners[0];
        for (unsigned i = 0; i < 3; ++i)
            spawnOriginalExplosionSmoke(pool, {float(i), 10, 20});
        require(pool.spawn(3, 0, 2, {}, 1).slot == -1, "Full pool grew or displaced existing effect");
        pool.states[0].lifetime = 0;
        pool.tick(1. / 120);
        spawnOriginalExplosionSmoke(pool, {100, 200, 300});
        require(pool.states[0].type == 3 && pool.states[0].lifetime == 2 && !pool.get(stale),
                "Expired owner retained access to reused slot");
        updateOriginalDamageSmoke(pool, owners, damage);
        require(pool.states[0].type == 3 && pool.states[0].transform.m[12] == 100,
                "Engine smoke overwrote independent explosion under pool pressure");
        for (unsigned i = 0; i < 400; ++i)
            pool.tick(1. / 120);
        updateOriginalDamageSmoke(pool, owners, damage);
        require(pool.get(owners[0]) && pool.get(owners[0])->type == 6,
                "Damage smoke did not resume when pool space became available");
        // Integrated event: use the displayed engine point, then move the car before draining.
        CollisionTriangle floor{gameToVR({-100000, -100000, 0}), gameToVR({100000, -100000, 0}),
                                gameToVR({0, 100000, 0}), 0, 3};
        CollisionWorld ground({floor});
        TrackQueries world(ground);
        PracticeVehicle car(readPodStats(argv[2], 0), readPodVisualOffsets(argv[2], 0));
        require(car.reset(world, {0, 0, 20}, {0, 1, 0}), "Vehicle setup failed");
        car.speed = 400;
        const std::array<Vec3, 2> anchors{{{81, 92, 103}, {-41, 52, 63}}};
        car.setVisualEnginePositions(anchors);
        unsigned debrisCalls = 0;
        car.setFireballHandler([&](int engine, Vec3 anchor, float scale, OriginalRandom &rng) {
            require(engine == 1 && scale == .3f && length(anchor - anchors[0]) == 0,
                    "Vehicle debris dispatch lost its engine/anchor/scale");
            ++debrisCalls;
            for (int i = 0; i < 15; ++i)
                rng.next();
        });
        OriginalRandom random;
        car.applyPodImpact(800, 500, random);
        require(debrisCalls == 1, "Vehicle did not dispatch debris at impact");
        car.setFireballHandler({});
        car.position = {9000, 8000, 7000};
        auto effects = car.takeExplosionSmokeEvents();
        auto sounds = car.takeSoundEvents();
        require(effects.count == 1 && effects.dropped == 0 && length(effects.positions[0] - anchors[0]) == 0,
                "Explosion event lost its engine anchor");
        require(sounds.count == 2 && length(sounds.sounds[0].source - effects.positions[0]) == 0,
                "Explosion sound/visual anchors disagree");
        car.applyPodImpact(800, 500, random);
        require(car.takeExplosionSmokeEvents().count == 0, "Explosion onset replayed");
        require(car.reset(world, {0, 0, 20}, {0, 1, 0}), "Restart failed");
        car.speed = 400;
        car.applyPodImpact(800, 500, random);
        car.reset(world, {0, 0, 20}, {0, 1, 0});
        require(car.takeExplosionSmokeEvents().count == 0, "Restart retained old smoke events");
        std::cout
            << "PASS " << count << " original explosion smoke cases (" << emitted
            << " bursts); bounded pool, stale ownership, reuse, captured engine/audio anchors and restart\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
