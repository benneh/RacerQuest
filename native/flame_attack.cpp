// SPDX-License-Identifier: AGPL-3.0-or-later
#include "flame_attack.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
FlameAttackSpawn originalFlameAttackSpawn(uint32_t flags0,bool hasFlame,float &timer,
                                        Vec3 position,OriginalRandom &random) {
    FlameAttackSpawn result;
    if((flags0&0x6000)||hasFlame)return result;
    result.requested=true;result.position=position;
    for(unsigned i=0;i<2;++i) {
        // FILD/FMULT/FSUB retain extended precision until FSTP. A double
        // intermediate can round a near-halfway pitch to the wrong float.
        const long double unit=static_cast<long double>(random.next())*
            static_cast<long double>(4.656612873077393e-10f);
        const float pitch=float(unit*static_cast<long double>(.04000000000000001)-
            static_cast<long double>(-.23));
        result.sounds[i]={135+int(i),6+int(i),pitch};
    }
    timer=15;
    return result;
}
FlameAttackUpdate updateOriginalFlameAttack(const FlameAttackUpdateInput &input,
    const std::vector<FlameAttackTarget> &nearest,OriginalRandom &random) {
    if(nearest.size()>2)throw std::invalid_argument("Flame query exceeds two retail results");
    FlameAttackUpdate result;
    if(!input.hasFlame||input.smokeType!=8||!(input.lifetime>3))return result;
    result.attached=true;
    const auto &basis=input.detailed?input.engine:input.body;
    const float sideOffset=input.detailed?12.f:15.f;
    float *position[]={&result.position.x,&result.position.y,&result.position.z};
    float *velocity[]={&result.velocity.x,&result.velocity.y,&result.velocity.z};
    float *query[]={&result.queryPosition.x,&result.queryPosition.y,&result.queryPosition.z};
    for(unsigned axis=0;axis<3;++axis) {
        const float forward=float(double(basis.m[12+axis])+basis.m[4+axis]);
        *position[axis]=float(double(forward)+double(sideOffset)*basis.m[axis]);
        *velocity[axis]=basis.m[axis]*10;
        *query[axis]=float(double(*position[axis])+double(*velocity[axis])*.5);
    }
    for(unsigned i=0;i<nearest.size();++i) {
        const auto &target=nearest[i];
        if(target.self||(target.flags0&0x7800)||(target.flags1&0x2000000))continue;
        int part=int(double(random.next())*double(4.656612873077393e-10f)*3);
        const double facing=double(input.body.m[4])*target.forward.x+
            double(input.body.m[5])*target.forward.y+double(input.body.m[6])*target.forward.z;
        if(facing<0)part+=3;
        result.ignitedParts[i]=part;
    }
    result.cancel=(input.flags0&0x87800)||(input.flags1&0x4000);
    return result;
}
FlameTargetSelection selectOriginalFlameTargets(const std::vector<FlameQueryObject> &objects,Vec3 query,
                                               float maximumDistanceSquared) {
    FlameTargetSelection result;
    for(unsigned i=0;i<objects.size();++i) {
        if(objects[i].disabled)continue;
        const auto &p=objects[i].position;
        // The retail x87 sequence retains dx,uses dy*float(dy),and stores/
        // reloads dz before its square. It compares before storing distance.
        const long double dx=static_cast<long double>(p.x)-query.x;
        const long double dy=static_cast<long double>(p.y)-query.y;
        const float dz=float(static_cast<long double>(p.z)-query.z);
        const long double squared=dx*dx+dy*float(dy)+static_cast<long double>(dz)*dz;
        if(!(squared<maximumDistanceSquared))continue;
        unsigned insertion=0;
        while(insertion<result.count&&result.squaredDistances[insertion]<squared)++insertion;
        if(insertion>=2)continue;
        const auto end=std::min(result.count,1u);
        for(unsigned j=end;j>insertion;--j){result.indices[j]=result.indices[j-1];result.squaredDistances[j]=result.squaredDistances[j-1];}
        result.indices[insertion]=i;result.squaredDistances[insertion]=float(squared);
        result.count=std::min(result.count+1,2u);
    }
    return result;
}
unsigned originalAiFlameRequests(const FlameAiInput &input,const std::vector<FlameQueryObject> &objects,
                                 unsigned self) {
    if(self>=objects.size())throw std::invalid_argument("Invalid flame source object");
    if(!(input.flags0&0x80)||input.pilot!=2||!(input.speed>200)||input.completedLaps<2)return 0;
    const auto selected=selectOriginalFlameTargets(objects,input.position,10000);
    unsigned requests=0;
    for(unsigned i=0;i<selected.count;++i) {
        const unsigned target=selected.indices[i];if(target==self)continue;
        const auto delta=objects[target].position-input.position;
        const double lateral=double(input.side.x)*delta.x+double(input.side.y)*delta.y+double(input.side.z)*delta.z;
        if(lateral>0)++requests;
    }
    return requests;
}
float advanceOriginalFlameTimer(float timer,float raceTime,bool hasFlame,double dt) {
    if(!(raceTime>=10))timer=5;
    if(hasFlame){if(!(timer>=5))timer=5;}
    else timer=float(double(timer)-dt);
    return timer;
}
} // namespace rq
