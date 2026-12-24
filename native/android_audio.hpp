// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "audio_mixer.hpp"
#include <aaudio/AAudio.h>
namespace rq {
class AndroidAudio {
    EngineSoundBank bank;
    std::unique_ptr<AudioMixer> mixer;
    AudioQueue queue;
    AAudioStream *stream = nullptr;
    std::atomic<bool> enabled{false};
    std::atomic<int> error{0};
    std::atomic<unsigned> callbacks{0}, dropped{0};
    std::array<std::atomic<int>, 16> playing;
    static aaudio_data_callback_result_t callback(AAudioStream *, void *, void *, int32_t);
    static void onError(AAudioStream *, void *, aaudio_result_t);

  public:
    explicit AndroidAudio(const std::string &dataDirectory, const CourseAudioConfig *course = nullptr,
                          const EngineSoundBank *additional = nullptr);
    ~AndroidAudio();
    AndroidAudio(const AndroidAudio &) = delete;
    AndroidAudio &operator=(const AndroidAudio &) = delete;
    void publish(const AudioFrame &frame);
    void silence() {
        enabled.store(false, std::memory_order_release);
    }
    unsigned sampleRate() const { return AAudioStream_getSampleRate(stream); }
    int lastError() const {
        return error.load(std::memory_order_relaxed);
    }
    unsigned callbackCount() const {
        return callbacks.load(std::memory_order_relaxed);
    }
    unsigned droppedFrames() const {
        return dropped.load(std::memory_order_relaxed);
    }
    int underruns() const;
    std::array<int, 16> activeSoundIds() const;
};
} // namespace rq
