// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_runtime.hpp"
#include <stdexcept>
namespace rq {
FlameRuntime::Owner &FlameRuntime::owner(unsigned slot) {
    if(slot>=owners.size())throw std::out_of_range("Invalid flame owner slot");
    return owners[slot];
}
void FlameRuntime::retire(unsigned slot) {
    auto &entry=owner(slot);
    if(auto *state=pool().get(entry.handle))state->lifetime=0;
    entry.handle={};
}
void FlameRuntime::resetOwner(unsigned slot){retire(slot);owner(slot)={};}
bool FlameRuntime::synchronize(unsigned slot,uint64_t generation) {
    auto &entry=owner(slot);
    if(entry.bound&&generation<entry.sourceGeneration)return false;
    if(!entry.bound||generation!=entry.sourceGeneration) {
        retire(slot);entry.sourceGeneration=generation;entry.bound=true;
    }
    if(!pool().get(entry.handle))entry.handle={};
    return true;
}
bool FlameRuntime::alive(unsigned slot,uint64_t generation) {
    return synchronize(slot,generation)&&pool().get(owner(slot).handle);
}
bool FlameRuntime::spawn(unsigned slot,uint64_t generation,const FlameAttackSpawn &request) {
    if(!synchronize(slot,generation))return false;
    auto &entry=owner(slot);
    if(!request.requested||pool().get(entry.handle))return pool().get(entry.handle)!=nullptr;
    entry.handle=pool().spawn(request.smokeType,request.smokeFlags,request.lifetime,request.position,request.scale);
    return pool().get(entry.handle)!=nullptr;
}
bool FlameRuntime::sample(unsigned slot,uint64_t generation,FlameAttackUpdateInput &input) {
    input.hasFlame=false;
    if(!synchronize(slot,generation))return false;
    if(auto *state=pool().get(owner(slot).handle)) {
        input.hasFlame=true;input.smokeType=state->type;input.lifetime=state->lifetime;return true;
    }
    return false;
}
bool FlameRuntime::apply(unsigned slot,uint64_t generation,const FlameAttackUpdate &update) {
    auto &entry=owner(slot);
    if(!entry.bound||entry.sourceGeneration!=generation||!update.attached)return false;
    auto *state=pool().get(entry.handle);
    if(!state||state->type!=8||!(state->lifetime>3))return false;
    state->transform.m[12]=update.position.x;state->transform.m[13]=update.position.y;state->transform.m[14]=update.position.z;
    state->velocity=update.velocity;
    if(update.cancel)state->lifetime=0;
    return true;
}
void FlameRuntime::expire(unsigned slot,uint64_t generation) {
    auto &entry=owner(slot);
    if(entry.bound&&entry.sourceGeneration==generation)
        if(auto *state=pool().get(entry.handle))state->lifetime=0;
}
void FlameRuntime::present(unsigned slot,uint64_t generation,const Mat4 &body,const Mat4 *engine) {
    FlameAttackUpdateInput input;input.body=body;input.detailed=engine!=nullptr;if(engine)input.engine=*engine;
    sample(slot,generation,input);OriginalRandom unused;
    // No targets,RNG draws,ignition writes or source cancellation in presentation.
    apply(slot,generation,updateOriginalFlameAttack(input,{},unused));
}
void FlameRuntime::reset() {
    for(unsigned slot=0;slot<owners.size();++slot)retire(slot);
    owners={};internal={};
}
bool FlameRuntime::usePool(SmokePool &candidate) {
    if(&candidate==&internal||external==&candidate)return false;
    reset();external=&candidate;return true;
}
} // namespace rq
