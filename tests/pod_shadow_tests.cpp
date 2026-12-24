// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vehicle.hpp"
#include "racer_data.hpp"
#include "player_cockpit.hpp"
#include <iostream>
using namespace rq;
static void require(bool ok,const char *s){if(!ok)throw std::runtime_error(s);}
int main(int argc,char **argv){try{
    require(argc==3,"pod_shadow_tests executable assets");
    const auto block=Bytes::read(std::string(argv[2])+"/out_modelblock.bin"),textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
    unsigned meshes=0,triangles=0,pixels=0;
    for(unsigned pilot=0;pilot<23;++pilot){
        const auto ids=readPodModelIds(argv[1],pilot);
        const auto model=mergeAlternateModel(block.asset(ids.detailed,2,1),block.asset(ids.alternate,2,1),block.asset(ids.alternate,2,0));
        auto pod=parsePodModel(model,textures);const auto exterior=pod.cockpit;
        preparePlayerCockpit(pod,pilot);
        require(pod.reflectionCockpit.meshes.size()==exterior.meshes.size(),"Reflection lost original exterior/pilot");
        require(pod.reflectionCockpit.textures.size()==exterior.textures.size(),"Reflection lost original cockpit textures");
        for(unsigned i=0;i<exterior.textures.size();++i)require(pod.reflectionCockpit.textures[i].rgba==exterior.textures[i].rgba,"Reflection cockpit texture changed");
        for(unsigned i=0;i<exterior.meshes.size();++i){const auto &a=exterior.meshes[i],&b=pod.reflectionCockpit.meshes[i];
            require(a.sourceMesh==b.sourceMesh&&a.indices==b.indices&&a.vertices.size()==b.vertices.size()&&a.translucent==b.translucent&&a.visibleFaces==b.visibleFaces,"Reflection changed original exterior topology/material");
            for(unsigned j=0;j<a.vertices.size();++j)require(length(a.vertices[j].p-b.vertices[j].p)==0&&std::equal(a.vertices[j].color,a.vertices[j].color+4,b.vertices[j].color),"Reflection copied altered VR cockpit vertices");
        }
        for(unsigned i=0;i<3;++i){const auto &part=pod.shadows[i];require(part.collision.empty(),"Shadow became collision geometry");
            for(const auto &mesh:part.meshes){++meshes;triangles+=mesh.indices.size()/3;
                require(mesh.courseMaterial.mode==12&&mesh.translucent&&!mesh.lit&&mesh.visibleFaces==1,"Authored shadow material/face policy differs");
                require(!mesh.courseMaterial.depthTest&&!mesh.courseMaterial.depthWrite&&mesh.courseMaterial.primitiveAlpha==64.f/255,"Authored shadow depth/opacity changed");
                for(const auto &v:mesh.vertices)require(v.p.y==0,"Shadow root transform was not replaced");
            }
            for(const auto &texture:part.textures)for(size_t p=0;p<texture.rgba.size();p+=4){require(texture.rgba[p]==texture.rgba[p+1]&&texture.rgba[p]==texture.rgba[p+2]&&texture.rgba[p]==texture.rgba[p+3],"Shadow I4 lost intensity alpha");++pixels;}
        }
    }
    require(meshes==67&&triangles==134&&pixels>0,"Missing owned shadow assets");
    HoverPads a,b;for(unsigned i=0;i<4;++i){a.transforms[i].m[12]=i*10;b.transforms[i].m[12]=i*10+8;b.transforms[i].m[14]=i;}
    auto pose=podShadowTransforms(a,b,true,true,1);
    for(unsigned i=0;i<3;++i)require(std::equal(pose[i].m,pose[i].m+16,b.transforms[i+1].m),"F3 shadow/header mapping differs");
    pose=podShadowTransforms(a,b,true,true,.5f);require(pose[0].m[12]==14&&pose[2].m[12]==34,"Shadow render interpolation differs");
    a.transforms[1].m[14]=-100000;pose=podShadowTransforms(a,b,true,true,.5f);require(pose[0].m[12]==18,"Shadow interpolated from hidden sentinel");
    b.transforms[2].m[14]=-100000;pose=podShadowTransforms(a,b,true,true,.5f);require(pose[1].m[14]==-100000,"Hidden shadow was interpolated into view");
    std::array<Mat4,5> animated;std::array<Vec3,5> rest{};
    for(unsigned i=0;i<3;++i){rest[i]={float(i),float(i*2),0};animated[i]=Mat4::translation(rest[i]+Vec3{float(i+1),float(3-i),5});}
    const auto hidden=pose[1];animatePodShadowTransforms(pose,Mat4{},animated,rest);
    require(pose[0].m[12]==19&&pose[0].m[13]==3,"Right-engine shadow did not follow its animation");
    require(std::equal(pose[1].m,pose[1].m+16,hidden.m),"Hidden shadow moved into view during animation");
    require(pose[2].m[12]==37&&pose[2].m[13]==1,"Cockpit shadow did not follow its animation");
    PodVisualOffsets offsets;offsets.rightEngine={10,2,0};offsets.cockpit={0,-3,0};
    pose=projectedPodShadowTransforms(offsets,{100,200,30},{0,1,0},{0,0,1},5,2499,2500);
    require(pose[0].m[14]!=-100000&&pose[1].m[14]!=-100000&&pose[2].m[14]!=-100000,
            "Enhanced detailed distance hid route-only rival shadows");
    pose=projectedPodShadowTransforms(offsets,{100,200,30},{0,1,0},{0,0,1},5,2500,2500);
    for(const auto &m:pose)require(m.m[14]==-100000,"Shadow outlived enhanced detail distance");
    pose=podShadowTransforms(a,b,true,false,1);for(const auto &m:pose)require(m.m[14]==-100000,"Uninitialized contact showed a shadow");
    PracticeVehicle vehicle(readPodStats(argv[1],0),readPodVisualOffsets(argv[1],0));for(const auto &m:vehicle.shadowTransforms())require(m.m[14]==-100000,"New vehicle exposed origin shadows");
    std::cout<<"PASS23owned pods,"<<meshes<<" shadow meshes,"<<triangles<<" triangles,"<<pixels<<" intensity-alpha pixels;source material/header mapping,interpolation and hidden/spawn guards\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
