// SPDX-License-Identifier: AGPL-3.0-or-later
#include "native_shutdown.hpp"
#include <unistd.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <iostream>
#include <stdexcept>
using namespace rq;
static std::atomic<bool> finished{false};static int pipeRead=-1,received=0;
static void finish(ANativeActivity *){finished=true;}
static void process(android_app *app,android_poll_source *){char c;if(read(pipeRead,&c,1)!=1)throw std::runtime_error("Lifecycle pipe failed");if(++received==3)app->destroyRequested=1;}
int main(){try{
    android_app app{};app.userData=&app;app.onAppCmd=[](android_app *,int32_t){};app.onInputEvent=[](android_app *,AInputEvent *){return 1;};
    int pipes[2];if(pipe(pipes))throw std::runtime_error("pipe failed");pipeRead=pipes[0];
    auto *looper=ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);android_poll_source source{LOOPER_ID_USER,&app,process};
    if(ALooper_addFd(looper,pipes[0],LOOPER_ID_USER,ALOOPER_EVENT_INPUT,nullptr,&source)!=1)throw std::runtime_error("Looper registration failed");
    std::thread events([&]{while(!finished)std::this_thread::yield();for(unsigned i=0;i<3;++i){std::this_thread::sleep_for(std::chrono::milliseconds(5));write(pipes[1],"x",1);}});
    finishNativeActivityAfterFailure(&app,finish);events.join();ALooper_removeFd(looper,pipes[0]);close(pipes[0]);close(pipes[1]);
    if(!finished||received!=3||!app.destroyRequested||app.userData||app.onAppCmd||app.onInputEvent)throw std::runtime_error("Fatal shutdown did not drain lifecycle or clear stale App callbacks");
    std::cout<<"PASS fatal-exit finish notification,real Android looper lifecycle drain and detached App callbacks\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
