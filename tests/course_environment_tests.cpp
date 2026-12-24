#include "racer_data.hpp"
#include "mirror_track.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
static CourseEnvironmentBinding binding(std::istream &in) {
    CourseEnvironmentBinding value;
    unsigned fog;
    in >> value.source >> value.flags >> fog >> value.colour[0] >> value.colour[1] >> value.colour[2]
       >> value.fogStart >> value.farDistance;
    value.fogFlags = uint8_t(fog);
    return value;
}
static void compare(std::istream &in, const CourseEnvironment &actual) {
    unsigned flags;
    std::array<float, 4> values;
    std::array<int, 3> colour, target;
    in >> flags;
    for (auto &v : values) in >> v;
    for (auto &v : colour) in >> v;
    for (auto &v : target) in >> v;
    require(bool(in), "Truncated environment result");
    require(flags == actual.flags && colour == actual.colour && target == actual.targetColour,
            "Original environment flags/colour differ");
    const float native[] = {actual.farDistance, actual.farTarget, actual.fogStart, actual.fogTarget};
    for (unsigned i = 0; i < 4; ++i)
        require(std::abs(values[i] - native[i]) < .001f, "Original environment transition differs");
    require(actual.skyVisible() == !(flags & 4), "Sky visibility differs");
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "course_environment_tests assets oracle");
        std::ifstream in(argv[2]);
        require(bool(in), "Missing environment oracle");
        CourseEnvironment environment;
        Track track, mirrored;
        unsigned loaded = ~0u, courses = 0, authored = 0, transitions = 0, ranges = 0;
        std::set<unsigned> seen;
        char tag;
        while (in >> tag) {
            if (tag == 'B') {
                unsigned model, mesh;
                in >> model >> mesh;
                if (loaded != model) {
                    if (loaded != ~0u)
                        require(seen.size() == track.terrainEnvironment.size(), "Missing authored surfaces");
                    const auto entry = std::find_if(std::begin(trackCatalog), std::end(trackCatalog),
                                                   [&](const auto &v) { return v.model == model; });
                    require(entry != std::end(trackCatalog), "Unknown environment course");
                    track = loadTrack(argv[1], model, entry->spline);
                    mirrored = track;
                    mirrorTrack(mirrored);
                    loaded = model;
                    seen.clear();
                    ++courses;
                }
                seen.insert(mesh);
                const auto expected = binding(in);
                for (const auto *scene : {&track, &mirrored}) {
                    const auto &got = scene->terrainEnvironment.at(mesh);
                    require(got.source == expected.source && got.flags == expected.flags &&
                                got.fogFlags == expected.fogFlags && got.colour == expected.colour &&
                                got.fogStart == expected.fogStart && got.farDistance == expected.farDistance,
                            "Decoded environment differs from original fixture");
                }
                environment = {};
                environment.advance(&track.terrainEnvironment.at(mesh));
                environment.tick(0);
                compare(in, environment);
                ++authored;
            } else if (tag == 'R') {
                environment = {};
            } else if (tag == 'S') {
                auto surface = binding(in);
                double dt;
                unsigned present, force;
                in >> dt >> present >> force;
                environment.advance(present ? &surface : nullptr, force);
                environment.tick(dt);
                compare(in, environment);
                ++transitions;
            } else {
                require(tag == 'F', "Unknown environment fixture");
                unsigned enabled;
                float start, far, expectedStart, expectedEnd;
                in >> start >> far >> enabled >> expectedStart >> expectedEnd;
                CourseEnvironment sample;
                sample.flags = 2;
                sample.fogStart = start;
                sample.farDistance = far;
                const auto fog = sample.fog();
                require(fog.enabled == bool(enabled), "Original fog range enable differs");
                if (enabled)
                    require(std::abs(fog.start - expectedStart) < .002f &&
                                std::abs(fog.end - expectedEnd) < .002f, "Original fog range differs");
                ++ranges;
            }
            require(bool(in), "Truncated environment fixture");
        }
        require(courses == 25 && transitions == 240 && ranges == 24 && authored &&
                    seen.size() == track.terrainEnvironment.size(), "Incomplete environment fixture");
        std::cout << "PASS " << authored << " authored environments across " << courses
                  << " courses normal/mirrored, " << transitions << " original transitions, "
                  << ranges << " original fog ranges\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
