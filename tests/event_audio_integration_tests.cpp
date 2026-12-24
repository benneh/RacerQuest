// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "spatial_audio.hpp"
#include "vehicle.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "event_audio_integration_tests original-executable audio-data");
        CollisionTriangle floor{gameToVR({-100000, -100000, 0}), gameToVR({100000, -100000, 0}),
                                gameToVR({0, 100000, 0}), 0, 3};
        CollisionWorld ground({floor});
        TrackQueries road(ground);
        auto stats = readPodStats(argv[1], 0);
        auto offsets = readPodVisualOffsets(argv[1], 0);
        PracticeVehicle car(stats, offsets);
        require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Vehicle setup failed");
        for (unsigned i = 0; i < 2400; ++i) {
            car.step(road, {1, 0, false}, 1. / 120);
            require(car.takeSoundEvents().count == 0, "Flat unboosted driving emitted a transient");
        }
        DrivingInput controls{1, 0, false, 1, false};
        for (unsigned i = 0; i < 130; ++i)
            car.step(road, controls, 1. / 120);
        require(car.chargeState().stage == 2 && car.takeSoundEvents().count == 0,
                "Charge emitted launch sound before activation");
        Vec3 boostSource = car.position;
        controls.boost = true;
        car.step(road, controls, 1. / 120);
        controls.boost = false;
        for (unsigned i = 0; i < 3; ++i)
            car.step(road, controls, 1. / 120);
        auto boost = car.takeSoundEvents();
        require(boost.count == 1 && boost.dropped == 0 && boost.sounds[0].request.sound == 114 &&
                    length(boost.sounds[0].source - boostSource) == 0 && car.takeSoundEvents().count == 0,
                "Boost event lost, duplicated or moved across multiple fixed steps");
        OriginalRandom random;
        Vec3 explosionSource = car.position + normalize(cross(car.forward, car.up)) * offsets.rightEngine.x +
                               car.forward * offsets.rightEngine.y + car.up * offsets.rightEngine.z;
        car.applyPodImpact(800, 500, random);
        require(car.exploding(), "Impact did not start an engine explosion");
        car.position = car.position + Vec3{1000, 2000, 3000};
        auto explosion = car.takeSoundEvents();
        require(explosion.count == 2 && explosion.dropped == 0,
                "Explosion did not emit its two original requests");
        for (unsigned i = 0; i < explosion.count; ++i)
            require(explosion.sounds[i].request.sound >= 52 && explosion.sounds[i].request.sound <= 54 &&
                        length(explosion.sounds[i].source - explosionSource) < .0001f,
                    "Explosion source moved with later recovery position");
        car.applyPodImpact(800, 500, random);
        require(car.takeSoundEvents().count == 0, "Existing explosion replayed its onset");
        car.reset(road, {0, 0, 20}, {0, 1, 0});
        car.speed = 300;
        car.applyPodImpact(800, 500, random);
        car.reset(road, {0, 0, 20}, {0, 1, 0});
        require(car.takeSoundEvents().count == 0, "Race restart retained old events");
        CollisionTriangle barrier{gameToVR({-10000, 1999, -1000}), gameToVR({0, 1999, 1000}),
                                  gameToVR({10000, 1999, -1000}), 0, 3};
        CollisionWorld walls({floor, barrier});
        TrackQueries wallRoad(walls);
        car.reset(wallRoad, {0, 0, 20}, {0, 1, 0});
        unsigned impacts = 0;
        for (unsigned i = 0; i < 2400 && !car.wallEvents; ++i) {
            car.step(wallRoad, {1, 0, false}, 1. / 120);
            auto events = car.takeSoundEvents();
            require(!events.dropped, "Integrated wall event overflow");
            for (unsigned j = 0; j < events.count; ++j)
                impacts += events.sounds[j].request.sound == 55;
        }
        require(impacts == 1 && car.crashed && car.needsReset,
                "Frontal wall hit missed its impact cue or changed crash behavior");
        auto bank = loadEngineSoundBank(argv[2]);
        double energy = 0;
        for (bool headphones : {false,true}) for (int id : {52, 53, 54, 55, 114}) {
            AudioMixer mixer(bank, 48000);
            VehicleSoundEvents source;
            source.emit({id, 7, .25f, 1, false, false, 10, 500}, {20, 50, 0});
            AudioFrame frame;
            frame.active = true;
            frame.listenerValid=true;frame.headphoneMode=headphones;
            appendVehicleSounds(frame.events, source, {},headphones);
            require(frame.events.count == 1 && frame.events.sounds[0].pan > 0,
                    "Transient stereo placement failed");
            mixer.submit(frame);
            auto duration = double(bank.sounds[id]->frames()) / bank.sounds[id]->sampleRate;
            double clipEnergy = 0;
            std::array<float, 800> output;
            for (unsigned tick = 0; tick < unsigned((duration + .2) * 120); ++tick) {
                mixer.render(output.data(), 400, true);
                for (float sample : output) {
                    require(std::isfinite(sample) && std::abs(sample) <= 1, "Invalid event PCM");
                    clipEnergy += double(sample) * sample;
                }
                frame.events = {};
                mixer.submit(frame);
            }
            require(clipEnergy > 0 && mixer.activeVoices() == 0,
                    "Owned event clip was silent or repeated beyond EOF");
            energy += clipEnergy;
        }
        VehicleSoundEvents bounded;
        for (unsigned i = 0; i < 40; ++i)
            bounded.emit({55, 6, .25f, 1, false, false, 10, 200}, {});
        require(bounded.count == 32 && bounded.dropped == 8,
                "Event buffer overflow was not bounded/reported");
        SoundEvents packet;
        for (unsigned i = 0; i < 32; ++i)
            packet.emit({166, 4, .25f, 1, true});
        appendVehicleSounds(packet, explosion, {explosionSource, {0, 1, 0}, {0, 0, 1}});
        unsigned prioritized = 0;
        for (const auto &request : packet.sounds)
            prioritized += request.priority == 7;
        require(packet.count == 32 && prioritized == 2,
                "Full packet discarded higher-priority explosion cues");
        std::cout << "PASS integrated boost/wall/explosion event capture, fixed-step drain, restart, bounded "
                     "overflow, priority, stereo/headphones and five owned one-shot clips in each mode; energy="
                  << energy << '\n';
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
