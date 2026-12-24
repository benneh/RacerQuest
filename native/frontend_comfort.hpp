// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend_scene.hpp"
#include "frontend_tower_layout.hpp"
namespace rq {
// Authored cameras continue to drive original scene logic, never the VR observer.
struct StationaryMenuView {
    unsigned key=0;bool valid=false;FrontendCamera camera;
    FrontendCamera select(unsigned room,const FrontendCamera &entry) {
        if(!valid||key!=room){camera=entry;camera.target.z=camera.eye.z;key=room;valid=true;}
        return camera;
    }
};
inline FrontendCamera floorAlignedMenuView(FrontendCamera camera,unsigned scene,float originHeight) {
    // The scene transform subtracts frontTrackingOrigin from both eyes.
    // Add its height above stage floor back in game units (centimetres).
    float floorZ=-60.f; // Cantina and parts shop
    if(scene==2||scene==6||scene==7)floorZ=-157.f; // Hangar
    if(scene==4)floorZ=-145.f; // Junkyard
    if(scene==5)floorZ=0.f; // Podium
    camera.eye.z=floorZ+originHeight*100.f;
    camera.target.z=camera.eye.z;
    return camera;
}
inline FrontendCamera comfortHologramView(FrontendCamera camera) {
    // Stand close enough for the three tabletop presentations to fill the
    // centre of vision while retaining the authored level eye height.
    auto approach=(camera.target-camera.eye)*.15f;approach.z=0;camera.eye=camera.eye+approach;
    auto forward=camera.target-camera.eye;forward.z=0;
    const float distance=length(forward);
    if(distance>1.f)camera.eye=camera.eye+forward*(std::min(20.f,distance-1.f)/distance);
    return camera;
}
// Separate cache identity, with the same cantina floor (key % 16 == 1).
constexpr unsigned vehicleIntroComfortViewKey=17;
inline FrontendCamera comfortVehicleIntroView(const FrontendCamera &reference) {
    auto camera=comfortHologramView(reference);
    auto forward=camera.target-camera.eye;forward.z=0;forward=normalize(forward);
    const Vec3 left{-forward.y,forward.x,0};
    camera.eye=camera.eye-forward*200.f+left*180.f;
    camera.target=reference.target;camera.target.z=camera.eye.z;
    return camera;
}
// The retail racer preview is centered halfway between camera36's eye and
// target. That worked for the moving PC camera, but in room-scale VR it floats
// in front of the projector. Planets already use the target plane; translate
// the complete racer/pilot presentation onto that same plane.
inline Mat4 comfortHologramContentTransform(const FrontendCamera &camera) {
    const auto midpoint=(camera.eye+camera.target)*.5f;
    return gameTransformToVR(Mat4::translation(camera.target-midpoint));
}
inline Mat4 comfortTrackPreviewPose(Mat4 track,const Mat4 &camera,Vec3 hologramCenter,
        float frontOffset=30.f) {
    // DrawTrackPreview positions the map two thirds of the way back toward
    // the moving retail camera.  Retain its authored rotation, scale, and
    // course-specific offset, but anchor that composition to the hologram
    // target and pull it only slightly toward the observer so it reads in
    // front of the planet rather than as a near-camera overlay.
    const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
    const auto biased=eye*.6667f+hologramCenter*.3333f;
    const Vec3 authoredOffset{track.m[12]-biased.x,track.m[13]-biased.y,track.m[14]-biased.z};
    const auto position=hologramCenter+normalize(eye-hologramCenter)*frontOffset+authoredOffset;
    track.m[12]=position.x;track.m[13]=position.y;track.m[14]=position.z;
    return track;
}
inline FrontendActorProfile comfortVehicleIntroDroidProfile(FrontendActorProfile p,Vec3 start) {
    // A local deformation of the retail arc, never a replacement exit target.
    // Ease left as it approaches the tower; rejoin 280 cm left of the start,
    // over two metres before the door. Zero endpoint derivatives preserve both
    // position and facing when the untouched retail route resumes.
    constexpr float approach=60.f,span=280.f,clearance=110.f;
    const float t=std::clamp((start.y-p.position.y)/approach,0.f,1.f);
    const float u=std::clamp((p.position.x-(start.x-span))/span,0.f,1.f);
    const float a=t*t*(3-2*t),b=u*u*(3-2*u);
    if(a==0||b==0)return p;
    const float dx=1-clearance*a*6*u*(1-u)/span;
    const float dy=clearance*b*6*t*(1-t)/approach;
    const float radians=p.heading*float(3.14159265358979323846/180);
    const float x=-std::sin(radians),y=std::cos(radians),warpedX=dx*x+dy*y;
    p.heading+=std::atan2(x*y-y*warpedX,x*warpedX+y*y)*float(180/3.14159265358979323846);
    p.position.x-=clearance*a*b;
    return p;
}
inline FrontendCamera comfortPartsShopView(Vec3 counter) {
    // Stand at the pilot destination, facing the selected part on the counter.
    return {{0,0,100},{counter.x,counter.y,100}};
}
inline FrontendCamera comfortPresentationView(unsigned room,FrontendCamera authored) {
    // The PC unlock camera waits directly in the incoming pod's path and then
    // travels around it. A stationary observer must stand beside that path.
    if(room==6)return {{900,600,8},{0,600,8}};
    // The opening podium shot starts below the winners before rising. Use a
    // level overview that includes all three platforms for the whole sequence.
    if(room==5)return {{550,0,100},{0,0,100}};
    return authored;
}
inline Mat4 comfortMenuPanelPose(const Mat4 &origin,bool inspection=false) {
    // Inspection shares the same eye-level canvas as every other room.
    // A room-specific downward offset can put the entire UI below the floor.
    (void)inspection;
    // The retail front end is a centered 2D composition. Keep it square to
    // the player's forward direction and slightly in front of the hologram
    // tower instead of turning it into a separate side-mounted VR panel.
    return origin*Mat4::translation({0,0,-1.65f});
}
inline Mat4 comfortTowerMenuPose(const Mat4 &origin,const FrontendCamera &view,Vec3 center) {
    // Anchor to the tower's presentation plane, not the observer's eye height.
    // Fit the actual 4:3 menu canvas between the emitter faces; using the
    // square backing quad here shrinks the visible layout by another 25%.
    const auto local=inverseRigid(frontendCameraPose(view)).point(gameToVR(center));
    constexpr float forwardOffset=.35f;
    const float distance=std::max(.1f,-local.z-forwardOffset);
    const float depthRatio=distance/std::max(.1f,-local.z);
    Mat4 size;size.m[0]=size.m[5]=size.m[10]=.66f/1.275f*depthRatio;
    // Pull the centre along the same sightline as the tower so floor-aligned
    // standing and seated observers retain the same clearance at both ends.
    return origin*Mat4::translation({local.x*depthRatio,local.y*depthRatio,-distance})*size;
}
// Calibration was performed before the additional observer-distance adjustment.
// Evaluate it in that reference view, then carry the entire calibrated panel
// into the current view. Re-fitting at the new distance changes its world height
// and size even when the saved calibration numbers are unchanged.
inline Mat4 comfortCalibratedTowerMenuPose(const Mat4 &origin,const FrontendCamera &view,
        FrontendCamera reference,const TowerMenuCalibration &calibration) {
    auto approach=(reference.target-reference.eye)*.15f;approach.z=0;
    reference.eye=reference.eye+approach;
    const auto towerCenter=reference.target;
    reference.eye.z=reference.target.z=view.eye.z;
    const auto base=comfortTowerMenuPose(Mat4{},reference,towerCenter);
    Mat4 size;size.m[0]=size.m[5]=size.m[10]=calibration.scale;
    const auto calibrated=Mat4::translation({calibration.x,calibration.y,calibration.z})*base*size;
    return origin*inverseRigid(frontendCameraPose(view))*frontendCameraPose(reference)*calibrated;
}
inline Mat4 horizonMenuPanelPose(const Mat4 &tracked,float distance=2.f) {
    // Entry/profile panels are created while loading, when the player may be
    // glancing around. Preserve head position and heading, but deliberately
    // discard pitch and roll so the first UI is level with the room horizon.
    const float heading=std::atan2(tracked.m[8],tracked.m[10]);
    return Mat4::translation({tracked.m[12],tracked.m[13],tracked.m[14]})*
        Mat4::yaw(heading)*Mat4::translation({0,0,-distance});
}
inline Mat4 comfortFacingPanelPose(const Mat4 &origin,Vec3 position) {
    const auto local=inverseRigid(origin).point(position);
    return origin*Mat4::translation(local)*Mat4::yaw(-std::atan2(local.x,-local.z));
}
inline Mat4 comfortPartsPanelPose(const Mat4 &origin) {
    // Keep the left edge clear of the counter and anchor to room entry so
    // looking toward the controls doesn't push them farther to the right.
    return comfortFacingPanelPose(origin,origin.point({1.15f,0,-1.4f}));
}
inline Mat4 comfortHologramStatsPose(const FrontendCamera &camera,const Mat4 &origin,
        Vec3 projector,float presentationHeight,bool vehicleStats=false) {
    // Keep the chart beside the ship, below the menu header/arrows and
    // above the footer controls, rather than overlapping the upper UI row.
    projector.z=presentationHeight-5;
    auto position=inverseRigid(frontendCameraPose(camera)).point(gameToVR(projector));
    position.x+=.22f; // Clear the pod's right-hand engine in both eyes.
    if(vehicleStats) {
        // User placement: parallel to the menu, 21 cm left and 9 cm down from the
        // previous chart centre, shared with the planet preview artwork.
        position.x-=.21f;position.y-=.09f;
        return origin*Mat4::translation(position);
    }
    return comfortFacingPanelPose(origin,origin.point(position));
}
inline FrontendCamera comfortGarageView(const FrontendGarageBounds &bounds,const std::array<bool,3> &present,unsigned stop) {
    Vec3 low{1e9f,1e9f,0},high{-1e9f,-1e9f,0};bool found=false;
    for(unsigned i=0;i<3;++i)if(present[i]){found=true;low.x=std::min(low.x,bounds[i][0].x);low.y=std::min(low.y,bounds[i][0].y);high.x=std::max(high.x,bounds[i][1].x);high.y=std::max(high.y,bounds[i][1].y);}
    if(!found)throw std::runtime_error("Garage has no comfort footprint");
    const Vec3 center{(low.x+high.x)*.5f,(low.y+high.y)*.5f,8}; // Floor -157 +165cm.
    const Vec3 stops[]{{center.x,high.y+250,8},{high.x+250,center.y,8},{center.x,low.y-250,8},{low.x-250,center.y,8}};
    return {stops[stop%4],center};
}
inline FrontendGarageBounds comfortGarageSolidBounds(const FrontendRacerAsset &racer,double time) {
    // Authored ground shadows need not cover the entire cockpit. Use solid
    // displayed geometry for VR teleport clearance, keeping original shadows intact.
    FrontendGarageBounds bounds{};auto &low=bounds[0][0],&high=bounds[0][1];
    low={1e9f,1e9f,1e9f};high={-1e9f,-1e9f,-1e9f};
    const auto placements=racer.garagePose(time);bool found=false;
    for(unsigned p=0;p<5;++p){const auto &part=racer.parts[p];const auto root=gameTransformToVR(placements[p]);
        for(const auto &mesh:part.meshes){if(mesh.effect.part>=0)continue;
            const auto local=mesh.transformNode<0?Mat4{}:gameTransformToVR(part.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
            const auto reference=mesh.referenceTransformNode<0?Mat4{}:gameTransformToVR(part.animatedWorldTransforms.at(mesh.referenceTransformNode)*mesh.referenceInverseBind);
            for(const auto &vertex:mesh.vertices){const auto point=vrToGame(root.point((vertex.referencePart>.5f?reference:local).point(vertex.p)));found=true;
                low={std::min(low.x,point.x),std::min(low.y,point.y),std::min(low.z,point.z)};
                high={std::max(high.x,point.x),std::max(high.y,point.y),std::max(high.z,point.z)};
            }
        }
    }
    if(!found)throw std::runtime_error("Garage has no solid comfort bounds");
    return bounds;
}
} // namespace rq
