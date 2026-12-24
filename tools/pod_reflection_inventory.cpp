// SPDX-License-Identifier: AGPL-3.0-or-later
#include "racer_data.hpp"
#include "tracks.hpp"
#include <iostream>
#include <map>
#include <set>
using namespace rq;
int main(int argc,char **argv){try{
    if(argc!=2)throw std::runtime_error("pod_reflection_inventory assets");
    unsigned courses=0,total=0;
    for(const auto &entry:trackCatalog){
        const auto track=loadTrack(argv[1],entry.model,entry.spline);std::set<uint32_t> ids;unsigned triangles=0,matched=0;
        for(const auto &t:track.collision)if(t.surfaceFlags&0x1000){ids.insert(t.meshId);++triangles;}
        if(ids.empty())continue;
        ++courses;total+=triangles;
        std::cout<<"COURSE model="<<entry.model<<" reflectiveTriangles="<<triangles<<" reflectiveMeshes="<<ids.size()<<'\n';
        for(const auto &m:track.meshes)if(ids.count(m.sourceMesh)){
            ++matched;unsigned low=255,high=0;for(const auto &v:m.vertices){low=std::min(low,unsigned(v.color[3]));high=std::max(high,unsigned(v.color[3]));}
            std::cout<<"MATERIAL source="<<m.sourceMesh<<" mode="<<m.courseMaterial.mode<<" blend="<<m.courseMaterial.blend<<" depthWrite="<<m.courseMaterial.depthWrite<<" cutout="<<m.courseMaterial.cutout<<" primitiveAlpha="<<m.courseMaterial.primitiveAlpha<<" vertexAlphaMin="<<low<<" vertexAlphaMax="<<high<<'\n';
        }
        std::cout<<"MATCHED "<<matched<<'\n';
    }
    std::cout<<"TOTAL courses="<<courses<<" triangles="<<total<<'\n';
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
