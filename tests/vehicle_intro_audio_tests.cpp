// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "frontend_scene.hpp"
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static AudioFrame packet(SoundEvents &pending,bool audible,bool rewind=false) {
    AudioFrame frame;frame.active=true;frame.events.emit({170,8,.25f,1,true});
    applyVehicleIntroMenuAudio(frame,pending,audible,rewind);return frame;
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"vehicle_intro_audio_tests models executable audioFixture");
        const auto ids=frontendMenuSoundIds();
        require(ids.size()==26&&std::count(ids.begin(),ids.end(),79)==1&&std::count(ids.begin(),ids.end(),143)==1,"Menu preload omitted/duplicated hologram or title music loop");
        const auto bank=loadEngineSoundBank(argv[3],nullptr,ids);
        require(bank.sounds[79]&&bank.sounds[79]->frames()&&!originalMusicSound(79),"Hologram PCM missing or grouped as music");
        std::vector<float> pcm(2048);double energy=0;unsigned frames=0,loopFrames=0,quietFrames=0;
        for(unsigned hz:{72u,90u,120u})for(bool tournament:{false,true})for(uint32_t mask:{0x22e01u,0x780000u}) {
            auto scene=loadFrontendVehicleIntro(argv[1],argv[2],tournament,mask);
            AudioMixer mixer(bank,48000);
            require(!scene.takeAudioReset(false),"Unpresented intro consumed audio rewind");
            require(scene.takeAudioReset(true)&&!scene.takeAudioReset(true),"Intro rewind omitted/replayed");
            SoundEvents old;old.emit({183,7,.25f,1,false});old.emit(originalMenuSound(79));
            auto prior=packet(old,true);mixer.submit(prior);require(mixer.activeVoices()==2,"Failed to establish old intro voices");
            SoundEvents none;auto reset=packet(none,true,true);mixer.submit(reset);
            require(!mixer.activeVoices()&&reset.resetVoices,"Same-context original rewind retained prior voices");
            while(!scene.timeline.done) {
                scene.advance(1.f/hz);auto pending=scene.sounds;scene.sounds={};
                const bool hologram=scene.frame.drawPlanet;
                require(pending.count==unsigned(hologram),"Intro sound dispatch disagrees with hologram visibility");
                auto frame=packet(pending,true,scene.takeAudioReset(true));
                require(!pending.count&&frame.menuContext&&frame.vehicleIntroContext&&frame.musicVolume==0&&!frame.resetVoices,"Intro routing lost drain/context/music/reset gate");
                for(unsigned i=0;i<frame.events.count;++i) {
                    const auto &sound=frame.events.sounds[i];const auto original=originalMenuSound(79);
                    require(sound.sound==original.sound&&sound.priority==original.priority&&sound.pitch==original.pitch&&sound.volume==original.volume&&sound.loop,"Hologram request differs from original menu sound");
                }
                mixer.submit(frame);mixer.render(pcm.data(),48000/hz);++frames;
                for(unsigned i=0;i<2*(48000/hz);++i){require(std::isfinite(pcm[i]),"Nonfinite intro PCM");energy+=double(pcm[i])*pcm[i];}
                if(hologram){++loopFrames;require(mixer.activeVoices()==1,"Intro loop duplicated or race audio leaked");}
                else ++quietFrames;
                if(frames%hz==0) {
                    SoundEvents hidden;hidden.emit(originalMenuSound(79));auto paused=packet(hidden,false,true);
                    mixer.submit(paused);mixer.render(pcm.data(),128);
                    require(!hidden.count&&!paused.active&&!paused.vehicleIntroContext&&!paused.resetVoices&&!mixer.activeVoices(),"Focus/loading silence retained intro voice/reset");
                    for(unsigned i=0;i<256;++i)require(pcm[i]==0,"Hidden intro produced audio");
                }
            }
            // Exit to an ordinary menu and to the race must remove this loop immediately.
            for(bool menu:{true,false}) {
                SoundEvents loop;loop.emit(originalMenuSound(79));mixer.submit(packet(loop,true));
                SoundEvents next;AudioFrame exit;applyMenuAudio(exit,next,menu,true);exit.active=true;
                mixer.submit(exit);require(!mixer.activeVoices(),"Intro loop leaked across exit");
            }
            auto skipped=loadFrontendVehicleIntro(argv[1],argv[2],tournament,mask);skipped.advance(0,true);
            auto sounds=skipped.sounds;auto silent=packet(sounds,false);mixer.submit(silent);
            require(skipped.timeline.done&&!silent.events.count&&!mixer.activeVoices(),"Skipped intro replayed audio");
        }
        require(loopFrames&&quietFrames&&energy>0,"Incomplete/silent intro audio coverage");
        std::cout<<"PASS12owned intro scenes,"<<frames<<" mixer frames at72/90/120Hz,"<<loopFrames<<" hologram loop requests,"<<quietFrames<<" faded frames,PCM energy="<<energy<<"; single rewind, same-context reset, race/menu isolation, focus silence and skip\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
