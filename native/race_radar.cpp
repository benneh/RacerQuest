// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_radar.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
RadarSamples collectOriginalRadarSamples(const Route &route,Vec3 center,float range,float density,int variant,unsigned maximum) {
    RadarSamples out;
    if(route.type!=1)return out;
    if(!std::isfinite(range)||range<=0||!std::isfinite(density)||density<1||density>64||maximum>190)
        throw std::invalid_argument("Invalid radar sampling input");
    if(route.points.empty())return out;
    out.points.reserve(maximum);auto cursor=initRoute(route);const float step=1.f/density;
    for(size_t node=0;node<route.points.size();++node) {
        const auto &start=route.points[node];unsigned edges=start.nextCount;
        if(variant) {
            if(node==1)edges=1;
            else if((variant==1&&node>=99&&node<=113)||(variant==2&&node>=103&&node<=115)||
                    (variant==3&&node>=132&&node<=144))continue;
        }
        cursor.nodes[0]=int(node);cursor.branchFlags=0;
        float fromX=start.position.x-center.x,fromY=start.position.y-center.y;
        for(unsigned edge=0;edge<edges;++edge) {
            if(edge>=start.next.size()||start.next[edge]<0||size_t(start.next[edge])>=route.points.size())
                throw std::runtime_error("Invalid radar spline edge");
            cursor.branchFlags=(cursor.branchFlags&~1)|(edge?1:0);cursor.nodes[1]=start.next[edge];
            const auto &end=route.points[cursor.nodes[1]].position;
            const long double endX=static_cast<long double>(end.x)-center.x,endY=static_cast<long double>(end.y)-center.y;
            if((fromX<-range&&endX<-range)||(fromX>range&&endX>range)||
               (fromY<-range&&endY<-range)||(fromY>range&&endY>range))continue;
            cursor.t=0;
            do {
                const auto p=evaluateRoute(route,cursor,0).position;
                fromX=p.x-center.x;fromY=p.y-center.y;
                if(fromX<range&&-fromX<range&&fromY<range&&-fromY<range) {
                    if(out.total<maximum)out.points.push_back({fromX,fromY,0});
                    ++out.total;
                }
                cursor.t+=step;
            }while(cursor.t<1);
        }
    }
    return out;
}
RadarPlan planOriginalRaceRadar(const RadarInput &in) {
    RadarPlan out;out.mode=in.mode;out.alpha=in.alpha;
    if(in.localPlayers==0)return out;
    if(in.localPlayers!=1||in.mode<2||!std::isfinite(in.dt)||in.dt<0)
        throw std::invalid_argument("Invalid single-player radar input");
    if(out.mode>4)out.mode=2;
    out.collect=out.mode==2||out.mode==3;
    out.alpha=std::clamp(float(static_cast<long double>(in.alpha)+(out.collect?2:-2)*static_cast<long double>(in.dt)),0.f,1.f);
    if(!out.collect)return out;
    out.range=out.mode==2?1500.f:500.f;
    out.density=out.mode==3?8.f:in.planet==1&&in.track==3?3.f:5.f;
    float dx=in.viewForward.x,dy=in.viewForward.y;
    // 0x42f8c0 spills squared length before0x480670 returns a float sqrt.
    const float squared=float(static_cast<long double>(dx)*dx+static_cast<long double>(dy)*dy);
    const float magnitude=float(std::sqrt(static_cast<long double>(squared)));
    if(magnitude>=.0001f){dx=float(dx/magnitude);dy=float(dy/magnitude);}
    const float signedRange=in.mirror?-out.range:out.range;
    out.dots.reserve(190);
    auto add=[&](int type,long double x,long double y){
        if(out.dots.size()<190)out.dots.push_back({type,int16_t(int(x+264)),int16_t(int(82-y))});
    };
    for(size_t i=0;i<std::min<size_t>(170,in.trackPoints.size());++i) {
        const auto &p=in.trackPoints[i];
        const long double px=static_cast<long double>(p.x)*25/signedRange,py=static_cast<long double>(p.y)*25/out.range;
        add(0,py*(-dx)+px*dy,px*dx+py*dy);
    }
    auto project=[&](int type,long double x,long double y,bool start){
        const long double px=x*25/signedRange,py=y*25/out.range;
        const float sx=float(px*dy+py*(-dx));
        const float sy=float(static_cast<long double>(float(px))*dx+(start?static_cast<long double>(float(py)):py)*dy);
        if(sx<25&&-sx<25&&sy<25&&-sy<25)add(type,sx,sy);
    };
    for(int i=0;i<4;++i){
        const long double offset=(i-1.5L)*out.range*.05f;
        project(1,offset*in.startSide.x+in.startPosition.x-in.viewPosition.x,
                  offset*in.startSide.y+in.startPosition.y-in.viewPosition.y,true);
    }
    for(size_t i=0;i<in.racers.size();++i) {
        const auto &r=in.racers[i];
        if(int(i)==in.local||!(r.flags&1)||(r.flags&2))continue;
        project(out.mode==2?2:3,static_cast<long double>(r.position.x)-in.viewPosition.x,
                static_cast<long double>(r.position.y)-in.viewPosition.y,false);
    }
    if(in.local>=0&&size_t(in.local)<in.racers.size()&&(in.racers[in.local].flags&1)) {
        const auto p=in.racers[in.local].position;
        project(4,static_cast<long double>(p.x)-in.viewPosition.x,static_cast<long double>(p.y)-in.viewPosition.y,false);
    }
    return out;
}
} // namespace rq
