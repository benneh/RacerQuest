// SPDX-License-Identifier: AGPL-3.0-or-later
#include "film_camera.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <iostream>
using namespace rq;
int main() {
    for (int mode=1; mode<=3; ++mode) {
        FollowCamera camera;
        auto view=camera.update({},0,mode,.01f);
        const float distance=view.position.z;
        const Vec3 eye{.03f,.01f,-.02f}, offset{-.0085f,.0025f,-.014f};
        const Vec3 rig=view.position*(1.f/50.f);
        const Mat4 base=Mat4::translation(rig)*Mat4::yaw(.8f);
        const Vec3 panel=followRadarAnchor(rig,.8f,eye).point(eye+offset);
        assert(length(inverseRigid(base).point(panel)-offset)<1e-6f);
        const Mat4 leaned=base*Mat4::translation({.002f,0,0});
        assert(std::abs(inverseRigid(leaned).point(panel).x-offset.x+.002f)<1e-6f);
        assert(distance == (mode==1?8:mode==2?14:22));
        Vec3 anchor{};
        for (int i=0;i<300;++i) {anchor.z-=.5f; view=camera.update(anchor,0,mode,.01f);}
        assert(std::abs(view.position.z-anchor.z-distance)<.01f);
        anchor.z-=1.f;
        view=camera.update(anchor,0,mode,.01f);
        assert(view.position.z-anchor.z>distance);
        for(int i=0;i<300;++i) {anchor.z-=1;view=camera.update(anchor,0,mode,.01f);}
        view=camera.update(anchor,0,mode,.01f);
        assert(view.position.z-anchor.z<distance);
        for(int i=0;i<300;++i) view=camera.update(anchor,0,mode,.01f);
        assert(std::abs(view.position.z-anchor.z-distance)<.01f);
        const auto paused=camera.update(anchor,1,mode,0);
        assert(length(paused.position-view.position)==0 && paused.yaw==view.yaw);
        camera.reset();
        view=camera.update({1000,0,0},0,mode,.01f);
        assert(view.position.x==1000);
    }
    FollowCamera camera;
    camera.update({},3.13f,1,.01f);
    auto view=camera.update({},-3.13f,1,.01f);
    assert(std::abs(view.yaw-3.13f)<.01f);
    FilmCamera film;
    auto ahead=[](Vec3 &,float distance){return Vec3{0,0,-distance};};
    auto clear=[](Vec3,Vec3 target){return target;};
    constexpr int64_t step=16666667;
    film.update(FilmCamera::Stabilised,0,{},{},{},0,ahead,clear);
    auto head=Mat4::translation({.2f,0,0})*Mat4::yaw(.5f);
    auto shot=film.update(FilmCamera::Stabilised,step,Mat4::translation({0,0,-5}),head,{0,0,-5},0,ahead,clear);
    assert(shot.m[12]>0 && shot.m[12]<.05f && shot.m[14]==-5);
    assert(shot.m[8]>0 && shot.m[8]<.1f && shot.m[1]==0);
    film.reset();
    shot=film.update(FilmCamera::Chase,0,{},head,{},0,ahead,clear);
    assert(shot.m[14]==8 && shot.m[13]==3 && shot.m[12]==0);
    film.reset();
    shot=film.update(FilmCamera::Distant,0,{},head,{},0,ahead,clear);
    assert(shot.m[14]==22 && shot.m[13]==8);
    Vec3 screen=inverseRigid(shot).point({});
    assert(std::abs(screen.y/screen.z)<.06f);
    film.reset();
    auto fixed=film.update(FilmCamera::Trackside,0,{},{},{},0,ahead,clear);
    assert(fixed.m[14]==-195 && fixed.m[12]==17);
    for(int i=1;i<=28;++i) {
        Vec3 seat{0,0,-10.f*i};
        shot=film.update(FilmCamera::Trackside,step*i,{},head,seat,0,ahead,clear);
        assert(length(shot.point({})-fixed.point({}))<.001f);
        Vec3 subject=inverseRigid(shot).point(seat+Vec3{0,0,-2});
        assert(subject.z<0 && std::hypot(subject.x,subject.y)<.001f);
    }
    auto next=[](Vec3 &,float distance){return Vec3{0,0,-290-distance};};
    shot=film.update(FilmCamera::Trackside,29*step,{},{},{0,0,-290},0,next,clear);
    assert(shot.m[14]==-485 && shot.m[12]==-17);
    auto wall=[](Vec3 from,Vec3 to){return from+(to-from)*.5f;};
    shot=film.update(FilmCamera::Trackside,30*step,{},{},{0,0,-292},0,next,wall);
    assert(shot.m[14]==-288 && shot.m[13]==1.5f);
    film.reset();
    auto ground=[](Vec3 from,Vec3 to){
        return to.y<0 ? Vec3{from.x,.35f,from.z} : to;
    };
    shot=film.update(FilmCamera::Flyby,0,{},{},{},0,ahead,ground);
    assert(shot.m[12]==8 && shot.m[14]==-195 && std::abs(shot.m[13]-.7f)<.001f);
    film.reset();
    shot=film.update(FilmCamera::Flyby,0,{},{},{},0,ahead,clear);
    assert(shot.m[14]==8); // No ground under the station.
    for (int mode : {FilmCamera::Side,FilmCamera::LookBack}) {
        film.reset();
        for (int i=0;i<120;++i) {
            Vec3 seat{0,0,-3.f*i};
            shot=film.update(mode,i*step,{},head,seat,0,ahead,clear);
            Vec3 target=inverseRigid(shot).point(seat+Vec3{0,0,-3});
            assert(target.z<0 && std::hypot(target.x,target.y)<.001f);
            if (mode==FilmCamera::Side) assert(shot.m[12]==13);
            else assert(shot.m[14]==seat.z-18);
        }
    }
    film.reset();
    auto oneWall=[](Vec3 from,Vec3 to){return to.x>0 ? from : to;};
    shot=film.update(FilmCamera::Side,0,{},{},{},0,ahead,oneWall);
    assert(shot.m[12]==-13);
    film.reset();
    shot=film.update(FilmCamera::LookBack,0,{},{},{},0,ahead,wall);
    assert(shot.m[14]==4);
    std::cout << "Film camera checks passed\n";
    assert(travelYaw({0,10,0},.7f)==.7f);
    assert(std::abs(travelYaw({0,500,0},.5f))<.001f);
    assert(std::abs(travelYaw({0,500,0},6.2831853f+.5f)-6.2831853f)<.001f);
    assert(std::abs(travelYaw({0,-500,0},0))<=1.001f);
    std::cout << "Follow camera checks passed\n";
}
