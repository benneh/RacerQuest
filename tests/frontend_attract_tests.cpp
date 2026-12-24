// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_attract.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
static void require(bool yes,const char *message){if(!yes)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==3,"frontend_attract_tests executable fixtures");
        const auto rules=readFrontendAttractRules(argv[1]);const std::string root=argv[2];
        std::ifstream setup(root+"/attract-setup-oracle.txt");std::string line;unsigned cases=0;
        while(std::getline(setup,line)) {
            std::istringstream in(line);uint32_t seed,rosterSeed,finalSeed;
            unsigned laps,tournament,mirror,setting,index,count,planet,model,spline,track,seconds,finalLaps,finalMirror;
            int difficulty;std::array<unsigned,3> pilots,local,favorite;
            in>>seed>>laps>>tournament>>mirror>>setting>>rosterSeed>>finalSeed>>index>>count>>planet>>model>>spline>>track>>seconds>>finalLaps>>difficulty>>finalMirror;
            for(auto &v:pilots)in>>v;for(auto &v:local)in>>v;for(auto &v:favorite)in>>v;
            require(bool(in),"Incomplete attract fixture");OriginalRandom rng{seed};
            const auto p=planFrontendAttract(rules,rng,laps,tournament,mirror,setting);
            require(p.selectedIndex==index&&p.course.originalIndex==index&&p.course.model==model&&p.course.spline==spline&&p.course.planet==planet&&p.course.track==track,"Original attract course differs");
            require(p.seconds==seconds&&p.laps==finalLaps&&p.difficulty==difficulty&&p.mirror==bool(finalMirror)&&p.roster.size()==count,"Original attract race settings differ");
            require(p.rosterSeed==rosterSeed&&rng.state==finalSeed,"Original attract RNG consumption differs");
            require(p.course.favorite==rules.tracks[index].favorite,"Original attract favorite differs");
            for(unsigned j=0;j<3;++j)require(p.roster[j].pilot==pilots[j]&&p.roster[j].ownership.local==bool(local[j])&&p.roster[j].ownership.favorite==bool(favorite[j]),"Original attract AI roster differs");
            ++cases;
        }
        require(cases==1029,"Incomplete attract setup coverage");
        std::ifstream gates(root+"/attract-gate-oracle.txt");unsigned gateCases=0;float before,after;int fade,page,alternate,finalFade,request;
        while(gates>>before>>fade>>page>>alternate>>after>>finalFade>>request) {
            float timer=before;int state=123,actualFade=fade;const bool changed=requestFrontendAttract(timer,actualFade,state);
            require(timer==after&&actualFade==finalFade&&state==request&&changed==(request==2),"Original Splash expiry gate differs");++gateCases;
        }
        require(gateCases==162,"Incomplete Splash gate coverage");
        // Corrupt/missing tables fail without consuming the caller's race RNG.
        auto bad=rules;for(auto &t:bad.tracks)t.model=-1;OriginalRandom rng{123};bool rejected=false;
        try {planFrontendAttract(bad,rng,3,false,false,2);}catch(const std::invalid_argument &){rejected=true;}
        require(rejected&&rng.state==123,"Empty attract table changed caller RNG");
        for(unsigned laps:{0u,6u}){rejected=false;try{planFrontendAttract(rules,rng,laps,false,false,2);}catch(const std::invalid_argument &){rejected=true;}require(rejected&&rng.state==123,"Invalid laps changed RNG");}
        std::cout<<"PASS1029original attract course/settings/AI roster/RNG cases,162Splash expiry gates and invalid-input transaction checks\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
