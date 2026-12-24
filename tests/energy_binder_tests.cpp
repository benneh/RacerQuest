// SPDX-License-Identifier: AGPL-3.0-or-later
#include "energy_binder.hpp"
#include "physics.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("energy_binder_tests executable fixture assets");
        std::ifstream in(argv[2]);
        unsigned count = 0, failures = 0;
        float maxError = 0;
        int parts, oldVisible, ordinal, visible;
        uint32_t flags;
        float clock, expectedClock;
        Vec3 a, b;
        while (in >> parts >> oldVisible >> ordinal >> flags >> clock >> a >> b >> expectedClock >> visible) {
            EnergyBinderPose expected, actual;
            for (auto &v : expected.beam.m)
                in >> v;
            for (auto &v : expected.scale.m)
                in >> v;
            if (!in)
                throw std::runtime_error("Truncated binder fixture");
            actual.beam = actual.scale = Mat4::translation({4, 5, 6});
            actual.visible = oldVisible;
            updateOriginalEnergyBinder(actual, clock, int16_t(ordinal), flags, a, b, parts);
            bool mismatch = clock != expectedClock || actual.visible != bool(visible);
            for (unsigned i = 0; i < 16; ++i) {
                const float error = std::max(std::abs(actual.beam.m[i] - expected.beam.m[i]),
                                             std::abs(actual.scale.m[i] - expected.scale.m[i]));
                maxError = std::max(maxError, error);
                mismatch |= !std::isfinite(error) || error > .00005f;
            }
            if (mismatch && failures++ < 10)
                std::cerr << "Mismatch binder case=" << count << '\n';
            ++count;
        }
        if (count != 3000 || failures)
            throw std::runtime_error(std::to_string(failures) + " binder mismatches in " +
                                     std::to_string(count));
        EnergyBinderPose degenerate;
        float clockValue = 1000;
        updateOriginalEnergyBinder(degenerate, clockValue, 0, 2, {1, 2, 3}, {1, 2, 3});
        if (degenerate.visible || degenerate.beam.m[14] != -100000)
            throw std::runtime_error("Degenerate binder not hidden");
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto offsets = readPodAssemblyOffsets(argv[1], pilot);
            std::array<Mat4, 5> poses;
            for (unsigned i = 0; i < 5; ++i)
                poses[i] = Mat4::translation(offsets[i]);
            const auto endpoints =
                energyBinderEndpoints(readEnergyBinderAttachment(argv[1], pilot), poses, pilot == 19);
            if (pilot == 14)
                continue;
            for (unsigned i = 0; i < (pilot == 19 ? 2u : 1u); ++i) {
                EnergyBinderPose pose;
                float clock = 1000;
                updateOriginalEnergyBinder(pose, clock, 0, 2, endpoints[i][0], endpoints[i][1]);
                const auto transform = pose.beam * pose.scale;
                if (!pose.visible || length(transform.point({0, 0, 10}) - endpoints[i][0]) > .00001f ||
                    length(transform.point({0, 0, -10}) - endpoints[i][1]) > .00001f)
                    throw std::runtime_error("Binder endpoints do not meet engine anchors");
            }
        }
        const auto block = Bytes::read(std::string(argv[3]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[3]) + "/out_textureblock.bin");
        const auto mesh = parseEnergyBinderGeometry(block.asset(146, 2, 1), textures);
        if (mesh.meshes.size() != 3 || mesh.triangles != 6 || mesh.textures.size() != 2)
            throw std::runtime_error("Unexpected binder asset");
        for (const auto &part : mesh.meshes) {
            if (part.vertices.size() != 4 || part.indices.size() != 6 || part.texture < 0 ||
                size_t(part.texture) >= mesh.textures.size())
                throw std::runtime_error("Malformed binder quad");
            for (const auto &v : part.vertices)
                if (!std::isfinite(length(v.p)))
                    throw std::runtime_error("Non-finite binder vertex");
            for (auto index : part.indices)
                if (index >= part.vertices.size())
                    throw std::runtime_error("Invalid binder triangle");
        }
        bool rejected = false;
        try {
            parseEnergyBinderGeometry(Bytes(std::vector<uint8_t>(16)), textures);
        } catch (const std::exception &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Incorrect binder asset type accepted");
        const auto source = block.asset(146, 2, 1);
        auto animated = parseEnergyBinderAsset(source, textures);
        if (animated.orientation != 1 || animated.followCamera || animated.localUp.x != 0 ||
            animated.localUp.y != 0 || animated.localUp.z != 1)
            throw std::runtime_error("Incorrect binder computed-node metadata");
        for (const auto &mesh : animated.geometry.meshes)
            if (!mesh.translucent || mesh.visibleFaces != 1)
                throw std::runtime_error("Incorrect binder material state");
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            if (pilot == 14)
                continue;
            const auto offsets = readPodAssemblyOffsets(argv[1], pilot);
            std::array<Mat4, 5> parts;
            for (unsigned p = 0; p < 5; ++p)
                parts[p] = Mat4::translation(offsets[p]);
            const auto endpoints =
                energyBinderEndpoints(readEnergyBinderAttachment(argv[1], pilot), parts, pilot == 19);
            for (unsigned beam = 0; beam < (pilot == 19 ? 2u : 1u); ++beam) {
                float clock = 1000;
                EnergyBinderPose pose;
                updateOriginalEnergyBinder(pose, clock, 0, 2, endpoints[beam][0], endpoints[beam][1]);
                for (float lean : {-1.f, -.064f, 0.f, .064f, 1.f}) {
                    const Vec3 camera = offsets[2] + Vec3{lean, 0, .7f};
                    const auto transforms = energyBinderMeshTransforms(animated, pose, camera);
                    for (unsigned m = 0; m < 2; ++m) {
                        if (length(transforms[m].point({0, 0, 10}) - endpoints[beam][0]) > .0001f ||
                            length(transforms[m].point({0, 0, -10}) - endpoints[beam][1]) > .0001f)
                            throw std::runtime_error("Billboard detached from engine anchor");
                        const auto vr = gameTransformToVR(transforms[m]);
                        for (const auto &v : animated.geometry.meshes[m].vertices)
                            if (length(vr.point(v.p) - gameToVR(transforms[m].point(vrToGame(v.p)))) >
                                .000001f)
                                throw std::runtime_error("Binder coordinate conversion mismatch");
                    }
                }
            }
        }
        if (animated.geometry.textures.size() != 18 || animated.animations.size() != 3)
            throw std::runtime_error("Missing binder animation textures/channels");
        for (unsigned channel = 0; channel < 3; ++channel) {
            const auto &a = animated.animations[channel];
            if (a.meshes != std::vector<unsigned>{channel} || a.times.front() != 0 ||
                a.times.back() != (channel == 0   ? .8f
                                   : channel == 1 ? .61f
                                                  : .3f))
                throw std::runtime_error("Binder animation attached to wrong mesh or duration");
            if (channel < 2) {
                if (a.textureFrames.size() != 17 || a.textureFrames.front() != a.textureFrames.back() ||
                    std::set<unsigned>(a.textureFrames.begin(), a.textureFrames.end()).size() != 16)
                    throw std::runtime_error("Incorrect lightning frame sequence");
                for (unsigned frame = 0; frame < 16; ++frame)
                    if (a.textureFrames[frame] != frame + 2)
                        throw std::runtime_error("Lightning frame cache/order changed");
            } else if (a.scales.size() != 4 || a.scales[1].x != 1.1f || a.scales[2].z != .9f)
                throw std::runtime_error("Incorrect binder glow pulse");
        }
        std::set<std::vector<uint8_t>> uniquePixels;
        for (unsigned frame = 2; frame < animated.geometry.textures.size(); ++frame)
            uniquePixels.insert(animated.geometry.textures[frame].rgba);
        if (uniquePixels.size() != 16)
            throw std::runtime_error("Repeated/missing lightning texture data");
        const auto *vertices = animated.geometry.meshes[0].vertices.data();
        const auto *pixels = animated.geometry.textures[2].rgba.data();
        const auto *frames = animated.animations[0].textureFrames.data();
        std::array<std::set<int>, 2> seen;
        float lowest = 2, highest = 0;
        unsigned independent = 0;
        // Over a minute of shared-eye playback, alternating frame rates.
        for (unsigned step = 0; step < 7200; ++step) {
            updateEnergyBinderAnimation(animated, step % 2 ? 1.0 / 120 : 1.0 / 90);
            for (unsigned channel = 0; channel < 2; ++channel) {
                const auto texture = animated.geometry.meshes[channel].texture;
                seen[channel].insert(texture);
                if (texture < 2 || texture >= 18)
                    throw std::runtime_error("Invalid animated texture reference");
                if (animated.geometry.meshes[channel].textureMirror != animated.geometry.textures[texture].mirror)
                    throw std::runtime_error("Flipbook lost texture addressing");
            }
            independent += animated.geometry.meshes[0].texture != animated.geometry.meshes[1].texture;
            const auto scale = animated.animations[2].sampledScale;
            lowest = std::min(lowest, scale.x);
            highest = std::max(highest, scale.x);
            if (scale.x < .89999f || scale.x > 1.10001f || scale.y != 1 || scale.z < .89999f ||
                scale.z > 1.00001f || animated.geometry.meshes[2].texture != 1)
                throw std::runtime_error("Glow animation affected wrong axis or texture");
        }
        if (seen[0].size() != 16 || seen[1].size() != 16 || independent < 6000 || lowest > .901f ||
            highest < 1.099f || vertices != animated.geometry.meshes[0].vertices.data() ||
            pixels != animated.geometry.textures[2].rgba.data() ||
            frames != animated.animations[0].textureFrames.data())
            throw std::runtime_error("Binder playback lost frames, pulse range or buffer reuse");
        // Exact key boundaries retain the preceding texture in retail.
        auto &first = animated.animations[0];
        first.clock.flags = 0x11000012;
        first.clock.time = .05f;
        first.clock.key = 0;
        updateEnergyBinderAnimation(animated, 0);
        if (animated.geometry.meshes[0].texture != 2)
            throw std::runtime_error("Early flipbook frame change");
        updateEnergyBinderAnimation(animated, .000001);
        if (animated.geometry.meshes[0].texture != 3)
            throw std::runtime_error("Missed flipbook frame change");
        unsigned malformed = 0;
        const auto rejectWord = [&](size_t offset, uint32_t word) {
            auto bad = source;
            for (unsigned i = 0; i < 4; ++i)
                bad.data.at(offset + i) = uint8_t(word >> (24 - i * 8));
            bool rejected = false;
            try {
                parseEnergyBinderAsset(bad, textures);
            } catch (const std::exception &) {
                rejected = true;
            }
            if (!rejected)
                throw std::runtime_error("Malformed binder animation accepted at " + std::to_string(offset));
            ++malformed;
        };
        rejectWord(1456 + 260, 0xffffffff);             // key count
        rejectWord(1456 + 284, 0xfffffffc);             // time pointer
        rejectWord(1456 + 288, 0);                      // missing values
        rejectWord(source.u32(1456 + 284) + 4, 0);      // duplicate time
        rejectWord(1456 + 240, 0x7f800000);             // non-finite window
        rejectWord(1456 + 280, 17);                     // current key
        rejectWord(1456 + 256, 0x31000052);             // unsupported transition channel
        rejectWord(1824, 123);                          // unknown material
        rejectWord(source.u32(1456 + 288), 0xfffffffc); // bad frame descriptor
        rejectWord(3624 + 292, 123);                    // unknown scale node
        rejectWord(968 + 28, 0x40000000);               // non-identity rest transform
        rejectWord(968 + 76, 0x3f800000);               // unsupported pivot
        rejectWord(24, 1456);                           // duplicate channel/target
        rejectWord(464 + 6, 0);                         // unsupported color combiner
        rejectWord(464 + 28, 0);                        // incompatible render mode
        rejectWord(36 + 28, 0x00000004);                // unsupported orientation
        std::cout
            << "PASS " << count << " original binder ignition/poses; max matrix error=" << maxError
            << "; 23 pilot anchors, Ben cross-pair layout, degenerate guard, 16 shared lightning frames, "
            << "7200 animation steps and " << malformed << " malformed animation rejections\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
