// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_surface.hpp"
#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void read(std::istream &in,Vec3 &v){in>>v.x>>v.y>>v.z;}
static float deviation(Vec3 a,Vec3 b){return std::max({std::abs(a.x-b.x),std::abs(a.y-b.y),std::abs(a.z-b.z)});}
int main(int argc,char **argv) {
    try {
        require(argc==3,"garage_surface_tests triangle-oracle attachment-pose-oracle");
        std::ifstream input(argv[1]);unsigned count=0,rejected=0;float worstPoint=0,worstNormal=0,worstRelative=0;
        while(input.peek()!=EOF) {
            Vec3 p,a,b,c,point,normal;float limit,distance;
            read(input,p);read(input,a);read(input,b);read(input,c);input>>limit>>distance;read(input,point);read(input,normal);
            require(bool(input),"Truncated closest-triangle fixture");
            const auto result=originalGarageClosestTriangle(p,a,b,c,limit);
            if((result.distanceSquared<0)!=(distance<0))std::cerr<<"Reject case "<<count<<" got="<<result.distanceSquared<<" expected="<<distance<<'\n';
            require((result.distanceSquared<0)==(distance<0),"Original closest-triangle rejection differs");
            if(distance<0)++rejected;
            else {
                const auto pe=deviation(point,result.point),ne=deviation(normal,result.normal);
                const float re=std::abs(distance-result.distanceSquared)/std::max(1.f,distance);
                if(pe>.001f||ne>.000001f||re>.000001f) {
                    const auto raw=originalGarageClosestTriangle(a,a,b,c,-1).normal;
                    std::cerr<<std::setprecision(9)<<"Triangle "<<count<<" point="<<pe<<" normal="<<ne<<" relative distance="<<re
                        <<" raw="<<raw.x<<","<<raw.y<<","<<raw.z<<" got="<<result.normal.x<<","<<result.normal.y<<","<<result.normal.z
                        <<" wanted="<<normal.x<<","<<normal.y<<","<<normal.z<<'\n';
                }
                require(pe<=.001f&&ne<=.000001f&&re<=.000001f,"Closest surface point/normal/distance differs from original");
                worstPoint=std::max(worstPoint,pe);worstNormal=std::max(worstNormal,ne);worstRelative=std::max(worstRelative,re);
            }
            ++count;input>>std::ws;
        }
        require(count==1800&&rejected>100,"Incomplete closest-triangle fixture");
        std::ifstream poses(argv[2]);unsigned frames=0;float worstPose=0;
        while(poses.peek()!=EOF) {
            Mat4 frame;Vec3 point,direction,expectedPoint,expectedDirection;
            for(auto &value:frame.m)poses>>value;
            read(poses,point);read(poses,direction);read(poses,expectedPoint);read(poses,expectedDirection);
            require(bool(poses),"Truncated attachment-pose fixture");const auto pose=garageAttachmentPose(frame,point,direction);
            worstPose=std::max({worstPose,deviation(pose.point,expectedPoint),deviation(pose.direction,expectedDirection)});
            require(worstPose==0,"Retained attachment frame point/direction differs from original");++frames;poses>>std::ws;
        }
        require(frames==300,"Incomplete attachment-pose fixture");
        std::cout<<"PASS "<<count<<" original triangle queries ("<<rejected<<" rejected), point error="<<worstPoint<<" normal error="<<worstNormal<<" relative distance error="<<worstRelative<<"; "<<frames<<" retained attachment transforms error="<<worstPose<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
