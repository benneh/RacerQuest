// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_cockpit.hpp"
#include "pod_cables.hpp"
#include "pod_view.hpp"
#include "race_field.hpp"
#include "race_voice.hpp"
#include <iostream>
#include <set>
using namespace rq;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool blocks(const Track &part, Vec3 offset, Vec3 from, Vec3 target) {
    const Vec3 delta = target - from;
    from = from - gameToVR(offset);
    for (const auto &mesh : part.meshes) {
        if (mesh.translucent)
            continue;
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            const auto &a = mesh.vertices[mesh.indices[i]], &b = mesh.vertices[mesh.indices[i + 1]],
                       &c = mesh.vertices[mesh.indices[i + 2]];
            const Vec3 e1 = b.p - a.p, e2 = c.p - a.p, h = cross(delta, e2);
            const float det = dot(e1, h);
            if (std::abs(det) < 1e-12f || (det > 0 && !(mesh.visibleFaces & 1)) ||
                (det < 0 && !(mesh.visibleFaces & 2)))
                continue;
            const Vec3 s = from - a.p, q = cross(s, e1);
            const float u = dot(s, h) / det, v = dot(delta, q) / det, t = dot(e2, q) / det;
            if (u < 0 || v < 0 || u + v > 1 || t <= .0001f || t >= .9999f)
                continue;
            float alpha = (a.color[3] * (1 - u - v) + b.color[3] * u + c.color[3] * v) / 255.f;
            if (mesh.texture >= 0) {
                const auto &texture = part.textures.at(mesh.texture);
                float tu = a.u * (1 - u - v) + b.u * u + c.u * v, tv = a.v * (1 - u - v) + b.v * u + c.v * v;
                int x = std::min(texture.width - 1, int((tu - std::floor(tu)) * texture.width));
                int y = std::min(texture.height - 1, int((tv - std::floor(tv)) * texture.height));
                alpha *= texture.rgba[(y * texture.width + x) * 4 + 3] / 255.f;
            }
            if (alpha >= .3f)
                return true;
        }
    }
    return false;
}
} // namespace
int main(int argc, char **argv) {
    try {
        require(argc == 4, "player_selection_tests executable assets voice-fixture");
        const auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        auto track = loadTrack(argv[2]);
        CollisionWorld collision(track.collision);
        auto route = std::make_shared<TrackRoute>(track.route, collision);
        auto voices = loadRaceVoiceAssets(argv[1], argv[3]);
        const auto course = readCourseRaceInfo(argv[1], 115, 74);
        std::array<int, 16> playing;
        playing.fill(-1);
        unsigned sightLines = 0;
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[1], pilot);
            auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            auto pod = parsePodModel(model, textures);
            auto cables = preparePlayerPodCables(argv[1], pilot, pod);
            const auto neutralCables = cables.meshes;
            require(cables.enabled == (pilot != 14), "Incorrect cable visibility");
            for (float turn : {-120.f, 120.f, 0.f}) {
                cables.update(turn);
                for (unsigned c = 0; c < 4; ++c) {
                    const auto &mesh = cables.meshes[c];
                    const unsigned expected = pilot == 14 ? 0 : c < 2 ? 144 : pilot == 19 ? 186 : 0;
                    require(mesh.indices.size() == expected, "Incorrect player cable topology");
                    for (auto index : mesh.indices)
                        require(index < mesh.vertices.size(), "Invalid cable index");
                    for (const auto &v : mesh.vertices)
                        require(std::isfinite(length(v.p)), "Invalid cable position");
                    if (c < 2 && cables.enabled) {
                        require(length(mesh.vertices.front().p - neutralCables[c].vertices.front().p) == 0 &&
                                    length(mesh.vertices.back().p - neutralCables[c].vertices.back().p) == 0,
                                "Cable bend detached an endpoint");
                        if (turn == 0)
                            for (unsigned v = 0; v < mesh.vertices.size(); ++v)
                                require(length(mesh.vertices[v].p - neutralCables[c].vertices[v].p) == 0,
                                        "Cable did not return to neutral bend");
                    }
                }
                require(cables.update(turn) == std::array<bool, 2>{false, false},
                        "Unchanged cable needlessly rebuilt");
            }
            const size_t oldTriangles = pod.cockpit.triangles;
            auto panel = preparePlayerCockpit(pod, pilot);
            require(std::isfinite(length(pod.seatedEye)) && length(pod.seatedEye) < 10,
                    "Invalid selected seat");
            require(pilot == 6 ? pod.cockpit.triangles == oldTriangles : pod.cockpit.triangles < oldTriangles,
                    "Pilot removal damaged cockpit geometry");
            for (const auto &mesh : pod.cockpit.meshes)
                require(!mesh.pilotPart, "Pilot clips the VR view");
            if (pilot == 0) {
                const auto legacy = parsePodModel(model, textures, true);
                require(length(pod.seatedEye - legacy.seatedEye) < 1e-6f && pod.seatLift == .4f &&
                            pod.cockpit.triangles == legacy.cockpit.triangles,
                        "Accepted Anakin seat changed");
            }
            const auto offsets = readPodAssemblyOffsets(argv[1], pilot);
            const Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit,
                                    &pod.rightSecondaryEngine, &pod.leftSecondaryEngine};
            unsigned blocked = 0;
            for (float ipd : {-.064f, .064f}) {
                const Vec3 eye = gameToVR(offsets[2] + pod.seatedEye + Vec3{ipd, 0, pod.seatLift});
                for (size_t i = 0; i < panel.indices.size(); i += 3) {
                    const Vec3 a = panel.vertices[panel.indices[i]].p,
                               b = panel.vertices[panel.indices[i + 1]].p,
                               c = panel.vertices[panel.indices[i + 2]].p;
                    for (auto weights : {Vec3{.6f, .2f, .2f}, Vec3{.2f, .6f, .2f}, Vec3{.2f, .2f, .6f}}) {
                        const Vec3 target =
                            a * weights.x + b * weights.y + c * weights.z + gameToVR(offsets[2]);
                        bool hidden = false;
                        for (unsigned p = 0; p < 5; ++p)
                            hidden |= blocks(*parts[p], offsets[p], eye, target);
                        blocked += hidden;
                        ++sightLines;
                    }
                }
            }
            if (blocked)
                std::cerr << "pilot=" << pilot << " blocked dashboard samples=" << blocked << '\n';
            require(blocked == 0, "Selected pod obscures dashboard");
            RaceFieldConfig config;
            config.pilot = pilot;
            RaceField field(argv[1], route, course, config);
            require(field.size() == 12 && field.localIndex() >= 0, "Selected racer missing from field");
            require(field.roster()[field.localIndex()].pilot == int(pilot), "Wrong local racer");
            std::set<int> roster;
            for (const auto &racer : field.roster())
                require(roster.insert(racer.pilot).second, "Duplicate roster pilot");
            require(field.reset(TrackQueries(collision)), "Selected racer grid placement failed");
            require(field.localVehicle()->maximumSpeed() == readPodStats(argv[1], pilot).maxSpeed,
                    "Selected pilot uses another racer's handling");
            DrivingInput controls;
            controls.throttle = 1;
            for (unsigned tick = 0; tick < 720; ++tick)
                require(field.step(TrackQueries(collision), controls, 1. / 120),
                        "Selected field simulation failed");
            require(!field.localVehicle()->race().countdown(), "Selected racer stuck at countdown");
            RaceVoiceController voice(voices);
            OriginalRandom random;
            auto request = voice.speak(pilot, {9, 9, 9, 9, 9}, random, {}, playing);
            require(request.sound == voices->catalog.resolve(1, pilot, 9), "Wrong selected-pilot reaction");
            voice.reset();
            uint32_t flags = 0;
            const auto cue = originalFinishVoice(1, pilot, 60, 60, flags);
            request = voice.playCue(cue, playing);
            require(request.sound == voices->catalog.resolve(1, pilot, 15),
                    "Wrong selected-pilot finish voice");
            std::cout << "PASS pilot=" << pilot << ' ' << readPodName(argv[1], pilot)
                      << " seat/dashboard/12-racer start/handling/reaction/finish\n";
        }
        std::cout << "PASS all 23 player selections; " << sightLines << " stereo instrument sightlines\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
