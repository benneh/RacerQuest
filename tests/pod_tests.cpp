#include "racer_data.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void inspect(const Track &part, const char *name) {
    if (part.meshes.empty() || part.triangles == 0)
        throw std::runtime_error(std::string("Missing pod part: ") + name);
    Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
    for (const auto &mesh : part.meshes) {
        if (mesh.texture >= int(part.textures.size()))
            throw std::runtime_error("Pod texture index out of range");
        for (const auto &v : mesh.vertices) {
            Vec3 p = vrToGame(v.p);
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    }
    Vec3 extent = hi - lo;
    if (!std::isfinite(length(extent)) || length(extent) < .01f || length(extent) > 1000)
        throw std::runtime_error("Implausible pod component bounds");
    std::cout << name << " meshes=" << part.meshes.size() << " triangles=" << part.triangles
              << " textures=" << part.textures.size() << " game_bounds=" << lo.x << ',' << lo.y << ',' << lo.z
              << ':' << hi.x << ',' << hi.y << ',' << hi.z << '\n';
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("pod_tests <original data directory>");
        auto pod = loadPodModel(argv[1]);
        inspect(pod.rightEngine, "right_engine");
        inspect(pod.leftEngine, "left_engine");
        inspect(pod.cockpit, "cockpit");
        if (pod.cockpit.triangles > 2000 || pod.rightEngine.triangles > 3000)
            throw std::runtime_error("Unexpected detailed pod geometry count; check LOD selection");
        std::cout << "Anakin detailed pod decoding passed\n";
        auto seated = loadPodModel(argv[1], 2, true);
        if (seated.cockpit.meshes.size() != 22 || seated.cockpit.triangles >= pod.cockpit.triangles ||
            std::abs(seated.seatedEye.x) > .02f || seated.seatedEye.z < .2f || seated.seatedEye.z > .7f)
            throw std::runtime_error("Invalid Anakin first-person eye anchor or pilot visibility");
        std::cout << "First-person cockpit meshes=" << seated.cockpit.meshes.size()
                  << " eye=" << seated.seatedEye.x << ',' << seated.seatedEye.y << ',' << seated.seatedEye.z
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
