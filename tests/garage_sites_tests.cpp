// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_sites.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void read(std::istream &in,Vec3 &v){in>>v.x>>v.y>>v.z;}
static float deviation(Vec3 a,Vec3 b){return std::max({std::abs(a.x-b.x),std::abs(a.y-b.y),std::abs(a.z-b.z)});}
int main(int argc,char **argv) {
    try {
        require(argc==3,"garage_sites_tests oracle post-attachment-positions");std::ifstream input(argv[1]);unsigned cases=0,probes=0,placements=0;float queryError=0,poseError=0,headingError=0;
        while(input.peek()!=EOF) {
            OriginalRandom random;unsigned count,mask,retry;FrontendGarageBounds bounds;std::array<Mat4,3> parts;std::array<unsigned,4> expectedOrder;uint32_t expectedRandom;
            input>>random.state>>count>>mask>>retry;
            for(auto &b:bounds)for(auto &p:b)read(input,p);for(auto &m:parts)for(auto &v:m.m)input>>v;
            for(auto &v:expectedOrder)input>>v;input>>expectedRandom;
            struct Probe {unsigned header;Vec3 query,hit;};unsigned n;input>>n;std::vector<Probe> expectedProbes(n);
            for(auto &p:expectedProbes){input>>p.header;read(input,p.query);read(input,p.hit);}
            struct Placement {unsigned slot;int state;Vec3 point;float heading,target;};input>>n;std::vector<Placement> expected(n);
            for(auto &p:expected){input>>p.slot>>p.state;read(input,p.point);input>>p.heading>>p.target;}
            require(bool(input)&&n==count,"Truncated site fixture");const auto order=originalGarageWorkOrder(random);
            require(order==expectedOrder,"Original work-site permutation differs");unsigned probeIndex=0;
            auto probe=[&](unsigned header,Vec3 q) {
                require(probeIndex<expectedProbes.size(),"Native worker made extra surface probe");const auto &p=expectedProbes[probeIndex++];
                queryError=std::max(queryError,deviation(q,p.query));
                if(header!=p.header||queryError>.0001f)std::cerr<<"Case "<<cases<<" probe "<<probeIndex<<" header="<<header<<" expected="<<p.header<<" error="<<queryError<<'\n';
                require(header==p.header&&queryError<=.0001f,"Original work-site probe differs");return p.hit;
            };
            for(unsigned i=0;i<count;++i) {
                const auto result=originalGarageWorkSite(order[i],bounds,parts,mask&1,mask&2,random,probe);const auto &p=expected[i];
                poseError=std::max(poseError,deviation(result.position,p.point));headingError=std::max({headingError,std::abs(result.heading-p.heading),std::abs(result.heading-p.target)});
                if(result.state!=p.state||poseError>.0001f||headingError>.001f)std::cerr<<"Case "<<cases<<" site "<<order[i]<<" pose="<<poseError<<" heading="<<headingError<<'\n';
                require(p.slot==52+i&&result.state==p.state&&poseError<=.0001f&&headingError<=.001f,"Original work-site entry pose differs");++placements;
            }
            require(probeIndex==expectedProbes.size(),"Native worker omitted original retry probes");
            if(random.state!=expectedRandom)std::cerr<<"Case "<<cases<<" random="<<random.state<<" expected="<<expectedRandom<<'\n';
            require(random.state==expectedRandom,"Original work-site RNG consumption differs");
            probes+=probeIndex;++cases;input>>std::ws;
        }
        require(cases==320&&placements==640,"Incomplete site fixture");
        std::ifstream positions(argv[2]);unsigned ticks=0,kind;Vec3 point,expected;
        while(positions>>kind){read(positions,point);read(positions,expected);require(bool(positions),"Truncated worker position fixture");
            require(deviation(originalGarageWorkerPosition(kind,point),expected)==0,"Original post-attachment worker position differs");++ticks;}
        require(ticks==160,"Incomplete post-attachment worker fixture");
        std::cout<<"PASS "<<cases<<" original site permutations, missing-engine fallbacks,0-4worker entries and "<<probes<<" probe/retry requests; pose error="<<poseError<<" query error="<<queryError<<" heading error="<<headingError<<'\n';
        std::cout<<"PASS "<<ticks<<" exact original post-attachment worker positions including positive/negative/zero X\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
