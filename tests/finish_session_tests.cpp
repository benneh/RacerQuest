// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_session.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
int main() {
    TimedRace race;
    race.lapCount=1;
    race.clock.flags=1;
    race.score.flags=1;
    uint32_t flags0=0x22,flags1=0;
    race.afterStep(flags0,flags1,true,.004f,1./120);
    if(!race.finished() || !(flags0&0x80)) throw std::runtime_error("Finish did not transfer control");
    auto score=race.score;
    for(int i=0;i<120;++i) {
        if(!race.beforeStep(flags0,flags1,1,true,300,1./120))
            throw std::runtime_error("Finish stopped vehicle updates");
        race.afterStep(flags0,flags1,true,.004f,1./120);
    }
    if(race.score.totalTime!=score.totalTime || race.score.lapTimes!=score.lapTimes ||
       race.score.completedLaps!=1 || race.score.flags!=score.flags)
        throw std::runtime_error("Post-finish updates changed race results");
    std::cout<<"PASS: finished session permits movement and preserves results\n";
}
