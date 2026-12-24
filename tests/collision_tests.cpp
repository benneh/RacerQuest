#include "collision.hpp"
#include "tracks.hpp"
#include <iostream>
#include <stdexcept>
void require(bool result, const char *message) {
    if (!result)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        rq::CollisionWorld world({{{-2, 0, -2}, {2, 0, -2}, {0, 0, 2}, 123}});
        auto hit = world.raycast({0, 5, 0}, {0, -1, 0}, 10);
        require(hit.hit && std::abs(hit.distance - 5) < 1e-5f && hit.surfaceFlags == 123 &&
                    hit.normal.y > .99f,
                "Ground ray incorrect");
        require(!world.raycast({4, 5, 0}, {0, -1, 0}, 10).hit, "Outside ray hit");
        require(!world.raycast({0, 5, 0}, {0, -1, 0}, 4).hit, "Max distance ignored");
        require(!world.raycast({0, 5, 0}, {0, -1, 0}, 5).hit, "Original strict closest-distance limit lost");
        require(!world.raycast({0, 5, 0}, {0, 0, 0}, 10).hit, "Zero ray accepted");
        require(world.raycast({0, -5, 0}, {0, 1, 0}, 10).hit, "Two-sided ground ray failed");
        rq::CollisionWorld front({{{-2, 0, -2}, {0, 0, 2}, {2, 0, -2}, 0, 1}});
        require(front.raycast({0, 5, 0}, {0, -1, 0}, 10).hit, "Front face rejected");
        require(!front.raycast({0, -5, 0}, {0, 1, 0}, 10).hit, "Back face accepted for front-only material");
        require(front.raycast({0, -5, 0}, {0, 1, 0}, 10, true).hit, "Force-both override failed");
        rq::CollisionWorld hidden({{{-2, 0, -2}, {0, 0, 2}, {2, 0, -2}, 0, 0}});
        require(!hidden.raycast({0, 5, 0}, {0, -1, 0}, 10).hit, "Non-colliding face accepted");
        require(front.sphereGame({0, 0, .5f}, 3, {0, 0, 1}).resolution.hit, "Front sphere contact rejected");
        require(!front.sphereGame({0, 0, -.5f}, 3, {0, 0, 1}).resolution.hit,
                "Back sphere contact accepted for front-only material");
        rq::CollisionWorld back({{{-2, 0, -2}, {0, 0, 2}, {2, 0, -2}, 0, 2}});
        require(back.sphereGame({0, 0, -.5f}, 3, {0, 0, 1}).resolution.hit &&
                    !back.sphereGame({0, 0, .5f}, 3, {0, 0, 1}).resolution.hit,
                "Back-only sphere contact incorrect");
        require(!hidden.sphereGame({0, 0, .5f}, 3, {0, 0, 1}).resolution.hit,
                "Non-colliding sphere face accepted");
        // Original-unit wall/corner contact, including radius at rest and capped floor.
        auto triangle = [](rq::Vec3 a, rq::Vec3 b, rq::Vec3 c, unsigned id) {
            return rq::CollisionTriangle{
                rq::gameToVR(a), rq::gameToVR(b), rq::gameToVR(c), 123, 3, 0x10, id, 0x100, 0x200};
        };
        std::vector<rq::CollisionTriangle> cornerFaces{
            triangle({10, -100, -100}, {10, 100, -100}, {10, 0, 100}, 42),
            triangle({-100, 10, -100}, {100, 10, -100}, {0, 10, 100}, 43),
            triangle({-100, -100, 0}, {100, -100, 0}, {0, 100, 0}, 44)};
        rq::CollisionWorld corner(cornerFaces);
        {
            rq::CollisionWorld overlap({triangle({-100, -100, 0}, {100, -100, 0}, {0, 100, 0}, 71),
                                        triangle({-100, -100, 5}, {100, -100, 5}, {0, 100, 5}, 72)});
            rq::TrackQueries query(overlap);
            auto cachedFloor = query.ground({0, 0, 10}, {0, 0, -1}, {0, 0, 1}, false, 71);
            auto allFloors = query.ground({0, 0, 10}, {0, 0, -1}, {0, 0, 1}, false, 71, true);
            auto missingCache = query.ground({0, 0, 10}, {0, 0, -1}, {0, 0, 1}, false, 999);
            require(cachedFloor.surface.meshId == 71 && std::abs(cachedFloor.distance - 10) < .0001f &&
                        allFloors.surface.meshId == 72 && std::abs(allFloors.distance - 5) < .0001f &&
                        missingCache.surface.meshId == 72,
                    "Cached ground mesh, forced full query or missed-cache fallback order incorrect");
        }
        auto cached = corner.surface(42);
        require(cached.hit && cached.meshId == 42 && cached.surfaceFlags == 123 &&
                    cached.behaviorFlags == 0x10 && cached.clearCollisionFlags == 0x100 &&
                    cached.setCollisionFlags == 0x200 && !corner.surface(0).hit && !corner.surface(9999).hit,
                "Cached mesh lookup lost surface behavior or fabricated an unknown mesh");
        auto sphere = corner.sphereGame({9, 0, 5}, 3, {0, 0, 1});
        require(sphere.resolution.hit && std::abs(sphere.resolution.position.x - 7) < .0001f &&
                    sphere.surface.meshId == 42 && sphere.surface.behaviorFlags == 0x10 &&
                    sphere.surface.clearCollisionFlags == 0x100 && sphere.surface.setCollisionFlags == 0x200,
                "Sphere width or metadata incorrect");
        require(!corner.sphereGame({0, 0, 2}, 3, {0, 0, 1}).resolution.hit,
                "Capped sphere incorrectly behaves like a full sphere against the floor");
        require(std::abs(corner.sphereGame({0, 0, .5f}, 3, {0, 0, 1}).resolution.position.z - 1) < .0001f,
                "Lower sphere cap did not lift out of the floor");
        rq::Vec3 cornerPosition{9, 9, 5};
        rq::TrackQueries(corner).scrapeMove(cornerPosition, {0, 0, 5}, 3, {0, 0, 1}, 0);
        require(std::abs(cornerPosition.x - 7) < .0001f && std::abs(cornerPosition.y - 7) < .0001f,
                "Two sphere contacts failed to resolve a corner");
        cornerPosition = {9, 0, 5};
        rq::TrackQueries(corner).scrapeMove(cornerPosition, {0, 0, 5}, 3, {0, 0, 1}, 1);
        require(std::abs(cornerPosition.x - 8.5f) < .0001f,
                "Manual tilt did not reduce radius with original minimum");
        // Compare multi-node BVH traversal with the same original query in source order.
        for (int i = 0; i < 50; ++i)
            cornerFaces.push_back(triangle({float(20 + i), -100, -100}, {float(20 + i), 100, -100},
                                           {float(20 + i), 0, 100}, 100 + i));
        rq::CollisionWorld manyWalls(cornerFaces);
        {
            std::vector<rq::CollisionTriangle> ties;
            for (unsigned face = 0; face < 50; ++face)
                ties.push_back(triangle({-100, -100, 0}, {100, -100, 0}, {0, 100, 0}, 500 + face));
            rq::CollisionWorld equalFloors(ties);
            auto first = equalFloors.raycastGame({0, 0, 5}, {0, 0, -1}, 10);
            require(first.hit && first.meshId == 500, "Ray BVH changed original face-order ties");
        }
        for (int i = 0; i < 300; ++i) {
            rq::Vec3 origin{float(i % 80) - 5, float((i * 17) % 30) - 15, 1.5f + float(i % 9)};
            rq::OriginalSphereQuery reference(origin, 3, {0, 0, 1});
            for (unsigned face = 0; face < cornerFaces.size(); ++face) {
                auto &t = cornerFaces[face];
                auto a = rq::vrToGame(t.a), b = rq::vrToGame(t.b), c = rq::vrToGame(t.c);
                auto normal = rq::normalize(rq::cross(b - a, c - a));
                reference.triangle(a, b, c, normal, rq::dot(normal, a), true, face);
            }
            auto want = reference.resolve();
            auto actual = manyWalls.sphereGame(origin, 3, {0, 0, 1});
            require(want.hit == actual.resolution.hit &&
                        rq::length(want.position - actual.resolution.position) < .001f,
                    "Sphere BVH differs from original-order brute force");
            if (want.hit)
                require(actual.surface.meshId == cornerFaces[reference.selectedFace].meshId,
                        "Sphere BVH lost face-order tie handling");
        }
        // Exercise a multi-level BVH with overlapping floors; the closest floor must win.
        std::vector<rq::CollisionTriangle> floors;
        for (int level = 0; level < 2; level++)
            for (int x = 0; x < 10; x++)
                for (int z = 0; z < 10; z++) {
                    float y = float(level * 2);
                    rq::Vec3 a{float(x), y, float(z)}, b{float(x + 1), y, float(z)},
                        c{float(x + 1), y, float(z + 1)}, d{float(x), y, float(z + 1)};
                    floors.push_back({a, b, c, unsigned(level)});
                    floors.push_back({a, c, d, unsigned(level)});
                }
        rq::CollisionWorld layered(std::move(floors));
        for (int i = 0; i < 1000; i++) {
            float x = .005f + float((i * 37) % 1000) * .00999f;
            float z = .005f + float((i * 71) % 1000) * .00999f;
            auto closest = layered.raycast({x, 5, z}, {0, -7, 0}, 10);
            require(closest.hit && closest.surfaceFlags == 1 && std::abs(closest.distance - 3) < 1e-5f,
                    "BVH failed to find nearest floor with non-unit direction");
            require(!layered.raycast({x, 5, z}, {1, 0, 0}, 10).hit, "Parallel ray hit floor");
        }
        if (argc > 1)
            for (auto &entry : trackCatalog) {
                auto track = rq::loadTrack(argv[1], entry.model, entry.spline);
                // Asset-only check across every variant; the full race probe
                // reads the executable's course index and applies its bit too.
                rq::CollisionWorld real(track.collision, 2);
                require(real.triangleCount() > 0, "Empty original collision mesh");
                auto start = track.spline.front().p;
                auto ground = real.raycast(start + rq::Vec3{0, 10, 0}, {0, -1, 0}, 30);
                std::cout << "model=" << entry.model << " collision_triangles=" << real.triangleCount()
                          << " start_ground=" << ground.hit << " distance=" << ground.distance << "\n";
                require(ground.hit, "No ground beneath original start spline");
            }
        std::cout << "Collision query tests passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
