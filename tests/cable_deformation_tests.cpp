// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_cables.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("cable_deformation_tests executable fixture");
        const auto data = readPodCableTemplate(argv[1]);
        std::ifstream in(argv[2]);
        PodCableGeometry actual, expected;
        unsigned count = 0, failures = 0, curved = 0, straight = 0;
        float bend, distance, maximum, normalError = 0;
        int reset;
        while (in >> reset >> bend >> distance >> maximum >> expected.vertexCount >> expected.faceCount) {
            if (reset) {
                actual.vertexCount = 6;
                actual.faceCount = 8;
                actual.positions.fill({201, 202, 203});
                actual.colors.fill({11, 22, 33, 44});
                actual.faces.fill({0, 1, 2});
                actual.normals.fill({1, 0, 0});
            }
            for (auto &v : expected.positions)
                in >> v;
            for (auto &v : expected.colors)
                for (auto &c : v)
                    in >> c;
            for (auto &f : expected.faces)
                for (auto &i : f)
                    in >> i;
            for (auto &n : expected.normals)
                in >> n;
            if (!in)
                throw std::runtime_error("Truncated deformation fixture");
            deformOriginalPodCable(actual, data, bend, distance, maximum);
            bool mismatch = actual.vertexCount != expected.vertexCount ||
                            actual.faceCount != expected.faceCount || actual.colors != expected.colors ||
                            actual.faces != expected.faces;
            for (unsigned i = 0; i < 27; ++i)
                mismatch |= length(actual.positions[i] - expected.positions[i]) != 0;
            for (unsigned i = 0; i < 48; ++i) {
                float error = length(actual.normals[i] - expected.normals[i]);
                normalError = std::max(normalError, error);
                mismatch |= !std::isfinite(error) || error > .000002f;
            }
            if (mismatch && failures++ < 10)
                std::cerr << "Mismatch case=" << count << " bend=" << bend << " dist=" << distance << '\n';
            const auto render = podCableRenderMesh(actual);
            if (render.vertices.size() != actual.vertexCount || render.indices.size() != actual.faceCount * 3)
                throw std::runtime_error("Cable renderer dropped geometry");
            const double ratio = double(distance) / maximum;
            if (distance < maximum && 1 - ratio * ratio >= double(.1f))
                ++curved;
            else
                ++straight;
            ++count;
        }
        if (count != 1200 || failures || !curved || !straight)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " deformation cases");
        std::cout
            << "PASS " << count
            << " original stateful cable deformations; positions/colors/indices exact; max normal error="
            << normalError << "; curved=" << curved << " straight=" << straight << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
