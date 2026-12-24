// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include "racer_data.hpp"
#include <functional>
#include <iostream>
#include <set>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3 && argc != 4)
            throw std::runtime_error("player_pod_probe executable assets");
        auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        if (argc == 4 && std::string(argv[3]) == "binders") {
            const auto model = models.asset(146, 2, 1);
            const auto binder = parseEnergyBinderGeometry(model, textures);
            std::cout << "BINDER_ASSET bytes=" << model.data.size() << " meshes=" << binder.meshes.size()
                      << " triangles=" << binder.triangles << " textures=" << binder.textures.size() << '\n';
            std::set<uint32_t> visited;
            std::function<void(uint32_t)> nodeInfo = [&](uint32_t node) {
                if (!node || !visited.insert(node).second)
                    return;
                const auto type = model.u32(node), count = model.u32(node + 20),
                           children = model.u32(node + 24);
                std::cout << " node=" << node << " type=" << type << " count=" << count;
                if (type == 53350)
                    std::cout << " follow=" << model.u16(node + 28)
                              << " orientation=" << model.u16(node + 30);
                std::cout << '\n';
                if (type != 12388)
                    for (unsigned i = 0; i < count; ++i)
                        nodeInfo(model.u32(children + i * 4));
            };
            nodeInfo(model.u32(4));
            for (unsigned p = 0; p < 128; p += 4)
                if (model.u32(p) == 0x416e696d) {
                    for (unsigned entry = p + 4; model.u32(entry); entry += 4) {
                        const auto anim = model.u32(entry), count = model.u32(anim + 260);
                        const auto flags = model.u16(anim + 258);
                        const auto times = model.u32(anim + 284), values = model.u32(anim + 288),
                                   target = model.u32(anim + 292);
                        std::cout << " anim=" << anim << " flags=" << flags << " count=" << count
                                  << " target=" << target;
                        if (flags == 2 || flags == 18) {
                            std::cout << " target_list=";
                            for (unsigned t = target; model.u32(t); t += 4) std::cout << model.u32(t) << ',';
                        }
                        for (unsigned i = 0; i < count; ++i) {
                            std::cout << " time=" << model.f32(times + i * 4);
                            if (flags == 2 || flags == 18) {
                                const auto descriptor = model.u32(values + i * 4);
                                std::cout << " value_ptr=" << descriptor << " texture_id=" << model.u16(descriptor + 58);
                            }
                            else if (flags == 26) {
                                const auto v = model.vec(values + i * 12);
                                std::cout << " scale=" << v.x << ',' << v.y << ',' << v.z;
                            } else if ((flags & 7) == 3 || (flags & 7) == 4)
                                std::cout << " value=" << model.f32(values + i * 4);
                        }
                        std::cout << '\n';
                    }
                }
            for (const auto &mesh : binder.meshes) {
                const auto mat = model.u32(mesh.sourceMesh), shader = model.u32(mat + 12),
                           tex = model.u32(mat + 8);
                std::cout << " mesh=" << mesh.sourceMesh << " node=" << mesh.sourceNode
                          << " flags=" << model.u32(mat) << " texture=" << mesh.texture
                          << " texID=" << (tex ? model.u16(tex + 58) : 65535) << " shader=" << shader;
                for (unsigned n = 0; n < 40; n += 4)
                    std::cout << ' ' << std::hex << model.u32(shader + n) << std::dec;
                std::cout << '\n';
                for (const auto &v : mesh.vertices) {
                    const auto p = vrToGame(v.p);
                    std::cout << " v=" << p.x << ',' << p.y << ',' << p.z << " uv=" << v.u << ',' << v.v
                              << '\n';
                }
            }
        }
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            auto ids = readPodModelIds(argv[1], pilot);
            auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            auto pod = parsePodModel(model, textures);
            auto offsets = readPodVisualOffsets(argv[1], pilot);
            if (argc == 4 && std::string(argv[3]) == "binders") {
                std::cout << "PILOT " << pilot << '\n';
                for (unsigned h = 6; h < 10; ++h) {
                    const auto node = model.u32(4 + h * 4);
                    if (!node)
                        continue;
                    std::cout << " header=" << h << " node=" << node << " type=" << model.u32(node)
                              << " children=" << model.u32(node + 20) << '\n';
                }
                continue;
            }
            if (argc == 4 && std::string(argv[3]) == "cables") {
                std::cout << "PILOT " << pilot;
                for (unsigned c = 0; c < 4; ++c) {
                    const auto &part = pod.cables[c];
                    std::cout << " cable" << c << "=" << part.meshes.size() << "/" << part.triangles;
                    for (const auto &mesh : part.meshes) {
                        std::cout << " node=" << mesh.sourceNode << " vertices=" << mesh.vertices.size();
                        for (const auto &v : mesh.vertices) {
                            auto p = vrToGame(v.p);
                            std::cout << " (" << p.x << "," << p.y << "," << p.z << ")";
                        }
                    }
                }
                std::cout << '\n';
                continue;
            }
            std::cout << "PILOT " << pilot << " model=" << ids.detailed << " alternate=" << ids.alternate
                      << " pilotRoot=" << model.u32(4 + 59 * 4)
                      << " pilotType=" << (model.u32(4 + 59 * 4) ? model.u32(model.u32(4 + 59 * 4)) : 0)
                      << " extra=" << pod.rightSecondaryEngine.triangles << ","
                      << pod.leftSecondaryEngine.triangles << " parts=" << pod.rightEngine.triangles << ','
                      << pod.leftEngine.triangles << ',' << pod.cockpit.triangles
                      << " offsets=" << offsets.cockpit.x << ',' << offsets.cockpit.y << ','
                      << offsets.cockpit.z << '\n';
            for (unsigned header = argc == 4 ? 59 : 50; header < (argc == 4 ? 60u : 61u); ++header) {
                uint32_t node = model.u32(4 + header * 4);
                if ((!node && pilot != 6) || node == 0xffffffff)
                    continue;
                unsigned index = 0;
                for (const auto &mesh : pod.cockpit.meshes) {
                    if (argc != 4 &&
                        (header == 59 ? (!mesh.pilotPart && pilot != 6) : mesh.sourceNode != node))
                        continue;
                    Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                    for (const auto &vertex : mesh.vertices) {
                        Vec3 p = vrToGame(vertex.p);
                        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                    }
                    const auto mat = model.u32(mesh.sourceMesh);
                    const auto tex = mat ? model.u32(mat + 8) : 0;
                    const auto shader = mat ? model.u32(mat + 12) : 0;
                    std::cout << " material=" << (mat ? model.u32(mat) : 0)
                              << " tex=" << (tex ? int(model.u16(tex + 58)) : -1)
                              << " color=" << (shader ? model.u32(shader + 34) : 0)
                              << " render=" << (shader ? model.u32(shader + 24) : 0) << ','
                              << (shader ? model.u32(shader + 28) : 0);
                    std::cout << " header=" << header << " mesh=" << index++
                              << " triangles=" << mesh.indices.size() / 3 << " bounds=" << lo.x << ',' << lo.y
                              << ',' << lo.z << ':' << hi.x << ',' << hi.y << ',' << hi.z << '\n';
                }
            }
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
