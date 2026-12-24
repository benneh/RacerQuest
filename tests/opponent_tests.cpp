// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include "racer_data.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("opponent_tests executable assets");
        auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        size_t triangles = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            auto ids = readPodModelIds(argv[1], pilot);
            auto pod = parseOpponentModel(models.asset(ids.opponent, 2, 1), textures);
            for (unsigned lod = 0; lod < 2; ++lod) {
                auto &part = pod.lod[lod];
                Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                if (!part.triangles || part.triangles > 10000 || !part.collision.empty())
                    throw std::runtime_error("Invalid opponent geometry");
                for (auto &mesh : part.meshes) {
                    if (mesh.texture >= int(part.textures.size()))
                        throw std::runtime_error("Invalid opponent texture");
                    for (auto index : mesh.indices)
                        if (index >= mesh.vertices.size())
                            throw std::runtime_error("Invalid opponent triangle");
                    for (auto &v : mesh.vertices) {
                        Vec3 p = vrToGame(v.p);
                        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                    }
                }
                float extent = length(hi - lo);
                if (!std::isfinite(extent) || extent < 1 || extent > 100)
                    throw std::runtime_error("Opponent scale outside plausible game units");
                triangles += part.triangles;
                std::cout << "pilot=" << pilot << " model=" << ids.opponent << " lod=" << lod
                          << " meshes=" << part.meshes.size() << " triangles=" << part.triangles
                          << " extent=" << extent << '\n';
            }
            if (pod.lod[1].triangles > pod.lod[0].triangles)
                throw std::runtime_error("Opponent LOD ordering reversed");
        }
        bool rejected = false;
        try {
            readPodModelIds(argv[1], 23);
        } catch (const std::exception &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Invalid pilot accepted");
        std::cout << "PASS: all 23 original opponent model assignments and both LODs, " << triangles
                  << " total triangles; scale/indices/textures valid\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
