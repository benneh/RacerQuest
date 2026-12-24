// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_craft_surface.hpp"
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void read(std::istream &in,Vec3 &v){in>>v.x>>v.y>>v.z;}
static float error(Vec3 a,Vec3 b){return std::max({std::abs(a.x-b.x),std::abs(a.y-b.y),std::abs(a.z-b.z)});}
int main(int argc,char **argv) {
    try {
        require(argc>=3&&argc<=5,"garage_craft_surface_tests model-block oracle [executable for display setup] [--merged]");const bool merged=argc==5;const auto block=Bytes::read(argv[1]);std::ifstream input(argv[2]);
        unsigned cases=0,found=0;float localWorst=0,worldWorst=0,directionWorst=0,frameWorst=0;
        std::unordered_map<unsigned,std::unique_ptr<GarageCraftSurface>> surfaces;
        while(input.peek()!=EOF) {
            unsigned pilot,model,phase,header,count,chainCount;int expectedFound;Vec3 query,point,direction;
            GarageAttachmentPose world,moved;GarageNodePoses poses;
            input>>pilot>>model>>phase>>header;read(input,query);input>>count;
            auto &surface=surfaces[model];if(!surface){
                auto data=block.asset(model,2,1);
                if(merged){const auto alternate=readPodModelIds(argv[3],pilot).alternate;data=mergeAlternateModel(data,block.asset(alternate,2,1),block.asset(alternate,2,0));}
                surface=std::make_unique<GarageCraftSurface>(std::move(data));if(argc>=4)surface->configureDisplay(readGarageDisplayLod(argv[3]));
            }
            for(unsigned i=0;i<count;++i){unsigned h;Mat4 m;input>>h;for(auto &v:m.m)input>>v;poses[surface->header(h)]=m;}
            input>>expectedFound>>chainCount;std::vector<uint32_t> chain(chainCount);for(auto &node:chain)input>>node;
            Mat4 expectedFrame;for(auto &v:expectedFrame.m)input>>v;
            read(input,point);read(input,direction);read(input,world.point);read(input,world.direction);read(input,moved.point);read(input,moved.direction);
            require(bool(input),"Truncated craft surface fixture");const auto result=surface->closest(header,query,poses);
            if(result.found!=bool(expectedFound)||result.chain!=chain)std::cerr<<"Craft "<<pilot<<" phase "<<phase<<" header "<<header<<" case "<<cases<<" found="<<result.found<<" expected="<<expectedFound<<" chain="<<result.chain.size()<<" expected="<<chain.size()<<'\n';
            require(result.found==bool(expectedFound)&&result.chain==chain,"Original craft attachment selection/path differs");
            if(!result.found) {
                const auto fallback=surface->pose(result,poses);
                require(error(result.point,point)==0&&error(result.direction,direction)==0&&
                    error(fallback.point,world.point)==0&&error(fallback.direction,world.direction)==0,
                    "Original no-triangle default anchor differs");
            }
            if(result.found) {
                const auto frame=surface->frame(result,poses);float frameError=0;
                for(unsigned i=0;i<16;++i)frameError=std::max(frameError,std::abs(frame.m[i]-expectedFrame.m[i]));
                frameWorst=std::max(frameWorst,frameError);
                if(frameError>.000001f)std::cerr<<"Frame case "<<cases<<" error="<<frameError<<'\n';
                require(frameError<=.000001f,"Craft attachment frame differs");
                ++found;const auto placed=surface->pose(result,poses);
                localWorst=std::max(localWorst,error(result.point,point));worldWorst=std::max(worldWorst,error(placed.point,world.point));
                directionWorst=std::max({directionWorst,error(result.direction,direction),error(placed.direction,world.direction)});
                for(auto &[node,m]:poses) {
                    const auto old=m;for(unsigned r=0;r<4;++r){m.m[r]=-old.m[4+r];m.m[4+r]=old.m[r];}
                    m.m[12]+=7;m.m[13]-=3;m.m[14]+=11;
                }
                const auto advanced=surface->pose(result,poses);worldWorst=std::max(worldWorst,error(advanced.point,moved.point));directionWorst=std::max(directionWorst,error(advanced.direction,moved.direction));
                if(localWorst>.001f||worldWorst>.001f||directionWorst>.000001f) {
                    std::cerr<<"Craft case "<<cases<<" local="<<localWorst<<" world="<<worldWorst<<" direction="<<directionWorst<<" triangle";
                    for(auto v:result.triangle)std::cerr<<" "<<v.x<<","<<v.y<<","<<v.z;
                    std::cerr<<" distance="<<result.distanceSquared<<'\n';
                }
                require(localWorst<=.001f&&worldWorst<=.001f&&directionWorst<=.000001f,"Craft attachment local/world/moved pose differs");
            }
            ++cases;input>>std::ws;
        }
        require(cases==621&&found==(merged?621u:414u)&&surfaces.size()==23,"Incomplete complete-craft attachment fixture");
        std::cout<<"PASS "<<cases<<" original complete-craft queries across23pilots; "<<found<<" retained attachments/path and moved poses. Error local="<<localWorst<<" world="<<worldWorst<<" direction="<<directionWorst<<" frame="<<frameWorst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
