// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "frontend_taunt.hpp"
#include <iostream>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static AudioFrame packet(SoundEvents &pending,bool audible) {
    AudioFrame f;f.volume=.7f;f.musicVolume=.6f;f.events.emit({170,8,.25f,1,true});
    applyTauntMenuAudio(f,pending,audible);return f;
}
int main(int argc,char **argv) {
    try {
        require(argc==3,"taunt_audio_tests executable audioFixture");const auto meta=readFrontendTauntMetadata(argv[1]);
        const auto ids=frontendTauntSoundIds();require(ids.size()==24&&ids[0]==27&&ids[1]==183&&ids.back()==205,"Incomplete taunt preload IDs");
        const auto bank=loadEngineSoundBank(argv[2],nullptr,ids);std::vector<float> pcm(9600);double energy=0;unsigned frames=0,voices=0;
        for(int id:ids) {
            require(bank.sounds[id]&&bank.sounds[id]->frames()&&!originalMusicSound(id),"Missing/misclassified taunt PCM");
            AudioMixer mixer(bank,48000);SoundEvents pending;pending.emit({id,7,id==27?.05f:.25f,1,false});auto f=packet(pending,true);
            mixer.submit(f);mixer.render(pcm.data(),4800);double e=0;for(float v:pcm)e+=double(v)*v;
            require(e>0,"A taunt clip is silent");energy+=e;
        }
        for(unsigned hz:{72u,90u,120u})for(unsigned pilot=0;pilot<23;++pilot) {
            FrontendTauntState state;AudioMixer mixer(bank,48000);unsigned spoken=0;
            while(!state.done) {
                auto frame=state.advance(meta,pilot,(pilot+7)%23,1.f/hz);auto pending=frame.sounds;
                auto f=packet(pending,true);require(!pending.count&&f.menuContext&&f.tauntContext&&f.musicVolume==0,"Taunt packet retained stale events or menu music");
                for(unsigned n=0;n<f.events.count;++n) {
                    const auto &s=f.events.sounds[n];require(s.sound==27||(s.sound>=183&&s.sound<=205),"Race voice leaked into taunt context");
                    spoken+=s.sound!=27;
                }
                mixer.submit(f);mixer.render(pcm.data(),48000/hz);++frames;
                if(frames%hz==0) {
                    SoundEvents hidden;hidden.emit({183,7,.25f,1,false});const auto muted=packet(hidden,false);mixer.submit(muted);mixer.render(pcm.data(),128);
                    require(!hidden.count&&!muted.active&&!muted.tauntContext&&!mixer.activeVoices(),"Focus loss retained taunt sound");
                    for(unsigned i=0;i<256;++i)require(pcm[i]==0,"Hidden taunt produced PCM");
                }
            }
            require(spoken==2,"Taunt scene speech replayed or was omitted");voices+=spoken;
            SoundEvents click;click.emit(originalMenuSound(84));AudioFrame exit;applyMenuAudio(exit,click,true,true);mixer.submit(exit);
            const auto playing=mixer.activeSoundIds();require(mixer.activeVoices()==1&&std::find(playing.begin(),playing.end(),84)!=playing.end(),"Taunt exit retained loop or speech");
            SoundEvents none;auto fresh=packet(none,true);require(!fresh.events.count,"Taunt reentry replayed old speech");
        }
        std::cout<<"PASS24owned taunt PCM clips,nonzero energy="<<energy<<", "<<frames<<" timer/mixer frames and"<<voices<<" speech requests at72/90/120Hz;race isolation,focus silence,exit and no delayed replay\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
