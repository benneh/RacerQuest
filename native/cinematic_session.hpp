// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "android_cinematic.hpp"
#include <future>
namespace rq {
// UI-thread owner. Stream destruction is transferred to a cleanup task; poll()
// never waits. Destruction of the session itself is allowed only at app shutdown.
class CinematicSession {
    std::unique_ptr<AndroidCinematic> movie;
    std::future<void> cleanup;
    std::string message;
    bool paused=false;
    void retire(){
        movie->requestStop();
        cleanup=std::async(std::launch::async,[old=std::move(movie)]() mutable {old.reset();});
    }
public:
    bool busy()const{return movie || cleanup.valid();}
    bool start(const std::string &path,float volume){
        if(busy())return false;
        message.clear();paused=false;
        movie=std::make_unique<AndroidCinematic>(path);
        movie->setVolume(volume);
        return true;
    }
    void stop(){if(movie)retire();}
    void pause(){paused=true;if(movie)movie->setPlaying(false);}
    bool isPaused()const{return paused;}
    AndroidCinematic *current(){return movie.get();}
    const std::string &error()const{return message;}
    void poll(bool focused,bool visible,float volume){
        if(cleanup.valid() && cleanup.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            cleanup.get();
        if(!movie)return;
        paused=!focused || !visible;
        const auto state=movie->state();
        if(state==AndroidCinematic::State::Failed){
            message=movie->error();retire();
        }else if(state==AndroidCinematic::State::Finished || state==AndroidCinematic::State::Stopped){
            retire();
        }else{
            movie->setVolume(volume);
            movie->setPlaying(!paused);
        }
    }
    ~CinematicSession(){if(movie)movie->requestStop();}
};
}
