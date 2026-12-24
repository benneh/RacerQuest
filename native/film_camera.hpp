// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "follow_camera.hpp"
#include <cstdint>

namespace rq {
// Coordinates here are render metres. All filtering is private to the film camera.
class FilmCamera {
    FollowCamera chase;
    Vec3 headOffset{}, direction{}, tripod{}, station{}, previous{};
    int64_t last = -1;
    bool placed = false;
    float side = 1;
    int64_t retryAt = 0;
    Vec3 stationForward{};
    bool externalFallback = false;
    float trackingYaw = 0;
    bool trackingReady = false;
    static Mat4 aim(Vec3 origin, Vec3 forward) {
        Vec3 back = normalize(forward)*-1.f;
        if (length(back)<.5f) back = {0,0,1};
        Vec3 right = normalize(cross(std::abs(back.y)>.9999f ? Vec3{0,0,1} : Vec3{0,1,0},back));
        Vec3 up = cross(back,right);
        Mat4 pose = Mat4::translation(origin);
        for (int i=0;i<3;++i) {
            Vec3 axis = i==0 ? right : i==1 ? up : back;
            pose.m[4*i]=axis.x; pose.m[4*i+1]=axis.y; pose.m[4*i+2]=axis.z;
        }
        return pose;
    }
public:
    enum Mode { Eye, Stabilised, Chase, Trackside, Distant, Flyby, Side, LookBack, Count };
    static constexpr const char *names[Count] = {"Right eye","Stabilised POV","Smooth chase",
        "Trackside","Distant follow","Low flyby","Side tracking","Look back"};
    float halfAngle(int mode) const {
        if (placed) return .57f + .26f*std::clamp(1.f-length(previous-tripod)/70.f,0.f,1.f);
        if (externalFallback) return .76f;
        return mode==Distant ? .70f : mode==Chase ? .76f : mode==Side ? .68f : .83f;
    }
    void reset() { *this = FilmCamera{}; }
    // The route and visibility callbacks run only for external cameras.
    template<class RouteAhead, class Retract>
    Mat4 update(int mode, int64_t now, Mat4 base, Mat4 head, Vec3 seat, float yaw,
                RouteAhead routeAhead, Retract retract) {
        if (last>=0 && (now-last>250000000 || length(seat-previous)>80.f)) reset();
        float dt = last<0 ? 0 : float(now-last)*1e-9f;
        float blend = last<0 ? 1.f : 1.f-std::exp(-dt/.105f);
        last=now;
        previous=seat;
        if (mode==Stabilised) {
            // Filter in tracking space so the vehicle never lags behind its seat.
            headOffset = headOffset + (head.point({})-headOffset)*blend;
            Vec3 look{-head.m[8],-head.m[9],-head.m[10]};
            direction = dot(direction,look)<-.85f ? look : normalize(direction+(look-direction)*blend);
            Mat4 world = base*aim(headOffset,direction);
            return aim(world.point({}),{-world.m[8],-world.m[9],-world.m[10]});
        }
        Vec3 forward = Mat4::yaw(yaw).point({0,0,-1});
        externalFallback=false;
        if (mode==Trackside || mode==Flyby) {
            // Measure the pass along the road, independent of pod spin or drifting.
            const float passed=dot(seat-station,stationForward);
            if (placed && (passed>90.f || length(seat-station)>285.f ||
                           length(seat-tripod)<4.f || length(retract(seat,tripod)-tripod)>.5f)) {
                placed=false;
                if (passed<=90.f) retryAt=now+700000000;
            }
            if (!placed && now>=retryAt) {
                for (float distance : {195.f,135.f,82.f}) {
                    Vec3 right{-forward.z,0,forward.x};
                    Vec3 candidate=routeAhead(right,distance);
                    Vec3 delta=candidate-seat;
                    if (length(delta)<45.f || length(delta)>260.f || dot(delta,forward)<12.f) continue;
                    for (float sign : {side,-side}) {
                        Vec3 target=candidate+right*(sign*(mode==Flyby ? 8.f : 17.f));
                        if (mode==Flyby) {
                            // Find the road at the lens position, including sloping tracks.
                            Vec3 low=target-Vec3{0,16,0};
                            Vec3 ground=retract(target+Vec3{0,5,0},low);
                            if (length(ground-low)<.01f) continue;
                            target=ground+Vec3{0,.35f,0};
                        } else target.y+=6.f;
                        if (length(retract(seat,target)-target)>.5f) continue;
                        station=candidate;
                        stationForward=normalize(delta);
                        tripod=target;
                        side=-sign;
                        chase.reset();
                        placed=true;
                        break;
                    }
                    if (placed) break;
                }
                if (!placed) retryAt=now+700000000;
            }
            if (placed) return aim(tripod,seat+forward*2.f-tripod);
            externalFallback=true;
        }
        if (mode==Side || mode==LookBack) {
            if (!trackingReady) { trackingYaw=yaw; trackingReady=true; }
            float error=yaw-trackingYaw;
            trackingYaw+=std::atan2(std::sin(error),std::cos(error))*(1.f-std::exp(-dt/.09f));
            const auto rig=Mat4::yaw(trackingYaw);
            const Vec3 subject=seat+forward*3.f;
            if (mode==Side) {
                for (float sign : {side,-side}) {
                    Vec3 target=subject+rig.point({sign*13.f,2.f,2.f});
                    Vec3 origin=retract(seat,target);
                    if (length(origin-subject)<8.f) continue;
                    side=sign;
                    chase.reset();
                    return aim(origin,subject-origin);
                }
            } else {
                Vec3 origin=retract(seat,seat+rig.point({0,2.8f,-18.f}));
                if (length(origin-seat)>11.f) {
                    chase.reset();
                    return aim(origin,subject-origin);
                }
            }
            externalFallback=true;
        }
        const bool distant=mode==Distant;
        auto view=chase.update(seat,yaw,distant ? 3 : 1,dt);
        Vec3 origin=retract(seat,view.position);
        return aim(origin,seat+Mat4::yaw(view.yaw).point({0,0,distant ? -3.f : -4.f})-origin);
    }
};
}
