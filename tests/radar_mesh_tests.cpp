// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar_art.hpp"
#include "player_pod_motion.hpp"
#include "player_cockpit.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==3,"radar_mesh_tests executable assets");unsigned checks=0;
    for(unsigned pilot=0;pilot<23;++pilot){
        auto pod=loadPodModel(argv[2],readPodModelIds(argv[1],pilot).detailed);preparePlayerCockpit(pod,pilot);
        auto motion=preparePlayerPodMotion(argv[1],pilot,pod);
        const auto mesh=radarCockpitMesh(pod.seatedEye+motion.layout.cockpitOffset-motion.restOffsets[2],pod.seatLift);
        require(mesh.vertices.size()==4&&mesh.indices.size()==6&&mesh.translucent,"Invalid radar display mesh");
        require(std::abs(length(mesh.vertices[1].p-mesh.vertices[0].p)*50-.36f)<.0001f,"Radar physical width changed");
        Vec3 center;for(const auto &v:mesh.vertices)center=center+vrToGame(v.p)*.25f;
        for(int pose=0;pose<2;++pose){
            PodPoseInput sample;if(pose){const Vec3 right{.8f,-.6f,0},forward{.6f,.8f,0},up{0,0,1},position{1200,400,50};const Vec3 axes[]{right,forward,up,position};for(unsigned c=0;c<4;++c){sample.body.m[c*4]=axes[c].x;sample.body.m[c*4+1]=axes[c].y;sample.body.m[c*4+2]=axes[c].z;}}
            motion.reset(sample);
            for(bool stable:{false,true}){
                motion.present(sample.body,stable);
                // Independent accepted player-view function supplies the reference eye.
                const auto view=playerPodView(motion,gameTransformToVR(sample.body),pod.seatedEye,pod.seatLift,stable);
                const auto &part=motion.parts[2];const Vec3 delta{-.85f,1.4f,.25f};
                const auto expected=gameToVR(part.point(delta)-part.point({}));
                const auto actual=gameToVR(part.point(center))-view.position;
                require(length(actual-expected)<.00003f,"Radar anchor does not match accepted seated-view origin");++checks;
            }
        }
    }
    std::cout<<"PASS "<<checks<<" radar/accepted-eye anchor checks across23pilots,two world poses,stable/animated seats;36cm panel width. Geometry only,not occlusion/FOV/comfort\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
