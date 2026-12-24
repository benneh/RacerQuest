// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include "racer_data.hpp"
#include <iostream>
#include <set>
using namespace rq;
namespace {
void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
struct Bounds {
    Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
    void add(Vec3 v) {
        require(std::isfinite(length(v)), "Non-finite pod vertex");
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
};
size_t inspect(const Track &part, Vec3 offset, Bounds &bounds) {
    size_t triangles = 0;
    require(!part.meshes.empty(), "Missing detailed pod part");
    for (const auto &mesh : part.meshes) {
        require(mesh.texture >= -1 && mesh.texture < int(part.textures.size()), "Invalid pod texture");
        require(!mesh.vertices.empty() && mesh.indices.size() % 3 == 0, "Invalid pod mesh");
        for (auto index : mesh.indices)
            require(index < mesh.vertices.size(), "Invalid pod triangle index");
        for (auto vertex : mesh.vertices)
            bounds.add(vrToGame(vertex.p) + offset);
        triangles += mesh.indices.size() / 3;
    }
    require(triangles == part.triangles && triangles > 0 && triangles < 10000,
            "Invalid detailed pod triangle count");
    return triangles;
}
} // namespace
int main(int argc, char **argv) {
    try {
        require(argc == 3, "player_pod_tests executable assets");
        auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        const char *names[] = {"Anakin Skywalker",
                               "Teemto Pagalies",
                               "Sebulba",
                               "Ratts Tyerell",
                               "Aldar Beedo",
                               "Mawhonic",
                               "Ark \"Bumpy\" Roose",
                               "Wan Sandage",
                               "Mars Guo",
                               "Ebe Endocott",
                               "Dud Bolt",
                               "Gasgano",
                               "Clegg Holdfast",
                               "Elan Mak",
                               "Neva Kee",
                               "Bozzie Baranta",
                               "Boles Roor",
                               "Ody Mandrell",
                               "Fud Sang",
                               "Ben Quadinaros",
                               "Slide Paramita",
                               "Toy Dampner",
                               "\"Bullseye\" Navior"};
        size_t total = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            require(readPodName(argv[1], pilot) == names[pilot], "Incorrect original pilot display name");
            const auto ids = readPodModelIds(argv[1], pilot);
            const auto merged =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            const auto pod = parsePodModel(merged, textures);
            const auto offsets = readPodAssemblyOffsets(argv[1], pilot);
            const Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit,
                                    &pod.rightSecondaryEngine, &pod.leftSecondaryEngine};
            Bounds bounds;
            std::set<uint32_t> rigidMeshes;
            for (unsigned part = 0; part < 5; ++part) {
                for (const auto &mesh : parts[part]->meshes)
                    rigidMeshes.insert(mesh.sourceMesh);
                if (part < 3 || pilot == 19)
                    total += inspect(*parts[part], offsets[part], bounds);
                else
                    require(parts[part]->meshes.empty(), "Unexpected secondary engine");
            }
            const auto anchors = readPodCableAttachments(argv[1], pilot);
            for (unsigned cable = 0; cable < 4; ++cable) {
                const auto &part = pod.cables[cable];
                if (cable >= 2 && pilot != 19) {
                    require(part.meshes.empty(), "Unexpected secondary cable");
                    continue;
                }
                require(part.triangles == 62 && part.meshes.size() == 1, "Missing original cable mesh");
                const auto &mesh = part.meshes.front();
                require(!rigidMeshes.count(mesh.sourceMesh), "Cable already included in rigid pod part");
                const float side = cable % 2 ? -1.f : 1.f, level = cable < 2 ? 1.f : -1.f;
                const Vec3 engine = offsets[cable < 2 ? cable : cable + 1];
                const auto transform = originalPodCableTransform(anchors, Mat4::translation(offsets[2]),
                                                                 Mat4::translation(engine), side, level);
                const Vec3 a =
                    offsets[2] + Vec3{anchors.cockpit.x * side, anchors.cockpit.y, anchors.cockpit.z};
                const Vec3 b =
                    engine + Vec3{anchors.engine.x * side, anchors.engine.y, anchors.engine.z * level};
                require(length(transform.point({}) - a) < .00001f &&
                            length(transform.point({0, -100, 0}) - b) < .00001f,
                        "Cable ends miss original attachment points");
                bool start = false, end = false;
                for (auto vertex : mesh.vertices) {
                    const auto p = vrToGame(vertex.p);
                    require(p.y >= -100.001f && p.y <= .001f, "Cable root transform was not replaced");
                    start |= std::abs(p.y) < .001f;
                    end |= std::abs(p.y + 100) < .001f;
                    require(std::isfinite(length(transform.point(p))), "Invalid placed cable vertex");
                }
                require(start && end, "Cable endpoints missing");
            }
            const float extent = length(bounds.hi - bounds.lo);
            require(extent > 1 && extent < 100, "Invalid assembled pod size");
            unsigned pilotMeshes = 0;
            for (const auto &mesh : pod.cockpit.meshes)
                pilotMeshes += mesh.pilotPart;
            require(pilot == 6 ? pilotMeshes == 0 : pilotMeshes > 0, "Incorrect pilot subtree tagging");
            if (pilot == 14)
                for (auto offset : offsets)
                    require(length(offset) == 0, "Neva Kee must share the body transform");
            if (pilot == 19) {
                require(length(offsets[0] - offsets[3]) > 1, "Four engines overlap");
                require(offsets[3].x == -offsets[4].x && offsets[3].y == offsets[4].y &&
                            offsets[3].z == offsets[4].z,
                        "Secondary engine pair is asymmetric");
            }
            std::cout << "pilot=" << pilot << " name=" << names[pilot] << " meshes=" << pilotMeshes
                      << " extent=" << extent << " engines=" << (pilot == 19 ? 4 : 2) << '\n';
        }
        // A damaged four-engine asset must not silently render only three engines.
        const auto four = readPodModelIds(argv[1], 19);
        auto incomplete =
            mergeAlternateModel(models.asset(four.detailed, 2, 1), models.asset(four.alternate, 2, 1),
                                models.asset(four.alternate, 2, 0));
        std::fill_n(incomplete.data.begin() + 4 + 3 * 4, 4, uint8_t(0));
        bool incompleteRejected = false;
        try {
            parsePodModel(incomplete, textures);
        } catch (const std::exception &) {
            incompleteRejected = true;
        }
        require(incompleteRejected, "Incomplete four-engine asset accepted");
        for (auto invalid : {23u, 0xffffffffu}) {
            bool rejected = false;
            try {
                readPodName(argv[1], invalid);
            } catch (const std::exception &) {
                rejected = true;
            }
            require(rejected, "Out-of-range pilot name accepted");
            rejected = false;
            try {
                readPodAssemblyOffsets(argv[1], invalid);
            } catch (const std::exception &) {
                rejected = true;
            }
            require(rejected, "Out-of-range assembly accepted");
        }
        std::cout << "PASS: 23 original names and complete detailed pod assemblies; " << total
                  << " triangles; four-engine and shared-body layouts validated\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
