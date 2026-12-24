// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include "dashboard.hpp"
#include <iostream>
#include <set>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==3,"race_options_integration_tests executable assets");
        auto track=loadTrack(argv[2],115,74);CollisionWorld geometry(std::move(track.collision));TrackQueries world(geometry);
        auto route=std::make_shared<TrackRoute>(track.route,geometry);const auto course=readCourseRaceInfo(argv[1],115,74);
        const auto rules=readCareerRules(argv[1]);auto save=CareerSave::fresh(rules);
        unsigned totalTicks=0,finishedCars=0;std::set<uint64_t> dashboards;
        const int counts[]{1,2,4,2,1},difficulties[]{-1,0,1,0,-1};
        for(int laps=1;laps<=5;++laps) {
            RaceFieldConfig config;config.laps=laps;config.count=counts[laps-1];config.difficulty=difficulties[laps-1];config.rosterMode=1;
            RaceField field(argv[1],route,course,config);require(field.reset(world)&&field.lapCount()==laps&&field.size()==unsigned(config.count),"Configured race did not reset with selected laps/roster");
            unsigned ticks=0;
            while(!field.allFinished()&&ticks<72000) {
                require(field.step(world,{},1./120),field.error().c_str());++ticks;
                for(size_t slot=0;slot<field.size();++slot) {
                    const auto &race=field.vehicle(slot).race();
                    require(race.lapCount==laps&&race.score.completedLaps<=laps,"Racer lost configured lap count or overran finish");
                    require(!race.finished()||race.score.completedLaps==laps,"Racer finished at wrong lap count");
                }
            }
            require(field.allFinished(),"Configured AI field did not finish physical laps within600seconds");
            std::set<int> ranks;
            for(size_t slot=0;slot<field.size();++slot) {
                const auto &race=field.vehicle(slot).race();require(race.score.completedLaps==laps&&race.score.totalTime>0,"Completed configured race lost timing");
                for(int lap=0;lap<laps;++lap)require(race.score.lapTimes[lap]>1,"Physical race awarded an empty/false lap");
                ranks.insert(field.results()[slot].rank);++finishedCars;
            }
            require(ranks.size()==field.size()&&*ranks.begin()==1&&*ranks.rbegin()==int(field.size()),"Configured finish standings did not rank every racer");
            // Finishing must stop scoring without stopping movement.
            std::vector<Vec3> finishPositions;
            std::vector<RaceScore> finishScores;
            for(size_t slot=0;slot<field.size();++slot) {
                finishPositions.push_back(field.vehicle(slot).position);
                finishScores.push_back(field.vehicle(slot).race().score);
            }
            for(int tick=0;tick<120;++tick)
                require(field.step(world,{},1./120),"Post-finish field simulation failed");
            for(size_t slot=0;slot<field.size();++slot) {
                require(length(field.vehicle(slot).position-finishPositions[slot])>1,
                        "Finished racer froze at the finish line");
                const auto &score=field.vehicle(slot).race().score;
                require(score.totalTime==finishScores[slot].totalTime&&
                        score.lapTimes==finishScores[slot].lapTimes&&
                        score.completedLaps==laps,"Post-finish movement changed recorded results");
            }
            // Replay the physically obtained completed clocks into a field
            // with a real local owner, exercising production results publication.
            auto localConfig=config;localConfig.rosterMode=0;RaceField localField(argv[1],route,course,localConfig);
            require(localField.reset(world)&&localField.localVehicle(),"Local configured results field failed setup");
            for(size_t slot=0;slot<field.size();++slot)const_cast<TimedRace&>(localField.vehicle(slot).race())=field.vehicle(slot).race();
            require(localField.step(world,{},1./120),"Local configured results failed final standings update");
            const auto results=localField.finishedResults(false);
            require(results.rows.size()==field.size(),"Configured results omitted racers");
            for(const auto &row:results.rows)require(!row.estimated&&row.score.completedLaps==laps,"Finished configurable race was extrapolated");
            const auto priorTotal=save.record(0,false,true);const auto update=save.recordRace(0,false,field.vehicle(0).race().score,laps,"OPTIONS",0);
            if(laps==3)require(update.race&&save.record(0,false,true).set(),"Three-lap record stopped saving");
            else require(!update.race&&save.record(0,false,true).seconds==priorTotal.seconds,"Non-three-lap race overwrote the three-lap record");
            DashboardState dashboard;dashboard.timed=true;dashboard.lap=1;dashboard.lapCount=laps;const auto image=renderDashboard(dashboard);uint64_t hash=14695981039346656037ull;
            for(auto byte:image.rgba){hash^=byte;hash*=1099511628211ull;}dashboards.insert(hash);
            require(field.reset(world),"Configured field restart failed");
            for(size_t slot=0;slot<field.size();++slot)require(field.vehicle(slot).race().lapCount==laps&&field.vehicle(slot).race().score.completedLaps==0&&!field.vehicle(slot).race().finished(),"Restart lost selected laps or retained finished score");
            totalTicks+=ticks;std::cout<<"OPTIONS laps="<<laps<<" racers="<<config.count<<" difficulty="<<config.difficulty<<" ticks="<<ticks<<'\n';
        }
        for(int invalid:{0,6}) {bool rejected=false;try{RaceFieldConfig config;config.laps=invalid;RaceField field(argv[1],route,course,config);}catch(const std::invalid_argument &){rejected=true;}require(rejected,"Invalid lap option accepted");}
        require(dashboards.size()==5&&finishedCars==10,"Lap HUD or roster configuration ignored options");
        std::cout<<"PASS1..5physical lap races,"<<finishedCars<<" finished AI racers,"<<totalTicks<<" ticks at120Hz;selected roster/difficulty,correct finish/standings/results,restart retention,5distinct cockpit lap labels,record isolation and invalid lap rejection\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
