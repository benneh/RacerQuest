// SPDX-License-Identifier: AGPL-3.0-or-later
#include "android_audio.hpp"
#if RQ_VIDEO_CAPTURE
#include "capture_audio.hpp"
#endif
#include <android/log.h>
#include <chrono>
#include <stdexcept>
#include <thread>
namespace rq {
aaudio_data_callback_result_t AndroidAudio::callback(AAudioStream *, void *user, void *data, int32_t frames) {
    auto &audio = *static_cast<AndroidAudio *>(user);
    AudioFrame frame;
    // Bound work even if the producer runs concurrently with this callback.
    for (unsigned i = 0; i < 255 && audio.queue.pop(frame); ++i)
        audio.mixer->submit(frame);
    audio.mixer->render(static_cast<float *>(data), unsigned(frames),
                        audio.enabled.load(std::memory_order_acquire));
#if RQ_VIDEO_CAPTURE
    if (captureAudio.rate.load(std::memory_order_relaxed))
        captureAudio.push(static_cast<float *>(data),2*frames,audio.sampleRate());
#endif
    const auto playing = audio.mixer->activeSoundIds();
    for (unsigned i = 0; i < playing.size(); ++i)
        audio.playing[i].store(playing[i], std::memory_order_relaxed);
    audio.callbacks.fetch_add(1, std::memory_order_relaxed);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void AndroidAudio::onError(AAudioStream *, void *user, aaudio_result_t result) {
    auto &audio = *static_cast<AndroidAudio *>(user);
    audio.error.store(result, std::memory_order_relaxed);
    audio.enabled.store(false, std::memory_order_release);
}
AndroidAudio::AndroidAudio(const std::string &directory, const CourseAudioConfig *course,
                           const EngineSoundBank *additional)
    : bank(loadEngineSoundBank(directory, course, frontendMenuSoundIds())) {
    for (auto &id : playing)
        id.store(-1, std::memory_order_relaxed);
    if (additional)
        for (unsigned i = 0; i < bank.sounds.size(); ++i)
            if (!bank.sounds[i])
                bank.sounds[i] = additional->sounds[i];
    AAudioStreamBuilder *builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK)
        throw std::runtime_error("Could not create audio stream builder");
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
    AAudioStreamBuilder_setDataCallback(builder, callback, this);
    AAudioStreamBuilder_setErrorCallback(builder, onError, this);
    result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK)
        throw std::runtime_error(std::string("Could not open audio stream: ") +
                                 AAudio_convertResultToText(result));
    try {
        if (AAudioStream_getFormat(stream) != AAUDIO_FORMAT_PCM_FLOAT ||
            AAudioStream_getChannelCount(stream) != 2)
            throw std::runtime_error("Unsupported audio output format");
        mixer = std::make_unique<AudioMixer>(bank, AAudioStream_getSampleRate(stream));
        AAudioStream_setBufferSizeInFrames(stream, AAudioStream_getFramesPerBurst(stream) * 2);
        result = AAudioStream_requestStart(stream);
        if (result != AAUDIO_OK)
            throw std::runtime_error("Could not start audio output");
        // Let Android's output path settle while callbacks emit silence. This
        // constructor runs on the loader, so priming never stalls head tracking
        // or advances/drops the game's first one-shot requests.
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (callbackCount() < 64 && !lastError() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (lastError() || callbackCount() < 64)
            throw std::runtime_error("Audio output did not finish silent startup");
        __android_log_print(ANDROID_LOG_INFO, "RacerQuest",
                            "AUDIO_READY rate=%d burst=%d buffer=%d primed=%u startup_underruns=%d",
                            AAudioStream_getSampleRate(stream), AAudioStream_getFramesPerBurst(stream),
                            AAudioStream_getBufferSizeInFrames(stream), callbackCount(), underruns());
    } catch (...) {
        AAudioStream_close(stream);
        stream = nullptr;
        throw;
    }
}
AndroidAudio::~AndroidAudio() {
    if (stream) {
        enabled.store(false, std::memory_order_release);
        AAudioStream_requestStop(stream);
        // close joins callbacks before mixer/PCM destruction. Never called by a callback.
        AAudioStream_close(stream);
    }
}
void AndroidAudio::publish(const AudioFrame &frame) {
    if (!queue.push(frame))
        dropped.fetch_add(1, std::memory_order_relaxed);
    enabled.store(frame.active && !lastError(), std::memory_order_release);
}
int AndroidAudio::underruns() const {
    return stream ? AAudioStream_getXRunCount(stream) : 0;
}
std::array<int, 16> AndroidAudio::activeSoundIds() const {
    std::array<int, 16> result;
    for (unsigned i = 0; i < result.size(); ++i)
        result[i] = playing[i].load(std::memory_order_relaxed);
    return result;
}
} // namespace rq
