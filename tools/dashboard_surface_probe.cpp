// SPDX-License-Identifier: AGPL-3.0-or-later
// Development-only surface search. Output is not an automatic runtime layout.
#include "player_cockpit.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include <iostream>
#include <iomanip>
using namespace rq;
static bool rayHit(Vec3 origin,Vec3 ray,Vec3 a,Vec3 b,Vec3 c,float &distance,
                   float *outU=nullptr,float *outV=nullptr,float *outDet=nullptr) {
    const Vec3 e=b-a,f=c-a,p=cross(ray,f);
    const float det=dot(e,p);
    if(std::abs(det)<1e-8f)return false;
    const Vec3 delta=origin-a,q=cross(delta,e);
    const float u=dot(delta,p)/det,v=dot(ray,q)/det;
    distance=dot(f,q)/det;
    if(outU)*outU=u;
    if(outV)*outV=v;
    if(outDet)*outDet=det;
    return u>=-.00001f && v>=-.00001f && u+v<=1.00001f && distance>0;
}
// Diagnostic approximation of neutral pod face/cutout rules. Texture alpha uses
// nearest sampling; actual GLES captures remain the authority at cutout edges.
static bool opaqueHit(const Track &part,const Mesh &mesh,unsigned triangle,
                      Vec3 origin,Vec3 ray,float &distance) {
    if(mesh.translucent)return false;
    const auto &a=mesh.vertices[mesh.indices[triangle]],
               &b=mesh.vertices[mesh.indices[triangle+1]],
               &c=mesh.vertices[mesh.indices[triangle+2]];
    float u,v,det;
    if(!rayHit(origin,ray,vrToGame(a.p),vrToGame(b.p),vrToGame(c.p),distance,&u,&v,&det) ||
        (det>0 && !(mesh.visibleFaces&1)) || (det<0 && !(mesh.visibleFaces&2)))return false;
    float alpha=(a.color[3]*(1-u-v)+b.color[3]*u+c.color[3]*v)/255.f;
    if(mesh.texture>=0) {
        const auto &texture=part.textures.at(mesh.texture);
        const float tu=a.u*(1-u-v)+b.u*u+c.u*v,tv=a.v*(1-u-v)+b.v*u+c.v*v;
        const int x=std::min(texture.width-1,int((tu-std::floor(tu))*texture.width)),
                  y=std::min(texture.height-1,int((tv-std::floor(tv))*texture.height));
        alpha*=texture.rgba[(y*texture.width+x)*4+3]/255.f;
    }
    return alpha>=.3f;
}
struct Anchor {Vec3 p,normal;unsigned triangle;};
static bool surfaceAt(const Mesh &mesh,float x,float y,float ceiling,Anchor &out) {
    bool found=false;
    float highest=ceiling-2.2f;
    for(unsigned t=0;t<mesh.indices.size();t+=3) {
        const Vec3 a=vrToGame(mesh.vertices[mesh.indices[t]].p),
                   b=vrToGame(mesh.vertices[mesh.indices[t+1]].p),
                   c=vrToGame(mesh.vertices[mesh.indices[t+2]].p);
        Vec3 normal=normalize(cross(b-a,c-a));
        if(normal.z<0)normal=normal*-1.f;
        if(normal.z<.25f)continue;
        float distance;
        if(!rayHit({x,y,ceiling},{0,0,-1},a,b,c,distance))continue;
        const float z=ceiling-distance;
        if(z<highest)continue;
        highest=z;found=true;out={{x,y,z},normal,t/3};
    }
    return found;
}
static bool visible(const PodModel &pod,const std::array<Vec3,4>&quad,bool materialAware) {
    const float scale=length(gameToVR({1,0,0}))*drivingRenderScale;
    const Vec3 normal=normalize(cross(quad[1]-quad[0],quad[2]-quad[0]));
    for(float height:{-.2f,0.f,.2f})for(float eye:{-.032f,.032f}) {
        const Vec3 origin=pod.seatedEye+Vec3{eye/scale,0,pod.seatLift+height/scale};
        for(unsigned point=0;point<45;++point) {
            const float u=float(point%9)/8.f,v=float(point/9)/4.f;
            const Vec3 target=(quad[0]*(1-u)+quad[1]*u)*(1-v)+(quad[3]*(1-u)+quad[2]*u)*v;
            const float range=length(target-origin);
            const Vec3 ray=(target-origin)*(1.f/range);
            if(ray.y<=0 || ray.z>=0 || dot(normal,ray*-1.f)<.25f)return false;
            for(const auto &mesh:pod.cockpit.meshes)
                for(size_t t=0;t<mesh.indices.size();t+=3) {
                    float distance;
                    const bool obstruction=materialAware?opaqueHit(pod.cockpit,mesh,unsigned(t),origin,ray,distance):
                        rayHit(origin,ray,vrToGame(mesh.vertices[mesh.indices[t]].p),
                        vrToGame(mesh.vertices[mesh.indices[t+1]].p),
                        vrToGame(mesh.vertices[mesh.indices[t+2]].p),distance);
                    if(obstruction && distance<range-.001f)return false;
                }
        }
    }
    return true;
}
int main(int argc,char **argv) {
    try {
        if(argc!=3 && !((argc==4 || argc==7) && std::string(argv[3])=="materials"))
            throw std::runtime_error("dashboard_surface_probe executable assets [materials [pilot forward lift]]");
        const bool materialAware=argc>=4;
        const unsigned selected=argc==7?unsigned(std::stoul(argv[4])):23;
        const float forward=argc==7?std::stof(argv[5]):0,
                    lift=argc==7?std::stof(argv[6]):0;
        if(!std::isfinite(forward) || !std::isfinite(lift) || (argc==7 && selected>=23))
            throw std::runtime_error("Invalid diagnostic seat offset");
        const auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        const auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        const float metresPerGameUnit=length(gameToVR({1,0,0}))*drivingRenderScale;
        std::cout<<std::setprecision(9);
        std::cout<<"VISIBILITY "<<(materialAware?"neutral-material-approximation":"all-triangles")<<"\n";
        for(unsigned pilot:{1u,6u,9u,12u,13u,22u}) {
            if(selected<23 && pilot!=selected)continue;
            const auto ids=readPodModelIds(argv[1],pilot);
            auto pod=parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),
                models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)),textures);
            preparePlayerCockpit(pod,pilot);
            pod.seatedEye.y+=forward;
            pod.seatLift+=lift;
            const Vec3 eye=pod.seatedEye+Vec3{0,0,pod.seatLift};
            std::cout<<"SEAT "<<pilot<<" "<<eye.x<<" "<<eye.y<<" "<<eye.z<<"\n";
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
            struct Candidate {unsigned mesh;Anchor left,right;bool up;float score;};
            std::vector<Candidate> found;
            for(unsigned m=0;m<stable.size();++m) {
                const auto &mesh=pod.cockpit.meshes[m];
                if(!stable[m])continue;
                for(unsigned step=2;step<=15;++step)for(float side:{0.f,-.25f,.25f})
                    for(float width:{.5f,.4f,.3f,.2f}) {
                    Anchor a,b;
                    const float x=eye.x+side,y=eye.y+step*.1f;
                    if(!surfaceAt(mesh,x-width*.5f,y,eye.z-.1f,a) ||
                       !surfaceAt(mesh,x+width*.5f,y,eye.z-.1f,b) ||
                       dot(a.normal,b.normal)<(pilot==6?0.f:.99f) ||
                       std::abs(a.p.z-b.p.z)>.12f)continue;
                    const Vec3 left=a.p+a.normal*.004f,right=b.p+b.normal*.004f;
                    const Vec3 down=Vec3{0,-.8f,-.6f}*(width*.5f);
                    for(bool up:{false,true}) {
                        const std::array<Vec3,4> quad=up?
                            std::array<Vec3,4>{left,right,right-down,left-down}:
                            std::array<Vec3,4>{left+down,right+down,right,left};
                        const Vec3 delta=(quad[0]+quad[2])*.5f-eye;
                        const float distance=length(delta);
                        if(distance*metresPerGameUnit>1.f || 2.f*std::atan(width*.5f/distance)<.21f ||
                            !visible(pod,quad,materialAware))continue;
                        found.push_back({m,a,b,up,std::abs(delta.y-.5f)+std::abs(delta.z+.6f)+
                            std::abs(delta.x)-width});
                    }
                }
            }
            std::sort(found.begin(),found.end(),[](const auto&a,const auto&b){return a.score<b.score;});
            std::cout<<"PILOT "<<pilot<<" surface_candidates "<<found.size()<<"\n";
            for(size_t i=0;i<std::min(size_t(3),found.size());++i) {
                const auto &c=found[i];const auto &mesh=pod.cockpit.meshes[c.mesh];
                std::cout<<"SURFACE "<<c.mesh<<" vertices "<<mesh.vertices.size()
                    <<" indices "<<mesh.indices.size()<<" up "<<c.up<<" triangles "
                    <<c.left.triangle<<" "<<c.right.triangle<<" anchors";
                for(const auto anchor:{c.left,c.right})
                    std::cout<<" "<<anchor.p.x<<" "<<anchor.p.y<<" "<<anchor.p.z;
                std::cout<<"\n";
            }
            // Locate surfaces along two gaze directions, under the selected
            // diagnostic rule. Neither mode is an actual pixel-visibility test.
            for(float height:{-.2f,0.f,.2f})for(float pitch:{0.f,1.15f}) {
                const Vec3 origin=eye+Vec3{0,0,height/metresPerGameUnit};
                const Vec3 ray{0,std::cos(pitch),-std::sin(pitch)};
                const auto offsets=readPodAssemblyOffsets(argv[1],pilot);
                const Track *parts[]={&pod.rightEngine,&pod.leftEngine,&pod.cockpit,
                    &pod.rightSecondaryEngine,&pod.leftSecondaryEngine};
                float closest=1000;int hitPart=-1,hitMesh=-1,hitTriangle=-1;
                for(int p=0;p<5;++p)for(unsigned m=0;m<parts[p]->meshes.size();++m) {
                    const auto &mesh=parts[p]->meshes[m];
                    for(unsigned t=0;t<mesh.indices.size();t+=3) {
                        float distance;const Vec3 shift=offsets[p]-offsets[2];
                        const bool obstruction=materialAware?
                            opaqueHit(*parts[p],mesh,t,origin-shift,ray,distance):
                            rayHit(origin,ray,vrToGame(mesh.vertices[mesh.indices[t]].p)+shift,
                            vrToGame(mesh.vertices[mesh.indices[t+1]].p)+shift,
                            vrToGame(mesh.vertices[mesh.indices[t+2]].p)+shift,distance);
                        if(obstruction && distance<closest) {
                            closest=distance;hitPart=p;hitMesh=m;hitTriangle=t/3;
                        }
                    }
                }
                std::cout<<"GAZE height "<<height<<" pitch "<<pitch<<" part "<<hitPart
                    <<" mesh "<<hitMesh<<" triangle "<<hitTriangle
                    <<" metres "<<(hitPart<0?-1.f:closest*metresPerGameUnit)<<"\n";
            }
        }
    }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
