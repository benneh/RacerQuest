// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "frontend_scene.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static AudioFrame packet(GarageWorkerSounds &workers,bool open,bool visible,bool audible) {
    AudioFrame f;f.volume=.7f;f.musicVolume=.8f;f.events.emit({170,6,.25f,1,true});SoundEvents pending;
    appendGarageWorkerAudio(f,pending,workers,open,visible,audible);applyMenuAudio(f,pending,true,audible);return f;
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"garage_audio_tests executable model-directory audio-fixture");const auto bank=loadEngineSoundBank(argv[3]);
        for(unsigned id:{49u,50u,51u}) {const auto &s=bank.sounds[id];require(s&&s->frames(),"Garage PCM missing");double e=0;for(float v:s->samples)e+=double(v)*v;require(e>0,"Garage PCM silent");}
        {
            GarageWorkerSounds q;q.record({49,6,.25f,.5f,false});require(!packet(q,true,false,true).events.count,"Loading chirp played early");
            q.beginFrame();q.record({51,6,.25f,.5f,true});q.record({-1});auto f=packet(q,true,true,true);
            require(f.garageContext&&f.menuContext&&f.musicVolume==0&&f.events.count==2&&f.events.sounds[0].sound==49&&f.events.sounds[1].sound==51,"Loop/state entry overwrote initial chirp");
            f=packet(q,true,true,true);require(f.events.count==1&&f.events.sounds[0].sound==51,"Initial chirp replayed");
            q.record({50,6,.25f,.5f,false});require(!packet(q,true,false,false).events.count,"Hidden worker sounded");
            f=packet(q,true,true,true);require(f.events.count==1&&f.events.sounds[0].sound==51,"Hidden chirp replayed");
            q.beginFrame();require(!packet(q,true,true,true).events.count,"Ended loop remains requested");
            GarageWorkerSounds unavailable;unavailable.record({49,6,.25f,.5f,false});packet(unavailable,true,true,false);
            require(!packet(unavailable,true,true,true).events.count,"Late audio output replayed chirp");
            GarageWorkerSounds abandoned;abandoned.record({50,6,.25f,.5f,false});packet(abandoned,false,false,false);
            require(!packet(abandoned,true,true,true).events.count,"Abandoned garage replayed chirp");
        }
        unsigned frames=0,chirps=0,loopFrames=0;double energy=0;
        for(unsigned hz:{72u,90u,120u}) {
            auto scene=loadFrontendGarage(argv[2],argv[1],0,4);AudioMixer mixer(bank,48000);
            const auto priorChirps=chirps;bool engineChanged=false;
            require(scene.engineResponse.worker>=0&&scene.workerSites.at(scene.engineResponse.worker)==0,"Garage engine controller is not its kind-zero worker");
            require(scene.engineResponse.targetHeader==1||scene.engineResponse.targetHeader==2||scene.engineResponse.targetHeader==5,"Garage engine target is invalid");
            const unsigned initial=unsigned(std::count_if(scene.workerBehavior.begin(),scene.workerBehavior.end(),[](const auto &b){return b.state==8;}));
            require(initial==3&&!packet(scene.workerSounds,true,false,true).events.count,"Initial crew/audio coverage differs");
            std::vector<float> output((48000/hz+1)*2);
            for(unsigned tick=0;tick<hz*12;++tick) {
                std::array<int,4> before;for(unsigned i=0;i<4;++i)before[i]=scene.workerBehavior[i].state;
                auto expectedEngine=scene.engineResponse;auto expectedRandom=scene.workerRandom;
                expectedEngine.advance(before.at(expectedEngine.worker),1.f/hz,expectedRandom);
                scene.advance(1.f/hz);unsigned expected=tick==0?initial:0;
                require(scene.engineResponse.power==expectedEngine.power&&scene.engineResponse.displayed==expectedEngine.displayed,"Garage engine update order or target differs");
                require(scene.engineResponse.displayed[scene.engineResponse.targetHeader==2?1:0]==.1f,"Working droid changed the other engine");
                engineChanged|=scene.engineResponse.power>.25f;
                for(unsigned i=0;i<4;++i)expected+=before[i]==7&&scene.workerBehavior[i].state==8;
                const bool expectedLoop=std::find(before.begin(),before.end(),8)!=before.end();auto f=packet(scene.workerSounds,true,true,true);unsigned actual=0,loops=0;
                for(unsigned i=0;i<f.events.count;++i) {
                    const auto &c=f.events.sounds[i];require((c.sound==49||c.sound==50||c.sound==51)&&c.priority==6&&c.pitch==.25f&&c.volume==.5f,"Original garage sound parameters/race isolation differ");
                    if(c.sound==51){require(c.loop,"Tool sound is not looping");++loops;}else{require(!c.loop,"Chirp loops");++actual;}
                }
                require(actual==expected&&loops==unsigned(expectedLoop),"Scene lost/duplicated/delayed worker requests");
                mixer.submit(f);mixer.render(output.data(),48000/hz);
                for(unsigned i=0;i<(48000/hz)*2;++i){require(std::isfinite(output[i])&&std::abs(output[i])<=1,"Invalid mixed PCM");energy+=double(output[i])*output[i];}
                ++frames;chirps+=actual;loopFrames+=loops;
                if(tick==hz) {
                    const auto random=scene.workerRandom.state;const auto clock=scene.time;const auto engine=scene.engineResponse;scene.advance(0);
                    require(scene.workerRandom.state==random&&scene.time==clock,"Paused audio RNG/time advanced");
                    require(scene.engineResponse.power==engine.power&&scene.engineResponse.displayed==engine.displayed,"Paused garage changed engine response");
                    auto hidden=packet(scene.workerSounds,true,false,false);mixer.submit(hidden);mixer.render(output.data(),128);
                    require(!mixer.activeVoices()&&!hidden.garageContext,"Focus loss retained garage voices");for(unsigned i=0;i<256;++i)require(output[i]==0,"Hidden garage audible");
                }
            }
            require(chirps-priorChirps>initial,"Garage audio test did not cover a complete repeated work cycle");
            require(engineChanged,"Working droid never powered up its engine");
            auto exit=packet(scene.workerSounds,false,false,true);SoundEvents click;click.emit(originalMenuSound(84));applyMenuAudio(exit,click,true,true);mixer.submit(exit);
            const auto ids=mixer.activeSoundIds();require(mixer.activeVoices()==1&&std::find(ids.begin(),ids.end(),84)!=ids.end(),"Worker sound leaked into regular menu");
            require(!packet(scene.workerSounds,true,true,true).events.count,"Cached garage replayed exit sounds");
        }
        require(chirps>=9&&loopFrames>100&&energy>1,"Incomplete or silent garage audio sequence");
        std::cout<<"PASS garage staging/initial/repeated/hidden/unavailable/abandoned sound gates; "<<frames<<" real scene frames at72/90/120Hz, "<<chirps<<" chirps, "<<loopFrames<<" loop requests; real PCM energy="<<energy<<"; focus/exit isolation\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
