// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_runtime.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(){try{
    SmokePool pool;FlameRuntime scene;require(scene.usePool(pool),"External pool was not bound");
    std::array<SmokeHandle,8> occupied;
    for(auto &h:occupied)h=pool.spawn(2,0,100,{},1);
    OriginalRandom random{123};float timer=60;
    auto request=originalFlameAttackSpawn(2,false,timer,{},random);
    require(request.requested&&timer==15&&!scene.spawn(0,0,request)&&!scene.alive(0,0),"Full pool changed spawn ownership/timer semantics");
    for(auto h:occupied)require(pool.get(h)&&pool.get(h)->type==2&&pool.get(h)->lifetime==100,"Flame evicted an occupied smoke object");
    pool.get(occupied[0])->lifetime=0;pool.tick(1./120);
    require(scene.spawn(0,0,request)&&scene.alive(0,0),"Released smoke slot was not reused");
    FlameAttackUpdateInput input;require(scene.sample(0,0,input),"Live owner could not be sampled");
    auto update=updateOriginalFlameAttack(input,{},random);require(scene.apply(0,0,update),"Live flame failed to attach");
    const float life=pool.states[0].lifetime;
    for(unsigned i=0;i<100;++i)scene.present(0,0,Mat4::translation({float(i),0,0}),nullptr);
    require(pool.states[0].lifetime==life,"Presentation aged the flame");
    scene.expire(0,0);require(scene.alive(0,0),"Owner cleared before the retail smoke tick");
    pool.tick(1./120);require(!scene.alive(0,0),"Expired owner survived smoke tick");
    auto unrelated=pool.spawn(3,0,20,{},1);scene.retire(0);
    require(pool.get(unrelated)&&pool.get(unrelated)->lifetime==20,"Stale owner killed a reused unrelated particle");
    pool.get(unrelated)->lifetime=0;pool.tick(1./120);
    require(scene.spawn(0,1,request),"Next generation failed to allocate");
    require(!scene.alive(0,2),"Recovery retained an old flame");
    pool.tick(1./120);require(scene.spawn(0,2,request),"Recovery generation could not spawn");
    require(!scene.apply(0,1,update)&&!scene.spawn(0,1,request)&&scene.alive(0,2),"Stale generation affected the current flame");
    scene.sample(0,2,input);update=updateOriginalFlameAttack(input,{},random);update.cancel=true;
    require(scene.apply(0,2,update)&&pool.states[0].lifetime==0,"Source cancellation did not expire the effect");
    pool.tick(1./120);scene.spawn(0,2,request);pool.states[0].lifetime=3;
    const auto point=pool.states[0].transform.point({});scene.present(0,2,Mat4::translation({1000,0,0}),nullptr);
    require(length(pool.states[0].transform.point({})-point)==0,"Final three-second tail followed a new source position");
    SmokePool next;scene.usePool(next);require(!scene.alive(0,0),"New pool inherited old owner identity");
    require(pool.get(occupied[1])&&pool.get(occupied[1])->lifetime>0,"Pool rebinding disturbed unrelated smoke");
    std::cout<<"PASS shared eight-slot allocation/failure,reuse,stale-handle and source-generation guards,recovery retirement,presentation-only attachment,cancellation and detached tail\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
