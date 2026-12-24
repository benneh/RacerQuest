// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_cockpit.hpp"
#include "physics.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
static bool hit(Vec3 origin,Vec3 ray,Vec3 a,Vec3 b,Vec3 c,float &distance,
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
static bool opaqueHit(const Track &part,const Mesh &mesh,size_t triangle,
                      Vec3 origin,Vec3 ray,float &distance) {
    if(mesh.translucent)return false;
    const auto &a=mesh.vertices[mesh.indices[triangle]],
               &b=mesh.vertices[mesh.indices[triangle+1]],
               &c=mesh.vertices[mesh.indices[triangle+2]];
    float u,v,det;
    if(!hit(origin,ray,vrToGame(a.p),vrToGame(b.p),vrToGame(c.p),distance,&u,&v,&det) ||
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
int main(int argc,char **argv) {
    try {
        require(argc==3,"cockpit_dashboard_tests executable assets");
        const auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        const auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        // Rays use original game units; render scale applies after gameToVR's
        // asset conversion, so dividing metres by render scale alone is wrong.
        const float metresPerGameUnit=length(gameToVR({1,0,0}))*drivingRenderScale;
        require(std::abs(.2f/metresPerGameUnit-.4f)<.00001f,"Seat-height conversion");
        require(std::abs(.032f/metresPerGameUnit-.064f)<.00001f,"Stereo conversion");
        struct Surface {unsigned pilot,mesh;bool lowerEdge,materials=false;};
        for(const auto expected:std::array<Surface,22>{{
            {1,2,false,true},{22,3,false,true},
            {2,23,false},{3,34,false},{4,29,true},{7,18,true},{8,6,true},
            {5,1,true},{14,7,true},
            {9,4,true},{13,5,true},
            {6,6,false,true},{12,11,true,true},
            {10,2,false},{11,4,true},{15,8,true},{16,13,true},{17,11,false},
            {18,24,true},{19,20,true},{20,1,false},{21,6,true}
        }}) {
        const unsigned pilot=expected.pilot;
        const auto ids=readPodModelIds(argv[1],pilot);
        auto pod=parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),
            models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)),textures);
        const Mesh display=preparePlayerCockpit(pod,pilot);
        const auto &surface=pod.cockpit.meshes.at(expected.mesh);
        require(display.vertices.size()==4 && display.indices.size()==6,"Display topology");
        for(const auto &vertex:display.vertices) {
            const Vec3 p=vrToGame(vertex.p);
            bool fitted=false;
            for(size_t i=0;i<surface.indices.size();i+=3) {
                float distance;
                const Vec3 a=vrToGame(surface.vertices[surface.indices[i]].p),
                           b=vrToGame(surface.vertices[surface.indices[i+1]].p),
                           c=vrToGame(surface.vertices[surface.indices[i+2]].p);
                Vec3 normal=normalize(cross(b-a,c-a));
                for(float side:{-1.f,1.f})
                    fitted |= hit(p,normal*side,a,b,c,distance) &&
                        std::abs(distance-.004f)<.00001f;
            }
            if(vertex.v==(expected.lowerEdge?1:0))
                require(fitted,"Display anchor does not overlay original face at 2 mm");
        }
        const Vec3 displayNormal=normalize(cross(
            vrToGame(display.vertices[1].p-display.vertices[0].p),
            vrToGame(display.vertices[2].p-display.vertices[0].p)));
        unsigned rays=0;
        for(float height:{-.2f,0.f,.2f})
          for(float eye:{-.032f,.032f}) {
            const Vec3 origin=pod.seatedEye+Vec3{eye/metresPerGameUnit,0,
                pod.seatLift+height/metresPerGameUnit};
            if(pilot==1 || pilot==22) {
                // A visible meter alone is insufficient if the eye sits just
                // behind an opaque hood. Keep the central road sightline clear.
                for(const auto &mesh:pod.cockpit.meshes)
                    for(size_t i=0;i<mesh.indices.size();i+=3) {
                        float distance;
                        require(!opaqueHit(pod.cockpit,mesh,i,origin,{0,1,0},distance) ||
                                distance*metresPerGameUnit>=.15f,
                                "Opaque cockpit within 15 cm of forward gaze");
                    }
            }
            // Sample the interior too: a handle can cross a meter while
            // leaving all four corners and the centre unobstructed.
            for(unsigned point=0;point<45;++point) {
                const float u=float(point%9)/8.f,v=float(point/9)/4.f;
                const Vec3 bottom=vrToGame(display.vertices[0].p)*(1-u)+
                    vrToGame(display.vertices[1].p)*u;
                const Vec3 top=vrToGame(display.vertices[3].p)*(1-u)+
                    vrToGame(display.vertices[2].p)*u;
                const Vec3 target=bottom*(1-v)+top*v;
                const float range=length(target-origin);
                const Vec3 ray=(target-origin)*(1.f/range);
                require(ray.y>0 && ray.z<0,"Display behind or above seated view");
                require(dot(displayNormal,ray*-1.f)>.25f,"Display becomes edge-on at tested seat height");
                for(const auto &mesh:pod.cockpit.meshes)
                  for(size_t i=0;i<mesh.indices.size();i+=3) {
                    float distance;
                    const bool blocked=expected.materials?opaqueHit(pod.cockpit,mesh,i,origin,ray,distance):
                        hit(origin,ray,vrToGame(mesh.vertices[mesh.indices[i]].p),
                        vrToGame(mesh.vertices[mesh.indices[i+1]].p),
                        vrToGame(mesh.vertices[mesh.indices[i+2]].p),distance);
                    if(blocked && distance<range-.001f) {
                        std::cerr<<"Occlusion height="<<height<<" eye="<<eye<<" point="<<point
                            <<" mesh="<<(&mesh-pod.cockpit.meshes.data())<<" distance="<<distance
                            <<" target="<<range<<"\n";
                        throw std::runtime_error("Original cockpit occludes dashboard");
                    }
                  }
                ++rays;
            }
          }
        for(float turn:{-20.f,0.f,20.f})
          for(bool brake:{false,true}) {
            PodSteeringState state;PodSteeringPose pose;PodSteeringInput input;
            input.pilot=pilot;input.turnRate=turn;input.flags0=brake?0x200:0;input.speed=500;
            for(unsigned tick=0;tick<120;++tick)
                mergePodSteeringPose(pose,updateOriginalPodSteering(state,input,1./120));
            std::vector<Mat4> transforms;
            evaluatePodSteeringNodes(pod.cockpit.transformNodes,pose,transforms);
            const auto transform=podSteeringMeshTransform(surface.transformNode,surface.inverseBind,transforms);
            for(const auto &vertex:surface.vertices)
                require(length(transform.point(vertex.p)-vertex.p)<.0001f,"Instrument face animates away from display");
          }
        std::cout<<"PASS pilot "<<pilot<<" original-surface anchors at 2 mm; "<<rays
                 <<" unobstructed, non-edge-on stereo/seat-height sightlines ("
                 <<(expected.materials?"neutral face/nearest-alpha rules":"all triangles")
                 <<"); steering/brake stability\n";
        }
    } catch(const std::exception &e) {std::cerr<<e.what()<<"\n";return 1;}
}
