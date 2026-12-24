#include "track_events.hpp"
#include "mirror_track.hpp"
#include "physics.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
static void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "course_visibility_tests assets executable oracle");
        std::ifstream in(argv[3]);
        unsigned states = 0, removed = 0, affected = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[1], entry.model, entry.spline);
            auto mirrored = track;
            mirrorTrack(mirrored);
            const auto course = readCourseRaceInfo(argv[2], entry.model, entry.spline);
            unsigned hidden = 0;
            for (const auto &mesh : track.meshes)
                hidden += !visibleCourseMesh(mesh.visualPath, {}, course.track);
            removed += hidden;
            affected += hidden != 0;
            for (unsigned row = 0; row < 16; ++row) {
                unsigned model, variant, changed, flags, count;
                require(bool(in >> model >> variant >> changed >> flags >> count), "Missing oracle row");
                require(model == entry.model && variant == row / 4, "Oracle course order mismatch");
                std::set<uint32_t> expected;
                while (count--) {
                    unsigned node;
                    require(bool(in >> node), "Truncated visible nodes");
                    expected.insert(node);
                }
                SceneFlagOverrides overrides;
                if (changed)
                    overrides.visual[changed] = flags;
                for (const auto *scene : {&track, &mirrored}) {
                    std::set<uint32_t> actual;
                    for (const auto &mesh : scene->meshes) {
                        require(bool(mesh.visualPath), "Missing authored visibility path");
                        if (visibleCourseMesh(mesh.visualPath, overrides, variant))
                            actual.insert(mesh.sourceNode);
                    }
                    require(actual == expected, "Original course visibility mismatch");
                }
                ++states;
            }
        }
        in >> std::ws;
        require(in.eof() && states == 400, "Unexpected oracle length");
        require(affected == 5 && removed > 0, "Expected variant-specific scenery missing");
        // Authored hidden ancestors remain hidden; overrides may reveal them.
        auto parent = std::make_shared<CollisionPath>(CollisionPath{0x112, {}, 1});
        auto child = std::make_shared<CollisionPath>(CollisionPath{0x216, parent, 2});
        SceneFlagOverrides changes;
        require(!visibleCourseMesh(child, changes, 0), "Hidden parent ignored");
        changes.visual[1] = 0x116;
        require(visibleCourseMesh(child, changes, 0), "Different ancestor region bits were ANDed");
        changes.visual[2] = 0x16;
        require(!visibleCourseMesh(child, changes, 0), "Region any-mask ignored");
        require(visibleAfterTrackEvents(child, changes), "Default viewport visibility changed");
        std::cout << "PASS course visibility: " << states
                  << " original states, normal/mirrored; " << removed
                  << " non-course meshes excluded across " << affected << " courses\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
