// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cantina_background.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
int main(int argc,char **argv) {
    try {
        require(argc==2,"cantina_visitors_tests oracle");std::ifstream input(argv[1]);unsigned count=0,standing,hidden=0;int seated;
        uint32_t mask,expectedRandom,standingCoverage=0,seatedCoverage=0;OriginalRandom random;
        while(input>>random.state>>mask>>standing>>seated>>expectedRandom) {
            const auto actual=originalCantinaVisitors(mask,random);
            require(actual.standingPilot==standing&&actual.seatedPilot==seated&&random.state==expectedRandom,"Original cantina visitor selection/RNG differs");
            require(standing>0&&standing<23&&(mask&(1u<<standing)),"Cantina selected unavailable standing racer");
            if(seated>=0){require(seated<23&&!(mask&(1u<<seated))&&!(mask&0x7ffff),"Cantina seated-racer branch differs");seatedCoverage|=1u<<seated;}else ++hidden;
            standingCoverage|=1u<<standing;++count;
        }
        require(count==1200&&standingCoverage==0x7ffffe&&seatedCoverage==0x7fffff&&hidden>100,"Incomplete cantina visitor coverage");
        for(uint32_t invalid:{0u,1u,0xff800001u}) {
            const auto seed=random.state;bool failed=false;
            try {originalCantinaVisitors(invalid,random);}catch(const std::runtime_error &){failed=true;}
            require(failed&&random.state==seed,"Invalid cantina mask must fail without an unbounded original loop");
        }
        std::cout<<"PASS 1200 original cantina visitor selections and exact RNG; all22standing/all23seated pilots, hidden-droid branch and invalid-mask guard\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
