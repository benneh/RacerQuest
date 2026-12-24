// SPDX-License-Identifier: AGPL-3.0-or-later
#include "android_cinematic.hpp"
#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <time.h>
namespace rq {
AndroidCinematic::AndroidCinematic(const std::string &path){
    worker=std::thread([this,path]{run(path);});
}
AndroidCinematic::~AndroidCinematic(){
    requestStop();
    if(worker.joinable())worker.join();
    // The control worker has closed AAudio and joined all callbacks. Only now
    // may playback and its decoder-owned buffers be destroyed.
}
AndroidCinematic::State AndroidCinematic::state()const{
    return stopping.load(std::memory_order_acquire)?State::Stopped:status.load(std::memory_order_acquire);
}
CinematicInfo AndroidCinematic::info()const{
    auto *p=published.load(std::memory_order_acquire);
    return p?p->info():CinematicInfo{};
}
std::string AndroidCinematic::error()const{
    return status.load(std::memory_order_acquire)==State::Failed?failure:std::string{};
}
bool AndroidCinematic::takePicture(CinematicPicture &picture){
    if(state()!=State::Ready && state()!=State::Finished)return false;
    auto *p=published.load(std::memory_order_acquire);
    return p && p->takePictureAt(picture,clockMicroseconds());
}
uint64_t AndroidCinematic::submittedMicroseconds()const{
    auto *p=published.load(std::memory_order_acquire);
    return p?p->clockMicroseconds():0;
}
unsigned AndroidCinematic::starvationCount()const{
    auto *p=published.load(std::memory_order_acquire);
    return p?p->underruns():0;
}
aaudio_data_callback_result_t AndroidCinematic::callback(AAudioStream *stream,void *user,
                                                        void *data,int32_t frames){
    auto &self=*static_cast<AndroidCinematic*>(user);
    if(frames<=0)return AAUDIO_CALLBACK_RESULT_CONTINUE;
    auto &movie=*self.playback;
    movie.setPlaying(self.playing.load(std::memory_order_acquire) &&
                     !self.stopping.load(std::memory_order_acquire) &&
                     !self.streamError.load(std::memory_order_relaxed));
    movie.setVolume(self.gain.load(std::memory_order_relaxed));
    const auto before=movie.clockFrames();
    const auto streamStart=AAudioStream_getFramesWritten(stream);
    movie.render(static_cast<float*>(data),unsigned(frames));
    const auto advanced=movie.clockFrames()-before;
    if(streamStart<0 || !self.timeline.push(uint64_t(streamStart),before,unsigned(frames),unsigned(advanced)))
        self.streamError.store(AAUDIO_ERROR_INTERNAL,std::memory_order_relaxed);
    self.callbacks.fetch_add(1,std::memory_order_relaxed);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void AndroidCinematic::onError(AAudioStream*,void *user,aaudio_result_t result){
    static_cast<AndroidCinematic*>(user)->streamError.store(result,std::memory_order_relaxed);
}
void AndroidCinematic::run(const std::string &path){
    AAudioStream *stream=nullptr;
    AAudioStreamBuilder *builder=nullptr;
    try{
        if(AAudio_createStreamBuilder(&builder)!=AAUDIO_OK)
            throw std::runtime_error("Could not create cinematic audio builder");
        AAudioStreamBuilder_setDirection(builder,AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setFormat(builder,AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(builder,2);
        AAudioStreamBuilder_setSharingMode(builder,AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setUsage(builder,AAUDIO_USAGE_MEDIA);
        AAudioStreamBuilder_setContentType(builder,AAUDIO_CONTENT_TYPE_MOVIE);
        AAudioStreamBuilder_setDataCallback(builder,callback,this);
        AAudioStreamBuilder_setErrorCallback(builder,onError,this);
        const auto opened=AAudioStreamBuilder_openStream(builder,&stream);
        AAudioStreamBuilder_delete(builder);builder=nullptr;
        if(opened!=AAUDIO_OK)throw std::runtime_error("Could not open cinematic audio stream");
        if(AAudioStream_getFormat(stream)!=AAUDIO_FORMAT_PCM_FLOAT ||
           AAudioStream_getChannelCount(stream)!=2)
            throw std::runtime_error("Unsupported cinematic output format");
        const unsigned outputRate=unsigned(AAudioStream_getSampleRate(stream));
        rate.store(outputRate,std::memory_order_release);
        playback=std::make_unique<CinematicPlayback>(path,outputRate);
        published.store(playback.get(),std::memory_order_release);
        AAudioStream_setBufferSizeInFrames(stream,AAudioStream_getFramesPerBurst(stream)*2);
        if(AAudioStream_requestStart(stream)!=AAUDIO_OK)
            throw std::runtime_error("Could not start cinematic audio");
        const auto startupDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(!stopping.load(std::memory_order_acquire)){
            const auto err=streamError.load(std::memory_order_relaxed);
            if(err)throw std::runtime_error(std::string("Cinematic audio: ")+AAudio_convertResultToText(err));
            if(!callbackCount() && std::chrono::steady_clock::now()>startupDeadline)
                throw std::runtime_error("Cinematic audio callbacks did not start");
            const auto current=playback->state();
            if(current==State::Failed)throw std::runtime_error(playback->error());
            int64_t frame=0,nanos=0;
            // Sole caller, outside the audio callback and XR loop. Timestamp
            // positions refer to speaker output, not submitted callback buffers.
            if(AAudioStream_getTimestamp(stream,CLOCK_MONOTONIC,&frame,&nanos)==AAUDIO_OK){
                timespec now{};clock_gettime(CLOCK_MONOTONIC,&now);
                const int64_t delta=now.tv_sec*1000000000LL+now.tv_nsec-nanos;
                frame+=delta*int64_t(outputRate)/1000000000LL;
                timestamps.fetch_add(1,std::memory_order_relaxed);
            }else{
                // Startup timestamps can be unavailable. FramesRead measures
                // output consumption and keeps the mapping bounded until ready.
                frame=AAudioStream_getFramesRead(stream);
            }
            const auto heard=timeline.position(uint64_t(std::max<int64_t>(0,frame)));
            heardMicroseconds.store(heard*1000000/outputRate,std::memory_order_release);
            xruns.store(AAudioStream_getXRunCount(stream),std::memory_order_relaxed);
            if(current==State::Finished && heard>=playback->clockFrames()){
                status.store(State::Finished,std::memory_order_release);
                break;
            }
            if(current==State::Ready)status.store(State::Ready,std::memory_order_release);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }catch(const std::exception &e){
        failure=e.what();
        status.store(State::Failed,std::memory_order_release);
    }
    if(builder)AAudioStreamBuilder_delete(builder);
    if(playback)playback->setPlaying(false);
    if(stream){
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);
    }
    // Keep the decoder object alive for UI inspection until this adapter is
    // destroyed, but stop any work/backpressure waits immediately.
    if(playback && status.load(std::memory_order_acquire)!=State::Finished)playback->requestStop();
    exited.store(true,std::memory_order_release);
}
}
