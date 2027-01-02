#include "tracks.hpp"
#include "race_controls.hpp"
#include "vehicle.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool result, const char *message) {
    if (!result)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc >= 2, "Usage: vehicle_tests verified-exe [original-data-dir]");
        CollisionTriangle floor{gameToVR({-100000, -100000, 0}),
                                gameToVR({100000, -100000, 0}),
                                gameToVR({0, 100000, 0}),
                                123,
                                3,
                                0x10,
                                42,
                                0x100,
                                0x200};
        CollisionWorld flat({floor});
        TrackQueries query(flat);
        auto contact = query.ground({0, 0, 7}, {0, 0, -1}, {0, 0, 1}, false);
        require(contact.hit && std::abs(contact.distance - 7) < .0001f && contact.normal.z > .99f &&
                    contact.surface.meshId == 42 && contact.surface.behaviorFlags == 0x10 &&
                    contact.surface.clearCollisionFlags == 0x100 &&
                    contact.surface.setCollisionFlags == 0x200,
                "Ground bridge lost original units, orientation or metadata");
        auto fallback = query.ground({0, 0, 7}, {0, 0, -1}, {1, 0, 0}, true);
        require(fallback.hit && std::abs(fallback.distance - 5) < .0001f,
                "Magnet fallback must retain origin from the first ray");
        Vec3 p{20, 0, -10}, normal;
        require(query.slideMove(p, {0, 0, 10}, &normal) && std::abs(p.z - 2) < .0001f && p.x == 20,
                "Slide collision lost tangential travel or original two-unit skin");
        p = {20, 0, -10};
        require(query.blockMove(p, {0, 0, 10}) && p.x == 0 && p.z == 10,
                "Block collision failed to restore the previous position");
        p = {0, 0, 10};
        require(!query.slideMove(p, p), "Zero movement produced collision");
        CollisionWorld empty({});
        auto miss = TrackQueries(empty).ground({}, {0, 0, -1}, {0, 0, 1}, false);
        require(!miss.hit && miss.distance == 100000 && miss.groundZ == -10000 && miss.normal.z == 1,
                "Ground miss sentinels differ from original");
        // Neutral floor for long integration checks, not a recorded original-game replay.
        floor.surfaceFlags = 0;
        floor.behaviorFlags = 0;
        CollisionWorld neutral({floor});
        TrackQueries road(neutral);
        {
            const auto stats = readPodStats(argv[1], 0);
            for (float direction : {-1.f, 1.f}) {
                PracticeVehicle regular(stats, readPodVisualOffsets(argv[1], 0));
                PracticeVehicle sliding(stats, readPodVisualOffsets(argv[1], 0));
                require(regular.reset(road, {0, 0, 20}, {0, 1, 0}) &&
                            sliding.reset(road, {0, 0, 20}, {0, 1, 0}),
                        "Slide comparison spawn failed");
                DrivingInput input;
                input.throttle = 1;
                for (int tick = 0; tick < 360; ++tick) {
                    regular.step(road, input, 1. / 120);
                    sliding.step(road, input, 1. / 120);
                }
                input.steering = direction;
                for (int tick = 0; tick < 60; ++tick) {
                    input.slide = false;
                    regular.step(road, input, 1. / 120);
                    input.slide = true;
                    sliding.step(road, input, 1. / 120);
                }
                require((sliding.motionState().speed.flags1 & 8) &&
                            !(regular.motionState().speed.flags1 & 8) &&
                            sliding.motionState().traction.slide < regular.motionState().traction.slide,
                        "Slide input did not engage original drift traction");
                require(std::abs(sliding.visualTurnRate() - regular.visualTurnRate()) < .001f,
                        "Slide input incorrectly applied the roll steering penalty");
                input.slide = false;
                sliding.step(road, input, 1. / 120);
                require(!(sliding.motionState().speed.flags1 & 8),
                        "Released slide remained latched on the ground");
            }
        }
        {
            // Degrees between heading and travel after 1.5 s of a 60 degree/s turn at speed 500, from the
            // original executable at 30 frames a second (tools/original_slide_rate_oracle.py).
            struct Turn { unsigned pod; float grip, slide; };
            for (const auto turn : {Turn{0, 5.9f, 31.f}, Turn{2, 11.4f, 45.2f}, Turn{5, 12.8f, 48.f}, Turn{9, 3.5f, 22.8f}})
                for (int hz : {30, 72, 120})
                    for (bool slide : {false, true}) {
                        const auto stats = readPodStats(argv[1], turn.pod);
                        TractionState state;
                        state.referenceRate = originalFrameRate;
                        state.velocity = {0, 500, 0};
                        state.flags1 = slide ? 8 : 0;
                        float heading = 0;
                        Vec3 travel;
                        for (int n = 0; n < hz * 3 / 2; ++n) {
                            heading += 1.0471976f / hz;
                            travel = applyOriginalTraction(state, stats, 500, {-std::sin(heading), std::cos(heading), 0}, 1. / hz);
                        }
                        const float drift = (heading - std::atan2(-travel.x, travel.y)) * 57.29578f;
                        require(std::abs(drift - (slide ? turn.slide : turn.grip)) < 2.f,
                                "Drift angle differs from the original at 30 frames a second");
                    }
        }
        {
            // At 30 steps a second the vehicle runs the original's own per-frame sums.
            // Leaning, rolling and wall damage must come out alike at our 120.
            const auto stats = readPodStats(argv[1], 0);
            const float s = std::sin(.14f), c = std::cos(.14f);
            auto corner = [&](float side, float z) { return gameToVR({side * s * 9000, 2500 + side * c * 9000, z}); };
            auto wall = floor;
            wall.a = corner(1, -500); wall.b = corner(-1, -500); wall.c = corner(-1, 3000);
            auto other = wall;
            other.b = corner(-1, 3000); other.c = corner(1, 3000);
            wall.meshId = other.meshId = 9;
            CollisionWorld walled({floor, wall, other});
            TrackQueries lane(walled);
            float damage[2]{}, bank[2]{}, roll[2]{}, level[2]{};
            auto lean = [](const PracticeVehicle &car) { return cross(car.forward, car.up).z; };
            for (int fast : {0, 1}) {
                const int hz = fast ? 120 : 30;
                auto drive = [&](PracticeVehicle &car, const TrackQueries &track, DrivingInput in, int ticks) {
                    for (int n = 0; n < ticks * hz / 30; ++n)
                        car.step(track, in, 1. / hz);
                };
                DrivingInput input;
                input.throttle = 1;
                PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
                require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Lean spawn failed");
                drive(car, road, input, 120);
                input.manualTilt = 1;
                drive(car, road, input, 6);
                roll[fast] = lean(car);
                input.manualTilt = 0;
                drive(car, road, input, 6);
                level[fast] = lean(car);
                drive(car, road, input, 60);
                input.steering = 1;
                drive(car, road, input, 12);
                bank[fast] = lean(car);
                PracticeVehicle scrape(stats, readPodVisualOffsets(argv[1], 0));
                require(scrape.reset(lane, {0, 0, 20}, {0, 1, 0}), "Wall spawn failed");
                input.steering = 0;
                drive(scrape, lane, input, 300);
                require(scrape.wallEvents > 0, "Wall was never touched");
                damage[fast] = scrape.damageState().totalDamage;
            }
            require(std::abs(roll[0] - roll[1]) < .12f && std::abs(level[0] - level[1]) < .08f &&
                        std::abs(bank[0] - bank[1]) < .05f,
                    "Rolling or leaning speed differs from the original frame rate");
            std::cout << "Wall damage at 30/120 steps: " << damage[0] << '/' << damage[1] << '\n';
            require(damage[1] < damage[0] * 1.35f && damage[1] > damage[0] * .7f,
                    "Scraping a wall does not hurt as in the original");
        }
        {
            // A half-pulled trigger gives 59% thrust and loosens the grip; 80% travel keeps it.
            for (float travel : {.5f, .74f, .8f}) {
                PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
                require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Trigger spawn failed");
                DrivingInput input;
                input.throttle = travel;
                input.analogThrottle = input.stickSteering = true;
                input.steering = .5f;
                car.step(road, input, 1. / 120);
                require(std::abs(car.motionState().speed.throttle - std::min(1.f, travel * 1.176468f)) < 1e-5f &&
                            bool(car.motionState().speed.flags1 & 4) == (travel < .75f) &&
                            std::abs(car.steeringAnimationTarget() + .3125f * readPodStats(argv[1], 0).maxTurnRate) < .001f,
                        "Trigger or thumbstick differs from the original axes");
            }
        }
        {
            // Nose up without thrust backs a stopped pod away, as in the original.
            PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Reverse spawn failed");
            DrivingInput input;
            input.pitch = -1;
            for (int n = 0; n < 240; ++n)
                car.step(road, input, 1. / 120);
            require(car.speed < -5 && car.position.y < -5, "Reverse failed");
        }
        {
            // Holding Slide leaves every steering mode in charge of the steering.
            for (bool hotas : {false, true}) {
                HeldSlide hold;
                RaceHandInput hands;
                DrivingInput input;
                input.steering = -.6f;
                auto apply = [&] { applyRaceHands(input, hands, hotas, hold); };
                float &finger = hotas ? hands.trigger[0] : hands.grip[0];
                float &other = hotas ? hands.grip[0] : hands.trigger[0];
                other = 1;
                apply();
                require(!input.slide, "Brake or resting grip started a slide");
                finger = .6f;
                apply();
                require(input.slide && input.steering == -.6f && !input.manualTilt && !input.pitch,
                        "Held slide disturbed the steering, roll or pitch");
                finger = .4f;
                apply();
                require(input.slide, "A relaxing finger dropped the slide");
                finger = .2f;
                apply();
                require(!input.slide, "Released slide stayed on");
                finger = .4f;
                apply();
                require(!input.slide, "A light touch started a slide");
                hands.stickX = .5f;
                apply();
                require(input.slide && input.steering == .5f && input.stickSteering, "Slide turn on the thumbstick was lost");
                hands.stickX = 0;
                hands.rollLeft = true;
                apply();
                require(!input.slide && input.manualTilt == -1, "Roll left failed");
                hands.rollLeft = false;
                hands.rollRight = true;
                (hotas ? hands.trigger[1] : hands.grip[1]) = 1;
                apply();
                require(input.manualTilt == 1 && input.pitch == 1, "Roll right or boost charge failed");
            }
        }
        {
            // Retail target grip: 1 driving, .8 coasting, .45 sliding, .36 for both.
            const auto stats = readPodStats(argv[1], 0);
            for (bool slide : {false, true})
                for (bool coast : {false, true}) {
                    PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
                    require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Coasting spawn failed");
                    DrivingInput input;
                    input.throttle = 1;
                    for (int tick = 0; tick < 360; ++tick)
                        car.step(road, input, 1. / 120);
                    input.throttle = coast ? .5f : 1;
                    input.slide = slide;
                    for (int tick = 0; tick < 60; ++tick)
                        car.step(road, input, 1. / 120);
                    const float expected = (coast ? .8f : 1.f) * (slide ? .45f : 1.f);
                    require(std::abs(car.motionState().traction.slide - expected) < .001f,
                            "Coasting or sliding grip differs from the original");
                }
        }
        {
            const auto stats = readPodStats(argv[1], 0);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Steering target spawn failed");
            DrivingInput input;
            input.throttle = 1;
            input.steering = 1;
            car.step(road, input, 1. / 120);
            require(car.steeringAnimationTarget() == -stats.maxTurnRate &&
                        car.visualTurnRate() != car.steeringAnimationTarget(),
                    "Steering vane animation received smoothed physical turn rate");
            input.steering = -1;
            car.step(road, input, 1. / 120);
            require(car.steeringAnimationTarget() == stats.maxTurnRate,
                    "Steering vane target did not follow reversal");
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}) && car.steeringAnimationTarget() == 0,
                    "New start retained the previous steering target");
        }
        {
            auto stats = readPodStats(argv[1], 0);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            Vec3 direction = normalize(Vec3{0, 1, .2f});
            Vec3 up = normalize(Vec3{0, -.2f, 1});
            require(car.reset(road, {0, 0, 20}, direction, true, true, 1, true, up) &&
                        std::abs(car.position.z - stats.hoverHeight) < .0001f &&
                        length(car.forward - direction) == 0 && length(car.up - up) == 0,
                    "Grid hit did not preserve the authored basis and original height");
            require(car.reset(road, {0, 0, 50}, direction, true, true, 1, true, up) &&
                        car.position.z == 51 + stats.hoverHeight,
                    "Grid placement used ground beyond the original 40-unit ray");
            require(car.reset(TrackQueries(empty), {10, 20, 30}, direction, true, true, 1, true, up) &&
                        car.position.x == 10 && car.position.y == 20 &&
                        car.position.z == 31 + stats.hoverHeight && !car.needsReset,
                    "Missing grid ground rejected the original start-height fallback");
            require(!car.reset(TrackQueries(empty), {10, 20, 30}, direction),
                    "Exploration reset unexpectedly accepted missing ground");
        }
        {
            auto taggedFloor = floor;
            taggedFloor.surfaceFlags = 0x10 | 0x20 | 0x2000;
            taggedFloor.behaviorFlags = 0x10;
            CollisionWorld tagged({taggedFloor});
            PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
            require(car.reset(TrackQueries(tagged), {0, 0, 20}, {0, 1, 0}), "Surface reset failed");
            car.step(TrackQueries(tagged), {}, 1.0 / 120);
            const auto &state = car.motionState();
            require((state.speed.flags1 & 0x40080) == 0x40080 &&
                        std::abs(state.speed.surfaceSpeedFactor - (1.f - 1.f / 240)) < .00001f &&
                        std::abs(state.traction.surfaceGripFactor - (1.f - 1.f / 240)) < .00001f &&
                        car.surface().collisionToggles == 0xfffffe00 && !car.needsReset,
                    "Integrated surface flags, slow/slippery targets or collision mask lost");
            car.step(road, {}, 1.0 / 120);
            require(!(car.motionState().speed.flags1 & 0x40080) &&
                        car.motionState().speed.surfaceSpeedFactor == 1 &&
                        car.motionState().traction.surfaceGripFactor == 1,
                    "Surface state failed to clear on ordinary ground");
            taggedFloor.surfaceFlags = 0x4000;
            CollisionWorld fall({taggedFloor});
            car.step(TrackQueries(fall), {}, 1.0 / 120);
            require(car.needsReset && (car.motionState().speed.flags0 & 0x1000),
                    "Fall surface did not set the original reset flag");
        }
        {
            // Opposing pods accelerate toward each other on neutral ground.
            // Exercise actual F0/F1/F2 integration, including shared impact RNG.
            auto stats = readPodStats(argv[1], 0);
            std::array<PracticeVehicle, 2> cars{PracticeVehicle(stats, readPodVisualOffsets(argv[1], 0)),
                                                PracticeVehicle(stats, readPodVisualOffsets(argv[1], 0))};
            require(cars[0].reset(road, {-100, 0, 20}, {1, 0, 0}) &&
                        cars[1].reset(road, {100, 0, 20}, {-1, 0, 0}),
                    "Contact setup failed");
            OriginalRandom random;
            std::vector<PodCollisionState> contact(2);
            int eventCount = 0;
            for (int tick = 0; tick < 600 && !eventCount; ++tick) {
                for (auto &car : cars)
                    car.prepareStep({1, 0}, 1. / 120, &random);
                for (auto &car : cars)
                    car.advanceMovement(road);
                for (unsigned self = 0; self < cars.size(); ++self) {
                    cars[self].finishStep(road, &random, [&] {
                        for (unsigned i = 0; i < cars.size(); ++i)
                            contact[i] = cars[i].podContactState();
                        auto events = resolveOriginalPodCollision(contact, self, 1. / 120);
                        for (unsigned i = 0; i < cars.size(); ++i)
                            cars[i].setPodContactGeometry(contact[i]);
                        for (auto event : events)
                            cars[event.slot].applyPodImpact(event.maximumSpeed, event.force, random);
                        eventCount += int(events.size());
                    });
                }
            }
            require(eventCount >= 2 && cars[0].podContactEvents && cars[1].podContactEvents,
                    "Opposing pods passed through without reciprocal contact");
            for (auto &car : cars) {
                require(length(car.motionState().opponentVelocity) > 0 &&
                            car.damageState().vehicleBumpTimer > 0,
                        "Contact failed to apply physical impulse and hit dispatch");
                require(std::isfinite(car.position.x + car.position.y + car.position.z),
                        "Nonfinite contact pose");
                const auto spray = car.takePodScrape();
                require(spray.active && spray.size == .2f && length(spray.normal) > .99f &&
                            !car.takePodScrape().active,
                        "Pod contact spray was missing or delivered twice");
                require(car.reset(road, {0, 0, 20}, {0, 1, 0}) && !car.takePodScrape().active,
                        "Restart retained pod contact spray");
            }
        }
        {
            PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Impulse setup failed");
            auto contact = car.podContactState();
            contact.collisionVelocity = {120, 0, 0}; // Retail pod-contact field +0x1dc.
            car.setPodContactGeometry(contact);
            car.step(road, {}, 1. / 120);
            require(
                std::abs(car.position.x - 1) < .00001f && length(car.motionState().collisionVelocity) == 0 &&
                    car.motionState().opponentVelocity.x > 0 && car.motionState().opponentVelocity.x < 120,
                "Pod impulse did not feed the next movement step independently of wall response");
        }
        {
            PracticeVehicle timedCar(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
            require(timedCar.reset(road, {0, 0, 20}, {0, 1, 0}, true), "Timed reset failed");
            Vec3 start = timedCar.position;
            for (int i = 0; i < 383; ++i) {
                timedCar.step(road, {1, 1, false}, 1. / 120);
                require(timedCar.race().countdown() && timedCar.race().score.totalTime == 0 &&
                            length(timedCar.position - start) == 0,
                        "Countdown allowed movement or added race time");
            }
            timedCar.step(road, {1, 0, false}, 1. / 120);
            require(!timedCar.race().countdown() && timedCar.race().score.flags == 1 &&
                        timedCar.race().score.totalTime > 0 &&
                        (timedCar.motionState().speed.flags0 & 15) == 2,
                    "GO did not enable movement and timing");
            require(timedCar.reset(road, {0, 0, 20}, {0, 1, 0}, true), "Timed restart failed");
            while (timedCar.race().clock.time > .2f)
                timedCar.step(road, {1, 0, false}, 1. / 120);
            timedCar.step(road, {1, 0, false, 0, true}, 1. / 120);
            require(timedCar.motionState().speed.flags1 & 0x2000, "Timed launch failed to arm");
            while (timedCar.race().countdown())
                timedCar.step(road, {1, 0, false}, 1. / 120);
            require(timedCar.motionState().speed.flags1 & 0x2000, "Launch cancelled before GO");
            timedCar.step(road, {}, 1. / 120);
            require(!(timedCar.motionState().speed.flags1 & 0x2000),
                    "Throttle release retained launch boost");
            require(timedCar.reset(road, {0, 0, 20}, {0, 1, 0}), "Practice reset failed");
            require(!timedCar.isTimedRace() && timedCar.lapEvents == 0, "Practice retained a timed session");
        }
        for (unsigned index = 0; index < 23; ++index) {
            PodStats stats = readPodStats(argv[1], index);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], index));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Flat reset failed");
            for (int i = 0; i < 3600; ++i)
                car.step(road, {1, 0, false}, 1.0 / 120);
            require(!car.needsReset && !car.unsupportedSurface && car.position.y > 5000 &&
                        car.speed > stats.maxSpeed * .7f && car.speed < stats.maxSpeed * 1.01f &&
                        std::abs(car.position.z - std::max(stats.hoverHeight, stats.intersectRadius)) < .2f,
                    "Flat driving integration failed to remain stable");
            // On a level road both engine offsets have the same height. The
            // returned ground distance must include that height and the retail
            // two-unit pad offset, rather than just retaining the center ray.
            float center = std::max(stats.hoverHeight, stats.intersectRadius);
            float engine = center + readPodVisualOffsets(argv[1], index).rightEngine.z;
            float clearance = engine >= 0 ? engine - 2 : center;
            require(std::abs(car.motionState().speed.groundDistance - clearance) < .2f,
                    "Integrated vehicle did not retain original engine-relative clearance");
            float previousSpeed = car.speed;
            for (int i = 0; i < 600; ++i)
                car.step(road, {0, 0, true}, 1.0 / 120);
            require(car.speed < previousSpeed * .1f, "Brake did not slow the integrated vehicle");
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Steering reset failed");
            for (int i = 0; i < 30; ++i)
                car.step(road, {1, 1, false}, 1.0 / 120);
            require(car.forward.x > .01f, "Right input did not steer right");
            for (int i = 0; i < 1000 && !car.needsReset; ++i)
                car.step(TrackQueries(empty), {}, 1.0 / 120);
            require(car.needsReset, "Falling outside geometry did not request reset");
        }
        // The same drive as the player's controllers feel it.
        {
            PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Force feedback reset failed");
            ForceFeedback force;
            force.settings.engineRumble = true;
            force.begin();
            unsigned played = 0;
            auto drive = [&](DrivingInput in, int steps) {
                for (int i = 0; i < steps; ++i) {
                    car.step(road, in, 1.0 / 120);
                    force.step(car.forcePod(), car.takeForceEvents(), 1.0 / 120);
                    for (const auto &slot : force.state())
                        if (slot.playing)
                            played |= 1u << slot.effect;
                }
            };
            auto felt = [&](ForceEffect effect) { return (played & (1u << int(effect))) != 0; };
            drive({}, 2);
            require(felt(ForceEffect::GForce) && felt(ForceEffect::EngineRumble), "Engine or G-forces missing at rest");
            DrivingInput in{1, 0, false};
            drive(in, 2400);
            require(!felt(ForceEffect::SlideSlip) && !felt(ForceEffect::StartBoost) && !felt(ForceEffect::EngineFire),
                    "Plain driving played another effect");
            in.slide = true;
            drive(in, 10);
            require(felt(ForceEffect::SlideSlip), "Slide was not felt");
            in.slide = false;
            played = 0;
            drive(in, 10);
            require(felt(ForceEffect::GForce) && !(felt(ForceEffect::SlideSlip)), "G-forces did not return after a slide");
            in.manualTilt = -1;
            drive(in, 40);
            require(felt(ForceEffect::RollLeft) && force.state()[2].direction == 90, "Roll was not felt on the left");
            in.manualTilt = 0;
            in.pitch = 1;
            drive(in, 130);
            in.boost = true;
            drive(in, 1);
            require(felt(ForceEffect::StartBoost), "Boost start was not felt");
            in.boost = false;
            in.pitch = 0;
            in.brake = true;
            drive(in, 2);
            require(felt(ForceEffect::EndBoost), "Boost end was not felt");
            in.brake = false;
            in.pitch = 1;
            in.boost = true;
            for (int i = 0; i < 1600 && !car.overheatEvents; ++i)
                drive(in, 1);
            drive(in, 2);
            require(felt(ForceEffect::EngineBlowOut) && felt(ForceEffect::EngineFire), "Engine fire was not felt");
            in = {};
            OriginalRandom random;
            auto worst = [&] {
                float most = 0;
                for (float damage : car.damageState().damage)
                    most = std::max(most, damage);
                return most;
            };
            for (int i = 0; i < 40 && worst() <= .6f; ++i)
                car.applyPodImpact(0, 1200, random);
            require(!car.exploding() && worst() > .6f, "Damage for the repair check failed");
            in.repair = true;
            drive(in, 120);
            require(felt(ForceEffect::Repair), "Repair was not felt");
            force.stopAll();
            car.applyPodImpact(0, 300, random);
            force.step(car.forcePod(), car.takeForceEvents(), 1.0 / 120);
            require(force.state()[4].playing && force.state()[4].effect == int(ForceEffect::Collision),
                    "Pod contact was not felt");
        }
        // Full boost lifecycle through the integrated controller on a flat road.
        // These are state-transition checks, not original-game race replay claims.
        {
            auto stats = readPodStats(argv[1], 0);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Boost reset failed");
            DrivingInput in{1, 0, false};
            for (int i = 0; i < 2400; ++i)
                car.step(road, in, 1.0 / 120);
            in.pitch = 1;
            for (int i = 0; i < 130; ++i)
                car.step(road, in, 1.0 / 120);
            require(car.chargeState().stage == 2 && car.boostEvents == 0,
                    "Boost did not charge before activation");
            in.boost = true;
            car.step(road, in, 1.0 / 120);
            require(car.boostEvents == 1 && (car.motionState().speed.flags0 & 0x800000),
                    "Boost latch failed");
            in.boost = false;
            in.pitch = 0;
            for (int i = 0; i < 240; ++i)
                car.step(road, in, 1.0 / 120);
            require(car.speed > stats.maxSpeed && car.heatState().temperature < 80,
                    "Boost did not add speed and heat");
            in.brake = true;
            car.step(road, in, 1.0 / 120);
            require(!(car.motionState().speed.flags0 & 0x800000), "Brake failed to cancel boost");
            in.brake = false;
            in.pitch = 1;
            in.boost = true;
            for (int i = 0; i < 1600 && !car.overheatEvents; ++i)
                car.step(road, in, 1.0 / 120);
            require(car.overheatEvents > 0 && !car.needsReset, "Boost did not overheat an engine part");
            in.pitch = 0;
            in.boost = false;
            in.repair = true;
            for (int i = 0; i < 600; ++i)
                car.step(road, in, 1.0 / 120);
            bool fire = false;
            for (auto status : car.heatState().engineStatus)
                fire |= (status & 8) != 0;
            require(!fire && car.heatState().temperature > 20 && car.damageState().totalDamage > 0 &&
                        !car.needsReset,
                    "Engine fire damage, extinguishing or cooling failed");
        }
        for (float wallY : {1999.f, 2000.f}) {
            auto stats = readPodStats(argv[1], 0);
            CollisionTriangle barrier{gameToVR({-10000, wallY, -1000}), gameToVR({0, wallY, 1000}),
                                      gameToVR({10000, wallY, -1000}), 0, 3};
            CollisionWorld walls({floor, barrier});
            TrackQueries course(walls);
            PracticeVehicle car(stats, readPodVisualOffsets(argv[1], 0));
            require(car.reset(course, {0, 0, 20}, {0, 1, 0}), "Wall approach reset failed");
            for (int i = 0; i < 2400 && car.wallEvents == 0; ++i)
                car.step(course, {1, 0, false}, 1.0 / 120);
            // One approach loses enough speed in a single step to trigger the original
            // crash rule; the other loses speed across two steps and stays below it.
            bool hardImpact = wallY == 1999;
            require(car.needsReset == hardImpact && car.crashed == hardImpact && car.wallEvents > 0 &&
                        car.position.y <= wallY - stats.intersectRadius + .05f && car.position.y > 1900,
                    "Integrated pod-width contact or original per-step hard-impact rule failed");
            require(car.damageEvents > 0 && car.damageState().totalDamage > 0 &&
                        *std::max_element(car.damageState().damage.begin(), car.damageState().damage.end()) >
                            0,
                    "Wall event did not damage the engines");
            const auto scrape = car.takeScrapeLight();
            require(scrape.active && std::abs(scrape.point.y - wallY) < .31f &&
                        !car.takeScrapeLight().active,
                    "Wall scrape light lost its contact point or was emitted twice");
            if (!hardImpact) {
                car.step(course, {1, 0, false}, 1.0 / 120);
                require(car.motionState().speed.throttle == 0,
                        "Hard wall response did not suppress throttle during recovery");
            }
            require(car.reset(course, {0, 0, 20}, {0, 1, 0}) && !car.takeScrapeLight().active,
                    "Restart retained scrape light");
        }
        if (argc > 2) {
            for (auto &entry : trackCatalog) {
                auto track = loadTrack(argv[2], entry.model, entry.spline);
                auto courseInfo = readCourseRaceInfo(argv[1], entry.model, entry.spline);
                CollisionWorld geometry(std::move(track.collision),
                                        originalCourseCollisionMask(courseInfo.track));
                TrackQueries real(geometry);
                auto route = std::make_shared<TrackRoute>(track.route, geometry);
                if (entry.model == 133) {
                    // Captured Aquilaris case: one mesh starts at band 32.4 but
                    // also carries the car at band 37.27. Retail completes the
                    // rebind in 487 increments; the movement budget is too short.
                    Vec3 position{-3402.89111f, 3457.92432f, -166.009338f};
                    Vec3 previous{-3402.39062f, 3460.58154f, -165.997833f};
                    auto c = initRoute(route->route);
                    require(seekRouteProgress(route->route, c, 324), "Missing Aquilaris mesh anchor");
                    c.branchSelector = 1;
                    require(!advanceRaceRoute(route->route, c, position, previous, 1. / 120).complete,
                            "Regression no longer exercises the short route budget");
                    require(seekRouteProgress(route->route, c, 372), "Missing Aquilaris contact band");
                    c.t = .269997656f;
                    auto ground = real.surface(361904);
                    require(ground.hit && route->rebind(c, position, previous, ground, 0, 1. / 120) == 1 &&
                                c.nodes[0] == 37 && c.nodes[1] == 38 && std::abs(c.t - .26999718f) < .000001f,
                            "Long Aquilaris ground-mesh binding differs from original replay");
                }
                for (bool timed : {false, true}) {
                    PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0), route);
                    auto &start = track.spline.front();
                    Vec3 direction = vrToGame(start.out - start.p);
                    if (length(direction) < .01f)
                        direction = vrToGame(track.spline[1].p - start.p);
                    require(car.reset(real, vrToGame(start.p), direction, timed),
                            "Original track reset failed");
                    require(car.routeValid, "Initial route binding failed");
                    Vec3 origin = car.position;
                    for (int i = 0; i < 3600 && !car.needsReset && !car.unsupportedSurface; ++i)
                        car.step(real, {1, 0, false}, 1.0 / 120);
                    require(std::isfinite(car.position.x) && std::isfinite(car.position.y) &&
                                std::isfinite(car.position.z),
                            "Non-finite original-track state");
                    std::cout << "model=" << entry.model << " timed=" << timed
                              << " travel=" << length(car.position - origin) << " reset=" << car.needsReset
                              << " special_surface=" << car.unsupportedSurface
                              << " progress=" << car.lapProgress << " route_rebinds=" << car.routeRebindings
                              << " route_failures=" << car.routeFailures << '\n';
                    if (entry.model == 115)
                        require(length(car.position - origin) > 100 && car.routeValid && car.lapProgress > 0,
                                "Boonta practice vehicle failed to move along its route");
                    if (car.needsReset && !car.unsupportedSurface) {
                        auto prior = car.damageState();
                        auto priorLap = car.lapGateState();
                        float priorTime = car.race().score.totalTime;
                        auto priorLaps = car.lapEvents;
                        float progress = car.lapProgress;
                        require(car.beginRecovery(real), "Track-local recovery placement failed");
                        require(car.lapEvents == priorLaps &&
                                    car.lapGateState().maximum == priorLap.maximum &&
                                    car.lapGateState().current == priorLap.current &&
                                    car.lapGateState().forwardTicks == 0 &&
                                    car.lapGateState().idleTime == 0 && !car.lapCrossed,
                                "Recovery discarded lap history or repeated a crossing event");
                        require(car.routeValid && !car.needsReset && car.speed == 0 &&
                                    car.recoveryEvents == 1 &&
                                    car.damageState().worstDamage == prior.worstDamage &&
                                    car.damageState().totalDamage == prior.totalDamage &&
                                    std::abs(car.lapProgress - progress) < .15f,
                                "Recovery discarded race/damage state or jumped too far");
                        for (int part = 0; part < 6; ++part)
                            require(car.damageState().damage[part] <= .1f &&
                                        !(car.heatState().engineStatus[part] & 8),
                                    "Recovery did not repair/extinguish engines");
                        require(car.recovering() && (car.motionState().speed.flags0 & 0x4000),
                                "Recovery did not lock player control");
                        int lockedTicks = 0;
                        while (car.recovering() && lockedTicks < 400 && !car.needsReset) {
                            car.step(real, {1, 1, false, 1, true, true}, 1.0 / 120);
                            require(car.speed == 0 && car.motionState().speed.throttle == 0,
                                    "Input moved the pod during recovery");
                            ++lockedTicks;
                        }
                        require(lockedTicks == 303 && !car.recovering() &&
                                    (car.motionState().speed.flags0 & 0x2000),
                                "Recovery released at the wrong time or lacks immunity");
                        require(!timed || (car.race().score.totalTime > priorTime + 2.5f &&
                                           car.race().score.totalTime < priorTime + 2.55f),
                                "Recovery incorrectly paused the race clock");
                        for (int i = 0; i < 365 && !car.needsReset; ++i)
                            car.step(real, {}, 1.0 / 120);
                        require(!car.needsReset && !(car.motionState().speed.flags0 & 0x2000),
                                "Recovered pod failed to settle or immunity did not expire");
                    }
                }
            }
        }
        std::cout << "Vehicle integration tests passed (prototype; not original race fidelity)\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
