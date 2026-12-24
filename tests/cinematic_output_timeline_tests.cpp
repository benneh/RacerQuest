// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_output_timeline.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace rq;
void check(bool value){if(!value)throw std::runtime_error("output timeline assertion");}
int main(){
    try{
        CinematicOutputTimeline t;
        check(t.position(0)==0);
        check(t.push(0,0,400,400));check(t.push(400,400,400,0));
        check(t.push(800,400,400,100));check(t.push(1200,500,400,400));
        check(t.position(200)==200);check(t.position(399)==399);
        check(t.position(400)==400);check(t.position(700)==400);
        check(t.position(850)==450);check(t.position(1000)==500);
        check(t.position(900)==500); // Timestamp correction never rewinds.
        check(t.position(1300)==600);check(t.position(5000)==900); // No extrapolation past queued audio.
        check(!t.push(1600,900,0,0));check(!t.push(1600,900,10,11));
        CinematicOutputTimeline bounded;
        for(unsigned i=0;i<1024;++i)check(bounded.push(i*10,i*10,10,10));
        check(!bounded.push(10240,10240,10,10));
        check(bounded.position(10240)==10240);check(bounded.push(10240,10240,10,10));
        check(bounded.position(10250)==10250);
        CinematicOutputTimeline concurrent;
        std::atomic<bool> done{false};
        std::thread producer([&]{
            for(unsigned i=0;i<100000;++i)
                while(!concurrent.push(i*10,i*5,10,5))std::this_thread::yield();
            done.store(true,std::memory_order_release);
        });
        uint64_t last=0;
        while(!done.load(std::memory_order_acquire)){
            auto next=concurrent.position(1000000);
            check(next>=last && next<=500000);last=next;
        }
        producer.join();check(concurrent.position(1000000)==500000);
        std::cout<<"PASS output mapping: pause, partial starvation, delay, correction, bounds, 100000 concurrent segments\n";
        return 0;
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
