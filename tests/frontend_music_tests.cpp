// SPDX-License-Identifier: AGPL-3.0-or-later
#include "course_audio.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *s){if(!ok)throw std::runtime_error(s);}
static MusicState read(std::istream &in){MusicState s;in>>s.queued>>s.current>>s.saved>>s.mode>>s.ticks>>s.gain>>s.fadeRate>>s.delay>>s.elapsed>>s.fadedForPause;return s;}
static void compare(const MusicState &a,const MusicState &b){
    require(a.queued==b.queued&&a.current==b.current&&a.saved==b.saved&&a.mode==b.mode&&a.ticks==b.ticks&&a.fadedForPause==b.fadedForPause,"Frontend music state differs");
    require(std::abs(a.gain-b.gain)<2e-6&&std::abs(a.fadeRate-b.fadeRate)<2e-6&&std::abs(a.delay-b.delay)<2e-6&&std::abs(a.elapsed-b.elapsed)<2e-6,"Frontend music floats differ");
}
int main(int argc,char **argv){try{
    require(argc==2,"frontend_music_tests oracle");std::ifstream in(argv[1]);unsigned page,hz,frame,renew,cases=0,requests=0;double dt;MusicState continuous;
    while(in>>page>>hz>>frame>>renew>>dt){
        auto before=read(in),after=read(in);if(frame==0)continuous=before;compare(continuous,before);
        const auto events=updateOriginalFrontendMusic(continuous,renew,dt);compare(continuous,after);
        unsigned count;in>>count;require(events.count==count,"Frontend music request count differs");
        for(unsigned i=0;i<count;++i){int sound,priority,loop;float pitch,volume;in>>sound>>priority>>pitch>>volume>>loop;const auto &e=events.sounds[i];
            require(e.sound==sound&&e.priority==priority&&e.loop==bool(loop)&&std::abs(e.pitch-pitch)<2e-6&&std::abs(e.volume-volume)<2e-6,"Frontend music request differs");++requests;}
        require(bool(in),"Truncated frontend music fixture");++cases;
    }
    require(cases==2880,"Missing frontend music frames");std::cout<<"PASS "<<cases<<" owned Splash/music frames,12continuous page/rate sequences,"<<requests<<" loop requests and source fade tails\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
