// SPDX-License-Identifier: AGPL-3.0-or-later
// Development survey only: candidates require visual review before authoring.
#include "player_cockpit.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include <iostream>
#include <set>
using namespace rq;
static bool hit(Vec3 origin,Vec3 ray,Vec3 a,Vec3 b,Vec3 c,float limit) {
    const Vec3 e=b-a,f=c-a,p=cross(ray,f);
    const float det=dot(e,p);
    if(std::abs(det)<1e-8f)return false;
    const Vec3 delta=origin-a,q=cross(delta,e);
    const float u=dot(delta,p)/det,v=dot(ray,q)/det,t=dot(f,q)/det;
    return u>=-.00001f && v>=-.00001f && u+v<=1.00001f && t>0 && t<limit-.001f;
}
struct Candidate {unsigned mesh,a,b; bool up,midpoint; float score,width; Vec3 left,right;};
int main(int argc,char **argv) {
    try {
        if(argc!=3 && !(argc==4 && std::string(argv[3])=="wide"))
            throw std::runtime_error("dashboard_mount_probe executable assets [wide]");
        const bool wide=argc==4;
        const auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        const auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        const float metresPerGameUnit=length(gameToVR({1,0,0}))*drivingRenderScale;
        for(unsigned pilot=0;pilot<23;++pilot) {
            const auto ids=readPodModelIds(argv[1],pilot);
            auto pod=parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),
                models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)),textures);
            preparePlayerCockpit(pod,pilot);
            const Vec3 eye=pod.seatedEye+Vec3{0,0,pod.seatLift};
            std::vector<bool> stable(pod.cockpit.meshes.size(),true);
            for(float turn:{-20.f,0.f,20.f})for(bool brake:{false,true}) {
                PodSteeringState state;PodSteeringPose pose;PodSteeringInput input;
                input.pilot=pilot;input.turnRate=turn;input.flags0=brake?0x200:0;input.speed=500;
                for(unsigned tick=0;tick<120;++tick)
                    mergePodSteeringPose(pose,updateOriginalPodSteering(state,input,1./120));
                std::vector<Mat4> transforms;
                evaluatePodSteeringNodes(pod.cockpit.transformNodes,pose,transforms);
                for(size_t m=0;m<stable.size();++m) {
                    const auto &mesh=pod.cockpit.meshes[m];
                    const auto transform=podSteeringMeshTransform(mesh.transformNode,mesh.inverseBind,transforms);
                    for(const auto &v:mesh.vertices)
                        if(length(transform.point(v.p)-v.p)>.0001f)stable[m]=false;
                }
            }
            std::vector<Candidate> found;
            unsigned horizontal=0,sized=0,near=0,facingRejected=0,blocked=0;
            for(unsigned m=0;m<stable.size();++m) {
                const auto &mesh=pod.cockpit.meshes[m];
                if(!stable[m] || (mesh.translucent && !(wide && pilot==6)))continue;
                std::set<std::pair<unsigned,unsigned>> seen;
                for(size_t t=0;t<mesh.indices.size();t+=3)for(unsigned e=0;e<3;++e) {
                    unsigned ai=mesh.indices[t+e],bi=mesh.indices[t+(e+1)%3];
                    if(!seen.emplace(std::min(ai,bi),std::max(ai,bi)).second)continue;
                    Vec3 a=vrToGame(mesh.vertices[ai].p),b=vrToGame(mesh.vertices[bi].p);
                    if(a.x>b.x){std::swap(a,b);std::swap(ai,bi);}
                    if(b.x-a.x<.12f || std::abs(a.y-b.y)>(wide?.15f:.03f) ||
                       std::abs(a.z-b.z)>(wide?.15f:.03f))continue;
                    ++horizontal;
                    Vec3 normal=normalize(cross(vrToGame(mesh.vertices[mesh.indices[t+1]].p)-
                        vrToGame(mesh.vertices[mesh.indices[t]].p),
                        vrToGame(mesh.vertices[mesh.indices[t+2]].p)-
                        vrToGame(mesh.vertices[mesh.indices[t]].p)));
                    if(!std::isfinite(normal.z))continue;
                    if(dot(normal,eye-(a+b)*.5f)<0)normal=normal*-1.f;
                    for(unsigned centering=0;centering<(wide?2u:1u);++centering) {
                    const float centreX=centering?(a.x+b.x)*.5f:eye.x;
                    const float width=std::min(.5f,2.f*std::min(centreX-a.x,b.x-centreX)*.92f);
                    if(width<.12f)continue;
                    ++sized;
                    const auto at=[&](float x){return a+(b-a)*((x-a.x)/(b.x-a.x))+normal*.004f;};
                    const Vec3 left=at(centreX-width*.5f),right=at(centreX+width*.5f);
                    const Vec3 down=Vec3{0,-.8f,-.6f}*(width*.5f);
                    for(bool up:{false,true}) {
                    const std::array<Vec3,4> corners=up?
                        std::array<Vec3,4>{left,right,right-down,left-down}:
                        std::array<Vec3,4>{left+down,right+down,right,left};
                    const Vec3 centre=(corners[0]+corners[2])*.5f;
                    const Vec3 delta=centre-eye;
                    if(std::abs(delta.x)>.5f || delta.y<.12f || delta.y>1.5f || delta.z>-.1f ||
                        delta.z<(wide?-2.2f:-1.6f) || length(delta)*metresPerGameUnit>(wide?1.f:.7f) ||
                        2.f*std::atan(width*.5f/length(delta))<.21f)continue;
                    ++near;
                    const Vec3 face=normalize(cross(corners[1]-corners[0],corners[2]-corners[0]));
                    bool visible=true;
                    for(float height:{-.2f,0.f,.2f})for(float stereo:{-.032f,.032f}) {
                        const Vec3 origin=eye+Vec3{stereo/metresPerGameUnit,0,height/metresPerGameUnit};
                        for(unsigned p=0;p<45 && visible;++p) {
                            const float u=float(p%9)/8.f,v=float(p/9)/4.f;
                            const Vec3 target=(corners[0]*(1-u)+corners[1]*u)*(1-v)+
                                (corners[3]*(1-u)+corners[2]*u)*v;
                            const float range=length(target-origin);
                            const Vec3 ray=(target-origin)*(1.f/range);
                            if(ray.y<=0 || ray.z>=0 || dot(face,ray*-1.f)<.25f){++facingRejected;visible=false;break;}
                            for(const auto &other:pod.cockpit.meshes) {
                                for(size_t i=0;i<other.indices.size();i+=3)
                                    if(hit(origin,ray,vrToGame(other.vertices[other.indices[i]].p),
                                        vrToGame(other.vertices[other.indices[i+1]].p),
                                        vrToGame(other.vertices[other.indices[i+2]].p),range)){++blocked;visible=false;break;}
                                if(!visible)break;
                            }
                        }
                    }
                    if(visible)found.push_back({m,ai,bi,up,bool(centering),
                        std::abs(delta.y-.5f)+std::abs(delta.z+.6f)+std::abs(delta.x)-width,width,left,right});
                    }
                    }
                }
            }
            std::sort(found.begin(),found.end(),[](const auto&a,const auto&b){return a.score<b.score;});
            std::cout<<"PILOT "<<pilot<<" candidates "<<found.size()<<" horizontal "<<horizontal
                <<" sized "<<sized<<" near "<<near<<" facingRejected "<<facingRejected<<" blocked "<<blocked<<"\n";
            for(size_t i=0;i<std::min(size_t(3),found.size());++i) {
                const auto &c=found[i];
                std::cout<<"CANDIDATE "<<c.mesh<<" edge "<<c.a<<" "<<c.b<<" up "<<c.up
                    <<" midpoint "<<c.midpoint<<" width "<<c.width
                    <<" vertices "<<pod.cockpit.meshes[c.mesh].vertices.size()
                    <<" indices "<<pod.cockpit.meshes[c.mesh].indices.size()
                    <<" left "<<c.left.x<<" "<<c.left.y<<" "<<c.left.z<<" right "
                    <<c.right.x<<" "<<c.right.y<<" "<<c.right.z<<"\n";
            }
        }
    }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
