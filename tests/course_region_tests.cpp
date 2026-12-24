#include "track_events.hpp"
#include "mirror_track.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "course_region_tests assets behavior-oracle traversal-oracle");
        std::ifstream in(argv[2]);
        require(bool(in), "Missing region oracle");
        char tag;
        unsigned authored = 0, transitions = 0, courses = 0, changed = 0;
        uint32_t loaded = ~0u;
        Track track, mirrored;
        CourseRegionState state;
        std::set<uint32_t> checked;
        while (in >> tag) {
            if (tag == 'B') {
                uint32_t model, mesh, source, clear, set, initial, expected;
                in >> model >> mesh >> source >> clear >> set >> initial >> expected;
                if (model != loaded) {
                    if (loaded != ~0u)
                        require(checked.size() == track.terrainRegions.size(), "Incomplete mesh inventory");
                    const auto entry = std::find_if(std::begin(trackCatalog), std::end(trackCatalog),
                                                   [&](const auto &v) { return v.model == model; });
                    require(entry != std::end(trackCatalog), "Unknown course");
                    track = loadTrack(argv[1], model, entry->spline);
                    mirrored = track;
                    mirrorTrack(mirrored);
                    checked.clear();
                    loaded = model;
                    ++courses;
                }
                checked.insert(mesh);
                for (const auto *scene : {&track, &mirrored}) {
                    const auto &binding = scene->terrainRegions.at(mesh);
                    require(binding.source == source && binding.clear == clear && binding.set == set,
                            "Authored region binding differs");
                    CourseRegionState test;
                    test.mask = initial;
                    test.advance(&binding);
                    require(test.mask == expected, "Original authored region update differs");
                }
                changed += initial != expected;
                ++authored;
            } else if (tag == 'R') {
                state = {};
                in >> state.mask;
            } else {
                require(tag == 'S', "Unknown region fixture");
                unsigned present, force;
                CourseRegionBinding binding;
                uint32_t expected, cached;
                in >> present >> binding.source >> binding.clear >> binding.set >> force >> expected >> cached;
                state.advance(present ? &binding : nullptr, force);
                require(state.mask == expected && state.previous.source == cached,
                        "Original region transition/cache differs");
                ++transitions;
            }
            require(bool(in), "Truncated region fixture");
        }
        require(courses == 25 && transitions == 24 && authored && changed &&
                    checked.size() == track.terrainRegions.size(), "Incomplete region coverage");
        // Render paths require matching regions at every ancestor. Event
        // overrides and course-variant selection must still apply.
        const auto root = std::make_shared<CollisionPath>(CollisionPath{0x116, {}, 1});
        const auto leaf = std::make_shared<CollisionPath>(CollisionPath{0x316, root, 2});
        require(visibleCourseMesh(leaf, {}, 0, 0x100), "Active region hidden");
        require(!visibleCourseMesh(leaf, {}, 0, 0x200), "Hidden ancestor ignored");
        require(!visibleCourseMesh(leaf, {}, 1, 0x100), "Course variant ignored");
        SceneFlagOverrides overrides;
        overrides.visual[1] = 0x216;
        require(visibleCourseMesh(leaf, overrides, 0, 0x200), "Region event override ignored");
        std::ifstream traversal(argv[3]);
        require(bool(traversal), "Missing original traversal fixture");
        uint32_t model, variant, regions, changedNode, flags, count;
        loaded = ~0u;
        unsigned traversals = 0;
        while (traversal >> model >> variant >> regions >> changedNode >> flags >> count) {
            if (loaded != model) {
                const auto entry = std::find_if(std::begin(trackCatalog), std::end(trackCatalog),
                                               [&](const auto &v) { return v.model == model; });
                require(entry != std::end(trackCatalog), "Unknown traversal course");
                track = loadTrack(argv[1], model, entry->spline);
                mirrored = track;
                mirrorTrack(mirrored);
                loaded = model;
            }
            std::set<uint32_t> expected;
            while (count--) {
                uint32_t node;
                require(bool(traversal >> node), "Truncated original traversal");
                expected.insert(node);
            }
            SceneFlagOverrides events;
            if (changedNode) events.visual[changedNode] = flags;
            for (const auto *scene : {&track, &mirrored}) {
                std::set<uint32_t> actual;
                for (const auto &mesh : scene->meshes)
                    if (visibleCourseMesh(mesh.visualPath, events, variant, regions))
                        actual.insert(mesh.sourceNode);
                require(actual == expected, "Original regional render traversal differs");
            }
            ++traversals;
        }
        require(traversal.eof() && traversals >= 200, "Incomplete regional render fixture");
        std::cout << "PASS " << authored << " original authored region updates across " << courses
                  << " courses (normal/mirrored), " << transitions << " stateful transitions; "
                  << changed << " changed masks; " << traversals
                  << " original regional render traversals; ancestors/variants/overrides\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
