// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "flame_attack.hpp"
#include "smoke.hpp"
namespace rq {
// Shared scene ownership,independent of GPU state. The VR app supplies its
// existing eight-object pool; headless races use the internal eight-object pool.
class FlameRuntime {
    struct Owner {SmokeHandle handle;uint64_t sourceGeneration=0;bool bound=false;};
    std::array<Owner,20> owners{};
    SmokePool internal;
    SmokePool *external=nullptr;
    Owner &owner(unsigned slot);
    bool synchronize(unsigned slot,uint64_t sourceGeneration);
  public:
    SmokePool &pool(){return external?*external:internal;}
    bool usesPool(const SmokePool &candidate) const{return external==&candidate;}
    bool usePool(SmokePool &);
    void beginStep(double dt){if(!external)internal.tick(dt);}
    void reset();
    void resetOwner(unsigned slot);
    void retire(unsigned slot);
    bool alive(unsigned slot,uint64_t sourceGeneration);
    bool spawn(unsigned slot,uint64_t sourceGeneration,const FlameAttackSpawn &);
    bool sample(unsigned slot,uint64_t sourceGeneration,FlameAttackUpdateInput &);
    bool apply(unsigned slot,uint64_t sourceGeneration,const FlameAttackUpdate &);
    void expire(unsigned slot,uint64_t sourceGeneration);
    void present(unsigned slot,uint64_t sourceGeneration,const Mat4 &body,const Mat4 *engine);
};
} // namespace rq
