// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include "racer_data.hpp"
#include <iostream>
#include <stdexcept>
namespace rq {
struct FlameIntegrationTest {
    static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
    static void running(RaceField &field) {
        for(auto &car:field.cars){car.timedRace.clock.flags=1;car.timedRace.clock.time=20;car.timedRace.score.totalTime=30;
            car.motion.speed.flags0=(car.motion.speed.flags0&~0x780fu)|2;car.motion.speed.flags1=0;car.needsReset=false;}
    }
    static int run(const std::string &exe,const std::string &assets) {
        auto track=loadTrack(assets,115,74);CollisionWorld collision(track.collision);TrackQueries world(collision);
        auto route=std::make_shared<TrackRoute>(track.route,collision);auto course=readCourseRaceInfo(exe,115,74);
        RaceFieldConfig config;config.pilot=0;config.count=2;
        bool found=false;
        for(unsigned seed=1;seed<1024;++seed){OriginalRandom r{seed};const auto roster=originalSinglePlayerRoster(0,course.favorite,2,0,r);
            if(std::any_of(roster.begin(),roster.end(),[](const auto &entry){return entry.pilot==2&&!entry.ownership.local;})){config.seed=seed;found=true;break;}}
        require(found,"No two-pod Sebulba fixture roster");
        RaceField field(exe,route,course,config);require(field.reset(world),"Flame fixture failed to reset");running(field);
        unsigned source=0;while(field.entries[source].pilot!=2)++source;const unsigned target=unsigned(field.local);
        auto &attacker=field.cars[source];auto &victim=field.cars[target];attacker.speed=300;attacker.timedRace.score.completedLaps=2;
        victim.position=attacker.position+attacker.orientation.right*20+attacker.forward;
        std::vector<ProximityPod> peers;unsigned self=0;
        for(unsigned i=0;i<field.spawn.order.size();++i){const auto slot=field.spawn.order[i];if(unsigned(slot)==source)self=i;peers.push_back({field.cars[slot].position,field.cars[slot].motion.speed.flags0,false});}
        AiDrivingInput ai;ai.pacing.flags0=attacker.motion.speed.flags0;ai.pacing.rank=2;ai.pacing.trackLength=route->progress.length;
        ai.pacing.level=1;ai.pacing.spread=20;ai.trackScript=field.settings.script;ai.nearbyPods=&peers;ai.self=int(self);
        field.flames->beginStep(1./120);attacker.prepareAutopilotStep(ai,1./120,&field.random);
        require(field.flames->alive(source,0),"Actual vehicle AI did not allocate a flame");
        const auto sounds=attacker.takeSoundEvents();require(sounds.count==2&&sounds.sounds[0].request.sound==135&&sounds.sounds[1].request.sound==136&&sounds.sounds[0].request.followsSource&&sounds.sounds[1].request.priority==7,"AI flame sounds did not reach the vehicle event queue");
        field.updateFlameEffects(1./120);
        require(std::any_of(victim.heat.engineStatus.begin(),victim.heat.engineStatus.end(),[](auto s){return s&8;}),"Actual race-field flame did not ignite its target");
        const auto damage=victim.engineDamage.totalDamage;victim.prepareStep({},1./120,&field.random);
        require(victim.engineDamage.totalDamage>damage,"Flame ignition did not feed existing engine fire damage");
        const auto rng=field.random.state;const auto status=victim.heat.engineStatus;
        for(unsigned i=0;i<100;++i)field.presentFlames(float(i%10)/10);
        require(field.random.state==rng&&victim.heat.engineStatus==status,"Presentation changed damage or gameplay RNG");
        attacker.needsReset=true;attacker.routeValid=true;require(attacker.beginRecovery(world),"Flame source recovery failed");
        require(!field.flames->alive(source,attacker.recoveryEvents)&&attacker.flameTimer==60,"Recovery retained flame ownership or the old timer");
        config.pilot=2;RaceField player(exe,route,course,config);require(player.reset(world),"Player-taunt fixture failed to reset");running(player);
        auto &local=player.cars[player.local];unsigned voices=0;
        local.setSpeechHandler([&](const std::array<int,5> &,OriginalRandom &,Vec3){++voices;return OriginalSoundRequest{42,5,0,1,false,true,50,500};});
        DrivingInput input;input.taunt=true;local.prepareStep(input,1./120,&player.random);
        require(voices==1&&player.flames->alive(unsigned(player.local),0),"Actual player taunt failed to bind voice and flame");
        const auto events=local.takeSoundEvents();require(events.count==3&&events.sounds[0].request.sound==135&&events.sounds[2].request.sound==42,"Player flame/voice dispatch order changed");
        local.motion.speed.flags0|=0x4000;local.prepareStep(input,1./120,&player.random);require(voices==1,"Recovering player emitted a taunt");
        // The unlock-independent menu route intentionally uses untimed practice.
        SmokePool practicePool;PracticeVehicle practice(readPodStats(exe,2),readPodVisualOffsets(exe,2),route);
        practice.setPilot(2);practice.setFlamePool(practicePool);
        const auto start=routePoseAtOffset(route->route,initRoute(route->route),0);
        require(practice.reset(world,start.position,start.forward,false),"Untimed Sebulba failed to reset");
        practice.setSpeechHandler([](const std::array<int,5> &,OriginalRandom &,Vec3){return OriginalSoundRequest{42,6,.23f,1,false};});
        practice.step(world,input,1./120);
        require(!practice.timed&&std::any_of(practicePool.states.begin(),practicePool.states.end(),[](const auto &s){return s.active&&s.type==8;}),"Untimed test-drive taunt did not allocate a flame");
        const auto practiceSounds=practice.takeSoundEvents();bool ignition=false,burn=false;
        for(unsigned i=0;i<practiceSounds.count;++i){ignition|=practiceSounds.sounds[i].request.sound==135;burn|=practiceSounds.sounds[i].request.sound==136;}
        require(ignition&&burn,"Untimed test drive lost flame sound requests");
        std::cout<<"PASS untimed standalone Sebulba step allocates flame and queues sounds135/136\n";
        std::cout<<"PASS controlled-pose actual vehicle/field AI allocation,audio queue,target ignition and existing fire damage;presentation cannot alter gameplay RNG/status;recovery retirement and local taunt/voice/flame order. Not a whole-race,GLES or Touch test\n";
        return 0;
    }
};
}
int main(int argc,char **argv){try{if(argc!=3)throw std::runtime_error("flame_integration_tests executable assets");return rq::FlameIntegrationTest::run(argv[1],argv[2]);}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
