// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_surface.hpp"
namespace rq {
#pragma clang fp contract(off)
namespace {
Vec3 product(Vec3 a,Vec3 b) {
    return {float(double(a.y)*b.z-double(a.z)*b.y),float(double(a.z)*b.x-double(a.x)*b.z),float(double(a.x)*b.y-double(a.y)*b.x)};
}
double sum(Vec3 a,Vec3 b) {return double(a.x)*b.x+double(a.z)*b.z+double(a.y)*b.y;}
double squareDistance(Vec3 a,Vec3 b,bool roundY=false) {
    const double x=double(a.x)-b.x,y=double(a.y)-b.y,z=double(a.z)-b.z;
    return x*float(x)+z*float(z)+y*(roundY?double(float(y)):y);
}
float component(Vec3 v,unsigned i){return i==0?v.x:i==1?v.y:v.z;}
unsigned dominant(Vec3 v) {
    const float x=std::abs(v.x),y=std::abs(v.y),z=std::abs(v.z);
    return y<=x?(z<=x?0:2):(z<=y?1:2);
}
bool inside(Vec3 p,Vec3 a,Vec3 b,Vec3 c,Vec3 ab,Vec3 bc,Vec3 ca) {
    const auto area=product(ab,bc);
    if(area.x==0&&area.y==0&&area.z==0)return false;
    const auto u=product(a-p,ab),v=product(b-p,bc),w=product(c-p,ca);
    const auto magnitude=[](Vec3 n){return double(std::abs(n.x))+std::abs(n.y)+std::abs(n.z);};
    if(magnitude(u)<=double(.0001f)) {
        if(magnitude(v)<double(.001f))return true;
        const unsigned axis=dominant(v);
        return component(v,axis)>=0?component(w,axis)>=0:component(w,axis)<=0;
    }
    const unsigned axis=dominant(u);
    return component(u,axis)>=0?(component(v,axis)>=0&&component(w,axis)>=0):(component(v,axis)<=0&&component(w,axis)<=0);
}
Vec3 segment(Vec3 p,Vec3 a,Vec3 b) {
    const Vec3 d=b-a;
    const double lengthSquared=(double(b.x)-a.x)*d.x+(double(b.y)-a.y)*d.y+double(d.z)*d.z;
    if(lengthSquared<=.001)return a;
    const float t=float((sum(d,p)-sum(d,a))/lengthSquared);
    if(t<=0)return a;if(t>=1)return b;
    return {float(double(a.x)+double(d.x)*t),a.y+float(double(d.y)*t),a.z+float(double(d.z)*t)};
}
}
GarageSurfaceHit originalGarageClosestTriangle(Vec3 query,Vec3 a,Vec3 b,Vec3 c,float limit) {
    const auto ab=b-a,bc=c-b,ca=a-c;auto normal=product(ab,bc);
    // Both the squared sum passed to Sqrt and Sqrt's return are stored as floats.
    const double n=float(std::sqrt(double(float(sum(normal,normal)))));
    if(n>=.0001f)normal={float(normal.x/n),float(normal.y/n),float(normal.z/n)};
    const float plane=float(sum(a,normal));
    const bool reverse=(double(query.x)-a.x)*normal.x+(double(query.z)-a.z)*normal.z+
                       (double(query.y)-a.y)*normal.y<0;
    const double offset=double(plane)-sum(query,normal);
    const Vec3 shift{float(double(normal.x)*offset),float(double(normal.y)*offset),float(double(normal.z)*offset)};
    Vec3 projected=query+shift;
    float distance=float(squareDistance(query,projected));
    double comparison=distance;
    if(limit>0&&limit<distance)return {-1,projected,{}};
    if(!inside(projected,a,b,c,ab,bc,ca)) {
        const Vec3 candidates[]={segment(projected,a,b),segment(projected,b,c),segment(projected,c,a)};
        projected=candidates[0];double closest=squareDistance(query,projected,true);
        for(unsigned i=1;i<3;++i) {
            const double next=squareDistance(query,candidates[i]);
            if(next<closest){projected=candidates[i];closest=float(next);}
        }
        distance=float(closest);
        comparison=closest;
    }
    return {distance,projected,reverse?normal*-1:normal,comparison};
}
GarageAttachmentPose garageAttachmentPose(const Mat4 &frame,Vec3 point,Vec3 direction) {
    const Vec3 translated{float(double(frame.m[0])*point.x+double(frame.m[4])*point.y+double(frame.m[8])*point.z+frame.m[12]),
                          float(double(frame.m[1])*point.x+double(frame.m[5])*point.y+double(frame.m[9])*point.z+frame.m[13]),
                          float(double(frame.m[2])*point.x+double(frame.m[6])*point.y+double(frame.m[10])*point.z+frame.m[14])};
    return {translated,{float(double(frame.m[0])*direction.x+double(frame.m[4])*direction.y+double(frame.m[8])*direction.z),
                              float(double(frame.m[1])*direction.x+double(frame.m[5])*direction.y+double(frame.m[9])*direction.z),
                              float(double(frame.m[2])*direction.x+double(frame.m[6])*direction.y+double(frame.m[10])*direction.z)}};
}
}
