#include "scrape_effect.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "scrape_effect_tests oracle assets");
        std::ifstream input(argv[1]);
        char kind;
        unsigned poses = 0, sounds = 0;
        float error = 0;
        while (input >> kind) {
            uint32_t seed, expectedRng;
            input >> seed;
            OriginalRandom random{seed};
            if (kind == 'P') {
                ScrapeLightContact contact{true};
                input >> contact.size >> contact.normal.x >> contact.normal.y >> contact.normal.z >> expectedRng;
                contact.point = Vec3{10, 20, 30} + contact.normal * .3f;
                const auto pose = originalScrapeSpray(contact, random);
                for (auto actual : pose.m) {
                    float expected;
                    input >> expected;
                    error = std::max(error, std::abs(actual - expected));
                }
                require(error < 1e-6f && random.state == expectedRng, "Original spray pose/RNG differs");
                ++poses;
            } else {
                require(kind == 'S' || kind == 'T' || kind == 'U' || kind == 'V', "Unknown fixture row");
                float previous, expectedNext, pitch, volume;
                unsigned count, sound, priority;
                input >> previous >> expectedRng >> expectedNext >> count >> sound >> priority >> pitch >> volume;
                const auto request = originalScrapeSound(previous, 10, random,
                                                        kind == 'S' || kind == 'U',
                                                        kind == 'S' || kind == 'T');
                require(random.state == expectedRng && previous == expectedNext,
                        "Original scrape sound timer/RNG differs");
                require(bool(request.sound) == bool(count), "Original scrape sound dispatch differs");
                if (count)
                    require(request.sound == int(sound) && request.priority == int(priority) &&
                                std::abs(request.pitch - pitch) < 1e-6f && request.volume == volume,
                            "Original scrape sound parameters differ");
                ++sounds;
            }
            require(bool(input), "Truncated fixture");
        }
        require(poses == 60 && sounds == 72, "Incomplete original fixture");
        const auto block = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        auto asset = parseScrapeAsset(block.asset(49, 2, 1), textures);
        require(asset.geometry.meshes[0].translucent &&
                    !asset.geometry.meshes[0].courseMaterial.depthWrite, "Spray blend/depth differs");
        std::set<int> frames;
        for (const auto index : asset.animations[0].textureFrames) {
            unsigned transparent = 0, opaque = 0;
            const auto &texture = asset.geometry.textures.at(index);
            for (size_t i = 3; i < texture.rgba.size(); i += 4) {
                transparent += texture.rgba[i] < 20;
                opaque += texture.rgba[i] > 200;
                require(texture.rgba[i] == texture.rgba[i - 3], "I4 alpha differs from intensity");
            }
            require(transparent && opaque, "Spray animation frame alpha missing");
        }
        for (int i = 0; i < 24; ++i) {
            updateEnergyBinderAnimation(asset, i ? .01 : 0);
            frames.insert(asset.geometry.meshes[0].texture);
        }
        require(frames.size() >= 10, "Spray flipbook did not advance");
        std::cout << "PASS " << poses << " original spray poses, " << sounds
                  << " sound timer states; mesh/material/alpha and " << frames.size() << " texture frames\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
