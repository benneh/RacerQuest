// SPDX-License-Identifier: AGPL-3.0-or-later
#include "collision.hpp"
#include "ray_collision.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("ray_tests fixture");
        std::ifstream in(argv[1]);
        auto read = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        Vec3 a, b, c, origin, direction;
        int count = 0, failures = 0;
        float maxError = 0;
        while (in >> a.x) {
            in >> a.y >> a.z;
            read(b);
            read(c);
            CollisionPlane plane;
            read(plane.normal);
            in >> plane.offset;
            read(origin);
            read(direction);
            float limit, expectedDistance;
            unsigned faces;
            bool expectedHit;
            Vec3 expectedPoint, expectedNormal;
            in >> limit >> faces >> expectedHit >> expectedDistance;
            read(expectedPoint);
            read(expectedNormal);
            if (!in)
                throw std::runtime_error("Invalid ray fixture");
            float distance = limit;
            Vec3 point, normal;
            bool hit =
                originalRayTriangle(a, b, c, plane, origin, direction, limit, faces, distance, point, normal);
            float error = std::abs(distance - expectedDistance);
            if (hit && expectedHit)
                error = std::max({error, length(point - expectedPoint), length(normal - expectedNormal)});
            auto actualPlane = originalCollisionPlane(a, b, c);
            float planeError = std::max(length(actualPlane.normal - plane.normal),
                                        std::abs(actualPlane.offset - plane.offset));
            CollisionTriangle triangle{gameToVR(a), gameToVR(b), gameToVR(c), 0, uint8_t(faces)};
            triangle.gameVertices = {a, b, c};
            triangle.hasGameVertices = true;
            CollisionWorld world({triangle});
            auto integrated = world.raycastGame(origin, direction, limit);
            float integratedError = std::abs(integrated.distance - expectedDistance);
            if (integrated.hit && expectedHit)
                integratedError = std::max({integratedError, length(integrated.point - expectedPoint),
                                            length(integrated.normal - expectedNormal)});
            ++count;
            maxError = std::max(maxError, error);
            if ((hit != expectedHit || integrated.hit != expectedHit || integratedError > .003f ||
                 error > .003f || planeError > .003f) &&
                failures++ < 12)
                std::cerr << "Mismatch case=" << count << " hit=" << hit << '/' << expectedHit
                          << " error=" << error << " plane=" << planeError << " BVH=" << integrated.hit
                          << " BVH error=" << integratedError << '\n';
        }
        if (count != 8000 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 8000 original ray/triangle and plane cases, max error=" << maxError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
