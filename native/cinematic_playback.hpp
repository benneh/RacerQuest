// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "cinematic_decoder.hpp"
#include <array>
#include <atomic>
#include <thread>
namespace rq {
struct CinematicPicture {
    uint32_t index=0;
    uint64_t timeMicroseconds=0;
    std::vector<uint16_t> pixels;
};
// Single decoder producer, single audio consumer, single picture consumer.
// Construction starts a worker. render() and takePicture() never wait on it.
// requestStop() is nonblocking. Destroy only after callbacks stop, on a cleanup
// worker or during shutdown: destruction joins the decoder thread.
class CinematicPlayback {
public:
    enum class State {Loading,Ready,Finished,Stopped,Failed};
    CinematicPlayback(const std::string &path,unsigned outputRate);
    ~CinematicPlayback();
    CinematicPlayback(const CinematicPlayback &)=delete;
    CinematicPlayback &operator=(const CinematicPlayback &)=delete;
    State state()const;
    CinematicInfo info()const; // Available after Ready; empty during loading.
    std::string error()const;
    void setPlaying(bool enabled){playing.store(enabled,std::memory_order_release);}
    void setVolume(float gain);
    void requestStop();
    bool workerExited()const{return exited.load(std::memory_order_acquire);}
    void render(float *stereo,unsigned frames); // Audio consumer; no allocation/locks/I/O.
    bool takePicture(CinematicPicture &out); // Picture consumer; moves/recycles storage.
    bool takePictureAt(CinematicPicture &out,uint64_t presentationMicroseconds);
    uint64_t clockMicroseconds()const;
    uint64_t clockFrames()const{return playedFrames.load(std::memory_order_acquire);}
    unsigned underruns()const{return starvation.load(std::memory_order_relaxed);}
    unsigned bufferedPictures()const;
private:
    static constexpr uint64_t pictureCapacity=32,audioCapacity=262144;
    const unsigned outputRate;
    std::thread worker;
    CinematicInfo metadata{};
    uint64_t durationUs=0,totalOutputFrames=0,totalAudioFrames=0;
    std::string failure;
    std::array<CinematicPicture,pictureCapacity> pictures;
    std::vector<std::array<int16_t,2>> pcm;
    std::atomic<uint64_t> pictureRead{0},pictureWrite{0},audioRead{0},audioWrite{0};
    std::atomic<uint64_t> decodedUntilUs{0},playedFrames{0};
    std::atomic<bool> ready{false},done{false},stopping{false},failed{false},exited{false},playing{false};
    std::atomic<unsigned> starvation{0};
    std::atomic<float> volume{1};
    uint64_t cursor=0; // Audio consumer only.
    void decode(const std::string &path);
    bool waitForAudio(size_t frames);
};
}
