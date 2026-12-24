// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_sites.hpp"
namespace rq {
#pragma clang fp contract(off)
std::array<FrontendActorProfile,2> originalGarageBackground(const FrontendGarageBounds &bounds,OriginalRandom &random) {
    std::array<FrontendActorProfile,2> result;
    for(unsigned i=0;i<2;++i) {
        auto &p=result[i];p.model=111+i;p.scale=i?.4f:2.5f;p.speed=1;
        p.start=.03333f;p.end=i?4.2f:14.3333f;p.loop=true;p.transition=p.loopTransition=.2f;
    }
    const auto &left=bounds[1];
    const float near=left[1].y-(-500.f);
    const float y=float((double(left[1].y)-(-1500.)-near)*double(random.next())*0x1p-31+near);
    const float x=float(double(random.next())*0x1p-31*2000-1000);
    result[1].position={x,y,-157};result[1].heading=float(double(random.next())*0x1p-31*360);
    const float edge=left[0].x-500;
    const float otherY=float((double(left[1].y)-(-1000.))*double(random.next())*0x1p-31-1000);
    const float otherX=float((double(left[0].x)-1000-edge)*double(random.next())*0x1p-31+edge);
    result[0].position={otherX,otherY,-157};result[0].heading=float(double(random.next())*0x1p-31*360);
    return result;
}
std::array<unsigned,4> originalGarageWorkOrder(OriginalRandom &random) {
    std::array<unsigned,4> result;
    for(unsigned i=0;i<4;++i) {
        unsigned candidate;
        do {candidate=unsigned(double(random.next())*0x1p-31*4);}
        while(std::find(result.begin(),result.begin()+i,candidate)!=result.begin()+i);
        result[i]=candidate;
    }
    return result;
}
Vec3 originalGarageWorkerPosition(unsigned kind,Vec3 p) {
    switch(kind) {
    case 0:p.z-=90;break;
    case 1:p.x-=p.x>=0?-30.f:30.f;p.z-=20;break;
    case 2:p.x-=30;p.z-=20;break;
    case 3:p.x+=30;p.z-=20;break;
    default:throw std::runtime_error("Invalid garage work site");
    }
    return p;
}
GarageWorkSite originalGarageWorkSite(unsigned kind,const FrontendGarageBounds &b,
    const std::array<Mat4,3> &parts,bool rightEngine,bool leftEngine,OriginalRandom &random,
    const GarageSurfaceProbe &probe) {
    if(kind>3||!probe)throw std::runtime_error("Invalid garage work site/probe");
    const unsigned rightPart=rightEngine?1:5,leftPart=leftEngine?2:5;
    const unsigned leftTarget=rightEngine?17:45,rightTarget=leftEngine?31:45;
    auto part=[&](unsigned h)->const Mat4&{return parts[h==1?0:h==2?1:2];};
    auto side=[&]{return int(double(random.next())*0x1p-31*2)*2-1;};
    const float low=float((double(b[1][1].y)-double(b[1][0].y)*-2)*double(1.f/3));
    auto y=[&]{return float((double(b[1][1].y)-low)*double(random.next())*0x1p-31+low);};
    GarageWorkSite result;result.kind=kind;
    if(kind==0) {
        result.state=14;
        do {
            const float qy=y();
            const float x=float((double(b[1][1].x)-b[1][0].x)*double(random.next())*0x1p-31+b[1][0].x);
            const float qx=float(double(side())*x);
            result.partHeader=qx>=0?rightPart:leftPart;result.targetHeader=qx>=0?rightTarget:leftTarget;
            result.point=probe(result.targetHeader,{qx,qy,-157});++result.probes;
        }while(result.point.z-90-32<=-157&&result.probes<21);
        result.position=result.point;
        const auto &center=part(result.partHeader);
        result.heading=frontendDroidHeading(result.position.x-center.m[12],center.m[13]-result.position.y);
    }else {
        if(kind==1) {
            const auto &center=parts[2];const float qy=float(double(b[2][1].y-b[2][0].y)*double(random.next())*0x1p-31+b[2][0].y);
            const float qx=float((double(b[2][0].x)-30)*side());result.partHeader=5;result.targetHeader=45;
            result.point=probe(45,{qx,qy,center.m[14]});
        }else {
            result.partHeader=kind==2?leftPart:rightPart;result.targetHeader=kind==2?leftTarget:rightTarget;
            const float qx=kind==2?b[1][0].x-30:b[0][1].x+30;
            result.point=probe(result.targetHeader,{qx,y(),part(result.partHeader).m[14]});
        }
        result.probes=1;result.position=originalGarageWorkerPosition(kind,result.point);
        result.heading=frontendDroidHeading(result.position.x-result.position.x*-1,0);
    }
    return result;
}
}
