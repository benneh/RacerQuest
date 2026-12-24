// SPDX-License-Identifier: AGPL-3.0-or-later
#include "shop_audio.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace rq;
void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==2||argc==4,"shop_audio_tests oracle [executable voice-fixture]");std::ifstream in(argv[1]);require(bool(in),"Missing oracle");
        std::string line;unsigned rows=0;
        while(std::getline(in,line)) {
            std::istringstream s(line);char kind;uint32_t flags;s>>kind>>flags;
            std::vector<ShopVoiceCue> calls;auto say=[&](const ShopVoiceCue &cue){calls.push_back(cue);};
            if(kind=='G') {
                int area;uint32_t expected;s>>area>>expected;originalShopGreeting(flags,area,say);
                require(flags==expected,"Greeting flags mismatch");
            }else if(kind=='I') {
                int screen;unsigned pilot;OriginalRandom random;uint32_t expected;
                s>>screen>>pilot>>random.state>>expected;
                originalShopPilotIdleVoice(pilot,flags,screen,random,say);
                require(random.state==expected,"Pilot idle RNG mismatch");
            }else {
                bool accepted;unsigned pilot;OriginalRandom random;uint32_t expected;int previous,state;
                s>>accepted>>pilot>>random.state>>previous>>expected>>state;
                const auto actual=originalShopTradeVoice(accepted,pilot,flags,random,say,previous);
                if(random.state!=expected||actual!=state)std::cerr<<"row "<<rows<<" random "<<random.state<<" expected "<<expected<<" state "<<actual<<" expected "<<state<<'\n';
                require(random.state==expected&&actual==state,"Trade random/animation state mismatch");
            }
            unsigned count;s>>count;require(count==calls.size(),"Shop dispatch count mismatch");
            for(const auto &actual:calls) {
                ShopVoiceCue expected;s>>expected.category>>expected.variant>>expected.random;
                for(auto &v:expected.lines)s>>v;
                require(actual.category==expected.category&&actual.variant==expected.variant&&actual.random==expected.random&&actual.lines==expected.lines,"Shop speech arguments mismatch");
            }
            require(bool(s),"Truncated shop oracle");++rows;
        }
        require(rows==2688,"Incomplete shop oracle");
        auto assets=std::make_shared<RaceVoiceAssets>();
        assets->catalog.sounds[2].resize(1);assets->catalog.sounds[2][0].resize(57,-1);
        auto tone=std::make_shared<PcmSound>();tone->sampleRate=22050;tone->channels=1;tone->samples.assign(22050,.25f);
        for(int i=1;i<=56;++i){assets->catalog.sounds[2][0][i]=200+i;assets->catalog.shopCooldown[i]=2;assets->bank.sounds[200+i]=tone;}
        assets->catalog.sounds[0].resize(23);
        for(unsigned pilot=0;pilot<23;++pilot) {
            auto &lines=assets->catalog.sounds[0][pilot];lines.resize(19,-1);
            for(int i:{1,2,3,5,6,8,9,14,18}){lines[i]=400+pilot*20+i;assets->bank.sounds[lines[i]]=tone;}
        }
        assets->durationMilliseconds.resize(1167,1000);
        ShopVoiceController shop;shop.bind(assets);std::array<int,16> playing;playing.fill(-1);
        require(shop.advance(0,0,false,playing).count==0,"Spoke before shop/audio ready");
        auto first=shop.advance(0,0,true,playing);require(first.count==1&&first.sounds[0].sound==201,"Missing first greeting");
        require(shop.advance(.01,0,true,playing).count==0,"Repeated greeting without entry");
        require(shop.trade(true,0,playing).count==0,"Trade ignored greeting cooldown");
        shop.advance(3,-1,false,playing);
        auto repeat=shop.advance(0,0,true,playing);require(repeat.count==1&&repeat.sounds[0].sound!=201,"Repeated first greeting");
        shop.advance(3,-1,false,playing);auto junk=shop.advance(0,2,true,playing);
        require(junk.count==1&&junk.sounds[0].sound==253,"Missing junkyard greeting");
        shop.advance(3,-1,false,playing);auto droid=shop.advance(0,1,true,playing);
        require(droid.count==1&&droid.sounds[0].sound==215,"Missing first pit-droid greeting");
        shop.advance(3,-1,false,playing);droid=shop.advance(0,1,true,playing);
        require(droid.count==1&&droid.sounds[0].sound!=215,"Repeated first pit-droid greeting");
        OriginalRandom ambientRandom;const std::array<int,5> ambientLines{48,49,50,34,43};
        require(shop.ambient(ambientLines,ambientRandom,playing).count==0,"Ambient speech interrupted greeting cooldown");
        shop.advance(10,1,true,playing);auto ambient=shop.ambient(ambientLines,ambientRandom,playing);
        require(ambient.count==1,"Missing ambient Watto speech");
        shop.advance(10,-1,false,playing);const auto seed=ambientRandom.state;
        require(shop.ambient(ambientLines,ambientRandom,playing).count==0&&ambientRandom.state==seed,"Ambient speech/RNG leaked outside shop");
        require(shop.pilotIdle(0,ambientRandom,playing).count==0&&ambientRandom.state==seed,"Pilot speech/RNG leaked outside shop");
        // Every pilot uses its own original category-0 lines. Seed 0 enters the
        // common phrase branch; dispatch must consume the same supplied RNG.
        for(unsigned pilot=0;pilot<23;++pilot) {
            shop.bind(assets);shop.advance(0,0,true,playing);shop.advance(10,0,true,playing);
            ambientRandom.state=0;auto speech=shop.pilotIdle(pilot,ambientRandom,playing);
            OriginalRandom expected;expected.state=0;for(int i=0;i<3;++i)expected.next();
            require(speech.count==1&&speech.sounds[0].sound>=int(400+pilot*20)&&speech.sounds[0].sound<int(420+pilot*20),"Wrong pilot idle voice");
            require(ambientRandom.state==expected.state,"Pilot phrase choice used a different RNG");
            ambientRandom.state=0;require(shop.pilotIdle(pilot,ambientRandom,playing).count==0,"Pilot idle ignored cooldown");
            shop.advance(10,0,false,playing);ambientRandom.state=0;
            require(shop.pilotIdle(pilot,ambientRandom,playing).count==0&&ambientRandom.state==0,"Unfocused pilot speech/RNG leaked");
        }
        shop.bind(assets);shop.advance(0,2,true,playing);shop.advance(10,2,true,playing);
        require(shop.ambient(ambientLines,ambientRandom,playing).count==1,"Junkyard dropped Watto ambient speech");
        shop.advance(10,2,true,playing);ambientRandom.state=0;
        require(shop.pilotIdle(0,ambientRandom,playing).count==1,"Junkyard dropped pilot idle speech");
        shop.advance(10,2,true,playing);
        require(shop.trade(true,0,playing).count>0,"Junkyard dropped trade replies");
        // Real mixer render: the greeting survives following frames, but cannot leak out of shop.
        AudioMixer mixer(assets->bank,48000);AudioFrame frame;frame.volume=1;frame.shopContext=true;
        applyMenuAudio(frame,first,true,true);mixer.submit(frame);float pcm[2048];mixer.render(pcm,1024);
        require(std::any_of(std::begin(pcm),std::end(pcm),[](float x){return x>.01f;}),"Greeting PCM silent");
        frame.events={};mixer.submit(frame);require(mixer.activeVoices()==1,"Greeting cut off next frame");
        frame.shopContext=false;mixer.submit(frame);require(!mixer.activeVoices(),"Watto leaked into ordinary settings menu");
        std::cout<<rows<<" original shop dispatch cases; greeting/cooldown/context/PCM checks passed\n";
        if(argc==4) {
            auto owned=loadRaceVoiceAssets(argv[2],argv[3]);
            std::ifstream expected(std::string(argv[3])+"/expected.txt");
            int id;unsigned rate,channels;uint64_t frames,hash;std::string name;unsigned verified=0;
            while(expected>>id>>rate>>channels>>frames>>hash>>name) {
                bool shopSound=false;
                for(int line=1;line<=56;++line)shopSound|=owned->catalog.resolve(2,0,line)==id;
                for(int pilot=0;pilot<23;++pilot)for(int line:{1,2,3,5,6,8,9,14,18})shopSound|=owned->catalog.resolve(0,pilot,line)==id;
                if(!shopSound)continue;
                const auto &sound=owned->bank.sounds.at(id);require(bool(sound),"Missing owned shop PCM");
                require(sound->sampleRate==rate&&sound->channels==channels&&sound->frames()==frames,"Shop PCM format mismatch");
                uint64_t actual=14695981039346656037ull;
                for(float sample:sound->samples) {
                    uint16_t bits=uint16_t(int16_t(sample*32768.f));
                    actual=(actual^(bits&255))*1099511628211ull;actual=(actual^(bits>>8))*1099511628211ull;
                }
                require(actual==hash,"Owned shop PCM differs from independent decoder");++verified;
            }
            require(verified>70,"Incomplete shop PCM fixture");
            shop.bind(owned);shop.advance(10,-1,false,playing);
            auto speech=shop.advance(0,0,true,playing);require(speech.count==1,"Owned greeting not dispatched");
            AudioMixer real(owned->bank,48000);AudioFrame f;f.volume=1;f.shopContext=true;
            applyMenuAudio(f,speech,true,true);real.submit(f);double energy=0;
            for(int i=0;i<100;++i){real.render(pcm,1024);for(float sample:pcm)energy+=sample*sample;}
            require(energy>1,"Owned greeting mix silent");
            std::cout<<verified<<" owned shop/pilot WAVs match independent PCM hashes; real greeting mixed, energy="<<energy<<'\n';
        }
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
