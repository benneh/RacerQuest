// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "frontend.hpp"
#include "frontend_font.hpp"
#include "frontend_course_options.hpp"
#include "physics.hpp"
#include "pod_exhaust.hpp"
#include "watto_behavior.hpp"
#include "garage_sites.hpp"
#include "garage_workers.hpp"
#include "garage_craft_surface.hpp"
#include "garage_effects.hpp"
#include "cantina_background.hpp"
#include "frontend_taunt.hpp"
#include "frontend_vehicle_intro.hpp"
namespace rq {
struct FrontendActor {
    FrontendActorProfile profile;
    uint32_t root=0,pivot=0,yawNode=0;
    bool cancelAnimatedYaw=false;
    bool rootMotion=false,pivotReady=false;
    float previousPivotY=0;
    std::vector<Mat4> meshTransforms;
    void initialize(Track &,const Bytes &model);
    void setProfile(Track &,const FrontendActorProfile &);
    void advance(Track &,float dt);
    void place(Track &);
};
struct FrontendShopScene {
    FrontendFonts fonts;
    FrontendStatSprites statSprites;
    FrontendDealSprites dealSprites;
    std::array<PodStats,23> baseStats;
    FrontendCamera camera;
    FrontendCamera partsCamera,droidCamera;
    std::array<FrontendCamera,40> cameras;
    FrontendCameraMove junkyardCamera;
    FrontendCameraMove inspectionCamera;
    OriginalRandom cameraRandom;
    // Browse, junkyard camera in, part in, inspect, part out, camera out, shop entry/view change.
    unsigned inspectionPhase=0;
    bool normalCameraReady=false;
    FrontendCardSlide dealSlide;
    bool inspectionBusy() const {return dealSlide.direction!=0||inspectionPhase==1||inspectionPhase==2||inspectionPhase==4||inspectionPhase==5||inspectionPhase==6;}
    bool inspectionReady() const {return inspectionPhase==3&&!layout.moving&&dealSlide.settled();}
    void advanceInspection(bool requested,unsigned selected,float dt,const FrontendCamera *observer=nullptr);
    bool junkyard=false;
    std::array<int8_t,16> junkyardSlots{};
    Vec3 wattoPlayer;
    void prepareArea(bool yard,const std::array<int8_t,16> &slots,unsigned selected,float dt,bool opening=false);
    FrontendShopProfile profile;
    FrontendShopLayout layout;
    std::vector<unsigned> offers;
    // Room,42 catalog models,Watto,then four possible sale droids.
    std::array<Track,49> parts; // Final part is the separate junkyard room (85).
    std::array<FrontendActor,5> actors;
    std::array<FrontendActorProfile,11> wattoProfiles;
    WattoBehavior watto;
    WattoRoute wattoRoute;
    OriginalRandom wattoRandom;
    unsigned wattoPilot=0;
    OriginalSpeechDispatch wattoSpeech;
    void setWattoState(int state);
    std::array<std::array<FrontendActorProfile,4>,4> droidProfiles;
    std::array<std::array<FrontendActorProfile,2>,4> droidWalkProfiles;
    std::array<Vec3,3> droidRoute;
    std::array<int,4> droidWaypoints{-1,-1,-1,-1};
    OriginalRandom droidRandom;
    std::array<int,4> droidStates{5,5,5,5};
    int inspectedDroid=-1;
    bool droidView=false;
    void inspectDroid(bool enabled,unsigned forSale);
    void setDroidState(unsigned index,int state);
    void departDroid(unsigned index);
    void resetDroids();
    bool droidDeparting(unsigned index) const {return droidWaypoints.at(index)>=0;}
    bool hasDepartingDroids() const {return std::any_of(droidWaypoints.begin(),droidWaypoints.end(),[](int v){return v>=0;});}
    void react(bool accepted);
    void advance(float dt);
};
FrontendShopScene loadFrontendShopScene(const std::string &directory,const std::string &executable);
struct FrontendShopPilot {
    unsigned pilot=0;
    unsigned slot=28;
    Track model;FrontendActor actor;
    std::array<FrontendActorProfile,14> clips;
    ShopPilotState state;
    OriginalRandom random;
    float idleTime=0,idleDelay=3;
    std::function<void(OriginalRandom &)> idleSpeech;
    bool junkyard=false;
    void prepareArea(bool yard,const FrontendCamera &camera);
    FrontendCamera viewCamera;
    Vec3 restrictedIdleTarget;
    void enter(int next);
    void advance(float dt);
    void react(bool accepted){enter(accepted?0x19:0x1a);}
};
FrontendShopPilot loadFrontendShopPilot(const std::string &directory,const std::string &executable,unsigned pilot);
struct FrontendVehicleIntroGuide {
    unsigned slot=56,kind=2;
    float height=0;
    std::optional<FrontendShopPilot> pilot;
    Track droidModel;
    FrontendActor droid;
    std::array<FrontendActorProfile,4> droidClips;
    int droidState=0;
    Vec3 target;
    bool droidTowerClearance=false;
    Vec3 droidRouteStart;
    Vec3 droidDisplayPosition;
    bool droidDisplayReady=false;
    struct RoutePoint {Vec3 position;float distance=0;};
    std::vector<RoutePoint> droidDisplayRoute;
    float droidRouteDistance=0,droidWalkSpeed=0;
    void buildDroidDisplayRoute();
    void prepareDroidDisplayRoute(Vec3 exitTarget);
    Vec3 droidRoutePosition(float distance) const;
    Track &model(){return pilot?pilot->model:droidModel;}
    const Track &model() const{return pilot?pilot->model:droidModel;}
    const std::vector<Mat4> &transforms() const{return pilot?pilot->actor.meshTransforms:droid.meshTransforms;}
    Vec3 position() const;
    void placeDroid(float dt=0);
    int state() const{return pilot?pilot->state.state:droidState;}
    void command(int animation);
    void setTarget(Vec3 next);
    void restore(Vec3 position);
    void advance(float dt);
};
FrontendVehicleIntroGuide loadFrontendVehicleIntroGuide(const std::string &directory,const std::string &executable,int pilot,
    const FrontendVehicleIntroActorEntry &,float idleDelayOverride=-1);
// CPU-owned data; creation belongs on the loader thread. GPU upload is separate.
struct FrontendCantinaActors {
    uint32_t pilotMask=0x7fffff;
    unsigned profileSlot=0;
    bool actorsPresented=true;
    CantinaVisitors visitorSelection;
    CantinaBackgroundLayout backgroundLayout;
    std::array<Track,2> backgroundGeometry;
    std::array<FrontendActor,2> backgroundActors;
    std::array<std::optional<FrontendShopPilot>,2> visitingPilots;
    Track emptyVisitor;
    const Track &actorPart(unsigned index) const;
    void advanceCantinaActors(float dt);
};
FrontendCantinaActors loadFrontendCantinaActors(const std::string &directory,const std::string &executable,
    uint32_t pilotMask,unsigned profileSlot=0,uint32_t seed=0x2750250);
struct FrontendCourseScene : FrontendCantinaActors {
    std::string assetDirectory,assetExecutable;
    FrontendFonts fonts;
    FrontendHubLabels hubLabels;
    FrontendCourseWinningsLabels courseOptionLabels;
    FrontendCourseInfoArtwork courseInfoArtwork;
    FrontendStatSprites statSprites;
    std::array<FrontendCamera,40> cameras;
    std::array<CourseRaceInfo,25> courses;
    Track room,moon;
    FrontendProjector projector;
    std::array<Track,8> planets;
    // Largest authored texture on each planet is its surface map.  Keep the
    // texture slot so CourseInfo can reuse it on the third hologram display.
    std::array<unsigned,8> planetSurfaceTextures{};
    std::array<Track,25> maps;
    FrontendPlanetSystem system;
    FrontendCameraMove camera;
    FrontendProjectorFrame projectorFrame;
    OriginalRandom random;
    unsigned course=0;
    float transition=0;
    bool details=false,hub=false;
    // 0 room, 1 projector, 2 shared moon, 3..10 planets, 11..35 maps, 36..39 characters.
    const Track &part(unsigned index) const;
    void select(unsigned catalogIndex);
    void advance(float dt);
};
FrontendCourseScene loadFrontendCourseScene(const std::string &directory,const std::string &executable,
    uint32_t pilotMask=0x7fffff,unsigned profileSlot=0);
struct FrontendVehicleIntroDraw {unsigned part=0;Mat4 world;};
struct FrontendVehicleIntroScene {
    FrontendCourseScene cantina;
    std::array<FrontendVehicleIntroGuide,2> guides;
    FrontendVehicleIntroMetadata metadata;
    FrontendVehicleIntroPlacement placement;
    FrontendVehicleIntroState timeline;
    FrontendVehicleIntroFrame frame;
    FrontendCameraMove camera;
    FrontendCamera previousCamera,viewCamera;
    OriginalRandom random;
    unsigned selectedGuide=0;
    double time=0,cameraTime=0;
    bool rewindPending=true;
    SoundEvents sounds;
    std::vector<FrontendVehicleIntroDraw> draws;
    const Track &part(unsigned index) const;
    Mat4 meshTransform(unsigned part,unsigned mesh,const Mat4 &world) const;
    bool meshVisible(unsigned part,unsigned mesh) const;
    void advance(float dt,bool accept=false,bool cancel=false,bool visible=true);
    void place();
    bool takeAudioReset(bool presented){if(!presented)return false;const bool result=rewindPending;rewindPending=false;return result;}
};
FrontendVehicleIntroScene loadFrontendVehicleIntro(const std::string &directory,const std::string &executable,
    bool tournament,uint32_t pilotMask,unsigned profileSlot=0);
struct FrontendRacerAsset {
    unsigned pilot=0;
    PodStats baseStats;
    std::array<float,7> statBars{};
    FrontendRacerProfile profile;
    FrontendPilotProfile pilotProfile;
    uint32_t pilotRoot=0,pilotPivot=0;
    bool pilotVisible=false,garage=false;
    std::array<Track,10> parts;
    std::array<Track,3> shadows; // Garage only; miniature previews retain their original policy.
    std::vector<Mat4> pilotMeshTransforms;
    PodCableAttachments cables;
    PodExhaustState exhaust;
    OriginalRandom exhaustRandom;
    double exhaustTime=0;
    std::array<Mat4,9> pose(const FrontendCamera &camera,float &angle,float transition,float dt) const;
    std::array<Mat4,9> garagePose(double time) const;
    std::array<Mat4,9> displayPose(double time,Vec3 position) const;
    void advancePilot(const FrontendProjector &projector,float dt);
    void advanceExhaust(float dt,float power=-1);
    void advanceExhaust(float dt,const std::array<float,2> &power);
};
FrontendRacerAsset loadFrontendRacer(const std::string &directory,const std::string &executable,unsigned pilot,bool garage=false);
struct FrontendGarageScene {
    Track room;
    std::array<Track,4> equipment;
    FrontendShopPilot pilotActor;
    FrontendGaragePilotProfile pilotEntry;
    FrontendRacerAsset racer;
    unsigned ownedDroids=1;
    std::unique_ptr<GarageCraftSurface> surface;
    std::array<Track,4> workerGeometry;
    std::array<FrontendActor,4> workers;
    std::array<GarageWorkerBehavior,4> workerBehavior;
    std::array<std::array<FrontendActorProfile,6>,4> workerProfiles;
    std::array<GarageCraftAttachment,4> workerAttachments;
    std::array<unsigned,4> workerSites{};
    GarageWorkerSounds workerSounds;
    GarageEngineResponse engineResponse;
    std::array<Track,2> backgroundGeometry;
    std::array<FrontendActor,2> backgroundActors;
    EnergyBinderAsset welding;
    Track workerAuxiliary,workerGround;
    GarageEffectMetadata effectMetadata;
    GarageWorkEffects workerEffects;
    OriginalRandom workerRandom;
    GarageNodePoses workerNodePoses() const;
    void enterWorker(unsigned index,int state);
    FrontendGarageBounds shadowLocalBounds{};
    std::array<bool,3> shadowPresent{};
    std::array<FrontendCamera,40> cameras;
    FrontendCameraMove camera;
    std::vector<unsigned> views;
    OriginalRandom cameraRandom;
    double time=0;
    FrontendInspectionOrbit orbit;
    bool orbitActive=false;
    void advance(float dt);
    void selectView(int direction);
    void focusView(unsigned view,bool preserveOffset);
    void manipulate(float x,float y,float zoom,float dt);
    void prepareUpgrades(unsigned selected);
    Vec3 pilotFocus() const {return {pilotActor.state.position.x,pilotActor.state.position.y,pilotEntry.focusHeight};}
    const Track &part(unsigned index) const;
};
FrontendGarageScene loadFrontendGarage(const std::string &directory,const std::string &executable,unsigned pilot,unsigned ownedDroids=1,double time=0);
struct FrontendUnlockScene {
    Track room,droidGeometry;
    FrontendRacerAsset racer;
    FrontendActor droid;
    FrontendUnlockState timeline,cameraTimeline;
    FrontendCameraMove camera;
    FrontendCamera previousCamera,viewCamera;
    FrontendCamera idleBase;
    Vec3 idleRight{};
    uint32_t idleRandom=0;
    float idleAngle=0;
    bool idleSeeded=false;
    double time=0,cameraTime=0;
    std::array<std::vector<Mat4>,11> meshTransforms;
    const Track &part(unsigned index) const;
    void advance(float dt,bool accept=false,bool cancel=false,bool visible=true);
    void place();
};
FrontendUnlockScene loadFrontendUnlock(const std::string &directory,const std::string &executable,unsigned pilot,uint32_t droidRandom,uint32_t idleRandom);
struct FrontendTauntScene {
    Track room;
    std::array<FrontendRacerAsset,2> racers;
    std::array<FrontendShopPilot,2> pilots;
    // Caption order is rival, then local, matching the original draw order.
    std::array<FrontendTauntCaption,2> captions;
    FrontendTauntMetadata metadata;
    FrontendTauntState timeline;
    FrontendTauntFrame frame;
    FrontendCamera viewCamera;
    double time=0;
    // Room, local pod parts/pilot, rival pod parts/pilot.
    std::array<std::vector<Mat4>,21> meshTransforms;
    const Track &part(unsigned index) const;
    void advance(float dt,bool accept=false,bool cancel=false,bool visible=true);
    void place();
};
FrontendTauntScene loadFrontendTaunt(const std::string &directory,const std::string &executable,unsigned local,unsigned rival);
struct FrontendGarageUpgrades {
    std::array<Track,8> models;
    std::array<unsigned,8> modelIds{};
    std::array<uint32_t,8> roots{};
    std::array<std::vector<Mat4>,8> meshTransforms;
    std::array<uint8_t,7> levels{},health{};
    FrontendUpgradeSprites sprites;
    unsigned selected=0;
    float phase=0,angle=0;
    void advance(float dt,bool visible);
    void place(const FrontendCamera &);
};
FrontendGarageUpgrades loadFrontendGarageUpgrades(const std::string &directory,const std::string &executable,const CareerProfile &);
struct FrontendCeremonyScene {
    // Root scenery, three stands, three awards, three winning pilots.
    std::array<Track,10> parts;
    std::array<uint32_t,7> roots{};
    std::array<FrontendActor,3> actors;
    std::array<std::vector<Mat4>,10> meshTransforms;
    std::array<unsigned,3> winners{},roster{};
    FrontendCeremonyMetadata metadata;
    FrontendCeremonyState timeline;
    FrontendCeremonyState cameraTimeline;
    FrontendCameraMove camera;
    FrontendCamera previousCamera,viewCamera;
    double cameraTime=0;
    void advance(float dt,bool visible=true);
    void place();
};
FrontendCeremonyScene loadFrontendCeremony(const std::string &directory,const std::string &executable,
    const std::array<unsigned,3> &winners,const std::array<unsigned,3> &roster,const std::array<uint32_t,3> &random);
}
