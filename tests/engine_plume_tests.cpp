// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine_plume.hpp"
#include "pod_exhaust.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("engine_plume_tests fixture executable assets");
        std::ifstream file(argv[1]);
        unsigned pilot, count = 0, failures = 0;
        float maxMatrix = 0, maxScroll = 0;
        while (file >> pilot) {
            EnginePlumeInput in;
            int detailed, present, materials, enabled, written, colours, visible;
            double dt;
            file >> detailed >> present >> materials >> enabled >> in.speed >> in.turn >> in.temperature >>
                in.flags1 >> dt;
            in.detailed = detailed;
            in.present = present;
            in.materials = materials;
            in.enabled = enabled;
            for (auto &v : in.damage)
                file >> v;
            for (auto &v : in.status)
                file >> v;
            file >> in.profile.anchor.x >> in.profile.anchor.y >> in.profile.anchor.z >> in.profile.width;
            for (auto &m : in.engines)
                for (auto &v : m.m)
                    file >> v;
            file >> written >> colours >> visible;
            const auto out = originalEnginePlume(in, dt);
            bool bad = out.written != written || out.materialWritten != colours || out.visible != visible;
            for (unsigned p = 0; p < 4; ++p)
                if (written & (1 << p))
                    for (unsigned i = 0; i < 16; ++i) {
                        float v;
                        file >> v;
                        float e = std::abs(v - out.transforms[p].m[i]);
                        maxMatrix = std::max(maxMatrix, e);
                        bad |= !std::isfinite(e) || e > .00002f;
                    }
            for (unsigned s = 0; s < 2; ++s)
                if (colours & (1 << s)) {
                    std::array<int, 4> want;
                    for (auto &v : want)
                        file >> v;
                    if (want != out.colour[s]) {
                        if (failures < 8)
                            std::cerr << "Colour case=" << count << " side=" << s << " expected=" << want[0]
                                      << ',' << want[3] << " actual=" << out.colour[s][0] << ','
                                      << out.colour[s][3] << '\n';
                        bad = true;
                    }
                    float v;
                    file >> v;
                    float e = std::abs(v - out.scroll);
                    maxScroll = std::max(maxScroll, e);
                    bad |= !std::isfinite(e) || e > .0000001f;
                }
            if (!file)
                throw std::runtime_error("Truncated plume fixture");
            if (bad)
                ++failures;
            ++count;
        }
        std::cout << count << " original plume cases; matrix error=" << maxMatrix
                  << " scroll error=" << maxScroll << " failures=" << failures << '\n';
        if (count != 4600 || failures)
            throw std::runtime_error("Plume comparison failed");
        const auto models = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        unsigned meshes = 0, pixels = 0, visiblePixels = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[2], pilot);
            const auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            auto pod = parsePodModel(model, textures);
            EnginePlumeInput input;
            input.profile = readEnginePlumeProfile(argv[2], pilot);
            input.speed = 400;
            input.damage[0] = .9f;
            const auto offsets = readPodAssemblyOffsets(argv[2], pilot);
            for (unsigned side = 0; side < 2; ++side)
                input.engines[side] = Mat4::translation(offsets[side]);
            const auto pose = originalEnginePlume(input, 1. / 120);
            for (unsigned side = 0; side < 2; ++side) {
                auto &asset = pod.plumes[side];
                if (asset.geometry.meshes.size() != 1 || asset.followCamera || asset.orientation != 1)
                    throw std::runtime_error("Unexpected plume layout/orientation");
                auto &mesh = asset.geometry.meshes.front();
                if (!mesh.translucent || !mesh.effect.plume)
                    throw std::runtime_error("Missing plume material");
                const auto &texture = asset.geometry.textures.at(mesh.texture);
                for (size_t p = 0; p < texture.rgba.size(); p += 4) {
                    if (texture.rgba[p] != texture.rgba[p + 1] || texture.rgba[p] != texture.rgba[p + 2] ||
                        texture.rgba[p] != texture.rgba[p + 3])
                        throw std::runtime_error("Intensity alpha lost");
                    visiblePixels += texture.rgba[p + 3] < 255;
                    ++pixels;
                }
                for (unsigned frame = 0; frame < 120; ++frame)
                    updateEnginePlumeMaterial(mesh.effect, pose, side);
                if (mesh.effect.alpha != pose.colour[side][3] / 255.f ||
                    mesh.effect.colour.x != pose.colour[side][0] / 255.f ||
                    mesh.effect.offset[1] == mesh.effect.initialOffset[1])
                    throw std::runtime_error("Plume material did not advance");
                const auto matrix = enginePlumeMeshTransform(asset, pose, side, {0, -30, 10});
                for (float v : matrix.m)
                    if (!std::isfinite(v))
                        throw std::runtime_error("Invalid plume transform");
                const Vec3 origin = matrix.point({});
                const auto &anchor = pose.transforms[side];
                if (length(origin - Vec3{anchor.m[12], anchor.m[13], anchor.m[14]}) > .00001f)
                    throw std::runtime_error("Plume detached from engine");
                resetPodExhaustMaterial(mesh.effect);
                if (mesh.effect.offset != mesh.effect.initialOffset ||
                    mesh.effect.alpha != mesh.effect.initialAlpha ||
                    length(mesh.effect.colour - mesh.effect.initialColour) != 0)
                    throw std::runtime_error("Plume reset failed");
                ++meshes;
            }
        }
        if (meshes != 46 || !visiblePixels)
            throw std::runtime_error("Missing plume coverage");
        std::cout << meshes << " original plume meshes, " << pixels
                  << " intensity/alpha pixels; material update/reset and moving anchor checks passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
