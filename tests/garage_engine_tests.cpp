// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_workers.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc!=2)throw std::runtime_error("garage_engine_tests oracle");
        std::ifstream input(argv[1]);unsigned cases=0,revving=0;float worst=0;
        input>>std::ws;
        while(input.peek()!=EOF) {
            int state;GarageEngineResponse response;float dt,expected;OriginalRandom random;uint32_t expectedRandom;std::array<float,2> displayed;
            input>>state>>response.targetHeader>>dt>>random.state>>response.power>>expected>>expectedRandom>>displayed[0]>>displayed[1];
            if(!input)throw std::runtime_error("Truncated garage engine fixture");
            response.worker=state<0?-1:0;response.advance(state,dt,random);
            worst=std::max(worst,std::abs(response.power-expected));
            for(unsigned side=0;side<2;++side)worst=std::max(worst,std::abs(response.displayed[side]-displayed[side]));
            if(worst>0||random.state!=expectedRandom){std::cerr<<"Case "<<cases<<" error="<<worst<<'\n';throw std::runtime_error("Original garage engine response differs");}
            revving+=state==14;++cases;input>>std::ws;
        }
        if(cases!=1200||revving<100)throw std::runtime_error("Incomplete garage engine fixture");
        std::cout<<"PASS "<<cases<<" original garage engine frames, both sides, clamps, absent worker, retained power and exact RNG; power error="<<worst<<'\n';
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
