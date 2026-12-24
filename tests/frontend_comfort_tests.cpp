#ifdef NDEBUG
#undef NDEBUG
#endif
#include "frontend_comfort.hpp"
#include "menu_pointer.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace rq;

static Mat4 pitch(float angle) {
    Mat4 result;
    result.m[5]=result.m[10]=std::cos(angle);
    result.m[6]=std::sin(angle);result.m[9]=-result.m[6];
    return result;
}
static Mat4 roll(float angle) {
    Mat4 result;
    result.m[0]=result.m[5]=std::cos(angle);
    result.m[1]=std::sin(angle);result.m[4]=-result.m[1];
    return result;
}

int main() {
    const auto shop=comfortPartsShopView({-14,101,35});
    assert(shop.eye.x==0&&shop.eye.y==0&&shop.target.x==-14&&shop.target.y==101);
    const auto seated=floorAlignedMenuView(shop,3,1.2f);
    assert(std::abs(seated.eye.z-60)<.001f&&seated.target.z==seated.eye.z);
    for(float heading:{0.f,1.4f,-2.f}) {
        const auto origin=Mat4::translation({.2f,1.3f,-.1f})*Mat4::yaw(heading);
        const auto side=comfortPartsPanelPose(origin);
        const auto local=inverseRigid(origin)*side;
        assert(local.point({-.91f,0,0}).x>.4f&&local.m[14]<-1.02f);
        Vec3 hit;
        assert(!menuPointerHit(side,origin,hit));
        assert(menuPointerHit(side,origin*Mat4::yaw(-std::atan2(local.m[12],-local.m[14])),hit));
        assert(length(hit)<.0001f);
        const auto viewer=inverseRigid(side).point(origin.point({}));
        assert(std::abs(viewer.x)<.0001f&&viewer.z>1.7f);
        for(float row:{124.5f,137.5f}) {
            const Vec3 target{(253.f-160)*1.7f/320,(120-row)*1.275f/240,0};
            assert(menuPointerHit(side,side*Mat4::translation(target+Vec3{0,0,1}),hit));
            assert(length(hit-target)<.0001f);
        }
    }
    // Every room's fallback must remain readable above a seated user's floor.
    for(float height:{.9f,1.75f})for(bool inspection:{false,true}) {
        const auto pose=comfortMenuPanelPose(Mat4::translation({0,height,0}),inspection);
        assert(pose.point({0,-.6375f,0}).y>0);
        assert(std::abs(pose.m[14]+1.65f)<.00001f);
        assert(std::abs(pose.m[13]-height)<.00001f);
    }
    const float floorsMetres[]={-.60f,-1.57f,-.60f,-1.45f,0.f,-1.57f,-1.57f,-.60f};
    for(unsigned room=1;room<=8;++room)for(float entryHeight:{.9f,1.75f}) {
        const float floorInLocal=-1.3f;
        const auto origin=Mat4::translation({.2f,floorInLocal+entryHeight,.3f});
        const auto camera=floorAlignedMenuView({{10,20,75},{10,100,120}},room,entryHeight);
        const auto sceneFromLocal=frontendCameraPose(camera)*inverseRigid(origin);
        for(float height:{0.f,.85f,1.8f})
            assert(std::abs(sceneFromLocal.point({.2f,floorInLocal+height,.3f}).y-
                            (floorsMetres[room-1]+height))<.00001f);
    }
    constexpr float yaw=.65f;
    const auto position=Vec3{.4f,1.62f,-.3f};
    const auto tracked=Mat4::translation(position)*Mat4::yaw(yaw)*pitch(.48f)*roll(-.36f);
    const auto panel=horizonMenuPanelPose(tracked);
    const auto expected=Mat4::translation(position)*Mat4::yaw(yaw)*Mat4::translation({0,0,-2});
    for(unsigned i=0;i<16;++i)assert(std::abs(panel.m[i]-expected.m[i])<.00001f);
    assert(std::abs(panel.m[1])<.00001f&&std::abs(panel.m[4])<.00001f);
    std::cout<<"entry menu remains horizon-level\n";
}
