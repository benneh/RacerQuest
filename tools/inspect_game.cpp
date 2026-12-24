#include "racer_data.hpp"
#include "tracks.hpp"
#include <iostream>
static void inspect(const char *path, unsigned model, unsigned spline) {
    auto t = rq::loadTrack(path, model, spline);
    std::cout << "model=" << model << " meshes=" << t.meshes.size() << " triangles=" << t.triangles
              << " textures=" << t.textures.size() << " spline_points=" << t.spline.size() << "\n";
    if (t.meshes.empty() || !t.triangles)
        throw std::runtime_error("Empty track");
}
int main(int argc, char **argv) {
    try {
        if (argc < 2)
            throw std::runtime_error("Usage: inspect_game <data/lev01> [model spline | --all]");
        if (argc > 2 && std::string(argv[2]) == "--all") {
            int failed = 0;
            for (const auto &t : trackCatalog) {
                try {
                    inspect(argv[1], t.model, t.spline);
                } catch (const std::exception &e) {
                    failed++;
                    std::cout << "FAIL model=" << t.model << " " << e.what() << "\n";
                }
            }
            return failed ? 1 : 0;
        }
        inspect(argv[1], argc > 2 ? std::stoul(argv[2]) : 115, argc > 3 ? std::stoul(argv[3]) : 74);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
