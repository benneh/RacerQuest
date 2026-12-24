// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cockpit_alignment.hpp"
#include "player_cockpit.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include <iostream>
#include <sstream>
using namespace rq;
static void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
int main(int argc, char **argv) {
    try {
        require(argc==3,"cockpit_alignment_tests executable assets");
        const auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        const auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        unsigned checks=0,placements=0,animatedPlacements=0;
        for (unsigned pilot : {0u,2u,3u,5u,8u,11u,13u,16u}) {
        const auto ids=readPodModelIds(argv[1],pilot);
        auto pod=parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),
            models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)),textures);
        preparePlayerCockpit(pod,pilot);
        std::array<Vec3,2> anchors;
        require(cockpitHandholds(pod,pilot,anchors),"Supported handholds not found");
        // The guides use the cockpit part transform, not animated leaf transforms.
        // Check the selected original surfaces against the actual steering/brake
        // animation so a static guide cannot silently detach from a moving handle.
        for (float turn : {-20.f,0.f,20.f})
          for (bool braking : {false,true}) {
            PodSteeringState steering;
            PodSteeringInput input;
            input.pilot=pilot; input.turnRate=turn; input.speed=500;
            input.flags0=braking?0x200:0;
            PodSteeringPose pose;
            std::vector<Mat4> transforms;
            for (unsigned tick=0;tick<120;++tick)
                mergePodSteeringPose(pose,updateOriginalPodSteering(steering,input,1./120));
            evaluatePodSteeringNodes(pod.cockpit.transformNodes,pose,transforms);
            for (unsigned side=0;side<2;++side) {
                const unsigned index=pilot==2?16+side:pilot==3?30:pilot==5?side*6:
                    pilot==8?side:pilot==13?10+side:pilot==16?11:13;
                const auto &mesh=pod.cockpit.meshes.at(index);
                const auto transform=podSteeringMeshTransform(mesh.transformNode,mesh.inverseBind,transforms);
                for (const auto &v:mesh.vertices)
                    require(length(transform.point(v.p)-v.p)<.0001f,
                            "Static handhold guide would detach from animated control surface");
                ++animatedPlacements;
            }
          }
        const auto assembly=readPodAssemblyOffsets(argv[1],pilot);
        const auto visual=readPodVisualOffsets(argv[1],pilot);
        std::array<Vec3,2> targets;
        for (unsigned i=0;i<2;++i) {
            targets[i]=gameToVR(assembly[2]+anchors[i]-visual.cockpit-pod.seatedEye-
                               Vec3{0,0,pod.seatLift})*drivingRenderScale;
            require(targets[i].z<0 && targets[i].y<0 && length(targets[i])<.6f,
                    "Handhold outside reachable forward seated region");
        }
        for (float heading:{-3.f,-1.f,0.f,1.f,3.f})
            for (float yaw:{-20.f,0.f,8.f,20.f})
                for (float scale:{.75f,1.f,1.25f})
                    for (float height:{-.1f,0.f,.1f})
                      for (float pitch:{0.f,-1.22f}) {
                        Mat4 tilt;
                        tilt.m[5]=tilt.m[10]=std::cos(pitch);
                        tilt.m[6]=std::sin(pitch); tilt.m[9]=-std::sin(pitch);
                        Mat4 head=Mat4::translation({1,1.3f,-2})*Mat4::yaw(heading)*tilt;
                        Vec3 shift{.04f,-.03f,-.12f};
                        Mat4 origin=seatedTrackingOrigin(head,yaw)*Mat4::translation(shift);
                        Mat4 left=origin*Mat4::translation((targets[0]-Vec3{0,height,0})*scale);
                        Mat4 right=origin*Mat4::translation((targets[1]-Vec3{0,height,0})*scale);
                        CockpitGripSolution result;
                        require(solveCockpitGripAlignment(head,left,right,targets,scale,height,result),
                                "Valid physical grip fit rejected");
                        require(std::abs(result.yawDegrees-yaw)<.001f &&
                                length(result.originShift-shift)<.00001f,"Incorrect calibrated origin");
                        SeatGripAlignment capture;
                        capture.begin();
                        float capturedYaw=0;
                        bool complete=false;
                        for (unsigned frame=0;frame<61 && !complete;++frame)
                            complete=capture.observe(head,left,right,true,true,1.0/72,
                                                     capturedYaw,.15f,.1f);
                        const auto targetAxis=targets[1]-targets[0];
                        const float targetYaw=std::atan2(-targetAxis.z,targetAxis.x)*57.2957795f;
                        require(complete && std::abs(capturedYaw-targetYaw-yaw)<.001f,
                                "Cockpit capture rejected valid hand spacing or changed yaw");
                        const CockpitSeatCalibration seat{true,result};
                        const auto captured=cockpitTrackingOrigin(head,-29,seat);
                        const auto a=inverseRigid(captured).point((head*Mat4::translation({-.032f,0,0})).point({}));
                        const auto b=inverseRigid(captured).point((head*Mat4::translation({.032f,0,0})).point({}));
                        require(std::abs(length(b-a)-.064f)<.00001f,"Calibration changed stereo separation");
                        const Mat4 recentered=Mat4::translation({-3,.7f,4})*head;
                        const auto after=cockpitTrackingOrigin(recentered,0,seat);
                        require(length(inverseRigid(captured).point(head.point({}))-
                                       inverseRigid(after).point(recentered.point({})))<.00001f,
                                "Physical recenter lost cockpit-relative eye position");
                        require(!solveCockpitGripAlignment(head,right,left,targets,scale,height,result),
                                "Swapped hands accepted");
                        ++checks;
                    }
        CockpitGripSolution result;
        Mat4 head;
        Mat4 left=Mat4::translation({-.35f,-.3f,-.35f}),right=Mat4::translation({.35f,-.3f,-.35f});
        require(!solveCockpitGripAlignment(head,left,right,targets,1,0,result),
                "Excess hand spacing accepted by stretching world");
        require(!solveCockpitGripAlignment(head,left,right,targets,0,0,result),"Invalid world scale");
        require(!cockpitHandholds(pod,1,anchors),"Unknown pilot inherited Anakin handholds");
        for (float rotation:{-.5f,0.f,.5f})
          for (float viewYaw:{-2.f,0.f,2.f})
            for (float scale:{.75f,1.f,1.25f})
              for (float height:{-.1f,0.f,.1f}) {
                Mat4 part=Mat4::translation({20,40,10})*Mat4::yaw(rotation);
                Vec3 viewPosition=gameToVR({20,40,12});
                auto target=cockpitGripTargets(part,anchors,viewPosition,viewYaw);
                Mat4 origin=Mat4::translation({1,1.5f,-2})*Mat4::yaw(.3f);
                for (unsigned hand=0;hand<2;++hand) {
                    Mat4 guide=cockpitGripGuidePose(origin,target[hand],scale,height);
                    Vec3 physical=inverseRigid(origin).point(guide.point({}));
                    Vec3 rendered=viewPosition*drivingRenderScale+Vec3{0,height,0}+
                                  Mat4::yaw(viewYaw).point(physical*(1.f/scale));
                    require(length(rendered-gameToVR(part.point(anchors[hand]))*drivingRenderScale)<.0001f,
                            "Guide not attached to rendered cockpit handhold");
                    ++placements;
                }
              }
        for(auto p:targets) std::cout<<"HANDHOLD_METRES "<<pilot<<" "<<p.x<<" "<<p.y<<" "<<p.z<<"\n";
        }
        std::array<CockpitSeatCalibration,23> saved{},loaded{};
        saved[0]={true,{8,{.04f,-.03f,-.12f}}};
        saved[22]={true,{-4,{0,.1f,0}}};
        std::stringstream settings;
        saveCockpitSeats(settings,saved);
        loadCockpitSeats(settings,loaded);
        require(loaded[0].active && loaded[22].active && !loaded[1].active &&
                loaded[0].fit.yawDegrees==8 && loaded[22].fit.originShift.y==.1f,
                "Per-pilot settings did not round trip");
        std::istringstream missing("");
        std::array<CockpitSeatCalibration,23> legacy{};
        loadCockpitSeats(missing,legacy);
        require(!legacy[0].active,"Legacy file activated cockpit fitting");
        std::istringstream truncated("cockpit_seats_v1 1 4 0 0 .1");
        loadCockpitSeats(truncated,legacy);
        require(!legacy[0].active,"Partial block modified settings");
        std::istringstream corrupt("cockpit_seats_v1 1 4 0 0 7");
        loadCockpitSeats(corrupt,legacy);
        require(!legacy[0].active,"Out-of-range calibration accepted");
        std::cout<<"PASS "<<checks<<" head headings/look-down/yaw/scale/height fits; eight authored cockpit handhold pairs; "
                   "stereo/recenter preserved; per-pilot persistence and invalid-block rejection; "
                   "swapped hands, excessive span and unsupported profiles rejected\n";
        std::cout<<"PASS "<<placements<<" marker placements across cockpit/view rotations, scale and height\n";
        std::cout<<"PASS "<<animatedPlacements<<" authored surfaces remain fixed through steering/brake animation\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<"\n";return 1;}
}
