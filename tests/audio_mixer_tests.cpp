// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "spatial_audio.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <thread>
using namespace rq;
void require(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}
AudioFrame frame(int id = 170, float pitch = .25f, bool loop = true) {
    AudioFrame out;
    out.active = true;
    out.volume = 1;
    out.events.count = 1;
    out.events.sounds[0] = {id, 6, pitch, 1, loop};
    return out;
}
int main(int argc, char **argv) {
    try {
        EngineSoundBank bank;
        {
            const auto slow=menuSwingSound(0,2.5f), fast=menuSwingSound(1,6);
            require(slow.pitch<fast.pitch && slow.volume<fast.volume && !fast.loop,"Swing dynamics missing");
            auto swing=[&](OriginalSoundRequest sound, bool menu, float volume) {
                AudioMixer mixer(bank,48000);
                AudioFrame packet;
                packet.menuContext=menu;
                packet.active=true;
                packet.volume=volume;
                packet.musicVolume=0;
                packet.events.emit(sound);
                std::array<double,2> energy{};
                std::array<float,960> samples;
                // Allow the 520 ms recordings to finish at the slowest pitch.
                for(int i=0;i<65;++i) {
                    mixer.submit(packet);
                    packet.events={};
                    mixer.render(samples.data(),480);
                    for(unsigned j=0;j<samples.size();++j) {
                        require(std::isfinite(samples[j]) && std::abs(samples[j])<1,"Invalid swing sample");
                        energy[j%2]+=samples[j]*samples[j];
                    }
                }
                require(!mixer.activeVoices(),"Swing sound failed to finish");
                return energy;
            };
            const auto left=swing(slow,true,1),right=swing(fast,true,1);
            require(left[0]>left[1] && left[1]>0 && right[1]>right[0] && right[1]>left[0],"Swing pan or gain");
            require(swing(fast,true,0)[1]==0 && swing(fast,false,1)[1]==0,"Swing leaked into mute or driving");
            // Compare consecutive waveforms at identical speed and pan. Keep
            // the mixer warm so the initial gain ramp cannot mask a repeat.
            AudioMixer repeated(bank,48000);
            AudioFrame menu;
            menu.menuContext=menu.active=true;
            menu.volume=1;
            std::array<float,960> block{};
            std::vector<float> previous;
            for(int pass=-1;pass<24;++pass) {
                if(pass>=0) menu.events.emit(fast);
                std::vector<float> current;
                for(int tick=0;tick<65;++tick) {
                    repeated.submit(menu);
                    menu.events={};
                    repeated.render(block.data(),480);
                    if(tick<25) current.insert(current.end(),block.begin(),block.end());
                }
                require(!repeated.activeVoices(),"Swing did not finish before the next test");
                if(pass>=0) require(current!=previous,"Consecutive swings replayed the same recording");
                previous=std::move(current);
            }
            std::cout<<"PASS stereo menu swing, speed response, one-shot tail and effects mute\n";
        }
        auto tone = std::make_shared<PcmSound>();
        tone->sampleRate = 22050;
        tone->channels = 1;
        for (int i = 0; i < 22050; ++i)
            tone->samples.push_back(float(.5 * std::sin(2 * 3.141592653589793 * 440 * i / 22050)));
        bank.sounds[170] = tone;
        bank.sounds[84] = tone;
        bank.sounds[5] = tone;
        bank.sounds[161] = tone;
        bank.sounds[143] = tone;
        {
            AudioMixer continuous(bank,48000),transition(bank,48000);MusicState music;
            std::vector<float> reference(800),changed(800);double energy=0;
            for(unsigned i=0;i<120;++i) {
                AudioFrame packet;packet.volume=0;SoundEvents pending;
                applyMenuAudio(packet,pending,true,true);applyFrontendMusicAudio(packet,music,true,true,.7f,1./120);
                continuous.submit(packet);packet.vehicleIntroContext=i>=60;transition.submit(packet);
                continuous.render(reference.data(),400);transition.render(changed.data(),400);
                for(unsigned n=0;n<800;++n){require(reference[n]==changed[n],"Frontend scene change restarted music PCM or gain");energy+=double(changed[n])*changed[n];}
            }
            require(energy>1,"Effects mute also silenced front-end music");
            for(unsigned i=0;i<120;++i){AudioFrame packet;packet.vehicleIntroContext=true;SoundEvents pending;applyMenuAudio(packet,pending,true,true);applyFrontendMusicAudio(packet,music,false,true,.7f,1./120);transition.submit(packet);transition.render(changed.data(),400);}
            require(music.mode==0&&music.queued==-1&&transition.activeVoices()==0,"Frontend music fade tail did not expire");
            AudioFrame paused;SoundEvents pending;applyMenuAudio(paused,pending,true,true);applyFrontendMusicAudio(paused,music,false,false,.7f,1./120);transition.submit(paused);transition.render(changed.data(),400);
            require(std::all_of(changed.begin(),changed.end(),[](float f){return f==0;}),"VR pause retained frontend audio");
            require(!paused.frontendMusicContext&&paused.musicVolume==0&&music.queued==-1,"Pause retained frontend music state");
            std::cout<<"PASS frontend music PCM continuity through scene change,independent volume,source fade tail and pause isolation\n";
        }
        {
            AudioMixer contexts(bank, 48000);
            contexts.submit(frame(170, .25f, false));
            SoundEvents clicks;clicks.emit(originalMenuSound(84));
            auto menu = frame(170);applyMenuAudio(menu, clicks, true, true);
            require(menu.events.count==1 && menu.events.sounds[0].sound==84 && clicks.count==0,
                    "Menu retained racing events or did not drain clicks");
            contexts.submit(menu);
            auto ids=contexts.activeSoundIds();
            require(contexts.activeVoices()==1 && std::find(ids.begin(),ids.end(),84)!=ids.end(),
                    "Race one-shot leaked into menu");
            menu.events={};contexts.submit(menu);
            require(contexts.activeVoices()==1,"Next menu frame cut off click");
            contexts.submit(frame());ids=contexts.activeSoundIds();
            require(contexts.activeVoices()==1 && std::find(ids.begin(),ids.end(),84)==ids.end(),
                    "Menu sound leaked into racing");
            clicks.emit(originalMenuSound(77));applyMenuAudio(menu,clicks,true,false);
            require(!menu.active&&menu.events.count==0&&clicks.count==0,"Focus loss retained click");
            clicks.emit(originalMenuSound(88));auto race=frame();applyMenuAudio(race,clicks,false,true);
            require(race.events.count==1&&race.events.sounds[0].sound==170&&clicks.count==0,
                    "Leaving menu delivered stale click or changed engine event");
            auto podium=frame(5);podium.menuContext=podium.ceremonyContext=true;
            contexts.submit(menu);contexts.submit(podium);ids=contexts.activeSoundIds();
            require(contexts.activeVoices()==1&&std::find(ids.begin(),ids.end(),5)!=ids.end()&&
                    std::find(ids.begin(),ids.end(),84)==ids.end(),"Entering ceremony retained prior menu voice");
            auto nextMenu=frame(84,.25f,false);nextMenu.menuContext=true;contexts.submit(nextMenu);ids=contexts.activeSoundIds();
            require(contexts.activeVoices()==1&&std::find(ids.begin(),ids.end(),5)==ids.end(),"Ceremony loop leaked into next menu");
            contexts.submit(podium);std::vector<float> muted(9600);podium.active=false;podium.events={};contexts.submit(podium);
            contexts.render(muted.data(),4800);
            require(std::abs(muted.back())<.0001f,"Hidden ceremony did not fade to silence");
            bool started=false;SoundEvents unlockPending;AudioFrame unlock;unlock.musicVolume=.4f;
            applyUnlockMenuAudio(unlock,unlockPending,false,started);
            require(!started&&!unlock.active&&!unlock.events.count&&unlock.musicVolume==0,"Hidden unlock consumed its music cue");
            unlock.musicVolume=.4f;applyUnlockMenuAudio(unlock,unlockPending,true,started);
            require(started&&unlock.menuContext&&unlock.unlockContext&&unlock.musicVolume==.4f&&unlock.events.count==1,"Unlock cue was muted by menu music policy");
            const auto cue=unlock.events.sounds[0];require(cue.sound==161&&cue.priority==7&&cue.pitch==.25f&&cue.volume==.8f&&!cue.loop,"Original unlock request differs");
            contexts.submit(unlock);ids=contexts.activeSoundIds();
            require(contexts.activeVoices()==1&&std::find(ids.begin(),ids.end(),161)!=ids.end(),"Entering unlock retained previous sound context");
            applyUnlockMenuAudio(unlock,unlockPending,true,started);require(!unlock.events.count,"Unlock music replayed on next frame");
            contexts.submit(nextMenu);ids=contexts.activeSoundIds();require(std::find(ids.begin(),ids.end(),161)==ids.end(),"Unlock cue leaked into standings");
            std::cout<<"PASS unlock cue161 timing/request, menu music volume and entry/exit isolation\n";
        }
        if(argc==3) {
            std::ifstream fixtures(argv[2]);int volume,id,priority,loop;float pitch,gain;unsigned count=0;
            while(fixtures>>volume>>id>>priority>>pitch>>gain>>loop) {
                const auto request=originalMenuSound(id,float(volume)/255);
                require(request.sound==id&&request.priority==priority&&request.pitch==pitch&&
                        std::abs(request.volume-gain)<1e-6f&&request.loop==bool(loop),
                        "Original UI sound request differs");++count;
            }
            require(count==75,"Missing original UI fixtures");
            std::cout<<"PASS 75 original UI sound requests and menu/race context isolation\n";
        }
        for (unsigned rate : {44100, 48000, 96000}) {
            for (float pitch : {.0125f, .125f, .25f, .5f}) {
                AudioMixer mixer(bank, rate);
                std::vector<float> output(rate * 2);
                int crossings = 0;
                float previous = 0;
                for (int tenth = 0; tenth < 20; ++tenth) {
                    mixer.submit(frame(170, pitch));
                    mixer.render(output.data(), rate / 10);
                    for (unsigned i = 0; i < rate / 10; ++i) {
                        float value = output[i * 2];
                        require(std::isfinite(value) && std::abs(value) <= 1 && value == output[i * 2 + 1],
                                "Invalid mono output");
                        if (tenth >= 10 && previous <= 0 && value > 0)
                            ++crossings;
                        previous = value;
                    }
                }
                require(std::abs(crossings - int(440 * std::max(.1f, pitch * 4))) <= 1,
                        "Resampling pitch or loop continuity differs");
                require(mixer.activeVoices() == 1, "Repeated loop packets restarted/duplicated voices");
                mixer.submit({});
                mixer.render(output.data(), rate / 5);
                require(mixer.activeVoices() == 0 && std::abs(output[rate / 5 * 2 - 1]) < .00001f,
                        "Pause did not fade to silence");
            }
        }
        AudioMixer once(bank, 48000);
        once.submit(frame(170, .25f, false));
        std::vector<float> output(48000 * 2);
        AudioFrame empty;
        empty.active = true;
        empty.volume = 1;
        for (int i = 0; i < 11; ++i) {
            once.render(output.data(), 4800);
            once.submit(empty);
        }
        require(once.activeVoices() == 0, "One shot did not terminate at EOF");
        AudioMixer lease(bank, 48000);
        lease.submit(frame());
        lease.render(output.data(), 48000);
        require(lease.activeVoices() == 0 && output.back() == 0, "Stalled producer left looping sound");
        lease.submit(frame());
        lease.render(output.data(), 4800);
        lease.render(output.data(), 12000, false);
        require(lease.activeVoices() == 0, "Focus loss did not stop sound");
        auto stereo = std::make_shared<PcmSound>();
        stereo->sampleRate = 48000;
        stereo->channels = 2;
        stereo->samples = {.25f, -.5f, .25f, -.5f};
        bank.sounds[170] = stereo;
        AudioMixer pan(bank, 48000);
        pan.submit(frame());
        pan.render(output.data(), 4800);
        require(std::abs(output[9598] - .0875f) < .00002f && std::abs(output[9599] + .175f) < .00002f,
                "Stereo channels or gain changed");
        bank.sounds[148] = stereo;
        AudioMixer musicOnly(bank, 48000);
        auto musicFrame = frame(148);
        musicFrame.volume = 0;
        musicFrame.musicVolume = 1;
        musicOnly.submit(musicFrame);
        musicOnly.render(output.data(), 4800);
        require(std::abs(output[9598] - .0875f) < .00002f, "Effects mute also muted music");
        musicFrame.musicVolume = 0;
        musicFrame.volume = 1;
        musicOnly.submit(musicFrame);
        musicOnly.render(output.data(), 4800);
        require(std::abs(output[9598]) < .00002f, "Music mute did not isolate music");
        auto mono = std::make_shared<PcmSound>();
        mono->sampleRate = 48000;
        mono->channels = 1;
        mono->samples = {.5f, .5f, .5f, .5f};
        bank.sounds[166] = mono;
        AudioMixer nearest(bank, 48000);
        auto rivals = frame(166);
        rivals.events.sounds[0].pan = -1;
        rivals.events.sounds[1] = rivals.events.sounds[0];
        rivals.events.sounds[1].pan = 1;
        rivals.events.sounds[1].volume = .5f;
        rivals.events.count = 2;
        nearest.submit(rivals);
        nearest.render(output.data(), 4800);
        require(nearest.activeVoices() == 1 && output[9598] > .174f && std::abs(output[9599]) < .00001f,
                "Quieter same-frame loop displaced the louder source");
        std::swap(rivals.events.sounds[0], rivals.events.sounds[1]);
        nearest.submit(rivals);
        nearest.render(output.data(), 4800);
        require(output[9598] > .174f && std::abs(output[9599]) < .00001f,
                "Loop arbitration depends on source order");
        rivals.events.sounds[0].volume = .6f;
        rivals.events.sounds[0].pan = -1;
        rivals.events.sounds[1].volume = .599998f;
        rivals.events.sounds[1].pan = 1;
        nearest.submit(rivals);
        nearest.render(output.data(), 4800);
        require(output[9599] > .104f && std::abs(output[9598]) < .00002f,
                "Original quantized-gain loop tie did not favor the later request");
        auto gains = originalPanGains(.5f);
        require(std::abs(gains[0] - 1.f / 3) < .000001f && gains[1] == 1, "Original pan law changed");
        AudioQueue queue;
        AudioFrame packet;
        for (int i = 0; i < 255; ++i)
            require(queue.push(frame()), "Queue lost capacity");
        require(!queue.push(frame()), "Full queue overwrote events");
        for (int i = 0; i < 255; ++i)
            require(queue.pop(packet), "Queue lost entries");
        require(!queue.pop(packet), "Empty queue returned data");
        std::atomic<bool> mismatch{false};
        std::thread consumer([&] {
            for (unsigned i = 0; i < 100000; ++i) {
                AudioFrame value;
                while (!queue.pop(value))
                    std::this_thread::yield();
                if (value.events.sounds[0].sound != int(i))
                    mismatch.store(true);
            }
        });
        for (unsigned i = 0; i < 100000; ++i) {
            auto value = frame(int(i));
            while (!queue.push(value))
                std::this_thread::yield();
        }
        consumer.join();
        require(!mismatch.load(), "Concurrent queue order corrupted");
        if (argc >= 2) {
            auto owned = loadEngineSoundBank(argv[1]);
            for(int id:{135,136}) {
                require(owned.sounds[id]&&owned.sounds[id]->frames(),"Missing original flame attack PCM");
                AudioMixer flame(owned,48000);flame.submit(frame(id,.25f,false));
                std::vector<float> samples(48000);flame.render(samples.data(),24000);double energy=0;
                for(float value:samples){require(std::isfinite(value)&&std::abs(value)<=1,"Invalid flame PCM output");energy+=double(value)*value;}
                require(energy>1e-5,"Original flame sound mixed silently");
            }
            std::cout<<"Owned flame PCM: sounds135/136 loaded and mixed as finite,non-silent one-shots\n";
            {
                auto theme=loadEngineSoundBank(argv[1],nullptr,{143});require(theme.sounds[143]&&theme.sounds[143]->frames(),"Missing original frontend music143");
                AudioMixer mixer(theme,48000);MusicState state;std::vector<float> samples(800);double energy=0;
                for(unsigned i=0;i<120;++i){AudioFrame packet;packet.volume=0;SoundEvents pending;applyMenuAudio(packet,pending,true,true);applyFrontendMusicAudio(packet,state,true,true,.6f,1./120);mixer.submit(packet);mixer.render(samples.data(),400);for(float s:samples){require(std::isfinite(s)&&std::abs(s)<=1,"Invalid frontend PCM output");energy+=double(s)*s;}}
                require(energy>0,"Owned frontend music PCM is silent");
                for(unsigned i=0;i<30;++i){AudioFrame packet;packet.volume=1;SoundEvents pending;applyMenuAudio(packet,pending,true,true);applyFrontendMusicAudio(packet,state,true,true,0,1./120);mixer.submit(packet);mixer.render(samples.data(),400);}
                require(std::abs(samples.back())<1e-6,"Music mute did not silence owned frontend theme");
                std::cout<<"PASS owned frontend music143 PCM with effects muted,energy="<<energy<<" and independent music mute\n";
            }
            {
                require(owned.sounds[161]&&owned.sounds[161]->frames(),"Missing original unlock PCM");
                AudioMixer unlockMixer(owned,48000);AudioFrame packet;packet.musicVolume=.6f;SoundEvents pending;bool started=false;
                double energy=0;
                for(unsigned i=0;i<120;++i){applyUnlockMenuAudio(packet,pending,true,started);unlockMixer.submit(packet);unlockMixer.render(output.data(),400);
                    for(unsigned j=0;j<800;++j){require(std::isfinite(output[j]),"Invalid original unlock PCM output");energy+=double(output[j])*output[j];}}
                require(energy>0,"Original unlock cue produced silence under menu policy");
                applyUnlockMenuAudio(packet,pending,false,started);unlockMixer.submit(packet);unlockMixer.render(output.data(),4800);
                require(std::abs(output[9599])<.0001f,"Hidden unlock PCM did not fade to silence");
                std::cout<<"PASS original unlock cue161 PCM, one-shot menu playback, nonzero energy="<<energy<<" and focus silence\n";
            }
            for(int id:{77,84,88})require(owned.sounds[id]&&owned.sounds[id]->frames(),"Missing original menu PCM");
            require(owned.sounds[60] && owned.sounds[60]->frames(), "Missing scrape PCM preload");
            {
                AudioMixer scrape(owned, 48000);
                scrape.submit(frame(60, .4f, false));
                double energy = 0;
                for (unsigned block = 0; block < 120; ++block) {
                    scrape.render(output.data(), 400);
                    for (unsigned i = 0; i < 800; ++i) {
                        require(std::isfinite(output[i]) && std::abs(output[i]) <= 1,
                                "Scrape PCM mix outside range");
                        energy += double(output[i]) * output[i];
                    }
                }
                require(energy > .01, "Scrape PCM output is silent");
            }
            AudioMixer actual(owned, 48000);
            EngineAudioState engine;
            EngineAudioInput input;
            OriginalRandom random;
            double energy = 0;
            for (int i = 0; i < 1200; ++i) {
                input.speed = float(i % 600) * .5f;
                input.throttle = i % 600 < 400 ? 1 : 0;
                input.flags0 = 0x22 | (i % 600 > 500 ? 0x200 : 0);
                auto events = updateOriginalEngineAudio(engine, input, 1. / 120, random);
                actual.submit({events, .7f, true});
                actual.render(output.data(), 400);
                for (int j = 0; j < 800; ++j) {
                    require(std::isfinite(output[j]) && std::abs(output[j]) <= 1,
                            "Real PCM mix outside output range");
                    energy += double(output[j]) * output[j];
                }
            }
            require(energy > 1, "Engine controller generated silent audio");
            std::cout << "Owned engine PCM: 10 seconds at 120 updates/s, energy=" << energy << "\n";
        }
        std::cout << "PASS audio mixer: pitch, resampling, loop continuity, stereo, one shots, pause/focus, "
                     "producer timeout, 100000 concurrent packets\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
