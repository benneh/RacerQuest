// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sphere_collision.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("sphere_tests <exe-unused> <fixture>");
        std::ifstream in(argv[2]);
        auto read = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        Vec3 center;
        int count = 0, failures = 0;
        float maxError = 0;
        while (in >> center.x) {
            in >> center.y >> center.z;
            float radius, upper, lower, plane;
            Vec3 up, a, b, c, n;
            bool both;
            in >> radius;
            read(up);
            in >> upper >> lower >> both;
            unsigned faces;
            in >> faces;
            if (!in || faces < 1 || faces > 4)
                throw std::runtime_error("Invalid sphere faces");
            OriginalSphereQuery query(center, radius, up, upper, lower);
            for (unsigned face = 0; face < faces; ++face) {
                read(a);
                read(b);
                read(c);
                read(n);
                in >> plane;
                query.triangle(a, b, c, n, plane, both, face);
            }
            SphereResolution expected;
            in >> expected.hit;
            read(expected.position);
            read(expected.normal);
            read(expected.direction);
            read(expected.point);
            int expectedFace;
            in >> expectedFace;
            if (!in)
                throw std::runtime_error("Invalid sphere fixture");
            auto actual = query.resolve();
            float error = length(actual.position - expected.position);
            if (actual.hit && expected.hit)
                error = std::max({error, length(actual.normal - expected.normal),
                                  length(actual.direction - expected.direction),
                                  length(actual.point - expected.point)});
            maxError = std::max(maxError, error);
            ++count;
            if ((!std::isfinite(error) || error > .001f || actual.hit != expected.hit ||
                 (expected.hit && query.selectedFace != unsigned(expectedFace))) &&
                failures++ < 12)
                std::cerr << "Mismatch case=" << count << " hit=" << actual.hit << '/' << expected.hit
                          << " error=" << error << " position=" << actual.position.x << ','
                          << actual.position.y << ',' << actual.position.z
                          << " expected=" << expected.position.x << ',' << expected.position.y << ','
                          << expected.position.z << " point=" << actual.point.x << ',' << actual.point.y
                          << ',' << actual.point.z << " expectedPoint=" << expected.point.x << ','
                          << expected.point.y << ',' << expected.point.z
                          << " directionError=" << length(actual.direction - expected.direction)
                          << " face=" << query.selectedFace << '/' << expectedFace << '\n';
        }
        if (count != 6000 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 6000 original capped-sphere triangle/resolution queries, max vector error="
                  << maxError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
