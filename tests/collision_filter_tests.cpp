// SPDX-License-Identifier: AGPL-3.0-or-later
#include "collision.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "collision_filter_tests executable fixture");
        std::ifstream in(argv[2]);
        uint32_t all, any;
        int depth, cases = 0;
        while (in >> all >> any >> depth) {
            require(depth >= 0 && depth <= 8, "Invalid filter depth");
            std::shared_ptr<const CollisionPath> path;
            for (int i = 0; i < depth; ++i) {
                uint32_t flags;
                in >> flags;
                path = std::make_shared<CollisionPath>(CollisionPath{flags, path});
            }
            int ray, sphere;
            in >> ray >> sphere;
            require(bool(in), "Truncated filter fixture");
            bool actual = !path || path->accepts(all, any);
            require(actual == bool(ray) && actual == bool(sphere), "Original node traversal mismatch");
            ++cases;
        }
        require(cases == 5000, "Missing original filter cases");
        // Every ancestor must have some accepted bit. ANDing all ancestor flags
        // would incorrectly reject this path, whose ancestors use different bits.
        auto parent = std::make_shared<CollisionPath>(CollisionPath{0x112, {}});
        auto path = std::make_shared<CollisionPath>(CollisionPath{0x212, parent});
        require(path->accepts(0x12, 0x300) && !path->accepts(0x12, 0x100),
                "Ancestor any-mask semantics incorrect");
        CollisionTriangle wall{
            gameToVR({10, -100, -100}), gameToVR({10, 100, -100}), gameToVR({10, 0, 100}), 0, 3, 0, 77};
        wall.collisionPath = path;
        CollisionWorld world({wall}, 0x12);
        auto active = TrackQueries(world).forVehicle(0x300, 150);
        auto inactive = TrackQueries(world).forVehicle(0x100, 150);
        auto fast = TrackQueries(world).forVehicle(0x300, 150.01f);
        require(active.raycast({0, 0, 5}, {1, 0, 0}, 20).hit &&
                    !inactive.raycast({0, 0, 5}, {1, 0, 0}, 20).hit &&
                    !fast.raycast({0, 0, 5}, {1, 0, 0}, 20).hit,
                "Per-racer toggle or strict speed threshold not applied to rays");
        require(inactive.raycast({0, 0, 5}, {1, 0, 0}, 20, 77).hit,
                "Direct cached mesh should bypass scene masks");
        Vec3 a{9, 0, 5}, b = a;
        active.scrapeMove(a, a, 3, {0, 0, 1}, 0);
        inactive.scrapeMove(b, b, 3, {0, 0, 1}, 0);
        require(std::abs(a.x - 7) < .0001f && b.x == 9, "Per-racer masks not applied to sphere contact");
        require(active.raycast({0, 0, 5}, {1, 0, 0}, 20).hit,
                "Another racer's query changed existing filter state");
        require(originalCourseCollisionMask(0) == 0x12 && originalCourseCollisionMask(1) == 0x22 &&
                    originalCourseCollisionMask(2) == 0x42 && originalCourseCollisionMask(3) == 0x12,
                "Course variant masks differ from LoadTrackModels");
        std::cout << "PASS: 5000 original ray/sphere path filters; per-racer rays/spheres, "
                     "speed boundary, cached-mesh bypass and independent masks\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
