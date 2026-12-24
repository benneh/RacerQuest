// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "menu_swings.hpp"
#include <chrono>
#include "spatial_audio.hpp"
#include "garage_workers.hpp"
#include <map>
#include <stdexcept>
namespace rq {
// Reserve one ID outside the retail sound map. Each swing gets its own
// voice, including overlapping swings from the two hands.
static constexpr int swingId = std::tuple_size<decltype(EngineSoundBank::sounds)>::value;
template<size_t N>
static PcmSound loadSwing(const unsigned char (&wav)[N]) {
    return decodeOriginalWav(Bytes(std::vector<uint8_t>(wav, wav+N)));
}
OriginalSoundRequest menuSwingSound(unsigned hand, float speed) {
    const float force = std::clamp((speed-2.35f)/4.65f, 0.f, 1.f);
    OriginalSoundRequest request{swingId, 5, .225f+.085f*force, .47f+.43f*force, false};
    request.pan = hand ? .34f : -.34f;
    return request;
}
OriginalSoundRequest originalMenuSound(int sound, float volume) {
    // Retail playUISound 0x440550. Master effects gain is applied by the mixer.
    return {sound, 6, sound == 75 ? .5f : (sound == 79 || sound == 84 ? .125f : .25f),
            volume * (sound == 88 ? .75f : 1.f), sound == 75 || sound == 79};
}
void applyMenuAudio(AudioFrame &frame, SoundEvents &pending, bool menu, bool audible) {
    frame.menuContext = menu;
    if (menu) {
        frame.events = {};
        frame.active = audible;
        frame.musicVolume = 0;
        if (audible) frame.events.append(pending);
    }
    pending = {}; // No delayed clicks after focus loss, loading or leaving menus.
}
void applyFrontendMusicAudio(AudioFrame &frame,MusicState &state,bool renew,bool audible,float volume,double dt) {
    frame.frontendMusicContext=audible;
    if(!audible){state={};return;}
    const bool playing=renew||state.mode!=0||state.queued>=0;
    frame.events.append(updateOriginalFrontendMusic(state,renew,dt));
    if(playing){frame.active=true;frame.musicVolume=volume;}
}
void applyUnlockMenuAudio(AudioFrame &frame,SoundEvents &pending,bool audible,bool &started) {
    const float volume=frame.musicVolume;
    if(audible&&!started){pending.emit({161,7,.25f,.8f,false});started=true;}
    applyMenuAudio(frame,pending,true,audible);frame.unlockContext=true;
    // Sound161 is the original unlock cue, classified with music by the bank.
    frame.musicVolume=audible?volume:0;
}
std::vector<int> frontendTauntSoundIds() {
    std::vector<int> ids{27};for(int pilot=0;pilot<23;++pilot)ids.push_back(183+pilot);return ids;
}
std::vector<int> frontendMenuSoundIds() {
    auto ids=frontendTauntSoundIds();ids.push_back(79);ids.push_back(143);return ids;
}
void applyTauntMenuAudio(AudioFrame &frame,SoundEvents &pending,bool audible) {
    applyMenuAudio(frame,pending,true,audible);
    // Changing visibility flushes the cutaway's speech/loop immediately, so
    // focus loss cannot leak a taunt into another menu or a newly started race.
    frame.tauntContext=audible;
}
void applyVehicleIntroMenuAudio(AudioFrame &frame,SoundEvents &pending,bool audible,bool rewind) {
    applyMenuAudio(frame,pending,true,audible);
    frame.vehicleIntroContext=audible;
    frame.resetVoices=audible&&rewind;
}
void appendGarageWorkerAudio(AudioFrame &frame,SoundEvents &pending,GarageWorkerSounds &workers,bool open,bool presented,bool audible) {
    frame.garageContext=open&&presented;
    if(!open)workers.leave();
    else pending.append(workers.take(presented,audible));
}
EngineSoundBank loadEngineSoundBank(const std::string &directory, const CourseAudioConfig *course,
                                    const std::vector<int> &additionalSounds) {
    auto map = readOriginalSoundMap(directory);
    EngineSoundBank bank;
    std::map<std::string, std::shared_ptr<const PcmSound>> loaded;
    std::vector<int> ids{5, 48, 49, 50, 51, 52,  53,  54,  55,  57,  60,  67,  110, 114, 122, 127, 128, 135, 136, 161, 166, 167, 168, 169,
                         170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 77, 84, 88};
    if (course) {
        ids.push_back(course->music);
        ids.push_back(course->intro);
        for (const auto &cue : course->cues)
            ids.push_back(cue.sound);
        if (course->planet == 4 && course->track < 3)
            ids.push_back(36);
    }
    ids.insert(ids.end(), additionalSounds.begin(), additionalSounds.end());
    for (int id : ids) {
        if (id < 0)
            continue;
        if (size_t(id) >= bank.sounds.size())
            throw std::runtime_error("Unsupported original sound ID");
        if (size_t(id) >= map.size())
            throw std::runtime_error("Incomplete original sound map");
        auto &sound = loaded[map[id].filename];
        if (!sound)
            sound = std::make_shared<PcmSound>(loadOriginalSound(directory, map[id]));
        bank.sounds[id] = sound;
    }
    return bank;
}
bool AudioQueue::push(const AudioFrame &frame) {
    unsigned w = write.load(std::memory_order_relaxed), next = (w + 1) % capacity;
    if (next == read.load(std::memory_order_acquire))
        return false;
    frames[w] = frame;
    write.store(next, std::memory_order_release);
    return true;
}
bool AudioQueue::pop(AudioFrame &frame) {
    unsigned r = read.load(std::memory_order_relaxed);
    if (r == write.load(std::memory_order_acquire))
        return false;
    frame = frames[r];
    read.store((r + 1) % capacity, std::memory_order_release);
    return true;
}
AudioMixer::AudioMixer(const EngineSoundBank &sounds, unsigned rate) : bank(sounds), headphoneBank(rate), sampleRate(rate) {
    if (rate < 8000 || rate > 192000)
        throw std::invalid_argument("Invalid output sample rate");
    menuSwings = {loadSwing(menuSwing1), loadSwing(menuSwing2), loadSwing(menuSwing3)};
    // Keep menu sound choices independent of the simulation's random stream.
    swingRandom.seed(static_cast<std::minstd_rand::result_type>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    gainBlend = float(1 - std::exp(-1. / (.01 * rate)));
    pitchBlend = float(1 - std::exp(-1. / (.02 * rate)));
}
void AudioMixer::submit(const AudioFrame &frame) {
    if (frame.resetVoices || menuContext != frame.menuContext || shopContext != frame.shopContext || ceremonyContext != frame.ceremonyContext || unlockContext != frame.unlockContext || garageContext != frame.garageContext || tauntContext != frame.tauntContext || vehicleIntroContext != frame.vehicleIntroContext || frontendMusicContext != frame.frontendMusicContext) {
        Voice theme;
        const bool retainTheme=frontendMusicContext&&frame.frontendMusicContext&&frame.active&&!frame.resetVoices;
        if(retainTheme)for(const auto &voice:voices)if(voice.id==143&&voice.loop&&voice.sound){theme=voice;break;}
        voices = {};
        for(auto &voice:headphoneVoices)voice={};
        if(theme.sound)voices[0]=theme;
        master = 0;
        if(!theme.sound)musicMaster=0;
        menuContext = frame.menuContext;
        shopContext = frame.shopContext;
        ceremonyContext = frame.ceremonyContext;
        unlockContext = frame.unlockContext;
        garageContext = frame.garageContext;
        tauntContext = frame.tauntContext;
        vehicleIntroContext = frame.vehicleIntroContext;
        frontendMusicContext = frame.frontendMusicContext;
    }
    framesSinceUpdate = 0;
    targetMaster = frame.active && std::isfinite(frame.volume) ? std::clamp(frame.volume, 0.f, 1.f) : 0;
    targetMusic =
        frame.active && std::isfinite(frame.musicVolume) ? std::clamp(frame.musicVolume, 0.f, 1.f) : 0;
    for (auto &v : voices) {
        v.updated = false;
        if (v.loop || !frame.active)
            v.targetGain = 0;
    }
    if (!frame.active)
        return;
    for (unsigned i = 0; i < std::min<unsigned>(frame.events.count, frame.events.sounds.size()); ++i) {
        const auto &request = frame.events.sounds[i];
        const bool swing = frame.menuContext && request.sound == swingId && !request.loop;
        if ((!swing && size_t(request.sound) >= bank.sounds.size()) ||
            !std::isfinite(request.pitch) || !std::isfinite(request.volume) || !std::isfinite(request.pan) ||
            request.volume <= 0)
            continue;
        // Draw from all three on the first swing. Thereafter skip the last
        // audible clip, including when the next swing comes from the other hand.
        const unsigned count = static_cast<unsigned>(menuSwings.size());
        unsigned clip = 0;
        if (swing) {
            clip = std::uniform_int_distribution<unsigned>(0, lastSwing < count ? count-2 : count-1)(swingRandom);
            if (clip >= lastSwing) ++clip;
        }
        const auto *sound = swing ? &menuSwings[clip] : bank.sounds[request.sound].get();
        if (!sound || !sound->frames() || (sound->channels != 1 && sound->channels != 2))
            continue;
        Voice *voice = nullptr;
        float scaledGain = std::clamp(request.volume, 0.f, 1.f) *
                           (originalMusicSound(request.sound) ? targetMusic : targetMaster);
        double rankedGain = double(scaledGain) * 32767;
        if (request.loop)
            for (auto &v : voices)
                if (v.sound && v.loop && v.id == request.sound) {
                    voice = &v;
                    break;
                }
        // Retail reuses looping sound IDs and retains a louder same-frame
        // request against the prior gain truncated to the 0..32767 range.
        if (voice && voice->updated && rankedGain < voice->rankedGain)
            continue;
        if (!voice) {
            for (auto &v : voices)
                if (!v.sound) {
                    voice = &v;
                    break;
                }
            if (!voice) {
                auto &lowest =
                    *std::min_element(voices.begin(), voices.end(),
                                      [](const Voice &a, const Voice &b) { return a.priority < b.priority; });
                if (lowest.priority >= request.priority)
                    continue;
                voice = &lowest;
            }
            *voice = {};
            headphoneVoices[size_t(voice-voices.data())]={};
            voice->sound = sound;
            if (swing) lastSwing = clip;
            voice->id = request.sound;
            voice->priority = request.priority;
            voice->loop = request.loop;
            voice->pan = originalPanGains(std::clamp(request.pan, -1.f, 1.f));
            // Retail doubles request pitch in 0x426a00, then again in
            // 0x449ef0 before IA3dSource::SetPitch. Request .25 is unity.
            voice->rate = std::clamp(double(request.pitch) * 4, .1, 4.);
        }
        voice->targetRate = std::clamp(double(request.pitch) * 4, .1, 4.);
        voice->targetGain = std::clamp(request.volume, 0.f, 1.f);
        voice->targetPan = originalPanGains(std::clamp(request.pan, -1.f, 1.f));
        voice->worldPositioned=request.worldPositioned&&!originalMusicSound(request.sound);
        voice->sourcePosition=request.sourcePosition;
        voice->sourceVolume=request.sourceVolume;
        voice->minimumDistance=request.minDistance;voice->maximumDistance=request.maxDistance;
        voice->followingSource=request.followsSource?request.followingSource:-1;
        voice->sourceGeneration=request.sourceGeneration;
        if(!voice->worldPositioned)
            headphoneVoices[size_t(voice-voices.data())].aim(headphoneBank,request.headDirection,
                request.headphones&&!originalMusicSound(request.sound));
        voice->rankedGain = int(rankedGain);
        voice->updated = true;
    }
    // Keep a one-shot's captured world position and reproject each head pose
    // without restarting its PCM or inventing source motion.
    const bool validListener=frame.listenerValid&&std::isfinite(length(frame.listener.position))&&
        std::isfinite(length(frame.listener.forward))&&std::isfinite(length(frame.listener.up));
    for(unsigned i=0;i<voices.size();++i)if(voices[i].sound&&voices[i].worldPositioned) {
        auto &voice=voices[i];
        if(voice.followingSource>=0) {
            const unsigned source=unsigned(voice.followingSource);
            if(source>=frame.sources.size()||!frame.sources[source].valid||
               frame.sources[source].generation!=voice.sourceGeneration||
               !std::isfinite(length(frame.sources[source].position))) {
                // Retire an old owner instead of snapping its cue across a
                // recovery teleport or attaching it to a reused racer slot.
                voice.targetGain=0;continue;
            }
            voice.sourcePosition=frame.sources[source].position;
        }
        if((!voice.loop||voice.updated)&&validListener&&voice.sourceVolume>=0&&std::isfinite(voice.sourceVolume)&&
           voice.minimumDistance>=0&&voice.maximumDistance>voice.minimumDistance) {
            const auto placed=originalStereoPlacement(voice.sourcePosition,frame.listener,voice.sourceVolume,
                                                      voice.minimumDistance,voice.maximumDistance);
            voice.targetGain=placed.audible?std::clamp(placed.volume,0.f,1.f):0;
            voice.targetPan=originalPanGains(std::clamp(float(placed.pan-64)/64,-1.f,1.f));
        }
        OriginalSoundRequest positioned;positioned.sound=voices[i].id;
        applyPositionedHeadphones(positioned,voices[i].sourcePosition,frame.listener,
                                  frame.headphoneMode&&validListener);
        headphoneVoices[i].aim(headphoneBank,positioned.headDirection,positioned.headphones);
    }
}
void AudioMixer::render(float *output, unsigned frames, bool enabled) {
    for (unsigned f = 0; f < frames; ++f) {
        // A lost producer must not leave a looping engine audible indefinitely.
        bool live = enabled && framesSinceUpdate++ < sampleRate / 4;
        master += ((live ? targetMaster : 0) - master) * gainBlend;
        musicMaster += ((live ? targetMusic : 0) - musicMaster) * gainBlend;
        float left = 0, right = 0;
        for (auto &v : voices) {
            if (!v.sound)
                continue;
            float group = originalMusicSound(v.id) ? musicMaster : master;
            v.gain += (v.targetGain - v.gain) * gainBlend;
            if ((!live || v.targetGain == 0) && (!live ? group : v.gain) < .00001f) {
                headphoneVoices[size_t(&v-voices.data())]={};
                v = {};
                continue;
            }
            v.rate += (v.targetRate - v.rate) * pitchBlend;
            for (unsigned ear = 0; ear < 2; ++ear)
                v.pan[ear] += (v.targetPan[ear] - v.pan[ear]) * gainBlend;
            const auto &sound = *v.sound;
            size_t index = size_t(v.cursor), next = index + 1;
            if (next >= sound.frames())
                next = v.loop ? 0 : index;
            float t = float(v.cursor - double(index));
            auto sample = [&](unsigned channel) {
                if(v.sourceEnded)return 0.f;
                float a = sound.samples[index * sound.channels + channel];
                float b = sound.samples[next * sound.channels + channel];
                return (a + (b - a) * t) * v.gain * group;
            };
            float a = sample(0);
            const auto ears=headphoneVoices[size_t(&v-voices.data())].process(a,
                sound.channels==2?sample(1):a,v.pan);
            left += ears[0];right += ears[1];
            if(v.sourceEnded) {
                if(v.tailFrames&&!--v.tailFrames){headphoneVoices[size_t(&v-voices.data())]={};v={};}
                continue;
            }
            v.cursor += v.rate * sound.sampleRate / sampleRate;
            if (v.cursor >= sound.frames()) {
                if (v.loop)
                    v.cursor -= std::floor(v.cursor / sound.frames()) * sound.frames();
                else if(headphoneVoices[size_t(&v-voices.data())].active()) {
                    v.sourceEnded=true;v.tailFrames=headphoneBank.taps();
                } else v = {};
            }
        }
        // Leave headroom for overlapping engine, thrust and one-shot effects.
        output[f * 2] = std::clamp(left * .35f, -1.f, 1.f);
        output[f * 2 + 1] = std::clamp(right * .35f, -1.f, 1.f);
    }
}
unsigned AudioMixer::activeVoices() const {
    unsigned count = 0;
    for (const auto &v : voices)
        count += v.sound != nullptr;
    return count;
}
std::array<int, 16> AudioMixer::activeSoundIds() const {
    std::array<int, 16> result;
    for (unsigned i = 0; i < voices.size(); ++i)
        result[i] = voices[i].sound ? voices[i].id : -1;
    return result;
}
} // namespace rq
