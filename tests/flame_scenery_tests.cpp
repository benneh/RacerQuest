#include "flame_scenery.hpp"
#include "physics.hpp"
#include "track_events.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
void require(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "flame_scenery_tests executable assets oracle");
        const auto block = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        auto flame = parseFlameSceneryAsset(block.asset(317, 2, 1), textures);
        require(flame.animations.size() == 1 && !flame.geometry.meshes.empty(), "Missing flame asset");
        std::ifstream input(argv[3]);
        require(bool(input), "Missing flame reference");
        char type;
        unsigned placements = 0, frames = 0;
        while (input >> type) {
            if (type == 'P') {
                Track track;
                TrackTrigger trigger;
                trigger.source = 1;
                trigger.target = 2;
                trigger.type = 211;
                trigger.center = {11, -22, 33};
                trigger.height = 13;
                input >> trigger.direction.x >> trigger.direction.y >> trigger.direction.z;
                unsigned disabled, visual, collision;
                input >> disabled >> visual >> collision;
                const auto actual = originalFlamePlacement(trigger);
                for (float v : actual.m) {
                    float expected;
                    input >> expected;
                    require(std::isfinite(v) && std::abs(v - expected) < .0001f,
                            "Flame placement differs from retail");
                }
                track.triggers[1] = trigger;
                track.triggerInitializationHeads = {1};
                track.nodeFlags[2] = {7, 0x116, 53349};
                TrackEvents events;
                events.prepare(track, 4);
                require(bool(events.disabled.count(1)) == bool(disabled) &&
                            events.flags->visual.at(2) == visual,
                        "Flame initialization visibility differs");
                require(collision == 0x116 && events.flags->collision.empty(),
                        "Flame replacement altered collision");
                ++placements;
            } else {
                require(type == 'A', "Bad flame fixture row");
                double dt;
                unsigned flags, frame;
                float time;
                int key;
                input >> dt >> flags >> time >> key >> frame;
                updateEnergyBinderAnimation(flame, dt);
                const auto &channel = flame.animations.front();
                require(channel.clock.flags == flags && std::abs(channel.clock.time - time) < 1e-6f &&
                            channel.clock.key == key,
                        "Flame clock differs from retail");
                for (auto mesh : channel.meshes)
                    require(flame.geometry.meshes[mesh].texture == int(channel.textureFrames.at(frame)),
                            "Wrong flame texture frame");
                ++frames;
            }
        }
        require(placements == 8 && frames == 9, "Incomplete flame comparisons");
        unsigned unique = 0, instances = 0, courses = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[2], entry.model, entry.spline);
            const auto info = readCourseRaceInfo(argv[1], entry.model, entry.spline);
            auto scene = loadFlameScenery(argv[2], info.planet, track, false);
            if (scene.instances.empty())
                continue;
            ++courses;
            std::set<uint32_t> sources;
            for (const auto &instance : scene.instances)
                sources.insert(instance.source);
            unique += unsigned(sources.size());
            instances += unsigned(scene.instances.size());
            std::cout << "FLAMES model=" << entry.model << " planet=" << info.planet
                      << " instances=" << scene.instances.size() << '\n';
            TrackEvents events;
            events.prepare(track, info.planet);
            for (auto id : sources)
                require(events.disabled.count(id), "Flame volume was not disabled");
            mirrorTrack(track);
            auto mirrored = loadFlameScenery(argv[2], info.planet, track, true);
            require(mirrored.instances.size() == scene.instances.size(), "Mirroring lost flames");
            Mat4 reflection;
            reflection.m[0] = -1;
            for (unsigned i = 0; i < scene.instances.size(); ++i) {
                const auto expected = reflection * scene.instances[i].world * reflection;
                for (unsigned j = 0; j < 16; ++j)
                    require(std::abs(expected.m[j] - mirrored.instances[i].world.m[j]) < .0001f,
                            "Mirrored flame placement inconsistent");
                for (const auto &mesh : scene.asset.geometry.meshes)
                    for (const auto &v : mesh.vertices)
                        require(length(scene.instances[i].world.point(v.p) -
                                       scene.instances[i].world.point(mesh.center)) <=
                                    mesh.radius * scene.instances[i].stretch + .001f,
                                "Flame bounds missed vertex");
            }
        }
        require(unique == 83, "Missing authored flame spawners");
        std::cout << "PASS " << placements << " retail placements, " << frames << " flipbook states; "
                  << unique << " authored flames/" << instances << " attachments on " << courses
                  << " courses; mirrored placement/bounds and collision-preserving replacement\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
