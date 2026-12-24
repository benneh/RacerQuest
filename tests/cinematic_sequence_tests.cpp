// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_sequence.hpp"
#include "physics.hpp"
#include "tracks.hpp"
#include <iostream>
using namespace rq;
void check(bool v,const char *why){if(!v)throw std::runtime_error(why);}
int main(int argc,char **argv){
    try{
        check(argc==2,"cinematic_sequence_tests executable");
        const auto catalog=readCinematicCatalog(argv[1]);
        const char *expected[]={"planettat.znm","planeta.znm","planetb.znm","planetc.znm","planetd.znm",
            "planete.znm","planetf.znm","planetj.znm","goldie.znm","textcrawl.znm","introscene.znm"};
        for(unsigned i=0;i<11;++i)check(catalog.names[i]==expected[i],"Original cinematic table mismatch");
        unsigned planetMask=0,courses=0;
        for(const auto &track:trackCatalog){
            const auto course=readCourseRaceInfo(argv[1],track.model,track.spline);
            check(course.planet<8 && catalog.names[course.planet]==expected[course.planet],
                  "Course cinematic index outside original table");
            planetMask|=1u<<course.planet;++courses;
        }
        check(courses==25 && planetMask==255,"Course cinematic coverage incomplete");
        check(cinematicAudienceReady(false,false,false)&&cinematicAudienceReady(false,true,false)&&
            !cinematicAudienceReady(true,false,true)&&!cinematicAudienceReady(true,true,false)&&
            cinematicAudienceReady(true,true,true),"Opening movie audience gate differs");
        CinematicSequence sequence;
        check(sequence.opening() && sequence.size()==3 && !sequence.returnsToRace(),"Opening entry");
        for(unsigned i=8;i<11;++i){
            check(sequence.current()==i && !sequence.beforeRace(0,0),"Opening order/overlap");
            sequence.advance();
        }
        check(!sequence.active() && !sequence.opening(),"Opening repeated automatically");
        check(sequence.opening(true),"Replay failed");sequence.skipAll();check(!sequence.active(),"Skip all");
        for(int profile:{-1,0,1,2,3,0}){
            for(unsigned planet=0;planet<8;++planet){
                check(sequence.beforeRace(planet,profile) && sequence.current()==planet &&
                      sequence.returnsToRace(),"First planet visit");
                sequence.advance();
                check(!sequence.beforeRace(planet,profile),"Same planet repeated");
            }
        }
        check(!sequence.beforeRace(8,0),"Invalid planet");
        CinematicSequence failed;
        check(failed.beforeRace(2,0),"Missing film entry");failed.advance(false);
        check(failed.beforeRace(2,0),"Unavailable film marked seen");failed.skipAll();
        check(!failed.beforeRace(2,0),"Skipped film not marked seen");
        std::cout<<"PASS owned 11-entry table and 25-course mapping, opening order/replay/skip/overlap, all eight planets, "
                    "profile changes, repeat visits and missing-film retry\n";
        return 0;
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
