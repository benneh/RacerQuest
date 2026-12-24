#include "mirror_track.hpp"
#include <iostream>
using namespace rq;
static void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 2, "lighting_data_tests installed-game-data/lev01");
        // An independently transformed triangle must stay perpendicular to its
        // normal through rotation, translation, shear, reflection and scale.
        const Vec3 a{1, 2, 3}, b{-2, 4, 1}, c{3, -1, 2};
        const auto n = normalize(cross(b - a, c - a));
        for (float scale : {-3.f, .01f, 1.f, 5.f}) {
            Mat4 stretch;
            stretch.m[0] = scale;
            stretch.m[5] = 2;
            stretch.m[10] = .3f;
            stretch.m[4] = .7f;
            const auto model = Mat4::translation({100, -20, 8}) * Mat4::yaw(.7f) * stretch;
            auto normal = transformNormal(model, n);
            require(std::abs(dot(normal, normalize(model.point(b) - model.point(a)))) < 2e-4f &&
                        std::abs(dot(normal, normalize(model.point(c) - model.point(a)))) < 2e-4f,
                    "Transformed normal not perpendicular to surface");
        }
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        unsigned meshes = 0, lit = 0, normals = 0;
        // Detailed Anakin, the first course and debris exercise ordinary,
        // prelit and runtime-reinterpreted geometry without a full race suite.
        const auto pod = loadPodModel(argv[1]);
        for (Track geometry : {pod.rightEngine, pod.cockpit, loadTrack(argv[1]),
                               parseFireballAsset(models.asset(318, 2, 1), textures).geometry}) {
            for (const auto &mesh : geometry.meshes) {
                ++meshes;
                lit += mesh.lit;
                for (const auto &vertex : mesh.vertices) {
                    const float len = length(vertex.normal);
                    require(std::isfinite(len) && (len < 1e-6f || std::abs(len - 1) < 1e-5f),
                            "Invalid decoded normal");
                    normals += len > .9f;
                }
            }
            for (const auto &triangle : geometry.collision)
                if (!geometry.terrainLights.empty())
                    require(geometry.terrainLights.count(triangle.meshId), "Missing collision-light binding");
            const auto original = geometry;
            mirrorTrack(geometry);
            for (const auto &[mesh, binding] : geometry.terrainLights) {
                const auto &before = original.terrainLights.at(mesh);
                require(binding.source == before.source && binding.light.flags == before.light.flags &&
                            length(binding.light.direction - reflectTrack(before.light.direction)) < 1e-6f &&
                            length(binding.light.stripeAxis - reflectTrack(before.light.stripeAxis)) < 1e-6f,
                        "Mirrored terrain light mismatch");
            }
            for (size_t m = 0; m < geometry.meshes.size(); ++m)
                for (size_t v = 0; v < geometry.meshes[m].vertices.size(); ++v)
                    require(length(geometry.meshes[m].vertices[v].normal -
                                   reflectTrack(original.meshes[m].vertices[v].normal)) < 1e-6f,
                            "Mirrored normal mismatch");
        }
        require(lit && normals, "No lighting geometry exercised");
        std::cout << "PASS normal transforms, authored decoding and reflection: " << meshes << " meshes, "
                  << lit << " lit, " << normals << " nonzero normals\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
