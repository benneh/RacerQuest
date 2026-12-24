// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "cinematic_output_timeline.hpp"
#include "cinematic_playback.hpp"
#include <aaudio/AAudio.h>
#include <memory>
namespace rq {
// Create/poll from the UI; all stream opening, timestamp polling and closing
// occurs on the control worker. requestStop is nonblocking. Destroy off the XR
// frame thread: destruction joins control and decoder workers.
class AndroidCinematic {
public:
    using State=CinematicPlayback::State;
    explicit AndroidCinematic(const std::string &path);
    ~AndroidCinematic();
    AndroidCinematic(const AndroidCinematic &)=delete;
    AndroidCinematic &operator=(const AndroidCinematic &)=delete;
    void setPlaying(bool value){playing.store(value,std::memory_order_release);}
    void setVolume(float value){gain.store(value,std::memory_order_relaxed);}
    void requestStop(){stopping.store(true,std::memory_order_release);}
    State state()const;
    CinematicInfo info()const;
    std::string error()const;
    bool takePicture(CinematicPicture &picture);
    uint64_t clockMicroseconds()const{return heardMicroseconds.load(std::memory_order_acquire);}
    uint64_t submittedMicroseconds()const;
    unsigned callbackCount()const{return callbacks.load(std::memory_order_relaxed);}
    unsigned timestampCount()const{return timestamps.load(std::memory_order_relaxed);}
    unsigned starvationCount()const;
    int underruns()const{return xruns.load(std::memory_order_relaxed);}
    unsigned sampleRate()const{return rate.load(std::memory_order_acquire);}
    bool workerExited()const{return exited.load(std::memory_order_acquire);}
private:
    std::unique_ptr<CinematicPlayback> playback;
    std::atomic<CinematicPlayback*> published{nullptr};
    CinematicOutputTimeline timeline;
    std::atomic<State> status{State::Loading};
    std::atomic<bool> playing{false},stopping{false},exited{false};
    std::atomic<float> gain{1};
    std::atomic<uint64_t> heardMicroseconds{0};
    std::atomic<unsigned> callbacks{0},timestamps{0},rate{0};
    std::atomic<int> streamError{0},xruns{0};
    std::string failure;
    std::thread worker;
    void run(const std::string &path);
    static aaudio_data_callback_result_t callback(AAudioStream*,void*,void*,int32_t);
    static void onError(AAudioStream*,void*,aaudio_result_t);
};
}
