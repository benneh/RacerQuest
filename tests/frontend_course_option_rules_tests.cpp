// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static std::array<int,9> values(const FrontendCourseOptionState &state) {
    return {state.selected,int(state.mirror),state.laps,state.aiSpeed,state.winnings,state.racers,state.splitRacers,state.demo,state.cutscene};
}
int main(int argc,char **argv) {
    try {
        require(argc==2,"frontend_course_option_rules_tests fixture");std::ifstream file(argv[1]);char kind;unsigned gates=0,lists=0,cases=0,kindMask=0,inputMask=0,totalSounds=0;
        while(file>>kind) {
            if(kind=='M') {
                int tournament,flags,expected;std::array<uint16_t,4> places;file>>tournament>>flags;for(auto &place:places)file>>place;file>>expected;
                require(frontendCourseMirrorUnlocked(tournament,uint8_t(flags),places)==bool(expected),"Original Mirror unlock gate differs");++gates;
            }else if(kind=='P') {
                int tournament,network,mirror,prize,previous;unsigned count;file>>tournament>>network>>mirror>>prize>>previous>>count;
                const auto rows=frontendCourseOptions(tournament,network,mirror,prize);require(rows.size()==count,"Original course option list size differs");
                for(auto row:rows){unsigned expected;file>>expected;require(unsigned(row)==expected,"Original course option order differs");}
                ++lists;
            }else {
                require(kind=='I',"Invalid course option fixture");unsigned count;file>>count;std::vector<FrontendCourseOption> rows;
                for(unsigned i=0;i<count;++i){unsigned row;file>>row;require(row<=6,"Invalid option kind");rows.push_back(FrontendCourseOption(row));kindMask|=1u<<row;}
                FrontendCourseOptionState state;int mirror;uint32_t pressed;
                file>>state.selected>>state.players>>mirror>>state.laps>>state.aiSpeed>>state.winnings>>state.racers>>state.splitRacers>>state.demo>>state.cutscene>>pressed;state.mirror=mirror;
                std::array<int,9> expected;for(auto &value:expected)file>>value;
                const auto sounds=state.advance(rows,pressed);
                if(values(state)!=expected)std::cerr<<"Course option input case="<<cases<<" bits="<<pressed<<" rows="<<count<<'\n';
                require(values(state)==expected,"Original course option selection/value/default/wrap differs");
                unsigned soundCount;file>>soundCount;require(soundCount==sounds.count,"Original navigation sound count differs");
                for(unsigned i=0;i<soundCount;++i){int id;file>>id;require(sounds.sounds[i].sound==id,"Original navigation sound differs");}
                inputMask|=1u<<(pressed>>14);totalSounds+=soundCount;++cases;
            }
            require(bool(file),"Truncated course option fixture");
        }
        require(gates==1104&&lists==32&&cases==8192&&kindMask==127&&inputMask==65535&&totalSounds>1000,"Incomplete original course option coverage");
        std::cout<<"PASS1104full original Mirror gates,32owned option lists and8192input cases;all7kinds/all16direction combinations,selection ordering,signed-byte boundaries/defaults,1..4player racer cycles,value wraps and"<<totalSounds<<" exact navigation sound IDs\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
