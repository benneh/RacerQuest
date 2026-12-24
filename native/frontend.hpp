// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <array>
#include <functional>
namespace rq {
enum class FrontendHubAction : unsigned {Start,Inspect,Upgrades,Parts,Junkyard,Droids,Racer,Options};
std::vector<FrontendHubAction> frontendHubActions(bool tournament,unsigned players,unsigned droids);
struct FrontendHubDestination {int screen=-1,room=-1;unsigned submode=0;bool start=false;};
FrontendHubDestination frontendHubDestination(FrontendHubAction);
std::array<uint8_t,4> frontendHubRowColour(bool selected,float phase);
// Retail swrUI_RandomizeSpriteAlpha: selected sprite controls remain white,
// but receive a fresh fluorescent-looking opacity in the range 100..255.
uint8_t frontendWidgetShimmerAlpha(uint32_t random);
struct FrontendHubLabel {std::string text;unsigned font=0;bool centered=false,shadow=false;};
struct FrontendHubLabels {FrontendHubLabel title;std::array<FrontendHubLabel,8> actions;};
FrontendHubLabels readFrontendHubLabels(const std::string &executable);
// ResultsMenu (0x439ce0), in authored 320x240 coordinates. The caller supplies
// the already sorted roster; race awards/saves and unfinished-time policy are separate.
struct FrontendResultsRow {
    unsigned pilot=0,spriteSlot=0;
    int iconX=30,iconY=0,positionX=88,nameX=92,timeX=265,profileX=100;
    int positionY=0,nameY=0,timeY=0,profileY=0,local=-1;
    float iconScale=.5f;
    std::array<uint8_t,4> colour{},iconColour{};
};
std::vector<FrontendResultsRow> frontendResultsRows(const std::vector<unsigned> &pilots,
    int localPlace,float scroll,int secondLocalPlace=-1);
struct FrontendResultsScroll {
    float y=0;
    bool moreAbove=false,moreBelow=false;
    void reset(unsigned count,int localPlace,int secondLocalPlace=-1);
    void advance(unsigned count,float axis,float dt);
};
enum class FrontendResultsDestination {Stay=-1,PlanetSelect=12,CircuitCeremony=16};
FrontendResultsDestination frontendResultsDestination(bool tournament,unsigned completedTrack,
    unsigned localPlace,bool accept,bool cancel);
// Original black-overlay ramp, separate from scene selection and asynchronous loading.
struct FrontendFadeRamp {
    float alpha=0;
    int initialFrames=0,endFrames=3;
    unsigned drawnAlpha=0;
    bool step(bool reveal,float dt);
};
struct FrontendSceneFade {
    enum class Phase {Idle,Out,Loading,In};
    Phase phase=Phase::Idle;
    FrontendFadeRamp ramp;
    float waiting=0;
    bool timedOut=false;
    bool busy() const {return phase!=Phase::Idle;}
    float brightness() const {return 1-ramp.drawnAlpha/255.f;}
    void begin();
    // Returns true once at black: caller commits the queued navigation action.
    bool advance(float dt,bool ready);
};
// Shop information-card displacement in the original 320x240 screen coordinates.
struct FrontendCardSlide {
    float offset=-300;
    int direction=0;
    void target(bool visible) {direction=visible?(offset<20?1:0):(offset>-300?-1:0);}
    void advance(float dt);
    bool visible() const {return offset>-300;}
    bool settled() const {return offset==20&&direction==0;}
    // The artwork is baked at its final position into a stationary 1024px VR surface.
    float textureShift() const {return (20-offset)*3.2f/1024;}
};
struct FrontendCamera {
    Vec3 eye, target; // Original game coordinates; preserve room framing separately from head tracking.
};
struct FrontendUnlockState {
    float remaining=12;
    Vec3 position{0,1200,50};
    FrontendCamera initial{},start{},destination{};
    bool retargeted=false,cameraChanged=false,done=false;
    void reset(Vec3 engine);
    void advance(float dt,const FrontendCamera &current,bool accept=false,bool cancel=false,bool visible=true);
};
struct FrontendCeremonyMetadata {
    std::array<float,23> phaseRates{};
    std::array<int,4> announcer{};
    std::array<int,23> delayedPilotCue{};
};
FrontendCeremonyMetadata readFrontendCeremonyMetadata(const std::string &executable);
struct FrontendCeremonyState {
    float remaining=33;
    unsigned stage=0;
    std::array<float,3> phase{},rate{},height{};
    FrontendCamera destination{{300,0,-100},{0,0,-100}};
    bool cameraChanged=false,done=false;
    void reset(const FrontendCeremonyMetadata &,const std::array<unsigned,3> &roster,
               const std::array<uint32_t,3> &random);
    void advance(float dt);
};
struct FrontendShopProfile {Vec3 counter,detailOffset;float centerX=0,centerY=0,radius=0,headingOffset=0;};
FrontendShopProfile readFrontendShopProfile(const std::string &executable);
Mat4 frontendShopPartPose(const FrontendShopProfile &,unsigned item,unsigned selected);
// Original normal-shop carousel state (0x43dba0); detail-camera moves are separate.
struct FrontendShopLayout {
    struct Part {Vec3 position,start,target;float heading=0,swing=0;};
    std::array<Part,42> parts;
    unsigned count=0,selected=0;float elapsed=0,swingTime=0,swingAmount=0;bool moving=false;
    bool details=false,returning=false,dirty=false;float angle=0;Mat4 detailFrame;
    bool junkyard=false;
    std::array<Vec3,7> junkyardPositions;
    void reset(const FrontendShopProfile &,unsigned count,unsigned selected);
    void resetJunkyard(const std::array<FrontendCamera,40> &,const std::array<int8_t,16> &,unsigned selected);
    void advance(const FrontendShopProfile &,unsigned selected,float dt,bool cameraMoving=false);
    void navigate(int direction,float dt);
    void inspect(const FrontendCamera &,bool enabled);
    Mat4 pose(unsigned item) const;
    Mat4 fittedPose() const;
};
Vec3 frontendJunkyardPilotTarget(const FrontendCamera &);
struct FrontendActorProfile {
    unsigned model=0;Vec3 position;float heading=0,scale=1,speed=1,start=0,end=0,transition=.2f,loopTransition=0;
    bool loop=true;
};
std::array<FrontendActorProfile,5> readFrontendShopActors(const std::string &executable);
FrontendActorProfile readFrontendShopReaction(const std::string &executable,bool accepted);
FrontendActorProfile readFrontendDroidProfile(const std::string &executable,unsigned index,int state);
Mat4 frontendActorPose(const FrontendActorProfile &,float pivotY);
Vec3 frontendActorRootMotion(const FrontendActorProfile &,float previousPivotY,float pivotY,uint32_t animationFlags);
struct FrontendActorTurn {float heading=0,targetHeading=0;bool reached=false;};
float frontendDroidHeading(float x,float y);
FrontendActorTurn frontendDroidTurn(Vec3 position,Vec3 target,float heading,float dt);
std::array<Vec3,3> readFrontendDroidRoute(const std::string &executable);
float frontendDroidSpeed(unsigned index,uint32_t random);
int frontendDroidNextWaypoint(int index);
struct FrontendRacerProfile {float scale=1,garageHeight=0;std::array<Vec3,5> offsets;bool sharedCockpit=false,secondaryEngines=false;};
struct FrontendPilotProfile {unsigned model=0;float start=0,end=0;Vec3 finalPosition;};
struct OriginalRandom;
struct FrontendFinishLabels {std::string lap,total;std::array<std::string,4> suffix;};
FrontendFinishLabels readFrontendFinishLabels(const std::string &executable);
struct FrontendFinishCommand {
    enum class Kind {Text,Time,Visible,Position};
    Kind kind=Kind::Text;
    int x=0,y=0,z=0;
    float seconds=0;
    std::array<uint8_t,4> colour{};
    std::string text;
};
// Original single-local-player finish HUD (0x462320); time/record inputs are
// immutable race snapshots, while bestTotal and RNG retain original updates.
std::vector<FrontendFinishCommand> frontendFinishStatistics(const FrontendFinishLabels &,
    const std::array<float,5> &laps,unsigned lapCount,float total,float bestLap,float &bestTotal,
    unsigned place,unsigned racers,float elapsed,bool paused,OriginalRandom &);
FrontendCamera originalShopInspectionCamera(const FrontendShopProfile &,const FrontendCamera &authored,
    FrontendCamera destination,unsigned camera,bool inspect,bool leavingScreen,OriginalRandom &);
Vec3 originalJunkyardWalkingCorrection(Vec3 position,Vec3 target,const FrontendCamera &,float dt);
struct ShopPilotState {
    int state=0,clip=-1,lastIdle=-1;Vec3 position{-20,-100,-60},target{0,0,-60};
    float heading=0,targetHeading=0,speed=1;bool loop=true;float loopTransition=.2f;
};
struct PilotIdleFrame {
    float elapsed=0,delay=0;
    Vec3 position;
    int nextState=-1;
    bool checkWaypoint=false;
};
PilotIdleFrame originalPilotIdleFrame(const ShopPilotState &,unsigned slot,float elapsed,float delay,
                                      float clipTime,float clipEnd,float dt,OriginalRandom &);
struct FrontendGaragePilotProfile {Vec3 position,target;float heading=0,targetHeading=0,focusHeight=0;};
FrontendGaragePilotProfile readFrontendGaragePilotProfile(const std::string &executable,unsigned pilot);
Mat4 frontendGaragePropPose(unsigned index);
Vec3 frontendUpgradeGridPosition(unsigned index);
Mat4 frontendUpgradeGridPose(const FrontendCamera &,unsigned index,unsigned selected,float phase,float angle);
unsigned frontendUpgradeNavigate(unsigned selected,int horizontal,int vertical);
struct FrontendInspectionOrbit {
    float heading=0,pitch=0,radius=400;
    void reset(const FrontendCamera &);
    FrontendCamera step(Vec3 target,float horizontal,float vertical,float zoom,float dt);
};
bool frontendShopPilotEntry(ShopPilotState &,int state,OriginalRandom &,Vec3 restrictedIdleTarget);
std::array<FrontendActorProfile,14> readShopPilotClips(const std::string &executable,unsigned pilot);
FrontendPilotProfile readFrontendPilotProfile(const std::string &executable,unsigned pilot);
Mat4 frontendPilotPose(Vec3 platform,Vec3 finalPosition,float transition,float angle,float pivotY);
// VR keeps the standing pilot centered over the secondary hologram emitter
// instead of walking it toward the retail fixed-camera presentation point.
Mat4 frontendPilotProjectionPose(Vec3 platform,float presentationHeight,float transition,float angle,float pivotY);
FrontendRacerProfile readFrontendRacerProfile(const std::string &executable,unsigned pilot);
std::array<Mat4,5> frontendRacerPose(const FrontendRacerProfile &profile,const FrontendCamera &camera,
                                   float &angle,float transition,float dt);
Mat4 frontendGarageRoot(const FrontendRacerProfile &profile);
// Full-size animated display, fixed floor -157; cockpit Z is independent of the incoming root.
std::array<Mat4,5> frontendDisplayPodPose(const FrontendRacerProfile &,double time,Vec3 position);
std::array<Mat4,5> frontendGaragePodPose(const FrontendRacerProfile &profile,double time);
using FrontendGarageBounds=std::array<std::array<Vec3,2>,3>; // Right, left, cockpit.
std::array<Mat4,3> frontendGarageShadowPose(const FrontendRacerProfile &,double time);
FrontendGarageBounds frontendGarageViewBounds(const FrontendGarageBounds &local,const std::array<bool,3> &present,
                                              const std::array<Mat4,3> &shadows);
std::array<FrontendCamera,4> frontendGarageUpgradeCameras(const std::array<Mat4,5> &parts,const FrontendGarageBounds &bounds);
FrontendCamera frontendGarageCamera(const std::array<Mat4,5> &parts,unsigned view,
    const FrontendCamera &current,bool preserveOffset,OriginalRandom &random);
enum class FrontendScreen : unsigned { Main=3, Inspect=8, Racer=9, Planet=12, Track=13 };
struct FrontendScreenSetup {
    unsigned room=3,camera=36;
    float transition=0;
    std::array<int,3> previewFlags{};
};
// Entry setup only. The original per-screen handler may subsequently request
// another focus/camera move (planet/track handlers focus camera 37).
FrontendScreenSetup setupFrontendScreen(FrontendScreen screen,FrontendScreen previous);
struct FrontendCameraContext {
    unsigned screen=3;
    int pendingScreen=-1,fadeState=0;
    float inspectTime=0;
};
// Original speed-based movement (0x45c560). This moves the scene rig only;
// tracked eye/head offsets must still be applied independently by the renderer.
bool stepFrontendCamera(const FrontendCameraContext &context,float dt,float speed,
                        Vec3 target,Vec3 start,Vec3 &position,float &carriedSpeed);
struct FrontendCameraMove {
    FrontendCamera current{},start{},target{};
    unsigned camera=36;
    int pendingScreen=-1;
    float eyeSpeed=0,targetSpeed=0;
    bool moving=false;
    Vec3 cachedTarget{};
    void focus(const std::array<FrontendCamera,40> &cameras,unsigned item,
               int nextScreen=-1,bool preserveStart=false);
    // Returns true when both original camera components report arrival.
    bool advance(FrontendCameraContext context,float dt);
};
std::array<FrontendCamera, 40> readFrontendCameras(const std::string &executable);
Track parseFrontendScene(const Bytes &model, const Bytes &textures,bool loadAnimations=true);
struct FrontendProjectorInput {
    float transition=0,extra=0;
    bool primary=false,secondary=false;
    Vec3 eye,target;
    // Cached authored local translations for headers 2, 8, 4 and 5.
    std::array<Vec3,4> rest{};
    std::array<bool,9> present{};
};
struct FrontendProjectorFrame {
    std::array<Mat4,9> transforms;
    std::array<bool,9> transformed{},visibilityChanged{},visible{},scroll{};
    std::array<int,9> alpha{{-1,-1,-1,-1,-1,-1,-1,-1,-1}};
    TerrainLight light;
};
FrontendProjectorFrame updateFrontendProjector(float &angle,const FrontendProjectorInput &input,
    float dt,const std::function<uint32_t()> &random);
struct FrontendProjector {
    struct Surface {std::array<int,2> resolution{},offset{};};
    Track geometry;
    std::array<uint32_t,9> headers{};
    FrontendProjectorInput input;
    // Fixed height of camera 36's hologram presentation plane.  The authored
    // scene camera can animate independently after this projector is loaded.
    float presentationHeight=0;
    float angle=0;
    std::vector<Mat4> meshTransforms;
    std::vector<bool> meshVisible;
    std::vector<uint32_t> meshMaterials;
    std::unordered_map<uint32_t,Surface> surfaces;
    FrontendProjectorFrame update(float dt,const std::function<uint32_t()> &random);
};
Vec3 frontendProjectorPosition(const FrontendProjector &,unsigned header);
FrontendProjector loadFrontendProjector(const Bytes &model,const Bytes &textures,
                                       const FrontendCamera &cantinaCamera);
// Retail track IDs (swrRace_TRACK), not the differently ordered trackCatalog.
struct FrontendTrackPreview {
    unsigned model;
    float scaleMultiplier;
    Vec3 offset;
};
const FrontendTrackPreview &frontendTrackPreview(unsigned originalTrack);
// Input/output matrices use original game coordinates. Convert only at rendering.
Mat4 frontendTrackPreviewTransform(unsigned originalTrack, const Mat4 &camera,
                                   Vec3 target, float transition);
unsigned frontendTrackPreviewAlpha(uint32_t originalRandom);
struct FrontendPlanetState {
    float tilt=0,spin=0,speed=0,unusedAngle=0,unusedSpeed=0;
};
struct FrontendMoonState {
    Vec3 radius;
    float angle=0,speed=0,scale=0;
};
struct FrontendPlanetSystem {
    std::array<FrontendPlanetState,8> planets;
    std::array<FrontendMoonState,19> moons;
    std::array<std::array<int,2>,8> moonRanges;
};
FrontendPlanetSystem initializeFrontendPlanets(const std::function<uint32_t()> &random);
unsigned frontendPlanetModel(unsigned planet);
void updateFrontendPlanet(FrontendPlanetState &state,float dt);
void updateFrontendMoon(FrontendMoonState &state,float dt);
Mat4 frontendPlanetTransform(unsigned planet,const FrontendPlanetState &state,
    const Mat4 &camera,const Mat4 &holo,Vec3 center,float transition,float planetScale);
Mat4 frontendMoonTransform(const FrontendPlanetState &planet,const FrontendMoonState &moon,
    const Mat4 &camera,const Mat4 &holo,Vec3 center,float transition);
inline Mat4 frontendCameraPose(const FrontendCamera &camera) {
    const Vec3 forward = normalize(gameDirectionToVR(camera.target - camera.eye));
    const Vec3 right = normalize(cross(forward, {0, 1, 0}));
    const Vec3 up = cross(right, forward);
    if (length(right) < .9f || length(forward) < .9f)
        throw std::runtime_error("Invalid front-end camera direction");
    Mat4 pose = Mat4::translation(gameToVR(camera.eye));
    const Vec3 axes[] = {right, up, forward * -1.f};
    for (unsigned col = 0; col < 3; ++col) {
        pose.m[col * 4] = axes[col].x;
        pose.m[col * 4 + 1] = axes[col].y;
        pose.m[col * 4 + 2] = axes[col].z;
    }
    return pose;
}
}
