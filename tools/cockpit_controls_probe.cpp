// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_cockpit.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include <iostream>
#include <cstring>
using namespace rq;
int main(int argc, char **argv) {
    try {
        const std::string mode = argc == 4 ? argv[3] : "articulated";
        if (argc < 3 || argc > 4 ||
            (mode != "articulated" && mode != "all" && mode != "original" && mode != "grips"))
            throw std::runtime_error("cockpit_controls_probe executable assets [all|original|grips]");
        const bool all = mode != "articulated";
        const auto models = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[2]) + "/out_textureblock.bin");
        for (unsigned pilot = 0; pilot < 23; ++pilot) {
            const auto ids = readPodModelIds(argv[1], pilot);
            auto pod = parsePodModel(mergeAlternateModel(models.asset(ids.detailed, 2, 1),
                models.asset(ids.alternate, 2, 1), models.asset(ids.alternate, 2, 0)), textures);
            preparePlayerCockpit(pod, pilot);
            const auto assembly = readPodAssemblyOffsets(argv[1], pilot);
            const auto visual = readPodVisualOffsets(argv[1], pilot);
            const Vec3 seat = visual.cockpit + pod.seatedEye + Vec3{0, 0, pod.seatLift};
            if (mode == "grips") {
                std::array<Vec3,2> anchors{};
                const bool fitted = cockpitHandholds(pod,pilot,anchors);
                std::cout << "GRIPS " << pilot << " fitted " << fitted << '\n';
                // Teemto's visually identified terminal bars are deliberately
                // diagnostic only: they must pass seated reach before activation.
                if (pilot == 1) {
                    const auto &mesh = pod.cockpit.meshes.at(16);
                    if (mesh.vertices.size()!=38 || mesh.indices.size()!=48)
                        throw std::runtime_error("Unknown Teemto control geometry");
                    for (unsigned side=0;side<2;++side) {
                        Vec3 lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
                        unsigned count=0;
                        for (const auto &vertex:mesh.vertices) {
                            const Vec3 p=vrToGame(vertex.p);
                            if ((p.x>0)!=bool(side) || p.y>.36f) continue;
                            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                            ++count;
                        }
                        if(count<6)throw std::runtime_error("Missing Teemto terminal face");
                        anchors[side]=(lo+hi)*.5f;
                    }
                }
                if(fitted || pilot==1)
                    for (unsigned side=0;side<2;++side) {
                        const Vec3 relative=gameToVR(anchors[side]+assembly[2]-seat)*drivingRenderScale;
                        std::cout << "TARGET " << pilot << ' ' << side << ' ' << relative.x << ' '
                                  << relative.y << ' ' << relative.z << ' ' << length(relative) << '\n';
                    }
                continue;
            }
            if (mode == "original") pod.cockpit = std::move(pod.reflectionCockpit);
            std::vector<Mat4> transforms;
            PodSteeringState steering;
            PodSteeringInput input;
            input.pilot = pilot;
            evaluatePodSteeringNodes(pod.cockpit.transformNodes, updateOriginalPodSteering(steering,input,0), transforms);
            std::cout << "PILOT " << pilot << " eye " << pod.seatedEye.x << " "
                      << pod.seatedEye.y << " " << pod.seatedEye.z << " lift " << pod.seatLift
                      << " assembly " << assembly[2].x << " " << assembly[2].y << " " << assembly[2].z
                      << " visual " << visual.cockpit.x << " " << visual.cockpit.y << " "
                      << visual.cockpit.z << "\n";
            unsigned meshIndex = 0;
            for (const auto &mesh : pod.cockpit.meshes) {
                const unsigned index = meshIndex++;
                int header = -1;
                for (int node = mesh.transformNode; node >= 0; node = pod.cockpit.transformNodes.at(node).parent) {
                    const int h = pod.cockpit.transformNodes.at(node).header;
                    if (h >= 46 && h <= 58) { header = h; break; }
                }
                if (header < 0 && !all) continue;
                uint32_t uvHash=2166136261u, textureHash=2166136261u;
                auto hashWord=[&](uint32_t word) {
                    for (unsigned i=0;i<4;++i) { uvHash=(uvHash ^ (word&255))*16777619u; word>>=8; }
                };
                for (const auto &vertex:mesh.vertices) {
                    uint32_t u,v;
                    std::memcpy(&u,&vertex.u,4); std::memcpy(&v,&vertex.v,4);
                    hashWord(u); hashWord(v);
                }
                if (mesh.texture>=0)
                    for (auto byte:pod.cockpit.textures.at(mesh.texture).rgba)
                        textureHash=(textureHash ^ byte)*16777619u;
                std::cout<<"MESH "<<index<<" vertices "<<mesh.vertices.size()<<" indices "<<mesh.indices.size()
                         <<" uv_hash "<<uvHash<<" texture_hash "<<textureHash
                         <<" pilot_part "<<mesh.pilotPart<<" source_node "<<mesh.sourceNode<<"\n";
                Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                for (const auto &vertex : mesh.vertices) {
                    const auto p = vrToGame(podSteeringMeshTransform(mesh.transformNode, mesh.inverseBind,
                                                                     transforms).point(vertex.p));
                    lo = {std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                    hi = {std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                }
                // These are articulated cockpit groups, not necessarily hand controls.
                // For example, exterior flaps must not become VR grab targets.
                std::cout << "ARTICULATED " << header << " triangles " << mesh.indices.size()/3
                          << " bounds " << lo.x << " " << lo.y << " " << lo.z << " "
                          << hi.x << " " << hi.y << " " << hi.z << "\n";
                const auto relative = gameToVR((lo + hi) * .5f + assembly[2] - seat) * drivingRenderScale;
                std::cout << "SEAT_METRES " << relative.x << " " << relative.y << " " << relative.z << "\n";
            }
        }
    } catch (const std::exception &e) { std::cerr << e.what() << "\n"; return 1; }
}
