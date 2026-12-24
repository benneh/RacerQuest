// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_playback.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
namespace rq {
namespace {
void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
uint32_t be32(const uint8_t *p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
void yieldDecoder(){std::this_thread::sleep_for(std::chrono::milliseconds(2));}
}
CinematicPlayback::CinematicPlayback(const std::string &path,unsigned rate):outputRate(rate){
    require(rate>=8000 && rate<=192000,"Unsupported cinematic output rate");
    worker=std::thread([this,path]{decode(path);});
}
CinematicPlayback::~CinematicPlayback(){
    requestStop();
    if(worker.joinable())worker.join();
}
void CinematicPlayback::requestStop(){
    stopping.store(true,std::memory_order_release);
    playing.store(false,std::memory_order_release);
}
void CinematicPlayback::setVolume(float gain){
    volume.store(std::isfinite(gain)?std::clamp(gain,0.f,1.f):0.f,std::memory_order_relaxed);
}
CinematicPlayback::State CinematicPlayback::state()const{
    if(stopping.load(std::memory_order_acquire))return State::Stopped;
    if(failed.load(std::memory_order_acquire))return State::Failed;
    if(done.load(std::memory_order_acquire) && ready.load(std::memory_order_acquire) &&
       playedFrames.load(std::memory_order_acquire)>=totalOutputFrames)return State::Finished;
    return ready.load(std::memory_order_acquire)?State::Ready:State::Loading;
}
CinematicInfo CinematicPlayback::info()const{
    return ready.load(std::memory_order_acquire)?metadata:CinematicInfo{};
}
std::string CinematicPlayback::error()const{
    return failed.load(std::memory_order_acquire)?failure:std::string{};
}
uint64_t CinematicPlayback::clockMicroseconds()const{
    return playedFrames.load(std::memory_order_acquire)*1000000/outputRate;
}
unsigned CinematicPlayback::bufferedPictures()const{
    // The picture consumer owns read, so load it before the producer position.
    const auto r=pictureRead.load(std::memory_order_acquire);
    const auto w=pictureWrite.load(std::memory_order_acquire);
    return unsigned(w-r);
}
bool CinematicPlayback::waitForAudio(size_t frames){
    require(frames<=audioCapacity,"Cinematic audio packet exceeds queue capacity");
    while(audioWrite.load(std::memory_order_relaxed)-audioRead.load(std::memory_order_acquire)+frames>
          audioCapacity){
        if(stopping.load(std::memory_order_acquire))return false;
        require(ready.load(std::memory_order_acquire),"Cinematic audio priming exceeds queue capacity");
        yieldDecoder();
    }
    return !stopping.load(std::memory_order_acquire);
}
void CinematicPlayback::decode(const std::string &path){
    try{
        // Count audio up front without decoding it. Knowing its exact end avoids
        // confusing a legitimate silent video tail with a temporary I/O stall.
        // This bounded streaming pass also checks the gzip trailer before playback.
        CinematicStream scan(path);
        metadata=scan.info();
        durationUs=uint64_t(metadata.frames)*metadata.frameMicroseconds;
        totalOutputFrames=(durationUs*outputRate+999999)/1000000;
        CinematicFrame source;
        while(!stopping.load(std::memory_order_acquire) && scan.next(source)){
            for(const auto &packet:source.packets)if(packet.kind==CinematicPacket::Kind::Audio){
                uint32_t count=be32(packet.data.data());
                if(count==0xffffffffu)count=be32(packet.data.data()+8);
                require(count>0 && count<=262144 && count<=packet.data.size()*2,
                        "Invalid cinematic audio sample count");
                totalAudioFrames+=count;
            }
        }
        if(stopping.load(std::memory_order_acquire)){exited.store(true,std::memory_order_release);return;}
        pcm.resize(audioCapacity);
        CinematicDecoder decoder(path);
        require(decoder.info().frames==metadata.frames && decoder.info().width==metadata.width &&
                decoder.info().height==metadata.height && decoder.info().sampleRate==metadata.sampleRate &&
                decoder.info().channels==metadata.channels &&
                decoder.info().frameMicroseconds==metadata.frameMicroseconds,
                "Cinematic changed while loading");
        CinematicDecodedFrame frame;
        while(!stopping.load(std::memory_order_acquire) && decoder.next(frame)){
            for(const auto &block:frame.audio){
                require(block.startSample==audioWrite.load(std::memory_order_relaxed) &&
                        block.startSample+block.pcm.frames()<=totalAudioFrames,
                        "Cinematic audio timeline changed");
                if(!waitForAudio(block.pcm.frames()))break;
                auto w=audioWrite.load(std::memory_order_relaxed);
                for(size_t i=0;i<block.pcm.frames();++i){
                    const auto left=block.pcm.samples[i*block.pcm.channels];
                    pcm[(w+i)%audioCapacity]={left,block.pcm.channels==2?block.pcm.samples[i*2+1]:left};
                }
                audioWrite.store(w+block.pcm.frames(),std::memory_order_release);
            }
            auto w=pictureWrite.load(std::memory_order_relaxed);
            while(w-pictureRead.load(std::memory_order_acquire)>=pictureCapacity &&
                  !stopping.load(std::memory_order_acquire))yieldDecoder();
            if(stopping.load(std::memory_order_acquire))break;
            pictures[w%pictureCapacity]={frame.index,frame.timeMicroseconds,std::move(frame.picture)};
            pictureWrite.store(w+1,std::memory_order_release);
            decodedUntilUs.store(frame.timeMicroseconds+metadata.frameMicroseconds,std::memory_order_release);
            const bool audioPrimed=!totalAudioFrames ||
                audioWrite.load(std::memory_order_relaxed)>=std::min<uint64_t>(2,totalAudioFrames);
            if(audioPrimed && w+1>=std::min<uint64_t>(2,metadata.frames))
                ready.store(true,std::memory_order_release);
            else if(w+1>=pictureCapacity)
                throw std::runtime_error("Cinematic audio arrives beyond the supported priming window");
        }
        if(!stopping.load(std::memory_order_acquire)){
            require(audioWrite.load(std::memory_order_acquire)==totalAudioFrames,
                    "Cinematic audio length changed");
            done.store(true,std::memory_order_release);
            ready.store(true,std::memory_order_release);
        }
    }catch(const std::exception &e){
        failure=e.what();
        failed.store(true,std::memory_order_release);
    }
    exited.store(true,std::memory_order_release);
}
void CinematicPlayback::render(float *out,unsigned frames){
    if(!out || !frames)return;
    std::fill_n(out,size_t(frames)*2,0.f);
    if(!ready.load(std::memory_order_acquire) || !playing.load(std::memory_order_acquire) ||
       stopping.load(std::memory_order_acquire) || failed.load(std::memory_order_acquire))return;
    const float gain=volume.load(std::memory_order_relaxed)/32768.f;
    const unsigned sourceRate=metadata.sampleRate?metadata.sampleRate:outputRate;
    for(unsigned i=0;i<frames && cursor<totalOutputFrames;++i){
        const uint64_t nextTime=(cursor+1)*1000000/outputRate;
        if(nextTime>=decodedUntilUs.load(std::memory_order_acquire) && !done.load(std::memory_order_acquire)){
            starvation.fetch_add(1,std::memory_order_relaxed);break;
        }
        const uint64_t numerator=cursor*sourceRate;
        const uint64_t at=numerator/outputRate;
        if(at<totalAudioFrames){
            const uint64_t next=std::min(at+1,totalAudioFrames-1);
            if(next>=audioWrite.load(std::memory_order_acquire)){
                starvation.fetch_add(1,std::memory_order_relaxed);break;
            }
            const float fraction=float(numerator%outputRate)/outputRate;
            for(unsigned channel=0;channel<2;++channel){
                const float a=pcm[at%audioCapacity][channel],b=pcm[next%audioCapacity][channel];
                out[i*2+channel]=(a+(b-a)*fraction)*gain;
            }
        }
        ++cursor;
        audioRead.store(std::min(cursor*sourceRate/outputRate,totalAudioFrames),std::memory_order_release);
    }
    playedFrames.store(cursor,std::memory_order_release);
}
bool CinematicPlayback::takePicture(CinematicPicture &out){
    return takePictureAt(out,clockMicroseconds());
}
bool CinematicPlayback::takePictureAt(CinematicPicture &out,uint64_t presentationMicroseconds){
    if(!ready.load(std::memory_order_acquire) || stopping.load(std::memory_order_acquire) ||
       failed.load(std::memory_order_acquire))return false;
    const auto time=std::min(presentationMicroseconds,clockMicroseconds());
    auto r=pictureRead.load(std::memory_order_relaxed);
    const auto w=pictureWrite.load(std::memory_order_acquire);
    bool changed=false;
    while(r<w && pictures[r%pictureCapacity].timeMicroseconds<=time){
        auto &picture=pictures[r%pictureCapacity];
        if(!picture.pixels.empty()){
            out.pixels.swap(picture.pixels); // Recycle the old allocation on the producer.
            out.index=picture.index;out.timeMicroseconds=picture.timeMicroseconds;changed=true;
        }
        ++r;
    }
    pictureRead.store(r,std::memory_order_release);
    return changed;
}
}
