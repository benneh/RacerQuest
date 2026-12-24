// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Raw retail PlaySpatialRange parameters. Playback/attachment policy belongs
// to the integration layer, not this original spawn-dispatch calculation.
struct FlameAttackSound {
    int sound=0,priority=0;
    float pitch=0,volume=1;
    int parameter=0;
    unsigned flags=1;
    float minimumDistance=50,maximumDistance=500;
};
struct FlameAttackSpawn {
    bool requested=false;
    Vec3 position;
    std::array<FlameAttackSound,2> sounds{};
    int smokeType=8;
    uint32_t smokeFlags=0;
    float lifetime=8,scale=2;
};
// Retail 0x46ba30. The caller emits the two sounds in order, attempts the
// shared Smok allocation, then registers its owner, including on failure.
// The 15-second timer is set even if the allocation subsequently fails.
FlameAttackSpawn originalFlameAttackSpawn(uint32_t flags0,bool hasFlame,float &timer,
                                        Vec3 position,OriginalRandom &random);
struct FlameAttackTarget {
    bool self=false;
    uint32_t flags0=0,flags1=0;
    Vec3 forward;
};
struct FlameAttackUpdateInput {
    uint32_t flags0=0,flags1=0;
    bool hasFlame=false,detailed=false;
    int smokeType=8;
    float lifetime=0;
    // Original game-coordinate matrices: col0=side,col1=forward,col3=position.
    Mat4 body,engine;
};
struct FlameAttackUpdate {
    bool attached=false,cancel=false;
    Vec3 position,velocity,queryPosition;
    std::array<int,2> ignitedParts{-1,-1};
};
// Flame portion of retail0x46f9a0, after the engine-damage smoke dispatch.
// Targets are the at-most-two nearest query results, in retail object order.
// Each returned part receives status|=8, before any source cancellation.
FlameAttackUpdate updateOriginalFlameAttack(const FlameAttackUpdateInput &,
    const std::vector<FlameAttackTarget> &nearest,OriginalRandom &);
struct FlameQueryObject {Vec3 position;bool disabled=false;};
struct FlameTargetSelection {
    std::array<unsigned,2> indices{};
    std::array<float,2> squaredDistances{};
    unsigned count=0;
};
// Retail0x450e70,one active Test manager,radius squared64,no excluded object.
// Eligibility/self filtering happens after selection in the update above.
FlameTargetSelection selectOriginalFlameTargets(const std::vector<FlameQueryObject> &,Vec3 query,
                                               float maximumDistanceSquared=64);
struct FlameAiInput {
    uint32_t flags0=0;
    unsigned pilot=0;
    float speed=0;
    int completedLaps=0;
    Vec3 position,side;
};
// F0 fragment0x46d1f6..0x46d2dd. Counter0x268 does NOT gate these requests.
unsigned originalAiFlameRequests(const FlameAiInput &,const std::vector<FlameQueryObject> &,
                                 unsigned self);
// F0 fragment0x46d2dd..0x46d335; call after actual spawn dispatch/ownership.
float advanceOriginalFlameTimer(float timer,float raceTime,bool hasFlame,double dt);
} // namespace rq
