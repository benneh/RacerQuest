// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 3) throw std::runtime_error("frontend_probe executable assets [model IDs...]");
        auto cameras = readFrontendCameras(argv[1]);
        for (unsigned i : {1, 3, 4, 20, 30, 36, 37}) {
            const auto &c = cameras[i];
            frontendCameraPose(c);
            std::cout << "Camera " << i << " eye " << c.eye.x << ',' << c.eye.y << ',' << c.eye.z
                      << " target " << c.target.x << ',' << c.target.y << ',' << c.target.z << '\n';
        }
        auto models = Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        auto textures = Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        unsigned failed = 0;
        std::vector<unsigned> ids{83,84,85,154,175,79,82,50,157,163,169,198,204,234};
        if (argc > 3) {
            ids.clear();
            for(int i=3;i<argc;++i)ids.push_back(unsigned(std::stoul(argv[i])));
        }
        for (unsigned id : ids) {
            try {
                auto scene = parseFrontendScene(models.asset(id,2,1),textures);
                std::cout << "Scene " << id << " meshes " << scene.meshes.size() << " triangles "
                          << scene.triangles << " textures " << scene.textures.size() << " animations "
                          << scene.textureAnimations.size() << ',' << scene.transformAnimations.size() << '\n';
                if (id == 175) {
                    updateTrackTextureAnimations(scene, 0);
                    updateTrackTextureAnimations(scene, .75);
                    for (const auto &animation : scene.textureAnimations) {
                        std::cout << "Hologram scroll time " << animation.clock.time << " meshes " << animation.meshes.size();
                        for (auto i : animation.meshes)
                            std::cout << " [" << i << " uv=" << scene.meshes[i].textureOffset[1] << "]";
                        std::cout << '\n';
                    }
                }
            } catch (const std::exception &e) {++failed; std::cerr << "Scene " << id << ": " << e.what() << '\n';}
        }
        return failed ? 1 : 0;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
