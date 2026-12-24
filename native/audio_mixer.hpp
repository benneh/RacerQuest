// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "audio_assets.hpp"
#include "course_audio.hpp"
#include "engine_audio.hpp"
#include "headphone_audio.hpp"
#include "spatial_audio.hpp"
#include <atomic>
#include <memory>
#include <random>
namespace rq {
class GarageWorkerSounds;
struct EngineSoundBank {
    std::array<std::shared_ptr<const PcmSound>, 1167> sounds;
};
EngineSoundBank loadEngineSoundBank(const std::string &dataDirectory,
                                    const CourseAudioConfig *course = nullptr,
                                    const std::vector<int> &additionalSounds = {});
std::vector<int> frontendTauntSoundIds();
std::vector<int> frontendMenuSoundIds();
OriginalSoundRequest menuSwingSound(unsigned hand, float speed);
OriginalSoundRequest originalMenuSound(int sound, float volume = 1);
struct AudioFrame {
    EngineAudioEvents events;
    float volume = .7f;
    bool active = false;
    float musicVolume = .6f;
    bool menuContext = false;
    bool shopContext = false;
    bool ceremonyContext = false;
    bool unlockContext = false;
    bool garageContext = false;
    bool tauntContext = false;
    bool vehicleIntroContext = false;
    bool resetVoices = false;
    bool frontendMusicContext = false;
    AudioListener listener;
    bool listenerValid = false;
    bool headphoneMode = false;
    struct Source { Vec3 position; uint64_t generation=0; bool valid=false; };
    std::array<Source,12> sources{};
};
// Apply after draining race events. Menu requests cannot keep race voices alive.
void applyMenuAudio(AudioFrame &frame, SoundEvents &pending, bool menu, bool audible);
void applyFrontendMusicAudio(AudioFrame &,MusicState &,bool renew,bool audible,float volume,double dt);
void applyUnlockMenuAudio(AudioFrame &,SoundEvents &pending,bool audible,bool &started);
void applyTauntMenuAudio(AudioFrame &,SoundEvents &pending,bool audible);
void applyVehicleIntroMenuAudio(AudioFrame &,SoundEvents &pending,bool audible,bool rewind);
void appendGarageWorkerAudio(AudioFrame &,SoundEvents &pending,GarageWorkerSounds &,bool open,bool presented,bool audible);
// One game-thread producer and one audio-thread consumer. A full queue drops
// the new packet; it never blocks either thread or overwrites unread events.
class AudioQueue {
    static constexpr unsigned capacity = 256;
    std::array<AudioFrame, capacity> frames{};
    std::atomic<unsigned> read{0}, write{0};

  public:
    bool push(const AudioFrame &frame);
    bool pop(AudioFrame &frame);
};
// Immutable preloaded PCM must outlive this mixer. No allocation, locks or I/O
// in submit/render. The mixer is owned exclusively by the audio thread.
class AudioMixer {
    struct Voice {
        const PcmSound *sound = nullptr;
        int id = -1, priority = 0;
        bool loop = false;
        bool updated = false;
        int rankedGain = 0;
        double cursor = 0, rate = 1, targetRate = 1;
        float gain = 0, targetGain = 0;
        std::array<float, 2> pan{1, 1}, targetPan{1, 1};
        bool worldPositioned=false, sourceEnded=false;
        Vec3 sourcePosition;
        float sourceVolume=-1, minimumDistance=0, maximumDistance=0;
        unsigned tailFrames=0;
        int followingSource=-1;
        uint64_t sourceGeneration=0;
    };
    const EngineSoundBank &bank;
    std::array<PcmSound, 3> menuSwings;
    std::minstd_rand swingRandom;
    unsigned lastSwing = 3;
    std::array<Voice, 16> voices{};
    HeadphoneBank headphoneBank;
    std::array<HeadphoneVoice,16> headphoneVoices{};
    unsigned sampleRate;
    float gainBlend, pitchBlend, master = 0, targetMaster = 0, musicMaster = 0, targetMusic = 0;
    uint64_t framesSinceUpdate = 0;
    bool menuContext = false;
    bool shopContext = false;
    bool ceremonyContext = false;
    bool unlockContext = false;
    bool garageContext = false;
    bool tauntContext = false;
    bool vehicleIntroContext = false;
    bool frontendMusicContext = false;

  public:
    AudioMixer(const EngineSoundBank &bank, unsigned outputRate);
    void submit(const AudioFrame &frame);
    void render(float *stereo, unsigned frames, bool enabled = true);
    unsigned activeVoices() const;
    std::array<int, 16> activeSoundIds() const;
};
} // namespace rq
