#include "mirror_track.hpp"
#include "tracks.hpp"
#include "track_events.hpp"
#include "collision.hpp"
#include <fstream>
#include <iostream>
#include <map>
#include <set>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("track_trigger_tests oracle.txt data-directory");
        std::ifstream input(argv[1]);
        if (!input)
            throw std::runtime_error("Missing trigger reference");
        TrackTrigger trigger;
        unsigned cases = 0;
        while (input >> trigger.center.x) {
            input >> trigger.center.y >> trigger.center.z >> trigger.direction.x >> trigger.direction.y >>
                trigger.direction.z >> trigger.width >> trigger.height >> trigger.type >> trigger.flags;
            float speed;
            bool local, available, eligible, fired;
            unsigned lap;
            Vec3 current, previous;
            input >> speed >> local >> lap >> available >> current.x >> current.y >> current.z >>
                previous.x >> previous.y >> previous.z >> eligible >> fired;
            if (!input)
                throw std::runtime_error("Truncated trigger reference");
            const bool gate = triggerEligible(trigger, speed, local, lap);
            if (gate != eligible ||
                (gate && available && triggerInRange(trigger, current, previous)) != fired)
                throw std::runtime_error("Retail trigger mismatch row=" + std::to_string(cases));
            ++cases;
        }
        if (cases != 384)
            throw std::runtime_error("Incomplete trigger reference");
        {
            // One event removes an ancestor shared by a visible mesh and a wall.
            // A second race shares immutable paths but must keep its own state.
            Track course;
            course.nodeFlags[12] = {7, 0x112};
            auto path = std::make_shared<CollisionPath>(CollisionPath{0x112, {}, 12});
            auto visual = std::make_shared<CollisionPath>(CollisionPath{7, {}, 12});
            TrackTrigger removal;
            removal.source = 1;
            removal.target = 12;
            removal.type = 103;
            removal.direction = {1, 0, 0};
            removal.width = removal.height = 20;
            course.triggers[1] = removal;
            course.meshTriggerHeads[77] = 1;
            CollisionTriangle wall{gameToVR({10, -100, -100}), gameToVR({10, 100, -100}),
                                   gameToVR({10, 0, 100}), 0, 3, 0, 77};
            wall.collisionPath = path;
            CollisionWorld world({wall}, 0x12);
            TrackEvents events, otherRace;
            world.setSceneFlags(events.flags);
            auto hits = [&] { return world.raycastGame({0, 0, 5}, {1, 0, 0}, 20).hit; };
            if (!hits())
                throw std::runtime_error("Missing initial event wall");
            events.process(course, 77, {40, 0, 0}, {}, 200, true, 0);
            if (!hits() || !events.disabled.empty())
                throw std::runtime_error("Out-of-range event fired");
            events.process(course, 77, {}, {}, 200, true, 0);
            if (hits() || visibleAfterTrackEvents(visual, *events.flags) ||
                !visibleAfterTrackEvents(visual, *otherRace.flags) ||
                events.flags->visual.at(12) != 4 || events.flags->collision.at(12) != 0x110)
                throw std::runtime_error("Removal flags/render/collision state diverged");
            Vec3 sphere{9, 0, 5};
            TrackQueries(world).scrapeMove(sphere, sphere, 3, {0, 0, 1}, 0);
            if (sphere.x != 9 || !world.raycastGame({0, 0, 5}, {1, 0, 0}, 20, false, 77).hit)
                throw std::runtime_error("Event sphere or original cached-mesh semantics changed");
            events.flags->visual.clear();
            events.process(course, 77, {}, {}, 200, true, 0);
            if (!events.flags->visual.empty())
                throw std::runtime_error("Disabled one-shot event repeated");
            events.reset();
            if (!hits() || !visibleAfterTrackEvents(visual, *events.flags))
                throw std::runtime_error("Race reset failed to restore obstacle");
        }
        unsigned descriptions = 0, surfaces = 0;
        std::map<unsigned, unsigned> types, flags;
        for (const auto &course : trackCatalog) {
            auto track = loadTrack(argv[2], course.model, course.spline);
            if (course.model == 115) {
                const auto model = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin").asset(115, 2, 1);
                const auto texture = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
                const auto spline =
                    Bytes::read(std::string(argv[2]) + "/out_splineblock.bin").asset(74, 1, 0);
                const auto source = track.triggers.begin()->first;
                for (unsigned mutation = 0; mutation < 3; ++mutation) {
                    auto broken = model;
                    const size_t at = source + (mutation == 2 ? 0 : 40);
                    const uint32_t value = mutation == 0 ? source : mutation == 1 ? 0xfffffff0u : 0x7fc00000u;
                    for (unsigned byte = 0; byte < 4; ++byte)
                        broken.data.at(at + byte) = uint8_t(value >> (24 - byte * 8));
                    bool rejected = false;
                    try {
                        parseTrack(broken, texture, spline);
                    } catch (const std::runtime_error &) {
                        rejected = true;
                    }
                    if (!rejected)
                        throw std::runtime_error("Malformed trigger list accepted");
                }
            }
            descriptions += unsigned(track.triggers.size());
            surfaces += unsigned(track.meshTriggerHeads.size());
            for (const auto &[mesh, head] : track.meshTriggerHeads) {
                std::set<uint32_t> visited;
                for (auto at = head; at; at = track.triggers.at(at).next)
                    if (!visited.insert(at).second)
                        throw std::runtime_error("Cyclic decoded triggers");
            }
            for (const auto &[source, value] : track.triggers) {
                if (value.type == 103 && !track.nodeFlags.count(value.target))
                    throw std::runtime_error("Missing authored removal target");
                ++types[value.type];
                ++flags[value.flags];
            }
            auto mirrored = track;
            mirrorTrack(mirrored);
            for (const auto &[source, value] : track.triggers) {
                const auto &mirror = mirrored.triggers.at(source);
                if (length(reflectTrack(value.center) - mirror.center) > 1e-6f ||
                    length(reflectTrack(value.direction) - mirror.direction) > 1e-6f ||
                    mirror.target != value.target || mirror.next != value.next || mirror.flags != value.flags)
                    throw std::runtime_error("Mirrored trigger data changed");
            }
            for (const auto &[source, value] : track.triggers) {
                if (value.type != 103)
                    continue;
                for (Track *course : {&track, &mirrored}) {
                    TrackEvents events;
                    const auto &trigger = course->triggers.at(source);
                    for (const auto &[mesh, head] : course->meshTriggerHeads)
                        events.process(*course, mesh, trigger.center, trigger.center, 200, true, 0);
                    if (!events.disabled.count(source))
                        throw std::runtime_error("Authored removal event failed through surface binding");
                    unsigned hidden = 0;
                    for (const auto &mesh : course->meshes) {
                        bool targetAncestor = false;
                        for (auto p = mesh.visualPath.get(); p; p = p->parent.get())
                            targetAncestor |= p->source == trigger.target;
                        if (targetAncestor) {
                            if (visibleAfterTrackEvents(mesh.visualPath, *events.flags))
                                throw std::runtime_error("Authored event failed to hide target descendant");
                            ++hidden;
                        }
                    }
                    if (!hidden)
                        throw std::runtime_error("Authored removal target has no visual descendants");
                    events.reset();
                    for (const auto &mesh : course->meshes)
                        if (!visibleAfterTrackEvents(mesh.visualPath, *events.flags))
                            throw std::runtime_error("Authored event reset left hidden scenery");
                }
            }
            std::cout << "COURSE " << course.model << " triggers=" << track.triggers.size()
                      << " surfaces=" << track.meshTriggerHeads.size() << '\n';
        }
        std::cout << "TYPES";
        for (auto [type, count] : types)
            std::cout << ' ' << type << ':' << count;
        std::cout << "\nFLAGS";
        for (auto [flag, count] : flags)
            std::cout << ' ' << flag << ':' << count;
        std::cout << "\nPASS " << cases << " retail trigger comparisons, " << descriptions
                  << " authored descriptions, " << surfaces << " surface bindings, all25 courses mirrored\n";
        std::cout << "PASS cyclic/out-of-range/nonfinite trigger rejection\n";
        std::cout << "PASS removal event: visibility, ray/sphere collision, one-shot, reset, race isolation; "
                     "all 3 authored targets and their mirrors\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
