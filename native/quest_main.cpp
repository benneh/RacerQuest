#include "frontend_comfort.hpp"
#include "native_shutdown.hpp"
#include "pod_reflection.hpp"
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "android_audio.hpp"
#include "cinematic_session.hpp"
#include "cinematic_screen.hpp"
#include "cinematic_sequence.hpp"
#include "dashboard.hpp"
#include "named_career.hpp"
#include "pc_career.hpp"
#include "lan_session.hpp"
#include <deque>
#include <fstream>
#include <random>
#include "frontend_profile.hpp"
#include "frontend_start.hpp"
#include "energy_binder.hpp"
#include "engine_plume.hpp"
#include "fireball.hpp"
#include "frontend_scene.hpp"
#include "frontend_selection_route.hpp"
#include "frontend_course_options.hpp"
#include "gl_scene.hpp"
#include "gpu_timer.hpp"
#include "sun_gpu.hpp"
#include "light_streak_gpu.hpp"
#include "weather_view.hpp"
#include "mirror_track.hpp"
#include "menu_pointer.hpp"
#include "shop_pointer.hpp"
#include "menu_beam.hpp"
#include "opponent_view.hpp"
#include "player_cockpit.hpp"
#include "player_pod_motion.hpp"
#include "local_engine_audio.hpp"
#include "pod_cables.hpp"
#include "pod_exhaust.hpp"
#include "join_meshes.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include "seat_grip_alignment.hpp"
#include "cockpit_alignment.hpp"
#include "controller_model.hpp"
#include "runtime_grip.hpp"
#include "controller_annotations.hpp"
#include "throttle_levers.hpp"
#include "force_feedback.hpp"
#include "race_field.hpp"
#include "race_radar_art.hpp"
#include "race_hud_art.hpp"
#include "race_action_latch.hpp"
#include "race_controls.hpp"
#include "race_voice.hpp"
#include "shop_audio.hpp"
#include "racer_data.hpp"
#include "recovery_view.hpp"
#include "ride_smoothing.hpp"
#include "follow_camera.hpp"
#include "vr_enhancements.hpp"
#include "scene_visibility.hpp"
#include "smoke.hpp"
#include "scrape_effect.hpp"
#include "spatial_audio.hpp"
#include "spatial_doppler.hpp"
#include "tilt_steering.hpp"
#include "tracks.hpp"
#include "track_events.hpp"
#include "track_effects.hpp"
#include "track_fire.hpp"
#include "flame_scenery.hpp"
#include "vehicle.hpp"
#include <functional>
#include <EGL/egl.h>
#if RQ_VIDEO_CAPTURE
#include "live_capture.hpp"
#include "capture_haptics.hpp"
#include "film_camera.hpp"
#endif
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android_native_app_glue.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <future>
#include <iomanip>
#include <jni.h>
#include <memory>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <sstream>
using namespace rq;
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "RacerQuest", __VA_ARGS__)
static void check(XrResult r, const char *what) {
    if (XR_FAILED(r))
        throw std::runtime_error(std::string(what) + ": " + std::to_string(r));
}
#define XR(call) check(call, #call)
static Mat4 pose(XrPosef p) {
    Mat4 m;
    float x = p.orientation.x, y = p.orientation.y, z = p.orientation.z, w = p.orientation.w;
    m.m[0] = 1 - 2 * y * y - 2 * z * z;
    m.m[1] = 2 * x * y + 2 * w * z;
    m.m[2] = 2 * x * z - 2 * w * y;
    m.m[4] = 2 * x * y - 2 * w * z;
    m.m[5] = 1 - 2 * x * x - 2 * z * z;
    m.m[6] = 2 * y * z + 2 * w * x;
    m.m[8] = 2 * x * z + 2 * w * y;
    m.m[9] = 2 * y * z - 2 * w * x;
    m.m[10] = 1 - 2 * x * x - 2 * y * y;
    m.m[12] = p.position.x;
    m.m[13] = p.position.y;
    m.m[14] = p.position.z;
    return m;
}
struct Eye {
    XrSwapchain swap = XR_NULL_HANDLE;
    int width = 0, height = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint depth = 0, fbo = 0;
};
struct Settings : VrEnhancements {
    float refresh = 120, scale = .85f, world = 1, height = 0;
    int steeringMode = 4;
    bool leftHanded = false;
    // Logical hand 0 steers, 1 throttles. This swap is its own inverse.
    int mappedHand(int hand) const { return hand ^ int(leftHanded); }
    int physicalSteering() const {
        return leftHanded && (steeringMode == 1 || steeringMode == 2) ? 3-steeringMode : steeringMode;
    }
    float tiltRange = 60;
    int tiltCurve = 1;
    float tiltDeadZone = 3;
    float effectsVolume = .7f, musicVolume = .6f;
    float seatYawDegrees = 0;
    int pilot = 0;
    bool sunEffects = true;
    bool weatherEffects = true;
    bool sceneryLights = true;
    bool podReflections = true;
    bool raceAntialiasing = true;
    bool throttleLevers = true; // Drawn in the cockpit, whatever the steering mode.
    ForceFeedbackSettings force;
    int hdTextures = 8; // 0 shows the original textures, 8 the added pack at its full size.
    std::array<CockpitSeatCalibration, 23> cockpitSeats{};
};
static constexpr int menuRows = 104;
static constexpr const char *tiltCurveNames[] = {"linear", "progressive", "strong curve"};
static constexpr const char *rideNames[] = {"off", "low", "medium", "high"};
static constexpr const char *steeringNames[] = {"thumbstick", "left wrist twist", "right wrist twist",
                                                "both wrists twist", "tip difference", "wheel (both hands)",
                                                "HOTAS throttles (experimental)"};
struct PreparedTrack {
    CinematicCatalog cinematics;
    std::optional<CareerSave> career;
    std::optional<NamedCareerSave> namedCareer;
    CareerRules careerRules;
    std::array<CareerUpgrade, 42> careerCatalog;
    std::string careerError;
    Track track;
    std::array<Track, trackEffectSlotCount> obstacleEffects;
    SunFlareRules sunRules;
    std::vector<CourseSun> courseSuns;
    std::optional<SunFlareArtwork> sunArtwork;
    LightStreakRules lightRules;
    bool lightSprites=false;
    std::optional<LightStreakArtwork> lightArtwork;
    WeatherRules weatherRules;
    WeatherConfig weatherConfig;
    Track weatherAsset;
    FlameScenery flames;
    CourseAudioConfig courseAudio;
    std::shared_ptr<const RaceVoiceAssets> voices;
    PodModel pod;
    PlayerPodCables cables;
    PlayerPodMotion motion;
    LocalEngineEmitter engineEmitter;
    EnginePlumeProfile plumeProfile;
    Vec3 binderAnchor;
    EnergyBinderAsset binder;
    Track smoke;
    EnergyBinderAsset scrape;
    FireballAsset fireball;
    std::array<std::vector<unsigned>, 23> fireballPalettes;
    std::array<EnergyBinderPose, 2> binderPoses;
    PodVisualOffsets offsets;
    std::array<Vec3, 5> assemblyOffsets;
    std::array<std::string, 23> pilotNames;
    Mesh instruments;
    std::shared_ptr<const RadarArtwork> radarArt;
    std::shared_ptr<const RaceHudArtwork> raceHudArt;
    std::shared_ptr<const Route> radarRoute;
    std::unique_ptr<CollisionWorld> collision;
    std::unique_ptr<PracticeVehicle> vehicle;
    std::string drivingError;
    std::unique_ptr<RaceField> field;
    std::vector<OpponentModel> opponents;
    struct DetailedOpponent {
        bool available = false;
        unsigned pilot = 0;
        PodModel pod;
        PlayerPodCables cables;
        PlayerPodMotion motion;
        EnginePlumeProfile plumeProfile;
    };
    std::vector<DetailedOpponent> detailedOpponents;
    std::string raceError;
};
struct GpuPart {
    Vec3 boundsLow,boundsHigh,boundsCenter;
    float boundsRadius=0;
    bool boundsValid=false;
    std::vector<GpuMesh> meshes;
    std::vector<GLuint> textures;
    std::vector<ModelTransformNode> transformNodes;
    std::vector<Mat4> nodeTransforms;
    uint8_t exhaustPresence = 0, exhaustMaterials = 0;
    void animate(const PodSteeringPose &pose) {
        evaluatePodSteeringNodes(transformNodes, pose, nodeTransforms);
        for (auto &mesh : meshes)
            mesh.animationTransform =
                podSteeringMeshTransform(mesh.transformNode, mesh.inverseBind, nodeTransforms);
    }
    void clear() {
        for (auto &mesh : meshes)
            destroy(mesh);
        if (!textures.empty())
            glDeleteTextures(GLsizei(textures.size()), textures.data());
        meshes.clear();
        textures.clear();
        transformNodes.clear();
        nodeTransforms.clear();
        exhaustPresence = exhaustMaterials = 0;
        boundsValid=false;boundsRadius=0;
    }
    // One bounded upload operation; participates in the same frame budget as tracks.
    bool uploadNext(const Track &part) {
        if (transformNodes.empty() && !part.transformNodes.empty()) {
            transformNodes = part.transformNodes;
            nodeTransforms.resize(transformNodes.size());
            for (const auto &node : transformNodes) {
                const int headers[] = {28, 42, 29, 43};
                for (unsigned i = 0; i < 4; ++i)
                    if (node.header == headers[i])
                        exhaustPresence |= 1u << i;
            }
        }
        if (textures.size() < part.textures.size())
            textures.push_back(uploadTexture(part.textures[textures.size()]));
        else if (meshes.size() < part.meshes.size()) {
            meshes.push_back(upload(part.meshes[meshes.size()]));
            const auto &mesh=meshes.back();
            if(mesh.count) {
                const Vec3 low=mesh.center-Vec3{mesh.radius,mesh.radius,mesh.radius};
                const Vec3 high=mesh.center+Vec3{mesh.radius,mesh.radius,mesh.radius};
                if(!boundsValid){boundsLow=low;boundsHigh=high;boundsValid=true;}
                else {
                    boundsLow={std::min(boundsLow.x,low.x),std::min(boundsLow.y,low.y),std::min(boundsLow.z,low.z)};
                    boundsHigh={std::max(boundsHigh.x,high.x),std::max(boundsHigh.y,high.y),std::max(boundsHigh.z,high.z)};
                }
                boundsCenter=(boundsLow+boundsHigh)*.5f;
                boundsRadius=length(boundsHigh-boundsLow)*.5f;
            }
            if (meshes.back().effect.part >= 0)
                exhaustMaterials |= 1u << meshes.back().effect.part;
        } else
            return false;
        return true;
    }
    bool ready(const Track &part) const {
        return textures.size() == part.textures.size() && meshes.size() == part.meshes.size();
    }
};
struct DetailedOpponentVisual {
    bool available = false;
    unsigned pilot = 0;
    PodModel pod;
    PlayerPodCables cables;
    PlayerPodMotion motion;
    EnginePlumeProfile plumeProfile;
    EnginePlumePose plumePose;
    PodSteeringState steering;
    PodSteeringPose steeringPose;
    PodExhaustState exhaust;
    OriginalRandom exhaustRandom;
    double exhaustTime = 0;
    std::array<GpuPart,5> parts;
    std::array<GpuPart,3> shadows;
    std::array<GpuPart,2> plumeParts;
    std::array<GpuMesh,4> cableMeshes;
    void clear() {
        for(auto &part:parts)part.clear();
        for(auto &part:shadows)part.clear();
        for(auto &part:plumeParts)part.clear();
        for(auto &mesh:cableMeshes)destroy(mesh);
        *this={};
    }
};
class App {
    friend struct CareerMenuTest;
    friend struct FrontendAppTest;
    friend struct RaceSetupFocusTest;
    friend struct LanAppTest;
    friend struct RaceRenderProbe;
    friend struct MenuComfortProbe;
    android_app *app;
    JNIEnv *env = nullptr;
    jclass activityClass = nullptr;
#if RQ_VIDEO_CAPTURE
    LiveCapture capture;
    CaptureHaptics captureHaptics;
    void updateCaptureHaptics();
    FilmCamera film;
    int filmMode = FilmCamera::Eye;
    bool filmHigh = true;
    bool menuTake = false, menuClickHeld = true;
    void toggleMenuTake() {
        if (capture.active()) capture.stop();
        else {
            capture.armed = !capture.armed || !menuTake;
            menuTake = true;
            capture.report = capture.armed ? "armed for menus" : "off";
        }
        lastPanel.clear();
    }
#endif
    void drawMenuWorld(const XrFovf &fov, const Mat4 &eye);
#if RQ_VIDEO_CAPTURE
    void recordMenu(XrTime time, const Mat4 &head);
    XrTime filmReady = 0;
    void renderFilm(int64_t time, Mat4 head, float raceBlend, float brightness);
    EGLConfig captureConfig = nullptr;
#endif
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = 0;
    XrSession session = XR_NULL_HANDLE;
    XrSpace local = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE, stageSpace = XR_NULL_HANDLE;
    std::optional<float> menuFloorY;
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction stick = 0, trigger = 0, grip = 0, aim = 0, menuAction = 0, accept = 0, back = 0,
             repairAction = 0, haptic = 0, handPose = 0, titleCreditsAction = 0, tauntAction = 0, leftClick = 0;
    RaceActionLatch raceTauntInput;
    HeldSlide raceSlide;
    XrPath hands[2]{};
    XrSpace handSpaces[2]{};
    XrSpace steeringSpaces[2]{};
    TiltSteering tiltSteering;
    bool prevTitleCredits = false;
    void referenceAndCreditsInput(bool y,bool modifier,bool referenceChanged);
    float steeringInput = 0;
    std::array<Eye, 2> eyes;
    PFN_xrEnumerateDisplayRefreshRatesFB enumerateRates = nullptr;
    PFN_xrRequestDisplayRefreshRateFB requestRate = nullptr;
    PFN_xrGetDisplayRefreshRateFB getRate = nullptr;
    PFN_xrPerfSettingsSetPerformanceLevelEXT requestPerformance = nullptr;
    int performanceLevel = -1;
    void applyPerformance();
    bool running = false, focused = false, quit = false, menu = true, loaded = false, loadAttempted = false,
         prevMenu = false, prevBack = false, prevAccept = false, placePanel = true;
    bool selectionRecenterPending=false;
    bool userPresenceSupported=false,userPresenceKnown=false,userPresent=true;
    int selected = 0, trackIndex = 0;
    std::string legalPage;
    int menuPage = 0; // Race, VR, controls, audio, game files.
    int frontCourse=0;
    std::optional<CareerRaceSelection> frontCareerSelection;
    uint64_t loadingProfileIdentity=0,activeProfileIdentity=0,renderedProfileIdentity=0;
    bool loadingTournament=true,activeTournament=true;
    bool namedContextValid() const {return !namedCareer||(careerSelection.slot==0&&namedCareer->selectedProfile()==careerSelection.profileId);}
    uint64_t careerShopKey() const {return namedCareer?careerSelection.profileId:careerSelection.slot;}
    std::string namedCareerPath() const {return std::string(app->activity->internalDataPath)+"/named-career.dat";}
    static void readCareerState(PreparedTrack &,const std::string &executable,const std::string &legacyPath,const std::string &namedPath);
    void adoptNamedCareer(NamedCareerSave,bool changedProfile);
    bool selectNamedCareer(uint64_t id);
    bool namedChangeAllowed() const;
    bool commitNamedChange(NamedCareerSave candidate,const char *message);
    bool createNamedCareer(const std::string &name);
    bool removeNamedCareer(NamedCareerToken confirmation);
    bool profileMenuOpen() const {return (profilePage||(namePage&&profileEntrySelection))&&menu&&loaded&&careerPage&&!shopPage&&!raceResults;}
    bool profileMenuReady() const {return profileMenuOpen()&&profileTexture&&profilePublishedKey==profileMenuKey();}
    bool profileInputReady() const {return profileMenuOpen()&&profileTexture&&profilePublishedDataKey==profileMenuDataKey();}
    std::string profileMenuKey() const;
    std::string profileMenuDataKey() const;
    FrontendProfileView profileMenuView() const;
    int profilePressedRow=-1,profilePressedHand=-1,profilePressedAction=-1;
    std::string profilePressedPage;
    void cancelProfilePointer() {profilePressedRow=profilePressedHand=profilePressedAction=-1;profilePressedPage.clear();}
    bool profilePointerInput(const std::array<int,2> &rows,const std::array<bool,2> &down,const std::array<bool,2> &pressed);
    void focusProfileConfirmation();
    void openProfileMenu();
    bool beginOriginalEntry(bool tournament);
    void maybeLoadProfileMenu();
    void changeProfileMenu(int direction,bool activate);
    static NamedCareerSave commitNamedRuntime(const std::string &,NamedCareerToken,const CareerSave &);
    RaceSessionOptions freeRaceOptions,loadingRaceOptions,activeRaceOptions;
    RaceSessionOptions desiredRaceOptions() const {return lanRacing?lanOptions:careerActive?RaceSessionOptions{}:freeRaceOptions;}
    bool loadingTrackMatches(const std::string &revision) const {
        return loadingIndex==trackIndex&&loadingMirrored==mirrored&&loadingPilot==settings.pilot&&
            loadingRevision==revision&&loadingCareerRevision==careerLoadRevision&&loadingRaceOptions==desiredRaceOptions()&&loadingProfileIdentity==careerSelection.profileId&&loadingTournament==careerSelection.tournament;
    }
    bool discardObsoleteTrackJob(const std::string &revision);
    bool changeFreeRaceOption(FrontendCourseOption,int direction);
    std::vector<FrontendCourseOption> courseDetailRows() const;
    FrontendCourseOptionState courseDetailState() const;
    FrontendCourseInfoSnapshot courseInfoSnapshot() const;
    std::string courseInfoKey() const;
    bool changeCourseDetailOption(FrontendCourseOption,int direction);
    static std::unique_ptr<RaceField> makeRaceField(const std::string &,std::shared_ptr<const TrackRoute>,CourseRaceInfo,
        unsigned,const std::optional<CareerProfile> &,RaceSessionOptions);
    bool frontHubEntered=false;
    bool originalHub=false,hubDirectInspection=false;
    unsigned originalHubRoom=3,originalHubSelection=0;
    float originalHubPhase=0;
    OriginalRandom originalWidgetShimmerRandom;
    uint8_t originalWidgetShimmerAlpha=255;
    std::optional<CareerRaceSelection> originalHubContext;
    GLuint originalHubBase=0,originalHubHighlight=0;
    std::vector<std::array<int,4>> originalHubHitRects;
    bool originalHubPanelReady=false;
    GLuint courseOptionsBase=0,courseOptionsHighlight=0;
    std::array<GLuint,8> coursePlanetPreviews{};
    std::vector<std::array<int,4>> courseOptionsHitRects;
    bool courseOptionsPanelReady=false;
    bool courseOptionsArtworkOpen() const {
        return frontendOpen()&&menuPage==5&&((!frontCareerSelection&&!careerActive)||careerPreviewValid())&&
            frontReady&&frontScene&&frontRevision==gameRevision&&frontError.empty()&&!pendingCareerSave;
    }
    std::vector<std::array<int,4>> racerSelectionHitRects;
    bool racerSelectionPanelReady=false;
    bool racerSelectionArtworkOpen() const {
        return frontendOpen()&&menuPage==6&&frontScene&&frontRevision==gameRevision;
    }
    FrontendCourseSelectionSnapshot courseSelectionSnapshot() const;
    bool originalHubOpen() const {return careerHubOpen()&&originalHub;}
    bool towerArtworkOpen() const {return stationaryMenus&&(racerSelectionArtworkOpen()||courseOptionsArtworkOpen()||(originalHubOpen()&&originalHubRoom==3));}
    bool originalHubValid() const {return originalHubContext&&careerSave&&namedContextValid()&&originalHubContext->slot==careerSelection.slot&&originalHubContext->circuit==careerSelection.circuit&&originalHubContext->profileId==careerSelection.profileId&&originalHubContext->tournament==careerSelection.tournament;}
    std::vector<FrontendHubAction> hubActions() const {return frontendHubActions(careerSelection.tournament,1,careerSave?careerSave->profile(careerSelection.slot).pitDroids:0);}
    bool garageSceneOpen() const {return garageOpen()||(originalHubOpen()&&originalHubRoom==2);}
    bool shopSceneOpen() const {return shopFrontendOpen()||(originalHubOpen()&&originalHubRoom<2);}
    void enterOriginalHub(unsigned room=3);
    void leaveOriginalHubToSetup();
    bool returnToOriginalHub(unsigned room);
    void changeOriginalHub(bool activate);
    std::string originalHubFooter() const;
    int careerCourseCatalog(unsigned circuit,unsigned course) const;
    bool careerPreviewValid() const;
    void enterCareerPreview(bool racer);
    enum class ProfileEntryStage {Racer,Name,Planet};
    std::optional<CareerRaceSelection> profileEntrySelection;
    std::string profileEntryAssets;
    ProfileEntryStage profileEntryStage=ProfileEntryStage::Racer;
    bool profileRacerSaving=false;
    bool profileEntryValid() const {return profileEntrySelection&&careerSave&&namedContextValid()&&profileEntrySelection->profileId==careerSelection.profileId&&profileEntrySelection->slot==careerSelection.slot&&
        profileEntrySelection->circuit==careerSelection.circuit&&profileEntrySelection->tournament==careerSelection.tournament&&profileEntryAssets==gameRevision;}
    void clearProfileEntry(){profileEntrySelection.reset();profileEntryAssets.clear();profileRacerSaving=false;}
    void continueProfileEntry();
    void cancelProfileName();
    std::optional<unsigned> confirmedCareerProfile;
    uint64_t confirmedNamedProfile=0;
    bool confirmedTournament=true;
    std::string confirmedCareerAssets;
    bool careerProfileConfirmed() const {return confirmedCareerProfile==careerSelection.slot&&confirmedNamedProfile==careerSelection.profileId&&confirmedTournament==careerSelection.tournament&&confirmedCareerAssets==gameRevision;}
    struct VehicleIntroRequest {unsigned slot=0,saveRevision=0;uint32_t mask=0;std::string assets;uint64_t profileId=0;bool tournament=true;};
    std::optional<VehicleIntroRequest> vehicleIntroRequest;
    bool vehicleIntroActive=false,vehicleIntroReady=false;
    unsigned vehicleIntroGeneration=0,vehicleIntroJobGeneration=0,vehicleIntroUpload=0,pendingVehicleIntroAction=0;
    std::string vehicleIntroRevision,vehicleIntroError;
    std::future<FrontendVehicleIntroScene> vehicleIntroJob;
    std::unique_ptr<FrontendVehicleIntroScene> vehicleIntroScene;
    std::array<GpuPart,15> vehicleIntroParts;
    bool vehicleIntroOpen() const {return menu&&vehicleIntroActive;}
    bool vehicleIntroValid() const;
    bool vehicleIntroViewReady() const {return vehicleIntroOpen()&&vehicleIntroValid()&&vehicleIntroReady&&vehicleIntroScene&&vehicleIntroRevision==gameRevision;}
    void confirmCareerProfile();
    void clearVehicleIntroAssets();
    void maybeLoadVehicleIntro(float dt);
    void skipVehicleIntro();
    void finishVehicleIntro();
    unsigned previewEntryCircuit=0;
    bool frontDetails=false,placeFront=true,frontReady=false;
    Mat4 frontTrackingOrigin;
    TowerMenuCalibration towerCalibration;
    bool stationaryMenus=true,comfortOriginReady=false;
    unsigned comfortOriginRoom=0,garageComfortStop=0,garageComfortChoice=0;
    StationaryMenuView menuComfortView;
    unsigned comfortRoom() const {
        if(vehicleIntroOpen())return 1;
        if(garageSceneOpen())return 2;
        if(shopSceneOpen())return frontShop&&frontShop->junkyard?4:frontShopDroids?8:3;
        if(ceremonyOpen())return 5;if(unlockOpen())return 6;if(tauntOpen())return 7;
        return frontendOpen()||careerHubOpen()||standingsOpen()?1:0;
    }
    FrontendCamera menuCamera(const FrontendCamera &authored,unsigned room,const FrontendCamera &entry) {
        if(!stationaryMenus)return authored;
        auto camera=menuComfortView.select(room,entry);
        if(menuFloorY)camera=floorAlignedMenuView(camera,room%16,frontTrackingOrigin.m[13]-*menuFloorY);
        return camera;
    }
    FrontendCamera garageMenuCamera() {
        if(!stationaryMenus)return frontGarage->camera.current;
        const unsigned key=2+garageComfortStop*16;
        if(menuComfortView.valid&&menuComfortView.key==key)return menuCamera(frontGarage->camera.current,key,menuComfortView.camera);
        return menuCamera(frontGarage->camera.current,key,comfortGarageView(
            comfortGarageSolidBounds(frontGarage->racer,frontGarage->time),{true,false,false},garageComfortStop));
    }
    void placeComfortMenu(const Mat4 &tracked,bool recenter=false) {
        if(!stationaryMenus)return;const auto room=comfortRoom();
        if(!room){comfortOriginReady=false;menuComfortView.valid=false;return;}
        if(!comfortOriginReady||comfortOriginRoom!=room||recenter) {
            frontTrackingOrigin=Mat4::translation({tracked.m[12],tracked.m[13],tracked.m[14]})*Mat4::yaw(std::atan2(tracked.m[8],tracked.m[10]));
            if(comfortOriginRoom!=room){menuComfortView.valid=false;garageComfortStop=garageComfortChoice=0;}
            comfortOriginRoom=room;comfortOriginReady=true;
        }
        panelPose=comfortMenuPanelPose(frontTrackingOrigin,room==2);
        if(room==3&&shopFrontendOpen()&&!junkyardPage) {
            panelPose=comfortPartsPanelPose(frontTrackingOrigin);
        } else if(room==1&&frontScene&&!vehicleIntroOpen()) {
            const auto view=menuCamera(frontScene->camera.current,1,comfortHologramView(frontScene->cameras[36]));
            panelPose=comfortCalibratedTowerMenuPose(frontTrackingOrigin,view,
                frontScene->cameras[36],towerCalibration);
        } else if(frontScene&&room!=3) {
            // Carry the selector's size and viewing distance into other rooms.
            // Do not carry a hangar/shop floor or moving camera into the UI.
            const auto reference=frontScene->cameras[36];
            panelPose=comfortCalibratedTowerMenuPose(frontTrackingOrigin,
                comfortHologramView(reference),reference,towerCalibration);
        }
    }

    std::future<FrontendCourseScene> frontJob;
    std::unique_ptr<FrontendCourseScene> frontScene;
    std::array<GpuPart,40> frontParts;
    std::future<FrontendCantinaActors> frontCantinaJob;
    uint64_t frontCantinaIdentity=0,frontCantinaJobIdentity=0,frontJobIdentity=0;
    std::string frontCantinaJobRevision;
    uint32_t frontCantinaJobMask=0;
    unsigned frontCantinaJobSlot=0,frontCantinaUpload=36;
    bool frontCantinaReady=false,frontCantinaStaging=false;
    uint32_t cantinaPilotMask() const {return careerSave?careerSave->profile(careerSelection.slot).pilots:0x7fffff;}
    bool cantinaActorsMatch() const {return frontScene&&frontScene->pilotMask==cantinaPilotMask()&&frontScene->profileSlot==careerSelection.slot&&(!namedCareer||frontCantinaIdentity==careerSelection.profileId);}
    void maybeLoadCantinaActors();
    std::string frontRevision,frontError;
    unsigned frontUpload=0;
    float frontMapAlpha=1;
    struct ResultsAssets {
        FrontendResultsArtwork artwork;
        FrontendResultsPanel panel;
        std::vector<unsigned> pilots;
        std::array<unsigned,3> originalRoster{};
        int localPlace=1;
    };
    bool resultsStandings=false,resultsReady=false;
    struct FinishSnapshot {std::array<float,5> laps{};float total=0,bestLap=3000,bestTotal=3599.99f;unsigned place=1,racers=1,lapCount=TimedRace::laps;};
    struct FinishAssets {FrontendFinishLabels labels;FrontendFinishPanel panel;FinishSnapshot snapshot;OriginalRandom random;float bestTotal=3599.99f;std::vector<FrontendFinishCommand> commands;};
    std::optional<FinishSnapshot> finishSnapshot;
    std::future<FinishAssets> finishJob;
    std::unique_ptr<FinishAssets> finishAssets;
    std::vector<GLuint> finishTextTextures;
    std::array<GLuint,3> finishTrophyTextures{};
    unsigned finishJobSerial=0,finishUpload=0;
    bool finishReady=false,finishConfirmFirst=false,finishConfirmActive=false;
    float finishElapsed=0,finishConfirmRemaining=-1;
    std::string finishRevision,finishError;
    bool finishOpen() const {return menu&&raceResults&&!resultsStandings&&!unlockActive&&!ceremonyActive;}
    bool finishViewReady() const {return finishOpen()&&finishReady&&finishAssets&&finishRevision==gameRevision;}
    void captureFinishStatistics(unsigned place);
    void clearFinishAssets();
    void maybeLoadFinish(float dt);
    unsigned resultsSerial=0,resultsJobSerial=0,resultsUpload=0,pendingResultsSerial=0;
    int resultsPrize=0,pendingResultsAction=0,resultsUnlockedPilot=-1;
    bool unlockPresented=false,unlockActive=false,unlockReady=false,unlockSoundPlayed=false;
    unsigned unlockUpload=0,unlockJobSerial=0;
    std::array<uint32_t,2> unlockRandom{};
    std::future<FrontendUnlockScene> unlockJob;
    std::unique_ptr<FrontendUnlockScene> unlockScene;
    std::array<GpuPart,11> unlockParts;
    std::string unlockRevision,unlockError;
    bool unlockOpen() const {return menu&&raceResults&&unlockActive;}
    bool unlockViewReady() const {return unlockOpen()&&unlockReady&&unlockScene&&unlockRevision==gameRevision;}
    void captureCareerAward(const CareerAward &award) {resultsPrize=award.money;resultsUnlockedPilot=award.unlockedPilot;unlockPresented=false;}
    void clearUnlockAssets();
    void maybeLoadUnlock(float dt);
    std::optional<FrontendResultsDestination> requestedResultsDestination;
    std::future<ResultsAssets> resultsJob;
    std::unique_ptr<ResultsAssets> resultsAssets;
    std::string resultsAssetRevision,resultsError;
    GLuint resultsBase=0;
    std::vector<GLuint> resultsRows;
    std::array<GLuint,4> resultsBars{};
    FrontendResultsScroll resultsScroll;
    FrontendResultsScrollbar resultsScrollbar;
    uint32_t resultsHeld=0;
    float resultsFanfare=0;
    bool ceremonyActive=false,ceremonyReady=false;
    std::array<unsigned,3> ceremonyWinners{},ceremonyRoster{};
    std::array<uint32_t,3> ceremonyRandom{};
    unsigned ceremonyCircuit=0,ceremonyUpload=0,ceremonyJobSerial=0;
    std::future<FrontendCeremonyScene> ceremonyJob;
    std::unique_ptr<FrontendCeremonyScene> ceremonyScene;
    std::array<GpuPart,10> ceremonyParts;
    std::string ceremonyRevision,ceremonyError;
    RaceVoiceController::CeremonySpeech ceremonySpeech;
    bool ceremonyOpen() const {return menu&&raceResults&&ceremonyActive;}
    bool ceremonyViewReady() const {return ceremonyOpen()&&ceremonyReady&&ceremonyScene&&ceremonyRevision==gameRevision;}
    void clearCeremonyAssets();
    void maybeLoadCeremony(float dt);
    bool standingsOpen() const {return menu&&raceResults&&resultsStandings&&!ceremonyActive&&!unlockActive;}
    bool standingsReady() const {return standingsOpen()&&resultsReady&&resultsAssets&&resultsAssetRevision==gameRevision;}
    void scrollResults(float value,float dt) {
        if(!standingsReady()||menuFade.busy())return;
        resultsHeld=value>.1f?0x4000u:value<-.1f?0x8000u:0;
        resultsScrollbar.advance(resultsScroll.moreAbove,resultsScroll.moreBelow,dt);
        resultsScroll.advance(unsigned(resultsAssets->pilots.size()),value,dt);
    }
    void clearResultsAssets();
    void maybeLoadResults(float dt);
    void activateResults();
    void commitResultsAction();
    SoundEvents frontMenuSounds;
    ShopVoiceController shopVoices;
    void shopTradeReaction(bool accepted) {
        const int state=frontShop?frontShop->watto.state:0x1d;
        if(careerSave)frontMenuSounds.append(shopVoices.trade(accepted,careerSave->profile(careerSelection.slot).pilot,
            audio?audio->activeSoundIds():std::array<int,16>{},state));
        if(frontShopReady&&frontShop&&!frontShop->parts[43].transformAnimations.empty())frontShop->react(accepted);
        if(frontShopPilotReady&&frontShopPilot)frontShopPilot->react(accepted);
    }
    int frontPilot=0;
    float frontRacerAngle=0,frontRacerTransition=0;
    std::unique_ptr<FrontendRacerAsset> frontRacer;
    std::future<FrontendRacerAsset> frontRacerJob;
    std::array<GpuPart,10> frontRacerParts;
    std::array<Mat4,9> frontRacerPose;
    unsigned frontRacerUpload=0;
    bool frontRacerReady=false;
    std::string frontRacerRevision,frontRacerError;
    std::unique_ptr<FrontendGarageScene> frontGarage;
    std::future<FrontendGarageScene> frontGarageJob;
    int frontGarageJobPilot=-1;
    unsigned frontGarageJobDroids=0;
    std::string frontGarageJobRevision;
    std::array<GpuPart,27> frontGarageParts;
    std::array<Mat4,9> frontGaragePose;
    unsigned frontGarageUpload=0;
    bool frontGarageReady=false;
    std::string frontGarageRevision,frontGarageError;
    std::unique_ptr<FrontendGarageUpgrades> frontUpgrades;
    std::future<FrontendGarageUpgrades> frontUpgradesJob;
    std::array<GpuPart,8> frontUpgradeParts;
    std::optional<unsigned> frontUpgradeSlot;
    uint64_t frontUpgradeProfileIdentity=0;
    unsigned frontUpgradeSelected=0,frontUpgradeUpload=0;
    bool frontUpgradesReady=false,frontUpgradesEntered=false;
    std::string frontUpgradeKey,frontUpgradeError;
    GLuint frontendUpgradeTexture=0;
    bool upgradesOpen() const {return frontendOpen()&&menuPage==8;}
    bool upgradeContextValid() const {
        return frontUpgradeSlot&&careerSave&&namedContextValid()&&frontUpgradeProfileIdentity==careerSelection.profileId&&*frontUpgradeSlot==careerSelection.slot&&
            careerSave->profile(*frontUpgradeSlot).pilot==unsigned(frontPilot);
    }
    std::string upgradeAssetKey() const;
    bool upgradeReady() const {return upgradeContextValid()&&frontGarageReady&&frontGarage&&
        frontGarage->racer.pilot==unsigned(frontPilot)&&frontGarage->ownedDroids==garageDroidCount()&&frontGarageRevision==gameRevision&&
        frontUpgradesReady&&frontUpgrades&&frontUpgradeKey==upgradeAssetKey();}
    void enterUpgrades(bool returning=false);
    void navigateUpgrades(int horizontal,int vertical);
    void openUpgradeShop();
    bool returnToUpgrades();
    void maybeLoadUpgrades(float dt);
    void drawUpgradePanel(const Mat4 &localPV);
    void maybeLoadFrontendGarage(float dt);
    unsigned garageDroidCount() const {return careerSave?careerSave->profile(careerSelection.slot).pitDroids:1;}
    void drawFrontendGarage(const Mat4 &projection,const Mat4 &eye,bool shadows=true);
    void drawFrontendGarageShadows(const Mat4 &pv);
    void drawGarageUpgrades(const FrontendGarageUpgrades &,const std::array<GpuPart,8> &,
        const FrontendCamera &,const Mat4 &projection,const Mat4 &eye);
    bool garageOpen() const {return frontendOpen()&&(menuPage==7||menuPage==8);}
    bool manipulateGarage(float x,float y,float zoom,float dt) {
        if(stationaryMenus||!garageOpen()||upgradesOpen()||selected!=42||menuFade.busy()||placeFront||!frontGarageReady||!frontGarage||
           frontGarageRevision!=gameRevision||frontGarage->racer.pilot!=unsigned(frontPilot)||frontGarage->ownedDroids!=garageDroidCount()||
           (frontCareerSelection&&!careerPreviewValid()))return false;
        auto dead=[](float value){return std::abs(value)>.15f?value:0.f;};
        frontGarage->manipulate(dead(x),dead(y),dead(zoom),dt);return true;
    }
    std::unique_ptr<FrontendShopScene> frontShop;
    std::future<FrontendShopScene> frontShopJob;
    std::array<GpuPart,49> frontShopParts;
    std::unique_ptr<FrontendShopPilot> frontShopPilot;
    std::future<FrontendShopPilot> frontShopPilotJob;
    GpuPart frontShopPilotGpu;
    bool frontShopPilotReady=false;
    std::string frontShopPilotRevision,frontShopPilotError;
    unsigned frontShopUpload=0;
    bool frontShopReady=false,frontShopEntered=false;
    int frontShopDirection=0;
    bool frontShopDetails=false;
    bool frontShopDroids=false;
    bool frontShopDroidsDirect=false; // Opened from the main menu or upgrades, not from the parts shelf.
    uint64_t frontShopCareerSlot=UINT64_MAX;
    std::optional<unsigned> pendingDroidDeparture;
    std::optional<int> frontDroidMoney;
    std::optional<FrontendStatComparison> frontShopStats;
    std::optional<FrontendDeal> frontShopDeal;
    OriginalRandom frontShopStatRandom;
    float frontShopStatAlpha=100.f/255;
    std::string frontShopRevision,frontShopError;
    bool shopFrontendOpen() const {return menu&&loaded&&careerPage&&shopPage&&!recordsPage&&!namePage&&!raceResults;}
    bool careerHubOpen() const {return menu&&(loaded||originalHub)&&careerPage&&!profilePage&&!shopPage&&!recordsPage&&!namePage&&!raceResults;}
    bool sceneMenuOpen() const {return titleOpen()||profileMenuOpen()||vehicleIntroOpen()||tauntOpen()||frontendOpen()||shopFrontendOpen()||careerHubOpen()||standingsOpen()||ceremonyOpen()||unlockOpen();}
    FrontendSceneFade menuFade;
    struct MenuAction {int direction=1;bool activate=true,back=false,tauntModifier=false;};
    std::optional<MenuAction> pendingMenuAction;
    int pendingMenuSelection=-1,pendingMenuContext=-1;
    bool changesScene(const MenuAction &) const;
    void dispatchMenuAction(int direction=1,bool activate=true,bool back=false);
    bool menuDestinationReady() const;
    void advanceMenuFade(float dt);
    void maybeLoadFrontendShop(float dt);
    void maybeLoadFrontendShopPilot(float dt);
    unsigned shopDroidsForSale() const {return careerSave?4u-std::min(4u,unsigned(careerSave->profile(careerSelection.slot).pitDroids)):0;}
    bool shopSceneReady() const {
        if(!frontShopReady||!frontShop||frontShopRevision!=gameRevision||frontShop->junkyard!=junkyardPage)return false;
        if(!junkyardPage&&frontShop->droidView!=frontShopDroids)return false;
        if(careerShop) {
            const auto &offers=careerShop->offers();
            if(frontShop->layout.count!=offers.size()||frontShop->offers.size()!=offers.size()||frontShop->layout.selected!=shopOffer)return false;
            for(unsigned i=0;i<offers.size();++i)if(frontShop->offers[i]!=offers[i].item)return false;
        }
        return true;
    }
    void drawFrontendShop(const Mat4 &projection,const Mat4 &eye);
    bool frontendOpen() const {return menu&&(menuPage==5||menuPage==6||menuPage==7||menuPage==8)&&!careerPage&&!recordsPage&&!raceResults;}
    void maybeLoadFrontendRacer(float dt);
    void maybeLoadFrontend(float dt);
    void drawFrontend(const Mat4 &projection,const Mat4 &eye);
    bool leaveDirectDroids();
    void openPlanetsAfterRace();
    bool backFromLaunch();
    void leaveFrontend(bool confirmed=false) {
        if(profileEntrySelection&&menuPage==6) {
            clearProfileEntry();confirmedCareerProfile.reset();leaveOriginalHubToSetup();return;
        }
        if(profileEntrySelection&&menuPage==5) {
            if(!profileEntryValid()){clearProfileEntry();leaveOriginalHubToSetup();return;}
            if(!confirmed){profileEntryStage=ProfileEntryStage::Racer;const auto placed=placeFront;enterCareerPreview(true);placeFront=placed;return;}
            clearProfileEntry();
        }
        if(originalHubContext) {
            if(menuPage==5) {
                frontCareerSelection.reset();
                if(confirmed&&originalHubValid()) {
                    // A confirmed course always advances to Main Menu with
                    // Start Race focused, irrespective of the row used on a
                    // previous visit to that room.
                    originalHubSelection=0;enterOriginalHub(3);
                }else returnToOriginalHub(3); // Planets opened after a race: back to the menu that started it.
                return;
            }
            if(upgradesOpen()||hubDirectInspection||menuPage==6) {
                const unsigned room=menuPage==6?3:2;
                frontCareerSelection.reset();frontUpgradeSlot.reset();frontUpgradesEntered=false;hubDirectInspection=false;
                returnToOriginalHub(room);return;
            }
        }
        if(upgradesOpen()){menuPage=0;careerPage=true;selected=8;frontUpgradeSlot.reset();frontUpgradesEntered=false;lastPanel.clear();return;}
        if(menuPage==7){menuPage=6;selected=39;placeFront=true;lastPanel.clear();return;}
        if(frontCareerSelection){careerPage=true;selected=menuPage==6?4:3;frontCareerSelection.reset();}
        else selected=menuPage==6?21:10;
        menuPage=0;lastPanel.clear();
    }
    std::array<bool,2> previousMenuTriggers{};
    std::vector<int> panelHitRegions;
    std::vector<std::array<int,4>> utilityPanelHitRects;
    bool utilityPanelReady=false;
    int renderedPanelContext = -1;
    std::array<MenuBeam, 2> menuBeams{};
    MenuBeamGeometry beamGeometry;
    using ControllerGrips = std::array<std::optional<Mat4>, 2>;
    int beamContext = -1;
    int panelContext() const {
        return int(loaded) | (menuPage << 1) | (int(careerPage) << 5) |
               (int(recordsPage) << 6) | (int(namePage) << 7) | (int(shopPage) << 8) |
               (int(junkyardPage) << 9) | (int(raceResults) << 10) | (int(frontDetails)<<11) | (int(frontShopDetails)<<12) | (int(frontShopDroids)<<13) | (int(resultsStandings)<<18) | (int(ceremonyActive)<<19) |
               (int(originalHubOpen())<<14) | (originalHubOpen()?int(originalHubRoom)<<15:0) | (int(unlockActive)<<20) | (int(tauntOpen())<<21) | (int(vehicleIntroOpen())<<22) |
               (int(profileMenuOpen())<<23) | (int(bool(profileRemoveConfirmation))<<24) | (int(creatingNamedProfile)<<25) | (int(!careerSelection.tournament)<<26) | (int(titleOpen())<<27) | (int(titleState.pendingDialog!=0)<<28) | (int(pcImportOpen())<<29) | (int(pauseSettings)<<30);
    }
    const MenuRects *menuRects() const {
        if(titleOpen())return titleInputReady()&&!titleAlternate ? (titleState.pendingDialog?&titleDialogRects:&titleHitRects) : nullptr;
        if(profileMenuOpen())return profileInputReady()?&profileHitRects:nullptr;
        if(originalHubOpen())return originalHubPanelReady&&originalHubValid()?&originalHubHitRects:nullptr;
        if(racerSelectionArtworkOpen())return racerSelectionPanelReady?&racerSelectionHitRects:nullptr;
        if(courseOptionsArtworkOpen())return courseOptionsPanelReady?&courseOptionsHitRects:nullptr;
        if(upgradesOpen()&&upgradeReady())return &upgradeRects();
        if(utilityPanelReady&&renderedPanelContext==panelContext())return &utilityPanelHitRects;
        return nullptr;
    }
    int pointerOption(Vec3 hit,int previous=-1) const {
        if(vehicleIntroOpen()||tauntOpen())return -1;
        if(const auto *rects=menuRects())return frontendHubPointerOption(hit,*rects);
        if(titleOpen()||profileMenuOpen()||originalHubOpen()||racerSelectionArtworkOpen()||courseOptionsArtworkOpen())return -1;
        const int row=stableMenuPointerRow(hit,panelHitRegions,previous);
        return upgradesOpen()&&row>=0?row+8:row;
    }
    FrontendCamera shopMenuCamera() {
        return menuCamera(frontShop->camera,frontShop->junkyard?4:frontShopDroids?8:3,
            frontShop->junkyard?frontShop->cameras[3]:frontShopDroids?frontShop->droidCamera:comfortPartsShopView(frontShop->profile.counter));
    }
    bool pointedShopPart(const Mat4 &aim,Vec3 &hit) {
        if(!shopFrontendOpen()||frontShopDetails||frontShopDroids||pendingCareerSave||
           menuFade.busy()||placeFront||!careerShop||!shopSceneReady()||
           shopOffer>=frontShop->offers.size()||frontShop->inspectionPhase||
           frontShop->layout.moving||frontShop->layout.returning||frontShop->layout.details)return false;
        const auto placement=frontTrackingOrigin*inverseRigid(frontendCameraPose(shopMenuCamera()))*
            gameTransformToVR(frontShop->layout.pose(shopOffer));
        return shopPartHit(frontShop->parts.at(frontShop->offers[shopOffer]+1),placement,aim,hit);
    }
    int updateMenuBeam(unsigned hand,const Mat4 &aim,bool held,bool pressed,float dt,XrTime time) {
        auto &beam=menuBeams[hand];
        Vec3 hit{};
        const bool onPanel=menuPointerHit(panelPose,aim,hit,towerArtworkOpen()?towerMenuHalfHeight:.85f);
        const int row=onPanel&&renderedPanelContext==panelContext()?pointerOption(hit,pressed?-1:beam.row):-1;
        const float phase=float(double(time%1000000000000LL)*19e-9)+(hand?4.91f:1.37f);
        Vec3 surface;
        if(row<0&&renderedPanelContext==panelContext()&&pointedShopPart(aim,surface)) {
            // The physical product and the Inspect button share action zero.
            beam.update(aim,true,surface,0,double(time)*1e-9,surface,held,pressed,dt,phase);
            return beam.row;
        }
        Vec3 target=hit;
        if(row>=0) {
            if(const auto *rects=menuRects())target=menuRectCenter(rects->at(row));
            else {
                const int i=2*(upgradesOpen()?row-8:row);
                target.y=(.5f-(panelHitRegions[i]+panelHitRegions[i+1])/2048.f)*1.7f;
            }
        }
        beam.update(aim,onPanel,panelPose.point(hit),row,double(time)*1e-9,
                    panelPose.point(target),held,pressed,dt,phase);
        return beam.row;
    }
    bool selectPointerOption(int row) {
        if(vehicleIntroOpen()||tauntOpen()||(garageOpen()&&!upgradesOpen()))return false;
        if (menuFade.busy() || row < 0 || raceResults || renderedPanelContext != panelContext() ||
            (namedCareer&&(!namedContextValid()||renderedProfileIdentity!=careerSelection.profileId))) return false;
        if(titleOpen()) {
            const unsigned count=titleState.pendingDialog==16?2:titleState.pendingDialog?1:5;
            if(titleAlternate||!focused||placePanel||placeFront||!titleInputReady()||pendingCareerSave||careerWrite.valid()||unsigned(row)>=count)return false;
            if(selected!=row)frontMenuSounds.emit(originalMenuSound(88));selected=row;return true;
        }
        if(pcImportOpen()) {
            if(!pcInputReady()||pendingCareerSave||size_t(row)>=pcChoices().size())return false;
            selected=row;return true;
        }
        if(profileMenuOpen()) {
            if(!profileInputReady()||pendingCareerSave||size_t(row)>=profileActions.size())return false;
            if(selected==profileActions[row])return true;
            if(selected!=profileActions[row])frontMenuSounds.emit(originalMenuSound(88));
            selected=profileActions[row];lastPanel.clear();return true;
        }
        if(originalHubOpen()) {
            if(!originalHubValid()||!originalHubPanelReady||pendingCareerSave||size_t(row)>=hubActions().size())return false;
            if(selected==row)return true;
            if(selected!=row)frontMenuSounds.emit(originalMenuSound(88));
            selected=row;lastPanel.clear();return true;
        }
        if(upgradesOpen()) {
            if(row>9||pendingCareerSave)return false;
            if((row<8&&upgradeReady()&&selected==43&&frontUpgradeSelected==unsigned(row))||
               (row==8&&selected==43)||(row==9&&selected==37))return true;
            const int previous=selected;
            if(row<8) {
                if(!upgradeReady()||pendingCareerSave)return false;
                const bool sameCategory=frontUpgrades->selected==unsigned(row);
                frontUpgradeSelected=unsigned(row);navigateUpgrades(0,0);
                // Category changes already emit their focus sound in navigateUpgrades.
                if(previous!=43&&sameCategory)frontMenuSounds.emit(originalMenuSound(88));
            }else if(previous!=(row==9?37:43))frontMenuSounds.emit(originalMenuSound(88));
            selected=row==9?37:43;lastPanel.clear();return true;
        }
        if(shopFrontendOpen()) {
            if(pendingCareerSave||!frontShopReady)return false;
            const bool detail=frontShopDetails||frontShopDroids;
            if(detail?(row!=1&&row!=2):(row!=0&&row!=4&&row!=5))return false;
            if(selected!=row)frontMenuSounds.emit(originalMenuSound(88));
            selected=row;lastPanel.clear();return true;
        }
        const int previous=selected;
        if(courseOptionsArtworkOpen()&&!frontDetails&&row>=4) {
            if(size_t(row)>=courseOptionsHitRects.size())return false;
            selected=leagueUpAction+row-4;
        }else if (loaded && (careerPage || recordsPage)) {
            const int count = namePage ? 5 : recordsPage ? 3 : shopPage ? 4 : 11;
            if (row >= count) return false;
            selected = row;
        } else {
            const auto &actions = mainMenuActions();
            if (size_t(row) >= actions.size()) return false;
            selected = actions[row];
        }
        if(previous!=selected&&(frontendOpen()||shopFrontendOpen()))frontMenuSounds.emit(originalMenuSound(88));
        return true;
    }
    // A always uses stick focus. Neither controller claims that focus by
    // hovering, and only the hand with a fresh trigger edge can select a hit.
    bool selectPressedPointer(const std::array<int,2> &rows,const std::array<bool,2> &pressed) {
        for(unsigned hand=0;hand<2;++hand)
            if(pressed[hand]&&selectPointerOption(rows[hand]))return true;
        return false;
    }
    bool titleSelectionTrigger(const std::array<int,2> &rows,const std::array<bool,2> &pressed) {
        if(!titleOpen()||titleAlternate||!focused||placePanel||placeFront||menuFade.busy()||
           !titleInputReady()||pendingCareerSave||careerWrite.valid()||titlePressedHand>=0)return false;
        if(selectPressedPointer(rows,pressed))return true;
        // Preserve the title's trigger shortcut only when neither ray is on a control.
        return rows[0]<0&&rows[1]<0&&(pressed[0]||pressed[1])&&selected>=0&&
            size_t(selected)<(titleState.pendingDialog==16?2u:titleState.pendingDialog?1u:titleActions.size());
    }
    bool pauseRootOpen() const {
        return menu&&loaded&&(driving||freeRoam)&&vehicle&&!vehicle->race().finished()&&!pauseSettings&&!titleSettings&&
            menuPage==0&&!careerPage&&!profilePage&&!shopPage&&!recordsPage&&!namePage&&!raceResults&&
            !freeLaunch&&!careerLaunch&&!reloadTrack&&!trackJob.valid()&&!stagingTrack;
    }
    const std::vector<int> &mainMenuActions() const {
        if(pcImportOpen()){const auto n=pcChoices().size();pcActionIds.resize(n);for(unsigned i=0;i<n;++i)pcActionIds[i]=int(i);return pcActionIds;}
        static const std::vector<int> setup{0, 1, 82};
        static const std::vector<int> legalActions{30};
        if(menuPage==10)return legalActions;
        static const std::vector<int> texturePackActions{90,89,91,30};
        if(menuPage==11)return texturePackActions;
        static const std::vector<int> forceActions{94,95,96,97,98,99,100,101,102,103,30};
        if(menuPage==12)return forceActions;
#if RQ_VIDEO_CAPTURE
        static const std::vector<int> settingsCategories{26,27,28,93,29,78,79,80,81,82,75,30};
#else
        static const std::vector<int> settingsCategories{26,27,28,93,29,82,75,30};
#endif
        if(loaded&&titleSettings&&menuPage==0)return settingsCategories;
#if RQ_VIDEO_CAPTURE
        static const std::vector<int> pauseCategories{26,27,28,93,78,79,80,82,75,30};
#else
        static const std::vector<int> pauseCategories{26,27,28,93,82,75,30};
#endif
        if(loaded&&pauseSettings&&menuPage==0)return pauseCategories;
        static const std::vector<int> pauseActions{66,67,69,68};
        static const std::vector<int> lanPauseActions{66,69,68}; // nobody can restart everyone's race
        if(pauseRootOpen())return lanRacing?lanPauseActions:pauseActions;
        static const std::array<std::vector<int>,6> courseDetails{{{44,45,46,35,37},{47,44,45,46,35,37},
            {35,37},{47,35,37},{48,35,37},{47,48,35,37}}};
        static const std::vector<int> upgrades{43,37};
        if(loaded&&menuPage==8)return upgrades;
        if(loaded&&menuPage==5&&frontDetails) {
            const auto rows=courseDetailRows();const bool mirror=std::find(rows.begin(),rows.end(),FrontendCourseOption::Mirror)!=rows.end();
            const bool prize=std::find(rows.begin(),rows.end(),FrontendCourseOption::Winnings)!=rows.end();
            return courseDetails[frontCareerSelection||careerActive?2+unsigned(mirror)+2*unsigned(prize):unsigned(mirror)];
        }
#if RQ_VIDEO_CAPTURE
        static const std::array<std::vector<int>, 10> pages{{{0, 26, 27, 28, 93, 78, 79, 80, 82, 75},
#else
        static const std::array<std::vector<int>, 10> pages{{{0, 26, 27, 28, 93, 82, 75},
#endif
                                                            {5, 31, 50, 51, 52, 53, 86, 88, 72, 92, 73, 59, 87, 62, 63, 64, 65, 16, 22, 74, 56, 54, 30},
                                                            {12, 13, 14, 15, 77, 30},
                                                            {17, 18, 30},
                                                            {1, 89, 33, 49, 30},{70,71,35,37},{70,71,39,37},{40},{43,37},{30,76}}};
        return loaded ? pages.at(menuPage) : setup;
    }
    void moveMenuSelection(int direction) { moveMenuFocus(0,direction); }
    void moveMenuFocus(int dx,int dy) {
        if(menuFade.busy()||profilePressedHand>=0||titlePressedHand>=0)return;
        if(profileMenuOpen()) {
            if(!profileInputReady()||pendingCareerSave||pendingNamedSelection||careerWrite.valid()||
               renderedPanelContext!=panelContext()||(namedCareer&&!namedContextValid()))return;
            const int count=!namePage&&!profileRemoveConfirmation&&namedCareer?int(namedCareer->profiles().size()):-1;
            const int next=profileNeighbour(profileHitRects,profileActions,count,selected,dx,dy);
            if(next<0||next==selected)return;
            const auto row=std::find(profileActions.begin(),profileActions.end(),next);
            if(row!=profileActions.end())selectPointerOption(int(row-profileActions.begin()));
            else if(next<count) {
                // Scroll only at the actual published edge, not a fixed row count.
                profileFirst=dy<0?unsigned(next):profileFirst+1;
                selected=next;frontMenuSounds.emit(originalMenuSound(88));lastPanel.clear();
            }
            return;
        }
        if(titleOpen()&&titleState.pendingDialog&&dx) {
            const int next=menuNeighbour(titleDialogRects,selected,dx,dy);
            if(next>=0)selectPointerOption(next);
            return;
        }
        if(courseOptionsArtworkOpen()&&frontDetails&&courseOptionsPanelReady) {
            const auto &actions=mainMenuActions();
            const auto it=std::find(actions.begin(),actions.end(),selected);
            const int next=menuNeighbour(courseOptionsHitRects,int(it-actions.begin()),dx,dy);
            if(next>=0)selectPointerOption(next);
            return;
        }
        if(upgradesOpen()&&upgradeReady()) {
            if(selected==37) {
                if(dx<0||dy<0)selectPointerOption(int(frontUpgradeSelected));
            } else if(dy>0&&frontUpgradeSelected>=6)selectPointerOption(9);
            else if(!dx||(dx>0)==(frontUpgradeSelected%2==0))navigateUpgrades(dx,dy);
            return;
        }
        if(!dy)return;
        const int direction=dy;
        if(titleOpen()) {
            if(titleAlternate||!focused||placePanel||placeFront||!titleInputReady()||pendingCareerSave||careerWrite.valid())return;
            const int count=titleState.pendingDialog==16?2:titleState.pendingDialog?1:5;
            const int next=((selected+direction)%count+count)%count;
            if(next!=selected){selected=next;frontMenuSounds.emit(originalMenuSound(88));}return;
        }
        if(originalHubOpen()) {
            if(!originalHubValid()||pendingCareerSave)return;
            const int count=int(hubActions().size());selected=(selected+direction+count)%count;
            frontMenuSounds.emit(originalMenuSound(88));lastPanel.clear();return;
        }
        if(shopFrontendOpen()) {
            selected=frontShopDetails||frontShopDroids?(selected==1?2:1):0;
            lastPanel.clear();return;
        }
        if(upgradesOpen()){navigateUpgrades(0,direction);return;}
        if (frontendOpen()||shopFrontendOpen()||pauseRootOpen()||pauseSettings||titleSettings)
            frontMenuSounds.emit(originalMenuSound(88));
        if (loaded && (careerPage || recordsPage)) {
            const int count = namePage ? 5 : recordsPage ? 3 : shopPage ? 4 : 11;
            selected = (selected + direction + count) % count;
        } else {
            const auto &actions = mainMenuActions();
            auto it = std::find(actions.begin(), actions.end(), selected);
            int index = it == actions.end() ? 0 : int(it - actions.begin());
            selected = actions[(index + direction + int(actions.size())) % actions.size()];
        }
        lastPanel.clear();
    }
    void leaveSettingsPage() {
        if(titleSettings&&menuPage==0){titleSettings=false;openTitle();return;}
        if(pauseSettings&&menuPage==0){pauseSettings=false;selected=69;lastPanel.clear();return;}
        if(menuPage==11){menuPage=4;selected=89;lastPanel.clear();return;}
        selected = menuPage == 12 ? 93 : menuPage == 10 ? 82 : menuPage == 9 ? 75 : 25 + menuPage;
        menuPage = 0;
        lastPanel.clear();
    }
    bool reloadTrack = false;
    float menuCooldown = 0;
    Settings settings;
    std::optional<CareerSave> careerSave, pendingCareerSave;
    std::optional<NamedCareerSave> namedCareer;
    bool titlePage=false,titleVisited=false,titleSettings=false,pauseSettings=false,titleEntry=false,quitRequested=false;
    FrontendStartState titleState;
    int titleDialogOrigin=0;
    int titlePressedRow=-1,titlePressedHand=-1;
    std::string titlePressedPage;
    FrontendTitleTimeline titleTimeline;
    bool titleAlternate=false;
    struct TitlePrepared {
        FrontendStartLabels labels;
        FrontendProfilePanel controls;
        std::array<Texture,2> marks;
        std::optional<FrontendProfilePanel> dialog;
    };
    std::future<TitlePrepared> titleJob;
    std::optional<TitlePrepared> titleStaging;
    unsigned titleUpload=0;
    std::array<GLuint,8> titleTextures{};
    std::array<GLuint,2> titleMarkTextures{};
    GLuint titleControls=0,titleControlsHighlight=0,titleDialogTexture=0;
    std::optional<FrontendStartLabels> titleLabels;
    std::string titleAssetsRevision,titleJobKey,titlePublishedKey,titlePublishedDataKey,titleError;
    std::vector<std::array<int,4>> titleHitRects;
    std::vector<int> titleActions;
    std::vector<std::array<int,4>> titleDialogRects;
    bool titleOpen() const {return menu&&titlePage;}
    std::string titleDataKey() const {return gameRevision+":"+std::to_string(titleState.pendingDialog)+":"+std::to_string(titleAlternate);}
    std::string titleKey() const {return titleDataKey()+":"+std::to_string(selected)+":"+std::to_string(titlePressedRow);}
    bool titleInputReady() const {return titleOpen()&&titleControls&&titleAssetsRevision==gameRevision&&titlePublishedDataKey==titleDataKey()&&titleError.empty();}
    bool titleReady() const {return titleInputReady()&&titlePublishedKey==titleKey();}
    void openTitle(bool restart=false);
    void maybeLoadTitle(float dt);
    void changeTitle(bool back=false);
    void cancelTitlePointer() {titlePressedRow=titlePressedHand=-1;titlePressedPage.clear();}
    bool titlePointerInput(const std::array<int,2> &rows,const std::array<bool,2> &down,const std::array<bool,2> &pressed);
    bool toggleTitleCredits();
    void drawTitle(const Mat4 &localPV);
    bool profilePage=false,creatingNamedProfile=false;
    unsigned profileFirst=0;
    std::optional<NamedCareerToken> profileRemoveConfirmation;
    std::shared_ptr<const FrontendProfileAssets> profileAssets;
    std::future<FrontendProfileAssets> profileAssetsJob;
    std::string profileAssetsRevision,profileAssetsError;
    std::future<FrontendProfilePanel> profilePanelJob;
    std::string profilePanelJobKey,profilePublishedKey,profilePublishedDataKey;
    GLuint profileTexture=0,profileHighlightTexture=0;
    std::vector<std::array<int,4>> profileHitRects;
    std::vector<int> profileActions;
    std::optional<std::array<int,4>> profileCaret;
    float profileCaretPhase=0,profileFocusPhase=0;
    std::optional<NamedCareerToken> pendingNamedToken;
    std::optional<uint64_t> pendingNamedSelection;
    std::shared_ptr<std::optional<NamedCareerSave>> namedWriteResult;
    bool pcImportPage=false,pcImportSaving=false;
    unsigned pcImportFirst=0,pcScanTicket=0,pcRequestedTicket=0;
    std::future<PcCareerFiles> pcScanJob;
    std::optional<PcCareerFiles> pcFiles;
    std::string pcScanAssets,pcScanError,pcImportMessage,pcImportedName;
    std::future<FrontendUtilityPanel> pcPanelJob;
    std::string pcPanelJobKey,pcPanelPublishedKey,pcPanelPublishedDataKey;
    mutable std::vector<int> pcActionIds;
    struct PcChoice {enum Kind{Racer,Previous,Next,Scan,Back} kind;unsigned index=0;};
    bool pcImportOpen() const {return menu&&(pcImportPage||lanPage!=LanPage::None);}
    std::vector<PcChoice> pcChoices() const;
    std::string pcDataKey() const;
    bool pcInputReady() const {return pcImportOpen()&&pcPanelPublishedDataKey==pcDataKey()&&!pcPanelPublishedDataKey.empty();}
    std::string pcPanelText() const;
    void openPcImport();
    void scanPcImport();
    void maybeLoadPcImport();
    void changePcImport(bool activate);
    void closePcImport();
    // Multiplayer on the local network; see lan_screens.inc.
    enum class LanPage {None,Start,Host,Games,Lobby,Loading};
    enum class LanRow {Host,Join,Name,GameName,Password,Create,Game,Racer,Track,Laps,Say,Race,Back};
    enum class LanStage {Load,Wait,Count,Hold,Run};
    struct LanChoice {LanRow row;std::string text;unsigned index=0;};
    struct LanView {
        lan::LanRace::Phase phase=lan::LanRace::Phase::Closed;
        bool host=false,canStart=false;int own=-1;std::string error;
        std::array<lan::LobbyPlayer,lan::maxRacers> players{};
        std::array<lan::PodState,lan::maxRacers> pods{};
        lan::LobbySettings settings;
    } lanView;
    struct {int pilot=0,track=0;bool mirrored=false;} lanBefore;
    std::unique_ptr<lan::LanSession> lan;
    LanPage lanPage=LanPage::None;
    LanStage lanStage=LanStage::Load;
    bool lanRacing=false;
    int lanTyping=-1;
    unsigned lanJoin=0;
    double lanClock=0;
    RaceSessionOptions lanOptions;
    std::string lanName,lanGame,lanPassword,lanMessage,lanGameTitle;
    std::deque<std::string> lanChat;
    std::vector<lan::SessionInfo> lanGames;
    void openLan();
    void showLan(LanPage page);
    void closeLan();
    void backLan();
    void changeLan(int direction,bool activate);
    void joinLan();
    void lanListen(bool on);
    void lanType(int field,const std::string &text);
    void lanTyped(int field,const std::string &text);
    void updateLanTyping(float dt);
    void updateLan(float dt);
    std::vector<LanChoice> lanChoices() const;
    std::string lanTrackName() const;
    std::string lanDataKey() const;
    std::string lanPanelText() const;
    void beginLanRace();
    void advanceLanRace();
    void stepLanRace(double dt);
    void publishLanRace();
    void lanStarted();
    void lanLapDone();
    bool lanCoasted(bool wasCountdown);
    void leaveLanRace();
    void retireLan();
    void returnToLanLobby();
    std::optional<unsigned> pendingRacerChoiceSlot;
    CareerRules careerRules;
    CareerRaceSelection careerSelection;
    std::array<CareerUpgrade, 42> careerCatalog;
    std::optional<CareerShop> careerShop, pendingCareerShop;
    std::unordered_map<uint64_t,std::optional<CareerShop>> junkyards;
    OriginalRandom junkyardRandom{uint32_t(std::chrono::steady_clock::now().time_since_epoch().count())};
    bool junkyardPage = false;
    bool namePage = false, renameAfterSave = false;
    std::string nameDraft;
    unsigned nameCharacter = 0;
    // Names are typed on the headset's own keyboard. The character picker is
    // kept only for headsets where that keyboard does not open.
    struct NameKeyboard {
        std::function<void(int,const std::string&,unsigned)> show;
        std::function<std::string()> read;
        std::function<void()> hide;
        bool failed=false,offered=false,open=false,lostFocus=false,submit=false;
        int request=0;
        float waiting=0;
    } nameKeyboard;
    bool typedNames() const {return nameKeyboard.show&&!nameKeyboard.failed;}
    unsigned nameLimit() const {return namedCareer?24u:32u;}
    void openNameKeyboard();
    void updateNameKeyboard(float dt);
    static constexpr const char *nameCharacters =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -'";
    const char *activeNameCharacters() const {return creatingNamedProfile?"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ":nameCharacters;}
    unsigned shopOffer = 0;
    bool shopPage = false;
    bool recordsPage = false;
    int recordsTrack = 0;
    bool mirrored = false, loadingMirrored = false, activeMirrored = false, recordsMirrored = false;
    std::string recordOutcome;
    unsigned careerLoadRevision = 0, loadingCareerRevision = 0;
    unsigned activeCareerRevision=0;
    int activeTrackIndex=-1;
    std::string activeGameRevision;
    struct CareerLaunchRequest {
        CareerRaceSelection selection;
        unsigned pilot=0,revision=0;
        std::string assets;
        bool tauntSeen=false;
        bool tauntRequested=false;
    };
    std::optional<CareerLaunchRequest> careerLaunch;
    struct FreeLaunchRequest {
        CareerRaceSelection selection;
        unsigned pilot=0,revision=0;
        int course=0;
        bool mirror=false;
        RaceSessionOptions options;
        std::string assets;
        uint64_t generation=0;
    };
    std::optional<FreeLaunchRequest> freeLaunch;
    void startFreeRace();
    void cancelFreeLaunch();
    bool advanceFreeLaunch(bool visible);
    bool menuTauntModifier=false;
    bool tauntActive=false,tauntReady=false;
    unsigned tauntGeneration=0,tauntJobGeneration=0,tauntUpload=0,pendingTauntAction=0;
    unsigned tauntLocal=0,tauntRival=0;
    std::string tauntRevision,tauntError;
    std::future<FrontendTauntScene> tauntJob;
    std::unique_ptr<FrontendTauntScene> tauntScene;
    std::array<GpuPart,21> tauntParts;
    std::array<GLuint,2> tauntCaptionTextures{};
    bool tauntOpen() const {return menu&&tauntActive;}
    bool tauntViewReady() const {return tauntOpen()&&tauntReady&&tauntScene&&tauntRevision==gameRevision;}
    void clearTauntAssets();
    void maybeLoadTaunt(float dt);
    void skipTaunt();
    bool preparedCareerRace() const;
    void cancelCareerLaunch();
    bool advanceCareerLaunch(bool visible);
    std::optional<CareerRun> careerRun;
    std::future<void> careerWrite;
    unsigned careerPilot = 0;
    bool careerPage = false, careerActive = false, careerLaunchAfterSave = false;
    std::string careerError, careerMessage, careerOutcome;
    std::vector<float> rates;
    float activeRate = 0;
    Vec3 position;
    float yaw = 0;
    Mat4 panelPose;
    std::future<Texture> dashboardJob;
    std::future<Texture> radarJob;
    std::shared_ptr<const RadarArtwork> radarArt,stagedRadarArt;
    std::shared_ptr<const Route> radarRoute,stagedRadarRoute;
    std::string radarJobKey;
    float radarAlpha=0,radarClock=0;
    bool radarPublished=false;
    OriginalRandom radarRandom{0x44ff30}; // Visual-only stream,independent of gameplay/display Hz.
    GLuint radarTexture=0;
    GpuMesh radarMesh;
    Vec3 radarLocalEye{};
    std::shared_ptr<const RaceHudArtwork> raceHudArt,stagedRaceHudArt;
    RaceHudState raceHudState;
    std::array<float,6> raceHudDamage{};
    unsigned raceHudHits=0,raceHudCount=0;
    float raceHudBlink=0;
    std::vector<Vertex> raceHudVertices;
    GLuint raceHudTexture=0;
    GpuMesh raceHudMesh,raceHudMapMesh,raceCountdownMesh;
    OriginalRandom raceCountdownRandom{0x462da0}; // Visual only.
    int raceCountdownStep=-1;
    std::array<uint8_t,3> raceCountdownColour{};
    // The 3, 2, 1 symbols and the final lap message show with every Race display choice.
    bool raceCountdownVisible() const {
        return raceHudArt&&raceHudTexture&&loaded&&driving&&!menu&&vehicle&&timedDriving&&!gridIntroduction.active&&
            !vehicle->race().finished()&&(!fieldRacing||raceFieldReady());
    }
    void updateRaceCountdown();
    void drawRaceCountdown(const Mat4 &localPV);
    bool raceHudSelected() const {return settings.originalHud()&&raceHudArt&&raceHudTexture;}
    bool raceHudVisible() const {
        return raceHudSelected()&&loaded&&driving&&!menu&&vehicle&&!gridIntroduction.active&&
            !(timedDriving&&vehicle->race().finished())&&(!fieldRacing||raceFieldReady());
    }
    void resetRaceHud();
    void updateRaceHud(float dt);
    void drawRaceHud(const Mat4 &localPV);
    std::string radarKey() const {return dashboardKey()+":"+std::to_string(settings.raceRadarMode());}
    bool pollRadar();
    void updateRadar(float dt, Vec3 seatPosition);
    uint64_t dashboardGeneration=0;
    std::string dashboardJobKey;
    std::string dashboardKey() const {return gameRevision+":"+std::to_string(activeTrackIndex)+":"+std::to_string(activePilot)+":"+std::to_string(dashboardGeneration);}
    DashboardState dashboardState() const;
    bool pollDashboard();
    GLuint shaderProgram = 0, white = 0, panelTexture = 0, dashboardTexture = 0, frontendStatsTexture = 0, frontendDifferenceTexture = 0, frontendDealTexture = 0;
    Mat4 lastMatrix;
    bool hasMatrix = false;
    GLint mvpLocation = -1, brightnessLocation = -1, translucentLocation = -1;
    GLint effectLocation = -1, effectAlphaLocation = -1, effectUVLocation = -1, effectColourLocation = -1;
    SceneLighting lighting;
    SceneFog fog;
    std::array<TerrainLightingState, 12> podLights;
    CourseRegionState courseRegions;
    CourseEnvironment courseEnvironment;
    std::array<RenderLight, 12> podRenderLights;
    int lastPodEffect = -1;
    GLint textureMirrorLocation = -1;
    std::array<float, 2> lastTextureMirror{{-1, -1}};
    GLint courseModeLocation = -1, courseCutoutLocation = -1, coursePrimitiveLocation = -1;
    GLint courseAlphaLocation = -1;
    CourseMaterial lastCourseMaterial;
    struct SceneDraw {
        const GpuMesh *mesh;
        GLuint texture;
        Mat4 world;
        Vec3 center;
    };
    std::vector<SceneDraw> translucentTrack;
    std::vector<SceneDraw> rivalShadows;
    std::vector<SceneDraw> translucentFrontend;
    GLint sceneUVLocation = -1, panelSlideLocation = -1;
    GLint frontendCropLocation=-1,frontendRectLocation=-1;
    std::array<float, 2> lastSceneUV{{0, 0}};
    uint8_t lastVisibleFaces = 3;
    GpuMesh panelMesh, dashboardMesh, stagedDashboardMesh, menuPointerMesh;
    std::array<GpuMesh, 2> controllerModelMeshes;
    GLint glossLocation=-1,glossHalfLocation=-1;
    PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC attachSmooth=nullptr;
    PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC smoothStorage=nullptr;
    // Eye textures currently drawn with four samples per pixel, or zero.
    GLuint smoothColour=0,smoothDepth=0;
    // The race world keeps its four-sample depth here. A multisampled depth
    // texture is not reliably written back, which let the sun shine through walls.
    GLuint smoothWorldDepth=0,smoothCopy=0;
    int smoothWidth=0,smoothHeight=0;
    bool smoothWorld=false; // This eye's world was drawn into smoothWorldDepth.
    bool beginSmoothWorld(GLuint colour,GLuint depth,int width,int height) {
        smoothColour=smoothDepth=0;smoothWorld=false;
        if (!attachSmooth) return false;
        if (width>smoothWidth||height>smoothHeight) {
            if (!smoothWorldDepth) glGenRenderbuffers(1,&smoothWorldDepth);
            if (!smoothCopy) glGenFramebuffers(1,&smoothCopy);
            smoothWidth=std::max(width,smoothWidth);smoothHeight=std::max(height,smoothHeight);
            glBindRenderbuffer(GL_RENDERBUFFER,smoothWorldDepth);
            smoothStorage(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,smoothWidth,smoothHeight);
            glBindRenderbuffer(GL_RENDERBUFFER,0);
        }
        smoothWorld=true;
        return smoothEye(colour,depth);
    }
    bool smoothEye(GLuint colour,GLuint depth) {
        if (!attachSmooth) return false;
        if (smoothColour) return true;
        attachSmooth(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0,4);
        if (smoothWorld)
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,smoothWorldDepth);
        else
            attachSmooth(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0,4);
        smoothColour=colour;smoothDepth=depth;
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE) return true;
        LOG("SMOOTHING unavailable");
        attachSmooth=nullptr;smoothWorld=false;
        resolveEye();
        return false;
    }
    // Every break in an eye's antialiased pass stores and reloads the whole picture,
    // so live eyes hide suns and lights with counts from the previous frame.
    OverlayVisibility overlaySeen;
    int raceEye=-1; // Live eye being drawn, or -1 to read the current depth instead.
    // Return to one sample per pixel, with the finished scene in the eye depth.
    void resolveEye() {
        if (!smoothColour) return;
        if (smoothWorld) copySmoothDepth();
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,smoothColour,0);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,smoothDepth,0);
        smoothColour=smoothDepth=0;
    }
    void copySmoothDepth() {
        {
            GLint eye=0,area[4];
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&eye);glGetIntegerv(GL_VIEWPORT,area);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,smoothCopy);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,smoothDepth,0);
            glBlitFramebuffer(0,0,area[2],area[3],0,0,area[2],area[3],GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(eye));
        }
    }
    std::array<ControllerModel, 2> controllerModels;
    std::array<std::vector<Vertex>, 2> controllerModelVertices;
    std::array<GLuint, 2> controllerModelTextures{};
    bool runtimeGrips=false;
    std::array<XrRenderModelKeyFB,2> activeGripKeys{};
    std::array<Mat4,2> gripAlignmentMatrices{controllerModelAlignment(),controllerModelAlignment()};
    bool gripModelsReady = false;
    void tryRuntimeGrips();
    struct ControllerAnnotations {
        GpuMesh surfaces, motion;
        GLuint lettering=0;
        ControllerLabels labels{};
        std::vector<uint8_t> coverage;
        SteeringGuideShape shape = SteeringGuideShape::None;
        int highlight = -1;
    };
    std::array<ControllerAnnotations,2> controllerAnnotations;
    std::array<Mat4,2> controllerAimInGrip;
    std::array<bool,2> controllerAimKnown{};
    GpuMesh seatGripMesh;
    std::array<GpuMesh, 2> throttleLeverMeshes, throttleConsoleMeshes;
    ThrottleMount throttlesOnPod;
    bool previousRestGrip[2]{};
    std::array<float, 2> shownLevers{};
    // HOTAS shows the player's own levers; otherwise they follow the controls.
    void moveThrottles(const DrivingInput &controls, float dt) {
        const auto target = ThrottleLevers::shown(controls.throttle, controls.brake, controls.steering);
        for (unsigned hand = 0; hand < 2; ++hand)
            if (settings.steeringMode == 6)
                shownLevers[hand] = tiltSteering.throttles().lever(hand).value;
            else
                shownLevers[hand] += (target[hand] - shownLevers[hand]) * (1 - std::exp(-std::min(dt, .05f) / .06f));
    }
    // Part of the cockpit, so only for views from inside it.
    bool throttlesVisible() const {
        return settings.throttleLevers && !settings.raceViewMode() && loaded && driving && !menu && !gridIntroduction.active;
    }
    void drawThrottles(const Mat4 &pv) {
        const Mat4 cockpit = gameTransformToVR(podMotion.parts[2]);
        for (unsigned hand = 0; hand < 2; ++hand) {
            const Mat4 lever = cockpit * throttleLeverPose(throttlesOnPod, hand, shownLevers[hand]);
            draw(throttleLeverMeshes[hand], white, pv * lever, lever);
            if (!throttlesOnPod.console) continue;
            const Mat4 console = cockpit * throttleConsolePose(throttlesOnPod, hand);
            draw(throttleConsoleMeshes[hand], white, pv * console, console);
        }
    }
    Mesh stagedInstruments;
    std::vector<GpuMesh> meshes;
    std::vector<GLuint> textures;
    Track track;
    TrackEvents trackEvents;
    TrackObstacleEffects obstacleEffects;
    SunGpuRenderer sunRenderer;
    LightStreakGpuRenderer lightRenderer;
    LightStreakRules lightRules,stagedLightRules;
    bool lightSprites=false,stagedLightSprites=false;
    std::optional<LightStreakArtwork> stagedLightArtwork;
    unsigned lastLightCandidateCount=0;
    SunFlareRules sunRules,stagedSunRules;
    std::vector<CourseSun> courseSuns,stagedCourseSuns;
    std::optional<SunFlareArtwork> stagedSunArtwork;
    unsigned lastSunDrawCount=0;
    WeatherRules weatherRules,stagedWeatherRules;
    WeatherConfig weatherConfig,stagedWeatherConfig;
    WeatherPool weather;
    OriginalRandom weatherRandom;
    Track stagedWeatherAsset;
    GpuPart weatherPart,stagedWeatherPart;
    WeatherView lastWeatherView;
    bool weatherViewValid=false;
    void updateWeather(float,const Mat4 &,float,WeatherLens);
    void drawWeather(const Mat4 &pv){
        if(loaded&&driving&&settings.weatherEffects&&!weatherPart.meshes.empty()&&weatherPart.meshes[0].count)
            draw(weatherPart.meshes[0],weatherPart.textures.at(0),pv);
    }
    TrackFirePool trackFire;
    VehicleSoundEvents trackFireSounds;
    std::array<Track, trackEffectSlotCount> stagedObstacleEffects;
    std::array<GpuPart, trackEffectSlotCount> obstacleParts, stagedObstacleParts;
    FlameScenery flames, stagedFlames;
    GpuPart flamePart, stagedFlamePart;
    std::future<PreparedTrack> trackJob;
    std::future<std::unique_ptr<AndroidAudio>> audioJob;
    std::unique_ptr<AndroidAudio> audio;
    CinematicSession cinematic;
    CinematicCatalog movieCatalog;
    CinematicSequence movieSequence;
    bool planetIntroPending=true,movieSkipHeld=true,movieSkipAll=false;
    CinematicScreen movieScreen;
    CinematicPicture moviePicture;
    Mat4 moviePose;
    bool placeMovie=true,movieAcceptHeld=true,movieBackHeld=true;
    std::chrono::steady_clock::time_point movieMetricsStart;
    unsigned movieFrames=0;
    double movieCpuTotal=0;
    EngineAudioState engineAudio;
    RivalDopplerScene rivalDoppler;
    AmbientAudioState ambientAudio;
    MusicState music;
    MusicState frontendMusic;
    void routeFrontendMusic(AudioFrame &,float dt,bool audible);
    CourseAudioConfig courseAudio, stagedCourseAudio;
    std::shared_ptr<const RaceVoiceAssets> voiceAssets, stagedVoiceAssets;
    std::unique_ptr<RaceVoiceController> raceVoices;
    SoundEvents raceAudioEvents;
    uint32_t countdownSoundFlags = 0xf00, finishSpeechFlags = 0;
    GridIntroduction gridIntroduction;
    unsigned audioCourseModel = 0;
    OriginalRandom audioRandom;
    std::string audioRevision, audioStatus;
    bool audioAttempted = false;
    std::unique_ptr<CollisionWorld> collision, stagedCollision;
    std::unique_ptr<PracticeVehicle> practiceVehicle, stagedVehicle;
    PracticeVehicle *vehicle = nullptr;
    std::unique_ptr<RaceField> raceField, stagedRaceField;
    std::vector<OpponentModel> stagedOpponents;
    std::vector<std::array<GpuPart, 2>> opponentParts, stagedOpponentParts;
    std::vector<DetailedOpponentVisual> detailedOpponents, stagedDetailedOpponents;
    std::string raceError, stagedRaceError;
    bool fieldRacing = false;
    bool raceFieldReady() const { return fieldRacing&&raceField&&raceField->ready(); }
    float raceBlend = 1;
    std::string drivingError, stagedDrivingError;
    bool driving = false, recenterDriving = false;
    bool showRaceVehicles() const { return loaded && vehicle && (driving || freeRoam); }
    bool freeRoam = false, roamWasDriving = false;
    Vec3 roamReturnPosition;
    float roamReturnYaw = 0;
    bool waitForRoamTriggerRelease = false;
    float navigationSpeed(float gripAmount) const {
        constexpr float fast = 15.f;
        if (!freeRoam) return fast * (1 + 2 * gripAmount);
        constexpr float slow = fast / 8;
        return slow + (fast - slow) * gripAmount;
    }
    void turnFreeRoam(float stick, float dt) {
        if (freeRoam && std::abs(stick) > .15f)
            yaw -= stick * (1.57079633f * dt);
    }
    void endFreeRoam() {
        if(!freeRoam)return;
        freeRoam=false;driving=roamWasDriving;
        position=roamReturnPosition;yaw=roamReturnYaw;simulationTime=0;
        tiltSteering.reset();
    }
    bool previousAcceptButton = false;
    bool timedDriving = false, raceResults = false;
    std::optional<FinalRaceResults> finishedFieldResults;
    Vec3 previousDrivePosition, previousDriveForward, previousDriveUp, seatedEye;
    Mat4 drivingTrackingOrigin;
    XrTime trackingChangeTime = 0;
    XrTime lastAlignmentLogTime = 0;
    SeatGripAlignment gripAlignment;
    std::array<Mat4, 2> seatGripGuides;
    unsigned seatRecenterCount = 0;
    Mat4 driveBody;
    FollowCamera followCamera;
    RideSmoothing ride;
    RecoveryView recoveryView;
    PodVisualOffsets podOffsets, stagedPodOffsets;
    PodModel stagedPod;
    std::array<GpuPart, 5> podParts, stagedPodParts;
    std::array<GpuPart,3> podShadowParts,stagedPodShadowParts;
    GpuPart podReflectionCockpit,stagedPodReflectionCockpit;
    unsigned lastPodReflectionDraws=0;
    unsigned lastPodShadowDraws=0;
    std::array<GpuPart, 2> plumeParts, stagedPlumeParts;
    std::array<PodModel::Plume, 2> plumes;
    EnginePlumeProfile plumeProfile, stagedPlumeProfile;
    EnginePlumePose plumePose;
    EnergyBinderAsset scrapeAsset, stagedScrapeAsset;
    GpuPart scrapePart, stagedScrapePart;
    std::array<std::array<Mat4, 2>, 12> scrapeTransforms;
    std::array<std::array<bool, 2>, 12> scrapeVisible{};
    std::array<Vec3, 12> lastWallScrapeAnchor;
    float scrapeWidth = 2;
    VehicleSoundEvents scrapeSounds;
    double scrapeTime = 0;
    float nextScrapeSound = 0;
    Track smokeAsset, stagedSmokeAsset;
    GpuPart smokePart, stagedSmokePart;
    SmokePool smokePool;
    SharedFireball fireball;
    FireballAsset stagedFireball;
    std::array<std::vector<unsigned>, 23> fireballPalettes, stagedFireballPalettes;
    GpuPart fireballPart, stagedFireballPart;
    std::array<SmokeHandle, 2> damageSmoke;
    std::array<std::array<SmokeParticle, 5>, SmokePool::capacity> smokeParticles;
    std::array<std::array<PodEffectMaterial, 5>, SmokePool::capacity> smokeMaterials;
    PlayerPodCables podCables, stagedPodCables;
    PlayerPodMotion podMotion, stagedPodMotion;
    LocalEngineEmitter localEngineEmitter,stagedLocalEngineEmitter;
    PodSteeringState podSteering;
    PodSteeringPose podSteeringPose;
    PodExhaustState podExhaust;
    OriginalRandom exhaustRandom;
    OriginalRandom scrapeLightRandom;
    double exhaustTime = 0;
    Vec3 binderAnchor, stagedBinderAnchor;
    std::array<GpuMesh, 4> cableMeshes, stagedCableMeshes;
    EnergyBinderAsset binder, stagedBinder;
    std::array<EnergyBinderPose, 2> binderPoses, stagedBinderPoses;
    BinderIgnitionClock binderIgnition;
    int16_t binderOrdinal = 0;
    GpuPart binderPart, stagedBinderPart;
    std::array<Vec3, 5> assemblyOffsets, stagedAssemblyOffsets;
    std::array<std::string, 23> pilotNames, stagedPilotNames;
    int activePilot = 0, loadingPilot = 0;
    float seatLift = .4f;
    double simulationTime = 0;
    Track stagedTrack;
    std::vector<GpuMesh> stagedMeshes;
    std::vector<GLuint> stagedTextures;
    bool stagingTrack = false;
    int loadingIndex = 0;
    std::string gameRevision, loadingRevision, lastImportStatus;
    std::string status = "No game data imported", lastPanel;
    double lastDashboardTime = 0;
    double lastPanelTime = 0, cpuTotal = 0;
    unsigned frameCount = 0;
    float measuredFPS = 0, cpuMs = 0;
    float performanceMinimumFPS = 0;
    unsigned performanceWindows = 0, performanceMisses = 0;
    GpuFrameTimer gpuTimer;
    GpuTiming gpuTiming;
    XrTime previousTime = 0;
    std::chrono::steady_clock::time_point metricsStart = std::chrono::steady_clock::now();
    std::string javaString(const char *method) {
        jmethodID id = env->GetMethodID(activityClass, method, "()Ljava/lang/String;");
        auto str = (jstring)env->CallObjectMethod(app->activity->clazz, id);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            throw std::runtime_error("Java call failed");
        }
        if (!str)
            return "";
        const char *p = env->GetStringUTFChars(str, nullptr);
        std::string result = p;
        env->ReleaseStringUTFChars(str, p);
        env->DeleteLocalRef(str);
        return result;
    }
    void chooseZip() {
        env->CallVoidMethod(app->activity->clazz, env->GetMethodID(activityClass, "chooseZip", "()V"));
        loadAttempted = false;
    }
    // The pack in use, and its part of gameRevision: changing either reloads every scene.
    std::shared_ptr<const HdTexturePack> hdPack;
    std::string hdPackId, hdRevision;
    int hdSelected = -1;
    int hdLimit() const { return hdPack ? std::min(settings.hdTextures, int(hdPack->scale())) : 0; }
    void refreshHdTextures() {
        // Never reload in the middle of a race; the title and its options are safe places.
        if (!gameRevision.empty() && !(menu && (titleSettings || titlePage)))
            return;
        const auto id = javaString("getTexturePack");
        if (id == hdPackId && settings.hdTextures == hdSelected)
            return;
        if (id != hdPackId) {
            hdPackId = id;
            hdPack.reset();
            if (menuPage == 11) { menuPage = 4; selected = 89; } // The missing pack has arrived.
            if (const auto split = id.find('|'); split != std::string::npos) {
                try {
                    hdPack = HdTexturePack::open(id.substr(split + 1));
                    LOG("HD_TEXTURES_READY scale=%u", hdPack->scale());
                    if (!gameRevision.empty()) { // Just added, so show it.
                        settings.hdTextures = 8;
                        saveSettings();
                    }
                } catch (const std::exception &e) {
                    LOG("HD_TEXTURES_FAILED %s", e.what());
                    status = e.what();
                }
            }
        }
        applyHdTextures();
    }
    void applyHdTextures() {
        hdSelected = settings.hdTextures;
        const int limit = hdLimit();
        selectHdTextures(hdPack, unsigned(limit));
        hdRevision = limit >= 2 ? "|hd" + std::to_string(limit) + "|" + hdPackId.substr(0, hdPackId.find('|')) : "";
        lastPanel.clear();
    }
    // The imported game alone. Menu fonts and images never come from a texture pack.
    std::string importRevision() const { return gameRevision.substr(0, gameRevision.find("|hd")); }
    // A switch made while paused waits for the race to end, when its scene is left anyway.
    void applyHdTexturesAfterRace() {
        if (!hdPack || settings.hdTextures == hdSelected || gameRevision.empty())
            return;
        const auto previous = gameRevision, import = importRevision();
        applyHdTextures();
        gameRevision = import + hdRevision;
        if (confirmedCareerAssets == previous)
            confirmedCareerAssets = gameRevision;
        reloadTrack = true;
        loadAttempted = false;
    }
    void callActivity(const char *name) {
        env->CallVoidMethod(app->activity->clazz, env->GetMethodID(activityClass, name, "()V"));
    }
    void showMissingTexturePack() {
        menuPage = 11;
        selected = 90;
        lastPanel.clear();
    }
    void findZip() {
        env->CallVoidMethod(app->activity->clazz, env->GetMethodID(activityClass, "findZip", "()V"));
        loadAttempted = false;
    }
    XrPath path(const char *s) {
        XrPath p;
        XR(xrStringToPath(instance, s, &p));
        return p;
    }
    template <class T> void proc(const char *name, T &out) {
        XR(xrGetInstanceProcAddr(instance, name, reinterpret_cast<PFN_xrVoidFunction *>(&out)));
    }
    void loadSettings() {
        {std::ifstream in(std::string(app->activity->internalDataPath)+"/tower-menu.txt");towerCalibration.read(in);}
        std::ifstream f(std::string(app->activity->internalDataPath) + "/vr-settings.txt");
        // Retain the three legacy Free Roam slots so later settings stay aligned.
        int legacySnap;
        float legacyAngle, legacySpeed;
        Settings s;
        if (f >> s.refresh >> s.scale >> s.world >> s.height >> legacySnap >> legacyAngle >> legacySpeed) {
            if (std::isfinite(s.refresh) && std::isfinite(s.scale) && std::isfinite(s.world) &&
                std::isfinite(s.height)) {
                s.refresh = std::clamp(s.refresh, 72.f, 120.f);
                s.scale = std::clamp(s.scale, .5f, 1.f);
                s.world = std::clamp(s.world, .5f, 2.f);
                s.height = std::clamp(s.height, -2.f, 2.f);
                // Optional appended fields keep pre-tilt settings compatible.
                // Existing files without these fields retain their old defaults;
                // only fresh installs start with the accepted pointer-tip profile.
                s.steeringMode = 0;
                s.tiltRange = 30;
                s.tiltCurve = 0;
                int mode;
                float range;
                if (f >> mode >> range && std::isfinite(range)) {
                    s.steeringMode = std::clamp(mode, 0, 6);
                    s.tiltRange = std::clamp(range, 15.f, 60.f);
                }
                int smoothing;
                if (f >> smoothing)
                    s.rideSmoothing = std::clamp(smoothing, 0, 3);
                int curve;
                float deadZone;
                if (f >> curve >> deadZone && std::isfinite(deadZone)) {
                    s.tiltCurve = std::clamp(curve, 0, 2);
                    s.tiltDeadZone = std::clamp(deadZone, 0.f, 8.f);
                }
                float volume;
                if (f >> volume && std::isfinite(volume))
                    s.effectsVolume = std::clamp(volume, 0.f, 1.f);
                if (f >> volume && std::isfinite(volume))
                    s.musicVolume = std::clamp(volume, 0.f, 1.f);
                float seatYaw;
                if (f >> seatYaw && std::isfinite(seatYaw))
                    s.seatYawDegrees = std::clamp(seatYaw, -30.f, 30.f);
                int pilot;
                if (f >> pilot)
                    s.pilot = std::clamp(pilot, 0, 22);
                int stable;
                if (f >> stable)
                    s.stableCockpit = stable != 0;
                loadCockpitSeats(f, s.cockpitSeats);
                std::string sunTag;int sunOn;
                if(f>>sunTag>>sunOn&&sunTag=="sun_effects_v1"&&(sunOn==0||sunOn==1))s.sunEffects=sunOn!=0;
                std::string weatherTag;int weatherOn;
                if(f>>weatherTag>>weatherOn&&weatherTag=="weather_effects_v1"&&(weatherOn==0||weatherOn==1))s.weatherEffects=weatherOn!=0;
                std::string lightTag;int lightOn;
                if(f>>lightTag>>lightOn&&lightTag=="light_streaks_v1"&&(lightOn==0||lightOn==1))s.sceneryLights=lightOn!=0;
                std::string reflectionTag;int reflectionOn;
                if(f>>reflectionTag>>reflectionOn&&reflectionTag=="pod_reflections_v1"&&(reflectionOn==0||reflectionOn==1))s.podReflections=reflectionOn!=0;
                std::string dopplerTag;int dopplerOn;
                if(f>>dopplerTag>>dopplerOn&&dopplerTag=="rival_doppler_v1"&&(dopplerOn==0||dopplerOn==1))s.rivalDoppler=dopplerOn!=0;
                std::string headphoneTag;int headphoneOn;
                if(f>>headphoneTag>>headphoneOn&&headphoneTag=="rival_headphones_v1"&&(headphoneOn==0||headphoneOn==1))s.rivalHeadphones=headphoneOn!=0;
                std::string radarTag;int radarMode;
                if(f>>radarTag>>radarMode&&radarTag=="race_radar_v1"&&radarMode>=0&&radarMode<=2)s.radarMode=radarMode==2?2:1;
                std::string viewTag; int viewMode;
                if (f >> viewTag >> viewMode && viewTag == "race_view_v1" && viewMode >= 0 && viewMode <= 4)
                    s.raceView = viewMode;
                std::string enhancementTag; int enabled;
                if(f >> enhancementTag >> enabled && enhancementTag == "vr_enhancements_v1" && (enabled==0||enabled==1))
                    s.enhancements=enabled!=0;
                auto optionalBool = [&](const char *expected, bool &value) {
                    std::string tag; int on;
                    if (f >> tag >> on && tag == expected && (on == 0 || on == 1)) value = on != 0;
                };
                optionalBool("dynamic_vehicle_shadows_v1", s.dynamicVehicleShadows);
                optionalBool("full_scenery_distance_v1", s.fullSceneryDistance);
                optionalBool("animated_rivals_v1", s.animatedRivals);
                optionalBool("full_rival_detail_v1", s.fullRivalDetail);
                optionalBool("controller_models_v1", s.controllerModels);
                optionalBool("show_radar_v1", s.showRadar);
                optionalBool("left_handed_v1", s.leftHanded);
                optionalBool("race_antialiasing_v1", s.raceAntialiasing);
                std::string displayTag; int display;
                if (f >> displayTag >> display && displayTag == "race_display_v1" && display >= 0 && display <= 2)
                    s.raceDisplay = display;
                std::string texturesTag; int textures;
                if (f >> texturesTag >> textures && texturesTag == "hd_textures_v1" &&
                    (textures == 0 || textures == 4 || textures == 8))
                    s.hdTextures = textures ? 8 : 0; // Build 219 could also save 4.
                optionalBool("throttle_levers_v1", s.throttleLevers);
                std::string forceTag; std::array<int, 9> force{};
                if (f >> forceTag && (forceTag == "force_feedback_v1" || forceTag == "force_feedback_v2")) {
                    for (int &value : force) f >> value;
                    const bool valid = f && force[0] >= 0 && force[0] <= 1 && force[1] >= 1 && force[1] <= 3 &&
                        std::all_of(force.begin() + 2, force.begin() + 7, [](int v) { return v >= 0 && v <= 3; }) &&
                        force[7] >= 0 && force[7] <= 1 && force[8] >= 0 && force[8] <= 1;
                    if (valid)
                        s.force = {force[0] != 0, force[1], force[2], force[3], force[4], force[5], force[6],
                                   force[7] != 0, force[8] != 0 && forceTag == "force_feedback_v2"}; // Build 239 saved its rumble default, on.
                }
                // Consume legacy fields above to preserve subsequent saved preferences.
                s.enhancements = true;
                s.rivalHeadphones = true;
                settings = s;
            }
        }
    }
    bool saveSettings() {
        std::string file = std::string(app->activity->internalDataPath) + "/vr-settings.txt";
        {
            std::ofstream f(file + ".tmp");
            f << settings.refresh << ' ' << settings.scale << ' ' << settings.world << ' ' << settings.height
              << " 1 30 15 "
              << settings.steeringMode << ' ' << settings.tiltRange << ' ' << settings.rideSmoothing << ' '
              << settings.tiltCurve << ' ' << settings.tiltDeadZone << ' ' << settings.effectsVolume << ' '
              << settings.musicVolume << ' ' << settings.seatYawDegrees << ' ' << settings.pilot << ' '
              << int(settings.stableCockpit);
            saveCockpitSeats(f, settings.cockpitSeats);
            f << " sun_effects_v1 " << int(settings.sunEffects);
            f << " weather_effects_v1 " << int(settings.weatherEffects);
            f << " light_streaks_v1 " << int(settings.sceneryLights);
            f << " pod_reflections_v1 " << int(settings.podReflections);
            f << " rival_doppler_v1 " << int(settings.rivalDoppler);
            f << " rival_headphones_v1 " << int(settings.rivalHeadphones);
            f << " race_radar_v1 " << settings.radarMode;
            f << " race_view_v1 " << settings.raceView;
            f << " vr_enhancements_v1 " << int(settings.enhancements);
            f << " dynamic_vehicle_shadows_v1 " << int(settings.dynamicVehicleShadows);
            f << " full_scenery_distance_v1 " << int(settings.fullSceneryDistance);
            f << " animated_rivals_v1 " << int(settings.animatedRivals);
            f << " full_rival_detail_v1 " << int(settings.fullRivalDetail);
            f << " controller_models_v1 " << int(settings.controllerModels) << " show_radar_v1 " << int(settings.showRadar);
            f << " left_handed_v1 " << int(settings.leftHanded);
            f << " race_antialiasing_v1 " << int(settings.raceAntialiasing);
            f << " race_display_v1 " << settings.raceDisplay;
            f << " hd_textures_v1 " << settings.hdTextures;
            f << " throttle_levers_v1 " << int(settings.throttleLevers);
            const auto &force = settings.force;
            f << " force_feedback_v2 " << int(force.enabled) << ' ' << force.strength << ' ' << force.autoCenter << ' '
              << force.collisions << ' ' << force.damage << ' ' << force.terrain << ' ' << force.podActions << ' '
              << int(force.gForces) << ' ' << int(force.engineRumble);
            f.flush();
            if (!f)
                return false;
        }
        return std::rename((file + ".tmp").c_str(), file.c_str()) == 0;
    }
    Bytes packagedAsset(const char *name) const {
        if(!app||!app->activity||!app->activity->assetManager)
            throw std::runtime_error("Android asset manager unavailable");
        AAsset *asset = AAssetManager_open(app->activity->assetManager, name, AASSET_MODE_BUFFER);
        if (!asset) throw std::runtime_error(std::string("Missing packaged asset: ") + name);
        const auto size = AAsset_getLength64(asset);
        std::vector<uint8_t> result(static_cast<size_t>(size));
        const int64_t read = AAsset_read(asset, result.data(), result.size());
        AAsset_close(asset);
        if (read != size) throw std::runtime_error(std::string("Could not read packaged asset: ") + name);
        return Bytes(std::move(result));
    }
    void initGL() {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr))
            throw std::runtime_error("EGL init failed");
        EGLint attrib[] = {EGL_RENDERABLE_TYPE,
                           EGL_OPENGL_ES3_BIT,
                           EGL_SURFACE_TYPE,
                           EGL_PBUFFER_BIT,
                           EGL_RED_SIZE,
                           8,
                           EGL_GREEN_SIZE,
                           8,
                           EGL_BLUE_SIZE,
                           8,
                           EGL_ALPHA_SIZE,
                           8,
                           EGL_DEPTH_SIZE,
                           0,
                           EGL_NONE};
        EGLConfig config;
        EGLint count;
#if RQ_VIDEO_CAPTURE
        EGLint recordable[] = {EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,
            EGL_PBUFFER_BIT|EGL_WINDOW_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,
            EGL_ALPHA_SIZE,8,EGL_RECORDABLE_ANDROID,1,EGL_NONE};
        if (eglChooseConfig(display, recordable, &config, 1, &count) && count)
            captureConfig = config;
        else
#endif
            eglChooseConfig(display, attrib, &config, 1, &count);
        if (!count)
            throw std::runtime_error("No GLES3 config");
        EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, ca);
        EGLint pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
        surface = eglCreatePbufferSurface(display, config, pa);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("EGL context failed");
        LOG("GPU_TIMER supported=%d", int(gpuTimer.init()));
        // Both extensions are needed: the second allows the depth attachment.
        const auto *extensions=reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
        if (extensions && std::strstr(extensions,"GL_EXT_multisampled_render_to_texture2"))
            attachSmooth=reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(
                eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        smoothStorage=reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(
            eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        if (!smoothStorage) attachSmooth=nullptr;
        LOG("SMOOTHING samples=%d",attachSmooth?4:1);
        shaderProgram = program();
        glUseProgram(shaderProgram);
        sunRenderer.init();
        lightRenderer.init();
        overlaySeen.init();
        lighting.init(shaderProgram);
        glossLocation = glGetUniformLocation(shaderProgram, "gloss");
        glossHalfLocation = glGetUniformLocation(shaderProgram, "glossHalf");
        fog.init(shaderProgram);
        mvpLocation = glGetUniformLocation(shaderProgram, "mvp");
        hasMatrix = false;
        brightnessLocation = glGetUniformLocation(shaderProgram, "sceneBrightness");
        translucentLocation = glGetUniformLocation(shaderProgram, "translucent");
        effectLocation = glGetUniformLocation(shaderProgram, "podEffect");
        effectAlphaLocation = glGetUniformLocation(shaderProgram, "effectAlpha");
        effectUVLocation = glGetUniformLocation(shaderProgram, "effectUV");
        textureMirrorLocation = glGetUniformLocation(shaderProgram, "textureMirror");
        lastTextureMirror = {-1, -1};
        courseModeLocation = glGetUniformLocation(shaderProgram, "courseMode");
        courseCutoutLocation = glGetUniformLocation(shaderProgram, "courseCutout");
        coursePrimitiveLocation = glGetUniformLocation(shaderProgram, "coursePrimitive");
        courseAlphaLocation = glGetUniformLocation(shaderProgram, "courseAlpha");
        lastCourseMaterial.mode = -1;
        sceneUVLocation = glGetUniformLocation(shaderProgram, "sceneUV");
        panelSlideLocation = glGetUniformLocation(shaderProgram, "panelSlide");
        frontendCropLocation=glGetUniformLocation(shaderProgram,"frontendCrop");frontendRectLocation=glGetUniformLocation(shaderProgram,"frontendRect");
        lastSceneUV = {0, 0};
        effectColourLocation = glGetUniformLocation(shaderProgram, "effectColour");
        lastPodEffect = -1;
        white = uploadTexture(Texture{});
        panelTexture = uploadTexture(Texture{}, false);
        frontendStatsTexture = uploadTexture(Texture{}, false);
        frontendDifferenceTexture = uploadTexture(Texture{}, false);
        frontendDealTexture = uploadTexture(Texture{}, false);
        frontendUpgradeTexture = uploadTexture(Texture{}, false);
        originalHubBase=uploadTexture(Texture{},false);originalHubHighlight=uploadTexture(Texture{},false);
        dashboardTexture = uploadTexture(renderDashboard(DashboardState{}));
        radarTexture = uploadTexture(emptyRadarTexture());
        raceHudMesh = upload(raceHudBuffer());raceHudMesh.count=0;
        raceHudMapMesh = upload(rq::raceHudMapMesh());
        raceCountdownMesh = upload(raceHudBuffer(raceCountdownQuads));raceCountdownMesh.count=0;
        Mesh panel;
        panel.vertices = {{{-.85f, -.85f, 0}, 0, 1},
                          {{.85f, -.85f, 0}, 1, 1},
                          {{.85f, .85f, 0}, 1, 0},
                          {{-.85f, .85f, 0}, 0, 0}};
        panel.indices = {0, 1, 2, 0, 2, 3};
        panelMesh = upload(panel);
        menuPointerMesh = upload(MenuBeamGeometry::mesh());
        dashboardMesh = upload(anakinDashboardMesh());
        try {
            for (unsigned hand = 0; hand < 2; ++hand) {
                const char *side = hand ? "right" : "left";
                controllerModels[hand] = readControllerModel(packagedAsset(
                    (std::string("controllers/grip-") + side + ".rqcm").c_str()));
                controllerModelVertices[hand] = controllerModels[hand].mesh.vertices;
                controllerModelMeshes[hand] = upload(controllerModels[hand].mesh);
                auto &surfaces=controllerAnnotations[hand].surfaces;
                surfaces=upload(controllerSurfaceMesh(controllerModels[hand],hand));
                // Share positions with the animated shell. Only the label UVs
                // and the list of triangles carrying ink differ between passes.
                glBindVertexArray(surfaces.vao);
                glBindBuffer(GL_ARRAY_BUFFER,controllerModelMeshes[hand].vbo);
                glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void *)offsetof(Vertex,p));
                controllerModelTextures[hand] = uploadTexture(readControllerTexture(packagedAsset(
                    (std::string("controllers/grip-") + side + ".rqct").c_str())));
            }
            gripModelsReady = true;
            LOG("CONTROLLER_MODEL original_grips animated=1 vertices=%zu",
                controllerModels[0].mesh.vertices.size());
        } catch (const std::exception &error) {
            LOG("CONTROLLER_MODEL unavailable reason=%s", error.what());
            for (unsigned hand = 0; hand < 2; ++hand) {
                destroy(controllerAnnotations[hand].surfaces);
                destroy(controllerModelMeshes[hand]);
                if (controllerModelTextures[hand]) glDeleteTextures(1, &controllerModelTextures[hand]);
                controllerModelTextures[hand] = 0;
            }
        }
        seatGripMesh = upload(seatGripGuideMesh());
        for (unsigned hand = 0; hand < 2; ++hand) {
            throttleLeverMeshes[hand] = upload(throttleLeverMesh(hand));
            throttleConsoleMeshes[hand] = upload(throttleConsoleMesh(hand));
        }
        movieScreen.prepare();
    }
    XrAction makeAction(const char *name, XrActionType type, bool perHand) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
        std::strncpy(info.actionName, name, XR_MAX_ACTION_NAME_SIZE - 1);
        std::strncpy(info.localizedActionName, name, XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
        info.actionType = type;
        if (perHand) {
            info.countSubactionPaths = 2;
            info.subactionPaths = hands;
        }
        XrAction a;
        XR(xrCreateAction(actionSet, &info, &a));
        return a;
    }
    void initInput() {
        hands[0] = path("/user/hand/left");
        hands[1] = path("/user/hand/right");
        XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(set.actionSetName, "racer_controls");
        std::strcpy(set.localizedActionSetName, "Racer controls");
        XR(xrCreateActionSet(instance, &set, &actionSet));
        stick = makeAction("thumbstick", XR_ACTION_TYPE_VECTOR2F_INPUT, true);
        trigger = makeAction("trigger", XR_ACTION_TYPE_FLOAT_INPUT, true);
        grip = makeAction("grip", XR_ACTION_TYPE_FLOAT_INPUT, true);
        aim = makeAction("aim", XR_ACTION_TYPE_POSE_INPUT, true);
        handPose = makeAction("steering_pose", XR_ACTION_TYPE_POSE_INPUT, true);
        titleCreditsAction = makeAction("title_credits", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        leftClick = makeAction("left_click", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        tauntAction = makeAction("race_taunt", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        haptic = makeAction("haptic", XR_ACTION_TYPE_VIBRATION_OUTPUT, true);
        menuAction = makeAction("menu", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        accept = makeAction("accept", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        back = makeAction("back", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        repairAction = makeAction("repair", XR_ACTION_TYPE_BOOLEAN_INPUT, false);
        std::vector<XrActionSuggestedBinding> binds;
        for (int h = 0; h < 2; h++) {
            std::string base = h ? "/user/hand/right" : "/user/hand/left";
            for (auto item : std::vector<std::pair<XrAction, const char *>>{{stick, "/input/thumbstick"},
                                                                            {trigger, "/input/trigger/value"},
                                                                            {grip, "/input/squeeze/value"},
                                                                            {aim, "/input/aim/pose"},
                                                                            {handPose, "/input/grip/pose"},
                                                                            {haptic, "/output/haptic"}})
                binds.push_back({item.first, path((base + item.second).c_str())});
        }
        binds.push_back({menuAction, path("/user/hand/left/input/menu/click")});
        binds.push_back({accept, path("/user/hand/right/input/a/click")});
        binds.push_back({back, path("/user/hand/right/input/b/click")});
        binds.push_back({repairAction, path("/user/hand/left/input/x/click")});
        binds.push_back({titleCreditsAction, path("/user/hand/left/input/y/click")});
        binds.push_back({leftClick, path("/user/hand/left/input/thumbstick/click")});
        binds.push_back({tauntAction, path("/user/hand/right/input/thumbstick/click")});
        XrInteractionProfileSuggestedBinding suggest{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggest.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
        suggest.countSuggestedBindings = uint32_t(binds.size());
        suggest.suggestedBindings = binds.data();
        XR(xrSuggestInteractionProfileBindings(instance, &suggest));
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets = 1;
        attach.actionSets = &actionSet;
        XR(xrAttachSessionActionSets(session, &attach));
        for (int h = 0; h < 2; h++) {
            XrActionSpaceCreateInfo si{XR_TYPE_ACTION_SPACE_CREATE_INFO};
            si.action = aim;
            si.subactionPath = hands[h];
            si.poseInActionSpace.orientation.w = 1;
            XR(xrCreateActionSpace(session, &si, &handSpaces[h]));
            si.action = handPose;
            XR(xrCreateActionSpace(session, &si, &steeringSpaces[h]));
        }
    }
    void initXR();
    void applyRefresh();
    void resetPosition();
    void updateDrivingView(float blend);
    void cycleRaceView(int direction) {
        settings.raceView = (settings.raceView + direction + 5) % 5;
        followCamera.reset();
    }
    void maybeLoad();
    void updateAudio(float dt, bool visible, XrTime time,const XrSpaceLocation *locatedHead=nullptr);
    void discardStagedTrack();
    bool button(XrAction a);
    XrVector2f axis(int hand);
    float analog(XrAction a, int hand);
    void feedback();
    void handPulse(int hand);
    ForceFeedback forceFeedback;
    std::array<ForceFeel, 2> forceSent{};
    std::array<XrTime, 2> forceSentAt{};
    bool forceLive = false;
    float forceSteering = 0, forceSteeringRate = 0;
    void stepForces(float steering, double dt);
    bool forcesLive() const;
    void updateForces(XrTime time, bool allowed = true);
    void change(int direction, bool activate = true);
    void changeCareer(int direction, bool activate);
    void startCareer();
    void saveCareer();
    void pollCareer();
    std::string careerPanel() const;
    unsigned recordCourse(int catalogIndex) const;
    void finishRecords();
    std::string recordsPanel() const;
    void drawRaceWorld(const Mat4 &,const Mat4 &,const XrFovf &,float,Vec3,float,const std::array<std::array<Mat4,3>,2> &,const std::array<Mat4,2> &,size_t,float sunBrightness=1,bool shadows=true,bool reflections=true,bool filming=false);
    void drawPodShadows(const Mat4 &,float blend);
    void drawRivalShadows(const Mat4 &);
    void drawPodReflection(const Mat4 &,float blend,const std::array<std::array<Mat4,3>,2> *beams=nullptr,const std::array<Mat4,2> *plumes=nullptr);
    void advanceRaceGeometry(float);
    void placeRaceScenery();
    void advanceRaceTextures(float);
    void prepareRaceVisuals(float,size_t);
    void bindRaceFlames(bool forcePose=false);
    void input(float dt, XrTime time);
    void backMenu();
    bool tiltInput(float dt, XrTime time, float &value);
    std::string panelText();
    void updatePanel();
    void drawFrontendOverlay(GLuint texture,const Mat4 &matrix) {
        // Original menu artwork carries smooth alpha, independent of whether
        // the preceding utility panel was opaque or a scene was already drawn.
        const bool saved=panelMesh.translucent;panelMesh.translucent=true;
        draw(panelMesh,texture,matrix);panelMesh.translucent=saved;
    }
    void drawOriginalHubPanel(GLuint base,GLuint highlight,float phase,const Mat4 &localPV,float aspect=.75f) {
        glDisable(GL_DEPTH_TEST);Mat4 size;size.m[5]=aspect;
        drawFrontendOverlay(base,localPV*panelPose*size);
        const auto saved=panelMesh.effect;const auto colour=frontendHubRowColour(true,phase);
        // The straight-alpha texture tint is shader mode 3 (also used by smoke).
        panelMesh.effect={};panelMesh.effect.smoke=true;panelMesh.effect.alpha=1;panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
        panelMesh.effect.colour={colour[0]/255.f,colour[1]/255.f,colour[2]/255.f};
        drawFrontendOverlay(highlight,localPV*panelPose*size);panelMesh.effect=saved;
    }
    void drawOriginalWidgetPanel(GLuint base,GLuint highlight,const Mat4 &localPV,float aspect=.75f) {
        glDisable(GL_DEPTH_TEST);Mat4 size;size.m[5]=aspect;
        drawFrontendOverlay(base,localPV*panelPose*size);
        const auto saved=panelMesh.effect;
        // Retail focused widgets stay white. swrUI_RandomizeSpriteAlpha changes
        // only their opacity each UI update, producing the fluorescent flicker.
        panelMesh.effect={};panelMesh.effect.smoke=true;
        panelMesh.effect.alpha=originalWidgetShimmerAlpha/255.f;
        panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
        panelMesh.effect.colour={1,1,1};
        drawFrontendOverlay(highlight,localPV*panelPose*size);panelMesh.effect=saved;
    }
    void drawResultsArtwork(GLuint base,const std::vector<GLuint> &rowTextures,
            const std::vector<FrontendResultsRow> &rows,const FrontendResultsArtwork &art,
            const std::array<GLuint,4> &barTextures,const std::vector<FrontendStatDraw> &bar,
            const Mat4 &localPV) {
        if(rows.size()!=rowTextures.size())throw std::runtime_error("Results row texture mismatch");
        const auto saved=panelMesh.effect;glDisable(GL_DEPTH_TEST);Mat4 size;size.m[5]=.75f;
        // VR contrast backing: keep the bright cantina from washing out the
        // authored gold/cyan text while retaining the room's visible depth.
        panelMesh.effect={};panelMesh.effect.smoke=true;panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
        panelMesh.effect.alpha=.72f;panelMesh.effect.colour={0,0,0};
        drawFrontendOverlay(white,localPV*panelPose*size);
        panelMesh.effect={};drawFrontendOverlay(base,localPV*panelPose*size);
        panelMesh.effect.smoke=true;panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
        auto tile=[&](GLuint texture,float x,float y,float width,float height,const std::array<uint8_t,4> &colour,bool flip=false) {
            if(!colour[3])return;
            Mat4 scale;scale.m[0]=width/320;scale.m[5]=(flip?-height:height)/320;
            const Vec3 center{((x+width*.5f)/320-.5f)*1.7f,(.5f-(y+height*.5f)/240)*1.275f,0};
            panelMesh.effect.alpha=colour[3]/255.f;panelMesh.effect.colour={colour[0]/255.f,colour[1]/255.f,colour[2]/255.f};
            drawFrontendOverlay(texture,localPV*panelPose*Mat4::translation(center)*scale);
        };
        for(unsigned i=0;i<rows.size();++i)tile(rowTextures[i],0,float(rows[i].iconY-16),320,64,{255,255,255,rows[i].colour[3]});
        for(const auto &d:bar) {
            const auto &texture=art.scrollbar.at(d.sprite);
            tile(barTextures.at(d.sprite),float(d.x),float(d.y),texture.width*d.sx,texture.height*d.sy,d.colour,d.slot>=180&&d.slot<=182);
        }
        panelMesh.effect=saved;
    }
    void drawFinishArtwork(const FrontendFinishPanel &panel,const std::vector<GLuint> &textTextures,
            const std::array<GLuint,3> &trophies,const std::vector<FrontendFinishCommand> &commands,const Mat4 &localPV) {
        if(textTextures.size()!=panel.layers.size())throw std::runtime_error("Finish text texture mismatch");
        const auto saved=panelMesh.effect;glDisable(GL_DEPTH_TEST);
        panelMesh.effect={};panelMesh.effect.smoke=true;panelMesh.effect.resolution={1,1};
        glUniform1i(frontendCropLocation,GL_TRUE);
        auto tile=[&](GLuint texture,float x,float y,float width,float height,const std::array<uint8_t,4> &colour) {
            const float left=std::max(0.f,x),top=std::max(0.f,y),right=std::min(320.f,x+width),bottom=std::min(240.f,y+height);
            if(right<=left||bottom<=top||!colour[3])return;
            glUniform4f(frontendRectLocation,(left-x)/width,(top-y)/height,(right-x)/width,(bottom-y)/height);
            Mat4 scale;scale.m[0]=(right-left)/320;scale.m[5]=(bottom-top)/320;
            const Vec3 center{((left+right)*.5f/320-.5f)*1.7f,(.5f-(top+bottom)*.5f/240)*1.275f,0};
            panelMesh.effect.colour={colour[0]/255.f,colour[1]/255.f,colour[2]/255.f};panelMesh.effect.alpha=colour[3]/255.f;
            drawFrontendOverlay(texture,localPV*panelPose*Mat4::translation(center)*scale);
        };
        std::array<bool,3> shown{};std::array<Vec3,3> positions{};
        for(const auto &c:commands)if(c.x>=164&&c.x<=166) {
            if(c.kind==FrontendFinishCommand::Kind::Visible)shown[c.x-164]=c.y;
            if(c.kind==FrontendFinishCommand::Kind::Position)positions[c.x-164]={float(c.y),float(c.z),0};
        }
        for(unsigned i=0;i<3;++i)if(shown[i])tile(trophies[i],positions[i].x,positions[i].y,float(panel.trophies[i].width),float(panel.trophies[i].height),{255,255,255,255});
        for(unsigned i=0;i<panel.layers.size();++i) {
            const auto &layer=panel.layers[i];if(layer.command>=commands.size())continue;const auto &c=commands[layer.command];
            if(c.kind!=FrontendFinishCommand::Kind::Text&&c.kind!=FrontendFinishCommand::Kind::Time)continue;
            tile(textTextures[i],float(c.x+layer.offsetX),float(c.y+layer.offsetY),layer.texture.width*.25f,layer.texture.height*.25f,c.colour);
        }
        glUniform1i(frontendCropLocation,GL_FALSE);panelMesh.effect=saved;
    }
    void drawTauntCaptions(const FrontendTauntScene &scene,const std::array<GLuint,2> &textures,const Mat4 &localPV) {
        const auto saved=panelMesh.effect;panelMesh.effect={};glDisable(GL_DEPTH_TEST);
        for(unsigned i=0;i<2;++i)if(scene.frame.captions[i]) {
            const auto &caption=scene.captions[i];const float width=caption.texture.width*.25f,height=caption.texture.height*.25f;
            Mat4 scale;scale.m[0]=width/320;scale.m[5]=height/320;
            const Vec3 center{((caption.x+width*.5f)/320-.5f)*1.7f,(.5f-(caption.y+height*.5f)/240)*1.275f,0};
            drawFrontendOverlay(textures[i],localPV*panelPose*Mat4::translation(center)*scale);
        }
        panelMesh.effect=saved;
    }
    void drawVehicleIntroScene(const FrontendVehicleIntroScene &scene,std::array<GpuPart,15> &parts,
            const Mat4 &projectionMatrix,const Mat4 &trackedEye) {
        const auto camera=frontendCameraPose(menuCamera(scene.viewCamera,vehicleIntroComfortViewKey,comfortVehicleIntroView(scene.cantina.cameras[36])))*inverseRigid(frontTrackingOrigin)*trackedEye;
        const auto pv=projectionMatrix*inverseRigid(camera);const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
        fog.set({});lighting.set(renderTerrainLight(scene.cantina.projectorFrame.light));auto &transparent=translucentFrontend;transparent.clear();
        for(const auto &instance:scene.draws) {
            auto &part=parts.at(instance.part);
            for(unsigned m=0;m<part.meshes.size();++m) {
                if(!scene.meshVisible(instance.part,m))continue;auto &mesh=part.meshes[m];
                if(instance.part==1) {const auto &source=scene.cantina.projector.geometry.meshes.at(m);mesh.courseMaterial=source.courseMaterial;mesh.textureOffset=source.textureOffset;}
                const auto world=scene.meshTransform(instance.part,m,instance.world);const auto texture=mesh.texture<0?white:part.textures.at(mesh.texture);
                if(mesh.translucent)transparent.push_back({&mesh,texture,world,world.point(mesh.center)});else draw(mesh,texture,pv*world,world);
            }
        }
        std::stable_sort(transparent.begin(),transparent.end(),[&](const auto &a,const auto &b){return length(a.center-eye)>length(b.center-eye);});
        for(const auto &item:transparent)draw(*item.mesh,item.texture,pv*item.world,item.world);lighting.set();
    }
    template<class Scene,size_t Count>
    void drawCutawayScene(const Scene &display,const std::array<GpuPart,Count> &parts,
            const Mat4 &projectionMatrix,const Mat4 &trackedEye) {
        const auto room=comfortRoom();
        const auto camera=frontendCameraPose(menuCamera(display.viewCamera,room,comfortPresentationView(room,display.viewCamera)))*inverseRigid(frontTrackingOrigin)*trackedEye;
        const auto pv=projectionMatrix*inverseRigid(camera);const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
        TerrainLight light;light.ambient={80,75,50};light.colour={255,255,200};light.direction={0,0,-40000};
        fog.set({});lighting.set(renderTerrainLight(light));auto &transparent=translucentFrontend;transparent.clear();
        for(unsigned i=0;i<parts.size();++i)for(unsigned m=0;m<parts[i].meshes.size();++m) {
            const auto &mesh=parts[i].meshes[m];const auto &world=display.meshTransforms[i].at(m);
            const auto texture=mesh.texture<0?white:parts[i].textures.at(mesh.texture);
            if(mesh.translucent)transparent.push_back({&mesh,texture,world,world.point(mesh.center)});
            else draw(mesh,texture,pv*world,world);
        }
        std::stable_sort(transparent.begin(),transparent.end(),[&](const auto &a,const auto &b){return length(a.center-eye)>length(b.center-eye);});
        for(const auto &item:transparent)draw(*item.mesh,item.texture,pv*item.world,item.world);lighting.set();
    }
    bool showMenuBeams() const {
        return focused && menu && !placePanel && !raceResults && !menuFade.busy() &&
            !vehicleIntroOpen() && !tauntOpen() && !(titleOpen()&&titleAlternate) &&
            (loaded || gameRevision.empty() || status.rfind("Track load failed:",0)==0);
    }
    bool beamsReady() const {
        return showMenuBeams() && beamContext==panelContext() && (menuBeams[0].visible||menuBeams[1].visible);
    }
    void uploadMenuBeams(const ControllerGrips &grips) {
        for(unsigned hand=0;hand<2;++hand) {
            auto beam=menuBeams[hand];
            if(grips[hand])beam.start=menuBeamEmitter(hand,*grips[hand],gripAlignmentMatrices[hand]);
            beamGeometry.set(hand,beam);
        }
        glBindBuffer(GL_ARRAY_BUFFER,menuPointerMesh.vbo);
        glBufferSubData(GL_ARRAY_BUFFER,0,beamGeometry.vertices.size()*sizeof(Vertex),beamGeometry.vertices.data());
    }
    void drawMenuPanel(const Mat4 &localPV,const ControllerGrips &grips={}) {
        drawMenuPanelContents(localPV);
        // Menu artwork is an overlay. Give the physical models and lasers
        // their own depth so the shell hides the embedded start of the tube.
        // Over a paused race a slice in front of the world keeps its depth intact.
        const bool overWorld=smoothWorld&&smoothColour;
        if(grips[0]||grips[1]) {
            glDepthMask(GL_TRUE);
            if(overWorld)glDepthRangef(0,.01f);
            else glClear(GL_DEPTH_BUFFER_BIT);
            for(unsigned hand=0;hand<2;++hand)
                if(grips[hand])drawTouchController(hand,localPV,*grips[hand],false);
        }
        if(beamsReady()) {
            if(grips[0]||grips[1])glEnable(GL_DEPTH_TEST);
            else glDisable(GL_DEPTH_TEST);
            draw(menuPointerMesh,white,localPV);
        }
        glDepthRangef(0,1);
    }
    void drawMenuPanelContents(const Mat4 &localPV) {
        // While an existing import is loading, there is intentionally no VR
        // utility menu between the system splash and the original title screen.
        if(!loaded&&!gameRevision.empty()&&status.rfind("Track load failed:",0)!=0)return;
        if(titleOpen()) {
            if(titleTextures[3]&&titleAssetsRevision==gameRevision)drawTitle(localPV);
            return;
        }
        if(profileMenuOpen()&&profileTexture) {
            if(profileHighlightTexture)drawOriginalWidgetPanel(profileTexture,profileHighlightTexture,localPV);
            else {Mat4 size;size.m[5]=.75f;glDisable(GL_DEPTH_TEST);drawFrontendOverlay(profileTexture,localPV*panelPose*size);}
            if(namePage&&profileInputReady()&&profileCaret&&profileCaretPhase<.25f) {
                const auto &r=*profileCaret;Mat4 scale;scale.m[0]=r[2]/640.f;scale.m[5]=r[3]/640.f;
                const Vec3 center{((r[0]+r[2]*.5f)/640-.5f)*1.7f,(.5f-(r[1]+r[3]*.5f)/480)*1.275f,.001f};
                const auto effect=panelMesh.effect;panelMesh.effect={};drawFrontendOverlay(white,localPV*panelPose*Mat4::translation(center)*scale);panelMesh.effect=effect;
            }
            return;
        }
        if(vehicleIntroViewReady())return;
        if(tauntViewReady()){drawTauntCaptions(*tauntScene,tauntCaptionTextures,localPV);return;}
        if(finishViewReady()&&!(pendingCareerSave&&!careerWrite.valid())) {
            drawFinishArtwork(finishAssets->panel,finishTextTextures,finishTrophyTextures,finishAssets->commands,localPV);return;
        }
        if(ceremonyViewReady()||unlockViewReady())return;
        if(standingsReady()&&!(pendingCareerSave&&!careerWrite.valid())) {
            const auto rows=frontendResultsRows(resultsAssets->pilots,resultsAssets->localPlace,resultsScroll.y);
            const auto bar=resultsAssets->pilots.size()>4?resultsScrollbar.draws(resultsScroll.moreAbove,resultsScroll.moreBelow,resultsHeld):std::vector<FrontendStatDraw>{};
            drawResultsArtwork(resultsBase,resultsRows,rows,resultsAssets->artwork,resultsBars,bar,localPV);return;
        }
        if(originalHubOpen()&&originalHubPanelReady&&originalHubValid()) {
            drawOriginalHubPanel(originalHubBase,originalHubHighlight,originalHubPhase,localPV,towerArtworkOpen()?towerMenuAspect:.75f);
            return;
        }
        if(racerSelectionArtworkOpen()&&racerSelectionPanelReady) {
            drawOriginalWidgetPanel(courseOptionsBase,courseOptionsHighlight,localPV,stationaryMenus?towerMenuAspect:.75f);
            if(frontRacerReady&&frontRacer&&frontRacer->pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision) {
                const auto view=menuCamera(frontScene->camera.current,1,comfortHologramView(frontScene->cameras[36]));
                const auto statsPose=comfortHologramStatsPose(view,frontTrackingOrigin,
                    frontendProjectorPosition(frontScene->projector,4),frontScene->projector.presentationHeight,true);
                Mat4 size;size.m[0]=size.m[5]=.30f;
                drawFrontendOverlay(frontendStatsTexture,localPV*statsPose*size);
            }
            return;
        }
        if(courseOptionsArtworkOpen()&&courseOptionsPanelReady) {
            if(frontendCoursePreviewVisible(frontDetails)&&frontScene&&frontRevision==gameRevision) {
                const unsigned planet=frontScene->courses.at(frontCourse).planet;
                if(planet<coursePlanetPreviews.size()&&coursePlanetPreviews[planet]) {
                    // Retail CourseSelectionMenu uses dedicated 128x64 surface
                    // sprites 69..76 beside the planet hologram. CourseInfo does not.
                    const auto view=menuCamera(frontScene->camera.current,1,comfortHologramView(frontScene->cameras[36]));
                    const auto surfacePose=comfortHologramStatsPose(view,frontTrackingOrigin,
                        frontendProjectorPosition(frontScene->projector,4),frontScene->projector.presentationHeight,true);
                    const auto &image=frontScene->courseInfoArtwork.planetPreviews[planet];
                    const float aspect=float(image.width)/std::max(1,image.height);
                    Mat4 surfaceSize;surfaceSize.m[0]=.22f;surfaceSize.m[5]=surfaceSize.m[0]/aspect;
                    glDisable(GL_DEPTH_TEST);
                    drawFrontendOverlay(coursePlanetPreviews[planet],localPV*surfacePose*surfaceSize);
                }
            }
            // CourseInfo rows use the retail TextMenu colour cycle. Planet
            // selector arrows and OK/BACK use white randomized sprite alpha.
            if(frontDetails)drawOriginalHubPanel(courseOptionsBase,courseOptionsHighlight,originalHubPhase,localPV,towerArtworkOpen()?towerMenuAspect:.75f);
            else drawOriginalWidgetPanel(courseOptionsBase,courseOptionsHighlight,localPV,towerArtworkOpen()?towerMenuAspect:.75f);
            return;
        }
        if(upgradesOpen()&&upgradeReady()){drawUpgradePanel(localPV);return;}
        if(utilityPanelReady&&renderedPanelContext==panelContext()&&!shopFrontendOpen()) {
            glDisable(GL_DEPTH_TEST);Mat4 size;size.m[5]=.75f;
            drawFrontendOverlay(panelTexture,localPV*panelPose*size);
            return;
        }
        glDisable(GL_DEPTH_TEST);
        panelMesh.translucent=((frontendOpen()||careerHubOpen())&&bool(frontScene))||(shopFrontendOpen()&&bool(frontShop));
        Mat4 panelSize;if(shopFrontendOpen()&&utilityPanelReady)panelSize.m[5]=.75f;
        draw(panelMesh,panelTexture,localPV*panelPose*panelSize);
        if((frontendOpen()&&menuPage==6&&frontScene&&frontRacerReady&&frontRacer&&
           frontRacer->pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision)||
           (garageOpen()&&frontGarageReady&&frontGarage)||
           (shopFrontendOpen()&&!frontShopDroids&&frontShopReady&&frontShopStats)) {
            const bool racerStats=frontendOpen()&&menuPage==6&&frontScene&&stationaryMenus;
            Mat4 statsPose=panelPose;Mat4 size;
            if(racerStats) {
                const auto view=menuCamera(frontScene->camera.current,1,comfortHologramView(frontScene->cameras[36]));
                statsPose=comfortHologramStatsPose(view,frontTrackingOrigin,
                    frontendProjectorPosition(frontScene->projector,4),frontScene->projector.presentationHeight,true);
                size.m[0]=size.m[5]=.30f;
            } else {
                // Undo the statistics texture's crop into the original 320x240
                // canvas, sharing the menu's depth and pixel scale.
                statsPose=panelPose*Mat4::translation({-.223125f,-.329375f,0});
                size.m[0]=size.m[5]=.8f;
            }
            drawFrontendOverlay(frontendStatsTexture,localPV*statsPose*size);
            if(shopFrontendOpen()&&frontShopStats&&frontShopStats->current!=frontShopStats->preview) {
                const auto savedEffect=panelMesh.effect;panelMesh.effect.part=0;panelMesh.effect.alpha=frontShopStatAlpha;
                panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
                drawFrontendOverlay(frontendDifferenceTexture,localPV*statsPose*size);
                panelMesh.effect=savedEffect;
            }
        }
        if(shopFrontendOpen()&&frontShopReady&&frontShop->dealSlide.visible()&&
           ((frontShopDroids&&frontDroidMoney)||(!frontShopDroids&&frontShopDeal))) {
            // Deal cards were cropped at 3.2 pixels per retail pixel. Restore
            // that mapping on the same canvas as the statistics and controls.
            Mat4 size;
            glUniform1f(panelSlideLocation,frontShop->dealSlide.textureShift());
            drawFrontendOverlay(frontendDealTexture,localPV*panelPose*Mat4::translation({.09296875f,.0962890625f,0})*size);
            glUniform1f(panelSlideLocation,0);
            if(utilityPanelReady) {Mat4 controls;controls.m[5]=.75f;
                drawFrontendOverlay(panelTexture,localPV*panelPose*controls);}
        }
    }
    void updateDashboard();
    void uploadText(const char *method, const std::string &text, int width, int height, GLuint texture);
    bool controllerVisualMesh(const GpuMesh &mesh) const {
        for (unsigned hand = 0; hand < 2; ++hand) {
            if (&mesh == &controllerModelMeshes[hand]) return true;
            const auto &annotations=controllerAnnotations[hand];
            if (&mesh==&annotations.surfaces || &mesh==&annotations.motion) return true;
        }
        return false;
    }
    void draw(const GpuMesh &m, GLuint texture, const Mat4 &matrix, const Mat4 &world = {},bool forceDepth=false,bool mirroredFaces=false) {
        fog.apply((weatherPart.meshes.empty()||&m!=&weatherPart.meshes[0]) && &m != &panelMesh && &m != &dashboardMesh && &m != &radarMesh && &m != &raceHudMesh && &m != &raceHudMapMesh && &m != &raceCountdownMesh && &m != &seatGripMesh &&
                  &m != &menuPointerMesh && !controllerVisualMesh(m));
        lighting.apply(m, world);
        if (m.textureMirror != lastTextureMirror) {
            glUniform2fv(textureMirrorLocation, 1, m.textureMirror.data());
            lastTextureMirror = m.textureMirror;
        }
        const auto &material = m.courseMaterial;
        if (material.mode != lastCourseMaterial.mode || material.cutout != lastCourseMaterial.cutout ||
            material.primitive != lastCourseMaterial.primitive ||
            material.primitiveAlpha != lastCourseMaterial.primitiveAlpha) {
            glUniform1i(courseModeLocation, material.mode);
            glUniform1i(courseCutoutLocation, material.cutout);
            glUniform3fv(coursePrimitiveLocation, 1, material.primitive.data());
            glUniform1f(courseAlphaLocation, material.primitiveAlpha);
            lastCourseMaterial = material;
        }
        if (m.textureOffset != lastSceneUV) {
            glUniform2f(sceneUVLocation, m.textureOffset[0], m.textureOffset[1]);
            lastSceneUV = m.textureOffset;
        }
        const int effect = m.effect.debris  ? (m.effect.debrisLit ? 4 : 5)
                           : m.effect.smoke ? 3
                           : m.effect.plume ? 2
                                            : int(m.effect.part >= 0);
        if (lastPodEffect != effect) {
            glUniform1i(effectLocation, effect);
            lastPodEffect = effect;
        }
        if (effect) {
            glUniform3f(effectColourLocation, m.effect.colour.x, m.effect.colour.y, m.effect.colour.z);
            glUniform1f(effectAlphaLocation, m.effect.alpha);
            glUniform2f(effectUVLocation, -float(m.effect.offset[0]) / m.effect.resolution[0],
                        -float(m.effect.offset[1]) / m.effect.resolution[1]);
        }
        const auto faces=mirroredFaces?((m.visibleFaces&1)<<1)|((m.visibleFaces&2)>>1):m.visibleFaces;
        if (faces != lastVisibleFaces) {
            if (faces == 3)
                glDisable(GL_CULL_FACE);
            else {
                glEnable(GL_CULL_FACE);
                glCullFace(faces == 1 ? GL_BACK : GL_FRONT);
            }
            lastVisibleFaces = faces;
        }
        if (!hasMatrix || std::memcmp(lastMatrix.m, matrix.m, sizeof(matrix.m))) {
            glUniformMatrix4fv(mvpLocation, 1, GL_FALSE, matrix.m);
            lastMatrix = matrix;
            hasMatrix = true;
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindVertexArray(m.vao);
        if (material.mode && !material.depthTest&&!forceDepth)
            glDisable(GL_DEPTH_TEST);
        if (material.mode && !material.depthWrite)
            glDepthMask(GL_FALSE);
        if (m.translucent) {
            glUniform1i(translucentLocation, 1);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(material.mode && material.depthWrite ? GL_TRUE : GL_FALSE);
        }
        glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
        if (m.translucent) {
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glUniform1i(translucentLocation, 0);
        }
        if (material.mode && !material.depthTest&&!forceDepth)
            glEnable(GL_DEPTH_TEST);
        if (material.mode && !material.depthWrite)
            glDepthMask(GL_TRUE);
    }
    void updateControllerModel(unsigned hand, const ControllerModelInput &input) {
        if (!gripModelsReady) return;
        animateControllerModel(controllerModels[hand], input, controllerModelVertices[hand]);
        glBindBuffer(GL_ARRAY_BUFFER, controllerModelMeshes[hand].vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, controllerModelVertices[hand].size() * sizeof(Vertex),
                        controllerModelVertices[hand].data());
    }
    ControllerLabels liveControllerLabels(unsigned hand, bool racing) const {
        if (racing) {
            auto labels = raceControllerLabels(hand,settings.steeringMode,settings.pilot==2);
            if (hand && !menu && gridIntroduction.active) labels[unsigned(ControllerButton::Primary)]="SKIP INTRO";
            return labels;
        }
        if (!menu) {
            if (hand) return {"TURN/HEIGHT","","PAUSE","FORWARD","FASTER","RECENTER"};
            return {"MOVE","","","BACKWARD","","PAUSE"};
        }
        const bool intro=vehicleIntroOpen()||tauntOpen();
        const char *activate=raceResults?"CONTINUE":intro?"SKIP":"SELECT";
        if (hand)
            return {raceResults||intro?"":"ADJUST",activate,intro?"SKIP":"BACK",activate,"","RECENTER"};
        const bool credits=titleOpen()&&!titleSettings;
        return {raceResults?"SCROLL":intro?"":"NAVIGATE","",
                credits?"CREDITS\nWITH GRIP":"",activate,credits?"CREDITS MOD":"",intro?"SKIP":"BACK"};
    }

    void updateControllerAimFrames(XrTime time) {
        constexpr auto required=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        for (unsigned hand=0;hand<2;++hand) {
            XrSpaceLocation relative{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace(handSpaces[hand],steeringSpaces[hand],time,&relative)) &&
                (relative.locationFlags&required)==required) {
                controllerAimInGrip[hand]=pose(relative.pose);
                // The steering axis passes through the held grip. Runtime aim
                // translation is irrelevant to the wrist's rotation plane.
                controllerAimInGrip[hand].m[12]=controllerAimInGrip[hand].m[13]=controllerAimInGrip[hand].m[14]=0;
                controllerAimKnown[hand]=true;
            }
        }
    }

    const char *boostedStartHint() const {
        if (settings.steeringMode == 6)
            return settings.leftHanded ? " laps. Press X just before GO: boosted start."
                                       : " laps. Press A just before GO: boosted start.";
        return settings.leftHanded ? " laps. LT + X just before GO: boosted start."
                                   : " laps. RT + A just before GO: boosted start.";
    }
    std::vector<uint8_t> controllerLabelMask(const ControllerLabels &labels) {
        const auto text=env->NewStringUTF(controllerLabelText(labels).c_str());
        const auto method=env->GetMethodID(activityClass,"drawControllerLabels","(Ljava/lang/String;I)[B");
        auto bytes=(jbyteArray)env->CallObjectMethod(app->activity->clazz,method,text,controller_visual_detail::legendTile);
        env->DeleteLocalRef(text);
        if (env->ExceptionCheck() || !bytes) {
            env->ExceptionClear();
            throw std::runtime_error("Controller label rendering failed");
        }
        std::vector<uint8_t> coverage(env->GetArrayLength(bytes));
        env->GetByteArrayRegion(bytes,0,jsize(coverage.size()),reinterpret_cast<jbyte*>(coverage.data()));
        env->DeleteLocalRef(bytes);
        return coverage;
    }

    void drawTouchController(unsigned hand, const Mat4 &pv, const Mat4 &controller,
                             bool racing, float scale=1, int highlight=-1) {
        if (!gripModelsReady) return;
        const Mat4 matrix=pv*controller*uniformScale(scale);
        glEnable(GL_DEPTH_TEST);
        const Mat4 aligned=matrix*gripAlignmentMatrices[hand];
        if (controllerModelMeshes[hand].lit) {
            // Soft room light separates the raised controls from the dark face.
            // The view axis is the clip-space w row; the sheen needs no per-pixel eye vector.
            const RenderLight light=controllerRoomLight();
            const Vec3 toEye=normalize(Vec3{pv.m[3],pv.m[7],pv.m[11]}*-1.f);
            const Vec3 middle=normalize(light.direction+toEye);
            lighting.set(light);
            glUniform1f(glossLocation,.16f);
            glUniform3f(glossHalfLocation,middle.x,middle.y,middle.z);
            draw(controllerModelMeshes[hand],controllerModelTextures[hand],aligned,
                 controller*uniformScale(scale)*gripAlignmentMatrices[hand],true);
            glUniform1f(glossLocation,0);
            lighting.set();
        } else draw(controllerModelMeshes[hand],controllerModelTextures[hand],aligned,{},true);
        auto &annotations=controllerAnnotations[hand];
        auto labels=liveControllerLabels(settings.mappedHand(hand),racing);
        if (settings.leftHanded)
            labels[unsigned(ControllerButton::Menu)]=liveControllerLabels(hand,racing)[unsigned(ControllerButton::Menu)];
        auto shape=racing ? steeringGuideShape(settings.mappedHand(hand),settings.steeringMode) : SteeringGuideShape::None;
        if ((shape==SteeringGuideShape::Roll || shape==SteeringGuideShape::Pitch) && !controllerAimKnown[hand])
            shape=SteeringGuideShape::None;
        if (!annotations.lettering || annotations.labels!=labels || annotations.highlight!=highlight) {
            if (annotations.coverage.empty() || annotations.labels!=labels)
                annotations.coverage=controllerLabelMask(labels);
            const auto text=controllerSurfaceText(annotations.coverage,highlight);
            if (annotations.lettering) {
                glBindTexture(GL_TEXTURE_2D,annotations.lettering);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,text.width,text.height,GL_RGBA,GL_UNSIGNED_BYTE,text.rgba.data());
                glGenerateMipmap(GL_TEXTURE_2D);
            } else {
                annotations.lettering=uploadTexture(text);
            }
            annotations.labels=labels;
            annotations.highlight=highlight;
        }
        // Exact same triangles, positions and transform as the opaque pass.
        // Only visible control surfaces receive the printed lettering.
        glDepthFunc(GL_EQUAL);
        draw(annotations.surfaces,annotations.lettering,aligned,{},true);
        glDepthFunc(GL_LESS);
        if (!annotations.motion.vao || annotations.shape!=shape) {
            destroy(annotations.motion);
            annotations.motion=upload(controllerMotionMesh(hand,shape));
            annotations.shape=shape;
        }
        const Mat4 motionFrame=controllerMotionFrame(hand,shape,controllerAimInGrip[hand],gripAlignmentMatrices[hand]);
        draw(annotations.motion,white,matrix*motionFrame,{},true);
    }
    void events();
    void frame();
    void startIntroduction(bool replay=true);
    bool startPlanetIntroduction();
    bool startMovieClip(bool first);
    void movieFrame(const XrFrameState &state);
    bool movieAudienceReady() const {
        return cinematicAudienceReady(userPresenceSupported,userPresenceKnown,userPresent);
    }

  public:
    explicit App(android_app *a) : app(a) {}
    void run() {
        app->activity->vm->AttachCurrentThread(&env, nullptr);
        activityClass = (jclass)env->NewGlobalRef(env->GetObjectClass(app->activity->clazz));
        nameKeyboard.show=[this](int request,const std::string &text,unsigned limit) {
            jstring value=env->NewStringUTF(text.c_str());
            env->CallVoidMethod(app->activity->clazz,env->GetMethodID(activityClass,"openNameKeyboard","(ILjava/lang/String;I)V"),
                jint(request),value,jint(limit));
            env->DeleteLocalRef(value);
            if(env->ExceptionCheck()){env->ExceptionClear();nameKeyboard.failed=true;}
        };
        nameKeyboard.read=[this]{return javaString("getNameKeyboard");};
        nameKeyboard.hide=[this] {
            env->CallVoidMethod(app->activity->clazz,env->GetMethodID(activityClass,"closeNameKeyboard","()V"));
            if(env->ExceptionCheck())env->ExceptionClear();
        };
        loadSettings();
        initXR();
        while (!app->destroyRequested && !quit) {
            int eventsOut;
            android_poll_source *source = nullptr;
            int timeout = running ? 0 : 100;
            while (ALooper_pollOnce(timeout, nullptr, &eventsOut, reinterpret_cast<void **>(&source)) >= 0) {
                if (source)
                    source->process(app, source);
                timeout = 0;
                if (app->destroyRequested)
                    break;
            }
            if (app->destroyRequested)
                break;
            events();
            if (running)
                frame();
        }
    }
    ~App() {
#if RQ_VIDEO_CAPTURE
        capture.stop();
#endif
        cinematic.stop();
        if (audio)
            audio->silence();
        if (display != EGL_NO_DISPLAY && context != EGL_NO_CONTEXT) {
            gpuTimer.shutdown();
            movieScreen.destroy();
            for(auto &part:frontParts)part.clear();
            frontCantinaReady=false;frontCantinaStaging=false;
            for(auto &part:frontRacerParts)part.clear();
            for(auto &part:frontGarageParts)part.clear();
            for(auto &part:frontUpgradeParts)part.clear();
            if(frontendUpgradeTexture)glDeleteTextures(1,&frontendUpgradeTexture);
            if(originalHubBase)glDeleteTextures(1,&originalHubBase);
            if(originalHubHighlight)glDeleteTextures(1,&originalHubHighlight);
            if(courseOptionsBase)glDeleteTextures(1,&courseOptionsBase);
            if(courseOptionsHighlight)glDeleteTextures(1,&courseOptionsHighlight);
            glDeleteTextures(GLsizei(coursePlanetPreviews.size()),coursePlanetPreviews.data());
            if(profileTexture)glDeleteTextures(1,&profileTexture);
            if(profileHighlightTexture)glDeleteTextures(1,&profileHighlightTexture);
            glDeleteTextures(8,titleTextures.data());glDeleteTextures(2,titleMarkTextures.data());
            if(titleControls)glDeleteTextures(1,&titleControls);
            if(titleControlsHighlight)glDeleteTextures(1,&titleControlsHighlight);
            if(titleDialogTexture)glDeleteTextures(1,&titleDialogTexture);
            clearResultsAssets();
            clearFinishAssets();
            clearCeremonyAssets();
            clearUnlockAssets();
            clearTauntAssets();
            clearVehicleIntroAssets();
            for(auto &part:frontShopParts)part.clear();
            frontShopPilotGpu.clear();
            discardStagedTrack();
            for (auto &part : podParts)
                part.clear();
            for(auto &part:podShadowParts)part.clear();
            podReflectionCockpit.clear();
            for (auto &mesh : cableMeshes)
                destroy(mesh);
            binderPart.clear();
            smokePart.clear();
            weatherPart.clear();
            scrapePart.clear();
            fireballPart.clear();
            for (auto &part : obstacleParts)
                part.clear();
            flamePart.clear();
            for (auto &part : plumeParts)
                part.clear();
            for (auto &pod : opponentParts)
                for (auto &part : pod)
                    part.clear();
            for(auto &pod:detailedOpponents)pod.clear();
            for (auto &m : meshes)
                destroy(m);
            destroy(panelMesh);
            destroy(menuPointerMesh);
            destroy(dashboardMesh);
            destroy(radarMesh);
            destroy(raceHudMesh);
            destroy(raceHudMapMesh);
            destroy(raceCountdownMesh);
            for (auto &model : controllerModelMeshes) destroy(model);
            glDeleteTextures(GLsizei(controllerModelTextures.size()), controllerModelTextures.data());
            for (auto &annotations : controllerAnnotations) {
                destroy(annotations.surfaces);
                destroy(annotations.motion);
                glDeleteTextures(1,&annotations.lettering);
            }
            destroy(seatGripMesh);
            for (auto &mesh : throttleLeverMeshes) destroy(mesh);
            for (auto &mesh : throttleConsoleMeshes) destroy(mesh);
            if (!textures.empty())
                glDeleteTextures(GLsizei(textures.size()), textures.data());
            glDeleteTextures(1, &panelTexture);
            glDeleteTextures(1, &frontendStatsTexture);
            glDeleteTextures(1, &frontendDifferenceTexture);
            glDeleteTextures(1, &frontendDealTexture);
            glDeleteTextures(1, &dashboardTexture);
            glDeleteTextures(1, &radarTexture);
            glDeleteTextures(1, &raceHudTexture);
            glDeleteTextures(1, &white);
            glDeleteProgram(shaderProgram);
            sunRenderer.clear();
            lightRenderer.clear();
            for (auto &e : eyes) {
                glDeleteFramebuffers(1, &e.fbo);
                glDeleteTextures(1, &e.depth);
                if (e.swap)
                    xrDestroySwapchain(e.swap);
            }
        }
        for (auto s : handSpaces)
            if (s)
                xrDestroySpace(s);
        for (auto s : steeringSpaces)
            if (s)
                xrDestroySpace(s);
        if (stageSpace)
            xrDestroySpace(stageSpace);
        if (viewSpace)
            xrDestroySpace(viewSpace);
        if (local)
            xrDestroySpace(local);
        if (session)
            xrDestroySession(session);
        if (actionSet)
            xrDestroyActionSet(actionSet);
        if (instance)
            xrDestroyInstance(instance);
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (surface != EGL_NO_SURFACE)
                eglDestroySurface(display, surface);
            if (context != EGL_NO_CONTEXT)
                eglDestroyContext(display, context);
            eglTerminate(display);
        }
        if (env) {
            if (activityClass)
                env->DeleteGlobalRef(activityClass);
            app->activity->vm->DetachCurrentThread();
        }
    }
};
void android_main(android_app *app) {
    try {
        App game(app);
        game.run();
    } catch (const std::exception &e) {
        __android_log_print(ANDROID_LOG_ERROR, "RacerQuest", "FATAL: %s", e.what());
        // Preserve the failure after Android rotates logcat; app-private only.
        if(app->activity&&app->activity->internalDataPath) {
            std::ofstream report(std::string(app->activity->internalDataPath)+"/last-native-error.txt");
            report<<e.what()<<'\n';
        }
        finishNativeActivityAfterFailure(app);
    }
}
void App::tryRuntimeGrips() {
    if(!runtimeGrips||!running||!gripModelsReady)return;
    try {
        PFN_xrEnumerateRenderModelPathsFB list{};
        PFN_xrGetRenderModelPropertiesFB get{};
        PFN_xrLoadRenderModelFB load{};
        proc("xrEnumerateRenderModelPathsFB",list);
        proc("xrGetRenderModelPropertiesFB",get);
        proc("xrLoadRenderModelFB",load);
        uint32_t count=0;
        XR(list(session,0,&count,nullptr));
        LOG("GRIP_RUNTIME paths=%u",count);
        if(!count||count>256)return;
        std::vector<XrRenderModelPathInfoFB> paths(count,{XR_TYPE_RENDER_MODEL_PATH_INFO_FB});
        XR(list(session,count,&count,paths.data()));
        for(unsigned hand=0;hand<2;hand++) try {
            XrPath path{};
            XR(xrStringToPath(instance,hand?"/model_fb/controller/right":"/model_fb/controller/left",&path));
            if(std::none_of(paths.begin(),paths.end(),[&](auto &p){return p.path==path;}))continue;
            XrRenderModelPropertiesFB props{XR_TYPE_RENDER_MODEL_PROPERTIES_FB};
            XrRenderModelCapabilitiesRequestFB caps{XR_TYPE_RENDER_MODEL_CAPABILITIES_REQUEST_FB};
            caps.flags=XR_RENDER_MODEL_SUPPORTS_GLTF_2_0_SUBSET_1_BIT_FB|XR_RENDER_MODEL_SUPPORTS_GLTF_2_0_SUBSET_2_BIT_FB;
            props.next=&caps;
            XR(get(session,path,&props));
            LOG("GRIP_RUNTIME hand=%u name=%.63s key=%llu",hand,props.modelName,(unsigned long long)props.modelKey);
            if(!props.modelKey||activeGripKeys[hand]==props.modelKey)continue;
            XrRenderModelLoadInfoFB info{XR_TYPE_RENDER_MODEL_LOAD_INFO_FB};info.modelKey=props.modelKey;
            XrRenderModelBufferFB buf{XR_TYPE_RENDER_MODEL_BUFFER_FB};
            if(load(session,&info,&buf)!=XR_SUCCESS||!buf.bufferCountOutput||buf.bufferCountOutput>16777216)continue;
            std::vector<uint8_t> bytes(buf.bufferCountOutput);
            buf.bufferCapacityInput=uint32_t(bytes.size());buf.buffer=bytes.data();
            if(load(session,&info,&buf)!=XR_SUCCESS||buf.bufferCountOutput!=bytes.size())continue;
            auto decoded=decodeRuntimeGrip(bytes);
            auto surface=controllerSurfaceMesh(decoded.model,hand,true);
            // Each interactive part must have a visible surface under its label.
            unsigned covered=0;
            constexpr unsigned controls=unsigned(ControllerButton::Count);
            for(size_t i=0;i<surface.indices.size();i+=3) {
                auto vertex=[&](int j) {
                    const auto& v=surface.vertices[surface.indices[i+j]];
                    return Vec3{v.u,v.v*controls,0};
                };
                const Vec3 a=vertex(0),b=vertex(1),c=vertex(2);
                for(unsigned k=0;k<controls;k++) {
                    const Vec3 p{.5f,k+.5f,0};
                    const float x=cross(b-a,p-a).z,y=cross(c-b,p-b).z,z=cross(a-c,p-c).z;
                    if(std::abs(x+y+z)>1.e-9f && ((x>=0&&y>=0&&z>=0)||(x<=0&&y<=0&&z<=0)))
                        covered|=1u<<k;
                }
            }
            LOG("GRIP_RUNTIME hand=%u label_centres=%x",hand,covered);
            if(surface.indices.empty())throw std::runtime_error("No controller action surfaces");
            auto vertices=decoded.model.mesh.vertices;
            auto shell=upload(decoded.model.mesh);
            auto lettering=upload(surface);
            glBindVertexArray(lettering.vao);
            glBindBuffer(GL_ARRAY_BUFFER,shell.vbo);
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void *)offsetof(Vertex,p));
            glBindVertexArray(0);
            auto texture=uploadTexture(decoded.texture);
            if(glGetError()!=GL_NO_ERROR||!shell.vao||!lettering.vao||!texture) {
                destroy(shell);destroy(lettering);glDeleteTextures(1,&texture);
                throw std::runtime_error("Controller GPU upload failed");
            }
            destroy(controllerAnnotations[hand].surfaces);
            destroy(controllerModelMeshes[hand]);
            glDeleteTextures(1,&controllerModelTextures[hand]);
            controllerModelMeshes[hand]=shell;
            controllerModelTextures[hand]=texture;
            controllerAnnotations[hand].surfaces=lettering;
            controllerModels[hand]=std::move(decoded.model);
            controllerModelVertices[hand]=std::move(vertices);
            gripAlignmentMatrices[hand]=decoded.alignment;
            activeGripKeys[hand]=props.modelKey;
            LOG("GRIP_RUNTIME ready hand=%u vertices=%zu labels=%zu texture=%dx%d",hand,
                controllerModelVertices[hand].size(),surface.indices.size(),decoded.texture.width,decoded.texture.height);
        } catch(const std::exception& error){LOG("GRIP_RUNTIME hand=%u fallback=%s",hand,error.what());}
    } catch(const std::exception& error){LOG("GRIP_RUNTIME fallback=%s",error.what());}
}
void App::initXR() {
    PFN_xrInitializeLoaderKHR initialize = nullptr;
    proc("xrInitializeLoaderKHR", initialize);
    XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
    loader.applicationVM = app->activity->vm;
    loader.applicationContext = app->activity->clazz;
    XR(initialize(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR *>(&loader)));
    uint32_t n = 0;
    XR(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr));
    std::vector<XrExtensionProperties> props(n, {XR_TYPE_EXTENSION_PROPERTIES});
    XR(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, props.data()));
    auto supported = [&](const char *ext) {
        return std::any_of(props.begin(), props.end(),
                           [&](const auto &p) { return std::strcmp(p.extensionName, ext) == 0; });
    };
    std::vector<const char *> extensions = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
                                            XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
    runtimeGrips=supported(XR_FB_RENDER_MODEL_EXTENSION_NAME);
    LOG("GRIP_RUNTIME extension=%d",int(runtimeGrips));
    if(runtimeGrips)extensions.push_back(XR_FB_RENDER_MODEL_EXTENSION_NAME);
    bool refresh = supported(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    if (refresh)
        extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    const bool performanceExtension=supported(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if(performanceExtension)extensions.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    const bool presenceExtension=supported(XR_EXT_USER_PRESENCE_EXTENSION_NAME);
    if(presenceExtension)extensions.push_back(XR_EXT_USER_PRESENCE_EXTENSION_NAME);
    XrInstanceCreateInfoAndroidKHR android{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    android.applicationVM = app->activity->vm;
    android.applicationActivity = app->activity->clazz;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    ci.next = &android;
    std::strcpy(ci.applicationInfo.applicationName, "RacerQuest Development");
    ci.applicationInfo.applicationVersion = 1;
    std::strcpy(ci.applicationInfo.engineName, "RacerQuest Native");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
    ci.enabledExtensionCount = uint32_t(extensions.size());
    ci.enabledExtensionNames = extensions.data();
    XR(xrCreateInstance(&ci, &instance));
    XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XR(xrGetSystem(instance, &systemInfo, &system));
    if(presenceExtension) {
        XrSystemUserPresencePropertiesEXT presence{XR_TYPE_SYSTEM_USER_PRESENCE_PROPERTIES_EXT};
        XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};properties.next=&presence;
        XR(xrGetSystemProperties(instance,system,&properties));
        userPresenceSupported=presence.supportsUserPresence;
    }
    userPresenceKnown=!userPresenceSupported;userPresent=!userPresenceSupported;
    LOG("USER_PRESENCE support=%d",int(userPresenceSupported));
    PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements;
    proc("xrGetOpenGLESGraphicsRequirementsKHR", requirements);
    XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    XR(requirements(instance, system, &req));
    initGL();
    XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    binding.display = display;
    binding.context = context;
    EGLint configId;
    eglQueryContext(display, context, EGL_CONFIG_ID, &configId);
    EGLint cfg[] = {EGL_CONFIG_ID, configId, EGL_NONE};
    EGLint configCount;
    eglChooseConfig(display, cfg, &binding.config, 1, &configCount);
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
    sci.next = &binding;
    sci.systemId = system;
    XR(xrCreateSession(instance, &sci, &session));
    XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space.poseInReferenceSpace.orientation.w = 1;
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    XR(xrCreateReferenceSpace(session, &space, &local));
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    auto stageResult=xrCreateReferenceSpace(session,&space,&stageSpace);
    if(stageResult!=XR_ERROR_REFERENCE_SPACE_UNSUPPORTED)XR(stageResult);
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    XR(xrCreateReferenceSpace(session, &space, &viewSpace));
    if (refresh) {
        proc("xrEnumerateDisplayRefreshRatesFB", enumerateRates);
        proc("xrRequestDisplayRefreshRateFB", requestRate);
        proc("xrGetDisplayRefreshRateFB", getRate);
        uint32_t count;
        XR(enumerateRates(session, 0, &count, nullptr));
        rates.resize(count);
        XR(enumerateRates(session, count, &count, rates.data()));
        rates.erase(std::remove_if(rates.begin(), rates.end(), [](float r) { return r < 72 || r > 120; }),
                    rates.end());
        std::sort(rates.begin(), rates.end());
    }
    if(performanceExtension)proc("xrPerfSettingsSetPerformanceLevelEXT",requestPerformance);
    LOG("PERFORMANCE_LEVEL extension=%d",int(performanceExtension));
    std::array<XrViewConfigurationView, 2> configs = {
        XrViewConfigurationView{XR_TYPE_VIEW_CONFIGURATION_VIEW},
        XrViewConfigurationView{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    uint32_t count;
    XR(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2,
                                         &count, configs.data()));
    if (count != 2)
        throw std::runtime_error("Stereo views required");
    uint32_t formatCount;
    XR(xrEnumerateSwapchainFormats(session, 0, &formatCount, nullptr));
    std::vector<int64_t> formats(formatCount);
    XR(xrEnumerateSwapchainFormats(session, formatCount, &formatCount, formats.data()));
    int64_t colorFormat = GL_RGBA8;
    if (std::find(formats.begin(), formats.end(), colorFormat) == formats.end())
        throw std::runtime_error("RGBA8 swapchain unavailable");
    for (int i = 0; i < 2; i++) {
        Eye &e = eyes[i];
        e.width = configs[i].recommendedImageRectWidth;
        e.height = configs[i].recommendedImageRectHeight;
        XrSwapchainCreateInfo si{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        si.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        si.format = colorFormat;
        si.sampleCount = 1;
        si.width = e.width;
        si.height = e.height;
        si.faceCount = 1;
        si.arraySize = 1;
        si.mipCount = 1;
        XR(xrCreateSwapchain(session, &si, &e.swap));
        uint32_t images;
        XR(xrEnumerateSwapchainImages(e.swap, 0, &images, nullptr));
        e.images.resize(images, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        XR(xrEnumerateSwapchainImages(e.swap, images, &images,
                                      reinterpret_cast<XrSwapchainImageBaseHeader *>(e.images.data())));
        glGenFramebuffers(1, &e.fbo);
        e.depth=createSunDepthTexture(e.width,e.height);
        LOG("Eye %d swapchain %dx%d", i, e.width, e.height);
    }
    initInput();
    LOG("OpenXR initialized; supported refresh rates:");
    for (float rate : rates)
        LOG("  %.1f Hz", rate);
}
void App::applyRefresh() {
    if (!requestRate || rates.empty())
        return;
    auto it = std::min_element(rates.begin(), rates.end(), [&](float a, float b) {
        return std::abs(a - settings.refresh) < std::abs(b - settings.refresh);
    });
    settings.refresh = *it;
    XrResult r = requestRate(session, settings.refresh);
    if (XR_FAILED(r))
        LOG("Refresh request rejected %d", r);
    if (getRate)
        getRate(session, &activeRate);
}
// The headset raises its clocks only after frames get heavier, which is too late
// for a starting pack full of contacts. Hold the higher range for a whole race,
// from the grid on, and let menus run cooler.
void App::applyPerformance() {
    if(!requestPerformance||!running)return;
    const int wanted=loaded&&driving?XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT:XR_PERF_SETTINGS_LEVEL_SUSTAINED_LOW_EXT;
    if(wanted==performanceLevel)return;
    performanceLevel=wanted;
    const auto level=XrPerfSettingsLevelEXT(wanted);
    const XrResult cpu=requestPerformance(session,XR_PERF_SETTINGS_DOMAIN_CPU_EXT,level);
    const XrResult gpu=requestPerformance(session,XR_PERF_SETTINGS_DOMAIN_GPU_EXT,level);
    LOG("PERFORMANCE_LEVEL level=%d cpu_result=%d gpu_result=%d",wanted,int(cpu),int(gpu));
}
void App::resetPosition() {
    endFreeRoam();
    forceFeedback.stopAll();
    forceFeedback.begin();
    forceSteering = forceSteeringRate = 0;
    raceTauntInput.suppress();
    performanceMinimumFPS=0;performanceWindows=performanceMisses=0;
    ++dashboardGeneration;
    radarPublished=false;radarAlpha=0;radarClock=0;radarRandom={0x44ff30};
    resetRaceHud();
    finishSnapshot.reset();finishConfirmRemaining=-1;finishConfirmFirst=finishConfirmActive=false;clearFinishAssets();
    unlockActive=unlockPresented=false;resultsUnlockedPilot=-1;clearUnlockAssets();
    ceremonyActive=false;clearCeremonyAssets();
    ++resultsSerial;resultsStandings=false;pendingResultsAction=0;requestedResultsDestination.reset();resultsPrize=0;
    clearResultsAssets();
    planetIntroPending=true;
    trackEvents.reset(track);
    obstacleEffects.reset();
    trackFire.reset();
    trackFireSounds = {};
    if (collision)
        collision->updateTransforms(track.animatedWorldTransforms);
    for (unsigned i = 0; i < meshes.size(); ++i) {
        const auto &source = track.meshes.at(i);
        if (source.transformNode >= 0 || source.referenceTransformNode >= 0)
            setAnimatedMeshTransform(meshes[i], source, track.animatedWorldTransforms);
    }
    podLights = {};
    courseRegions = {};
    courseEnvironment = {};
    weather.setup(weatherConfig);weatherRandom.state=0x2750250;weatherViewValid=false;
    if(!weatherPart.meshes.empty())weatherPart.meshes[0].count=0;
    podRenderLights = {};
    recordOutcome.clear();
    podMotion.initialized = false;
    podSteering = {};
    podSteeringPose = {};
    podExhaust = {};
    plumePose = {};
    for(size_t slot=0;slot<detailedOpponents.size();++slot) {
        auto &pod=detailedOpponents[slot];if(!pod.available)continue;
        pod.motion.initialized=false;pod.steering={};pod.steeringPose={};pod.exhaust={};pod.plumePose={};pod.exhaustTime=0;
        pod.exhaustRandom.state=0x2750250u+unsigned(slot)*0x10001u+pod.pilot;
        for(auto &part:pod.parts)for(auto &mesh:part.meshes)resetPodExhaustMaterial(mesh.effect);
    }
    if(raceField)raceField->resetFlames();
    if(practiceVehicle)practiceVehicle->resetFlames();
    damageSmoke = {};
    smokePool = {};
    fireball.reset();
    smokeParticles = {};
    if (!smokeAsset.meshes.empty())
        for (auto &side : smokeMaterials)
            for (auto &material : side)
                material = smokeAsset.meshes[0].effect;
    for (auto &part : plumeParts)
        for (auto &mesh : part.meshes)
            resetPodExhaustMaterial(mesh.effect);
    exhaustRandom = {};
    scrapeLightRandom = {};
    scrapeVisible = {};
    lastWallScrapeAnchor.fill({0, 0, -2000});
    scrapeSounds = {};
    scrapeTime = nextScrapeSound = 0;
    exhaustTime = 0;
    for (auto &part : podParts)
        for (auto &mesh : part.meshes)
            resetPodExhaustMaterial(mesh.effect);
    for(auto &mesh:podReflectionCockpit.meshes)resetPodExhaustMaterial(mesh.effect);
    binderIgnition = {};
    binderOrdinal = 0;
    gripAlignment.cancel();
    engineAudio = {};
    rivalDoppler.reset();
    audioRandom = {};
    raceAudioEvents = {};
    countdownSoundFlags = 0xf00;
    finishSpeechFlags = 0;
    gridIntroduction = {};
    if (raceVoices)
        raceVoices->reset();
    music = {};
    selectOriginalTrackMusic(music, courseAudio);
    if (driving)
        startOriginalPlanetIntro(music, courseAudio);
    if (audio)
        audio->publish({});
    raceResults = false;
    finishedFieldResults.reset();
    recoveryView = {};
    simulationTime = 0;
    tiltSteering.reset();
    tiltSteering.forgetThrottleRest();
    vehicle = fieldRacing && raceField ? raceField->localVehicle() : practiceVehicle.get();
    raceBlend = 1;
    if (driving && vehicle && collision && !track.spline.empty()) {
        const auto &start = track.spline.front();
        Vec3 direction = vrToGame(start.out - start.p);
        if (length(direction) < .01f)
            direction = vrToGame(track.spline[1].p - start.p);
        const float savedBestLap = careerSave
            ? careerSave->record(recordCourse(trackIndex), activeMirrored, false).seconds : 3599.99f;
        bool placed = fieldRacing ? raceField->reset(TrackQueries(*collision), savedBestLap)
                                  : vehicle->reset(TrackQueries(*collision), vrToGame(start.p), direction,
                                                   timedDriving, false, 1, false, {0, 0, 1}, savedBestLap,activeRaceOptions.laps);
        if (!placed) {
            driving = false;
            timedDriving = false;
            status = fieldRacing ? raceField->error() : "Could not place vehicle on this track";
            fieldRacing = false;
            vehicle = practiceVehicle.get();
        } else {
            if (fieldRacing)
                gridIntroduction.begin();
            bindRaceFlames(true);
            trackEvents.randomizeLapGates(track, fieldRacing ? raceField->raceRandom() : vehicle->raceRandom());
            // Match the retail skipped camera sweep, keeping the VR seat still.
            updateOriginalBinderIgnition(binderIgnition, 1000, 0, vehicle->motionState().speed.flags0,
                                         activePilot);
            if (fieldRacing) {
                const auto &order = raceField->spawnOrder().order;
                binderOrdinal =
                    int16_t(std::find(order.begin(), order.end(), raceField->localIndex()) - order.begin());
            }
            auto speech = [this](int pilot) -> PracticeVehicle::SpeechHandler {
                if (!raceVoices)
                    return {};
                return
                    [this, pilot](const std::array<int, 5> &candidates, OriginalRandom &random, Vec3 source) {
                        std::array<int, 16> playing;
                        playing.fill(-1);
                        if (audio)
                            playing = audio->activeSoundIds();
                        auto request = raceVoices->speak(pilot, candidates, random, source, playing);
                        if (request.sound >= 0)
                            LOG("PILOT_VOICE pilot=%d sound=%d", pilot, request.sound);
                        return request;
                    };
            };
            if (fieldRacing && raceField)
                for (size_t slot = 0; slot < raceField->size(); ++slot)
                    raceField->setSpeechHandler(slot, speech(int(raceField->roster()[slot].pilot)));
            else
                vehicle->setSpeechHandler(speech(activePilot));
            auto debris = [this](int slot, unsigned pilot) -> PracticeVehicle::FireballHandler {
                return [this, slot, pilot](int engine, Vec3 anchor, float scale, OriginalRandom &random) {
                    std::array<Vec3, 3> anchors{};
                    anchors.at(engine) = anchor;
                    if (fireball.spawn(slot, engine, anchors, {}, scale, random, fireballPalettes.at(pilot)))
                        for (size_t i = 0; i < fireballPart.meshes.size(); ++i) {
                            const auto material = fireball.materialForMesh(i);
                            auto &mesh = fireballPart.meshes[i];
                            mesh.texture = material.texture;
                            mesh.visibleFaces = material.visibleFaces;
                            mesh.effect = material.effect;
                            mesh.textureMirror = material.textureMirror;
                        }
                };
            };
            if (fieldRacing && raceField)
                for (size_t slot = 0; slot < raceField->size(); ++slot)
                    raceField->setFireballHandler(slot, debris(int(slot), raceField->roster()[slot].pilot));
            else
                vehicle->setFireballHandler(debris(0, unsigned(activePilot)));
            auto fire = [this](const RouteCursor &cursor, float speed, OriginalRandom &random) {
                trackFire.schedule(speed, random, [&](float offset) {
                    return routePoseAtOffset(track.route, cursor, offset).position;
                });
            };
            if (fieldRacing && raceField)
                for (size_t slot = 0; slot < raceField->size(); ++slot)
                    raceField->setTrackFireHandler(slot, fire);
            else
                vehicle->setTrackFireHandler(fire);
            followCamera.reset();
            previousDrivePosition = vehicle->position;
            previousDriveForward = vehicle->forward;
            previousDriveUp = vehicle->up;
            ride.reset(seatedViewPosition(podBodyPose(vehicle->position, vehicle->forward, vehicle->up),
                                          podOffsets, seatedEye, seatLift)
                           .y);
            updateDrivingView(1);
            recenterDriving = true;
            LOG("DRIVE_RESET position=%.2f,%.2f,%.2f field=%d", vehicle->position.x, vehicle->position.y,
                vehicle->position.z, int(fieldRacing));
            return;
        }
    }
    if (!track.spline.empty()) {
        position = track.spline.front().p;
        position.y += 1.0f;
        Vec3 d = track.spline[1].p - position;
        yaw = std::atan2(-d.x, -d.z);
    }
}
void App::updateDrivingView(float blend) {
    Vec3 facing = normalize(previousDriveForward * (1 - blend) + vehicle->forward * blend);
    Vec3 up = normalize(previousDriveUp * (1 - blend) + vehicle->up * blend);
    driveBody = podBodyPose(previousDrivePosition * (1 - blend) + vehicle->position * blend, facing, up);
    if (settings.rideSmoothingMode())
        driveBody = ride.apply(driveBody, podOffsets, seatedEye, blend, seatLift);
    position = seatedViewPosition(driveBody, podOffsets, seatedEye, seatLift);
    // The cockpit banks, but the view horizon remains level for comfort.
    yaw = std::atan2(-facing.x, facing.y);
    if (recoveryView.holdOldPose()) {
        driveBody = recoveryView.oldBody;
        position = recoveryView.oldPosition;
        yaw = recoveryView.oldYaw;
    }
}
void App::discardStagedTrack() {
    lightRenderer.discard();stagedLightArtwork.reset();stagedLightRules={};stagedLightSprites=false;
    stagedWeatherPart.clear();stagedWeatherAsset={};stagedWeatherConfig={};stagedWeatherRules={};
    sunRenderer.discard();stagedSunArtwork.reset();stagedCourseSuns.clear();stagedSunRules={};
    stagedFlamePart.clear();
    stagedFlames = {};
    for (auto &part : stagedObstacleParts)
        part.clear();
    stagedObstacleEffects = {};
    stagedPodMotion = {};
    stagedLocalEngineEmitter = {};
    stagedBinderAnchor = {};
    stagedBinderPart.clear();
    stagedBinder = {};
    stagedBinderPoses = {};
    stagedScrapePart.clear();
    stagedScrapeAsset = {};
    stagedSmokePart.clear();
    stagedSmokeAsset = {};
    stagedFireballPart.clear();
    stagedFireball = {};
    stagedFireballPalettes = {};
    for (auto &part : stagedPlumeParts)
        part.clear();
    for (auto &mesh : stagedCableMeshes)
        destroy(mesh);
    stagedPodCables = {};
    destroy(stagedDashboardMesh);
    stagedInstruments = {};
    stagedRadarArt.reset();stagedRadarRoute.reset();stagedRaceHudArt.reset();
    stagedVoiceAssets.reset();
    for (auto &part : stagedPodParts)
        part.clear();
    for(auto &part:stagedPodShadowParts)part.clear();
    stagedPodReflectionCockpit.clear();
    stagedPod = {};
    for (auto &pod : stagedOpponentParts)
        for (auto &part : pod)
            part.clear();
    stagedOpponentParts.clear();
    stagedOpponents.clear();
    for(auto &pod:stagedDetailedOpponents)pod.clear();
    stagedDetailedOpponents.clear();
    stagedRaceField.reset();
    for (auto &mesh : stagedMeshes)
        destroy(mesh);
    if (!stagedTextures.empty())
        glDeleteTextures(GLsizei(stagedTextures.size()), stagedTextures.data());
    stagedMeshes.clear();
    stagedTextures.clear();
    stagedTrack = Track{};
    stagedCollision.reset();
    stagedVehicle.reset();
    stagingTrack = false;
}
void App::captureFinishStatistics(unsigned place) {
    if(!vehicle||!vehicle->race().finished())return;
    const auto &race=vehicle->race();FinishSnapshot snapshot;
    snapshot.laps=race.score.lapTimes;snapshot.total=race.score.totalTime;snapshot.bestLap=race.bestLap;
    snapshot.lapCount=unsigned(race.lapCount);
    snapshot.place=place;snapshot.racers=fieldRacing&&raceField?unsigned(raceField->size()):1;
    if(careerSave) {
        snapshot.bestTotal=careerSave->record(recordCourse(trackIndex),activeMirrored,true).seconds;
        snapshot.bestLap=std::min(snapshot.bestLap,careerSave->record(recordCourse(trackIndex),activeMirrored,false).seconds);
    }
    finishSnapshot=snapshot;
}
void App::clearFinishAssets() {
    if(!finishTextTextures.empty())glDeleteTextures(GLsizei(finishTextTextures.size()),finishTextTextures.data());finishTextTextures.clear();
    for(auto &texture:finishTrophyTextures){if(texture)glDeleteTextures(1,&texture);texture=0;}
    finishAssets.reset();finishReady=false;finishUpload=0;finishElapsed=0;finishRevision.clear();finishError.clear();
}
void App::maybeLoadFinish(float dt) {
    try {
        if(finishJob.valid()&&finishJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            const bool current=finishOpen()&&finishJobSerial==resultsSerial&&finishRevision==gameRevision;
            try{auto result=finishJob.get();if(current){finishAssets=std::make_unique<FinishAssets>(std::move(result));lastPanel.clear();}}
            catch(...){if(current)throw;}
        }
        if(!finishOpen()||gameRevision.empty())return;
        if(finishRevision!=gameRevision&&!finishJob.valid())clearFinishAssets();
        if(!finishError.empty())return;
        if(!finishAssets&&!finishJob.valid()) {
            if(activeGameRevision!=gameRevision)throw std::runtime_error("Game data changed since this race");
            if(!finishSnapshot)captureFinishStatistics(finishedFieldResults?unsigned(finishedFieldResults->localPlace):1);
            if(!finishSnapshot)throw std::runtime_error("Finished race unavailable");
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            const auto snapshot=*finishSnapshot;finishJobSerial=resultsSerial;finishRevision=gameRevision;
            finishJob=std::async(std::launch::async,[directory,snapshot] {
                FinishAssets result;result.snapshot=snapshot;result.bestTotal=snapshot.bestTotal;
                const auto exe=directory+"/../../swep1rcr.exe";result.labels=readFrontendFinishLabels(exe);
                result.commands=frontendFinishStatistics(result.labels,snapshot.laps,snapshot.lapCount,snapshot.total,snapshot.bestLap,result.bestTotal,snapshot.place,snapshot.racers,0,false,result.random);
                result.panel=renderFrontendFinish(readFrontendFonts(exe),directory+"/out_spriteblock.bin",result.commands);return result;
            });return;
        }
        if(!finishAssets)return;
        if(!finishReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto count=unsigned(finishAssets->panel.layers.size());
            if(finishUpload<count)finishTextTextures.push_back(uploadTexture(finishAssets->panel.layers[finishUpload].texture,false));
            else if(finishUpload<count+3)finishTrophyTextures[finishUpload-count]=uploadTexture(finishAssets->panel.trophies[finishUpload-count],false);
            else {finishReady=true;lastPanel.clear();return;}
            ++finishUpload;return;
        }
        if(focused&&dt>0&&!placePanel&&!menuFade.busy()) {
            finishElapsed=std::min(60000.f,float(double(finishElapsed)+dt));auto &a=*finishAssets;const auto &s=a.snapshot;
            a.commands=frontendFinishStatistics(a.labels,s.laps,s.lapCount,s.total,s.bestLap,a.bestTotal,s.place,s.racers,finishElapsed,false,a.random);
        }
    }catch(const std::exception &e){finishError=e.what();finishReady=false;lastPanel.clear();LOG("FINISH_LOAD_FAILED %s",e.what());}
}
bool App::vehicleIntroValid() const {
    return vehicleIntroRequest&&careerSave&&!pendingCareerSave&&namedContextValid()&&
        vehicleIntroRequest->profileId==careerSelection.profileId&&vehicleIntroRequest->tournament==careerSelection.tournament&&
        vehicleIntroRequest->slot==careerSelection.slot&&vehicleIntroRequest->saveRevision==careerLoadRevision&&
        vehicleIntroRequest->mask==cantinaPilotMask()&&vehicleIntroRequest->assets==gameRevision;
}
void App::clearVehicleIntroAssets() {
    ++vehicleIntroGeneration;
    for(auto &part:vehicleIntroParts)part.clear();
    vehicleIntroScene.reset();vehicleIntroReady=false;vehicleIntroUpload=0;vehicleIntroRevision.clear();vehicleIntroError.clear();
}
void App::confirmCareerProfile() {
    if(!careerSave||!namedContextValid()||(namedCareer&&!careerSelection.profileId)||pendingCareerSave||gameRevision.empty()||vehicleIntroActive||
       (careerActive&&vehicle&&!vehicle->race().finished()))return;
    originalHubContext=careerSelection;originalHub=false;originalHubPanelReady=false;
    careerPilot=careerSave->profile(careerSelection.slot).pilot;
    profileEntrySelection=careerSelection;profileEntryAssets=gameRevision;profileEntryStage=ProfileEntryStage::Racer;profileRacerSaving=false;
    enterCareerPreview(true);clearVehicleIntroAssets();
    vehicleIntroRequest=VehicleIntroRequest{careerSelection.slot,careerLoadRevision,cantinaPilotMask(),gameRevision,careerSelection.profileId,careerSelection.tournament};
    vehicleIntroActive=true;pendingVehicleIntroAction=0;frontMenuSounds={};
    lastPanel.clear();renderedPanelContext=-1;
}
void App::finishVehicleIntro() {
    const bool valid=vehicleIntroValid();
    if(valid){confirmedCareerProfile=vehicleIntroRequest->slot;confirmedNamedProfile=vehicleIntroRequest->profileId;confirmedTournament=vehicleIntroRequest->tournament;confirmedCareerAssets=gameRevision;}
    vehicleIntroActive=false;pendingVehicleIntroAction=0;clearVehicleIntroAssets();vehicleIntroRequest.reset();
    if(!valid){leaveOriginalHubToSetup();return;}
    // The existing racer browser already owns the candidate and confirmation.
    // Keep physical head tracking, but teleport from the bar to the existing
    // menu viewpoint while advanceMenuFade holds the screen black.
    menuComfortView.valid=false;
    frontHubEntered=false;
    if(frontScene){frontScene->camera={};frontScene->camera.current=frontScene->cameras[36];frontScene->camera.camera=36;frontScene->transition=0;}
    frontMenuSounds={};lastPanel.clear();renderedPanelContext=-1;
}
void App::skipVehicleIntro() {
    if(!vehicleIntroOpen())return;
    if(menuFade.phase==FrontendSceneFade::Phase::Loading){finishVehicleIntro();return;}
    if(menuFade.busy())return;
    if(vehicleIntroScene){vehicleIntroScene->advance(0,true);vehicleIntroScene->sounds={};}
    pendingVehicleIntroAction=1;menuFade.begin();menuBeams={};
}
void App::maybeLoadVehicleIntro(float dt) {
    try {
        if(vehicleIntroJob.valid()&&vehicleIntroJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            const bool current=vehicleIntroOpen()&&vehicleIntroValid()&&vehicleIntroJobGeneration==vehicleIntroGeneration&&vehicleIntroRevision==gameRevision;
            try{auto result=vehicleIntroJob.get();if(current){vehicleIntroScene=std::make_unique<FrontendVehicleIntroScene>(std::move(result));lastPanel.clear();}}
            catch(...){if(current)throw;}
        }
        if(!vehicleIntroOpen())return;
        if(!vehicleIntroValid()) {
            finishVehicleIntro();menuFade={};pendingMenuAction.reset();return;
        }
        if(!vehicleIntroError.empty())return;
        if(!vehicleIntroScene&&!vehicleIntroJob.valid()) {
            const auto directory=frontScene?frontScene->assetDirectory:javaString("getGamePath");if(directory.empty())return;
            const auto executable=frontScene?frontScene->assetExecutable:directory+"/../../swep1rcr.exe";
            vehicleIntroRevision=gameRevision;vehicleIntroJobGeneration=vehicleIntroGeneration;
            const auto request=*vehicleIntroRequest;
            vehicleIntroJob=std::async(std::launch::async,[directory,executable,request]{return loadFrontendVehicleIntro(directory,executable,request.tournament,request.mask,request.slot);});return;
        }
        if(!vehicleIntroScene)return;
        if(!vehicleIntroReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(vehicleIntroUpload==vehicleIntroParts.size()){vehicleIntroReady=true;lastPanel.clear();break;}
                if(!vehicleIntroParts[vehicleIntroUpload].uploadNext(vehicleIntroScene->part(vehicleIntroUpload)))++vehicleIntroUpload;
            }while(std::chrono::steady_clock::now()<until);return;
        }
        vehicleIntroScene->sounds={};
        if(focused&&dt>0&&!placeFront&&!menuFade.busy()) {
            vehicleIntroScene->advance(dt);
            if(vehicleIntroScene->timeline.done)skipVehicleIntro();
        }
    }catch(const std::exception &e){vehicleIntroError=e.what();vehicleIntroReady=false;lastPanel.clear();LOG("VEHICLE_INTRO_LOAD_FAILED %s",e.what());}
}
void App::clearTauntAssets() {
    ++tauntGeneration;
    for(auto &part:tauntParts)part.clear();
    for(auto &texture:tauntCaptionTextures){if(texture)glDeleteTextures(1,&texture);texture=0;}
    tauntScene.reset();tauntReady=false;tauntUpload=0;tauntRevision.clear();tauntError.clear();
}
void App::skipTaunt() {
    if(!tauntOpen())return;
    if(menuFade.phase==FrontendSceneFade::Phase::Loading) {
        // The view is already black. Do not wait for loading before allowing B.
        tauntActive=false;pendingTauntAction=0;clearTauntAssets();lastPanel.clear();renderedPanelContext=-1;return;
    }
    if(menuFade.busy())return;
    if(tauntScene){tauntScene->advance(0,true);tauntScene->frame.sounds={};}
    pendingTauntAction=2;menuFade.begin();menuBeams={};
}
void App::maybeLoadTaunt(float dt) {
    try {
        if(tauntJob.valid()&&tauntJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            const bool current=tauntOpen()&&careerLaunch&&tauntJobGeneration==tauntGeneration&&tauntRevision==gameRevision;
            try {auto result=tauntJob.get();if(current){tauntScene=std::make_unique<FrontendTauntScene>(std::move(result));lastPanel.clear();}}
            catch(...){if(current)throw;}
        }
        if(!tauntOpen()||!careerLaunch||gameRevision.empty())return;
        if(!tauntError.empty())return;
        if(!tauntScene&&!tauntJob.valid()) {
            if(!preparedCareerRace())throw std::runtime_error("Prepared race changed");
            const auto directory=frontScene?frontScene->assetDirectory:javaString("getGamePath");if(directory.empty())return;
            const auto executable=frontScene?frontScene->assetExecutable:directory+"/../../swep1rcr.exe";
            tauntRevision=gameRevision;tauntJobGeneration=tauntGeneration;
            const auto local=tauntLocal,rival=tauntRival;
            tauntJob=std::async(std::launch::async,[directory,executable,local,rival]{return loadFrontendTaunt(directory,executable,local,rival);});return;
        }
        if(!tauntScene)return;
        if(!tauntReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(tauntUpload<21) {if(!tauntParts[tauntUpload].uploadNext(tauntScene->part(tauntUpload)))++tauntUpload;}
                else if(tauntUpload<23){const auto i=tauntUpload-21;tauntCaptionTextures[i]=uploadTexture(tauntScene->captions[i].texture,false);++tauntUpload;}
                else {tauntReady=true;lastPanel.clear();break;}
            }while(std::chrono::steady_clock::now()<until);return;
        }
        tauntScene->frame={};
        if(focused&&dt>0&&!placeFront&&!menuFade.busy()) {
            tauntScene->advance(dt);
            if(tauntScene->timeline.done)skipTaunt();
        }
    }catch(const std::exception &e){tauntError=e.what();tauntReady=false;lastPanel.clear();LOG("TAUNT_LOAD_FAILED %s",e.what());}
}
void App::clearUnlockAssets() {
    for(auto &part:unlockParts)part.clear();
    unlockScene.reset();unlockReady=unlockSoundPlayed=false;unlockUpload=0;unlockRevision.clear();unlockError.clear();
}
void App::maybeLoadUnlock(float dt) {
    try {
        if(unlockJob.valid()&&unlockJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            const bool current=unlockOpen()&&unlockJobSerial==resultsSerial&&unlockRevision==gameRevision;
            try {
                auto result=unlockJob.get();
                if(current){unlockScene=std::make_unique<FrontendUnlockScene>(std::move(result));lastPanel.clear();}
            }catch(...){if(current)throw;}
        }
        if(!unlockOpen()||gameRevision.empty())return;
        if(unlockRevision!=gameRevision&&!unlockJob.valid())clearUnlockAssets();
        if(!unlockError.empty())return;
        if(!unlockScene&&!unlockJob.valid()) {
            if(activeGameRevision!=gameRevision)throw std::runtime_error("Game data changed since this race");
            if(resultsUnlockedPilot<0||resultsUnlockedPilot>=23)throw std::runtime_error("Unlocked racer unavailable");
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            const auto pilot=unsigned(resultsUnlockedPilot);const auto random=unlockRandom;
            unlockRevision=gameRevision;unlockJobSerial=resultsSerial;
            unlockJob=std::async(std::launch::async,[directory,pilot,random]{
                return loadFrontendUnlock(directory,directory+"/../../swep1rcr.exe",pilot,random[0],random[1]);
            });return;
        }
        if(!unlockScene)return;
        if(!unlockReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(unlockUpload==unlockParts.size()){unlockReady=true;lastPanel.clear();break;}
                if(!unlockParts[unlockUpload].uploadNext(unlockScene->part(unlockUpload)))++unlockUpload;
            }while(std::chrono::steady_clock::now()<until);return;
        }
        if(focused&&dt>0&&!placeFront&&!menuFade.busy()) {
            unlockScene->advance(dt);
            if(unlockScene->timeline.done&&!pendingResultsAction){pendingResultsAction=1;pendingResultsSerial=resultsSerial;menuFade.begin();}
        }
    }catch(const std::exception &e){unlockError=e.what();unlockReady=false;lastPanel.clear();LOG("UNLOCK_LOAD_FAILED %s",e.what());}
}
void App::clearCeremonyAssets() {
    for(auto &part:ceremonyParts)part.clear();
    ceremonyScene.reset();ceremonyReady=false;ceremonyUpload=0;ceremonyRevision.clear();ceremonyError.clear();ceremonySpeech={};
}
void App::maybeLoadCeremony(float dt) {
    try {
        if(ceremonyJob.valid()&&ceremonyJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            const bool current=ceremonyOpen()&&ceremonyJobSerial==resultsSerial&&ceremonyRevision==gameRevision;
            try {
                auto result=ceremonyJob.get();
                if(current){ceremonyScene=std::make_unique<FrontendCeremonyScene>(std::move(result));lastPanel.clear();}
            }catch(...){if(current)throw;}
        }
        if(!ceremonyOpen()||gameRevision.empty())return;
        if(ceremonyRevision!=gameRevision&&!ceremonyJob.valid())clearCeremonyAssets();
        if(!ceremonyError.empty())return;
        if(!ceremonyScene&&!ceremonyJob.valid()) {
            if(activeGameRevision!=gameRevision)throw std::runtime_error("Game data changed since this race");
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            const auto winners=ceremonyWinners,roster=ceremonyRoster;const auto random=ceremonyRandom;
            ceremonyRevision=gameRevision;ceremonyJobSerial=resultsSerial;
            ceremonyJob=std::async(std::launch::async,[directory,winners,roster,random] {
                return loadFrontendCeremony(directory,directory+"/../../swep1rcr.exe",winners,roster,random);
            });return;
        }
        if(!ceremonyScene)return;
        if(!ceremonyReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(ceremonyUpload==ceremonyParts.size()){ceremonyReady=true;lastPanel.clear();break;}
                if(!ceremonyParts[ceremonyUpload].uploadNext(ceremonyScene->parts[ceremonyUpload]))++ceremonyUpload;
            }while(std::chrono::steady_clock::now()<until);
            return;
        }
        if(focused&&dt>0&&!placeFront&&!menuFade.busy()) {
            ceremonyScene->advance(dt);
            if(ceremonyScene->timeline.done&&!pendingResultsAction) {
                pendingResultsAction=2;pendingResultsSerial=resultsSerial;menuFade.begin();
            }
        }
    }catch(const std::exception &e){ceremonyError=e.what();ceremonyReady=false;lastPanel.clear();LOG("CEREMONY_LOAD_FAILED %s",e.what());}
}
void App::clearResultsAssets() {
    if(resultsBase)glDeleteTextures(1,&resultsBase);resultsBase=0;
    if(!resultsRows.empty())glDeleteTextures(GLsizei(resultsRows.size()),resultsRows.data());resultsRows.clear();
    for(auto &id:resultsBars){if(id)glDeleteTextures(1,&id);id=0;}
    resultsAssets.reset();resultsReady=false;resultsUpload=0;resultsAssetRevision.clear();resultsError.clear();
}
void App::maybeLoadResults(float dt) {
    try {
        if(resultsJob.valid()&&resultsJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            auto ready=resultsJob.get();
            if(standingsOpen()&&resultsJobSerial==resultsSerial&&resultsAssetRevision==gameRevision) {
                resultsAssets=std::make_unique<ResultsAssets>(std::move(ready));
                resultsScroll.reset(unsigned(resultsAssets->pilots.size()),resultsAssets->localPlace);resultsScrollbar={};lastPanel.clear();
            }
        }
        if(!standingsOpen()||gameRevision.empty())return;
        if(resultsAssetRevision!=gameRevision&&!resultsJob.valid())clearResultsAssets();
        if(!resultsError.empty())return;
        if(!resultsAssets&&!resultsJob.valid()) {
            if(activeGameRevision!=gameRevision)throw std::runtime_error("Game data changed since this race");
            std::vector<FrontendResultEntry> entries;int localPlace=1;
            if(fieldRacing) {
                if(!finishedFieldResults||!raceField)throw std::runtime_error("Finished race unavailable");
                localPlace=finishedFieldResults->localPlace;
                for(const auto &row:finishedFieldResults->rows) {
                    const auto pilot=raceField->roster().at(row.source).pilot;
                    entries.push_back({pilot,row.position,row.score.totalTime});
                }
            } else {
                if(!vehicle||!vehicle->race().finished())throw std::runtime_error("Finished time trial unavailable");
                entries.push_back({unsigned(activePilot),1,vehicle->race().score.totalTime});
            }
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            const std::string name=careerActive&&careerRun?careerRun->profile().name:careerSave?careerSave->profile(careerSelection.slot).name:"Quest pilot";
            std::array<unsigned,3> originalRoster{};
            if(fieldRacing&&raceField)for(unsigned i=0;i<3&&i<raceField->size();++i)originalRoster[i]=raceField->roster()[i].pilot;
            const int prize=resultsPrize;resultsJobSerial=resultsSerial;resultsAssetRevision=gameRevision;
            resultsJob=std::async(std::launch::async,[directory,entries,localPlace,name,prize,originalRoster] {
                ResultsAssets result;result.localPlace=localPlace;
                result.originalRoster=originalRoster;
                result.artwork=loadFrontendResultsArtwork(directory,directory+"/../../swep1rcr.exe");
                result.panel=renderFrontendResults(readFrontendFonts(directory+"/../../swep1rcr.exe"),result.artwork,entries,localPlace,name,prize);
                for(const auto &entry:entries)result.pilots.push_back(entry.pilot);return result;
            });return;
        }
        if(resultsReady&&focused&&!placeFront&&!menuFade.busy()&&resultsFanfare>0) {
            resultsFanfare-=dt;if(resultsFanfare<=0)frontMenuSounds.emit({182,7,.25f,1,false});
        }
        if(!resultsAssets||resultsReady||stagingTrack||trackJob.valid())return;
        // A single cached texture per frame: never upload the entire roster at once.
        const auto count=unsigned(resultsAssets->panel.rows.size());
        if(resultsUpload==0)resultsBase=uploadTexture(resultsAssets->panel.base,false);
        else if(resultsUpload<=count)resultsRows.push_back(uploadTexture(resultsAssets->panel.rows[resultsUpload-1],false));
        else if(resultsUpload<=count+4)resultsBars[resultsUpload-count-1]=uploadTexture(resultsAssets->artwork.scrollbar[resultsUpload-count-1],false);
        else {resultsReady=true;lastPanel.clear();return;}
        ++resultsUpload;
    } catch(const std::exception &e){resultsError=e.what();resultsReady=false;lastPanel.clear();LOG("RESULTS_LOAD_FAILED %s",e.what());}
}
void App::activateResults() {
    if(!raceResults||menuFade.busy())return;
    if(finishOpen()&&!finishError.empty()) {if(!finishJob.valid())clearFinishAssets();return;}
    if(unlockOpen()) {
        if(!unlockError.empty()) {if(!unlockJob.valid())clearUnlockAssets();return;}
        if(!unlockViewReady())return;
        unlockScene->advance(0,true);pendingResultsAction=1;pendingResultsSerial=resultsSerial;menuFade.begin();return;
    }
    if(ceremonyOpen()) {
        if(!ceremonyError.empty()&&!ceremonyJob.valid())clearCeremonyAssets();
        return;
    }
    if(standingsOpen()) {
        if(!resultsError.empty()||!frontError.empty()) {
            if(!resultsJob.valid())clearResultsAssets();
            if(!frontError.empty()&&!frontJob.valid()){frontError.clear();frontRevision.clear();}return;
        }
        if(!standingsReady())return;
        if(pendingCareerSave){if(!careerWrite.valid())saveCareer();return;}
        const unsigned track=careerActive&&careerRun?careerRun->raceSelection().track:0;
        requestedResultsDestination=frontendResultsDestination(careerActive,track,unsigned(resultsAssets->localPlace),true,false);
        if(*requestedResultsDestination==FrontendResultsDestination::CircuitCeremony) {
            if(!careerRun||resultsAssets->pilots.size()<3)return;
            std::copy_n(resultsAssets->pilots.begin(),3,ceremonyWinners.begin());ceremonyRoster=resultsAssets->originalRoster;
            ceremonyCircuit=careerRun->raceSelection().circuit;
            for(auto &value:ceremonyRandom)value=raceField?raceField->raceRandom().next():frontScene->random.next();
            pendingResultsAction=4;
        }else pendingResultsAction=2;
    } else {
        if(pendingCareerSave){if(!careerWrite.valid())saveCareer();return;}
        finishConfirmRemaining=.5f;finishConfirmFirst=finishConfirmActive=true;
        pendingResultsAction=1;
    }
    pendingResultsSerial=resultsSerial;menuFade.begin();frontMenuSounds.emit(originalMenuSound(84));
}
void App::commitResultsAction() {
    const int action=pendingResultsAction;pendingResultsAction=0;
    if(!raceResults||pendingResultsSerial!=resultsSerial)return;
    if(action==1) {
        if(resultsUnlockedPilot>=0&&!unlockPresented) {
            if(pendingCareerSave)return;
            unlockPresented=true;clearUnlockAssets();unlockActive=true;resultsStandings=false;placeFront=true;
            auto &random=raceField?raceField->raceRandom():audioRandom;
            for(auto &value:unlockRandom)value=random.next();
            careerPage=shopPage=recordsPage=namePage=false;lastPanel.clear();return;
        }
        unlockActive=false;clearUnlockAssets();
        resultsStandings=true;resultsHeld=0;resultsFanfare=2;frontCourse=trackIndex;frontHubEntered=false;placeFront=true;
        careerPage=shopPage=recordsPage=namePage=false;lastPanel.clear();
    }else if(action==4) {
        clearCeremonyAssets();ceremonyActive=true;placeFront=true;lastPanel.clear();
    }else if(action==5) {
        ceremonyActive=false;clearCeremonyAssets();requestedResultsDestination.reset();placeFront=true;frontHubEntered=false;lastPanel.clear();
    }else if(action==3) {
        resultsStandings=false;requestedResultsDestination.reset();lastPanel.clear();
    }else if(action==2) {
        if(pendingCareerSave)return;
        ceremonyActive=false;clearCeremonyAssets();resultsStandings=raceResults=false;requestedResultsDestination.reset();
        openPlanetsAfterRace();
        lastPanel.clear();
    }
}
void App::maybeLoadCantinaActors() {
    const auto mask=cantinaPilotMask();const unsigned profileSlot=careerSelection.slot;
    if(!cantinaActorsMatch()){frontCantinaReady=false;frontScene->actorsPresented=false;}
    if(frontCantinaJob.valid()) {
        if(frontCantinaJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try {
            auto result=frontCantinaJob.get();
            if(result.pilotMask==mask&&result.profileSlot==profileSlot&&frontCantinaJobRevision==gameRevision&&frontCantinaJobIdentity==careerSelection.profileId) {
                static_cast<FrontendCantinaActors&>(*frontScene)=std::move(result);
                frontCantinaIdentity=frontCantinaJobIdentity;
                frontScene->actorsPresented=false;frontCantinaReady=false;frontCantinaStaging=true;frontCantinaUpload=36;
                for(unsigned i=36;i<40;++i)frontParts[i].clear();
            }
        }catch(const std::exception &e) {
            if(frontCantinaJobMask==mask&&frontCantinaJobSlot==profileSlot&&frontCantinaJobRevision==gameRevision&&frontCantinaJobIdentity==careerSelection.profileId)throw;
            LOG("CANTINA_OBSOLETE_FAILURE %s",e.what());
        }
    }
    if(!cantinaActorsMatch()) {
        const auto directory=frontScene->assetDirectory,executable=frontScene->assetExecutable;
        if(directory.empty()||executable.empty())return;
        frontCantinaJobRevision=gameRevision;frontCantinaJobMask=mask;frontCantinaJobSlot=profileSlot;frontCantinaJobIdentity=careerSelection.profileId;
        const auto seed=frontScene->random.state;
        frontCantinaJob=std::async(std::launch::async,[directory,executable,mask,profileSlot,seed] {
            return loadFrontendCantinaActors(directory,executable,mask,profileSlot,seed);
        });return;
    }
    if(frontCantinaStaging) {
        if(stagingTrack||trackJob.valid())return;
        const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
        do {
            if(frontCantinaUpload==40){frontCantinaStaging=false;break;}
            if(!frontParts[frontCantinaUpload].uploadNext(frontScene->part(frontCantinaUpload)))++frontCantinaUpload;
        }while(std::chrono::steady_clock::now()<until);
    }
    frontCantinaReady=!frontCantinaStaging;frontScene->actorsPresented=frontCantinaReady;
}
void App::maybeLoadFrontend(float dt) {
    profileCaretPhase=namePage&&(creatingNamedProfile||profileEntrySelection)?std::fmod(profileCaretPhase+dt,.5f):0;
    profileFocusPhase=(profileMenuOpen()||titleOpen())?std::fmod(profileFocusPhase+dt,1.f):0;
    if(profileMenuOpen()||titleOpen()||racerSelectionArtworkOpen()||
            (courseOptionsArtworkOpen()&&frontendCoursePreviewVisible(frontDetails)))
        originalWidgetShimmerAlpha=frontendWidgetShimmerAlpha(originalWidgetShimmerRandom.next());
    if(profileEntrySelection&&!vehicleIntroOpen()&&!profileEntryValid()) {
        clearProfileEntry();leaveOriginalHubToSetup();menuFade={};pendingMenuAction.reset();
    }
    maybeLoadProfileMenu();
    if(titleOpen()){maybeLoadTitle(dt);return;}
    if(profileMenuOpen())return;
    if(pcImportOpen()){maybeLoadPcImport();return;}
    maybeLoadVehicleIntro(dt);
    if(vehicleIntroOpen())return;
    maybeLoadTaunt(dt);
    if(tauntOpen())return;
    maybeLoadFinish(dt);
    if(finishOpen())return;
    maybeLoadUnlock(dt);
    if(unlockOpen())return;
    maybeLoadCeremony(dt);
    if(ceremonyOpen())return;
    maybeLoadResults(dt);
    if(originalHubOpen()||courseOptionsArtworkOpen()||racerSelectionArtworkOpen())
        originalHubPhase=std::fmod(originalHubPhase+dt,1.f);
    if(!careerHubOpen()&&!standingsOpen())frontHubEntered=false;
    if(shopSceneOpen()){maybeLoadFrontendShop(dt);return;}
    frontShopEntered=false;
    if(frontShop&&frontShopReady&&frontShop->hasDepartingDroids())frontShop->advance(dt);
    if((!frontendOpen()&&!careerHubOpen()&&!standingsOpen())||gameRevision.empty())return;
    if(!frontError.empty()&&frontRevision==gameRevision&&!frontJob.valid())return;
    try {
        if(frontJob.valid()) {
            if(frontJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            std::optional<FrontendCourseScene> result;
            try {result=frontJob.get();}
            catch(const std::exception &e) {
                if(frontRevision==gameRevision&&frontJobIdentity==careerSelection.profileId)throw;
                LOG("FRONTEND_OBSOLETE_FAILURE %s",e.what());
            }
            if(result&&frontRevision==gameRevision&&frontJobIdentity==careerSelection.profileId) {
                frontScene=std::make_unique<FrontendCourseScene>(std::move(*result));frontCantinaIdentity=frontJobIdentity;lastPanel.clear();
            }
            else frontRevision.clear();
        }
        if(frontRevision!=gameRevision) {
            glDeleteTextures(GLsizei(coursePlanetPreviews.size()),coursePlanetPreviews.data());coursePlanetPreviews={};
            frontScene.reset();frontReady=false;frontUpload=0;frontError.clear();
            for(auto &part:frontParts)part.clear();
            frontCantinaReady=false;frontCantinaStaging=false;
        }
        if(!frontScene) {
            if(!frontError.empty())return;
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            frontRevision=gameRevision;
            frontJobIdentity=careerSelection.profileId;
            const auto mask=cantinaPilotMask();const auto profileSlot=careerSelection.slot;
            frontJob=std::async(std::launch::async,[directory,mask,profileSlot] {
                return loadFrontendCourseScene(directory,directory+"/../../swep1rcr.exe",mask,profileSlot);
            });
            return;
        }
        if(!frontReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(frontUpload==frontParts.size()) {frontReady=true;break;}
                if(!frontParts[frontUpload].uploadNext(frontScene->part(frontUpload)))++frontUpload;
            } while(std::chrono::steady_clock::now()<until);
            if(!frontReady)return;
        }
        if(garageSceneOpen()){maybeLoadFrontendGarage(placeFront?0:dt);if(upgradesOpen())maybeLoadUpgrades(placeFront?0:dt);return;}
        maybeLoadCantinaActors();
        const bool hub=careerHubOpen()||standingsOpen();
        if(hub&&!frontHubEntered) {
            frontHubEntered=true;placeFront=true;frontScene->camera={};
            frontScene->camera.current=frontScene->cameras[36];frontScene->camera.camera=36;
            frontScene->transition=0;lastPanel.clear();
        }
        frontScene->hub=hub;frontScene->select(unsigned(frontCourse));frontScene->details=!hub&&frontDetails;
        frontScene->projector.input.primary=!hub;
        frontScene->projector.input.secondary=!hub&&menuPage==6;
        if(!placeFront)frontScene->advance(dt);
        if(!hub&&menuPage==6)maybeLoadFrontendRacer(placeFront?0:dt);
        frontMapAlpha=frontendTrackPreviewAlpha(frontScene->random.next())/255.f;
        const auto &source=frontScene->projector.geometry.meshes;
        for(unsigned i=0;i<source.size();++i) {
            frontParts[1].meshes[i].courseMaterial=source[i].courseMaterial;
            frontParts[1].meshes[i].textureOffset=source[i].textureOffset;
        }
    } catch(const std::exception &e) {
        frontError=e.what();frontReady=false;LOG("FRONTEND_LOAD_FAILED %s",e.what());
    }
}
void App::maybeLoadFrontendShop(float dt) {
    if(gameRevision.empty())return;
    const bool entering=!frontShopEntered;
    if(entering){frontShopEntered=true;placeFront=true;lastPanel.clear();}
    try {
        if(frontShopJob.valid()) {
            if(frontShopJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto result=frontShopJob.get();
            if(frontShopRevision==gameRevision){frontShop=std::make_unique<FrontendShopScene>(std::move(result));frontShopCareerSlot=UINT64_MAX;lastPanel.clear();}
        }
        if(frontShopRevision!=gameRevision) {
            frontShop.reset();frontShopReady=false;frontShopUpload=0;frontShopError.clear();
            for(auto &part:frontShopParts)part.clear();
        }
        if(!frontShop) {
            if(!frontShopError.empty())return;
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            frontShopRevision=gameRevision;
            frontShopJob=std::async(std::launch::async,[directory]{return loadFrontendShopScene(directory,directory+"/../../swep1rcr.exe");});return;
        }
        if(!frontShopReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(frontShopUpload==frontShopParts.size()){frontShopReady=true;lastPanel.clear();break;}
                if(!frontShopParts[frontShopUpload].uploadNext(frontShop->parts[frontShopUpload]))++frontShopUpload;
            }while(std::chrono::steady_clock::now()<until);
        }
        if(frontShopReady) {
            frontShop->wattoPilot=careerSave?careerSave->profile(careerSelection.slot).pilot:0;
            frontShop->wattoSpeech=[this](const auto &lines,auto &random) {
                if(shopSceneOpen()&&focused)frontMenuSounds.append(shopVoices.ambient(lines,random,audio?audio->activeSoundIds():std::array<int,16>{}));
            };
            if(frontShopCareerSlot!=careerShopKey()) {
                if(frontShopCareerSlot!=UINT64_MAX)frontShop->resetDroids();
                frontShopCareerSlot=careerShopKey();
            }
            if(!junkyardPage)frontShop->inspectDroid(frontShopDroids,shopDroidsForSale());
            std::vector<unsigned> offers;
            if(careerShop)for(const auto &offer:careerShop->offers())offers.push_back(offer.item);
            if(frontShop->offers!=offers) {
                if(!junkyardPage&&frontShop->layout.count!=offers.size())frontShop->layout.reset(frontShop->profile,unsigned(offers.size()),shopOffer);
                frontShop->offers=offers;
            }
            if(careerShop)frontShop->prepareArea(junkyardPage,careerShop->locations(),shopOffer,placeFront?0:dt,entering);
            // Original close-up parts follow the authored camera. In VR their
            // presentation frame belongs to the stationary room observer instead.
            const auto observer=shopMenuCamera();
            frontShop->advanceInspection(frontShopDetails,shopOffer,placeFront?0:dt,stationaryMenus?&observer:nullptr);
            if(!junkyardPage)frontShop->layout.navigate(frontShopDirection,placeFront?0:dt);
            if(frontShopPilot)frontShop->wattoPlayer=frontShopPilot->state.position;
            frontShop->advance(placeFront?0:dt);
            if(!placeFront&&dt>0&&frontShopStats&&frontShopStats->current!=frontShopStats->preview)
                frontShopStatAlpha=frontendStatDifferenceAlpha(frontShopStatRandom.next())/255.f;
            for(unsigned part=43;part<48;++part)
                for(unsigned i=0;i<frontShopParts[part].meshes.size();++i)
                    setAnimatedMeshTransform(frontShopParts[part].meshes[i],frontShop->parts[part].meshes[i],frontShop->parts[part].animatedWorldTransforms);
            maybeLoadFrontendShopPilot(placeFront?0:dt);
        }
    }catch(const std::exception &e){frontShopError=e.what();frontShopReady=false;lastPanel.clear();LOG("SHOP_PREVIEW_FAILED %s",e.what());}
}
void App::drawFrontendShop(const Mat4 &projectionMatrix,const Mat4 &trackedEye) {
    // A fade commits navigation after this frame's scene update. Retained GPU
    // assets can be ready while their layout still belongs to the previous shop.
    // Keep that frame black until the requested offers and layout are prepared.
    if(!shopSceneReady())return;
    const auto camera=frontendCameraPose(shopMenuCamera())*inverseRigid(frontTrackingOrigin)*trackedEye;
    const auto pv=projectionMatrix*inverseRigid(camera);const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
    TerrainLight light;light.ambient={80,75,50};light.colour={255,255,200};light.direction={0,0,-40000};
    if(frontShop->junkyard)light.ambient={120,135,140};
    fog.set({});lighting.set(renderTerrainLight(light));
    auto &transparent=translucentFrontend;transparent.clear();
    auto part=[&](unsigned index,const Mat4 &placement) {
        auto &gpu=frontShopParts.at(index);
        for(auto &mesh:gpu.meshes) {
            const bool actor=index>=43&&index<48;const auto world=actor?mesh.animationTransform:placement;
            const auto texture=mesh.texture<0?white:gpu.textures.at(mesh.texture);
            if(mesh.translucent)transparent.push_back({&mesh,texture,world,actor?mesh.center:world.point(mesh.center)});
            else draw(mesh,texture,pv*world,world);
        }
    };
    part(frontShop->junkyard?48:0,{});
    if(careerShop)for(unsigned i=0;i<careerShop->offers().size();++i)
        part(careerShop->offers()[i].item+1,gameTransformToVR(frontShop->layout.pose(i)));
    if(frontShop->layout.details&&!frontShop->layout.moving&&careerShop&&careerSave&&!careerShop->offers().empty()) {
        const auto category=careerShop->item(shopOffer).category;
        const auto level=careerSave->profile(careerSelection.slot).levels.at(category);
        part(category*6+level+1,gameTransformToVR(frontShop->layout.fittedPose()));
    }
    part(43,{});if(!frontShop->junkyard)for(unsigned i=0;i<4;++i)if(i<shopDroidsForSale()||frontShop->droidDeparting(i))part(44+i,{});
    if((!stationaryMenus||frontShop->junkyard||frontShopDroids)&&frontShopPilotReady&&frontShopPilot&&careerSave&&frontShopPilot->pilot==careerSave->profile(careerSelection.slot).pilot&&frontShopPilotRevision==gameRevision)
        for(auto &mesh:frontShopPilotGpu.meshes) {
            const auto world=mesh.animationTransform;const auto texture=mesh.texture<0?white:frontShopPilotGpu.textures.at(mesh.texture);
            if(mesh.translucent)transparent.push_back({&mesh,texture,world,mesh.center});else draw(mesh,texture,pv*world,world);
        }
    std::stable_sort(transparent.begin(),transparent.end(),[&](const auto &a,const auto &b){return length(a.center-eye)>length(b.center-eye);});
    for(const auto &item:transparent)draw(*item.mesh,item.texture,pv*item.world,item.world);
}
void App::maybeLoadFrontendShopPilot(float dt) {
    if(!careerSave)return;const unsigned pilot=careerSave->profile(careerSelection.slot).pilot;
    try {
        if(frontShopPilotJob.valid()) {
            if(frontShopPilotJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto result=frontShopPilotJob.get();
            if(result.pilot==pilot&&frontShopPilotRevision==gameRevision) {
                frontShopPilotGpu.clear();frontShopPilot=std::make_unique<FrontendShopPilot>(std::move(result));frontShopPilotReady=false;
            }
        }
        if(!frontShopPilot||frontShopPilot->pilot!=pilot||frontShopPilotRevision!=gameRevision) {
            if(!frontShopPilotError.empty())return;
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            frontShopPilotReady=false;frontShopPilotRevision=gameRevision;
            frontShopPilotJob=std::async(std::launch::async,[directory,pilot]{return loadFrontendShopPilot(directory,directory+"/../../swep1rcr.exe",pilot);});return;
        }
        if(!frontShopPilotReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {if(!frontShopPilotGpu.uploadNext(frontShopPilot->model)){frontShopPilotReady=true;break;}}
            while(std::chrono::steady_clock::now()<until);
        }
        if(frontShopPilotReady) {
            if(frontShop)frontShopPilot->prepareArea(junkyardPage,junkyardPage?frontShop->cameras.at(frontShop->junkyardCamera.camera):frontShop->camera);
            if(frontShop)frontShopPilot->viewCamera=frontShop->camera;
            frontShopPilot->idleSpeech=[this,pilot](auto &random) {
                if(shopSceneOpen()&&focused)frontMenuSounds.append(shopVoices.pilotIdle(pilot,random,audio?audio->activeSoundIds():std::array<int,16>{}));
            };
            frontShopPilot->advance(dt);
            for(unsigned i=0;i<frontShopPilotGpu.meshes.size();++i)
                setAnimatedMeshTransform(frontShopPilotGpu.meshes[i],frontShopPilot->model.meshes[i],frontShopPilot->model.animatedWorldTransforms);
        }
    }catch(const std::exception &e){frontShopPilotError=e.what();frontShopPilotReady=false;LOG("SHOP_PILOT_FAILED %s",e.what());}
}
void App::maybeLoadFrontendRacer(float dt) {
    if(menuPage!=6||!frontReady)return;
    try {
        if(frontRacerJob.valid()) {
            if(frontRacerJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto ready=frontRacerJob.get();
            if(ready.pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision) {
                for(auto &part:frontRacerParts)part.clear();
                frontRacer=std::make_unique<FrontendRacerAsset>(std::move(ready));
                frontRacerUpload=0;frontRacerReady=false;frontRacerAngle=frontRacerTransition=0;lastPanel.clear();
            }
        }
        if(!frontRacer||frontRacer->pilot!=unsigned(frontPilot)||frontRacerRevision!=gameRevision) {
            if(!frontRacerError.empty())return;
            const auto dir=frontScene?frontScene->assetDirectory:javaString("getGamePath");if(dir.empty())return;
            const auto exe=frontScene?frontScene->assetExecutable:dir+"/../../swep1rcr.exe";
            const unsigned pilot=unsigned(frontPilot);frontRacerRevision=gameRevision;
            frontRacerReady=false;
            frontRacerJob=std::async(std::launch::async,[dir,exe,pilot]{return loadFrontendRacer(dir,exe,pilot);});return;
        }
        if(!frontRacerReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(frontRacerUpload==frontRacerParts.size()){frontRacerReady=true;lastPanel.clear();break;}
                if(!frontRacerParts[frontRacerUpload].uploadNext(frontRacer->parts[frontRacerUpload]))++frontRacerUpload;
            }while(std::chrono::steady_clock::now()<until);
        }
        if(frontRacerReady) {
            frontRacerTransition=std::min(1.f,frontRacerTransition+dt*3.3f);
            frontRacerPose=frontRacer->pose(frontScene->cameras[36],frontRacerAngle,frontRacerTransition,dt);
            frontRacer->advanceExhaust(dt);
            for(unsigned part=0;part<9;++part)
                for(unsigned i=0;i<frontRacerParts[part].meshes.size();++i) {
                    auto &gpu=frontRacerParts[part].meshes[i];const auto &source=frontRacer->parts[part];
                    setAnimatedMeshTransform(gpu,source.meshes[i],source.animatedWorldTransforms);
                    gpu.effect=source.meshes[i].effect;
                }
            frontRacer->advancePilot(frontScene->projector,dt);
            for(unsigned i=0;frontRacer->pilotVisible&&i<frontRacerParts[9].meshes.size();++i)
                setAnimatedMeshTransform(frontRacerParts[9].meshes[i],frontRacer->parts[9].meshes[i],frontRacer->parts[9].animatedWorldTransforms);
        }
    }catch(const std::exception &e){frontRacerError=e.what();frontRacerReady=false;lastPanel.clear();LOG("RACER_PREVIEW_FAILED %s",e.what());}
}
std::string App::upgradeAssetKey() const {
    if(!upgradeContextValid())return {};
    const auto p=careerSave->profile(*frontUpgradeSlot);std::ostringstream key;
    key<<gameRevision<<':'<<frontUpgradeProfileIdentity<<':'<<*frontUpgradeSlot<<':'<<unsigned(p.pilot);
    for(unsigned i=0;i<7;++i)key<<':'<<unsigned(p.levels[i])<<','<<unsigned(p.health[i]);
    return key.str();
}
void App::enterUpgrades(bool returning) {
    if(!careerSave||!namedContextValid()||(namedCareer&&!careerSelection.profileId)||pendingCareerSave)return;
    if(careerActive&&vehicle&&!vehicle->race().finished()){careerMessage="Finish this race before changing upgrades.";return;}
    frontUpgradeSlot=careerSelection.slot;frontUpgradeProfileIdentity=careerSelection.profileId;frontPilot=careerSave->profile(careerSelection.slot).pilot;
    if(!returning)frontUpgradeSelected=0;
    frontCareerSelection.reset();frontDetails=false;frontUpgradesEntered=false;frontUpgradeError.clear();frontGarageError.clear();
    menuPage=8;careerPage=shopPage=false;selected=43;placeFront=true;lastPanel.clear();
}
void App::navigateUpgrades(int horizontal,int vertical) {
    if(!upgradeReady()||pendingCareerSave||menuFade.busy())return;
    const auto previous=frontUpgrades->selected;
    frontUpgradeSelected=frontendUpgradeNavigate(frontUpgradeSelected,horizontal,vertical);
    frontUpgrades->selected=frontUpgradeSelected;selected=43;
    if(frontGarageReady&&frontGarage)frontGarage->camera.focus(frontGarage->cameras,frontUpgradeSelected==7?26:31+frontUpgradeSelected%4);
    if(previous!=frontUpgradeSelected)frontMenuSounds.emit(originalMenuSound(88));
    lastPanel.clear();
}
void App::openUpgradeShop() {
    if(!upgradeContextValid()||pendingCareerSave)return;
    const auto p=careerSave->profile(*frontUpgradeSlot);
    if(careerActive&&vehicle&&!vehicle->race().finished())return;
    CareerShop shop(p,careerCatalog);unsigned offer=0;
    if(frontUpgradeSelected==7) {
        if(p.pitDroids>=4){careerMessage="You already own all four pit droids.";lastPanel.clear();return;}
    }else {
        while(offer<shop.offers().size()&&shop.item(offer).category!=frontUpgradeSelected)++offer;
        if(offer==shop.offers().size()){careerMessage="No parts available in this category.";lastPanel.clear();return;}
    }
    careerShop=std::move(shop);shopOffer=frontUpgradeSelected==7?0:offer;
    frontShopDetails=false;frontShopDroids=frontShopDroidsDirect=frontUpgradeSelected==7;frontShopEntered=false;
    junkyardPage=false;shopPage=careerPage=true;menuPage=0;selected=frontShopDroids?1:0;
    careerMessage.clear();lastPanel.clear();
}
bool App::returnToUpgrades() {
    if(!upgradeContextValid()||pendingCareerSave){frontUpgradeSlot.reset();return false;}
    frontShopDetails=frontShopDroids=false;enterUpgrades(true);return upgradesOpen();
}
void App::maybeLoadUpgrades(float dt) {
    if(!upgradeContextValid()||!frontGarageReady||!frontGarage||frontGarage->racer.pilot!=unsigned(frontPilot)||frontGarageRevision!=gameRevision)return;
    const auto key=upgradeAssetKey();
    try {
        if(frontUpgradesJob.valid()) {
            if(frontUpgradesJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto result=frontUpgradesJob.get();
            if(frontUpgradeKey==key) {
                for(auto &part:frontUpgradeParts)part.clear();
                frontUpgrades=std::make_unique<FrontendGarageUpgrades>(std::move(result));frontUpgradeUpload=0;frontUpgradesReady=false;frontUpgradesEntered=false;
            }
        }
        if(!frontUpgrades||frontUpgradeKey!=key) {
            if(!frontUpgradeError.empty())return;
            const auto directory=javaString("getGamePath");if(directory.empty())return;
            const auto profile=careerSave->profile(*frontUpgradeSlot);frontUpgradeKey=key;frontUpgradesReady=false;frontUpgrades.reset();
            frontUpgradesJob=std::async(std::launch::async,[directory,profile]{return loadFrontendGarageUpgrades(directory,directory+"/../../swep1rcr.exe",profile);});return;
        }
        if(!frontUpgradesReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(frontUpgradeUpload==frontUpgradeParts.size()){frontUpgradesReady=true;lastPanel.clear();break;}
                if(!frontUpgradeParts[frontUpgradeUpload].uploadNext(frontUpgrades->models[frontUpgradeUpload]))++frontUpgradeUpload;
            }while(std::chrono::steady_clock::now()<until);
        }
        if(frontUpgradesReady) {
            if(!frontUpgradesEntered) {
                frontUpgradesEntered=true;frontUpgrades->phase=0;frontGarage->prepareUpgrades(frontUpgradeSelected);lastPanel.clear();
            }
            frontUpgrades->selected=frontUpgradeSelected;frontUpgrades->advance(dt,true);
            frontUpgrades->place({{0,0,0},{0,1,0}});
        }
    }catch(const std::exception &e){frontUpgradeError=e.what();frontUpgradesReady=false;lastPanel.clear();LOG("UPGRADES_LOAD_FAILED %s",e.what());}
}
void App::drawUpgradePanel(const Mat4 &localPV) {
    // Preserve the original 320x240 grid proportions on a fixed 1.7m-wide
    // surface. Keep genuine model depth while moving its 40-unit plane here.
    const float scale=.85f*.95f/(.4f*std::tan(3.14159265f/8));
    Mat4 size;size.m[0]=size.m[5]=size.m[10]=scale;
    glDepthMask(GL_TRUE);glClear(GL_DEPTH_BUFFER_BIT);glEnable(GL_DEPTH_TEST);
    drawGarageUpgrades(*frontUpgrades,frontUpgradeParts,{{0,0,0},{0,1,0}},
        localPV*panelPose*Mat4::translation({0,0,.4f*scale})*size,frontTrackingOrigin);
    glDisable(GL_DEPTH_TEST);size=Mat4{};size.m[5]=.75f;
    const auto saved=panelMesh.effect;panelMesh.effect.part=0;panelMesh.effect.alpha=frontUpgrades->phase/.4f;
    panelMesh.effect.resolution={1,1};panelMesh.effect.offset={0,0};
    drawFrontendOverlay(frontendUpgradeTexture,localPV*panelPose*size);panelMesh.effect=saved;
}
void App::maybeLoadFrontendGarage(float dt) {
    try {
        const auto droids=garageDroidCount();
        if(frontGarageJob.valid()) {
            if(frontGarageJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            std::optional<FrontendGarageScene> completed;
            try {completed=frontGarageJob.get();}
            catch(const std::exception &e) {
                if(frontGarageJobPilot==frontPilot&&frontGarageJobDroids==droids&&frontGarageJobRevision==gameRevision)throw;
                LOG("GARAGE_LOAD_OBSOLETE_FAILURE %s",e.what());
            }
            if(completed) {
            auto result=std::move(*completed);
            if(result.racer.pilot==unsigned(frontPilot)&&result.ownedDroids==droids&&frontGarageRevision==gameRevision) {
                if(frontGarage&&frontGarage->racer.pilot==result.racer.pilot&&frontGarageRevision==gameRevision) {
                    result.camera=frontGarage->camera;result.orbit=frontGarage->orbit;result.orbitActive=frontGarage->orbitActive;
                }
                for(auto &part:frontGarageParts)part.clear();
                frontGarage=std::make_unique<FrontendGarageScene>(std::move(result));
                frontGarageUpload=0;frontGarageReady=false;lastPanel.clear();
            }
            }
        }
        if(!frontGarage||frontGarage->racer.pilot!=unsigned(frontPilot)||frontGarage->ownedDroids!=droids||frontGarageRevision!=gameRevision) {
            if(!frontGarageError.empty())return;
            const auto dir=javaString("getGamePath");if(dir.empty())return;
            const unsigned pilot=unsigned(frontPilot);frontGarageRevision=gameRevision;frontGarageReady=false;
            const double time=frontGarage&&frontGarage->racer.pilot==pilot&&frontGarageRevision==gameRevision?frontGarage->time:0;
            frontGarageJobPilot=int(pilot);frontGarageJobDroids=droids;frontGarageJobRevision=gameRevision;
            frontGarageJob=std::async(std::launch::async,[dir,pilot,droids,time]{return loadFrontendGarage(dir,dir+"/../../swep1rcr.exe",pilot,droids,time);});return;
        }
        if(!frontGarageReady) {
            if(stagingTrack||trackJob.valid())return;
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do {
                if(frontGarageUpload==frontGarageParts.size()){frontGarageReady=true;lastPanel.clear();break;}
                const auto &source=frontGarage->part(frontGarageUpload);
                if(!frontGarageParts[frontGarageUpload].uploadNext(source))++frontGarageUpload;
            }while(std::chrono::steady_clock::now()<until);
        }
        if(frontGarageReady) {
            frontGarage->advance(dt);frontGaragePose=frontGarage->racer.garagePose(frontGarage->time);
            for(unsigned part=0;part<frontGarageParts.size();++part) {
                const auto &source=frontGarage->part(part);
                for(unsigned i=0;i<source.meshes.size();++i) {
                    auto &mesh=frontGarageParts[part].meshes[i];
                    setAnimatedMeshTransform(mesh,source.meshes[i],source.animatedWorldTransforms);mesh.effect=source.meshes[i].effect;
                    if(part==19)mesh.texture=source.meshes[i].texture;
                }
            }
        }
    }catch(const std::exception &e){frontGarageError=e.what();frontGarageReady=false;lastPanel.clear();LOG("GARAGE_LOAD_FAILED %s",e.what());}
}
void App::drawGarageUpgrades(const FrontendGarageUpgrades &display,const std::array<GpuPart,8> &parts,
    const FrontendCamera &sceneCamera,const Mat4 &projectionMatrix,const Mat4 &trackedEye) {
    const auto camera=frontendCameraPose(sceneCamera)*inverseRigid(frontTrackingOrigin)*trackedEye;
    const auto pv=projectionMatrix*inverseRigid(camera);fog.set({});
    // SetupStatsMenuLighting + UpdatePartNodeSelection select lighting groups,
    // not geometry children. Group0 is bright; group1 has no ambient light.
    for(unsigned i=0;i<8;++i) {
        TerrainLight light;const bool bright=i==display.selected||i==7;
        light.ambient=bright?Vec3{255,255,255}:Vec3{};light.colour=bright?Vec3{255,255,255}:Vec3{128,128,128};light.direction={0,120,0};
        lighting.set(renderTerrainLight(light));const auto &gpu=parts[i];
        for(bool transparent:{false,true})for(unsigned m=0;m<gpu.meshes.size();++m) {
            const auto &mesh=gpu.meshes[m];if(mesh.translucent!=transparent)continue;
            const auto &world=display.meshTransforms[i].at(m);draw(mesh,mesh.texture<0?white:gpu.textures.at(mesh.texture),pv*world,world);
        }
    }
    lighting.set();
}
void App::drawFrontendGarage(const Mat4 &projectionMatrix,const Mat4 &trackedEye,bool shadows) {
    if(!frontGarageReady||!frontGarage||frontGarageRevision!=gameRevision||frontGarage->racer.pilot!=unsigned(frontPilot)||frontGarage->ownedDroids!=garageDroidCount())return;
    const auto camera=frontendCameraPose(garageMenuCamera())*inverseRigid(frontTrackingOrigin)*trackedEye;
    const auto pv=projectionMatrix*inverseRigid(camera);const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
    const auto &light=frontGarage->workerEffects.light;
    fog.set({});lighting.set(renderTerrainLight(light));
    auto &transparent=translucentFrontend;transparent.clear();
    auto submit=[&](unsigned part,const Mat4 &placement) {
        auto &gpu=frontGarageParts[part];
        for(auto &mesh:gpu.meshes) {
            const auto world=placement*mesh.animationTransform;
            const auto texture=mesh.texture<0?white:gpu.textures.at(mesh.texture);
            if(mesh.translucent)transparent.push_back({&mesh,texture,world,placement.point(mesh.center)});
            else draw(mesh,texture,pv*world,world);
        }
    };
    submit(9,Mat4{});
    // The original floor decal has no depth test/write. Draw it after the room
    // and before the craft/actors, so it cannot darken geometry above the floor.
    for(unsigned i=0;i<frontGarage->ownedDroids;++i)if(frontGarage->workerEffects.workers[i].groundVisible) {
        const auto placement=gameTransformToVR(frontGarage->workerEffects.workers[i].ground);auto &gpu=frontGarageParts[21];
        for(auto &mesh:gpu.meshes){const auto world=placement*mesh.animationTransform;draw(mesh,mesh.texture<0?white:gpu.textures.at(mesh.texture),pv*world,world);}
    }
    for(unsigned part=0;part<19;++part)if(part!=9)submit(part,part<9?gameTransformToVR(frontGaragePose[part]):
        part>=10&&part<14?gameTransformToVR(frontendGaragePropPose(part-10)):Mat4{});
    submit(22,Mat4{});submit(23,Mat4{});
    for(unsigned i=0;i<frontGarage->ownedDroids;++i) {
        const auto &effect=frontGarage->workerEffects.workers[i];
        if(effect.sparkVisible)submit(19,gameTransformToVR(effect.spark));
        if(effect.auxiliaryVisible)submit(20,gameTransformToVR(effect.auxiliary));
    }
    std::stable_sort(transparent.begin(),transparent.end(),[&](const auto &a,const auto &b){return length(a.center-eye)>length(b.center-eye);});
    for(const auto &item:transparent)draw(*item.mesh,item.texture,pv*item.world,item.world);
    if(shadows)drawFrontendGarageShadows(pv);
    lighting.set();
}
void App::drawFrontendGarageShadows(const Mat4 &pv) {
    const auto poses=frontendGarageShadowPose(frontGarage->racer.profile,frontGarage->time);
    const bool offset=glIsEnabled(GL_POLYGON_OFFSET_FILL),depth=glIsEnabled(GL_DEPTH_TEST);
    GLfloat factor=0,units=0;glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);
    // As in racing, stereo depth protects foreground geometry while the bias
    // keeps the original floor-height decal stable without moving its vertices.
    glEnable(GL_DEPTH_TEST);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
    for(unsigned i=0;i<3;++i) {
        auto &gpu=frontGarageParts[24+i];const auto placement=gameTransformToVR(poses[i]);
        for(const auto &mesh:gpu.meshes) {
            const auto world=placement*mesh.animationTransform;
            draw(mesh,mesh.texture<0?white:gpu.textures.at(mesh.texture),pv*world,world,true);
        }
    }
    glPolygonOffset(factor,units);if(!offset)glDisable(GL_POLYGON_OFFSET_FILL);if(!depth)glDisable(GL_DEPTH_TEST);
}
void App::drawFrontend(const Mat4 &projectionMatrix,const Mat4 &trackedEye) {
    if(garageSceneOpen()){drawFrontendGarage(projectionMatrix,trackedEye);return;}
    auto &scene=*frontScene;
    const auto sceneView=menuCamera(scene.camera.current,1,comfortHologramView(scene.cameras[36]));
    const auto camera=frontendCameraPose(sceneView)*inverseRigid(frontTrackingOrigin)*trackedEye;
    const auto pv=projectionMatrix*inverseRigid(camera);
    const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
    fog.set({});lighting.set(renderTerrainLight(scene.projectorFrame.light));
    auto &transparent=translucentFrontend;transparent.clear();
    auto part=[&](unsigned slot,const Mat4 &world) {
        auto &gpu=frontParts[slot];
        for(unsigned i=0;i<gpu.meshes.size();++i) {
            if(slot==1&&!scene.projector.meshVisible[i])continue;
            auto &mesh=gpu.meshes[i];
            const auto transform=slot==1?world*scene.projector.meshTransforms[i]:slot>=38?scene.visitingPilots.at(slot-38)->actor.meshTransforms.at(i):slot>=36?scene.backgroundActors.at(slot-36).meshTransforms.at(i):world;
            const auto texture=mesh.texture<0?white:gpu.textures.at(mesh.texture);
            if(slot>=11&&slot<36)mesh.courseMaterial.primitiveAlpha=frontMapAlpha;
            if(mesh.translucent)transparent.push_back({&mesh,texture,transform,transform.point(mesh.center)});
            else draw(mesh,texture,pv*transform,transform);
        }
    };
    part(0,{});part(1,{});
    if(frontCantinaReady&&cantinaActorsMatch())for(unsigned actor=36;actor<40;++actor)part(actor,{});
    if(!careerHubOpen()&&menuPage==6) {
        if(frontRacerReady&&frontRacer&&frontRacer->pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision) {
            const auto hologramAlignment=comfortHologramContentTransform(scene.cameras[36]);
            for(unsigned index=0;index<frontRacerParts.size();++index) {
                if(index==9&&!frontRacer->pilotVisible)continue;
                auto &gpu=frontRacerParts[index];
                for(unsigned m=0;m<gpu.meshes.size();++m) {
                    auto &mesh=gpu.meshes[m];const auto placement=index==9?Mat4{}:
                        hologramAlignment*gameTransformToVR(frontRacerPose[index]);
                    // Pilot meshes are already rooted at projector header 8,
                    // the actual secondary hologram cone. Only the pod
                    // needs the fixed-view-to-VR main-projector correction.
                    const auto world=index==9?frontRacer->pilotMeshTransforms.at(m):placement*mesh.animationTransform;
                    const auto texture=mesh.texture<0?white:gpu.textures.at(mesh.texture);
                    if(mesh.translucent)transparent.push_back({&mesh,texture,world,world.point(mesh.center)});
                    else draw(mesh,texture,pv*world,world);
                }
            }
        }
    } else if(!careerHubOpen()) {
    const auto course=scene.courses.at(scene.course);
    const auto originalCamera=vrTransformToGame(frontendCameraPose(sceneView));
    const auto holo=Mat4::translation(scene.camera.current.target);
    const float amount=scene.transition*.5f;
    const auto &planet=scene.system.planets.at(course.planet);
    if(amount>0) {
        part(3+course.planet,gameTransformToVR(frontendPlanetTransform(course.planet,planet,originalCamera,holo,
             scene.cameras[36].target,amount,18.47f)));
        const auto range=scene.system.moonRanges.at(course.planet);
        for(int i=range[0];i<=range[1];++i)
            part(2,gameTransformToVR(frontendMoonTransform(planet,scene.system.moons.at(i),originalCamera,holo,scene.cameras[36].target,amount)));
        if(scene.details) {
            const auto track=frontendTrackPreviewTransform(course.originalIndex,
                originalCamera,scene.cameras[36].target,amount);
            part(11+course.originalIndex,gameTransformToVR(comfortTrackPreviewPose(
                track,originalCamera,scene.cameras[36].target)));
        }
    }
    }
    std::stable_sort(transparent.begin(),transparent.end(),[&](const auto &a,const auto &b) {
        return length(a.center-eye)>length(b.center-eye);
    });
    for(const auto &item:transparent)draw(*item.mesh,item.texture,pv*item.world,item.world);
    lighting.set();
}
bool App::discardObsoleteTrackJob(const std::string &revision) {
    if(!trackJob.valid()||trackJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready||loadingTrackMatches(revision))return false;
    try{trackJob.get();}catch(...){} // An obsolete failure cannot poison the current request.
    loadAttempted=false;reloadTrack=true;return true;
}
std::unique_ptr<RaceField> App::makeRaceField(const std::string &executable,std::shared_ptr<const TrackRoute> route,
        CourseRaceInfo course,unsigned pilot,const std::optional<CareerProfile> &career,RaceSessionOptions options) {
    if(options.laps<1||options.laps>5||options.difficulty< -1||options.difficulty>1||
       (options.networkPilots.empty()&&options.racers!=1&&options.racers!=2&&options.racers!=4&&options.racers!=8&&options.racers!=12))throw std::runtime_error("Invalid race options");
    RaceFieldConfig config;config.pilot=pilot;config.career=career;config.laps=options.laps;config.count=options.racers;config.difficulty=options.difficulty;
    config.networkPilots=options.networkPilots;config.networkSlot=options.networkSlot;
    return std::make_unique<RaceField>(executable,std::move(route),course,config);
}
bool App::changeFreeRaceOption(FrontendCourseOption option,int direction) {
    if((originalHubContext&&!originalHubValid())||careerActive||frontCareerSelection||pendingCareerSave||!frontendOpen()||menuPage!=5||!frontDetails)return false;
    FrontendCourseOptionState state;state.laps=freeRaceOptions.laps;state.racers=freeRaceOptions.racers;state.aiSpeed=freeRaceOptions.difficulty+2;
    const auto sounds=state.advance({option},direction>0?0x20000:0x10000);
    freeRaceOptions={state.laps,state.racers,state.aiSpeed-2};frontMenuSounds.append(sounds);
    reloadTrack=true;loadAttempted=false;simulationTime=0;lastPanel.clear();return true;
}
std::vector<FrontendCourseOption> App::courseDetailRows() const {
    if(frontCareerSelection) {
        if(!careerPreviewValid())return {};
        const auto &s=*frontCareerSelection;const auto p=careerSave->profile(s.slot);
        return frontendCourseOptions(true,false,frontendCourseMirrorUnlocked(true,0,p.bestPlaces),careerPrizeAvailable(p,s.circuit,s.track));
    }
    if(careerActive)return {};
    return frontendCourseOptions(false,false,careerSave&&frontendCourseMirrorUnlocked(false,careerSave->image[8],{}),false);
}
FrontendCourseOptionState App::courseDetailState() const {
    FrontendCourseOptionState state;state.laps=freeRaceOptions.laps;state.racers=freeRaceOptions.racers;state.aiSpeed=freeRaceOptions.difficulty+2;
    state.mirror=frontCareerSelection?frontCareerSelection->mirrored:mirrored;
    state.winnings=int(frontCareerSelection?frontCareerSelection->purse:careerSelection.purse)+1;return state;
}
FrontendCourseInfoSnapshot App::courseInfoSnapshot() const {
    FrontendCourseInfoSnapshot info;
    info.track=frontScene?frontScene->courses.at(frontCourse).originalIndex:recordCourse(frontCourse);info.tournament=bool(frontCareerSelection);
    if(frontCareerSelection&&careerPreviewValid()) {
        const auto &choice=*frontCareerSelection;info.required=requiredCareerPlace(choice.circuit,choice.track);
        info.prize=careerPrizeAvailable(careerSave->profile(choice.slot),choice.circuit,choice.track);
    }
    const bool mirror=frontCareerSelection?frontCareerSelection->mirrored:mirrored;
    if(careerSave)for(unsigned i=0;i<2;++i) {
        const auto record=careerSave->record(info.track,mirror,i==0);info.records[i]={record.seconds,record.pilot,record.name};
    }
    return info;
}
FrontendCourseSelectionSnapshot App::courseSelectionSnapshot() const {
    FrontendCourseSelectionSnapshot out;out.tournament=bool(frontCareerSelection);
    if(frontCareerSelection&&careerPreviewValid()) {
        const auto &choice=*frontCareerSelection;const auto profile=careerSave->profile(choice.slot);
        out.circuit=choice.circuit;out.selected=choice.track;out.count=careerRules.counts.at(out.circuit);
        for(unsigned i=0;i<out.count;++i) {
            out.tracks[i]=careerRules.trackIds.at(out.circuit*7+i);
            out.playable[i]=careerTrackPlayable(profile,out.circuit,i);
            out.places[i]=(profile.bestPlaces[out.circuit]>>(i*2))&3;
        }
        return out;
    }
    const unsigned original=frontScene?frontScene->courses.at(frontCourse).originalIndex:recordCourse(frontCourse);
    bool found=false;
    for(unsigned circuit=0;circuit<4&&!found;++circuit)for(unsigned track=0;track<careerRules.counts[circuit];++track)
        if(careerRules.trackIds[circuit*7+track]==original) {
            out.circuit=circuit;out.selected=track;out.count=careerRules.counts[circuit];found=true;break;
        }
    if(!found)throw std::runtime_error("Course missing from retail circuit catalog");
    for(unsigned i=0;i<out.count;++i){out.tracks[i]=careerRules.trackIds[out.circuit*7+i];out.playable[i]=true;}
    return out;
}
std::string App::courseInfoKey() const {
    if(!courseOptionsArtworkOpen())return {};
    if(!frontDetails) {
        const auto state=courseSelectionSnapshot();std::ostringstream key;
        key<<"|course-select|"<<state.tournament<<':'<<state.circuit<<':'<<state.selected<<':'<<state.count;
        for(unsigned i=0;i<state.count;++i)key<<':'<<state.tracks[i]<<':'<<state.playable[i]<<':'<<state.places[i];
        return key.str();
    }
    const auto info=courseInfoSnapshot();std::ostringstream key;key<<"|course-info|"<<info.track<<':'<<info.required<<':'<<info.tournament<<':'<<info.prize<<std::hexfloat;
    for(const auto &record:info.records)key<<':'<<record.seconds<<':'<<record.pilot<<':'<<std::quoted(record.holder);return key.str();
}
bool App::changeCourseDetailOption(FrontendCourseOption option,int direction) {
    if((originalHubContext&&!originalHubValid())||pendingCareerSave||!frontendOpen()||menuPage!=5||!frontDetails)return false;
    const auto rows=courseDetailRows();if(std::find(rows.begin(),rows.end(),option)==rows.end())return false;
    auto state=courseDetailState();const auto sounds=state.advance({option},direction>0?0x20000:0x10000);
    if(frontCareerSelection) {
        if(!careerPreviewValid())return false;
        frontCareerSelection->mirrored=state.mirror;frontCareerSelection->purse=unsigned(state.winnings-1);
    }else if(option==FrontendCourseOption::Mirror) {
        mirrored=state.mirror;reloadTrack=true;loadAttempted=false;simulationTime=0;
    }else return changeFreeRaceOption(option,direction);
    frontMenuSounds.append(sounds);lastPanel.clear();return true;
}
void App::maybeLoad() {
    pollCareer();
    const std::string importMessage = javaString("getImportStatus");
    if (importMessage != lastImportStatus) {
        lastImportStatus = importMessage;
        status = importMessage;
    }
    if (menu && titleSettings && (menuPage == 4 || menuPage == 11) && javaString("takeTexturePackMissing") == "1")
        showMissingTexturePack();
    refreshHdTextures();
    std::string revision = javaString("getGameRevision");
    if (!revision.empty())
        revision += hdRevision;
    if (revision.empty()) {
        status = javaString("getImportStatus");
        return;
    }
    if (revision != gameRevision) {
        gameRevision = revision;
        reloadTrack = true;
        loadAttempted = false;
    }
    try {
        if (trackJob.valid()) {
            if (trackJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return;
            if(discardObsoleteTrackJob(revision))return;
            PreparedTrack ready = trackJob.get();
            if (!careerSave && careerError.empty()) {
                careerRules = ready.careerRules;
                careerCatalog = std::move(ready.careerCatalog);
                careerError = std::move(ready.careerError);
                if(ready.namedCareer) {
                    adoptNamedCareer(std::move(*ready.namedCareer),false);
                    // Initial metadata adds an identity without changing the
                    // free-drive geometry already prepared by this job.
                    loadingProfileIdentity=careerSelection.profileId;loadingTournament=careerSelection.tournament;
                }else careerSave = std::move(ready.career);
                if (careerSave)
                    careerPilot = careerSave->profile(0).pilot;
            }
            stagedTrack = std::move(ready.track);
            stagedObstacleEffects = std::move(ready.obstacleEffects);
            stagedSunRules=ready.sunRules;stagedCourseSuns=std::move(ready.courseSuns);stagedSunArtwork=std::move(ready.sunArtwork);
            stagedLightRules=ready.lightRules;stagedLightSprites=ready.lightSprites;stagedLightArtwork=std::move(ready.lightArtwork);
            stagedWeatherRules=ready.weatherRules;stagedWeatherConfig=ready.weatherConfig;stagedWeatherAsset=std::move(ready.weatherAsset);
            stagedFlames = std::move(ready.flames);
            stagedCollision = std::move(ready.collision);
            stagedVehicle = std::move(ready.vehicle);
            stagedDrivingError = std::move(ready.drivingError);
            stagedPod = std::move(ready.pod);
            stagedPodCables = std::move(ready.cables);
            stagedPodMotion = std::move(ready.motion);
            stagedLocalEngineEmitter = ready.engineEmitter;
            stagedPlumeProfile = ready.plumeProfile;
            stagedBinderAnchor = ready.binderAnchor;
            stagedBinder = std::move(ready.binder);
            stagedBinderPoses = ready.binderPoses;
            stagedSmokeAsset = std::move(ready.smoke);
            stagedScrapeAsset = std::move(ready.scrape);
            stagedFireball = std::move(ready.fireball);
            stagedFireballPalettes = std::move(ready.fireballPalettes);
            stagedPodOffsets = ready.offsets;
            stagedAssemblyOffsets = ready.assemblyOffsets;
            stagedPilotNames = std::move(ready.pilotNames);
            stagedInstruments = std::move(ready.instruments);
            stagedRadarArt=std::move(ready.radarArt);stagedRadarRoute=std::move(ready.radarRoute);
            stagedRaceHudArt=std::move(ready.raceHudArt);
            stagedRaceField = std::move(ready.field);
            stagedOpponents = std::move(ready.opponents);
            stagedRaceError = std::move(ready.raceError);
            stagedCourseAudio = std::move(ready.courseAudio);
            movieCatalog=std::move(ready.cinematics);
            stagedVoiceAssets = std::move(ready.voices);
            stagedOpponentParts.resize(stagedOpponents.size());
            stagedDetailedOpponents.resize(ready.detailedOpponents.size());
            for(size_t slot=0;slot<ready.detailedOpponents.size();++slot) {
                auto &source=ready.detailedOpponents[slot];
                if(!source.available)continue;
                auto &target=stagedDetailedOpponents[slot];
                target.available=true;target.pilot=source.pilot;target.pod=std::move(source.pod);
                target.cables=std::move(source.cables);target.motion=std::move(source.motion);
                target.plumeProfile=source.plumeProfile;
                target.exhaustRandom.state=0x2750250u+unsigned(slot)*0x10001u+source.pilot;
            }
            stagingTrack = true;
        }
        if (stagingTrack && !loadingTrackMatches(revision))
            discardStagedTrack();
        if (!stagingTrack) {
            if ((loaded && !reloadTrack) || loadAttempted)
                return;
            const std::string dir = javaString("getGamePath");
            if (dir.empty()) {
                status = javaString("getImportStatus");
                return;
            }
            const auto entry = trackCatalog[trackIndex];
            loadingIndex = trackIndex;
            loadingMirrored = mirrored;
            const bool mirror = loadingMirrored;
            loadingPilot = settings.pilot;
            const unsigned pilot = unsigned(loadingPilot);
            loadingRevision = revision;
            loadingCareerRevision = careerLoadRevision;
            loadingProfileIdentity=careerSelection.profileId;loadingTournament=careerSelection.tournament;
            loadingRaceOptions=desiredRaceOptions();const auto raceOptions=loadingRaceOptions;
            loadAttempted = true;
            status = std::string("Loading ") + entry.name + "...";
            const auto careerProfile =
                careerActive && careerRun ? std::optional<CareerProfile>(careerRun->profile()) : std::nullopt;
            const bool readCareer = !careerSave && careerError.empty();
            const auto savePath = std::string(app->activity->internalDataPath) + "/career.dat";
            const auto namedSavePath=namedCareerPath();
            trackJob = std::async(std::launch::async, [dir, entry, pilot, mirror, careerProfile, readCareer,
                                                       savePath,namedSavePath,raceOptions] {
                PreparedTrack ready;
                if (readCareer) {
                    try {
                        readCareerState(ready,dir+"/../../swep1rcr.exe",savePath,namedSavePath);
                    } catch (const std::exception &e) {
                        ready.careerError = e.what();
                    }
                }
                ready.track = loadTrack(dir, entry.model, entry.spline);
                if (mirror)
                    mirrorTrack(ready.track);
                ready.collision = std::make_unique<CollisionWorld>(ready.track.collision, 2);
                try {
                    const std::string executable = dir + "/../../swep1rcr.exe";
                    try{ready.cinematics=readCinematicCatalog(executable);}
                    catch(const std::exception &e){LOG("MOVIE_CATALOG_FAILED %s",e.what());}
                    for (unsigned i = 0; i < 23; ++i)
                        ready.pilotNames[i] = readPodName(executable, i);
                    ready.offsets = readPodVisualOffsets(executable, pilot);
                    ready.assemblyOffsets = readPodAssemblyOffsets(executable, pilot);
                    ready.pod = loadPodModel(dir, readPodModelIds(executable, pilot).detailed);
                    ready.cables = preparePlayerPodCables(executable, pilot, ready.pod);
                    ready.motion = preparePlayerPodMotion(executable, pilot, ready.pod);
                    ready.engineEmitter = prepareLocalEngineEmitter(ready.pod);
                    ready.plumeProfile = readEnginePlumeProfile(executable, pilot);
                    auto models = Bytes::read(dir + "/out_modelblock.bin");
                    auto textureBlock = Bytes::read(dir + "/out_textureblock.bin");
                    ready.smoke = parseSmokeAsset(models.asset(147, 2, 1), textureBlock);
                    ready.scrape = parseScrapeAsset(models.asset(49, 2, 1), textureBlock);
                    ready.fireball = parseFireballAsset(models.asset(318, 2, 1), textureBlock);
                    for (unsigned p = 0; p < 23; ++p) {
                        const auto ids = readPodModelIds(executable, p);
                        const auto model = p == pilot ? mergeAlternateModel(models.asset(ids.detailed, 2, 1),
                                                                            models.asset(ids.alternate, 2, 1),
                                                                            models.asset(ids.alternate, 2, 0))
                                                      : models.asset(ids.opponent, 2, 1);
                        ready.fireballPalettes[p] =
                            appendFireballMaterials(ready.fireball, model, textureBlock, p == pilot ? 1 : 0);
                    }
                    if (pilot != 14) {
                        ready.binderAnchor = readEnergyBinderAttachment(executable, pilot);
                        ready.binder = parseEnergyBinderAsset(models.asset(146, 2, 1), textureBlock);
                        updateEnergyBinderAnimation(ready.binder, 0);
                        std::array<Mat4, 5> parts;
                        for (unsigned p = 0; p < 5; ++p)
                            parts[p] = Mat4::translation(ready.assemblyOffsets[p]);
                        const auto endpoints = energyBinderEndpoints(ready.binderAnchor, parts, pilot == 19);
                        for (unsigned beam = 0; beam < (pilot == 19 ? 2u : 1u); ++beam) {
                            float clock = 1000;
                            updateOriginalEnergyBinder(ready.binderPoses[beam], clock, 0, 2,
                                                       endpoints[beam][0], endpoints[beam][1]);
                        }
                    }
                    ready.instruments = preparePlayerCockpit(ready.pod, pilot);
                    ready.pod.throttles = throttleMount(ready.pod, pilot);
                    ready.radarArt=std::make_shared<RadarArtwork>(loadOriginalRadarArtwork(executable,dir+"/out_spriteblock.bin"));
                    ready.radarRoute=std::make_shared<Route>(ready.track.route);
                    // Optional artwork: an unusual game copy keeps the cockpit dashboard.
                    try {ready.raceHudArt=std::make_shared<RaceHudArtwork>(loadRaceHudArtwork(executable,dir+"/out_spriteblock.bin"));}
                    catch(const std::exception &e){LOG("RACE_HUD_UNAVAILABLE %s",e.what());}
                    auto course = readCourseRaceInfo(executable, entry.model, entry.spline);
                    ready.sunRules=readSunFlareRules(executable);
                    ready.courseSuns=originalCourseSuns(ready.sunRules,course.planet,course.track);
                    ready.sunArtwork=loadSunFlareArtwork(dir+"/out_spriteblock.bin");
                    ready.lightRules=lightStreakCourseRules(readLightStreakRules(executable),course.planet,course.track);
                    ready.lightSprites=originalLightStreakSprites(course.planet,course.track)&&std::any_of(ready.track.lightStreaks.begin(),ready.track.lightStreaks.end(),[](const auto &p){return p.valid;});
                    if(ready.lightSprites)ready.lightArtwork=loadLightStreakArtwork(dir+"/out_spriteblock.bin");
                    ready.weatherRules=readWeatherRules(executable);
                    ready.weatherConfig=originalCourseWeather(ready.weatherRules,course.planet,course.track);
                    if(ready.weatherConfig.allocated)ready.weatherAsset=rq::weatherAsset(ready.sunArtwork->textures[1]);
                    ready.obstacleEffects = loadObstacleEffects(dir, course.planet, ready.track, mirror);
                    ready.flames = loadFlameScenery(dir, course.planet, ready.track, mirror);
                    ready.courseAudio = readCourseAudioConfig(executable, course.planet, course.track);
                    try {
                        ready.voices = loadRaceVoiceAssets(executable, dir + "/..");
                        unsigned count = 0;
                        for (const auto &sound : ready.voices->bank.sounds)
                            count += sound != nullptr;
                        LOG("VOICE_ASSETS_READY pilot_samples=%u", count);
                    } catch (const std::exception &e) {
                        LOG("VOICE_LOAD_FAILED %s", e.what());
                    }
                    ready.collision = std::make_unique<CollisionWorld>(
                        ready.track.collision, originalCourseCollisionMask(course.track));
                    auto route = std::make_shared<TrackRoute>(ready.track.route, *ready.collision);
                    ready.vehicle = std::make_unique<PracticeVehicle>(readPodStats(executable, pilot),
                                                                      ready.offsets, route);
                    try {
                        ready.field = App::makeRaceField(executable,route,course,pilot,careerProfile,raceOptions);
                        ready.opponents.resize(ready.field->size());
                        ready.detailedOpponents.resize(ready.field->size());
                        for (size_t slot = 0; slot < ready.field->size(); ++slot) {
                            const auto &racer = ready.field->roster()[slot];
                            if (!racer.ownership.local) {
                                const auto ids=readPodModelIds(executable,racer.pilot);
                                ready.opponents[slot] = parseOpponentModel(
                                    models.asset(ids.opponent, 2, 1),
                                    textureBlock);
                                for(auto &lod:ready.opponents[slot].lod)joinPodMeshes(lod);
                                try {
                                    auto &detail=ready.detailedOpponents[slot];
                                    detail.available=true;detail.pilot=racer.pilot;
                                    const auto merged=mergeAlternateModel(models.asset(ids.detailed,2,1),
                                        models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0));
                                    detail.pod=parsePodModel(merged,textureBlock);
                                    detail.cables=preparePlayerPodCables(executable,racer.pilot,detail.pod);
                                    detail.motion=preparePlayerPodMotion(executable,racer.pilot,detail.pod);
                                    detail.plumeProfile=readEnginePlumeProfile(executable,racer.pilot);
                                    // Cables and motion are prepared, so the pieces only need drawing now.
                                    for(auto *part:{&detail.pod.rightEngine,&detail.pod.leftEngine,&detail.pod.cockpit,&detail.pod.rightSecondaryEngine,&detail.pod.leftSecondaryEngine})joinPodMeshes(*part);
                                } catch(const std::exception &e) {
                                    ready.detailedOpponents[slot]={};
                                    LOG("DETAILED_RIVAL_LOAD_FAILED slot=%zu pilot=%u %s",slot,racer.pilot,e.what());
                                }
                            }
                        }
                    } catch (const std::exception &e) {
                        LOG("RACE_LOAD_FAILED %s", e.what());
                        ready.field.reset();
                        ready.opponents.clear();
                        ready.detailedOpponents.clear();
                        ready.raceError = "Opponent assets unavailable; try reimporting your ZIP";
                    }
                } catch (const std::exception &e) {
                    LOG("DRIVING_LOAD_FAILED %s", e.what());
                    ready.pod = {};
                    ready.cables = {};
                    ready.motion = {};
                    ready.binderAnchor = {};
                    ready.binder = {};
                    ready.binderPoses = {};
                    ready.drivingError = "Driving assets unavailable; try reimporting your ZIP";
                }
                return ready;
            });
            return;
        }
        // GL resources must be created on the render thread. Spread upload work across frames;
        // one upload can still exceed the budget, so actual frame timing remains measurable.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
        do {
            if (stagedTextures.size() < stagedTrack.textures.size())
                stagedTextures.push_back(uploadTexture(stagedTrack.textures[stagedTextures.size()]));
            else if (stagedMeshes.size() < stagedTrack.meshes.size())
                stagedMeshes.push_back(upload(stagedTrack.meshes[stagedMeshes.size()]));
            else if (stagedSunArtwork&&!sunRenderer.staged()) {
                sunRenderer.stage(*stagedSunArtwork);
            } else if(stagedLightArtwork&&!lightRenderer.staged()) {
                lightRenderer.stage(*stagedLightArtwork);
            } else if (stagedWeatherPart.uploadNext(stagedWeatherAsset)) {
            } else if (stagedPodParts[0].uploadNext(stagedPod.rightEngine)) {
            } else if (stagedPodParts[1].uploadNext(stagedPod.leftEngine)) {
            } else if (stagedPodParts[2].uploadNext(stagedPod.cockpit)) {
            } else if (stagedPodParts[3].uploadNext(stagedPod.rightSecondaryEngine)) {
            } else if (stagedPodParts[4].uploadNext(stagedPod.leftSecondaryEngine)) {
            } else if (stagedPodReflectionCockpit.uploadNext(stagedPod.reflectionCockpit)) {
            } else if (stagedPodShadowParts[0].uploadNext(stagedPod.shadows[0])) {
            } else if (stagedPodShadowParts[1].uploadNext(stagedPod.shadows[1])) {
            } else if (stagedPodShadowParts[2].uploadNext(stagedPod.shadows[2])) {
            } else if (stagedBinderPart.uploadNext(stagedBinder.geometry)) {
            } else if (stagedScrapePart.uploadNext(stagedScrapeAsset.geometry)) {
            } else if (stagedSmokePart.uploadNext(stagedSmokeAsset)) {
            } else if (stagedFireballPart.uploadNext(stagedFireball.geometry)) {
            } else if (stagedPlumeParts[0].uploadNext(stagedPod.plumes[0].geometry)) {
            } else if (stagedPlumeParts[1].uploadNext(stagedPod.plumes[1].geometry)) {
            } else if (!stagedDashboardMesh.vao && !stagedInstruments.vertices.empty()) {
                stagedDashboardMesh = upload(stagedInstruments);
            } else {
                bool uploaded = false;
                uploaded = stagedFlamePart.uploadNext(stagedFlames.asset.geometry);
                for (unsigned slot = 0; slot < stagedObstacleParts.size() && !uploaded; ++slot)
                    uploaded = stagedObstacleParts[slot].uploadNext(stagedObstacleEffects[slot]);
                for (unsigned cable = 0; cable < 4 && !uploaded; ++cable)
                    if (!stagedCableMeshes[cable].vao && !stagedPodCables.meshes[cable].vertices.empty()) {
                        stagedCableMeshes[cable] = upload(stagedPodCables.meshes[cable]);
                        uploaded = true;
                    }
                for(size_t slot=0;slot<stagedDetailedOpponents.size()&&!uploaded;++slot) {
                    auto &visual=stagedDetailedOpponents[slot];if(!visual.available)continue;
                    const Track *tracks[]={&visual.pod.rightEngine,&visual.pod.leftEngine,&visual.pod.cockpit,
                        &visual.pod.rightSecondaryEngine,&visual.pod.leftSecondaryEngine};
                    for(unsigned p=0;p<5&&!uploaded;++p)uploaded=visual.parts[p].uploadNext(*tracks[p]);
                    for(unsigned p=0;p<3&&!uploaded;++p)uploaded=visual.shadows[p].uploadNext(visual.pod.shadows[p]);
                    for(unsigned p=0;p<2&&!uploaded;++p)uploaded=visual.plumeParts[p].uploadNext(visual.pod.plumes[p].geometry);
                    for(unsigned cable=0;cable<4&&!uploaded;++cable)
                        if(!visual.cableMeshes[cable].vao&&!visual.cables.meshes[cable].vertices.empty()) {
                            visual.cableMeshes[cable]=upload(visual.cables.meshes[cable]);uploaded=true;
                        }
                }
                for (size_t slot = 0; slot < stagedOpponents.size() && !uploaded; ++slot)
                    for (int lod = 0; lod < 2 && !uploaded; ++lod)
                        uploaded = stagedOpponentParts[slot][lod].uploadNext(stagedOpponents[slot].lod[lod]);
                if (!uploaded)
                    break;
            }
        } while (std::chrono::steady_clock::now() < deadline);
        if (!stagedFlamePart.ready(stagedFlames.asset.geometry))
            return;
        for (unsigned slot = 0; slot < stagedObstacleParts.size(); ++slot)
            if (!stagedObstacleParts[slot].ready(stagedObstacleEffects[slot]))
                return;
        for (unsigned cable = 0; cable < 4; ++cable)
            if (!stagedPodCables.meshes[cable].vertices.empty() && !stagedCableMeshes[cable].vao)
                return;
        for (size_t slot = 0; slot < stagedOpponents.size(); ++slot)
            for (int lod = 0; lod < 2; ++lod)
                if (!stagedOpponentParts[slot][lod].ready(stagedOpponents[slot].lod[lod]))
                    return;
        for(auto &visual:stagedDetailedOpponents)if(visual.available) {
            const Track *tracks[]={&visual.pod.rightEngine,&visual.pod.leftEngine,&visual.pod.cockpit,
                &visual.pod.rightSecondaryEngine,&visual.pod.leftSecondaryEngine};
            for(unsigned p=0;p<5;++p)if(!visual.parts[p].ready(*tracks[p]))return;
            for(unsigned p=0;p<3;++p)if(!visual.shadows[p].ready(visual.pod.shadows[p]))return;
            for(unsigned p=0;p<2;++p)if(!visual.plumeParts[p].ready(visual.pod.plumes[p].geometry))return;
            for(unsigned cable=0;cable<4;++cable)
                if(!visual.cables.meshes[cable].vertices.empty()&&!visual.cableMeshes[cable].vao)return;
        }
        if (stagedTextures.size() != stagedTrack.textures.size() ||
            !stagedPodReflectionCockpit.ready(stagedPod.reflectionCockpit)||
            !stagedPodShadowParts[0].ready(stagedPod.shadows[0])||!stagedPodShadowParts[1].ready(stagedPod.shadows[1])||!stagedPodShadowParts[2].ready(stagedPod.shadows[2])||
            !stagedWeatherPart.ready(stagedWeatherAsset)||
            stagedMeshes.size() != stagedTrack.meshes.size() ||
            !stagedPodParts[0].ready(stagedPod.rightEngine) ||
            !stagedPodParts[1].ready(stagedPod.leftEngine) || !stagedPodParts[2].ready(stagedPod.cockpit) ||
            !stagedPodParts[3].ready(stagedPod.rightSecondaryEngine) ||
            !stagedPodParts[4].ready(stagedPod.leftSecondaryEngine) ||
            !stagedBinderPart.ready(stagedBinder.geometry) || !stagedSmokePart.ready(stagedSmokeAsset) ||
            !stagedScrapePart.ready(stagedScrapeAsset.geometry) ||
            !stagedFireballPart.ready(stagedFireball.geometry) ||
            !stagedPlumeParts[0].ready(stagedPod.plumes[0].geometry) ||
            !stagedPlumeParts[1].ready(stagedPod.plumes[1].geometry) ||
            (!stagedInstruments.vertices.empty() && !stagedDashboardMesh.vao))
            return;
        for (auto &part : podParts)
            part.clear();
        podParts.swap(stagedPodParts);
        for(auto &part:podShadowParts)part.clear();
            podReflectionCockpit.clear();
        podShadowParts.swap(stagedPodShadowParts);
        std::swap(podReflectionCockpit,stagedPodReflectionCockpit);
        for (auto &part : plumeParts)
            part.clear();
        plumeParts.swap(stagedPlumeParts);
        plumes = std::move(stagedPod.plumes);
        plumeProfile = stagedPlumeProfile;
        for (auto &mesh : cableMeshes)
            destroy(mesh);
        cableMeshes.swap(stagedCableMeshes);
        podCables = std::move(stagedPodCables);
        stagedPodCables = {};
        podMotion = std::move(stagedPodMotion);
        localEngineEmitter = stagedLocalEngineEmitter;
        scrapeWidth = stagedPod.scrapeWidth;
        stagedPodMotion = {};
        stagedLocalEngineEmitter = {};
        binderAnchor = stagedBinderAnchor;
        binderPart.clear();
        std::swap(binderPart, stagedBinderPart);
        binder = std::move(stagedBinder);
        smokePart.clear();
        std::swap(smokePart, stagedSmokePart);
        smokeAsset = std::move(stagedSmokeAsset);
        scrapePart.clear();
        std::swap(scrapePart, stagedScrapePart);
        scrapeAsset = std::move(stagedScrapeAsset);
        fireballPart.clear();
        std::swap(fireballPart, stagedFireballPart);
        fireball.load(std::move(stagedFireball));
        fireballPalettes = std::move(stagedFireballPalettes);
        stagedFireball = {};
        stagedSmokeAsset = {};
        stagedBinder = {};
        binderPoses = stagedBinderPoses;
        stagedBinderPoses = {};
        podOffsets = stagedPodOffsets;
        seatedEye = stagedPod.seatedEye;
        throttlesOnPod = stagedPod.throttles;
        seatLift = stagedPod.seatLift;
        assemblyOffsets = stagedAssemblyOffsets;
        activePilot = loadingPilot;
        activeMirrored = loadingMirrored;
        sunRules=stagedSunRules;courseSuns=std::move(stagedCourseSuns);sunRenderer.publish();stagedSunArtwork.reset();
        lightRules=stagedLightRules;lightSprites=stagedLightSprites;lightRenderer.publish();stagedLightArtwork.reset();
        weatherRules=stagedWeatherRules;weatherConfig=stagedWeatherConfig;
        weatherPart.clear();std::swap(weatherPart,stagedWeatherPart);stagedWeatherAsset={};
        pilotNames = std::move(stagedPilotNames);
        destroy(dashboardMesh);
        std::swap(dashboardMesh, stagedDashboardMesh);
        radarArt=std::move(stagedRadarArt);radarRoute=std::move(stagedRadarRoute);
        raceHudArt=std::move(stagedRaceHudArt);
        glDeleteTextures(1,&raceHudTexture);raceHudTexture=raceHudArt?uploadTexture(raceHudArt->atlas):0;
        const Vec3 radarEye=seatedEye+podMotion.layout.cockpitOffset-podMotion.restOffsets[2];
        radarLocalEye=gameToVR(radarEye+Vec3{0,0,seatLift});
        destroy(radarMesh);radarMesh=upload(radarCockpitMesh(radarEye,seatLift));radarPublished=false;
        stagedInstruments = {};
        LOG("PLAYER_READY pilot=%d name=%s eye=%.4f,%.4f,%.4f lift=%.3f", activePilot,
            pilotNames[activePilot].c_str(), seatedEye.x, seatedEye.y, seatedEye.z, seatLift);
        LOG("POD_READY right=%zu left=%zu cockpit=%zu", podParts[0].meshes.size(), podParts[1].meshes.size(),
            podParts[2].meshes.size());
        LOG("BINDER_READY meshes=%zu textures=%zu beams=%d", binderPart.meshes.size(),
            binderPart.textures.size(), int(binderPoses[0].visible) + int(binderPoses[1].visible));
        stagedPod = {};
        for (auto &mesh : meshes)
            destroy(mesh);
        if (!textures.empty())
            glDeleteTextures(GLsizei(textures.size()), textures.data());
        meshes = std::move(stagedMeshes);
        translucentTrack.reserve(meshes.size());
        textures = std::move(stagedTextures);
        track = std::move(stagedTrack);
        for (auto &part : obstacleParts)
            part.clear();
        obstacleParts.swap(stagedObstacleParts);
        obstacleEffects.assets = std::move(stagedObstacleEffects);
        stagedObstacleEffects = {};
        flamePart.clear();
        std::swap(flamePart, stagedFlamePart);
        flames = std::move(stagedFlames);
        stagedFlames = {};
        trackEvents.breakEffect = [this](const TrackTrigger &trigger, const TrackTriggerActor &actor) {
            obstacleEffects.start(trigger, actor);
        };
        trackEvents.sound = [this](OriginalSoundRequest request) { raceAudioEvents.emit(request); };
        trackEvents.placedEffect = [this](const TrackTrigger &trigger) {
            return obstacleEffects.startPlaced(trigger, trackEffectTargetTransform(track, trigger.target));
        };
        trackEvents.quakeEffect = [this](const TrackTrigger &trigger, bool begin) {
            obstacleEffects.quake(trigger, begin ? trackFirstMeshCenter(track, trigger.target) : Vec3{}, begin);
        };
        trackEvents.replacementEffect = [this](const TrackTrigger &trigger, Vec3 movement) {
            obstacleEffects.replace(trigger, movement);
        };
        obstacleEffects.consumed = [this](uint32_t source) { trackEvents.created.erase(source); };
        obstacleEffects.rearm = [this](uint32_t source) {
            trackEvents.disabled.erase(source);
            trackEvents.created.erase(source);
        };
        trackEvents.prepare(track, stagedCourseAudio.planet);
        obstacleEffects.prepareAttachments(track, stagedCourseAudio.planet);
        size_t effectMeshCount = flamePart.meshes.size() * flames.instances.size();
        for (const auto &part : obstacleParts)
            effectMeshCount += part.meshes.size();
        for (const auto &instance : obstacleEffects.attachments)
            effectMeshCount += obstacleParts[instance.slot].meshes.size();
        effectMeshCount += obstacleEffects.replacements.size() *
                           std::max(obstacleParts[3].meshes.size(), obstacleParts[4].meshes.size());
        translucentTrack.reserve(meshes.size() + effectMeshCount);
        collision = std::move(stagedCollision);
        if (collision) {
            collision->setSceneFlags(trackEvents.flags);
            collision->globalTriggers = trackEvents.specialHead != 0;
            collision->trigger = [this](uint32_t mesh, Vec3 current, Vec3 previous, float speed,
                                        bool local, unsigned lap, const TrackImpactCallback &impact,
                                        const TrackTriggerActor &actor) {
                trackEvents.process(track, mesh, current, previous, speed, local, lap, impact, actor);
            };
        }
        practiceVehicle = std::move(stagedVehicle);
        raceField = std::move(stagedRaceField);
        raceError = std::move(stagedRaceError);
        courseAudio = std::move(stagedCourseAudio);
        voiceAssets = std::move(stagedVoiceAssets);
        raceVoices = voiceAssets ? std::make_unique<RaceVoiceController>(voiceAssets) : nullptr;
        shopVoices.bind(voiceAssets);
        audioCourseModel = trackCatalog[loadingIndex].model;
        for (auto &pod : opponentParts)
            for (auto &part : pod)
                part.clear();
        opponentParts = std::move(stagedOpponentParts);
        stagedOpponentParts.clear();
        stagedOpponents.clear();
        for(auto &pod:detailedOpponents)pod.clear();
        detailedOpponents=std::move(stagedDetailedOpponents);
        stagedDetailedOpponents.clear();
        LOG("RACE_ASSETS_READY racers=%zu", raceField ? raceField->size() : 0);
        if (fieldRacing && !raceField) {
            fieldRacing = false;
            timedDriving = false;
        }
        vehicle = fieldRacing ? raceField->localVehicle() : practiceVehicle.get();
        drivingError = std::move(stagedDrivingError);
        if (!vehicle) {
            driving = false;
            timedDriving = false;
        }
        stagedMeshes.clear();
        stagedTextures.clear();
        stagingTrack = false;
        if (!loaded) {
            menuPage = 0;
            selected = 0;
        }
        loaded = true;
        reloadTrack = false;
        activeRaceOptions=loadingRaceOptions;
        resetPosition();
        activeTrackIndex=loadingIndex;activeCareerRevision=loadingCareerRevision;activeGameRevision=loadingRevision;
        activeProfileIdentity=loadingProfileIdentity;activeTournament=loadingTournament;
        status =
            std::string(trackCatalog[loadingIndex].name) + (activeMirrored ? " (mirrored)" : "") + " loaded";
        LOG("TRACK_READY model=%u meshes=%zu triangles=%zu textures=%zu collision_triangles=%zu",
            trackCatalog[loadingIndex].model, meshes.size(), track.triangles, textures.size(),
            track.collision.size());
    } catch (const std::exception &e) {
        discardStagedTrack();
        status = std::string("Track load failed: ") + e.what();
        LOG("%s", status.c_str());
    }
}
bool App::button(XrAction a) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    if (settings.leftHanded) {
        if (a == accept) a = repairAction;
        else if (a == repairAction) a = accept;
        else if (a == back) a = titleCreditsAction;
        else if (a == titleCreditsAction) a = back;
        else if (a == tauntAction) a = leftClick;
        else if (a == leftClick) a = tauntAction;
    }
    gi.action = a;
    XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
    XR(xrGetActionStateBoolean(session, &gi, &state));
    return state.isActive && state.currentState;
}
XrVector2f App::axis(int hand) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    gi.action = stick;
    gi.subactionPath = hands[settings.mappedHand(hand)];
    XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
    XR(xrGetActionStateVector2f(session, &gi, &state));
    return state.isActive ? state.currentState : XrVector2f{};
}
float App::analog(XrAction a, int hand) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    gi.action = a;
    gi.subactionPath = hands[settings.mappedHand(hand)];
    XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
    XR(xrGetActionStateFloat(session, &gi, &state));
    return state.isActive ? state.currentState : 0;
}
#if RQ_VIDEO_CAPTURE
static int64_t hapticTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
void App::updateCaptureHaptics() {
    if (!focused || !session) {
        captureHaptics = {};
        return;
    }
    const int ms=captureHaptics.poll(hapticTimeMs(),capture.active(),capture.firstWritten.load(),capture.saved);
    if (!ms) return;
    XrHapticVibration pulse{XR_TYPE_HAPTIC_VIBRATION};
    pulse.duration=ms*1000000LL;
    pulse.frequency=XR_FREQUENCY_UNSPECIFIED;
    pulse.amplitude=.9f;
    XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
    info.action=haptic;
    for (int hand=0;hand<2;++hand) {
        info.subactionPath=hands[hand];
        xrApplyHapticFeedback(session,&info,reinterpret_cast<XrHapticBaseHeader *>(&pulse));
    }
}
#endif
// The original's effects for the step the player's pod has just taken.
void App::stepForces(float steering, double dt) {
    forceFeedback.settings = settings.force;
    forceSteeringRate += ((steering - forceSteering) / float(dt) - forceSteeringRate) * .2f;
    forceSteering = steering;
    forceFeedback.step(vehicle->forcePod(), vehicle->takeForceEvents(), dt);
    if (timedDriving && vehicle->race().finished())
        forceFeedback.stopAll();
}
bool App::forcesLive() const {
    if (!focused || !session || !loaded || !driving || !vehicle || !settings.force.enabled || menuFade.busy() ||
        (timedDriving && vehicle->race().finished()))
        return false;
    // A LAN race carries on behind the menu, and so do its forces, as on the PC.
    return !menu || (lanRacing && lanPage == LanPage::None);
}
void App::updateForces(XrTime time, bool allowed) {
    const bool live = allowed && forcesLive();
    if (live != forceLive) {
        forceFeedback.settings = settings.force;
        if (live)
            forceFeedback.stop(ForceEffect::AutoCenter);
        else
            forceFeedback.stopAll(true); // 0x4456b0: a paused stick only centres itself.
        forceLive = live;
    }
    const auto feel = live ? forceFeedback.feel(forceSteering, forceSteeringRate) : std::array<ForceFeel, 2>{};
    for (int hand = 0; hand < 2; ++hand) {
        const bool on = feel[hand].amplitude >= .01f, was = forceSent[hand].amplitude > 0;
        if (!session || (!on && !was))
            continue;
#if RQ_VIDEO_CAPTURE
        if (captureHaptics.busy(hapticTimeMs()))
            continue;
#endif
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
        info.action = haptic;
        info.subactionPath = hands[hand];
        if (!on) {
            xrStopHapticFeedback(session, &info);
            forceSent[hand] = {};
            continue;
        }
        // Each pulse outlasts the gap to the next one, so a steady force has no seams.
        const bool same = std::abs(feel[hand].amplitude - forceSent[hand].amplitude) < .01f &&
                          std::abs(feel[hand].frequency - forceSent[hand].frequency) < 1;
        if (same && time - forceSentAt[hand] < 40000000)
            continue;
        XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
        vibration.duration = 100000000;
        vibration.frequency = feel[hand].frequency > 0 ? feel[hand].frequency : XR_FREQUENCY_UNSPECIFIED;
        vibration.amplitude = feel[hand].amplitude;
        xrApplyHapticFeedback(session, &info, reinterpret_cast<XrHapticBaseHeader *>(&vibration));
        forceSent[hand] = feel[hand];
        forceSentAt[hand] = time;
    }
}
void App::feedback() {
    handPulse(settings.mappedHand(1));
}
void App::handPulse(int hand) {
    if (!session)
        return;
#if RQ_VIDEO_CAPTURE
    if (captureHaptics.busy(hapticTimeMs()))
        return;
#endif
    XrHapticActionInfo ai{XR_TYPE_HAPTIC_ACTION_INFO};
    ai.action = haptic;
    ai.subactionPath = hands[hand];
    XrHapticVibration vib{XR_TYPE_HAPTIC_VIBRATION};
    vib.duration = 20000000;
    vib.frequency = XR_FREQUENCY_UNSPECIFIED;
    vib.amplitude = .2f;
    xrApplyHapticFeedback(session, &ai, reinterpret_cast<XrHapticBaseHeader *>(&vib));
}
void App::readCareerState(PreparedTrack &ready,const std::string &executable,const std::string &legacyPath,const std::string &namedPath) {
    ready.careerRules=readCareerRules(executable);ready.careerCatalog=readCareerUpgrades(executable);
    ready.namedCareer=readOrMigrateNamedCareerSave(namedPath,legacyPath,ready.careerRules);
    ready.career=ready.namedCareer->runtime(ready.careerRules);
}
void App::adoptNamedCareer(NamedCareerSave next,bool changedProfile) {
    const bool first=!namedCareer;
    if(changedProfile) {
        cancelProfilePointer();
        cancelCareerLaunch();cancelFreeLaunch();clearProfileEntry();confirmedCareerProfile.reset();confirmedNamedProfile=0;
        vehicleIntroActive=false;vehicleIntroRequest.reset();clearVehicleIntroAssets();
        tauntActive=false;pendingTauntAction=0;clearTauntAssets();
        originalHub=false;originalHubContext.reset();originalHubPanelReady=false;
        frontCareerSelection.reset();frontUpgradeSlot.reset();hubDirectInspection=false;
        pendingMenuAction.reset();menuFade={};careerActive=false;careerRun.reset();raceResults=false;
        careerPage=menu=true;shopPage=recordsPage=namePage=false;menuPage=0;selected=1;
        const bool tournament=careerSelection.tournament;careerSelection={};careerSelection.tournament=tournament;careerShop.reset();pendingCareerShop.reset();pendingDroidDeparture.reset();
        ++careerLoadRevision;reloadTrack=true;loadAttempted=false;simulationTime=0;
    }
    if(first)junkyards.clear();
    namedCareer=std::move(next);careerSelection.slot=0;careerSelection.profileId=namedCareer->selectedProfile();
    careerSave=namedCareer->runtime(careerRules);careerPilot=careerSave->profile(0).pilot;
    lastPanel.clear();renderedPanelContext=-1;
}
NamedCareerSave App::commitNamedRuntime(const std::string &path,NamedCareerToken token,const CareerSave &snapshot) {
    try{return commitNamedCareerRuntime(path,token,snapshot);}
    catch(...) {
        // A directory-sync error may occur after the atomic rename. Recognize
        // this exact committed image on retry; never overwrite a different one.
        const auto failure=std::current_exception();
        try {
            auto current=readNamedCareerSave(path);
            if(current.selectedProfile()==token.profile&&current.generation()>token.generation&&current.snapshot().runtime.encode()==snapshot.encode())return current;
        }catch(...){}
        std::rethrow_exception(failure);
    }
}
bool App::namedChangeAllowed() const {
    return namedCareer&&namedContextValid()&&!pendingCareerSave&&!careerWrite.valid()&&!vehicleIntroOpen()&&!tauntOpen()&&!menuFade.busy()&&
       !(careerActive&&vehicle&&!vehicle->race().finished());
}
bool App::commitNamedChange(NamedCareerSave candidate,const char *message) {
    if(!namedChangeAllowed())return false;
    try {
        const auto expected=namedCareer->generation(),id=candidate.selectedProfile();
        const auto path=namedCareerPath();auto result=std::make_shared<std::optional<NamedCareerSave>>();
        pendingNamedSelection=id;pendingCareerSave=careerSave;namedWriteResult=result;
        careerWrite=std::async(std::launch::async,[path,candidate=std::move(candidate),expected,result]() mutable {
            try{writeNamedCareerSave(path,candidate,expected);}
            catch(...) {const auto failure=std::current_exception();auto disk=readNamedCareerSave(path);if(disk.encode()!=candidate.encode())std::rethrow_exception(failure);}
            *result=std::move(candidate);
        });
        careerMessage=message;lastPanel.clear();return true;
    }catch(const std::exception &e) {
        pendingNamedSelection.reset();pendingCareerSave.reset();namedWriteResult.reset();careerMessage="Couldn't change racer. Try again.";
        LOG("NAMED_SELECT_ERROR %s",e.what());return false;
    }
}
bool App::selectNamedCareer(uint64_t id) {
    if(!namedChangeAllowed())return false;
    try {
        auto candidate=*namedCareer;candidate.select(id);if(id==careerSelection.profileId)return true;
        return commitNamedChange(std::move(candidate),"Changing racer...");
    }catch(const std::exception &e){careerMessage=e.what();lastPanel.clear();return false;}
}
bool App::createNamedCareer(const std::string &name) {
    if(!namedChangeAllowed())return false;
    try {
        auto candidate=*namedCareer;const auto id=candidate.create(careerRules,name);candidate.select(id);
        return commitNamedChange(std::move(candidate),"Creating racer...");
    }catch(const std::exception &e){careerMessage=e.what();lastPanel.clear();return false;}
}
bool App::removeNamedCareer(NamedCareerToken confirmation) {
    if(!namedChangeAllowed()||!confirmation.profile||confirmation.profile!=careerSelection.profileId||confirmation.generation!=namedCareer->generation())return false;
    try {
        auto candidate=*namedCareer;candidate.remove(confirmation.profile);
        return commitNamedChange(std::move(candidate),"Removing racer...");
    }catch(const std::exception &e){careerMessage=e.what();lastPanel.clear();return false;}
}
std::string App::profileMenuKey() const {
    return gameRevision+":"+std::to_string(namedCareer?namedCareer->generation():0)+":"+std::to_string(careerSelection.profileId)+":"+std::to_string(careerSelection.tournament)+":"+std::to_string(careerSelection.slot)+":"+
        std::to_string(selected)+":"+std::to_string(profilePressedAction)+":"+std::to_string(profileFirst)+":"+std::to_string(bool(pendingCareerSave))+":"+
        std::to_string(profileRemoveConfirmation?profileRemoveConfirmation->profile:0)+":"+careerMessage+
        (namePage?":name:"+std::to_string(creatingNamedProfile)+":"+nameDraft+":"+std::to_string(typedNames()?999u:nameCharacter):std::string{});
}
std::string App::profileMenuDataKey() const {
    return gameRevision+":"+std::to_string(namedCareer?namedCareer->generation():0)+":"+std::to_string(careerSelection.profileId)+":"+std::to_string(careerSelection.tournament)+":"+std::to_string(careerSelection.slot)+":"+
        std::to_string(profileFirst)+":"+std::to_string(profileRemoveConfirmation?profileRemoveConfirmation->profile:0)+":"+
        std::to_string(profileRemoveConfirmation?profileRemoveConfirmation->generation:0)+
        (namePage?":name:"+std::to_string(creatingNamedProfile)+":"+nameDraft+":"+std::to_string(typedNames()?999u:nameCharacter):std::string{});
}
FrontendProfileView App::profileMenuView() const {
    FrontendProfileView view;
    if(namedCareer)for(const auto &p:namedCareer->profiles())view.entries.push_back({p.id,p.profile.name});
    else if(careerSave)for(unsigned slot=0;slot<4;++slot)view.entries.push_back({slot+1,careerSave->profile(slot).name});
    view.active=namedCareer?careerSelection.profileId:careerSelection.slot+1;view.selected=unsigned(std::max(0,selected));view.first=std::min(profileFirst,unsigned(view.entries.size()));
    view.pending=bool(pendingCareerSave);view.status=careerMessage;
    view.pressed=profilePressedAction;
    if(namePage) {
        const char c=activeNameCharacters()[nameCharacter];
        const auto character=c==' '?std::string("SPACE"):c>='a'&&c<='z'?"lower "+std::string(1,c):c>='A'&&c<='Z'?"upper "+std::string(1,c):std::string(1,c);
        view.nameEntry=FrontendProfileNameEntry{nameDraft,typedNames()?std::string{}:character};
    }
    if(profileRemoveConfirmation&&namedCareer) {
        const auto p=namedCareer->profile(profileRemoveConfirmation->profile);view.removeName=p.name.empty()?"Unnamed racer "+std::to_string(profileRemoveConfirmation->profile):p.name;
    }return view;
}
void App::focusProfileConfirmation() {
    const auto entries=namedCareer->profiles();
    profileFirst=0;
    for(unsigned i=12;i<entries.size();++i)
        if(entries[i].id==careerSelection.profileId)profileFirst=i-11;
    selected=int(entries.size())+(careerSelection.profileId?3:0);
}
void App::openProfileMenu() {
    if(!namedCareer||pendingCareerSave||!namedContextValid()||(careerActive&&vehicle&&!vehicle->race().finished()))return;
    titlePage=false;cancelProfilePointer();
    clearProfileEntry();originalHub=false;originalHubContext.reset();frontCareerSelection.reset();frontUpgradeSlot.reset();
    menu=careerPage=profilePage=true;shopPage=recordsPage=namePage=raceResults=false;menuPage=0;
    creatingNamedProfile=false;profileRemoveConfirmation.reset();profileAssetsError.clear();focusProfileConfirmation();
    profilePublishedKey.clear();profilePublishedDataKey.clear();lastPanel.clear();renderedPanelContext=-1;
}
bool App::profilePointerInput(const std::array<int,2> &rows,const std::array<bool,2> &down,const std::array<bool,2> &pressed) {
    if(!profileMenuOpen()||namePage||!focused||placePanel||placeFront||menuFade.busy()||!profileInputReady()||
       !namedCareer||!namedContextValid()||pendingCareerSave||careerWrite.valid()||pendingNamedSelection) {
        cancelProfilePointer();return false;
    }
    if(profilePressedHand>=0) {
        if(profilePressedPage!=profileMenuDataKey()||selected!=profilePressedAction||
           size_t(profilePressedRow)>=profileActions.size()||profileActions[profilePressedRow]!=profilePressedAction) {
            cancelProfilePointer();return false;
        }
        const unsigned hand=unsigned(profilePressedHand);const int row=profilePressedRow;
        if(down[hand])return false;
        cancelProfilePointer();
        if(rows[hand]==row&&selectPointerOption(row))return true;
        frontMenuSounds.emit(originalMenuSound(84));return false;
    }
    for(unsigned hand=0;hand<2;++hand)if(pressed[hand]&&down[hand]&&selectPointerOption(rows[hand])) {
        const int count=int(namedCareer->profiles().size());
        if(!profileRemoveConfirmation&&(selected<count||selected>=count+4))return true;
        profilePressedHand=int(hand);profilePressedRow=rows[hand];profilePressedAction=selected;profilePressedPage=profileMenuDataKey();break;
    }
    return false;
}
void App::changeProfileMenu(int direction,bool activate) {
    if(!profileMenuOpen()||!namedCareer||!namedContextValid()||pendingCareerSave||!profileInputReady())return;
    if(!activate){moveMenuFocus(direction,0);return;}
    cancelProfilePointer();
    const int profileCount=int(namedCareer->profiles().size());
    // Original ButtonProc emits84 after the parent callback. In particular,
    // Back/OK still click, and a dialog's No button is not an Escape event.
    struct Click {
        App &owner;bool button;
        ~Click(){if(button)owner.frontMenuSounds.emit(originalMenuSound(84));}
    } click{*this,bool(profileRemoveConfirmation)||(selected>=profileCount&&selected<profileCount+4)};
    if(profileRemoveConfirmation) {
        const bool accepted=selected==0;
        if(accepted)removeNamedCareer(*profileRemoveConfirmation);
        else {profileRemoveConfirmation.reset();selected=int(namedCareer->profiles().size()+1);}
        lastPanel.clear();return;
    }
    const auto profiles=namedCareer->profiles();const auto count=int(profiles.size());
    if(selected==count+4||selected==count+5) {
        if(!profileAssets||!frontendProfileScrollVisible(profileAssets->fonts,profileMenuView()))return;
        profileFirst=frontendProfileScrollStep(unsigned(count),profileFirst,selected==count+4?-1:1);
        frontMenuSounds.emit(originalMenuSound(72));lastPanel.clear();return;
    }
    if(selected>=0&&selected<count) {selectNamedCareer(profiles[selected].id);frontMenuSounds.emit(originalMenuSound(84));}
    else if(selected==count) {creatingNamedProfile=true;namePage=true;nameDraft.clear();nameCharacter=0;selected=0;careerMessage.clear();}
    else if(selected==count+1) {
        if(!careerSelection.profileId)careerMessage="Choose a racer first.";
        else {profileRemoveConfirmation=namedCareer->snapshot().token;selected=int(frontendDialogInitialFocus(2));}
    }else if(selected==count+2) {profilePage=careerPage=false;if(titleEntry)openTitle();else selected=23;}
    else if(selected==count+3) {
        if(!careerSelection.profileId)careerMessage="Choose or create a racer first.";
        else {profilePage=false;confirmCareerProfile();}
    }lastPanel.clear();
}
void App::openTitle(bool restart) {
    if(pendingCareerSave||careerWrite.valid()||(careerActive&&vehicle&&!vehicle->race().finished()))return;
    cancelCareerLaunch();cancelFreeLaunch();clearProfileEntry();cancelTitlePointer();cancelProfilePointer();
    titlePage=titleVisited=true;titleSettings=pauseSettings=false;titleState.pendingDialog=0;
    if(restart){titleTimeline={};titleAlternate=false;}
    menu=true;menuPage=0;selected=0;
    profilePage=careerPage=shopPage=recordsPage=namePage=raceResults=false;
    originalHub=false;originalHubContext.reset();frontCareerSelection.reset();frontUpgradeSlot.reset();
    pendingMenuAction.reset();if(menuFade.phase!=FrontendSceneFade::Phase::Loading)menuFade={};simulationTime=0;lastPanel.clear();
}
bool App::toggleTitleCredits() {
    if(!titleOpen()||!focused||placePanel||placeFront||menuFade.busy()||titleState.pendingDialog||!titleInputReady())return false;
    cancelTitlePointer();titleAlternate=!titleAlternate;lastPanel.clear();return true;
}
void App::referenceAndCreditsInput(bool y,bool modifier,bool referenceChanged) {
    // Meta owns system recentering. Y only retains the title-screen credits chord.
    if(referenceChanged&&settings.steeringMode!=6)tiltSteering.reset();
    if(y&&!prevTitleCredits&&modifier&&titleOpen()&&!titleSettings)toggleTitleCredits();
    prevTitleCredits=y;
}
bool App::titlePointerInput(const std::array<int,2> &rows,const std::array<bool,2> &down,const std::array<bool,2> &pressed) {
    if(!titleOpen()||titleAlternate||!focused||placePanel||placeFront||menuFade.busy()||!titleInputReady()||pendingCareerSave||careerWrite.valid()) {
        cancelTitlePointer();return false;
    }
    if(titlePressedHand>=0) {
        if(titlePressedPage!=titleDataKey()||selected!=titlePressedRow) {cancelTitlePointer();return false;}
        const unsigned hand=unsigned(titlePressedHand);const int row=titlePressedRow;
        if(down[hand])return false;
        cancelTitlePointer();
        // Original ButtonProc plays84 even when released outside. Successful
        // activation emits it through changeTitle, after the parent callback.
        if(rows[hand]==row&&selectPointerOption(row))return true;
        frontMenuSounds.emit(originalMenuSound(84));return false;
    }
    for(unsigned hand=0;hand<2;++hand)if(pressed[hand]&&down[hand]&&selectPointerOption(rows[hand])) {
        titlePressedHand=int(hand);titlePressedRow=rows[hand];titlePressedPage=titleDataKey();break;
    }
    return false;
}
void App::changeTitle(bool back) {
    if(!titleOpen())return;
    cancelTitlePointer();
    if(titleAlternate){if(back){titleAlternate=false;lastPanel.clear();}return;}
    if(back) {
        if(titleState.pendingDialog){titleState.advance(100,frontendDialogEvent(19,0).result,false);selected=titleDialogOrigin;frontMenuSounds.emit(originalMenuSound(77));}
        return;
    }
    if(!titleError.empty()){titleError.clear();titlePublishedKey.clear();return;}
    if(!titleInputReady()||pendingCareerSave||careerWrite.valid())return;
    FrontendStartRequest request;
    if(titleState.pendingDialog) {
        const unsigned result=titleState.pendingDialog==16?unsigned(selected):0;
        request=titleState.advance(100,result,false);selected=titleDialogOrigin;
        if(request.quit)quitRequested=true;
    }else {
        if(selected<0||size_t(selected)>=titleActions.size())return;
        request=titleState.advance(1000,unsigned(titleActions[selected]),true);
        if(request.page==0x2736) {
            if(beginOriginalEntry(titleState.tournament))titleEntry=true;
        }else if(request.page==0x186a5) {
            openLan();return;
        }else if(request.page==21) {
            titlePage=false;titleSettings=true;pauseSettings=false;menuPage=0;selected=26;lastPanel.clear();
        }else if(request.dialog){titleDialogOrigin=selected;selected=int(frontendDialogInitialFocus(request.dialog==16?2:1));}
    }
    frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();
}
void App::maybeLoadTitle(float dt) {
    if(!titleOpen()||!profileAssets||profileAssetsRevision!=importRevision()||gameRevision.empty())return;
    try {
        if(titleAssetsRevision!=gameRevision) {
            titleAssetsRevision=gameRevision;titlePublishedKey.clear();titlePublishedDataKey.clear();titleLabels.reset();titleError.clear();titleStaging.reset();
            glDeleteTextures(8,titleTextures.data());titleTextures={};glDeleteTextures(2,titleMarkTextures.data());titleMarkTextures={};
            if(titleControlsHighlight){glDeleteTextures(1,&titleControlsHighlight);titleControlsHighlight=0;}
        }
        const auto key=titleKey();
        if(titleJob.valid()) {
            if(titleJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try {auto prepared=titleJob.get();if(titleJobKey==key){titleStaging=std::move(prepared);titleUpload=0;}}
            catch(const std::exception &e){if(titleJobKey==key)throw;LOG("TITLE_OBSOLETE_FAILURE %s",e.what());}
        }
        if(titleStaging) {
            if(titleJobKey!=key)titleStaging.reset();
            else {
                // One texture per frame; subsequent focus changes reuse original sprites and marks.
                while(titleUpload<13) {
                    const unsigned index=titleUpload++;
                    if(index<8) {
                        if(titleTextures[index])continue;
                        titleTextures[index]=uploadTexture(profileAssets->title.sprites[index],false);return;
                    }
                    if(index==8) {
                        const auto &image=titleStaging->controls.texture;
                        if(!titleControls)titleControls=uploadTexture(Texture{},false);
                        // Shared GPU storage no longer represents the published action map.
                        // Back/focus may invalidate this staging result before publication.
                        titlePublishedKey.clear();titlePublishedDataKey.clear();
                        glBindTexture(GL_TEXTURE_2D,titleControls);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());return;
                    }
                    if(index==9) {
                        const auto &image=titleStaging->controls.highlight;
                        if(!titleControlsHighlight)titleControlsHighlight=uploadTexture(Texture{},false);
                        glBindTexture(GL_TEXTURE_2D,titleControlsHighlight);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());return;
                    }
                    if(index<12) {
                        if(titleMarkTextures[index-10])continue;
                        titleMarkTextures[index-10]=uploadTexture(titleStaging->marks[index-10],false);return;
                    }
                    if(titleStaging->dialog) {
                        const auto &image=titleStaging->dialog->texture;
                        if(!titleDialogTexture)titleDialogTexture=uploadTexture(Texture{},false);
                        glBindTexture(GL_TEXTURE_2D,titleDialogTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());return;
                    }
                }
                titleLabels=std::move(titleStaging->labels);titleHitRects=std::move(titleStaging->controls.hitRects);titleActions=std::move(titleStaging->controls.actions);
                titleDialogRects=titleStaging->dialog?std::move(titleStaging->dialog->hitRects):std::vector<std::array<int,4>>{};
                titleStaging.reset();titlePublishedKey=key;titlePublishedDataKey=titleDataKey();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;
            }
        }
        if(titleInputReady()&&focused&&!placePanel&&!placeFront&&!menuFade.busy()&&!titleState.pendingDialog)titleTimeline.advance(dt);
        if(titlePublishedKey==key||!titleError.empty())return;
        const auto assets=profileAssets;const auto labels=titleLabels;const unsigned focus=unsigned(std::clamp(selected,0,4)),dialog=titleState.pendingDialog;
        const auto directory=labels?std::string{}:javaString("getGamePath");if(!labels&&directory.empty())return;
        const bool alternate=titleAlternate;const int pressed=titlePressedRow;const bool marks=!titleMarkTextures[0];const unsigned controlFocus=dialog?unsigned(titleDialogOrigin):focus;titleJobKey=key;
        titleJob=std::async(std::launch::async,[assets,labels,directory,focus,controlFocus,dialog,marks,alternate,pressed] {
            TitlePrepared result;result.labels=labels?*labels:readFrontendStartLabels(directory+"/../../swep1rcr.exe");
            result.controls=renderFrontendStartPanel(*assets,result.labels,{},std::min(controlFocus,4u),alternate,1,dialog?-1:pressed);
            if(marks)for(unsigned i=0;i<2;++i) {
                FrontendTitleFrame frame;frame.overlays[i]=true;
                result.marks[i]=renderFrontendStartPanel(*assets,result.labels,frame,0,false,i+2).texture;
            }
            if(dialog) {
                const auto &heading=dialog==16?std::string{}:result.labels.noNetworkTitle;
                const auto message=dialog==16?result.labels.quitPrompt:std::string("Multiplayer is not available in this build.");
                const std::vector<std::string> options=dialog==16?std::vector<std::string>{assets->labels.yes,assets->labels.no}:std::vector<std::string>{result.labels.noNetworkOk};
                result.dialog=renderFrontendDialogPanel(*assets,heading,message,options,focus,pressed);
            }
            return result;
        });
    }catch(const std::exception &e){titleError=(settings.leftHanded ? "Couldn't load original title menu. Press X to retry." : "Couldn't load original title menu. Press A to retry.");LOG("TITLE_FAILED %s",e.what());}
}
void App::drawTitle(const Mat4 &localPV) {
    const auto saved=panelMesh.effect;glDisable(GL_DEPTH_TEST);
    const auto frame=titleTimeline.frame(11,titleAlternate);
    for(const auto &sprite:frame.sprites) {
        const auto &image=profileAssets->title.sprites.at(sprite.slot-77);
        const float w=image.width*sprite.sx,h=image.height*sprite.sy;
        const float left=std::max(0.f,float(sprite.x)),top=std::max(0.f,float(sprite.y));
        const float right=std::min(640.f,sprite.x+w),bottom=std::min(480.f,sprite.y+h);
        if(right<=left||bottom<=top)continue;
        glUniform1i(frontendCropLocation,1);
        glUniform4f(frontendRectLocation,(left-sprite.x)/w,(top-sprite.y)/h,(right-sprite.x)/w,(bottom-sprite.y)/h);
        Mat4 scale;scale.m[0]=(right-left)/640;scale.m[5]=(bottom-top)/640;
        const Vec3 center{((left+right)*.5f/640-.5f)*1.7f,(.5f-(top+bottom)*.5f/480)*1.275f,0};
        panelMesh.effect={};panelMesh.effect.smoke=true;panelMesh.effect.alpha=sprite.colour[3]/255.f;panelMesh.effect.resolution={1,1};
        panelMesh.effect.colour={sprite.colour[0]/255.f,sprite.colour[1]/255.f,sprite.colour[2]/255.f};
        drawFrontendOverlay(titleTextures[sprite.slot-77],localPV*panelPose*Mat4::translation(center)*scale);
    }
    glUniform1i(frontendCropLocation,0);panelMesh.effect={};Mat4 size;size.m[5]=.75f;
    // Owned ShowConfirmDialog hides the parent page; background/logo sprites
    // are independent, but its labels/buttons must not bleed through a modal.
    if(!titleState.pendingDialog) {
        if(titleControls&&titlePublishedDataKey==titleDataKey()) {
            drawFrontendOverlay(titleControls,localPV*panelPose*size);
            if(titleControlsHighlight) {
                panelMesh.effect={};panelMesh.effect.smoke=true;
                panelMesh.effect.alpha=originalWidgetShimmerAlpha/255.f;panelMesh.effect.resolution={1,1};
                panelMesh.effect.colour={1,1,1};
                drawFrontendOverlay(titleControlsHighlight,localPV*panelPose*size);panelMesh.effect={};
            }
        }
        for(unsigned i=0;i<2;++i)if(frame.overlays[i]&&titleMarkTextures[i])drawFrontendOverlay(titleMarkTextures[i],localPV*panelPose*size);
    }
    if(titleDialogTexture){
        if(!titleError.empty())drawFrontendOverlay(titleDialogTexture,localPV*panelPose);
        else if(titleState.pendingDialog&&titleInputReady())drawFrontendOverlay(titleDialogTexture,localPV*panelPose*size);
    }
    panelMesh.effect=saved;
}
namespace {
std::string pcDisplayName(std::string value) {
    for(char &ch:value)if(static_cast<unsigned char>(ch)<32||ch==127)ch=' ';
    return value.empty()?"Unnamed PC racer":value;
}
}
std::vector<App::PcChoice> App::pcChoices() const {
    std::vector<PcChoice> choices;
    if(lanPage!=LanPage::None){choices.resize(lanChoices().size(),{PcChoice::Back});return choices;}
    if(pcFiles)for(unsigned i=pcImportFirst;i<pcFiles->racers.size()&&i<pcImportFirst+2;++i)choices.push_back({PcChoice::Racer,i});
    if(pcImportFirst)choices.push_back({PcChoice::Previous});
    if(pcFiles&&pcImportFirst+2<pcFiles->racers.size())choices.push_back({PcChoice::Next});
    choices.push_back({PcChoice::Scan});choices.push_back({PcChoice::Back});return choices;
}
std::string App::pcDataKey() const {
    if(lanPage!=LanPage::None)return lanDataKey();
    return gameRevision+":"+std::to_string(namedCareer?namedCareer->generation():0)+":"+std::to_string(careerSelection.profileId)+":"+
        std::to_string(pcRequestedTicket)+":"+std::to_string(pcImportFirst)+":"+std::to_string(bool(pcFiles))+":"+
        std::to_string(pcScanJob.valid())+":"+std::to_string(bool(pendingCareerSave));
}
std::string App::pcPanelText() const {
    if(lanPage!=LanPage::None)return lanPanelText();
    std::ostringstream text;text<<"PC RACERS\nRacer progress and parts\n";
    if(!pcImportMessage.empty())text<<pcImportMessage<<"\n";
    else if(!pcScanError.empty())text<<pcScanError<<"\n";
    else if(!pcFiles)text<<"Looking for PC racers...\n";
    else if(pcFiles->racers.empty())text<<"No PC racers found\n";
    else text<<pcFiles->racers.size()<<" PC racer"<<(pcFiles->racers.size()==1?"":"s")<<" found\n";
    const auto choices=pcChoices();
    for(unsigned i=0;i<choices.size();++i) {
        text<<(int(i)==selected?"> ":"  ");const auto &choice=choices[i];
        if(choice.kind==PcChoice::Racer)text<<"Import "<<pcDisplayName(pcFiles->racers.at(choice.index).profile.name);
        else if(choice.kind==PcChoice::Previous)text<<"Earlier racers";
        else if(choice.kind==PcChoice::Next)text<<"More racers";
        else if(choice.kind==PcChoice::Scan)text<<"Scan again";
        else text<<"Back to Game Files";
        text<<"\n";
    }
    return text.str();
}
void App::scanPcImport() {
    if(pendingCareerSave||careerWrite.valid())return;
    ++pcRequestedTicket;pcFiles.reset();pcScanError.clear();pcImportMessage.clear();pcImportFirst=0;
    pcPanelPublishedDataKey.clear();lastPanel.clear();
}
void App::openPcImport() {
    if(pendingCareerSave||careerWrite.valid())return;
    cancelCareerLaunch();cancelFreeLaunch();pcImportPage=true;titlePage=false;menu=true;menuPage=4;selected=0;
    profilePage=careerPage=shopPage=recordsPage=namePage=raceResults=false;
    scanPcImport();renderedPanelContext=-1;
}
void App::closePcImport() {
    if(lanPage!=LanPage::None){backLan();return;}
    if(pendingNamedSelection||pcImportSaving)return;
    pcImportPage=false;menu=true;menuPage=4;selected=49;lastPanel.clear();renderedPanelContext=-1;
}
void App::changePcImport(bool activate) {
    if(!activate||!pcInputReady()||pendingCareerSave||careerWrite.valid())return;
    const auto choices=pcChoices();if(selected<0||size_t(selected)>=choices.size())return;
    const auto choice=choices[selected];
    if(choice.kind==PcChoice::Back){closePcImport();return;}
    if(choice.kind==PcChoice::Scan){scanPcImport();selected=0;return;}
    if(choice.kind==PcChoice::Previous||choice.kind==PcChoice::Next) {
        pcImportFirst=choice.kind==PcChoice::Previous?(pcImportFirst>=2?pcImportFirst-2:0):pcImportFirst+2;
        selected=0;lastPanel.clear();return;
    }
    if((careerActive&&(!vehicle||!vehicle->race().finished()))||!namedChangeAllowed()||!namedCareer){pcImportMessage="Finish the current race before importing.";return;}
    if(!pcFiles||pcScanAssets!=gameRevision||choice.index>=pcFiles->racers.size())return;
    try {
        const auto &file=pcFiles->racers[choice.index];auto next=*namedCareer;next.importPcProfile(file.bytes);
        if(commitNamedChange(std::move(next),"Importing PC racer...")) {
            pcImportSaving=true;pcImportedName=pcDisplayName(file.profile.name);pcImportMessage="Importing racer...";
        }else pcImportMessage="Could not start import. Try again.";
    }catch(const std::exception &e){pcImportMessage=e.what();}
    frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();
}
void App::maybeLoadPcImport() {
    if(!pcImportOpen())return;
    if(lanPage==LanPage::None) {
    if(pcFiles&&pcScanAssets!=gameRevision)scanPcImport();
    if(pcScanJob.valid()&&pcScanJob.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        try {
            auto files=pcScanJob.get();
            if(pcScanTicket==pcRequestedTicket&&pcScanAssets==gameRevision) {
                pcFiles=std::move(files);pcImportFirst=0;selected=0;
            }
        }catch(const std::exception &e){if(pcScanTicket==pcRequestedTicket)pcScanError="Could not scan PC racers. Choose Scan again.";LOG("PC_SCAN_FAILED %s",e.what());}
    }
    if(!pcFiles&&!pcScanJob.valid()&&pcScanError.empty()&&!gameRevision.empty()) {
        const auto directory=javaString("getGamePath");
        if(!directory.empty()) {
            pcScanTicket=pcRequestedTicket;pcScanAssets=gameRevision;
            pcScanJob=std::async(std::launch::async,[directory]{return discoverPcCareerFiles(directory+"/../player");});
        }
    }
    }
    if(!profileAssets||profileAssetsRevision!=importRevision())return;
    const auto data=pcDataKey(),text=pcPanelText(),key=data+":"+std::to_string(selected)+":"+text;
    if(pcPanelJob.valid()) {
        if(pcPanelJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try {
            auto panel=pcPanelJob.get();
            if(pcPanelJobKey==key) {
                glBindTexture(GL_TEXTURE_2D,panelTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
                utilityPanelHitRects=std::move(panel.hitRects);utilityPanelReady=true;panelHitRegions.clear();
                pcPanelPublishedKey=key;pcPanelPublishedDataKey=data;
                renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;
            }
        }catch(const std::exception &e){pcScanError="Could not draw PC racers. Choose Scan again.";LOG("PC_PANEL_FAILED %s",e.what());}
    }
    if(pcPanelPublishedKey==key)return;
    const auto assets=profileAssets;pcPanelJobKey=key;const bool network=lanPage!=LanPage::None;
    pcPanelJob=std::async(std::launch::async,[assets,text,network]{return network?renderFrontendLanPanel(assets->fonts,text):renderFrontendPausePanel(assets->fonts,text);});
}
#include "lan_screens.inc"
void App::maybeLoadProfileMenu() {
    if((!profileMenuOpen()&&!titleOpen()&&!pcImportOpen()&&!titleSettings&&!pauseSettings)||gameRevision.empty())return;
    try {
        if(profileAssetsJob.valid()) {
            if(profileAssetsJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try {auto assets=profileAssetsJob.get();if(profileAssetsRevision==importRevision())profileAssets=std::make_shared<FrontendProfileAssets>(std::move(assets));else return;}
            catch(const std::exception &e){if(profileAssetsRevision==importRevision())throw;LOG("PROFILE_ASSETS_OBSOLETE_FAILURE %s",e.what());return;}
        }
        if(profileAssetsRevision!=importRevision()) {profileAssets.reset();profileAssetsError.clear();profilePublishedKey.clear();}
        if(!profileAssets) {
            if(!profileAssetsError.empty())return;const auto directory=javaString("getGamePath");if(directory.empty())return;
            profileAssetsRevision=importRevision();profileAssetsJob=std::async(std::launch::async,[directory]{return loadFrontendProfileAssets(directory+"/../images",directory+"/../../swep1rcr.exe");});return;
        }
        if(!profileAssetsError.empty())return;
        if(!profileMenuOpen()||titleOpen()||pcImportOpen())return;
        const auto key=profileMenuKey();
        if(profilePanelJob.valid()) {
            if(profilePanelJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            std::optional<FrontendProfilePanel> panel;
            try {panel=profilePanelJob.get();}
            catch(const std::exception &e){if(profilePanelJobKey==key)throw;LOG("PROFILE_PANEL_OBSOLETE_FAILURE %s",e.what());}
            if(panel&&profilePanelJobKey==key) {
                if(!profileTexture)profileTexture=uploadTexture(Texture{},false);glBindTexture(GL_TEXTURE_2D,profileTexture);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel->texture.width,panel->texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel->texture.rgba.data());
                if(!profileHighlightTexture)profileHighlightTexture=uploadTexture(Texture{},false);glBindTexture(GL_TEXTURE_2D,profileHighlightTexture);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel->highlight.width,panel->highlight.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel->highlight.rgba.data());
                profileHitRects=std::move(panel->hitRects);profileActions=std::move(panel->actions);profileCaret=panel->caret;profilePublishedKey=key;profilePublishedDataKey=profileMenuDataKey();
                renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;lastPanel.clear();return;
            }
        }
        if(profilePublishedKey==key)return;
        const auto assets=profileAssets;const auto view=profileMenuView();profilePanelJobKey=key;
        profilePanelJob=std::async(std::launch::async,[assets,view]{return renderFrontendProfilePanel(*assets,view);});
    }catch(const std::exception &e){profileAssetsError="Couldn't load racer menu. Go back and reopen it.";lastPanel.clear();LOG("PROFILE_MENU_FAILED %s",e.what());}
}
void App::saveCareer() {
    if (!pendingCareerSave || careerWrite.valid())
        return;
    if(pendingNamedSelection)return;
    const auto snapshot = *pendingCareerSave;
    careerMessage = "Saving progress...";
    if(namedCareer) {
        if(!namedContextValid()||!careerSelection.profileId){careerMessage="Choose a racer before saving.";return;}
        if(!pendingNamedToken)pendingNamedToken=namedCareer->snapshot().token;
        if(pendingNamedToken->profile!=careerSelection.profileId){careerMessage="This save belongs to another racer.";return;}
        const auto path=namedCareerPath();const auto token=*pendingNamedToken;auto result=std::make_shared<std::optional<NamedCareerSave>>();namedWriteResult=result;
        careerWrite=std::async(std::launch::async,[path,token,snapshot,result]{*result=commitNamedRuntime(path,token,snapshot);});
    }else {
        const auto file = std::string(app->activity->internalDataPath) + "/career.dat";namedWriteResult.reset();
        careerWrite = std::async(std::launch::async, [file, snapshot] { writeCareerSave(file, snapshot); });
    }
}
void App::pollCareer() {
    if (!careerWrite.valid() || careerWrite.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    try {
        careerWrite.get();
        if(namedCareer) {
            if(!namedWriteResult||!namedWriteResult->has_value())throw std::runtime_error("Missing named career completion");
            if(pendingNamedSelection) {
                if((**namedWriteResult).selectedProfile()!=*pendingNamedSelection)throw std::runtime_error("Wrong named racer selection completion");
                const bool pc=pcImportSaving;
                adoptNamedCareer(std::move(**namedWriteResult),!pc);pendingNamedSelection.reset();pendingCareerSave.reset();pendingNamedToken.reset();namedWriteResult.reset();
                if(pc){pcImportSaving=false;pcImportMessage="Added "+pcImportedName+" to roster";pcImportedName.clear();return;}
                careerMessage=careerSelection.profileId?"Racer selected":"Racer removed";
                if(profilePage) {
                    creatingNamedProfile=false;profileRemoveConfirmation.reset();focusProfileConfirmation();
                }return;
            }
            if(!pendingNamedToken||pendingNamedToken->profile!=careerSelection.profileId||(**namedWriteResult).selectedProfile()!=careerSelection.profileId)
                throw std::runtime_error("Obsolete named career completion");
            namedCareer=std::move(**namedWriteResult);careerSave=namedCareer->snapshot().runtime;pendingNamedToken.reset();namedWriteResult.reset();
        }else careerSave = pendingCareerSave;
        pendingCareerSave.reset();
        if(pendingRacerChoiceSlot) {
            const auto slot=*pendingRacerChoiceSlot;
            junkyards[namedCareer?careerSelection.profileId:uint64_t(slot)].reset();
            if(slot==careerSelection.slot)careerPilot=careerSave->profile(slot).pilot;
            pendingRacerChoiceSlot.reset();
            if(profileRacerSaving) {
                profileRacerSaving=false;
                if(profileEntryValid()&&slot==careerSelection.slot&&frontendOpen()&&menuPage==6&&profileEntryStage==ProfileEntryStage::Racer)
                    continueProfileEntry();
                else clearProfileEntry();
            }
        }
        if (pendingCareerShop) {
            careerShop = std::move(pendingCareerShop);
            if (junkyardPage)
                junkyards[careerShopKey()] = careerShop;
            pendingCareerShop.reset();
        }
        careerMessage = "Progress saved";
        if(pendingDroidDeparture) {
            if(frontShopReady&&frontShop&&!frontShop->parts[44+*pendingDroidDeparture].transformAnimations.empty())frontShop->departDroid(*pendingDroidDeparture);
            pendingDroidDeparture.reset();
        }
        if(shopPage&&frontShopDroids&&careerSave->profile(careerSelection.slot).pitDroids>=4) {
            frontShopDroids=false;frontShopDetails=false;shopPage=false;selected=8;
            if(!returnToUpgrades())returnToOriginalHub(0);
        }
        if (renameAfterSave) {
            renameAfterSave = false;
            namePage = false;
            careerPage = true;
            selected = 10;
            if(profileEntryValid()&&profileEntryStage==ProfileEntryStage::Name)continueProfileEntry();
        }
        if (careerLaunchAfterSave) {
            careerLaunchAfterSave = false;
            careerRun.emplace(*careerSave, careerRules, careerSelection);
            junkyards[careerShopKey()].reset();
            ++careerLoadRevision;
            careerOutcome.clear();
            const auto course = careerRules.courses.at(
                careerRules.trackIds.at(careerSelection.circuit * 7 + careerSelection.track));
            auto found = std::find_if(std::begin(trackCatalog), std::end(trackCatalog), [&](const auto &t) {
                return t.model == course.model && t.spline == course.spline;
            });
            if (found == std::end(trackCatalog))
                throw std::runtime_error("Career course unavailable");
            trackIndex = int(found - std::begin(trackCatalog));
            settings.pilot = int(careerPilot);
            mirrored = careerRun->raceSelection().mirrored;
            careerActive = driving = timedDriving = fieldRacing = true;
            menuPage = 0;
            shopPage = careerPage = raceResults = false;
            originalHub=false;originalHubContext.reset();hubDirectInspection=false;
            selected = 0;
            reloadTrack = true;
            loadAttempted = false;
            saveSettings();
        }
    } catch (const std::exception &e) {
        if(pcImportSaving){pcImportSaving=false;pcImportedName.clear();pcImportMessage="Import failed. Try again.";}
        const bool failedSelection=bool(pendingNamedSelection);
        if(failedSelection){pendingNamedSelection.reset();pendingCareerSave.reset();namedWriteResult.reset();}
        cancelCareerLaunch();
        careerLaunchAfterSave=false;
        careerMessage = failedSelection?"Couldn't change racer. Choose the racer again.":"Couldn't save progress. Choose Retry career save.";
        LOG("CAREER_ERROR %s", e.what());
    }
    lastPanel.clear();
}
bool App::beginOriginalEntry(bool tournament) {
    if(!careerSave||!namedContextValid()||pendingCareerSave||careerWrite.valid()||
       (careerActive&&vehicle&&!vehicle->race().finished()))return false;
    cancelCareerLaunch();cancelFreeLaunch();clearProfileEntry();
    confirmedCareerProfile.reset();confirmedNamedProfile=0;confirmedCareerAssets.clear();
    vehicleIntroActive=false;vehicleIntroRequest.reset();clearVehicleIntroAssets();
    originalHub=false;originalHubContext.reset();originalHubPanelReady=false;
    frontCareerSelection.reset();frontUpgradeSlot.reset();hubDirectInspection=false;
    pendingMenuAction.reset();menuFade={};careerActive=false;careerRun.reset();
    careerSelection.tournament=tournament;++careerLoadRevision;
    reloadTrack=true;loadAttempted=false;simulationTime=0;
    openProfileMenu();careerMessage=tournament?"Tournament":"Free Play";lastPanel.clear();return true;
}
void App::startFreeRace() {
    if(!originalHubValid()||careerSelection.tournament||pendingCareerSave||careerWrite.valid())return;
    const auto profile=careerSave->profile(careerSelection.slot);
    if(careerPilot>=23||!(profile.pilots&(1u<<careerPilot)))return;
    cancelCareerLaunch();careerActive=false;careerRun.reset();settings.pilot=int(careerPilot);
    driving=timedDriving=fieldRacing=true;menu=true;menuPage=0;selected=0;
    careerPage=profilePage=shopPage=recordsPage=namePage=raceResults=false;
    originalHub=false;originalHubContext.reset();originalHubPanelReady=false;clearProfileEntry();
    reloadTrack=true;loadAttempted=false;simulationTime=0;
    freeLaunch=FreeLaunchRequest{careerSelection,careerPilot,careerLoadRevision,trackIndex,mirrored,
        freeRaceOptions,gameRevision,namedCareer?namedCareer->generation():0};
    saveSettings();lastPanel.clear();
}
void App::cancelFreeLaunch() {
    if(!freeLaunch)return;
    freeLaunch.reset();menu=true;simulationTime=0;lastPanel.clear();
}
bool App::advanceFreeLaunch(bool visible) {
    if(!freeLaunch)return false;
    const auto request=*freeLaunch;const auto &choice=request.selection;
    if(!focused||!visible||!namedContextValid()||gameRevision!=request.assets||careerSelection.tournament||
       careerSelection.profileId!=choice.profileId||careerSelection.slot!=choice.slot||
       careerLoadRevision!=request.revision||careerPilot!=request.pilot||settings.pilot!=int(request.pilot)||
       trackIndex!=request.course||mirrored!=request.mirror||!(freeRaceOptions==request.options)||
       (namedCareer?namedCareer->generation():0)!=request.generation||
       !menu||careerActive||careerRun||menuPage!=0||careerPage||profilePage||shopPage||recordsPage||namePage||raceResults) {
        cancelFreeLaunch();return false;
    }
    if(careerWrite.valid()||pendingCareerSave||trackJob.valid()||stagingTrack||(reloadTrack&&!loadAttempted))return false;
    if(!loaded||reloadTrack||activeTournament||activeTrackIndex!=request.course||activePilot!=int(request.pilot)||
       activeGameRevision!=request.assets||activeCareerRevision!=request.revision||activeProfileIdentity!=choice.profileId||
       activeMirrored!=request.mirror||!(activeRaceOptions==request.options)||!driving||!timedDriving||!fieldRacing||
       !raceField||!vehicle||vehicle!=raceField->localVehicle()||!collision||vehicle->race().finished()||
       vehicle->needsReset||vehicle->unsupportedSurface) {
        cancelFreeLaunch();originalHubContext=choice;originalHubSelection=0;enterOriginalHub();
        careerMessage="Race could not load. Select a course and try Start Race again.";lastPanel.clear();return false;
    }
    freeLaunch.reset();selected=0;change(1);return !menu;
}
void App::startCareer() {
    if (!careerSelection.tournament || !careerSave || pendingCareerSave || trackJob.valid() || stagingTrack)
        return;
    if(!namedContextValid()||(namedCareer&&!careerSelection.profileId)){careerMessage="Choose a racer first.";return;}
    try {
        auto next = *careerSave;
        auto p = next.profile(careerSelection.slot);
        p.pilot = uint8_t(careerPilot);
        if (p.name.empty())
            p.name = "Quest pilot " + std::to_string(namedCareer?careerSelection.profileId:careerSelection.slot + 1);
        next.setProfile(p);
        CareerRun check(next, careerRules, careerSelection);
        pendingCareerSave = next;
        careerLaunchAfterSave = true;
        careerLaunch=CareerLaunchRequest{careerSelection,careerPilot,careerLoadRevision+1,gameRevision};
        careerLaunch->tauntRequested=menuTauntModifier;
        saveCareer();
    } catch (const std::exception &e) {
        careerMessage = e.what();
    }
}
bool App::preparedCareerRace() const {
    return careerSelection.tournament&&activeTournament&&loaded&&!reloadTrack&&!trackJob.valid()&&!stagingTrack&&careerActive&&careerRun&&
        activeTrackIndex==trackIndex&&activePilot==settings.pilot&&activeGameRevision==gameRevision&&
        activeCareerRevision==careerLoadRevision&&activeProfileIdentity==careerSelection.profileId&&careerRun->profile().pilot==unsigned(activePilot)&&
        activeMirrored==careerRun->raceSelection().mirrored&&driving&&timedDriving&&raceFieldReady()&&vehicle&&
        vehicle==raceField->localVehicle()&&collision;
}
void App::cancelCareerLaunch() {
    if(!careerLaunch)return;
    careerLaunch.reset();careerLaunchAfterSave=false;menu=true;simulationTime=0;
    if(tauntActive||pendingTauntAction){tauntActive=false;pendingTauntAction=0;menuFade={};clearTauntAssets();}
    lastPanel.clear();
}
bool App::advanceCareerLaunch(bool visible) {
    if(!careerLaunch)return false;
    if(!focused||!visible){cancelCareerLaunch();return false;}
    const auto request=*careerLaunch;
    const auto &choice=request.selection;
    if(gameRevision!=request.assets||careerSelection.slot!=choice.slot||careerSelection.circuit!=choice.circuit||
        careerSelection.track!=choice.track||careerSelection.purse!=choice.purse||careerSelection.mirrored!=choice.mirrored||careerSelection.profileId!=choice.profileId||careerSelection.tournament!=choice.tournament||careerPilot!=request.pilot) {
        cancelCareerLaunch();return false;
    }
    if(careerWrite.valid()||pendingCareerSave||careerLaunchAfterSave)return false;
    if(!menu||!careerActive||menuPage!=0||careerPage||recordsPage||namePage||raceResults){cancelCareerLaunch();return false;}
    if(trackJob.valid()||stagingTrack||(reloadTrack&&!loadAttempted))return false;
    if(!preparedCareerRace()||activeCareerRevision!=request.revision||vehicle->race().finished()||
        vehicle->needsReset||vehicle->unsupportedSurface) {
        cancelCareerLaunch();careerActive=false;careerRun.reset();
        originalHubContext=choice;originalHubSelection=0;enterOriginalHub();
        careerMessage="Race could not load. Select a course and try Start Race again.";lastPanel.clear();
        return false;
    }
    if(tauntActive||pendingTauntAction)return false;
    if(!careerLaunch->tauntSeen&&originalFrontendTauntRequested(true,request.pilot,raceField->favoritePilot(),request.tauntRequested?1.f:0.f,false)) {
        if(menuFade.busy()&&menuFade.phase!=FrontendSceneFade::Phase::Loading)return false;
        careerLaunch->tauntSeen=true;tauntLocal=request.pilot;tauntRival=raceField->favoritePilot();
        clearTauntAssets();
        if(menuFade.phase==FrontendSceneFade::Phase::Loading) {
            // Start Race already faded to black before saving/loading the grid.
            // Begin the scene there instead of queuing another fade on a busy one.
            tauntActive=true;placeFront=true;lastPanel.clear();renderedPanelContext=-1;
        }else {pendingTauntAction=1;menuFade.begin();}
        menuBeams={};return false;
    }
    // Consume the request before the existing resume/planet-introduction path.
    // Subsequent focus changes can pause it, but can never replay this intent.
    careerLaunch.reset();selected=0;change(1);
    return !menu||cinematic.busy();
}
void App::changeCareer(int direction, bool activate) {
    if(!namedContextValid()) {careerMessage="Racer selection changed. Reopen Tournament.";lastPanel.clear();return;}
    if(pendingNamedSelection)return;
    if(profileMenuOpen()&&!namePage){changeProfileMenu(direction,activate);return;}
    if(namedCareer&&!careerSelection.profileId&&!creatingNamedProfile&&selected!=1&&selected!=7)return;
    if(originalHubOpen()){changeOriginalHub(activate);return;}
    if (namePage) {
        if(creatingNamedProfile&&selected==4&&activate&&!careerWrite.valid()) {
            namePage=creatingNamedProfile=false;selected=int(namedCareer->profiles().size());frontMenuSounds.emit(originalMenuSound(71));lastPanel.clear();return;
        }
        if((creatingNamedProfile||profileEntrySelection)&&activate&&!profileInputReady())return;
        if (selected == 4 && activate && !careerWrite.valid()) {
            if(profileEntrySelection){cancelProfileName();return;}
            namePage = false;
            selected = pendingCareerSave ? 6 : 10;
            lastPanel.clear();
            return;
        }
        if (pendingCareerSave)
            return;
        if (selected <= 2)
            careerMessage.clear();
        if (selected == 0 && typedNames()) {
            if(activate)openNameKeyboard();
        } else if (selected == 0) {
            const auto characters=activeNameCharacters();
            if (activate) {
                if(creatingNamedProfile&&nameDraft.empty()&&characters[nameCharacter]==' ')careerMessage="Start with a letter or number.";
                else if (nameDraft.size() < (namedCareer?24u:32u))
                    nameDraft += characters[nameCharacter];
                else
                    careerMessage = namedCareer?"Names can contain up to 24 characters.":"Names can contain up to 32 characters.";
            } else
                nameCharacter = unsigned((int(nameCharacter) + direction + int(std::strlen(characters))) %
                                         int(std::strlen(characters)));
        } else if (activate) {
            if (selected == 1 && !nameDraft.empty())
                nameDraft.pop_back();
            else if (selected == 2)
                nameDraft.clear();
            else if (selected == 3) {
                if(creatingNamedProfile){if(createNamedCareer(nameDraft))frontMenuSounds.emit(originalMenuSound(70));lastPanel.clear();return;}
                if (nameDraft.find_first_not_of(' ') == std::string::npos)
                    careerMessage = "Enter a name before saving.";
                else {
                    if(namedCareer&&nameDraft!=careerSave->profile(careerSelection.slot).name) {
                        try {auto candidate=*namedCareer;candidate.rename(careerSelection.profileId,nameDraft);}
                        catch(const std::exception &e){careerMessage=e.what();lastPanel.clear();return;}
                    }
                    auto next = *careerSave;
                    auto profile = next.profile(careerSelection.slot);
                    profile.name = nameDraft;
                    next.setProfile(profile);
                    pendingCareerSave = next;
                    renameAfterSave = true;
                    careerLaunchAfterSave = false;
                    saveCareer();
                }
            } else if (selected == 4) {
                namePage = false;
                selected = 10;
            }
        }
        lastPanel.clear();
        return;
    }
    if (shopPage) {
        if (selected == 3) {
            if(!activate)return;
            if(returnToUpgrades())return;
            if(returnToOriginalHub(junkyardPage?1:0))return;
            frontShopDroids=false;
            frontShopDetails=false;
            shopPage = false;
            selected = junkyardPage ? 9 : 8;
            lastPanel.clear();
            return;
        }
        if(originalHubContext&&!originalHubValid()){careerMessage="Selection changed - return to Tournament.";lastPanel.clear();return;}
        if(frontUpgradeSlot&&!upgradeContextValid()){careerMessage="Profile changed - return to Tournament.";lastPanel.clear();return;}
        if (!careerSave || !careerShop || pendingCareerSave)
            return;
        if(!junkyardPage&&frontShopDroids) {
            // Like B, a direct exit need not wait for the shelf camera.
            if(activate&&selected==2&&leaveDirectDroids())return;
            if(frontShop&&frontShop->inspectionBusy())return;
            if(!activate||selected==0)return;
            if(selected==2) {
                frontShopDroids=false;selected=0;careerMessage.clear();frontMenuSounds.emit(originalMenuSound(77));lastPanel.clear();return;
            }
            if(selected!=1||!frontShopReady)return;
            try {
                auto next=*careerSave;auto p=next.profile(careerSelection.slot);const unsigned departure=3-p.pitDroids;
                buyCareerPitDroid(p);next.setProfile(p);pendingDroidDeparture=departure;
                pendingCareerSave=std::move(next);careerLaunchAfterSave=false;saveCareer();frontMenuSounds.emit(originalMenuSound(84));
            }catch(const std::exception &e){careerMessage=e.what();}
            lastPanel.clear();return;
        }
        {
            if(frontShop&&(frontShop->layout.returning||frontShop->inspectionBusy()))return;
            if(frontShopDetails&&selected==2&&activate) {
                shopTradeReaction(false);
                frontShopDetails=false;selected=0;frontMenuSounds.emit(originalMenuSound(77));lastPanel.clear();return;
            }
            if(!frontShopDetails&&activate&&(selected==0||selected==1)&&!careerShop->offers().empty()) {
                if(!frontShopReady){careerMessage="Wait for the shop preview to load.";lastPanel.clear();return;}
                if(junkyardPage&&frontShop&&frontShop->junkyardCamera.moving)return;
                frontShopDetails=true;selected=1;careerMessage.clear();frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();return;
            }
            if(frontShopDetails&&(selected==0||(frontShop&&!frontShop->inspectionReady())))return;
            if(!frontShopDetails&&!junkyardPage&&selected==2&&activate) {
                if(!frontShopReady)careerMessage="Wait for the shop preview to load.";
                else if(!shopDroidsForSale())careerMessage="You already own all four pit droids.";
                else {frontShopDroids=true;frontShopDroidsDirect=false;selected=careerSave->profile(careerSelection.slot).money<1000?2:1;careerMessage.clear();frontMenuSounds.emit(originalMenuSound(84));}
                lastPanel.clear();return;
            }
        }
        try {
            if (selected == 0) {
                const auto count = careerShop->offers().size();
                if (count) {
                    const auto before=shopOffer;
                    shopOffer = junkyardPage?careerShop->adjacentLocationOffer(shopOffer,direction):
                        unsigned(std::clamp(int(shopOffer)+direction,0,int(count)-1));
                    if(shopFrontendOpen()&&before!=shopOffer)frontMenuSounds.emit(originalMenuSound(88));
                }
            } else if (activate) {
                auto next = *careerSave;
                auto p = next.profile(careerSelection.slot);
                auto shop = *careerShop;
                if (selected == 1) {
                    shop.buy(p, shopOffer);
                    shopTradeReaction(true);frontShopDetails=false;frontMenuSounds.emit(originalMenuSound(84));
                }
                else if (selected == 2) {
                    if (junkyardPage) {
                        junkyardPage = false;
                        careerShop.emplace(p, careerCatalog);
                        shopOffer = 0;
                        lastPanel.clear();
                        return;
                    }
                    buyCareerPitDroid(p);
                }
                next.setProfile(p);
                pendingCareerShop = std::move(shop);
                pendingCareerSave = next;
                careerLaunchAfterSave = false;
                saveCareer();
            }
        } catch (const std::exception &e) {
            careerMessage = e.what();
        }
        lastPanel.clear();
        return;
    }
    if (selected == 7) {
        careerPage = false;
        selected = 23;
        lastPanel.clear();
        return;
    }
    if (selected == 6) {
        if (activate)
            saveCareer();
        lastPanel.clear();
        return;
    }
    if (!careerSave || pendingCareerSave)
        return;
    auto cycle = [direction](unsigned value, unsigned count) {
        return unsigned((int(value) + direction + int(count)) % int(count));
    };
    switch (selected) {
    case 0:
        if (activate){originalHubSelection=0;if(careerProfileConfirmed())enterOriginalHub();else confirmCareerProfile();}
        break;
    case 1:
        if(namedCareer) {
            const auto profiles=namedCareer->profiles();if(profiles.empty())break;
            const auto found=std::find_if(profiles.begin(),profiles.end(),[&](const auto &p){return p.id==careerSelection.profileId;});
            const auto index=found==profiles.end()?0u:cycle(unsigned(found-profiles.begin()),unsigned(profiles.size()));
            selectNamedCareer(profiles[index].id);break;
        }
        careerSelection.slot = cycle(careerSelection.slot, 4);
        careerSelection.mirrored=false;
        careerPilot = careerSave->profile(careerSelection.slot).pilot;
        break;
    case 2:
        careerSelection.circuit = cycle(careerSelection.circuit, 4);
        careerSelection.track = 0;
        break;
    case 3:
        if(activate){enterCareerPreview(false);break;}
        careerSelection.track = cycle(careerSelection.track, careerRules.counts.at(careerSelection.circuit));
        break;
    case 4: {
        // The 3D browser owns candidate selection and explicit confirmation.
        if(activate)enterCareerPreview(true);
        break;
    }
    case 5:
        careerSelection.purse = cycle(careerSelection.purse, 3);
        break;
    case 8:
        if(activate)enterUpgrades();
        break;
    case 9:
        if (careerActive && vehicle && !vehicle->race().finished()) {
            careerMessage = "Finish this race or leave race mode before shopping.";
        } else {
            junkyardPage = selected == 9;
            const auto p = careerSave->profile(careerSelection.slot);
            if (junkyardPage) {
                auto &stock = junkyards[careerShopKey()];
                if (!stock)
                    stock = CareerShop::junkyard(p, careerCatalog, junkyardRandom);
                careerShop = stock;
            } else
                careerShop.emplace(p, careerCatalog);
            shopOffer = junkyardPage?careerShop->firstLocationOffer():0;
            frontShopDetails=false;
            frontShopDroids=false;
            shopPage = true;
            selected = 0;
        }
        break;
    case 10:
        if (careerActive && vehicle && !vehicle->race().finished())
            careerMessage = "Finish this race or leave race mode before renaming.";
        else {
            nameDraft = careerSave->profile(careerSelection.slot).name;
            nameCharacter = 0;
            namePage = true;
            selected = 0;
            careerMessage.clear();
        }
        break;
    }
    lastPanel.clear();
    feedback();
}
std::string App::careerPanel() const {
    std::ostringstream s;
    if(profileMenuOpen())return std::string("RACER PROFILES\n\n")+(profileAssetsError.empty()?"Loading racers...":profileAssetsError);
    s << "TOURNAMENT SETUP\n\n";
    if (!careerSave) {
        s << (careerError.empty() ? "Load game data to begin" : careerError);
        return s.str();
    }
    const auto p = careerSave->profile(careerSelection.slot);
    if (namePage) {
        s.str("");
        s << (creatingNamedProfile?"CREATE RACER\n\n":"PROFILE NAME\n\n") << (creatingNamedProfile?"New racer":namedCareer?"Racer "+std::to_string(careerSelection.profileId):"Profile "+std::to_string(careerSelection.slot+1)) << "\n\n"
          << (nameDraft.empty() ? "(empty)" : nameDraft) << "\n"
          << nameDraft.size() << (namedCareer?" / 24 characters\n\n":" / 32 characters\n\n");
        const std::string character =
            activeNameCharacters()[nameCharacter] == ' ' ? "SPACE" : std::string(1, activeNameCharacters()[nameCharacter]);
        const std::array<std::string, 5> rows{typedNames() ? "Type name" : "Add: " + character, "Delete last character", "Clear name",
                                              "Save name",
                                              pendingCareerSave ? "Back to save retry" : "Cancel"};
        for (unsigned i = 0; i < rows.size(); ++i)
            s << (int(i) == selected ? "> " : "  ") << rows[i] << '\n';
        s << "\n" << careerMessage;
        return s.str();
    }
    if (shopPage && careerShop) {
        s.str("");
        const bool originalScene=shopFrontendOpen();
        if(originalScene&&frontShopDroids) {
            s<<"PIT DROIDS\n\nTruguts: "<<p.money<<" | Pit droids: "<<unsigned(p.pitDroids)<<" / 4\n\n";
            if(!careerMessage.empty())s<<careerMessage.substr(0,90)<<"\n";
            else if(!frontShopError.empty())s<<"Preview unavailable: "<<frontShopError<<"\n";
            else if(!frontShopReady)s<<"Loading original shop...\n";
            else s<<"Buy more pit droids for faster repairs\n";
            const std::array<std::string,4> rows{"Inspecting pit droid","Buy: 1000 Truguts","Back to parts",frontUpgradeSlot?"Back to vehicle upgrades":"Back to tournament"};
            for(unsigned i=0;i<rows.size();++i)s<<(int(i)==selected?"> ":"  ")<<rows[i]<<'\n';
            return s.str();
        }
        s << (junkyardPage ? "JUNKYARD / USED PARTS\n\n" : "PARTS SHOP\n\n") << "Truguts: " << p.money
          << " | Pit droids: " << unsigned(p.pitDroids) << "\n"
          << (originalScene?"":careerMessage.substr(0, 90)) << "\n";
        std::string part = "No parts available", price = "No purchase available";
        if (!careerShop->offers().empty()) {
            const auto &item = careerShop->item(shopOffer);
            const auto q = careerShop->quote(p, shopOffer);
            part = item.name;
            price = "Buy / trade: " + std::to_string(q.price - q.tradeIn) + " Truguts";
            if(!originalScene)s << "Part " << shopOffer + 1 << " / " << careerShop->offers().size() << " | Condition "
                << unsigned(careerShop->offers()[shopOffer].health) * 100 / 255 << "%\n";
            if(!originalScene||(careerMessage.empty()&&frontShopError.empty()&&frontShopReady))
                s << "Price " << q.price << " | Trade-in " << q.tradeIn << "\n";
        }
        if(originalScene) {
            if(!careerMessage.empty())s<<careerMessage.substr(0,90)<<"\n";
            else if(!frontShopError.empty())s<<"Preview unavailable: "<<frontShopError<<"\n";
            else if(!frontShopReady)s<<"Loading original shop...\n";
        }
        std::array<std::string, 4> rows{part, price,
                                        junkyardPage ? "New-parts shop" : "Inspect pit droids",
                                        frontUpgradeSlot?"Back to vehicle upgrades":"Back to tournament"};
        if(originalScene) {
            if(frontShopDetails){rows[0]="Inspecting: "+part;rows[2]="Back to parts";}
            else rows[1]="Inspect selected part";
        }
        for (unsigned i = 0; i < rows.size(); ++i)
            s << (int(i) == selected ? "> " : "  ") << rows[i] << '\n';
        if(originalScene&&frontShopDetails)s<<"\nLarge: FOR SALE | Small: INSTALLED";
        return s.str();
    }
    const auto course =
        careerRules.courses.at(careerRules.trackIds.at(careerSelection.circuit * 7 + careerSelection.track));
    const char *name = "Unknown course";
    for (const auto &t : trackCatalog)
        if (t.model == course.model && t.spline == course.spline)
            name = t.name;
    constexpr const char *circuits[] = {"Amateur", "Semi-Pro", "Galactic", "Invitational"};
    constexpr const char *purses[] = {"Fair", "Skilled", "Winner takes all"};
    auto profilePosition=std::to_string(careerSelection.slot+1);
    if(namedCareer) {
        const auto profiles=namedCareer->profiles();
        const auto found=std::find_if(profiles.begin(),profiles.end(),[&](const auto &entry){return entry.id==careerSelection.profileId;});
        profilePosition=std::to_string(found==profiles.end()?0:size_t(found-profiles.begin())+1)+" of "+std::to_string(profiles.size());
    }
    std::array<std::string, 11> rows = {careerProfileConfirmed()?"Continue to main menu":"Confirm profile / choose racer",
                                        "Profile: " + profilePosition + " / " +
                                            (p.name.empty() ? "New pilot" : p.name),
                                        std::string("Circuit: ") + circuits[careerSelection.circuit],
                                        std::string("Course: ") + name,
                                        "Pilot: " + pilotNames[careerPilot],
                                        std::string("Winnings: ") + purses[careerSelection.purse],
                                        pendingCareerSave ? "Retry career save" : "Save status: ready",
                                        "Back to race setup",
                                        "Vehicle upgrades / parts shop",
                                        "Junkyard / used parts",
                                        "Edit profile name"};
    s << "Truguts: " << p.money << " | Pit droids: " << unsigned(p.pitDroids) << "\n"
      << (!careerMessage.empty()?careerMessage.substr(0,90):!frontError.empty()?"Preview unavailable - reopen Tournament to retry":!frontReady?"Loading original cantina...":"") << "\n\n";
    for (unsigned i = 0; i < rows.size(); ++i)
        s << (int(i) == selected ? "> " : "  ") << rows[i] << '\n';
    s << "\nQualify: top " << requiredCareerPlace(careerSelection.circuit, careerSelection.track);
    if (careerPrizeAvailable(p, careerSelection.circuit, careerSelection.track)) {
        s << "\nPrizes: ";
        for (auto amount : careerPrizes(careerSelection.purse))
            s << int(amount * (1. + careerSelection.circuit * .5)) << "  ";
    } else
        s << "\nPrize already collected";
    return s.str();
}
unsigned App::recordCourse(int catalogIndex) const {
    const auto &entry = trackCatalog[catalogIndex];
    for (unsigned i = 0; i < careerRules.courses.size(); ++i) {
        const auto &course = careerRules.courses[i];
        if (course.model == entry.model && course.spline == entry.spline)
            return i;
    }
    throw std::runtime_error("Record course unavailable");
}
int App::careerCourseCatalog(unsigned circuit,unsigned course) const {
    if(circuit>=careerRules.counts.size()||course>=careerRules.counts.at(circuit))throw std::runtime_error("Invalid career preview course");
    const auto &wanted=careerRules.courses.at(careerRules.trackIds.at(circuit*7+course));
    for(unsigned i=0;i<std::size(trackCatalog);++i)
        if(trackCatalog[i].model==wanted.model&&trackCatalog[i].spline==wanted.spline)return int(i);
    throw std::runtime_error("Career preview course unavailable");
}
bool App::careerPreviewValid() const {
    return frontCareerSelection&&careerSave&&namedContextValid()&&frontCareerSelection->profileId==careerSelection.profileId&&frontCareerSelection->slot==careerSelection.slot&&
        (menuPage==5?previewEntryCircuit:frontCareerSelection->circuit)==careerSelection.circuit&&frontCareerSelection->tournament==careerSelection.tournament;
}
void App::leaveOriginalHubToSetup() {
    clearProfileEntry();
    originalHub=false;originalHubContext.reset();hubDirectInspection=false;originalHubPanelReady=false;
    frontCareerSelection.reset();frontUpgradeSlot.reset();frontUpgradesEntered=false;
    frontDetails=frontShopDetails=frontShopDroids=false;shopPage=false;menuPage=0;careerPage=menu=true;
    selected=pendingCareerSave?6:3;lastPanel.clear();
    if(namedCareer&&!pendingCareerSave)openProfileMenu();
}
void App::enterOriginalHub(unsigned room) {
    if(!originalHubContext)originalHubContext=careerSelection;
    if(!originalHubValid()||room>3){leaveOriginalHubToSetup();return;}
    clearProfileEntry();
    confirmedCareerProfile=careerSelection.slot;confirmedNamedProfile=careerSelection.profileId;confirmedTournament=careerSelection.tournament;
    confirmedCareerAssets=gameRevision;
    originalHub=true;originalHubRoom=room;originalHubPanelReady=false;
    careerPilot=careerSave->profile(careerSelection.slot).pilot;frontPilot=int(careerPilot);
    menu=careerPage=true;menuPage=0;shopPage=recordsPage=namePage=raceResults=false;
    frontDetails=frontShopDetails=frontShopDroids=false;frontShopDirection=0;
    selected=int(std::min(originalHubSelection,unsigned(hubActions().size()-1)));
    // Keep both the physical panel and the current room's camera on return.
    lastPanel.clear();
}
// Droids opened straight from the main menu or upgrade grid return there.
bool App::leaveDirectDroids() {
    if(!frontShopDroidsDirect)return false;
    if(!returnToUpgrades()&&!returnToOriginalHub(0))return false;
    frontMenuSounds.emit(originalMenuSound(77));return true;
}
void App::openPlanetsAfterRace() {
    applyHdTexturesAfterRace();
    if(lanRacing){returnToLanLobby();return;}
    // A free race belongs to the main menu that launched it, as a career race does.
    const bool freeRace=!careerActive&&careerSave&&!careerSelection.tournament&&!pendingCareerSave&&
        namedContextValid()&&(!namedCareer||careerSelection.profileId);
    if((careerActive&&careerSave)||freeRace) {
        careerActive=false;careerRun.reset();originalHub=false;originalHubContext=careerSelection;
        const auto sounds=frontMenuSounds;enterCareerPreview(false);frontMenuSounds=sounds;return;
    }
    frontCareerSelection.reset();originalHubContext.reset();originalHub=false;
    careerPage=shopPage=recordsPage=namePage=false;menuPage=5;frontCourse=trackIndex;
    frontDetails=false;selected=35;placeFront=true;
}
bool App::backFromLaunch() {
    if(!freeLaunch&&!careerLaunch)return false;
    const auto choice=freeLaunch?freeLaunch->selection:careerLaunch->selection;
    cancelFreeLaunch();cancelCareerLaunch();
    // While the career save is still being written the main menu is still open.
    if(originalHubOpen()||pendingCareerSave||careerWrite.valid())return true;
    careerActive=false;careerRun.reset();
    originalHubContext=choice;originalHubSelection=0;enterOriginalHub();placeFront=true;
    return true;
}
bool App::returnToOriginalHub(unsigned room) {
    if(!originalHubContext)return false;
    if(!originalHubValid())leaveOriginalHubToSetup();else enterOriginalHub(room);
    return true;
}
std::string App::originalHubFooter() const {
    if(!originalHubValid())return "Selection changed - return to tournament setup";
    if(pendingCareerSave)return careerWrite.valid()?"Saving progress...":"Save failed - return to tournament setup to retry";
    return careerMessage;
}
void App::changeOriginalHub(bool activate) {
    if(!activate||!originalHubValid()||!originalHubPanelReady||pendingCareerSave)return;
    if(careerActive&&vehicle&&!vehicle->race().finished()) {
        careerMessage="Finish this race before changing its setup.";lastPanel.clear();return;
    }
    const auto actions=hubActions();if(selected<0||size_t(selected)>=actions.size())return;
    originalHubSelection=unsigned(selected);const auto action=actions[selected];
    careerMessage.clear();
    if(action==FrontendHubAction::Start) {
        careerPilot=careerSave->profile(careerSelection.slot).pilot;
        if(careerSelection.tournament)startCareer();else startFreeRace();lastPanel.clear();return;
    }
    originalHub=false;originalHubPanelReady=false;frontUpgradeSlot.reset();hubDirectInspection=false;
    if(action==FrontendHubAction::Racer)enterCareerPreview(true);
    else if(action==FrontendHubAction::Inspect) {
        frontCareerSelection=careerSelection;frontPilot=careerSave->profile(careerSelection.slot).pilot;
        hubDirectInspection=true;careerPage=false;menuPage=7;selected=40;placeFront=true;frontGarageError.clear();
        if(frontGarage)frontGarage->focusView(20,false);
    }else if(action==FrontendHubAction::Upgrades)enterUpgrades();
    else {
        const auto p=careerSave->profile(careerSelection.slot);
        junkyardPage=action==FrontendHubAction::Junkyard;
        if(junkyardPage) {
            auto &stock=junkyards[careerShopKey()];if(!stock)stock=CareerShop::junkyard(p,careerCatalog,junkyardRandom);
            careerShop=stock;
        }else careerShop.emplace(p,careerCatalog);
        shopOffer=junkyardPage?careerShop->firstLocationOffer():0;
        frontShopDetails=false;frontShopDroids=frontShopDroidsDirect=action==FrontendHubAction::Droids;
        // Existing room state remains intact for same-room main-menu actions.
        shopPage=careerPage=true;menuPage=0;selected=frontShopDroids?1:0;
    }
    if(frontendHubDestination(action).room==int(originalHubRoom))placeFront=false;
    if(action!=FrontendHubAction::Racer)frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();
}
void App::enterCareerPreview(bool racer) {
    if(!careerSave||!namedContextValid()||(namedCareer&&!careerSelection.profileId)||pendingCareerSave)return;
    if(careerActive&&vehicle&&!vehicle->race().finished()) {
        careerMessage="Finish this race or leave race mode before changing its setup.";lastPanel.clear();return;
    }
    previewEntryCircuit=careerSelection.circuit;
    if(racer||careerSelection.tournament)frontCareerSelection=careerSelection;else frontCareerSelection.reset();
    frontCourse=careerSelection.tournament?careerCourseCatalog(careerSelection.circuit,careerSelection.track):trackIndex;
    // The retail selector enters with its confirm control focused.  Action 34
    // was the removed port-specific "Change course" row and is not part of
    // the restored left/right/OK/Back course layout.
    frontPilot=int(careerPilot);frontDetails=false;menuPage=racer?6:5;careerPage=false;selected=racer?39:35;
    placeFront=true;frontRacerAngle=360;frontRacerTransition=0;frontRacerError.clear();
    if(!frontError.empty()&&!frontJob.valid()){frontError.clear();frontRevision.clear();}
    frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();
}
void App::continueProfileEntry() {
    if(!profileEntryValid()||pendingCareerSave){clearProfileEntry();leaveOriginalHubToSetup();return;}
    const auto profile=careerSave->profile(careerSelection.slot);
    const auto route=originalFrontendRacerRoute(18,0,1,careerSelection.slot,!profile.name.empty(),false);
    const auto placed=placeFront;
    if(route.screen==2) {
        profileEntryStage=ProfileEntryStage::Name;frontCareerSelection.reset();
        namePage=careerPage=menu=true;shopPage=recordsPage=raceResults=false;menuPage=0;selected=0;
        nameDraft=profile.name;nameCharacter=0;careerMessage.clear();lastPanel.clear();renderedPanelContext=-1;
    }else {
        profileEntryStage=ProfileEntryStage::Planet;namePage=false;enterCareerPreview(false);placeFront=placed;
    }
}
void App::openNameKeyboard() {
    if(!typedNames()||nameKeyboard.open||pendingCareerSave)return;
    nameKeyboard.offered=nameKeyboard.open=true;nameKeyboard.lostFocus=nameKeyboard.submit=false;nameKeyboard.waiting=0;
    careerMessage.clear();lastPanel.clear();
    nameKeyboard.show(++nameKeyboard.request,nameDraft,nameLimit());
}
void App::updateNameKeyboard(float dt) {
    auto &k=nameKeyboard;
    if(lanTyping>=0)return;
    if(!namePage) {
        if(k.open&&k.hide)k.hide();
        k.offered=k.open=k.submit=false;return;
    }
    if(!typedNames())return;
    const bool ready=focused&&!menuFade.busy()&&!placePanel&&!pendingCareerSave&&!careerWrite.valid()&&
        (!profileMenuOpen()||profileInputReady());
    if(!k.offered){if(ready)openNameKeyboard();return;}
    if(k.submit) {
        if(!ready)return;
        k.submit=false;selected=3;dispatchMenuAction();
        // A rejected name stays on the page, with A ready to edit it.
        if(namePage&&!pendingCareerSave){selected=0;lastPanel.clear();}
        return;
    }
    if(!k.open)return;
    const auto value=k.read();const auto first=value.find(':'),second=first==std::string::npos?first:value.find(':',first+1);
    char phase=0;std::string typed;
    if(second!=std::string::npos&&second==first+2&&value.substr(0,first)==std::to_string(k.request)) {
        phase=value[first+1];typed=value.substr(second+1);
    }
    bool removed=false;
    if(phase) {
        std::string draft;const std::string allowed=activeNameCharacters();
        for(const char c:typed)if(allowed.find(c)!=std::string::npos)draft+=c;else removed=true;
        if(draft.size()>nameLimit()){draft.resize(nameLimit());removed=true;}
        if(phase!='o') {
            const auto begin=draft.find_first_not_of(' '),end=draft.find_last_not_of(' ');
            draft=begin==std::string::npos?std::string{}:draft.substr(begin,end-begin+1);
        }
        if(draft!=nameDraft){nameDraft=draft;lastPanel.clear();}
    }
    k.waiting+=dt;
    if(phase=='o'||!phase) {
        // The headset takes focus while its keyboard is up. Focus coming back
        // without a result means the player closed the keyboard.
        if(!focused){k.lostFocus=true;k.waiting=0;return;}
        if(k.waiting<(k.lostFocus?.4f:5.f))return;
        phase=k.lostFocus?'c':'x';if(k.hide)k.hide();
    }
    k.open=false;lastPanel.clear();
    if(phase=='x') {
        LOG("NAME_KEYBOARD fallback");
        k.failed=true;selected=0;careerMessage="Quest keyboard unavailable. Pick letters here.";return;
    }
    if(removed)careerMessage="Some characters were removed. Check the name, then OK.";
    else if(nameDraft.empty())careerMessage="Enter a name to continue.";
    else if(phase=='d')k.submit=true;
    selected=nameDraft.empty()?0:3;
}
void App::cancelProfileName() {
    if(!profileEntryValid()||pendingCareerSave){clearProfileEntry();leaveOriginalHubToSetup();return;}
    namePage=false;profileEntryStage=ProfileEntryStage::Racer;
    const auto placed=placeFront;enterCareerPreview(true);placeFront=placed;lastPanel.clear();renderedPanelContext=-1;
}
void App::finishRecords() {
    recordOutcome.clear();
    if (!careerSave || !vehicle || !vehicle->race().finished())
        return;
    if(namedCareer&&(!namedContextValid()||!careerSelection.profileId||activeProfileIdentity!=careerSelection.profileId)) {
        recordOutcome="Racer changed - record not saved";return;
    }
    try {
        auto next = pendingCareerSave ? *pendingCareerSave : *careerSave;
        const auto holder =
            careerActive && careerRun ? careerRun->profile() : next.profile(careerSelection.slot);
        const std::string name = holder.name.empty() ? "Quest pilot" : holder.name;
        auto updated = next.recordRace(recordCourse(trackIndex), activeMirrored, vehicle->race().score,
                                       unsigned(vehicle->race().lapCount), name, unsigned(activePilot));
        if (updated.race)
            recordOutcome = "New three-lap record";
        if (updated.lap)
            recordOutcome += (recordOutcome.empty() ? "" : " | ") + std::string("New lap record");
        if (updated.race || updated.lap)
            pendingCareerSave = next;
    } catch (const std::exception &e) {
        recordOutcome = "Record could not be saved";
        LOG("RECORD_ERROR %s", e.what());
    }
    if (pendingCareerSave)
        saveCareer();
}
std::string App::recordsPanel() const {
    std::ostringstream s;
    s << "COURSE RECORDS\n\n" << (selected == 0 ? "> " : "  ") << trackCatalog[recordsTrack].name << '\n';
    s << (selected == 1 ? "> " : "  ") << "Layout: " << (recordsMirrored ? "mirrored" : "original") << "\n\n";
    if (!careerSave)
        s << "Load game data to see records\n";
    else {
        const auto course = recordCourse(recordsTrack);
        for (bool race : {true, false}) {
            const auto record = careerSave->record(course, recordsMirrored, race);
            s << (race ? "Three laps: " : "Best lap: ")
              << (record.set() ? formatRaceTime(record.seconds) : "--:--.---") << '\n';
            if (record.set())
                s << record.name << " / " << (record.pilot < 23 ? pilotNames[record.pilot] : "Unknown pilot")
                  << '\n';
            s << '\n';
        }
    }
    s << (selected == 2 ? "> " : "  ") << "Back to race setup";
    return s.str();
}
bool App::changesScene(const MenuAction &action) const {
    if(pcImportOpen())return false;
    if(profileMenuOpen()&&namePage)return false;
    if(profileMenuOpen())return !pendingCareerSave&&!profileRemoveConfirmation&&(action.back||action.activate&&profileInputReady()&&selected==int(namedCareer->profiles().size()+2)||
        action.activate&&selected==int(namedCareer->profiles().size()+3)&&careerSelection.profileId&&profileInputReady());
    if(stationaryMenus&&garageOpen()&&!upgradesOpen())
        return action.back||action.activate||action.direction!=0;
    if(stationaryMenus&&(
        (garageOpen()&&!upgradesOpen()&&(action.back||(action.activate&&selected==37)))||
        (shopFrontendOpen()&&frontShop&&frontShop->junkyard&&
         (action.back||(action.activate&&selected==3)))))return true;
    if(stationaryMenus&&shopFrontendOpen()) {
        if(frontShopDroids&&(action.back||(action.activate&&selected==2)))return true;
        if(!frontShopDroids&&!frontShopDetails&&!junkyardPage&&action.activate&&selected==2&&frontShopReady&&careerSave&&shopDroidsForSale())return true;
    }
    if(originalHubOpen()) {
        if(action.back)return originalHubRoom!=3;
        if(!action.activate||!originalHubValid()||!originalHubPanelReady||pendingCareerSave||selected<0||size_t(selected)>=hubActions().size()||
            (careerActive&&vehicle&&!vehicle->race().finished()))return false;
        const auto target=frontendHubDestination(hubActions()[selected]);
        return target.start||target.room!=int(originalHubRoom)||(stationaryMenus&&originalHubRoom==3);
    }
    if(originalHubContext&&originalHubValid()) {
        if(frontendOpen()&&action.activate&&((menuPage==6&&selected==39)||(menuPage==5&&frontDetails&&selected==35)))return false;
        if(frontendOpen()&&(action.back||action.activate&&selected==37)&&!frontDetails) {
            if(upgradesOpen()||hubDirectInspection||menuPage==6||menuPage==5)return false;
        }
        if(shopFrontendOpen()&&(action.back||action.activate&&selected==3)&&!frontUpgradeSlot)return false;
    }
    if(action.back)return careerHubOpen()||(frontendOpen()&&!frontDetails)||
        (shopFrontendOpen()&&!frontShopDetails&&!frontShopDroids);
    if(!action.activate||!menu||!loaded||recordsPage||namePage||raceResults)return false;
    if(selected==68)return true;
    if(frontendOpen()) {
        if(selected==37)return !frontDetails;
        if(upgradesOpen())return selected==43&&upgradeReady()&&!pendingCareerSave;
        if(garageOpen())return stationaryMenus&&(selected==40||selected==41||selected==42);
        if(frontCareerSelection&&(!careerPreviewValid()||(menuPage==5&&frontDetails&&
            !careerTrackPlayable(careerSave->profile(frontCareerSelection->slot),frontCareerSelection->circuit,frontCareerSelection->track))))return false;
        return !pendingCareerSave&&((menuPage==6&&selected==39)||(menuPage==5&&selected==35&&frontDetails));
    }
    if(shopFrontendOpen())return selected==3;
    if(pendingCareerSave)return false;
    if(careerPage)return careerSave&&(selected==0||selected==3||selected==4||selected==8||selected==9||selected==7)&&
        !(careerActive&&vehicle&&!vehicle->race().finished());
    if(selected==23)return true;
    return !careerActive&&(selected==10||selected==21);
}
void App::dispatchMenuAction(int direction,bool activate,bool back) {
    if(vehicleIntroOpen()) {
        if(menuFade.busy()&&menuFade.phase!=FrontendSceneFade::Phase::Loading)return;
        if(back||activate) {
            if(!vehicleIntroError.empty()&&activate&&!back&&!vehicleIntroJob.valid())clearVehicleIntroAssets();
            else skipVehicleIntro();
        }
        return;
    }
    if(tauntOpen()) {
        if(menuFade.busy()&&menuFade.phase!=FrontendSceneFade::Phase::Loading)return;
        if(back||activate) {
            if(!tauntError.empty()&&activate&&!back&&!tauntJob.valid())clearTauntAssets();
            else skipTaunt();
        }
        return;
    }
    if(titleOpen()) {if(back)changeTitle(true);else if(activate)changeTitle();return;}
    if(back&&backFromLaunch())return;
    if(menuFade.busy())return;
    if(shopFrontendOpen()&&!back&&!frontShopDetails&&!frontShopDroids&&
       (!activate||selected==4||selected==5)) {
        const int step=activate?(selected==4?-1:1):direction;
        selected=0;changeCareer(step,false);return;
    }
    if(activate&&freeLaunch)cancelFreeLaunch();
    if(activate&&careerLaunch)cancelCareerLaunch();
    const MenuAction action{direction,activate,back,menuTauntModifier};
    if(changesScene(action)) {
        pendingMenuAction=action;pendingMenuSelection=selected;pendingMenuContext=panelContext();
        const bool cancel=back||(frontendOpen()&&selected==37)||(shopFrontendOpen()&&selected==3)||(careerHubOpen()&&!originalHubOpen()&&selected==7);
        frontMenuSounds.emit(originalMenuSound(cancel?77:84));
        menuFade.begin();frontShopDirection=0;menuBeams={};
    }else {
        if(pauseRootOpen()||pauseSettings||titleSettings)
            frontMenuSounds.emit(originalMenuSound(back?77:activate?84:88));
        if(back)backMenu();else change(direction,activate);
    }
}
bool App::menuDestinationReady() const {
    if(pcImportOpen())return pcInputReady();
    if(titleOpen())return !titleError.empty()||(titleReady()&&!placePanel&&!placeFront);
    if(profileMenuOpen())return !profileAssetsError.empty()||profileMenuReady();
    if(profileRacerSaving&&careerWrite.valid())return false;
    if(vehicleIntroOpen())return !vehicleIntroError.empty()||(vehicleIntroViewReady()&&!placeFront&&renderedPanelContext==panelContext());
    if(tauntOpen())return !tauntError.empty()||(tauntViewReady()&&!placeFront&&renderedPanelContext==panelContext());
    if(unlockOpen())return !unlockError.empty()||(unlockViewReady()&&!placeFront&&renderedPanelContext==panelContext());
    if(ceremonyOpen())return !ceremonyError.empty()||
        (ceremonyViewReady()&&!placeFront&&renderedPanelContext==panelContext());
    if(standingsOpen())return !resultsError.empty()||!frontError.empty()||
        (standingsReady()&&frontReady&&frontScene&&frontRevision==gameRevision&&!placeFront&&renderedPanelContext==panelContext());
    if(menu&&renderedPanelContext!=panelContext())return false;
    if(originalHubOpen()&&careerLaunchAfterSave&&careerWrite.valid())return false;
    if(originalHubOpen()&&!originalHubValid())return true;
    if(shopSceneOpen()) {
        if(!frontShopError.empty()||!frontShopPilotError.empty())return true;
        return shopSceneReady()&&frontShopPilotReady&&frontShopPilot&&!placeFront&&
            frontShopRevision==gameRevision&&frontShopPilotRevision==gameRevision&&
            (!careerSave||frontShopPilot->pilot==careerSave->profile(careerSelection.slot).pilot);
    }
    if(frontendOpen()||careerHubOpen()) {
        if(garageSceneOpen())return !frontError.empty()||!frontGarageError.empty()||(upgradesOpen()&&!frontUpgradeError.empty())||
            (frontReady&&frontScene&&frontRevision==gameRevision&&!placeFront&&frontGarageReady&&frontGarage&&
             frontGarageRevision==gameRevision&&frontGarage->racer.pilot==unsigned(frontPilot)&&frontGarage->ownedDroids==garageDroidCount()&&(!upgradesOpen()||upgradeReady()));
        if(!frontError.empty()||(menuPage==6&&!frontRacerError.empty()))return true;
        return frontReady&&frontScene&&!placeFront&&frontRevision==gameRevision&&
            (careerHubOpen()||menuPage!=6||(frontRacerReady&&frontRacer&&frontRacerRevision==gameRevision&&frontRacer->pilot==unsigned(frontPilot)));
    }
    return !trackJob.valid()&&!stagingTrack&&!(reloadTrack&&!loadAttempted);
}
void App::advanceMenuFade(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid menu fade time");
    if(finishConfirmActive) {
        if(!finishOpen()||pendingResultsAction!=1||pendingResultsSerial!=resultsSerial){finishConfirmRemaining=-1;finishConfirmFirst=finishConfirmActive=false;}
        else {
            if(finishConfirmRemaining<0) {
                finishConfirmActive=finishConfirmFirst=false;
                menuFade.phase=FrontendSceneFade::Phase::Loading;menuFade.ramp.alpha=menuFade.ramp.drawnAlpha=255;
                commitResultsAction();lastPanel.clear();renderedPanelContext=-1;return;
            }
            if(finishConfirmFirst)finishConfirmFirst=false;
            else finishConfirmRemaining=float(double(finishConfirmRemaining)-dt);
            menuFade.ramp.drawnAlpha=unsigned(std::clamp((.5-double(finishConfirmRemaining))*1020.,0.,255.));
            return;
        }
    }
    if(menuFade.advance(dt,menuDestinationReady())) {
        if(pendingVehicleIntroAction){finishVehicleIntro();return;}
        if(pendingTauntAction) {
            const unsigned action=pendingTauntAction;pendingTauntAction=0;
            if(action==1&&careerLaunch){tauntActive=true;placeFront=true;}
            else {tauntActive=false;clearTauntAssets();}
            lastPanel.clear();renderedPanelContext=-1;return;
        }
        if(pendingResultsAction){commitResultsAction();lastPanel.clear();renderedPanelContext=-1;return;}
        if(!pendingMenuAction)return;
        const auto action=*pendingMenuAction;pendingMenuAction.reset();
        // Async save/focus/loading outcomes can invalidate a queued page action.
        if(panelContext()==pendingMenuContext&&selected==pendingMenuSelection) {
            const auto sounds=frontMenuSounds;
            const auto held=menuTauntModifier;menuTauntModifier=action.tauntModifier;
            if(action.back)backMenu();else change(action.direction,action.activate);
            menuTauntModifier=held;
            frontMenuSounds=sounds; // Confirmation already sounded when input was accepted.
        }
        // Even an unchanged error page must be redrawn before revealing it.
        lastPanel.clear();renderedPanelContext=-1;
    }
}
void App::change(int direction, bool activate) {
    if(pcImportOpen()){if(lanPage!=LanPage::None)changeLan(direction,activate);else changePcImport(activate);return;}
    // Imported files are known, but the initial track is still being prepared.
    // Do not let hidden first-run setup actions interrupt normal startup.
    if(!loaded&&!gameRevision.empty())return;
    if(frontendOpen()) {
        if(upgradesOpen()) {
            if(activate&&selected==37){frontMenuSounds.emit(originalMenuSound(77));leaveFrontend();}
            else if(!activate)navigateUpgrades(direction,0);
            else if(selected==43&&upgradeReady())openUpgradeShop();
            lastPanel.clear();return;
        }
        if(((originalHubContext&&!originalHubValid())||(frontCareerSelection&&!careerPreviewValid()))&&selected!=37){lastPanel.clear();return;}
        if(menuPage==5&&frontDetails&&selected>=44&&selected<=48) {
            changeCourseDetailOption(selected==44?FrontendCourseOption::Laps:selected==45?FrontendCourseOption::Racers:
                selected==46?FrontendCourseOption::AiSpeed:selected==47?FrontendCourseOption::Mirror:FrontendCourseOption::Winnings,direction);return;
        }
        if(garageOpen()) {
            if(activate&&selected==37){frontMenuSounds.emit(originalMenuSound(77));leaveFrontend();}
            else if(frontGarageReady&&frontGarage&&frontGarage->racer.pilot==unsigned(frontPilot)&&frontGarageRevision==gameRevision) {
                const int step=activate?1:direction;
                if(stationaryMenus) {
                    garageComfortStop=garageComfortChoice=unsigned((int(garageComfortStop)+step+4)%4);
                    menuComfortView.valid=false;
                }else frontGarage->selectView(step);
                frontMenuSounds.emit(originalMenuSound(88));
            }
            lastPanel.clear();return;
        }
        if(menuPage==6) {
            if(!activate||selected==70||selected==71) {
                const int step=selected==70?-1:selected==71?1:direction;
                for(unsigned i=0;i<23;++i) {
                    frontPilot=(frontPilot+step+23)%23;
                    if(!frontCareerSelection||(careerSave->profile(frontCareerSelection->slot).pilots&(1u<<frontPilot)))break;
                }
                frontRacerError.clear();frontMenuSounds.emit(originalMenuSound(88));
            }
            else if(activate&&selected==39) {
                if(pendingCareerSave){if(profileRacerSaving&&!careerWrite.valid()&&profileEntryValid())saveCareer();else status="Career save pending; return to Tournament to retry.";lastPanel.clear();return;}
                if(frontCareerSelection) {
                    if(!(careerSave->profile(frontCareerSelection->slot).pilots&(1u<<frontPilot)))return;
                    // Retail SelectVehicle commits the profile before returning
                    // to Main Menu, so garage/shop views use the confirmed pod.
                    auto next=*careerSave;auto profile=next.profile(frontCareerSelection->slot);
                    profile.pilot=uint8_t(frontPilot);next.setProfile(profile);
                    pendingRacerChoiceSlot=frontCareerSelection->slot;pendingCareerSave=std::move(next);
                    const bool initial=profileEntryValid()&&profileEntryStage==ProfileEntryStage::Racer;
                    profileRacerSaving=initial;
                    careerPilot=unsigned(frontPilot);careerLaunchAfterSave=false;saveCareer();
                    frontMenuSounds.emit(originalMenuSound(84));if(!initial)leaveFrontend();
                }else {
                    settings.pilot=frontPilot;reloadTrack=true;loadAttempted=false;raceResults=false;
                    frontMenuSounds.emit(originalMenuSound(84));leaveFrontend();saveSettings();
                }
            }else if(activate&&selected==37){frontMenuSounds.emit(originalMenuSound(77));leaveFrontend();}
            lastPanel.clear();return;
        }
        if(selected==35&&frontDetails&&pendingCareerSave) {
            status="Career save pending; return to Tournament to retry.";lastPanel.clear();return;
        }
        if(!frontDetails&&(!activate||selected==70||selected==71||selected>=leagueUpAction)) {
            const auto state=courseSelectionSnapshot();
            unsigned circuit=state.circuit,track=state.selected;
            if(activate&&(selected==leagueUpAction||selected==leagueDownAction)) {
                circuit=(int(circuit)+(selected==leagueUpAction?-1:1)+4)%4;
                track=std::min(track,unsigned(careerRules.counts.at(circuit))-1);
            }else if(activate&&selected>=firstCourseTileAction) {
                track=unsigned(selected-firstCourseTileAction);
                if(track>=state.count)return;
            }else {
                const int step=activate?(selected==70?-1:1):direction;
                track=(int(track)+step+int(state.count))%int(state.count);
            }
            frontCourse=careerCourseCatalog(circuit,track);
            if(frontCareerSelection) {
                frontCareerSelection->circuit=circuit;
                frontCareerSelection->track=track;
            }
            frontMenuSounds.emit(originalMenuSound(88));
        }
        else if(activate&&selected==35) {
            if(frontDetails&&frontCareerSelection&&!careerTrackPlayable(careerSave->profile(frontCareerSelection->slot),frontCareerSelection->circuit,frontCareerSelection->track))return;
            frontMenuSounds.emit(originalMenuSound(84));
            if(!frontDetails) {
                // CourseInfo opens on its affirmative action so repeated A
                // presses follow the normal race-setup path without a stick
                // movement between screens.
                frontDetails=true;selected=35;
            }
            else {
                if(frontCareerSelection){
                    careerSelection.circuit=frontCareerSelection->circuit;
                    if(originalHubContext)originalHubContext->circuit=careerSelection.circuit;
                    if(profileEntrySelection)profileEntrySelection->circuit=careerSelection.circuit;
                    careerSelection.track=frontCareerSelection->track;careerSelection.purse=frontCareerSelection->purse;
                    careerSelection.mirrored=frontCareerSelection->mirrored;leaveFrontend(true);}
                else {trackIndex=frontCourse;reloadTrack=true;loadAttempted=false;leaveFrontend(originalHubContext&&!careerSelection.tournament);}
            }
        } else if(activate&&selected==37) {
            frontMenuSounds.emit(originalMenuSound(77));
            // Detail-only actions (laps, racers, AI, mirror and winnings) are
            // invalid on the planet selector. A tracked ray can leave one
            // focused when Back is pressed, so restore the retail OK focus.
            if(frontDetails){frontDetails=false;selected=35;}else leaveFrontend();
        }
        lastPanel.clear();return;
    }
    if (recordsPage) {
        if (selected == 0)
            recordsTrack =
                (recordsTrack + direction + int(std::size(trackCatalog))) % int(std::size(trackCatalog));
        else if (selected == 1)
            recordsMirrored = !recordsMirrored;
        else {
            if (!activate)
                return;
            recordsPage = false;
            selected = 24;
        }
        lastPanel.clear();
        return;
    }
    if (careerPage) {
        changeCareer(direction, activate);
        return;
    }
    if (!activate && !(selected >= 94 && selected <= 102) && selected != 79 && selected != 80 && selected != 77 && (selected == 0 || selected == 1 || selected == 9 || 
                      selected == 23 || selected == 24 || (selected >= 26 && selected != 54 &&
                       selected != 74 && selected != 56 && selected != 59 && selected != 72 && selected != 87 && selected != 88 && selected != 92 &&
                       (selected < 62 || selected > 65)) || (selected>=66 && selected!=72 && selected!=74 && selected!=86 && selected!=87 && selected!=88 && selected!=92)))
        return;
    if (pendingCareerSave && selected != 23) {
        status = "Career save pending; open Tournament to retry.";
        return;
    }
    switch (selected) {
#if RQ_VIDEO_CAPTURE
    case 81:
        toggleMenuTake();
        return;
    case 79:
        filmMode = (filmMode + (direction<0 ? FilmCamera::Count-1 : 1)) % FilmCamera::Count;
        lastPanel.clear();
        feedback();
        return;
    case 80:
        filmHigh = !filmHigh;
        lastPanel.clear();
        feedback();
        return;
    case 78:
        capture.armed = !capture.armed || menuTake;
        menuTake = false;
        capture.report = capture.armed ? "armed for next run" : "off";
        lastPanel.clear();
        feedback();
        return;
#endif
    case 93:
        menuPage = 12;
        selected = 94;
        lastPanel.clear();
        feedback();
        return;
    case 94:
        settings.force.enabled = !settings.force.enabled;
        break;
    case 95: // The strength has no OFF, as in the original.
        settings.force.strength = (settings.force.strength - 1 + (direction < 0 ? 2 : 1)) % 3 + 1;
        break;
    case 96:
    case 97:
    case 98:
    case 99:
    case 100: {
        int *levels[] = {&settings.force.autoCenter, &settings.force.collisions, &settings.force.damage,
                         &settings.force.terrain, &settings.force.podActions};
        int &level = *levels[selected - 96];
        level = (level + (direction < 0 ? 3 : 1)) % 4;
        break;
    }
    case 101:
        settings.force.gForces = !settings.force.gForces;
        break;
    case 102:
        settings.force.engineRumble = !settings.force.engineRumble;
        break;
    case 103:
        settings.force = {};
        break;
    case 77:
        settings.leftHanded = !settings.leftHanded;
        tiltSteering.reset();
        break;
    case 82:
        // One summary page. The full texts ship beside it in legal/licences.txt.
        if(legalPage.empty()) {
            const auto bytes=packagedAsset("legal/about.txt");
            legalPage.assign(bytes.data.begin(),bytes.data.end());
            if(legalPage.empty())return;
        }
        menuPage=10;selected=30;lastPanel.clear();feedback();return;
    case 75:
        menuPage = 9;
        selected = 30; // Cancel is the default and Back uses the same route.
        lastPanel.clear();
        feedback();
        return;
    case 76: {
        if (menuPage != 9 || !activate) return;
        const Settings previous = settings;
        settings = Settings{};
        settings.pilot = previous.pilot;
        settings.hdTextures = previous.hdTextures; // Belongs to the added files, and would reload a race.
        if (!saveSettings()) {
            settings = previous;
            status = "Could not save defaults. Settings unchanged.";
        } else {
            endFreeRoam();
            gripAlignment.cancel();
            recenterDriving = driving;
            tiltSteering.reset();
            followCamera.reset();
            rivalDoppler.reset();
            radarPublished = false;
            radarClock = .1f;
            radarAlpha = 0;
            applyRefresh();
            status = "Settings restored to defaults.";
        }
        leaveSettingsPage();
        feedback();
        return;
    }
    case 66:
        pauseSettings=false;menu=false;tiltSteering.reset();startPlanetIntroduction();feedback();return;
    case 67:
        pauseSettings=false;resetPosition();menu=false;tiltSteering.reset();startPlanetIntroduction();feedback();return;
    case 68:
        endFreeRoam();
        if(lanRacing){retireLan();feedback();return;}
        pauseSettings=false;cancelCareerLaunch();cancelFreeLaunch();raceResults=false;
        openPlanetsAfterRace();
        simulationTime=0;lastPanel.clear();feedback();return;
    case 69:
        pauseSettings=true;menuPage=0;selected=26;lastPanel.clear();feedback();return;
    case 73:
        if(freeRoam)endFreeRoam();
        else {
            if(!loaded||!vehicle||reloadTrack||trackJob.valid()||stagingTrack||vehicle->race().finished()) {
                status="Start a race before entering free roam.";break;
            }
            roamWasDriving=driving;roamReturnPosition=position;roamReturnYaw=yaw;
            freeRoam=true;driving=false;simulationTime=0;
            waitForRoamTriggerRelease=previousMenuTriggers[0] || previousMenuTriggers[1];
            menu=false;pauseSettings=false;menuPage=0;selected=66;
            menuBeams={};tiltSteering.reset();lastPanel.clear();feedback();return;
        }
        status="Free roam ended. Continue to resume your race.";
        break;
    case 88:
        if (hdPack)
            settings.hdTextures = settings.hdTextures ? 0 : 8;
        break;
    case 89:
        if (activate) { callActivity("addTexturePack"); feedback(); }
        return;
    case 90:
        if (activate) { callActivity("openTexturePackPage"); feedback(); }
        return;
    case 91:
        if (activate) { callActivity("chooseTexturePack"); feedback(); }
        return;
    case 92:
        settings.throttleLevers=!settings.throttleLevers;
        status=settings.throttleLevers
            ? "Throttle levers move with the pod's controls in cockpit views, in every steering mode."
            : "Throttle levers are hidden. HOTAS steering still works.";
        break;
    case 86:
        settings.raceAntialiasing=!settings.raceAntialiasing;
        status=settings.raceAntialiasing
            ? "Smooths jagged and shimmering edges in races. Turn off if races stutter."
            : "Race edges are not smoothed. Menus are always smoothed.";
        break;
    case 87:
        settings.raceDisplay=(settings.raceDisplay+(direction<0?2:1))%3;
        resetRaceHud();
        status=settings.raceDisplay==0?"Instruments on the cockpit dashboard only."
            :settings.raceDisplay==1?"The original race HUD, in every race view. Replaces the dashboard."
            :"The original race HUD, plus the cockpit dashboard.";
        break;
    case 72:
        settings.controllerModels=!settings.controllerModels;
        status=settings.controllerModels
            ? "Animated controller models are visible during play."
            : "Animated controller models are hidden during play; aiming rays remain visible in menus.";
        break;
    case 62:
        settings.dynamicVehicleShadows=!settings.dynamicVehicleShadows;
        status="Dynamic shadows follow every craft and its animated engine/body placement.";
        break;
    case 63:
        settings.fullSceneryDistance=!settings.fullSceneryDistance;
        status="Full scenery distance removes the original course draw cutoff.";
        break;
    case 64:
        settings.animatedRivals=!settings.animatedRivals;
        status="Rival engines, cockpits and steering animation use the detailed craft path.";
        break;
    case 65:
        settings.fullRivalDetail=!settings.fullRivalDetail;
        status="Rivals retain detailed geometry and engine effects until extremely far away.";
        break;
    case 33:
        startIntroduction();
        return;
    case 0:
        if (trackJob.valid() || stagingTrack || (reloadTrack && !loadAttempted))
            return;
        if (loaded) {
            if (careerActive && vehicle && vehicle->race().finished()) {
                careerPage = true;
                selected = 0;
                return;
            }
            if (careerActive && !preparedCareerRace()) {
                careerPage = true;
                selected = 0;
                careerMessage = "Race could not load; select a course and try again.";
                return;
            }
            if (driving && vehicle &&
                (vehicle->needsReset || vehicle->unsupportedSurface ||
                 (timedDriving && vehicle->race().finished())))
                resetPosition();
            menu = false;
            tiltSteering.reset();
            startPlanetIntroduction();
            feedback();
        } else
            findZip();
        return;
    case 1:
        chooseZip();
        return;
    case 5:
        settings.height = std::clamp(settings.height + .05f * direction, -2.f, 2.f);
        break;
    case 9:
        if (careerActive) {
            careerPage = true;
            selected = 0;
            break;
        }
        resetPosition();
        break;
    case 10:
        if (careerActive) {
            careerPage = true;
            selected = 3;
            break;
        }
        if(activate) {
            frontCareerSelection.reset();
            frontCourse=trackIndex;frontDetails=false;menuPage=5;selected=35;placeFront=true;
            frontMenuSounds.emit(originalMenuSound(84));
            if(!frontError.empty()&&!frontJob.valid()) {frontError.clear();frontRevision.clear();}
            lastPanel.clear();return;
        }
        trackIndex = (trackIndex + direction + int(std::size(trackCatalog))) % int(std::size(trackCatalog));
        reloadTrack = true;
        loadAttempted = false;
        break;
    case 11:
        if (!loaded)
            return;
        if (!vehicle) {
            status = drivingError;
            break;
        }
        {
            int mode = fieldRacing ? 3 : (driving ? timedDriving ? 2 : 1 : 0);
            mode = (mode + direction + 4) % 4;
            if (mode == 3 && !raceField) {
                status = raceError;
                break;
            }
            driving = mode != 0;
            timedDriving = mode >= 2;
            fieldRacing = mode == 3;
            if (careerActive) {
                careerActive = false;
                careerRun.reset();
                ++careerLoadRevision;
                reloadTrack = true;
                loadAttempted = false;
            }
        }
        resetPosition();
        status = fieldRacing    ? std::to_string(desiredRaceOptions().racers)+" racers, "+std::to_string(desiredRaceOptions().laps)+boostedStartHint()
                 : timedDriving ? std::to_string(desiredRaceOptions().laps)+boostedStartHint()
                 : driving && settings.steeringMode == 6 ? (settings.leftHanded ? "RT: slide | LT: charge | X: boost | hold A: repair" : "LT: slide | RT: charge | A: boost | hold X: repair")
                 : driving      ? (settings.leftHanded ? "R grip: slide | L grip: charge | X: boost | hold A: repair" : "L grip: slide | R grip: charge | A: boost | hold X: repair")
                                : "Free exploration";
        break;
    case 12:
        settings.steeringMode = (settings.steeringMode + direction + 7) % 7;
        tiltSteering.reset();
        status = settings.steeringMode == 4
                     ? "Resume with tips comfortably forward. Raise right tip: left turn; left tip: right turn."
                 : settings.steeringMode == 5
                     ? "Hold a big steering wheel in both hands and turn it. Hands level: straight ahead."
                 : settings.steeringMode == 6
                     ? "Rest your arms: that is full power. Slide one hand back to turn that way, or both back to brake."
                     : "Hold hands comfortably; resume sets tilt center. Meta button recenters the view.";
        break;
    case 13:
        settings.tiltRange = std::clamp(settings.tiltRange + 5 * direction, 15.f, 60.f);
        tiltSteering.reset();
        break;
    case 14:
        settings.tiltCurve = (settings.tiltCurve + direction + 3) % 3;
        tiltSteering.reset();
        status = "Curves soften small turns, then build faster toward full lock.";
        break;
    case 15:
        settings.tiltDeadZone = std::clamp(settings.tiltDeadZone + direction, 0.f, 8.f);
        tiltSteering.reset();
        status = "Small differences inside the dead zone keep steering centered.";
        break;
    case 16:
        settings.rideSmoothing = (settings.rideSmoothing + direction + 4) % 4;
        if (driving && vehicle) {
            ride.reset(seatedViewPosition(podBodyPose(vehicle->position, vehicle->forward, vehicle->up),
                                          podOffsets, seatedEye, seatLift)
                           .y);
            updateDrivingView(1);
        }
        status = "Ride smoothing softens vertical slope transitions.";
        break;
    case 54:
        settings.rivalDoppler=!settings.rivalDoppler;rivalDoppler.reset();
        break;
    case 74:
        settings.showRadar=!settings.showRadar;
        radarPublished=false;radarClock=.1f;radarAlpha=0;
        status=settings.showRadar?"Race map visible in cockpit and follow views.":"Race map hidden.";
        break;
    case 56:
        settings.radarMode=settings.radarMode==1?2:1;
        radarPublished=false;radarClock=.1f;
        status="Map range changes how much of the course you see.";
        break;
    case 59:
        cycleRaceView(direction);
        status = settings.raceView==4
            ? "Full immersion follows the pilot position and all cockpit pitch, roll and swing."
            : "Race view: cockpit or smooth drone follow at near, medium or far distance.";
        break;
    case 17:
        settings.effectsVolume = std::clamp(settings.effectsVolume + .1f * direction, 0.f, 1.f);
        break;
    case 18:
        settings.musicVolume = std::clamp(settings.musicVolume + .1f * direction, 0.f, 1.f);
        break;
    case 31:
        if (!driving || !loaded) {
            status = "Choose a driving mode before aligning the seat.";
        } else if (gripAlignment.active) {
            gripAlignment.cancel();
            status = "Grip alignment cancelled.";
        } else {
            gripAlignment.begin();
            status = "Hands equally forward. Squeeze both grips to align instantly.";
        }
        lastPanel.clear();
        return;
    case 21:
        if (careerActive) {
            careerPage = true;
            selected = 4;
            break;
        }
        if (!loaded)
            return;
        if(activate) {
            frontCareerSelection.reset();
            frontPilot=settings.pilot;frontDetails=false;menuPage=6;selected=39;placeFront=true;
            frontRacerAngle=360;frontRacerTransition=0;
            frontRacerError.clear();frontMenuSounds.emit(originalMenuSound(84));lastPanel.clear();return;
        }
        settings.pilot = (settings.pilot + direction + 23) % 23;
        reloadTrack = true;
        loadAttempted = false;
        raceResults = false;
        break;
    case 22:
        settings.stableCockpit = !settings.stableCockpit;
        break;
    case 23:
        if(!frontError.empty()&&!frontJob.valid()){frontError.clear();frontRevision.clear();}
        if(careerSave&&!pendingCareerSave&&!(careerActive&&vehicle&&!vehicle->race().finished())) {
            originalHubContext.reset();originalHubSelection=0;careerMessage.clear();
            if(careerProfileConfirmed())enterOriginalHub();else {leaveOriginalHubToSetup();if(!namedCareer)selected=0;}
        }else {leaveOriginalHubToSetup();selected=pendingCareerSave?6:0;}
        break;
    case 24:
        recordsPage = true;
        recordsTrack = trackIndex;
        recordsMirrored = activeMirrored;
        selected = 0;
        break;
    case 25:
        if (careerActive) {
            status = "Tournament uses the original layout. Choose a free race mode first.";
            break;
        }
        mirrored = !mirrored;
        reloadTrack = true;
        loadAttempted = false;
        raceResults = false;
        break;
    case 26:
    case 27:
    case 28:
    case 29:
        menuPage = selected - 25;
        selected = mainMenuActions().front();
        lastPanel.clear();
        feedback();
        return;
    case 49:
        openPcImport();return;
    case 50:
        settings.sunEffects=!settings.sunEffects;
        break;
    case 51:
        settings.weatherEffects=!settings.weatherEffects;weather.hide();weatherViewValid=false;
        if(!weatherPart.meshes.empty())weatherPart.meshes[0].count=0;
        break;
    case 52:
        settings.sceneryLights=!settings.sceneryLights;
        break;
    case 53:
        settings.podReflections=!settings.podReflections;
        break;
    case 30:
        leaveSettingsPage();
        feedback();
        return;
    }
    saveSettings();
    feedback();
    lastPanel.clear();
}
bool App::tiltInput(float dt, XrTime time, float &value) {
    std::array<Mat4, 2> poses;
    std::array<bool, 2> tracked{};
    const bool throttles = settings.steeringMode == 6;
    constexpr XrSpaceLocationFlags required =
        XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
    for (int hand = 0; hand < 2; ++hand) {
        const bool wheel = settings.steeringMode == 5 || throttles;
        if (!wheel && settings.steeringMode != 4 && !(settings.steeringMode & (1 << hand)))
            continue;
        // A wheel has a real left and right side, whichever hand has the throttle.
        const int physical = wheel ? hand : settings.mappedHand(hand);
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.action = aim;
        info.subactionPath = hands[physical];
        XrActionStatePose state{XR_TYPE_ACTION_STATE_POSE};
        XR(xrGetActionStatePose(session, &info, &state));
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        XrSpace space = wheel ? steeringSpaces[physical] : handSpaces[physical];
        // The headset keeps estimating a hand that briefly leaves its cameras,
        // such as one held low in the lap. Steer on that rather than pausing.
        const XrSpaceLocationFlags needed = required | (wheel ? XR_SPACE_LOCATION_POSITION_VALID_BIT : 0);
        if (state.isActive && XR_SUCCEEDED(xrLocateSpace(space, local, time, &location)) &&
            (location.locationFlags & needed) == needed) {
            poses[hand] = wheel ? inverseRigid(drivingTrackingOrigin) * pose(location.pose) : pose(location.pose);
            tracked[hand] = true;
        }
    }
    if (throttles) {
        // Hold steady for the moment in which the headset recenters the seat.
        if (recenterDriving || (trackingChangeTime && time >= trackingChangeTime)) {
            value = steeringInput;
            return true;
        }
        const bool ready = tiltSteering.ready();
        unsigned returned = 0;
        // Squeezing a grip makes the present place of that hand its resting place.
        for (int hand = 0; hand < 2; ++hand) {
            const bool held = analog(grip, settings.mappedHand(hand)) > .55f;
            if (held && !previousRestGrip[hand]) {
                tiltSteering.restThrottle(hand);
                handPulse(hand);
                LOG("THROTTLE_REST_SET hand=%d", hand);
            }
            previousRestGrip[hand] = held;
        }
        const bool waiting = timedDriving && vehicle && vehicle->race().countdown();
        const bool valid = tiltSteering.updateThrottles({poses[0].point({}), poses[1].point({})}, tracked, settings.tiltRange,
                                                        dt, value, returned, settings.tiltDeadZone, settings.tiltCurve, waiting);
        // A tap marks the return to full power, for a lever the player cannot feel.
        for (int hand = 0; hand < 2; ++hand)
            if (returned & (1u << hand))
                handPulse(hand);
        if (valid && !ready)
            LOG("THROTTLES_READY slide_cm=%.1f", ThrottleLevers::travel(settings.tiltRange) * 100);
        return valid;
    }
    bool wasReady = tiltSteering.ready();
    bool valid = tiltSteering.update(poses, tracked, settings.steeringMode, settings.tiltRange, dt, value,
                                     false, settings.tiltDeadZone, settings.tiltCurve);
    if (valid && !wasReady) {
        feedback();
        LOG("TILT_CENTER mode=%d range=%.0f curve=%d dead_zone=%.0f", settings.steeringMode,
            settings.tiltRange, settings.tiltCurve, settings.tiltDeadZone);
    }
    return valid;
}
void App::backMenu() {
    cancelProfilePointer();
    if(pcImportOpen()){if(!pendingNamedSelection)closePcImport();return;}
    if(titleOpen()){changeTitle(true);return;}
    if(pendingNamedSelection)return;
    if(profileMenuOpen()) {
        if(namePage&&!creatingNamedProfile) {
            if(!pendingCareerSave)cancelProfileName();
            return;
        }
        if(namePage&&creatingNamedProfile&&!pendingCareerSave) {
            namePage=creatingNamedProfile=false;selected=int(namedCareer->profiles().size());frontMenuSounds.emit(originalMenuSound(71));lastPanel.clear();return;
        }
        if(profileRemoveConfirmation){profileRemoveConfirmation.reset();selected=int(namedCareer->profiles().size()+1);}
        else {profilePage=careerPage=false;if(titleEntry){openTitle();return;}selected=23;}
        lastPanel.clear();return;
    }
    if(namePage&&creatingNamedProfile&&!pendingCareerSave) {
        namePage=creatingNamedProfile=false;selected=int(namedCareer->profiles().size());lastPanel.clear();return;
    }
    if(unlockOpen()) {
        if(menuFade.busy())return;
        if(!unlockError.empty()) {pendingResultsAction=1;pendingResultsSerial=resultsSerial;menuFade.begin();}
        else activateResults();return;
    }
    if(ceremonyOpen()) {
        if(!ceremonyError.empty()&&!menuFade.busy()) {
            pendingResultsAction=5;pendingResultsSerial=resultsSerial;menuFade.begin();frontMenuSounds.emit(originalMenuSound(77));
        }return;
    }
    if(standingsOpen()) {
        if(!menuFade.busy()) {
            pendingResultsAction=3;pendingResultsSerial=resultsSerial;menuFade.begin();frontMenuSounds.emit(originalMenuSound(77));
        }return;
    }
    if(originalHubOpen()) {
        frontMenuSounds.emit(originalMenuSound(77));
        if(!originalHubValid()||pendingCareerSave)leaveOriginalHubToSetup();
        else {
            originalHub=false;originalHubPanelReady=false;const auto sounds=frontMenuSounds;
            enterCareerPreview(false);frontMenuSounds=sounds;
            if((careerSelection.tournament&&!frontCareerSelection)||menuPage!=5){leaveOriginalHubToSetup();return;}
            // MainMenu Cancel enters CourseInfo13, whose Cancel enters planets12.
            // That planet page then returns to racers9, rather than skipping to setup.
            profileEntrySelection=careerSelection;profileEntryAssets=gameRevision;
            profileEntryStage=ProfileEntryStage::Planet;profileRacerSaving=false;
            frontDetails=true;selected=35;
            if(originalHubRoom==3)placeFront=false;
        }
        return;
    }
    if(shopFrontendOpen()&&frontShopDroids) {
        if(leaveDirectDroids())return;
        frontShopDroids=false;selected=0;frontMenuSounds.emit(originalMenuSound(77));lastPanel.clear();return;
    }
    if(shopFrontendOpen()&&frontShopDetails) {
        if(frontShop&&frontShop->inspectionBusy())return;
        shopTradeReaction(false);
        frontShopDetails=false;selected=0;frontMenuSounds.emit(originalMenuSound(77));lastPanel.clear();return;
    }
    if(frontendOpen()) {
        frontMenuSounds.emit(originalMenuSound(77));
        if(menuPage==5&&frontDetails) {frontDetails=false;selected=35;lastPanel.clear();}
        else leaveFrontend();
        return;
    }
    const bool wasOpen = menu;
    if (!loaded) {
        if(menuPage==10)leaveSettingsPage();
        menu = true;
    } else if (namePage) {
        if (!careerWrite.valid()) {
            if(profileEntrySelection){cancelProfileName();return;}
            namePage = false;
            selected = pendingCareerSave ? 6 : 10;
            menu = true;
        }
    } else if (recordsPage) {
        recordsPage = false;
        selected = 24;
        menu = true;
    } else if (shopPage) {
        if(returnToUpgrades())return;
        if(returnToOriginalHub(junkyardPage?1:0))return;
        frontShopDroids=false;
        frontShopDetails=false;
        shopPage = false;
        careerPage = menu = true;
        selected = junkyardPage ? 9 : 8;
    } else if (careerPage) {
        careerPage = false;
        selected = 23;
        menu = true;
    } else if (pendingCareerSave) {
        careerPage = menu = true;
        raceResults = false;
        selected = 6;
    } else if (raceResults) {
        raceResults = false;
        menu = true;
    } else if (menu && (menuPage || titleSettings || pauseSettings)) {
        leaveSettingsPage();
    } else if (menu && timedDriving && vehicle && vehicle->race().finished()) {
        raceResults = true;
    } else {
        menu = !menu;
        if(menu&&pauseRootOpen())selected=66;
    }
    // Keep the same physical panel while navigating or editing settings.
    if (menu && !wasOpen) placePanel = true;
    tiltSteering.reset();
}
void App::input(float dt, XrTime time) {
    frontShopDirection=0;
    if (!focused) {
        menuBeams={};previousMenuTriggers.fill(true);
        raceTauntInput.suppress();
        cancelTitlePointer();
        cancelProfilePointer();
        simulationTime = 0;
        if (driving && settings.steeringMode) {
            if (!menu) placePanel = true;
            menu = true;
            if(pauseRootOpen())selected=66;
            tiltSteering.reset();
        }
        return;
    }
    XrActiveActionSet active{actionSet, XR_NULL_PATH};
    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    XrResult synced = xrSyncActions(session, &sync);
    if (synced == XR_SESSION_NOT_FOCUSED) {
        menuBeams={};previousMenuTriggers.fill(true);
        raceTauntInput.suppress();
        cancelTitlePointer();
        cancelProfilePointer();
        return;
    }
    XR(synced);
#if RQ_VIDEO_CAPTURE
    // The physical left click is otherwise unused in these interactive menus.
    const bool menuClick = button(leftClick);
    if (menuClick && !menuClickHeld && menu && !menuFade.busy() &&
        ((menuTake && capture.active()) || titleOpen() || frontendOpen() || careerHubOpen() || shopFrontendOpen()))
        toggleMenuTake();
    menuClickHeld = menuClick;
#endif
    const std::array<bool,2> held{analog(trigger,settings.mappedHand(0))>.75f,analog(trigger,settings.mappedHand(1))>.75f};
    const bool acceptButton = button(accept);
    const bool backHeld = button(back);
    bool m = button(menuAction), a = acceptButton || held[settings.mappedHand(1)],
         repairHeld = button(repairAction), credits = button(titleCreditsAction);
    menuTauntModifier=analog(grip,0)>.5f;
    const std::array<bool,2> pressed{held[0]&&!previousMenuTriggers[0],held[1]&&!previousMenuTriggers[1]};
    previousMenuTriggers=held;
    const bool leftMenuPressed=pressed[settings.mappedHand(0)];
    const bool acceptButtonPressed = acceptButton && !previousAcceptButton;
    bool acceptPressed = (acceptButton && !previousAcceptButton) || (a && !prevAccept);
    previousAcceptButton = acceptButton;
    referenceAndCreditsInput(credits,menuTauntModifier,trackingChangeTime&&time>=trackingChangeTime);
    const bool backPressed = backHeld && !prevBack;
    prevBack = backHeld;
    const bool wasLeftHanded = settings.leftHanded;
    if (m && !prevMenu) {
        dispatchMenuAction(1,true,true);
    } else if (backPressed && !m) {
        if (!menu && loaded && driving) {
            if (!menuFade.busy() && !raceResults && !gridIntroduction.active) {
                cycleRaceView(1);
                saveSettings();
                feedback();
            }
        } else {
            dispatchMenuAction(1,true,true);
        }
    }
    if (trackJob.valid() || stagingTrack || (reloadTrack && !loadAttempted)) {
        menu = true;
        raceResults = false;
    }
    raceTauntInput.sample(button(tauntAction),loaded&&driving&&vehicle&&collision&&
                          !menu&&!menuFade.busy()&&!gridIntroduction.active);
    XrVector2f left = axis(0), right = axis(1);
    const bool demoStick=menu && menuPage==2 && settings.steeringMode==0;
    const float stickX=demoStick ? controllerGuide(0,controllerDemoPhase(double(time)*1e-9),0).stickX : left.x;
    updateControllerModel(settings.mappedHand(0), {repairHeld ? 1.f : 0.f, credits ? 1.f : 0.f,
                              !settings.leftHanded && m ? 1.f : 0.f, stickX, demoStick ? 0.f : left.y,
                              analog(trigger, 0), analog(grip, 0)});
    updateControllerModel(settings.mappedHand(1), {acceptButton ? 1.f : 0.f, button(back) ? 1.f : 0.f,
                              settings.leftHanded && m ? 1.f : 0.f, right.x, right.y, analog(trigger, 1), analog(grip, 1)});
    if(shopFrontendOpen()&&!menuFade.busy()&&!frontShopDetails&&!frontShopDroids&&selected==0&&!pendingCareerSave)
        frontShopDirection=right.x>.65f?1:right.x<-.65f?-1:0;
    menuCooldown -= dt;
    if (!showMenuBeams() || beamContext!=panelContext())menuBeams={};
    if (menu) {
        simulationTime = 0;
        bool pointerActivated = false;
        std::array<int,2> rows{-1,-1};
        if (!raceResults) acceptPressed = acceptButtonPressed;
        beamContext=panelContext();
        if (showMenuBeams()) {
            for (unsigned hand=0;hand<2;++hand) {
                XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
                constexpr XrSpaceLocationFlags tracked = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                    XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT |
                    XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
                if (XR_FAILED(xrLocateSpace(handSpaces[hand],local,time,&location)) ||
                    (location.locationFlags & tracked) != tracked) {
                    menuBeams[hand]={};
                    if(profilePressedHand==int(hand))cancelProfilePointer();
                    if(titlePressedHand==int(hand))cancelTitlePointer();
                    continue;
                }
                rows[hand]=updateMenuBeam(hand,pose(location.pose),held[hand],pressed[hand],dt,time);
            }
        }
        const bool shopBrowse=shopFrontendOpen()&&!frontShopDetails&&!frontShopDroids;
        const bool horizontalBrowse=shopBrowse||(frontendOpen()&&!frontDetails&&(menuPage==5||menuPage==6||menuPage==7));
        if(titleOpen()) {
            pointerActivated=titleSelectionTrigger(rows,pressed);
            if(pointerActivated)cancelTitlePointer();
            else pointerActivated=titlePointerInput(rows,held,pressed);
            acceptPressed=acceptPressed||pointerActivated;
            pointerActivated=pointerActivated||titlePressedHand>=0;
        } else if(profileMenuOpen()&&!namePage) {
            const bool activated=profilePointerInput(rows,held,pressed);
            pointerActivated=activated||profilePressedHand>=0;
            acceptPressed=activated||(acceptPressed&&profilePressedHand<0);
        } else if(!raceResults) {
            pointerActivated=selectPressedPointer(rows,pressed);
            acceptPressed=acceptPressed||pointerActivated;
        }
        if(!titleOpen())cancelTitlePointer();
        if(!profileMenuOpen()||namePage)cancelProfilePointer();
        if(vehicleIntroOpen()||tauntOpen()) {
            if(acceptPressed||leftMenuPressed||(a&&!prevAccept))dispatchMenuAction();
        } else if (raceResults) {
            scrollResults(left.y,dt);
            if(acceptPressed||leftMenuPressed){activateResults();feedback();}
        } else {
            const bool alternateStick=(profileMenuOpen()&&!namePage)||(titleOpen()&&titleState.pendingDialog);
            const auto nav=alternateStick&&std::max(std::abs(left.x),std::abs(left.y))<=.65f?right:left;
            // A neutral stick ends the repeat delay, including quick taps in succession.
            if(std::max(std::abs(nav.x),std::abs(nav.y))<.35f&&std::abs(right.x)<.35f)menuCooldown=0;
            const bool horizontal=std::abs(nav.x)>std::abs(nav.y);
            if(!pointerActivated&&!acceptPressed&&menuCooldown<=0&&
               std::max(std::abs(nav.x),std::abs(nav.y))>.65f) {
                const int dx=horizontal?(nav.x>0?1:-1):0;
                const int dy=horizontal?0:(nav.y>0?-1:1);
                if(horizontalBrowse) {
                    if(menuPage==5&&dy) {
                        selected=dy<0?leagueUpAction:leagueDownAction;
                        dispatchMenuAction();
                    } else if(dx)dispatchMenuAction(dx,false);
                } else moveMenuFocus(dx,dy);
                menuCooldown=.22f;
                lastPanel.clear();
            }
            const bool garageOrbit=!pointerActivated&&manipulateGarage(right.x,right.y,analog(grip,1)-analog(grip,0),dt);
            if (!alternateStick && !pointerActivated && !acceptPressed && !garageOrbit && menuCooldown <= 0 && std::abs(right.x) > .65f) {
                dispatchMenuAction(right.x > 0 ? 1 : -1, false);
                menuCooldown = .22f;
            }
            if (acceptPressed)dispatchMenuAction(1);
            // After tapping an arrow, A should confirm the displayed racer/course.
            if(horizontalBrowse&&!shopBrowse&&(menuPage==5||menuPage==6)&&!frontDetails&&
               (selected==70||selected==71||selected>=leagueUpAction)&&!menuFade.busy())
                selected=menuPage==6?39:35;
        }
        // Results retain their finish snapshot while the background race continues.
        // A LAN race goes on for everyone else, so the local pod coasts while a menu is open.
        if ((raceResults || (lanRacing && lanPage == LanPage::None && !vehicle->race().finished())) && loaded && driving && vehicle && collision &&
            !standingsOpen() && !ceremonyOpen() && !unlockOpen()) {
            constexpr double step = 1.0 / 120;
            simulationTime += dt;
            int steps = 0;
            while (simulationTime >= step && steps++ < 6) {
                if (fieldRacing) {
                    stepLanRace(step);
                    const bool wasCountdown = vehicle->race().countdown(), wasFinished = vehicle->race().finished();
                    if (!raceFieldReady() || !raceField->step(TrackQueries(*collision), {}, step)) {
                        simulationTime = 0;
                        break;
                    }
                    // The others still have to hear about a start or a lap behind the pause menu.
                    if (lanRacing && !wasFinished && !lanCoasted(wasCountdown)) break;
                } else {
                    if (vehicle->needsReset && !vehicle->unsupportedSurface)
                        vehicle->beginRecovery(TrackQueries(*collision));
                    vehicle->step(TrackQueries(*collision), {}, step);
                }
                if (!raceResults)
                    stepForces(0, step);
                simulationTime -= step;
            }
            simulationTime = std::min(simulationTime, step);
            raceBlend = float(simulationTime / step);
        }
    } else if(menuFade.busy()) {
        simulationTime=0; // Reveal the cockpit before grid introduction/countdown advances.
    } else if (loaded && driving && vehicle && collision) {
        DrivingInput controls;
        controls.throttle = analog(trigger, 1);
        controls.brake = analog(trigger, 0) > .15f;
        controls.analogThrottle = true;
        controls.steering = std::abs(left.x) < .15f ? 0 : left.x; // The original's own dead zone.
        controls.stickSteering = !settings.steeringMode;
        if (settings.steeringMode && !tiltInput(dt, time, controls.steering)) {
            raceTauntInput.suppress();
            status = "Controller tracking lost. Hold hands comfortably and resume.";
            menu = placePanel = true;
            selected = 0;
            simulationTime = 0;
            steeringInput = 0;
            prevMenu = m;
            prevAccept = a;
            LOG("TILT_TRACKING_PAUSE");
            return;
        }
        const bool throttles = settings.steeringMode == 6;
        if (throttles) {
            controls.throttle = tiltSteering.throttles().throttle();
            controls.analogThrottle = false;
            controls.brake = tiltSteering.throttles().braking();
        }
        applyRaceHands(controls, {{analog(trigger, 0), analog(trigger, 1)}, {analog(grip, 0), analog(grip, 1)},
                                  right.x, right.y, button(leftClick), button(titleCreditsAction)},
                       throttles, raceSlide);
        steeringInput = controls.steering;
        moveThrottles(controls, dt);
        controls.boost = button(accept);
        controls.repair = repairHeld;
        unsigned previousBoostEvents = vehicle->boostEvents, previousHeatEvents = vehicle->overheatEvents;
        // Fixed simulation rate and interpolation keep handling independent of display Hz.
        constexpr double step = 1.0 / 120;
        const bool introFrame = gridIntroduction.active;
        if (introFrame) {
            if (acceptButtonPressed) {
                gridIntroduction.skip();
            } else {
                if (raceVoices && raceField) {
                    std::array<int, 16> playing;
                    playing.fill(-1);
                    if (audio)
                        playing = audio->activeSoundIds();
                    auto reply = raceVoices->advance(dt, playing);
                    if (reply.sound >= 0)
                        raceAudioEvents.emit(reply);
                    const unsigned favorite = raceField->favoritePilot();
                    const bool localFavorite = raceField->roster()[raceField->localIndex()].pilot == favorite;
                    auto cue = raceVoices->gridIntro(gridIntroduction, favorite, localFavorite,
                        int(raceField->size()), dt, finishSpeechFlags, raceField->raceRandom(), playing);
                    if (cue.sound >= 0)
                        raceAudioEvents.emit(cue);
                }
                gridIntroduction.advance(dt);
            }
            simulationTime = 0; // Hold the grid and countdown; head tracking continues in frame().
        } else {
            simulationTime += dt;
        }
        int steps = 0;
        std::vector<Vec3> simulationCameras;
        if (fieldRacing) {
            Vec3 camera = position;
            XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
            constexpr XrSpaceLocationFlags validHead =
                XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if (!recenterDriving && XR_SUCCEEDED(xrLocateSpace(viewSpace, local, time, &head)) &&
                (head.locationFlags & validHead) == validHead) {
                Mat4 relative = inverseRigid(drivingTrackingOrigin) * pose(head.pose);
                relative.m[12] /= settings.world;
                relative.m[13] /= settings.world;
                relative.m[14] /= settings.world;
                Mat4 view = Mat4::translation(position * drivingRenderScale + Vec3{0, settings.height, 0}) *
                            Mat4::yaw(yaw) * relative;
                camera = Vec3{view.m[12], view.m[13], view.m[14]} * (1.f / drivingRenderScale);
            }
            simulationCameras.push_back(vrToGame(camera));
        }
        while (simulationTime >= step && steps++ < 6) {
            controls.taunt=raceTauntInput.take();
            trackEvents.tick(step);
            obstacleEffects.tick(step);
            trackEvents.tickQuakes(track, step);
            if (timedDriving && vehicle->race().countdown())
                trackFire.reset();
            else
                trackFire.tick(courseAudio.planet, step,
                               fieldRacing ? raceField->raceRandom() : vehicle->raceRandom(),
                               [&](const OriginalSoundRequest &sound) { raceAudioEvents.emit(sound); },
                               [&](const OriginalSoundRequest &sound, Vec3 position) {
                                   trackFireSounds.emit(sound, position);
                                   smokePool.spawn(2, 0, 5, position, 5);
                               });
            smokePool.tick(step);
            recoveryView.step(step);
            bool wasRecovering = vehicle->recovering();
            previousDrivePosition = vehicle->position;
            previousDriveForward = vehicle->forward;
            previousDriveUp = vehicle->up;
            bool wasCountdown = timedDriving && vehicle->race().countdown();
            const auto ignitionCue = updateOriginalBinderIgnition(
                binderIgnition, -2, step, vehicle->motionState().speed.flags0, activePilot);
            if (ignitionCue.sound >= 0)
                raceAudioEvents.emit(ignitionCue);
            if (fieldRacing) {
                stepLanRace(step);
                if (!raceField->step(TrackQueries(*collision), controls, step, simulationCameras)) {
                    status = raceField->error() + ". Reset to start.";
                    LOG("RACE_FIELD_STOP %s", status.c_str());
                    menu = placePanel = true;
                    simulationTime = 0;
                    raceBlend = 1;
                    break;
                }
            } else
                vehicle->step(TrackQueries(*collision), controls, step);
            stepForces(controls.steering, step);
            const int finishRank = fieldRacing ? raceField->results()[raceField->localIndex()].rank : 1;
            auto emitSmoke = [&](const ExplosionSmokeEvents &events) {
                for (unsigned e = 0; e < events.count; ++e)
                    spawnOriginalExplosionSmoke(smokePool, events.positions[e]);
            };
            if (fieldRacing)
                for (size_t slot = 0; slot < raceField->size(); ++slot)
                    emitSmoke(raceField->takeExplosionSmokeEvents(slot));
            else
                emitSmoke(vehicle->takeExplosionSmokeEvents());
            if (raceVoices) {
                std::array<int, 16> playing;
                playing.fill(-1);
                if (audio)
                    playing = audio->activeSoundIds();
                auto reply = raceVoices->advance(step, playing);
                if (reply.sound >= 0)
                    raceAudioEvents.emit(reply);
                const auto &race = vehicle->race();
                const int completed = race.score.completedLaps;
                if (timedDriving && !race.finished() && completed > 0 && completed < race.lapCount) {
                    auto record = raceVoices->lapRecord(completed, race.score.lapTimes[completed],
                        race.score.lapTimes[completed - 1], race.bestLap, finishSpeechFlags, playing);
                    if (record.sound >= 0)
                        raceAudioEvents.emit(record);
                }
            }
            if (timedDriving) {
                countdownSoundFlags = (countdownSoundFlags & ~15u) | (vehicle->race().clock.flags & 15);
                auto tone = updateOriginalCountdownSound(countdownSoundFlags, vehicle->race().clock.time);
                if (tone.sound >= 0)
                    raceAudioEvents.emit(tone);
            }
            if (wasCountdown && !vehicle->race().countdown()) {
                lanStarted();
                LOG("RACE_GO launch_boost=%d", int((vehicle->motionState().speed.flags1 & 0x2000) != 0));
            }
            if (timedDriving && vehicle->lapCrossed) {
                lanLapDone();
                LOG("RACE_LAP lap=%d total=%.6f split=%.6f", vehicle->race().score.completedLaps,
                    vehicle->race().score.totalTime,
                    vehicle->race().score.lapTimes[vehicle->race().score.completedLaps - 1]);
            }
            if (timedDriving && vehicle->race().finished()) {
                if(fieldRacing&&raceField) {
                    try {finishedFieldResults=raceField->finishedResults(careerActive);}
                    catch(const std::exception &e){finishedFieldResults.reset();LOG("RACE_RESULTS_SNAPSHOT_FAILED %s",e.what());}
                }
                if (careerActive && careerRun && raceField) {
                    try {
                        if(namedCareer&&(!namedContextValid()||activeProfileIdentity!=careerSelection.profileId||careerRun->raceSelection().profileId!=careerSelection.profileId))
                            throw std::runtime_error("Race result belongs to another racer");
                        const auto &award =
                            careerRun->finish(unsigned(finishRank), vehicle->damageState().totalDamage,
                                              raceField->raceRandom());
                        pendingCareerSave = careerRun->result();
                        captureCareerAward(award);
                        careerSelection = careerRun->raceSelection();
                        careerPilot = careerRun->profile().pilot;
                        careerSelection.circuit = award.nextCircuit;
                        careerSelection.track = award.nextTrack;
                        careerOutcome = std::string(award.qualified ? "Qualified" : "Did not qualify") +
                                        " | Won " + std::to_string(award.money) + " Truguts";
                        if (award.unlockedPilot >= 0)
                            careerOutcome += "\nUnlocked: " + pilotNames[award.unlockedPilot];
                        careerLaunchAfterSave = false;
                    } catch (const std::exception &e) {
                        careerMessage = std::string("Career result failed: ") + e.what();
                        LOG("CAREER_RESULT_FAILED %s", e.what());
                    }
                }
                captureFinishStatistics(finishedFieldResults?unsigned(finishedFieldResults->localPlace):unsigned(finishRank));finishRecords();
                if (raceVoices) {
                    const auto &race = vehicle->race();
                    const int pilot =
                        fieldRacing ? raceField->roster()[raceField->localIndex()].pilot : activePilot;
                    auto cue = originalFinishVoice(int16_t(finishRank), pilot,
                                                   race.score.lapTimes[race.lapCount - 1], race.bestLap,
                                                   finishSpeechFlags);
                    std::array<int, 16> playing;
                    playing.fill(-1);
                    if (audio)
                        playing = audio->activeSoundIds();
                    auto request = raceVoices->playCue(cue, playing);
                    if (request.sound >= 0)
                        raceAudioEvents.emit(request);
                    LOG("RACE_FINISH_VOICE rank=%d category=%d cue=%d sound=%d reply=%d", finishRank,
                        cue.category, cue.id, request.sound, cue.delayedId);
                }
                raceResults = menu = placePanel = true;
                selected = 0;
                simulationTime = 0;
                lastPanel.clear();
                updateDashboard();
                LOG("RACE_FINISH total=%.6f best=%.6f", vehicle->race().score.totalTime,
                    vehicle->race().bestLap);
                break;
            }
            if (vehicle->needsReset && !vehicle->unsupportedSurface &&
                vehicle->beginRecovery(TrackQueries(*collision))) {
                recoveryView.start(driveBody, position, yaw);
                followCamera.reset();
                podMotion.recover();
                previousDrivePosition = vehicle->position;
                previousDriveForward = vehicle->forward;
                previousDriveUp = vehicle->up;
                ride.reset(seatedViewPosition(podBodyPose(vehicle->position, vehicle->forward, vehicle->up),
                                              podOffsets, seatedEye, seatLift)
                               .y);
                status = "Recovering on course";
                LOG("RECOVERY_BEGIN count=%u progress=%.4f", vehicle->recoveryEvents, vehicle->lapProgress);
            }
            if (wasRecovering && !vehicle->recovering()) {
                // A crash changes the pod's pose, not the player's chosen
                // controller neutral. Holding unequal tips must still steer.
                tiltSteering.clearSmoothing();
                forceFeedback.stopAll();
                forceFeedback.begin();
                status = "Drive resumed";
                LOG("RECOVERY_RELEASE count=%u", vehicle->recoveryEvents);
            }
            ride.step(seatedViewPosition(podBodyPose(vehicle->position, vehicle->forward, vehicle->up),
                                         podOffsets, seatedEye, seatLift)
                          .y,
                      step, settings.rideSmoothingMode());
            simulationTime -= step;
        }
        simulationTime = std::min(simulationTime, step);
        float blend = float(simulationTime / step);
        raceBlend = (raceResults || menu) ? 1 : blend;
        updateDrivingView(raceBlend);
        if (previousBoostEvents != vehicle->boostEvents || previousHeatEvents != vehicle->overheatEvents)
            LOG("BOOST_HEAT_EVENT boosts=%u overheats=%u heat=%.1f", vehicle->boostEvents,
                vehicle->overheatEvents, 100 - vehicle->heatState().temperature);
        if (vehicle->needsReset || vehicle->unsupportedSurface) {
            status = vehicle->engineFailed         ? "Engine failed. Reset to start."
                     : vehicle->crashed            ? "Hard impact. Reset to start."
                     : vehicle->unsupportedSurface ? "Special surface not supported yet. Reset to start."
                                                   : "Vehicle left the track. Reset to start.";
            menu = placePanel = true;
            menuPage = 0;
            selected = 67;
        }
    } else if (loaded) {
        auto dead = [](float x) { return std::abs(x) > .15f ? x : 0; };
        float thrust = analog(trigger, 1), brake = analog(trigger, 0),
              speed = navigationSpeed(analog(grip, 1));
        // A menu click must not also move the camera.
        if (freeRoam && waitForRoamTriggerRelease) {
            waitForRoamTriggerRelease = thrust > .05f || brake > .05f;
            thrust = brake = 0;
        }
        turnFreeRoam(right.x, dt);
        Vec3 move = {dead(left.x), dead(right.y), -dead(left.y) - thrust + brake};
        float n = length(move);
        if (n > 1)
            move = move * (1 / n);
        position = position + Mat4::yaw(yaw).point(move) * (dt * speed);
    }
    prevMenu = m;
    prevAccept = a;
    if (wasLeftHanded != settings.leftHanded) {
        previousAcceptButton = button(accept);
        prevAccept = previousAcceptButton || held[settings.mappedHand(1)];
        prevBack = button(back);
        menuCooldown = .25f;
    }
}
std::string App::panelText() {
    if(menuPage==10 && !legalPage.empty())
        return legalPage+(selected==30?"\n> Back\n":"\n  Back\n");
    if(vehicleIntroOpen())return vehicleIntroError.empty()?(settings.leftHanded ? "SELECT VEHICLE\nLoading cantina...\nY: skip" : "SELECT VEHICLE\nLoading cantina...\nB: skip"):
        (settings.leftHanded ? "SELECT VEHICLE\nIntro unavailable\nX: retry | Y: skip" : "SELECT VEHICLE\nIntro unavailable\nA: retry | B: skip");
    if (!loaded) {
        if(!gameRevision.empty()&&status.rfind("Track load failed:",0)!=0)return {};
        std::ostringstream setup;
        setup << "WELCOME TO RACERQUEST\n\n"
              << "1. On your PC, ZIP the installed STAR WARS Racer folder.\n"
              << "Include SWEP1RCR.EXE and the DATA folder together.\n\n"
              << "2. Copy the ZIP to your Quest's Download folder.\n"
              << "Wait for the copy to finish.\n\n"
              << "3. Select Set up game below. Allow file access if asked,\n"
              << "then return here. Importing starts automatically.\n\n"
              << status << "\n\n"
              << (selected == 0 ? "> " : "  ") << "Set up game from Downloads\n"
              << (selected == 1 ? "> " : "  ") << "Choose game ZIP manually\n"
              << (selected == 82 ? "> " : "  ") << "About & licences\n"
              << (settings.leftHanded ? "Right stick: select | Point + trigger / X: continue\n" : "Left stick: select | Point + trigger / A: continue\n")
              << "Use your installed GOG or Steam copy, not its installer.\n"
              << "Keep the headset awake while the game is imported.";
        return setup.str();
    }
    if(tauntOpen())return tauntError.empty()?(settings.leftHanded ? "PRE-RACE\nLoading racers...\nY: skip" : "PRE-RACE\nLoading racers...\nB: skip"):
        (settings.leftHanded ? "PRE-RACE\nScene unavailable\nX: retry | Y: skip" : "PRE-RACE\nScene unavailable\nA: retry | B: skip");
    if (recordsPage)
        return recordsPanel();
    if(originalHubOpen()) {
        std::ostringstream text;text<<"MAIN MENU\n";
        if(originalHubValid())for(unsigned i=0;i<hubActions().size();++i)
            text<<(selected==int(i)?"> ":"  ")<<unsigned(hubActions()[i])<<'\n';
        text<<originalHubFooter();return text.str();
    }
    if (careerPage)
        return careerPanel();
    if(frontendOpen()) {
        std::ostringstream text;
        if(upgradesOpen()) {
            text<<"VEHICLE UPGRADES\n"<<pilotNames[frontPilot]<<'\n';
            if(!upgradeContextValid())text<<"Profile changed - return to Tournament\n";
            else if(!frontUpgradeError.empty()||!frontGarageError.empty())text<<"Upgrades unavailable - reopen to retry\n";
            else if(!upgradeReady())text<<"Loading upgrades...\n";
            else {
                const auto p=careerSave->profile(*frontUpgradeSlot);
                text<<(frontUpgradeSelected<7?careerCatalog.at(frontUpgradeSelected*6+p.levels[frontUpgradeSelected]).name:"Pit droids")
                    <<" / "<<p.money<<" Truguts / "<<unsigned(p.pitDroids)<<" droids\n"<<careerMessage<<'\n';
            }
            text<<(selected==43?"> ":"  ")<<"Watto's shop\n"<<(selected==37?"> ":"  ")<<"Back to Tournament\n";
            return text.str();
        }
        if(garageOpen()) {
            text<<"INSPECT VEHICLE\n"<<pilotNames[frontPilot]<<'\n';
            if(frontCareerSelection&&!careerPreviewValid())text<<"Selection changed - return to racer selection\n";
            else if(!frontGarageError.empty()||!frontError.empty())text<<"Garage unavailable - reopen to retry\n";
            else if(!frontGarageReady||!frontGarage||frontGarage->racer.pilot!=unsigned(frontPilot)||frontGarageRevision!=gameRevision)text<<"Loading garage...\n";
            else {
                if(stationaryMenus){static const char *stops[]{"Front","Right","Rear","Left"};text<<"Standing viewpoint: "<<stops[garageComfortStop]<<"\n";}
                if(!stationaryMenus){static const char *names[]={"Overview","Cockpit","Engine 1","Engine 2","Engine 3","Engine 4"};
                text<<(frontGarage->camera.camera==30?pilotNames[frontPilot]:names[std::clamp(int(frontGarage->camera.camera)-20,0,5)])<<'\n';}
            }
            return text.str();
        }
        const bool racer=menuPage==6;
        text<<(racer?"SELECT VEHICLE":frontDetails?"COURSE DETAILS":"SELECT COURSE")<<'\n';
        text<<(racer?pilotNames[frontPilot]:trackCatalog[frontCourse].name)<<'\n';
        const std::string error=racer?frontRacerError:frontError;
        if(frontCareerSelection&&!careerPreviewValid())text<<"Selection changed - return to Tournament\n";
        else if(!error.empty())text<<"Preview unavailable - reopen to retry\n";
        else if(!frontReady||(racer&&(!frontRacerReady||!frontRacer||frontRacer->pilot!=unsigned(frontPilot))))text<<"Loading preview...\n";
        else if(pendingCareerSave)text<<(profileRacerSaving?(careerWrite.valid()?"Saving racer...":(settings.leftHanded ? "Save failed - OK retries; Y: setup" : "Save failed - OK retries; B: setup")):"Career save pending - return to Tournament")<<"\n";
        else if(frontCareerSelection&&careerPreviewValid()) {
            const auto &choice=*frontCareerSelection;
            text<<"TOURNAMENT  PROFILE "<<choice.slot+1<<"  CIRCUIT "<<choice.circuit+1;
            if(!racer&&!careerTrackPlayable(careerSave->profile(choice.slot),choice.circuit,choice.track))text<<" - COURSE LOCKED";
            text<<'\n';
        }
        if(racer)return text.str();
        const auto row=[&](int action,const char *label){text<<(selected==action?"> ":"  ")<<label<<'\n';};
        if(frontDetails){
            const auto options=courseDetailRows();const auto state=courseDetailState();
            for(auto option:options) {
                static const char *speeds[]{"Slow","Average","Fast"},*purses[]{"Fair","Skilled","Winner takes all"};
                if(option==FrontendCourseOption::Mirror)row(47,state.mirror?"Mirror: on":"Mirror: off");
                else if(option==FrontendCourseOption::Winnings)row(48,(std::string("Winnings: ")+purses[std::clamp(state.winnings-1,0,2)]).c_str());
                else if(option==FrontendCourseOption::Laps)row(44,("Laps: "+std::to_string(state.laps)).c_str());
                else if(option==FrontendCourseOption::Racers)row(45,("Racers: "+std::to_string(state.racers)).c_str());
                else if(option==FrontendCourseOption::AiSpeed)row(46,(std::string("AI speed: ")+speeds[std::clamp(state.aiSpeed-1,0,2)]).c_str());
            }
            row(35,frontCareerSelection&&careerPreviewValid()&&!careerTrackPlayable(careerSave->profile(frontCareerSelection->slot),frontCareerSelection->circuit,frontCareerSelection->track)?"Course locked":"Use this course");row(37,"Back to planets");
        }
        else {row(34,"Change course");row(35,"View course details");row(37,"Cancel");}
        return text.str();
    }
    std::ostringstream s;
    if(unlockOpen()) {
        s<<"NEW RACER\n\n";
        if(!unlockError.empty())s<<(settings.leftHanded ? "Could not open the new racer scene.\nX: try again | Y: results" : "Could not open the new racer scene.\nA: try again | B: results");
        else s<<"Loading new racer...";
        return s.str();
    }
    if(ceremonyOpen()) {
        s<<"CIRCUIT CELEBRATION\n\n";
        if(!ceremonyError.empty())s<<(settings.leftHanded ? "Could not open the celebration.\nX: try again | Y: results" : "Could not open the celebration.\nA: try again | B: results");
        else s<<"Loading celebration...";
        return s.str();
    }
    if(standingsOpen()) {
        s<<"RESULTS\n\n";
        if(!resultsError.empty()||!frontError.empty())s<<(settings.leftHanded ? "Could not open results.\nX: try again | Y: lap times" : "Could not open results.\nA: try again | B: lap times");
        else if(pendingCareerSave&&!careerWrite.valid())s<<(settings.leftHanded ? "Progress could not be saved.\nX: retry saving | Y: lap times" : "Progress could not be saved.\nA: retry saving | B: lap times");
        else if(!standingsReady()||!frontReady)s<<"Loading results...";
        else s<<(settings.leftHanded ? "Right stick: scroll\nX: continue | Y: lap times" : "Left stick: scroll\nA: continue | B: lap times");
        return s.str();
    }
    if (finishOpen()) {
        if(!finishError.empty())return (settings.leftHanded ? "RESURTS\n\nCould not open original race statistics.\nX: try again | Y: settings" : "RESULTS\n\nCould not open original race statistics.\nA: try again | B: settings");
        if(pendingCareerSave&&!careerWrite.valid())return (settings.leftHanded ? "RESURTS\n\nProgress could not be saved.\nX: retry saving | Y: settings" : "RESULTS\n\nProgress could not be saved.\nA: retry saving | B: settings");
        return "RESULTS\n\nLoading original race statistics...";
    }
    if(pcImportOpen())return pcPanelText();
    if(pauseRootOpen()) {
        const auto row=[&](int action,const char *label){s<<(selected==action?"> ":"  ")<<label<<'\n';};
        row(66,"Continue");if(!lanRacing)row(67,"Restart Race");row(69,"VR Options");row(68,"Quit Race");
        return s.str();
    }
    static constexpr const char *pageTitles[] = {"OPTIONS", "VR SETTINGS", "CONTROLS", "AUDIO",
                                                 "GAME FILES", "SELECT COURSE", "SELECT VEHICLE", "INSPECT VEHICLE", "UPGRADES", "RESET ALL SETTINGS?",
                                                 "ABOUT & LICENCES", "ADD HD TEXTURE PACK", "FORCE FEEDBACK SETTINGS"};
    s << std::fixed << std::setprecision(0) << ((titleSettings||pauseSettings)&&menuPage==0?"OPTIONS":pageTitles[menuPage]) << "\n"
      << (menuPage==9 ? "Includes all seat alignments. Career progress is kept." : status) << "\n\n";
    if(careerLaunch||freeLaunch)s<<"Race starts when loading finishes.\n"<<(settings.leftHanded?"Y":"B")<<" returns to main menu.\n\n";
    if(menuPage==5) {
        if(frontDetails)s<<trackCatalog[frontCourse].name<<"\n";
        if(!frontError.empty())s<<"Scene unavailable: "<<frontError<<"\n";
        else if(!frontReady)s<<"Loading original menu scene...\n";
    }
    if(menuPage==6) {
        if(!frontRacerError.empty())s<<"Preview unavailable: "<<frontRacerError<<"\n";
        else if(!frontRacerReady||!frontRacer||frontRacer->pilot!=unsigned(frontPilot))s<<"Loading original racer...\n";
    }
    std::array<std::string, menuRows> labels;
    labels[0] = loaded ? (timedDriving ? (vehicle && vehicle->race().finished() ? "Race again"
                                          : fieldRacing                         ? "Start / resume race"
                                                                                : "Start / resume time trial")
                          : driving    ? "Drive / resume"
                                       : "Explore original track")
                       : "Set up game from Downloads";
    labels[1] = "Choose game ZIP manually";

    labels[5] = "Seat height: " + std::to_string(int(std::round(settings.height * 100))) + " cm";
    labels[9] = fieldRacing ? "Restart race" : timedDriving ? "Restart time trial" : "Reset to start";
    labels[10] = std::string("Track: ") + trackCatalog[trackIndex].name;
    labels[11] = std::string("Mode: ") + (fieldRacing    ? "race - "+std::to_string(desiredRaceOptions().racers)+" pods"
                                          : timedDriving ? "time trial - "+std::to_string(desiredRaceOptions().laps)+" laps"
                                          : driving      ? "practice"
                                                         : "free exploration");
    labels[12] = std::string("Steering: ") + steeringNames[settings.physicalSteering()];
    const std::string steeringKind = settings.steeringMode == 5 ? "Wheel" : settings.steeringMode == 6 ? "Steering" : "Tilt";
    labels[13] = (settings.steeringMode == 4 ? "Full lock tip difference: " : steeringKind + " full lock: ") +
                 std::to_string(int(settings.tiltRange)) + " degrees";
    if (settings.steeringMode == 6) {
        const int slide = int(std::round(ThrottleLevers::travel(settings.tiltRange) * 1000));
        labels[13] = "Throttle slide: " + std::to_string(slide / 10) + "." + std::to_string(slide % 10) + " cm back for full turn";
    }
    labels[14] = steeringKind + " response: " + tiltCurveNames[settings.tiltCurve];
    labels[15] = steeringKind + " dead zone: " + std::to_string(int(settings.tiltDeadZone)) + " degrees";
    if (settings.steeringMode == 6)
        labels[15] = "Steering dead zone: " + std::to_string(int(std::round(settings.tiltDeadZone / .6f))) + "%";
    labels[16] = std::string("Ride smoothing: ") + rideNames[settings.rideSmoothing];
    labels[17] = "Effects volume: " + std::to_string(int(std::round(settings.effectsVolume * 100))) + "%";
    labels[18] = "Music volume: " + std::to_string(int(std::round(settings.musicVolume * 100))) + "%";
    labels[54] = std::string("Rival Doppler: ")+(settings.rivalDoppler?"on":"off");

    static constexpr const char *viewNames[] = {"cockpit", "follow near", "follow medium", "follow far", "full immersion"};
    labels[59] = std::string("Race view: ") + viewNames[settings.raceView];
    labels[62] = std::string("Dynamic vehicle shadows: ")+(settings.dynamicVehicleShadows?"on":"off");
    labels[63] = std::string("Full scenery distance: ")+(settings.fullSceneryDistance?"on":"off");
    labels[64] = std::string("Animate rival vehicles: ")+(settings.animatedRivals?"on":"off");
    labels[65] = std::string("Full rival detail distance: ")+(settings.fullRivalDetail?"on":"off");
    labels[74] = std::string("Race map: ")+(settings.showRadar?"on":"off");
    labels[56] = std::string("Map range: ")+(settings.radarMode==1?"far":"near");

    labels[21] = "Pilot: " + (pilotNames[settings.pilot].empty() ? std::to_string(settings.pilot + 1)
                                                                 : pilotNames[settings.pilot]);
    labels[22] =
        std::string("Cockpit motion: ") + (settings.stableCockpit ? "stable seat" : "original spring");
    labels[23] = "Tournament / career profiles";
    labels[24] = "Course records";
    labels[25] = std::string("Course layout: ") + (mirrored ? "mirrored" : "original");
    labels[50] = std::string("Sun and lens flares: ")+(settings.sunEffects?"on":"off");
    labels[51] = std::string("Snow and rain: ")+(settings.weatherEffects?"on":"off");
    labels[52] = std::string("Scenery light streaks: ")+(settings.sceneryLights?"on":"off");
    labels[53] = std::string("Pod reflections: ")+(settings.podReflections?"on":"off");

    labels[73] = std::string("Free roam: ")+(freeRoam?"on (race paused)":"off");
    labels[92] = std::string("Cockpit throttle levers: ")+(settings.throttleLevers?"on":"off");
    labels[86] = std::string("Race antialiasing: ")+(settings.raceAntialiasing?"on":"off");
    static constexpr const char *displayNames[] = {"dashboard", "original HUD", "both"};
    labels[87] = std::string("Race display: ") + displayNames[settings.raceDisplay];
    labels[88] = std::string("HD textures: ") + (!hdPack ? "add a pack in Game files" :
        hdLimit() ? "on (" + std::to_string(hdLimit()) + "x)" : "off") +
        (hdPack && !titleSettings && settings.hdTextures != hdSelected ? " after this race" : "");
    labels[89] = menuPage == 11 ? "Look in Downloads again" : "Add HD texture pack";
    labels[90] = "Open the 8x pack's download page";
    labels[91] = "Choose the ZIP myself";
    labels[72] = std::string("Animated controller models: ")+(settings.controllerModels?"shown":"hidden");
    static constexpr const char *forceLevels[] = {"OFF", "LOW", "MED", "HIGH"};
    labels[93] = "Force feedback";
    labels[94] = std::string("Enable Force Feedback: ") + (settings.force.enabled ? "on" : "off");
    labels[95] = std::string("Overall Force Strength: ") + forceLevels[settings.force.strength];
    labels[96] = std::string("Auto-Center Stiffness: ") + forceLevels[settings.force.autoCenter];
    labels[97] = std::string("Collision Effects: ") + forceLevels[settings.force.collisions];
    labels[98] = std::string("Damage Effects: ") + forceLevels[settings.force.damage];
    labels[99] = std::string("Terrain Effects: ") + forceLevels[settings.force.terrain];
    labels[100] = std::string("Pod Action Effects: ") + forceLevels[settings.force.podActions];
    labels[101] = std::string("Enable G-Forces: ") + (settings.force.gForces ? "on" : "off");
    labels[102] = std::string("Enable Engine Rumble: ") + (settings.force.engineRumble ? "on" : "off");
    labels[103] = "Defaults";
    labels[26] = "VR settings";
    labels[27] = "Controls";
    labels[28] = "Audio";
    labels[29] = "Game files";
#if RQ_VIDEO_CAPTURE
    labels[81] = std::string("Menu capture (left stick click): ") + (menuTake ? capture.report : "off");
    labels[79] = std::string("Capture camera: ") + FilmCamera::names[filmMode];
    labels[80] = std::string("Capture size: ") + (filmHigh ? "1440p" : "1080p") +
        (filmMode == FilmCamera::Eye ? " (eye crop)" : " (native)");
    labels[78] = std::string("Race capture 60 fps: ") + (menuTake ? "off" : capture.report);
#endif
    labels[77] = std::string("Left-handed mode (swap controllers): ") + (settings.leftHanded ? "on" : "off");
    labels[75] = "Reset all settings to defaults";
    labels[76] = "Reset all settings";
    labels[30] = menuPage == 9 ? "Cancel" : menuPage == 11 ? "Back to game files" : titleSettings ? (menuPage ? "Back to options" : "Back to title") :
                 pauseSettings ? (menuPage ? "Back to options" : "Back to pause") : "Back to race setup";
    labels[66] = "Continue";
    labels[67] = "Restart Race";
    labels[68] = "Quit Race";
    labels[82] = "About & licences";
    labels[69] = "VR Options";
    labels[31] = gripAlignment.active ? "Squeeze both grips (select to cancel)" : "Align Player Position";
    labels[33] = "Replay opening movies";
    labels[49] = "Import PC racers";
    labels[35] = frontDetails?"Use this course":"View course details";
    labels[37] = frontDetails?"Back to planets":"Cancel course selection";
    labels[38] = "Racer: "+pilotNames[frontPilot];
    labels[39] = "OK";
    labels[70] = menuPage==5?"Previous course":"Previous racer";
    labels[71] = menuPage==5?"Next course":"Next racer";
    if(menuPage==6)labels[37]="Cancel racer selection";
    for (int action : mainMenuActions())
        s << (action == selected ? "> " : "  ") << labels[action] << '\n';
    if(menuPage==5||menuPage==6)return s.str();
    if(menuPage==11)
        s << "\nSave the ZIP in the browser. When it has finished, come back and look in Downloads again.\n";
    s << (settings.leftHanded ? "\nRight stick: select | Left stick: adjust\n" : "\nLeft stick: select | Right stick: adjust\n")
      << (settings.leftHanded ? "Point + trigger / X: select | Y / Menu: " : "Point + trigger / A: select | B / Menu: ") << (menuPage || titleSettings || pauseSettings ? "back" : "close") << '\n';
    if ((!titleSettings && !pauseSettings && menuPage == 0) || menuPage == 2) {
        s << ((driving || menuPage == 2)
                  ? (settings.steeringMode == 4 ? (settings.leftHanded ? "Raise left tip: left | right tip: right | LT: throttle\n" : "Raise right tip: left | left tip: right | RT: throttle\n")
                     : settings.steeringMode == 5 ? (settings.leftHanded ? "Turn a big steering wheel with both hands | LT: throttle\n" : "Turn a big steering wheel with both hands | RT: throttle\n")
                     : settings.steeringMode == 6 ? "Hands at rest: full power. One hand back: turn that way | both back: brake\n"
                     : settings.steeringMode    ? "Point forward and twist your wrists. Resume relaxed to center\n"
                                                : (settings.leftHanded ? "Drive: LT throttle | RT brake | right stick steer\n" : "Drive: RT throttle | LT brake | left stick steer\n"))
                  : "Explore: sticks move / turn\n");
        if ((driving || menuPage == 2) && settings.steeringMode == 6)
            s << (settings.leftHanded ? "LT: charge | X: boost | Hold A: repair\n" : "RT: charge | A: boost | Hold X: repair\n")
              << (settings.leftHanded ? "Hold RT: slide | Left stick: slide turn, pitch\n" : "Hold LT: slide | Right stick: slide turn, pitch\n")
              << (settings.leftHanded ? "Hold right stick click: roll left | B: roll right\n" : "Hold left stick click: roll left | Y: roll right\n")
              << (settings.leftHanded ? "Click left stick: taunt (Sebulba: flame attack)\n" : "Click right stick: taunt (Sebulba: flame attack)\n");
        else if (driving || menuPage == 2)
            s << (settings.leftHanded ? "RT: brake | L grip: charge | X: boost | Hold A: repair\n" : "LT: brake | R grip: charge | A: boost | Hold X: repair\n")
              << (settings.leftHanded ? "Hold R grip: slide | Left stick: slide turn, pitch\n" : "Hold L grip: slide | Right stick: slide turn, pitch\n")
              << (settings.leftHanded ? "Hold right stick click: roll left | B: roll right\n" : "Hold left stick click: roll left | Y: roll right\n")
              << (settings.leftHanded ? "Click left stick: taunt (Sebulba: flame attack)\n" : "Click right stick: taunt (Sebulba: flame attack)\n");
        if (menuPage == 2 && settings.steeringMode == 5)
            s << "Hands level: straight ahead. No need to twist your wrists.\nMeta button: recenter view and wheel.\n";
        else if (menuPage == 2 && settings.steeringMode == 6)
            s << "The countdown sets where your hands rest, and it stays there. Squeeze both grips to set it again.\nMeta button: recenter view.\n";
        else if (menuPage == 2 && settings.steeringMode)
            s << (settings.leftHanded ? "Resume with controllers comfortably forward to set neutral.\nMeta button: recenter view. B does not recenter.\n" : "Resume with controllers comfortably forward to set neutral.\nMeta button: recenter view. Y does not recenter.\n");
        if (menuPage == 2) {
            const unsigned buttonStep = previousTime > 0 ? unsigned(previousTime / 1500000000LL) : 0;
            s << "Highlighted model: " << controllerGuide(settings.steeringMode, 0, buttonStep, settings.leftHanded).hint << "\n";
        }
    }
    if (menuPage == 1) {
        s << "\nApp frames: " << measuredFPS << " fps | Display: " << activeRate << " Hz\n"
          << std::setprecision(2) << "Frame submission: " << cpuMs << " ms (includes waits)";
        if (gpuTiming.samples)
            s << "\nGPU rendering: " << gpuTiming.averageMs() << " ms | frame budget "
              << (activeRate > 0 ? 1000.f / activeRate : 0.f) << " ms";
        if(performanceWindows)
            s << "\n120 fps monitor: minimum " << performanceMinimumFPS << " fps | below-target windows "
              << performanceMisses << " / " << performanceWindows;
    }
    if (menuPage == 4)
        s << "\nYour game files are already imported.\nChoose a ZIP only to replace or repair them.\n"
          << "VR settings and career saves are stored separately.";
    if (menuPage == 3 && !audioStatus.empty())
        s << "\n" << audioStatus;
    return s.str();
}
void App::updatePanel() {
    if(pcImportOpen()&&profileAssets)return;
    if(titleOpen()&&profileAssets){
        if(!titleError.empty()) {
            const auto panel=renderFrontendTextPanel(profileAssets->fonts,titleError);
            if(!titleDialogTexture)titleDialogTexture=uploadTexture(Texture{},false);
            glBindTexture(GL_TEXTURE_2D,titleDialogTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        }
        renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(profileMenuOpen()&&profileAssets)return;
    if(shopFrontendOpen()&&frontShop&&frontShopDroids&&careerSave) {
        const auto money=careerSave->profile(careerSelection.slot).money;
        if(!frontDroidMoney||*frontDroidMoney!=money) {
            const auto card=renderFrontendDroidDeal(frontShop->fonts,frontShop->dealSprites,money);
            glBindTexture(GL_TEXTURE_2D,frontendDealTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,card.rgba.data());
            frontDroidMoney=money;
        }
    }else frontDroidMoney.reset();
    if(shopFrontendOpen()&&!frontShopDroids&&frontShop&&careerSave&&careerShop&&!careerShop->offers().empty()&&(frontShopDetails||frontShop->layout.returning||frontShop->dealSlide.visible())) {
        const auto &profile=careerSave->profile(careerSelection.slot);const auto &item=careerShop->item(shopOffer);
        const auto &fitted=careerCatalog.at(item.category*6+profile.levels.at(item.category));const auto quote=careerShop->quote(profile,shopOffer);
        FrontendDeal deal{item.name,fitted.name,careerShop->offers().at(shopOffer).health,profile.health.at(item.category),quote.price,quote.tradeIn,profile.money};
        if(!frontShopDeal||!(*frontShopDeal==deal)) {
            const auto image=renderFrontendDeal(frontShop->fonts,frontShop->dealSprites,deal);
            glBindTexture(GL_TEXTURE_2D,frontendDealTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());frontShopDeal=std::move(deal);
        }
    } else frontShopDeal.reset();
    if(shopFrontendOpen()&&!frontShopDroids&&frontShop&&careerSave&&careerShop&&!careerShop->offers().empty()) {
        const auto &profile=careerSave->profile(careerSelection.slot);
        const auto &item=careerShop->item(shopOffer);
        const auto comparison=frontendUpgradeComparison(frontShop->baseStats.at(profile.pilot),profile,
            int(item.category),item.level,careerShop->offers().at(shopOffer).health);
        if(!frontShopStats||!(*frontShopStats==comparison)) {
            const auto stats=renderFrontendStats(frontShop->fonts,frontShop->statSprites,comparison,FrontendStatLayer::Static);
            const auto difference=renderFrontendStats(frontShop->fonts,frontShop->statSprites,comparison,FrontendStatLayer::Difference);
            glBindTexture(GL_TEXTURE_2D,frontendStatsTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,stats.rgba.data());
            glBindTexture(GL_TEXTURE_2D,frontendDifferenceTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,difference.rgba.data());
            frontShopStats=comparison;
        }
    } else frontShopStats.reset();
    std::string text = panelText();
    const auto cacheKey=text+(upgradesOpen()?upgradeAssetKey():std::string{})+courseInfoKey()+"/profile/"+
        std::to_string(careerSelection.profileId)+"/selected/"+std::to_string(selected);
    if (cacheKey == lastPanel)
        return;
    lastPanel = cacheKey;
    courseOptionsPanelReady=false;
    racerSelectionPanelReady=false;racerSelectionHitRects.clear();
    utilityPanelReady=false;utilityPanelHitRects.clear();
    if(vehicleIntroViewReady()||tauntViewReady()||ceremonyViewReady()||unlockViewReady()||(finishViewReady()&&!(pendingCareerSave&&!careerWrite.valid()))) {panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;}
    if(standingsReady()&&!(pendingCareerSave&&!careerWrite.valid())) {
        panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    // Loading an intro still retains its destination's racer page underneath.
    // Handle status before that page can attempt to draw selection artwork.
    if(profileAssets&&profileAssetsRevision==importRevision()&&loaded&&
       (vehicleIntroOpen()||tauntOpen()||raceResults)) {
        auto panel=renderFrontendTextPanel(profileAssets->fonts,text);
        glBindTexture(GL_TEXTURE_2D,panelTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        panelHitRegions=std::move(panel.hitRegions);renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(originalHubOpen()) {
        originalHubPanelReady=false;originalHubHitRects.clear();
        if(originalHubValid()&&frontScene&&frontRevision==gameRevision) {
            const auto actions=hubActions();selected=std::clamp(selected,0,int(actions.size()-1));
            auto panel=renderFrontendHub(frontScene->fonts,frontScene->hubLabels,actions,unsigned(selected),originalHubFooter());
            if(towerArtworkOpen())fitFrontendTowerPanel(panel,towerCalibration,TowerPanelLayout::Hub);
            if(!originalHubBase)originalHubBase=uploadTexture(Texture{},false);
            if(!originalHubHighlight)originalHubHighlight=uploadTexture(Texture{},false);
            for(auto entry:{std::make_pair(originalHubBase,&panel.base),std::make_pair(originalHubHighlight,&panel.highlight)}) {
                glBindTexture(GL_TEXTURE_2D,entry.first);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,entry.second->width,entry.second->height,0,GL_RGBA,GL_UNSIGNED_BYTE,entry.second->rgba.data());
            }
            originalHubHitRects=panel.hitRects;originalHubPanelReady=true;
            panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
        }
        text="MAIN MENU\n\n"+(originalHubValid()?std::string("Loading original menu..."):std::string("Selection changed"))+(settings.leftHanded ? "\n\nY: tournament setup" : "\n\nB: tournament setup");
    }
    if(upgradesOpen()&&upgradeReady()&&frontScene) {
        const auto p=careerSave->profile(*frontUpgradeSlot);
        const auto name=frontUpgradeSelected<7?careerCatalog.at(frontUpgradeSelected*6+p.levels[frontUpgradeSelected]).name:
            std::to_string(p.pitDroids)+" / 4 PIT DROIDS";
        const auto image=renderFrontendUpgradePanel(frontScene->fonts,frontUpgrades->sprites,frontScene->statSprites,
            frontGarage->racer.baseStats,p,frontUpgradeSelected,name,pendingCareerSave?"Save pending - return to Tournament":careerMessage);
        glBindTexture(GL_TEXTURE_2D,frontendUpgradeTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(racerSelectionArtworkOpen()) {
        std::string message;
        if(frontCareerSelection&&!careerPreviewValid())message="SELECTION CHANGED";
        else if(!frontRacerError.empty())message="PREVIEW UNAVAILABLE";
        else if(!frontReady||!frontRacerReady||!frontRacer||frontRacer->pilot!=unsigned(frontPilot))message="LOADING PODRACER...";
        else if(pendingCareerSave)message=careerWrite.valid()?"SAVING RACER...":"SAVE FAILED - OK TO RETRY";
        const auto theme=profileAssets&&profileAssetsRevision==importRevision()?&profileAssets->theme:nullptr;
        const auto panel=renderFrontendRacerSelection(frontScene->fonts,frontScene->courseInfoArtwork.axis,
            theme,pilotNames[frontPilot],selected,originalHubPhase,message,stationaryMenus,towerCalibration);
        if(!courseOptionsBase)courseOptionsBase=uploadTexture(Texture{},false);
        if(!courseOptionsHighlight)courseOptionsHighlight=uploadTexture(Texture{},false);
        for(auto entry:{std::make_pair(courseOptionsBase,&panel.base),std::make_pair(courseOptionsHighlight,&panel.highlight)}) {
            glBindTexture(GL_TEXTURE_2D,entry.first);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,entry.second->width,entry.second->height,0,GL_RGBA,GL_UNSIGNED_BYTE,entry.second->rgba.data());
        }
        racerSelectionHitRects=panel.hitRects;racerSelectionPanelReady=true;
        if(frontRacerReady&&frontRacer&&frontRacer->pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision) {
            const auto bars=frontCareerSelection&&careerPreviewValid()?frontendStatBars(upgradedPodStats(frontRacer->baseStats,careerSave->profile(frontCareerSelection->slot))):frontRacer->statBars;
            const auto stats=renderFrontendStats(frontScene->fonts,frontScene->statSprites,bars);
            glBindTexture(GL_TEXTURE_2D,frontendStatsTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,stats.rgba.data());
        }
        panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(courseOptionsArtworkOpen()) {
        const auto &actions=mainMenuActions();const auto at=std::find(actions.begin(),actions.end(),selected);
        const unsigned row=at==actions.end()?0u:unsigned(at-actions.begin());FrontendHubPanel panel;
        if(frontDetails) {
            auto state=courseDetailState();const auto rows=courseDetailRows();state.selected=int(row);
            const unsigned circuit=frontCareerSelection?frontCareerSelection->circuit:0;
            const unsigned places=frontCareerSelection?requiredCareerPlace(circuit,frontCareerSelection->track):3;
            const bool locked=frontCareerSelection&&!careerTrackPlayable(careerSave->profile(frontCareerSelection->slot),circuit,frontCareerSelection->track);
            const auto info=courseInfoSnapshot();
            panel=renderFrontendCourseOptions(frontScene->fonts,frontScene->courseOptionLabels,rows,state,circuit,places,row,trackCatalog[frontCourse].name,locked,&frontScene->courseInfoArtwork,&info);
        }else {
            const auto theme=profileAssets&&profileAssetsRevision==importRevision()?&profileAssets->theme:nullptr;
            panel=renderFrontendCourseSelection(frontScene->fonts,frontScene->courseInfoArtwork,theme,
                courseSelectionSnapshot(),selected,originalHubPhase);
            const unsigned planet=frontScene->courses.at(frontCourse).planet;
            if(planet<coursePlanetPreviews.size()&&!coursePlanetPreviews[planet])
                coursePlanetPreviews[planet]=uploadTexture(frontScene->courseInfoArtwork.planetPreviews[planet],false);
        }
        if(towerArtworkOpen())fitFrontendTowerPanel(panel,towerCalibration,frontDetails?TowerPanelLayout::CourseInfo:TowerPanelLayout::Selection);
        if(!courseOptionsBase)courseOptionsBase=uploadTexture(Texture{},false);
        if(!courseOptionsHighlight)courseOptionsHighlight=uploadTexture(Texture{},false);
        for(auto entry:{std::make_pair(courseOptionsBase,&panel.base),std::make_pair(courseOptionsHighlight,&panel.highlight)}) {
            glBindTexture(GL_TEXTURE_2D,entry.first);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,entry.second->width,entry.second->height,0,GL_RGBA,GL_UNSIGNED_BYTE,entry.second->rgba.data());
        }
        courseOptionsHitRects=panel.hitRects;courseOptionsPanelReady=true;
        panelHitRegions.clear();renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(shopFrontendOpen()&&frontShop&&frontScene) {
        const auto title=frontShopDroids?std::string("Pit Droids"):
            careerShop&&!careerShop->offers().empty()?careerShop->item(shopOffer).name:std::string("Watto's Shop");
        auto panel=renderFrontendShopControls(frontShop->fonts,title,frontScene->courseInfoArtwork.axis,
            frontShopDetails||frontShopDroids,unsigned(selected),
            !frontShopError.empty()?frontShopError:!frontShopReady?"Loading...":careerMessage);
        glBindTexture(GL_TEXTURE_2D,panelTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        utilityPanelHitRects=std::move(panel.hitRects);utilityPanelReady=true;panelHitRegions.clear();
        renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if((frontendOpen()||careerHubOpen())&&frontScene) {
        auto panel=renderFrontendTextPanel(frontScene->fonts,text,careerHubOpen());
        if(garageOpen()&&frontGarageReady&&frontGarage) {
            const auto stats=renderFrontendStats(frontScene->fonts,frontScene->statSprites,
                frontCareerSelection&&careerPreviewValid()?frontendStatBars(upgradedPodStats(frontGarage->racer.baseStats,
                    careerSave->profile(frontCareerSelection->slot))):frontendStatBars(frontGarage->racer.baseStats));
            glBindTexture(GL_TEXTURE_2D,frontendStatsTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,stats.width,stats.height,0,GL_RGBA,GL_UNSIGNED_BYTE,stats.rgba.data());
        }
        if(menuPage==6&&frontRacerReady&&frontRacer&&frontRacer->pilot==unsigned(frontPilot)&&frontRacerRevision==gameRevision) {
            const auto bars=frontCareerSelection&&careerPreviewValid()?frontendStatBars(upgradedPodStats(frontRacer->baseStats,careerSave->profile(frontCareerSelection->slot))):frontRacer->statBars;
            const auto stats=renderFrontendStats(frontScene->fonts,frontScene->statSprites,bars);
            glBindTexture(GL_TEXTURE_2D,frontendStatsTexture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,stats.rgba.data());
        }
        glBindTexture(GL_TEXTURE_2D,panelTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,1024,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        panelHitRegions=std::move(panel.hitRegions);renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    // Scene status messages have no settings actions while loading or on error.
    if(profileAssets&&profileAssetsRevision==importRevision()&&loaded&&
       (originalHubOpen()||frontendOpen()||careerHubOpen())) {
        auto panel=renderFrontendTextPanel(profileAssets->fonts,text);
        glBindTexture(GL_TEXTURE_2D,panelTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        panelHitRegions=std::move(panel.hitRegions);renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    // The retail pause panel only displays two headings. Use Android text for the licence summary.
    if(menuPage!=10&&profileAssets&&profileAssetsRevision==importRevision()&&loaded) {
        // Port-only pages deliberately share the retail in-race pause format:
        // original font, centred text rows, transparent background and no HD
        // widget frames.  This includes title/pause settings and enhancements.
        const auto panel=renderFrontendPausePanel(profileAssets->fonts,text);
        glBindTexture(GL_TEXTURE_2D,panelTexture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,panel.texture.width,panel.texture.height,0,GL_RGBA,GL_UNSIGNED_BYTE,panel.texture.rgba.data());
        utilityPanelHitRects=panel.hitRects;utilityPanelReady=true;panelHitRegions.clear();
        renderedPanelContext=panelContext();renderedProfileIdentity=careerSelection.profileId;return;
    }
    if(!loaded)LOG("SETUP_PAGE %s",status.c_str());
    uploadText("drawPanel", text, 1024, 1024, panelTexture);
    jstring str = env->NewStringUTF(text.c_str());
    auto regions = (jintArray)env->CallObjectMethod(app->activity->clazz,
        env->GetMethodID(activityClass, "panelHitRegions", "(Ljava/lang/String;)[I"), str);
    env->DeleteLocalRef(str);
    panelHitRegions.clear();
    if (env->ExceptionCheck()) { env->ExceptionClear(); throw std::runtime_error("Panel hit layout failed"); }
    if (regions) {
        panelHitRegions.resize(env->GetArrayLength(regions));
        env->GetIntArrayRegion(regions, 0, jsize(panelHitRegions.size()), panelHitRegions.data());
        env->DeleteLocalRef(regions);
    }
    const size_t expectedRows = raceResults ? 0 : loaded && (careerPage || recordsPage)
        ? size_t(namePage ? 5 : recordsPage ? 3 : shopPage ? 4 : 11) : mainMenuActions().size();
    if (panelHitRegions.size() != expectedRows * 2) panelHitRegions.clear();
    renderedPanelContext = panelContext();renderedProfileIdentity=careerSelection.profileId;
}
DashboardState App::dashboardState() const {
    if (!vehicle)
        return {};
    const auto &speed = vehicle->motionState().speed;
    const auto &heat = vehicle->heatState();
    const auto &damage = vehicle->damageState();
    const auto &charge = vehicle->chargeState();
    DashboardState state;
    state.throttles = settings.steeringMode == 6;
    state.speed = vehicle->speed;
    state.maximumSpeed = vehicle->maximumSpeed();
    state.heat = (100.f - heat.temperature) / 100.f;
    state.charge = charge.timer;
    state.boostStage = charge.stage;
    state.boosting = (speed.flags0 & 0x800000) != 0;
    state.recovering = vehicle->recovering();
    state.canCharge = (speed.flags0 & 0x200000) != 0;
    if (timedDriving) {
        const auto &race = vehicle->race();
        state.timed = true;
        state.countdown = race.countdown();
        state.gridIntroduction = gridIntroduction.active;
        state.finished = race.finished();
        state.startTime = race.clock.time;
        state.raceTime = race.score.totalTime;
        state.lapCount=race.lapCount;
        state.lap = std::min(race.score.completedLaps + 1, race.lapCount);
        state.lapTime = race.score.lapTimes[state.lap - 1];
        if (fieldRacing) {
            state.position = raceField->results()[raceField->localIndex()].rank;
            state.racers = int(raceField->size());
        }
    }
    state.repairing = (speed.flags0 & 0x400) != 0;
    std::copy(damage.damage.begin(), damage.damage.end(), state.damage.begin());
    for (auto status : heat.engineStatus)
        state.fire |= (status & 8) != 0;
    return state;
}
bool App::pollDashboard() {
    if(!dashboardJob.valid()||dashboardJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
    try {
        auto texture=dashboardJob.get();
        if(dashboardJobKey!=dashboardKey()||!dashboardTexture)return false;
        glBindTexture(GL_TEXTURE_2D,dashboardTexture);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,texture.width,texture.height,GL_RGBA,GL_UNSIGNED_BYTE,texture.rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);return true;
    }catch(const std::exception &e){LOG("DASHBOARD_FAILED %s",e.what());return false;}
}
void App::updateDashboard() {
    pollDashboard();
    if(!vehicle||dashboardJob.valid())return;
    const auto state=dashboardState();dashboardJobKey=dashboardKey();
    dashboardJob=std::async(std::launch::async,[state]{return renderDashboard(state);});
}
bool App::pollRadar() {
    if(!radarJob.valid()||radarJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
    try {
        auto image=radarJob.get();
        if(radarJobKey!=radarKey()||!radarArt||!radarTexture)return false;
        glBindTexture(GL_TEXTURE_2D,radarTexture);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,image.width,image.height,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);radarPublished=true;return true;
    }catch(const std::exception &e){LOG("RADAR_FAILED %s",e.what());return false;}
}
void App::resetRaceHud() {
    raceHudState={};raceHudState.random={0x460950};raceHudCount=0;raceHudBlink=0;
    raceHudHits=vehicle?vehicle->damageEvents:0;
    if(vehicle)raceHudDamage=vehicle->damageState().damage;else raceHudDamage.fill(0);
}
void App::updateRaceHud(float dt) {
    raceHudCount=0;
    if(!raceHudVisible())return;
    const auto &speed=vehicle->motionState().speed;
    const auto &heat=vehicle->heatState();const auto &damage=vehicle->damageState();const auto &charge=vehicle->chargeState();
    RaceHudInput in;in.dt=dt;
    // The original blinks on every frame. Five steps a second stays below three
    // flashes a second and looks the same at every headset refresh rate.
    raceHudBlink+=dt;in.blink=raceHudBlink>=.2f;if(in.blink)raceHudBlink=std::fmod(raceHudBlink,.2f);
    in.flags0=speed.flags0;in.flags1=speed.flags1;in.boostStage=charge.stage;in.boostCharge=charge.timer;
    in.temperature=heat.temperature;in.speed=vehicle->speed;in.maxSpeed=vehicle->maximumSpeed();
    const bool hit=vehicle->damageEvents>raceHudHits;raceHudHits=vehicle->damageEvents;
    if(hit)raceHudState.hitFlash=1;
    for(unsigned i=0;i<6;++i) {
        auto &status=raceHudState.status[i];in.damage[i]=damage.damage[i];
        status=(status&3)|(heat.engineStatus[i]&~3u);
        if(hit&&damage.damage[i]>raceHudDamage[i])status|=1;
        raceHudDamage[i]=damage.damage[i];
    }
    in.boostHint=courseAudio.planet==0&&courseAudio.track==0;in.position=1;
    if(timedDriving) {
        const auto &race=vehicle->race();const auto &laps=race.score.lapTimes;
        in.laps=race.lapCount;in.completed=std::clamp(race.score.completedLaps,0,std::min(in.laps,int(laps.size()))-1);
        in.totalTime=race.score.totalTime;in.currentLap=laps[in.completed];
        in.lastLap=in.completed?laps[in.completed-1]:0;in.bestLap=race.bestLap;
        if(fieldRacing){in.position=raceField->results()[raceField->localIndex()].rank;in.racers=int(raceField->size());}
    }
    auto frame=advanceRaceHud(raceHudState,in,raceHudArt->labels);
    // updateRaceCountdown shows the final lap message, at its original place in the view.
    frame.texts.erase(std::remove_if(frame.texts.begin(),frame.texts.end(),[&](const auto &t){return t.y==70&&t.text==raceHudArt->labels.finalLap;}),frame.texts.end());
    if(!timedDriving) { // Practice has no laps, clock or places.
        frame.texts.erase(std::remove_if(frame.texts.begin(),frame.texts.end(),[](const auto &t){return t.y<=48;}),frame.texts.end());
        frame.sprites.erase(std::remove_if(frame.sprites.begin(),frame.sprites.end(),[](const auto &s){return s.y<=35;}),frame.sprites.end());
    }
    raceHudCount=buildRaceHudVertices(*raceHudArt,frame,raceHudState,raceHudVertices);
    raceHudMesh.count=GLsizei(raceHudCount*6);
    glBindBuffer(GL_ARRAY_BUFFER,raceHudMesh.vbo);
    glBufferData(GL_ARRAY_BUFFER,raceHudQuads*4*sizeof(Vertex),nullptr,GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER,0,raceHudVertices.size()*sizeof(Vertex),raceHudVertices.data());
}
void App::drawRaceHud(const Mat4 &localPV) {
    if(!raceHudCount||!raceHudVisible())return;
    // Fixed to the recentred seat, not the head, and shared by every race view.
    const Mat4 matrix=localPV*drivingTrackingOrigin;
    const bool depth=glIsEnabled(GL_DEPTH_TEST);glDisable(GL_DEPTH_TEST);
    if(settings.raceRadarMode()&&radarPublished&&radarAlpha>0)draw(raceHudMapMesh,radarTexture,matrix);
    draw(raceHudMesh,raceHudTexture,matrix);
    if(depth)glEnable(GL_DEPTH_TEST);
}
void App::updateRaceCountdown() {
    raceCountdownMesh.count=0;
    if(!raceCountdownVisible())return;
    const auto &clock=vehicle->race().clock;
    auto random=raceCountdownRandom;auto symbol=originalCountdownSymbol(clock.flags,clock.time,false,random);
    RaceHudText message;int frame=0;
    if(symbol.number)frame=originalCountdownFrame(clock.time);
    else {
        const auto &race=vehicle->race();const auto &laps=race.score.lapTimes;RaceHudInput in;
        in.laps=race.lapCount;in.completed=std::clamp(race.score.completedLaps,0,std::min(in.laps,int(laps.size()))-1);in.currentLap=laps[in.completed];
        if(race.countdown()||!originalFinalLapMessage(in,raceHudArt->labels,random,message)){raceCountdownStep=-1;return;}
        symbol.colour=message.colour;frame=1000+originalCountdownFrame(in.currentLap);
    }
    // A new random colour for every original frame, whatever the headset's refresh rate.
    // The HUD's own blinking stays slower for flash safety.
    if(frame!=raceCountdownStep) {
        raceCountdownStep=frame;raceCountdownRandom=random;
        std::copy_n(symbol.colour.begin(),3,raceCountdownColour.begin());
    }
    std::copy(raceCountdownColour.begin(),raceCountdownColour.end(),symbol.colour.begin());
    std::vector<Vertex> vertices;
    message.colour=symbol.colour;
    unsigned quads=symbol.number?buildRaceCountdownVertices(*raceHudArt,symbol,vertices):buildRaceMessageVertices(*raceHudArt,message,vertices);
    quads=std::min(quads,raceCountdownQuads);vertices.resize(size_t(quads)*4);
    raceCountdownMesh.count=GLsizei(quads*6);
    glBindBuffer(GL_ARRAY_BUFFER,raceCountdownMesh.vbo);
    glBufferData(GL_ARRAY_BUFFER,raceCountdownQuads*4*sizeof(Vertex),nullptr,GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER,0,vertices.size()*sizeof(Vertex),vertices.data());
}
void App::drawRaceCountdown(const Mat4 &localPV) {
    if(!raceCountdownMesh.count||!raceCountdownVisible())return;
    // In front of the seat like the HUD, and never hidden by the cockpit or scenery.
    const bool depth=glIsEnabled(GL_DEPTH_TEST);glDisable(GL_DEPTH_TEST);
    draw(raceCountdownMesh,raceHudTexture,localPV*drivingTrackingOrigin);
    if(depth)glEnable(GL_DEPTH_TEST);
}
void App::updateRadar(float dt, Vec3 seatPosition) {
    pollRadar();
    if(menu||!loaded||!driving||!vehicle||!radarArt||!radarRoute||(fieldRacing&&!raceFieldReady()))return;
    radarAlpha=std::clamp(radarAlpha+(settings.raceRadarMode()?2.f:-2.f)*dt,0.f,1.f);
    radarClock+=dt;
    if(radarAlpha<=0){radarPublished=false;return;}
    if(radarJob.valid()||radarClock<.1f)return;
    RadarInput snapshot;snapshot.mode=settings.raceRadarMode()==0?4:settings.raceRadarMode()==1?2:3;
    snapshot.alpha=radarAlpha;snapshot.planet=courseAudio.planet;snapshot.track=courseAudio.track;
    // The decoded VR world/route are already reflected for mirror races.
    // Use accepted seat position and pod heading,not either eye or live head yaw.
    snapshot.viewPosition=vrToGame(seatPosition);snapshot.viewForward=vehicle->forward;
    const auto start=routePoseAtOffset(*radarRoute,initRoute(*radarRoute),0);
    snapshot.startPosition=start.position;snapshot.startSide=start.right;
    if(fieldRacing) {
        snapshot.local=raceField->localIndex();
        for(size_t i=0;i<raceField->size();++i){const auto &car=raceField->vehicle(i);snapshot.racers.push_back({car.race().score.flags,car.position});}
    }else{snapshot.local=0;snapshot.racers.push_back({vehicle->race().score.flags,vehicle->position});}
    const auto art=radarArt;const auto route=radarRoute;auto random=radarRandom;
    radarRandom.next();radarRandom.next();radarJobKey=radarKey();radarClock=0;
    radarJob=std::async(std::launch::async,[snapshot=std::move(snapshot),art,route,random]() mutable {
        auto plan=planOriginalRaceRadar(snapshot);
        if(plan.collect){const int variant=snapshot.planet==1&&snapshot.track<3?snapshot.track+1:0;
            snapshot.trackPoints=collectOriginalRadarSamples(*route,snapshot.viewPosition,plan.range,plan.density,variant).points;
            plan=planOriginalRaceRadar(snapshot);}
        return renderOriginalRadar(*art,originalRadarGlyphs(*art,plan.dots,plan.alpha,false,random),plan.alpha);
    });
}

void App::uploadText(const char *methodName, const std::string &text, int width, int height, GLuint texture) {
    jstring str = env->NewStringUTF(text.c_str());
    jmethodID method = env->GetMethodID(activityClass, methodName, "(Ljava/lang/String;)[I");
    jintArray array = (jintArray)env->CallObjectMethod(app->activity->clazz, method, str);
    env->DeleteLocalRef(str);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        throw std::runtime_error("Panel render failed");
    }
    if (!array)
        throw std::runtime_error("No panel pixels");
    if (env->GetArrayLength(array) != width * height) {
        env->DeleteLocalRef(array);
        throw std::runtime_error("Invalid text texture dimensions");
    }
    jint *p = env->GetIntArrayElements(array, nullptr);
    std::vector<uint8_t> rgba(size_t(width) * height * 4);
    for (size_t i = 0; i < size_t(width) * height; i++) {
        uint32_t c = p[i];
        rgba[i * 4] = (c >> 16) & 255;
        rgba[i * 4 + 1] = (c >> 8) & 255;
        rgba[i * 4 + 2] = c & 255;
        rgba[i * 4 + 3] = (c >> 24) & 255;
    }
    env->ReleaseIntArrayElements(array, p, JNI_ABORT);
    env->DeleteLocalRef(array);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
}
void App::events() {
    XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(instance, &event) == XR_SUCCESS) {
        if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            auto *e = (XrEventDataSessionStateChanged *)&event;
            if (focused && e->state != XR_SESSION_STATE_FOCUSED && frontendOpen() && !userPresenceSupported)
                selectionRecenterPending = true;
            focused = e->state == XR_SESSION_STATE_FOCUSED;
            if(!focused){cancelCareerLaunch();cancelFreeLaunch();}
            if (!focused && gripAlignment.active) {
                gripAlignment.cancel();
                status = "Seat alignment cancelled.";
                lastPanel.clear();
            }
            if (!focused && audio)
                audio->silence();
            if (!focused) {
                cinematic.pause();
#if RQ_VIDEO_CAPTURE
                capture.stop();
                captureHaptics = {};
#endif
            }
            LOG("SESSION_STATE %d", e->state);
            if(focused && running)tryRuntimeGrips();
            if (e->state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                XR(xrBeginSession(session, &bi));
                running = true;
                tryRuntimeGrips();
                applyRefresh();
                performanceLevel = -1;
                metricsStart = std::chrono::steady_clock::now();
            } else if (e->state == XR_SESSION_STATE_STOPPING) {
                running = false;
                XR(xrEndSession(session));
            } else if (e->state == XR_SESSION_STATE_EXITING || e->state == XR_SESSION_STATE_LOSS_PENDING)
                quit = true;
        } else if(event.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
            if(focused)tryRuntimeGrips();
        } else if(event.type==XR_TYPE_EVENT_DATA_USER_PRESENCE_CHANGED_EXT) {
            const auto *e=reinterpret_cast<XrEventDataUserPresenceChangedEXT*>(&event);
            if(e->session==session) {
                userPresenceKnown=true;userPresent=e->isUserPresent;
                if (!userPresent && frontendOpen()) selectionRecenterPending = true;
                LOG("USER_PRESENCE present=%d",int(userPresent));
            }
        } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
            quit = true;
        else if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
            auto *e = (XrEventDataReferenceSpaceChangePending *)&event;
            if (e->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) {
                trackingChangeTime = e->changeTime;
                const Mat4 delta = pose(e->poseInPreviousSpace);
                LOG("VIEW_REFERENCE_CHANGE time=%lld valid=%d old_yaw_deg=%.3f old_pos=%.3f,%.3f,%.3f",
                    (long long)e->changeTime, int(e->poseValid),
                    std::atan2(delta.m[8], delta.m[10]) * 57.2957795f, delta.m[12], delta.m[13], delta.m[14]);
            }
        } else if (event.type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
            auto *e = (XrEventDataDisplayRefreshRateChangedFB *)&event;
            activeRate = e->toDisplayRefreshRate;
            LOG("REFRESH_ACTIVE %.1f", activeRate);
        }
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}
void App::routeFrontendMusic(AudioFrame &frame,float dt,bool audible) {
    const bool splash=titleOpen()||profileMenuOpen()||(menu&&titleSettings);
    const bool original=menu&&loaded&&(splash||vehicleIntroOpen()||originalHubOpen()||frontendOpen()||shopFrontendOpen());
    const bool ready=splash&&!menuFade.busy()&&!placePanel&&!placeFront&&
        (titleOpen()?titleInputReady():profileMenuOpen()?profileInputReady():true);
    applyFrontendMusicAudio(frame,frontendMusic,ready,original&&audible&&focused,settings.musicVolume,dt);
}
void App::updateAudio(float dt, bool visible, XrTime time,const XrSpaceLocation *locatedHead) {
    const std::string revision = javaString("getGameRevision");
    const std::string key = revision + ":" + std::to_string(audioCourseModel);
    if (audioJob.valid() && audioJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            audio = audioJob.get();
            audioStatus.clear();
        } catch (const std::exception &e) {
            LOG("AUDIO_LOAD_FAILED %s", e.what());
            audioStatus = "Sound unavailable. Restart the app; check the game ZIP if this persists.";
        }
    }
    if (!audioJob.valid() && !revision.empty() && loaded && audioCourseModel &&
        (!audioAttempted || key != audioRevision || (audio && audio->lastError()))) {
        const std::string dir = javaString("getGamePath");
        if (!dir.empty()) {
            if (audio)
                audio->silence();
            // Loading, starting and closing streams can block; keep all of it
            // on the worker, including recovery from a disconnected output.
            audioJob = std::async(std::launch::async, [old = std::move(audio), dir, course = courseAudio,
                                                       voices = voiceAssets]() mutable {
                old.reset();
                return std::make_unique<AndroidAudio>(dir + "/..", &course, voices ? &voices->bank : nullptr);
            });
            audioRevision = key;
            audioAttempted = true;
            audioStatus = "Loading sound...";
        }
    }
    AudioFrame packet;
    packet.volume = settings.effectsVolume;
    packet.musicVolume = settings.musicVolume;
    packet.active = audio && focused && visible && loaded && !reloadTrack && !stagingTrack &&
                    (!menu || (raceResults&&!standingsOpen()&&!ceremonyOpen()&&!unlockOpen())) && driving && vehicle && (!fieldRacing||raceFieldReady());
    AudioListener listener;
    bool listenerValid = false;
    if (packet.active && !recenterDriving && !(trackingChangeTime&&time>=trackingChangeTime)) {
        XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
        if(locatedHead)head=*locatedHead;
        constexpr XrSpaceLocationFlags valid =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((locatedHead||XR_SUCCEEDED(xrLocateSpace(viewSpace, local, time, &head))) &&
            (head.locationFlags & valid) == valid) {
            // Same center-eye transform as rendering, including recenter,
            // world scale and seat height. Convert only once to game units.
            Mat4 relative = inverseRigid(drivingTrackingOrigin) * pose(head.pose);
            relative.m[12] /= settings.world;
            relative.m[13] /= settings.world;
            relative.m[14] /= settings.world;
            Mat4 camera = Mat4::translation(position * drivingRenderScale + Vec3{0, settings.height, 0}) *
                          Mat4::yaw(yaw) * relative;
            listener.position =
                vrToGame(Vec3{camera.m[12], camera.m[13], camera.m[14]} * (1.f / drivingRenderScale));
            listener.forward = vrDirectionToGame(Vec3{-camera.m[8], -camera.m[9], -camera.m[10]});
            listener.up = vrDirectionToGame(Vec3{camera.m[4], camera.m[5], camera.m[6]});
            listenerValid = true;
        }
    }
    packet.listener=listener;packet.listenerValid=listenerValid;packet.headphoneMode=settings.spatialAudio();
    if(packet.active&&vehicle) {
        if(raceFieldReady())for(size_t slot=0;slot<raceField->size();++slot) {
            const auto &source=raceField->vehicle(slot);
            packet.sources[slot]={raceField->pose(slot,raceBlend).position,source.recoveryEvents,true};
        }else packet.sources[0]={vehicle->position,vehicle->recoveryEvents,true};
        // Crashed and finished racers still own audible cues. Only a new
        // recovery generation or a missing source retires a following voice.
    }
    const bool dopplerFrame=settings.dopplerEnabled()&&packet.active&&!raceResults&&listenerValid&&raceFieldReady()&&
        rivalDoppler.begin(listener.position,dt,vehicle->recoveryEvents,vehicle->recovering()||vehicle->needsReset);
    if(!dopplerFrame)rivalDoppler.reset();
    if (packet.active && !raceResults) {
        const auto &speed = vehicle->motionState().speed;
        EngineAudioInput in;
        in.flags0 = speed.flags0;
        in.flags1 = speed.flags1;
        in.speed = vehicle->speed;
        in.maximumSpeed = vehicle->maximumSpeed();
        in.throttle = speed.throttle;
        in.bumpMass = vehicle->engineSoundMass();
        // Presentation uses a separate random stream until the full retail F3
        // sound/event order is ported. Audio must not alter accepted handling.
        packet.events =
            updateOriginalAmbience(ambientAudio, courseAudio, vehicle->lapProgress, dt, audioRandom);
        auto local=updateOriginalEngineAudio(engineAudio,in,dt,audioRandom);
        Vec3 engineSource;
        if(settings.spatialAudio()&&listenerValid&&localEngineEmitter.position(podMotion.parts,engineSource))
            applyLocalEngineHeadphones(local,engineSource,listener,settings.spatialAudio());
        packet.events.append(local);
        if (raceFieldReady() && listenerValid) {
            for (size_t slot = 0; slot < raceField->size(); ++slot) {
                if (int(slot) == raceField->localIndex())
                    continue;
                const auto &other = raceField->vehicle(slot);
                const auto &motion = other.motionState();
                auto dispatch =
                    originalEngineSoundDispatch(motion.speed.flags0, motion.speed.flags1, motion.lodDistance,
                                                raceField->roster()[slot].pilot);
                if (dispatch.fullEngine) {
                    // Original full-engine routine still updates ambience
                    // before returning for a non-local score index.
                    packet.events.append(updateOriginalAmbience(ambientAudio, courseAudio, other.lapProgress,
                                                                dt, audioRandom));
                }
                const auto sourcePosition=packet.sources[slot].position;
                if(!dispatch.events.count)rivalDoppler.forget(unsigned(slot));
                float dopplerRatio=1;
                for (unsigned i = 0; i < dispatch.events.count; ++i) {
                    auto &request = dispatch.events.sounds[i];
                    auto placed =
                        originalStereoPlacement(sourcePosition, listener,
                                                request.volume, request.minDistance, request.maxDistance);
                    if(i==0&&dopplerFrame)dopplerRatio=rivalDoppler.source(unsigned(slot),sourcePosition,dt,
                        other.recoveryEvents,placed.audible,other.recovering()||other.needsReset);
                    if (placed.audible && packet.events.count < packet.events.sounds.size()) {
                        applyRivalDoppler(request,dopplerRatio);
                        request.sourceVolume=request.volume;
                        request.volume = placed.volume;
                        request.pan = std::clamp(float(placed.pan - 64) / 64, -1.f, 1.f);
                        applyRivalHeadphones(request,sourcePosition,listener,settings.spatialAudio());
                        packet.events.sounds[packet.events.count++] = request;
                    }
                }
            }
        }
    }
    if (packet.active) {
        RaceMusicInput raceMusic;
        raceMusic.raceFlags = timedDriving ? vehicle->race().clock.flags : 0;
        raceMusic.completedLaps[0] = vehicle->race().score.completedLaps;
        prepareOriginalRaceMusic(music, courseAudio, raceMusic);
        packet.events.append(updateOriginalMusic(music, 0, dt));
        // Physics stops on the results panel, but its finish line and queued
        // reply must still progress. The ordinary VR menu stays silent.
        if (raceResults && raceVoices) {
            auto reply = raceVoices->advance(dt, audio->activeSoundIds());
            if (reply.sound >= 0)
                raceAudioEvents.emit(reply);
        }
        for (unsigned i = 0; i < raceAudioEvents.count; ++i)
            packet.events.emit(raceAudioEvents.sounds[i]);
    } else if (raceVoices) {
        raceVoices->cancelReply();
    }
    raceAudioEvents = {};
    // Drain even while paused/loading or audio is unavailable, so stale boost
    // and collision cues cannot burst out when sound becomes active again.
    auto consume = [&](const VehicleSoundEvents &events,int owner=-1) {
        if (listenerValid)
            appendVehicleSounds(packet.events, events, listener,settings.spatialAudio(),owner,
                                owner>=0?packet.sources.at(unsigned(owner)).generation:0);
        if (events.dropped)
            LOG("AUDIO_EVENT_OVERFLOW %u", events.dropped);
    };
    if (fieldRacing && raceField) {
        if (vehicle)
            consume(vehicle->takeSoundEvents(),raceField->localIndex());
        for (size_t slot = 0; slot < raceField->size(); ++slot)
            if (int(slot) != raceField->localIndex())
                consume(raceField->takeSoundEvents(slot),int(slot));
    } else if (vehicle)
        consume(vehicle->takeSoundEvents(),0);
    consume(scrapeSounds);
    scrapeSounds = {};
    consume(trackFireSounds);
    trackFireSounds = {};
    const bool shopOpen=menu&&loaded&&careerPage&&shopPage&&!recordsPage&&!namePage&&!raceResults;
    const int shopArea=shopOpen?(junkyardPage?2:frontShopDroids?1:0):-1;
    const bool shopAudible=shopOpen&&audio&&focused&&visible&&frontShopReady;
    frontMenuSounds.append(shopVoices.advance(dt,shopArea,shopAudible,audio?audio->activeSoundIds():std::array<int,16>{}));
    packet.shopContext=shopOpen;
    if(frontGarage) {
        const bool presented=garageSceneOpen()&&frontGarageReady&&frontGarage->racer.pilot==unsigned(frontPilot)&&
            frontGarageRevision==gameRevision&&frontGarage->ownedDroids==garageDroidCount()&&focused&&visible&&!placeFront&&!menuFade.busy();
        appendGarageWorkerAudio(packet,frontMenuSounds,frontGarage->workerSounds,garageSceneOpen(),presented,audio!=nullptr);
    }
    const bool ceremonyAudible=audio&&ceremonyViewReady()&&focused&&visible&&!placeFront&&!menuFade.busy()&&!ceremonyScene->timeline.done;
    if(ceremonyAudible&&raceVoices) {
        const auto &meta=ceremonyScene->metadata;const auto winner=ceremonyScene->winners[0];
        frontMenuSounds.append(raceVoices->ceremony(ceremonySpeech,int(winner),meta.announcer.at(ceremonyCircuit),
            meta.delayedPilotCue.at(winner),dt,true,audio?audio->activeSoundIds():std::array<int,16>{}));
    }
    packet.ceremonyContext=ceremonyOpen();
    if(vehicleIntroOpen()) {
        frontMenuSounds={};SoundEvents pending;
        const bool audible=audio&&focused&&visible&&vehicleIntroViewReady()&&!placeFront&&!menuFade.busy()&&!vehicleIntroScene->timeline.done;
        bool rewind=false;
        if(vehicleIntroScene){pending=vehicleIntroScene->sounds;vehicleIntroScene->sounds={};rewind=vehicleIntroScene->takeAudioReset(audible);}
        applyVehicleIntroMenuAudio(packet,pending,audible,rewind);
    }
    else if(tauntOpen()) {
        frontMenuSounds={};SoundEvents pending;
        if(tauntScene){pending=tauntScene->frame.sounds;tauntScene->frame.sounds={};}
        applyTauntMenuAudio(packet,pending,audio&&focused&&visible&&tauntViewReady()&&!placeFront&&!menuFade.busy()&&!tauntScene->timeline.done);
    }
    else if(unlockOpen())applyUnlockMenuAudio(packet,frontMenuSounds,
        audio&&focused&&visible&&loaded&&unlockViewReady()&&!placeFront&&!menuFade.busy()&&!unlockScene->timeline.done,unlockSoundPlayed);
    else applyMenuAudio(packet, frontMenuSounds, menu && (!raceResults||standingsOpen()||ceremonyOpen()),
                        audio && focused && visible && loaded && (!ceremonyOpen()||ceremonyAudible));
    routeFrontendMusic(packet,dt,audio&&focused&&visible&&loaded&&!reloadTrack&&!stagingTrack);
    if (packet.active && packet.menuContext && beamsReady()) {
        for (unsigned hand=0;hand<2;++hand) {
            auto &beam=menuBeams[hand];
            if (beam.swing>0) packet.events.emit(menuSwingSound(hand,beam.swing));
            beam.swing=0;
        }
    }
    if (audio)
        audio->publish(packet);
}
void App::startIntroduction(bool replay){
    if(!loaded || trackJob.valid() || stagingTrack || careerWrite.valid() || cinematic.busy())return;
    if(!movieCatalog.ready() || !movieSequence.opening(replay))return;
    if(!startMovieClip(true))movieSequence.skipAll();
}
bool App::startPlanetIntroduction(){
    if(!planetIntroPending || !driving || !vehicle || !movieCatalog.ready())return false;
    planetIntroPending=false;
    if(!movieSequence.beforeRace(courseAudio.planet,careerActive?int(careerSelection.slot):-1))return false;
    if(startMovieClip(true))return true;
    movieSequence.advance(false);return false;
}
bool App::startMovieClip(bool first){
    const std::string directory=javaString("getGamePath");
    if(directory.empty())return false;
    const std::string &name=movieCatalog.names.at(movieSequence.current());
    if(!cinematic.start(directory+"/../anims/"+name,settings.musicVolume))return false;
    frontMenuSounds = {};
    frontendMusic={};
    if(audio)audio->silence();
    menu=true;simulationTime=0;gripAlignment.cancel();
    if(first){
        placeMovie=true;movieAcceptHeld=movieBackHeld=movieSkipHeld=true;
        movieSkipAll=false;
    }
    movieScreen.reset();moviePicture={};
    movieMetricsStart=std::chrono::steady_clock::now();movieFrames=0;movieCpuTotal=0;
    LOG("MOVIE_START %s",name.c_str());
    return true;
}
void App::movieFrame(const XrFrameState &state){
    const auto frameStart=std::chrono::steady_clock::now();
    if(focused&&movieAudienceReady()){
        XrActiveActionSet active{actionSet,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets=1;sync.activeActionSets=&active;
        const auto result=xrSyncActions(session,&sync);
        if(result==XR_SUCCESS){
            const bool a=button(accept),b=button(back),m=button(menuAction),x=button(repairAction);
            if(x && !movieSkipHeld){movieSkipAll=true;cinematic.stop();}
            else if((a && !movieAcceptHeld) || (b && !movieBackHeld))cinematic.stop();
            movieAcceptHeld=a;movieBackHeld=b;
            previousMenuTriggers={analog(trigger,settings.mappedHand(0))>.75f,analog(trigger,settings.mappedHand(1))>.75f};
            previousAcceptButton=a;prevAccept=a || previousMenuTriggers[settings.mappedHand(1)];prevMenu=m;prevBack=b;
            raceTauntInput.suppress();
            movieSkipHeld=x;
        }
    }else movieAcceptHeld=movieBackHeld=movieSkipHeld=true;
    auto *movie=cinematic.current();
    if(movie && movie->takePicture(moviePicture)){
        const auto info=movie->info();
        movieScreen.uploadPicture(moviePicture,info.width,info.height);
    }
    std::array<XrCompositionLayerProjectionView,2> views{
        XrCompositionLayerProjectionView{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
        XrCompositionLayerProjectionView{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space=local;layer.viewCount=2;layer.views=views.data();
    bool submitted=false;
    if(state.shouldRender){
        std::array<XrView,2> eyeViews{XrView{XR_TYPE_VIEW},XrView{XR_TYPE_VIEW}};
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
        locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locate.displayTime=state.predictedDisplayTime;locate.space=local;
        XrViewState viewState{XR_TYPE_VIEW_STATE};uint32_t count=0;
        XR(xrLocateViews(session,&locate,&viewState,2,&count,eyeViews.data()));
        constexpr auto valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
        XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
        XR(xrLocateSpace(viewSpace,local,state.predictedDisplayTime,&head));
        constexpr auto validHead=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if(trackingChangeTime && state.predictedDisplayTime>=trackingChangeTime){
            trackingChangeTime=0;placeMovie=true;placePanel=true;recenterDriving=driving;
        }
        if(placeMovie && (head.locationFlags&validHead)==validHead){
            moviePose=cinematicScreenPose(pose(head.pose));placeMovie=false;
        }
        if(count==2 && (viewState.viewStateFlags&valid)==valid && !placeMovie){
            for(unsigned i=0;i<2;++i){
                auto &eye=eyes[i];uint32_t image=0;
                XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                XR(xrAcquireSwapchainImage(eye.swap,&acquire,&image));
                XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wait.timeout=XR_INFINITE_DURATION;
                XR(xrWaitSwapchainImage(eye.swap,&wait));
                const int width=int(eye.width*settings.scale),height=int(eye.height*settings.scale);
                glBindFramebuffer(GL_FRAMEBUFFER,eye.fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,eye.images[image].image,0);
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,eye.depth,0);
                if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                    throw std::runtime_error("Incomplete movie eye framebuffer");
                glViewport(0,0,width,height);glScissor(0,0,width,height);glEnable(GL_SCISSOR_TEST);
                glClearColor(.004f,.006f,.01f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                movieScreen.draw(projection(eyeViews[i].fov)*inverseRigid(pose(eyeViews[i].pose)),moviePose);
                const GLenum unusedDepth=GL_DEPTH_ATTACHMENT;glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&unusedDepth);
                glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                XR(xrReleaseSwapchainImage(eye.swap,&release));
                views[i].pose=eyeViews[i].pose;views[i].fov=eyeViews[i].fov;
                views[i].subImage.swapchain=eye.swap;views[i].subImage.imageRect={{0,0},{width,height}};
            }
            submitted=true;
        }
    }
    cinematic.poll(focused,submitted&&movieAudienceReady(),settings.musicVolume);
    const XrCompositionLayerBaseHeader *layers[]{reinterpret_cast<XrCompositionLayerBaseHeader*>(&layer)};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime=state.predictedDisplayTime;end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount=submitted?1:0;end.layers=submitted?layers:nullptr;
    XR(xrEndFrame(session,&end));
    if(submitted){
        ++movieFrames;
        movieCpuTotal+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-frameStart).count();
    }
    const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-movieMetricsStart).count();
    if(elapsed>=2){
        auto *current=cinematic.current();
        LOG("MOVIE_STATS fps=%.1f cpu_work_ms=%.3f refresh=%.1f focused=%d paused=%d "
            "audio_underruns=%d decoder_starvations=%u",
            movieFrames/elapsed,movieFrames?movieCpuTotal/movieFrames:0,activeRate,int(focused),
            int(cinematic.isPaused()),current?current->underruns():0,current?current->starvationCount():0);
        movieMetricsStart=std::chrono::steady_clock::now();movieFrames=0;movieCpuTotal=0;
    }
    if(!cinematic.busy()){
        const bool failed=!cinematic.error().empty();
        if(!cinematic.error().empty()){
            LOG("MOVIE_FAILED %s",cinematic.error().c_str());
            status="A movie was unavailable. Check the imported game files.";
        }
        movieSequence.advance(!failed);
        if(movieSkipAll)movieSequence.skipAll();
        if(movieSequence.active() && startMovieClip(false))return;
        const bool resume=movieSequence.returnsToRace();
        movieSequence.skipAll();
        menu=!(resume && focused && state.shouldRender);placePanel=true;
        lastPanel.clear();previousTime=0;frameCount=0;cpuTotal=0;
        metricsStart=std::chrono::steady_clock::now();
        LOG("MOVIE_RETURN");
    }
}
void App::advanceRaceGeometry(float dt) {
    updateTrackTransformAnimations(track, dt);
    obstacleEffects.animate(dt);
    updateEnergyBinderAnimation(flames.asset, dt);
    for (unsigned i = 0; i < flamePart.meshes.size(); ++i) {
        flamePart.meshes[i].texture = flames.asset.geometry.meshes[i].texture;
        flamePart.meshes[i].textureMirror = flames.asset.geometry.meshes[i].textureMirror;
    }
    if (collision)
        collision->updateTransforms(track.animatedWorldTransforms);
    for (unsigned i = 0; i < track.meshes.size(); ++i) {
        const auto &source = track.meshes[i];
        if (source.transformNode < 0 && source.referenceTransformNode < 0)
            continue;
        setAnimatedMeshTransform(meshes[i], source, track.animatedWorldTransforms);
    }
}
void App::placeRaceScenery() {
    obstacleEffects.placeAttachments(track);
    obstacleEffects.place([&](const void *owner, TrackTriggerActor &actor) {
        auto copy = [&](const PracticeVehicle *racer) {
            if (!racer || racer != owner)
                return false;
            actor = {racer, racer->position, racer->forward, racer->motionState().speed.flags0};
            return true;
        };
        if (copy(practiceVehicle.get()))
            return true;
        if (raceField)
            for (size_t slot = 0; slot < raceField->size(); ++slot)
                if (copy(&raceField->vehicle(slot)))
                    return true;
        return false;
    });
    for (unsigned slot = 0; slot < obstacleParts.size(); ++slot) {
        if (!obstacleEffects.slots[slot].visible)
            continue;
        const auto &asset = obstacleEffects.assets[slot];
        const auto firstShader = asset.meshes.empty() ? 0 : asset.meshes.front().sourceShader;
        for (unsigned i = 0; i < asset.meshes.size(); ++i) {
            const auto &source = asset.meshes[i];
            auto &gpu = obstacleParts[slot].meshes[i];
            setAnimatedMeshTransform(gpu, source, asset.animatedWorldTransforms);
            gpu.textureOffset = source.textureOffset;
            if (obstacleEffects.fades[slot] && firstShader && source.sourceShader == firstShader)
                gpu.courseMaterial.primitiveAlpha = obstacleEffects.slots[slot].alpha;
        }
    }
}
void App::advanceRaceTextures(float dt) {
    updateTrackTextureAnimations(track, dt);
    for (const auto &animation : track.textureAnimations)
        for (auto mesh : animation.meshes)
            meshes[mesh].textureOffset = track.meshes[mesh].textureOffset;
}
void App::bindRaceFlames(bool forcePose) {
    if(!vehicle)return;
    if(fieldRacing) {
        if(!raceFieldReady())return;
        const bool changed=raceField->setFlamePool(smokePool);
        if((changed||forcePose)&&activePilot==2&&raceField->localIndex()>=0)
            raceField->setFlameMotion(size_t(raceField->localIndex()),podMotion);
    }else{
        vehicle->setPilot(unsigned(activePilot));
        const bool changed=vehicle->setFlamePool(smokePool);
        if((changed||forcePose)&&activePilot==2)vehicle->setFlameMotion(podMotion);
    }
}
void App::prepareRaceVisuals(float dt,size_t presentationSlot) {
    bindRaceFlames();
    if (!menu) {
        scrapeTime += dt;
        updateEnergyBinderAnimation(scrapeAsset, dt);
        const size_t count = fieldRacing ? raceField->size() : 1;
        for (size_t slot = 0; slot < count; ++slot) {
            const auto &car = fieldRacing ? raceField->vehicle(slot) : *vehicle;
            auto &state = podLights[slot];
            const auto terrain = car.groundState().terrain;
            if (!fieldRacing || slot == presentationSlot) {
                const auto region = track.terrainRegions.find(terrain);
                courseRegions.advance(
                    region == track.terrainRegions.end() ? nullptr : &region->second,
                    (car.motionState().speed.flags1 & 0x200000u) != 0);
                const auto environment = track.terrainEnvironment.find(terrain);
                courseEnvironment.advance(
                    environment == track.terrainEnvironment.end() ? nullptr : &environment->second,
                    (car.motionState().speed.flags1 & 0x200000u) != 0);
                courseEnvironment.tick(dt);
                const bool forced=(car.motionState().speed.flags1&0x200000u)!=0;
                const auto weatherFlags=environment!=track.terrainEnvironment.end()?environment->second.weatherFlags:(forced?courseEnvironment.previous.weatherFlags:0);
                weather.region(weatherFlags);
            }
            const auto found = track.terrainLights.find(terrain);
            podRenderLights[slot] = advanceTerrainLight(
                state, found != track.terrainLights.end() ? &found->second : nullptr,
                car.position, dt);
            const auto scrape = fieldRacing ? raceField->takeScrapeLight(slot)
                                            : vehicle->takeScrapeLight();
            const auto podScrape = fieldRacing ? raceField->takePodScrape(slot)
                                               : vehicle->takePodScrape();
            if (scrape.active) lastWallScrapeAnchor[slot] = scrape.point;
            // Original lighting observes either spray flag but always the
            // retained first spray's anchor, including pod-only contacts.
            applyScrapeLight(podRenderLights[slot],
                             {scrape.active || podScrape.active, lastWallScrapeAnchor[slot]},
                             car.position, scrapeLightRandom);
            const ScrapeLightContact contacts[] = {scrape, podScrape};
            const bool detailedModel = !fieldRacing || slot == presentationSlot ||
                (settings.animatedRivalsEnabled()&&slot<detailedOpponents.size()&&detailedOpponents[slot].available);
            for (unsigned kind = 0; kind < 2; ++kind) {
                // Retail rigid opponents have no spark nodes. In particular,
                // their contacts must not consume the shared scrape-sound timer.
                scrapeVisible[slot][kind] = contacts[kind].active && detailedModel;
                if (!scrapeVisible[slot][kind]) continue;
                auto spray = originalScrapeSpray(contacts[kind], scrapeLightRandom);
                for (unsigned col = 0; col < 3; ++col)
                    for (unsigned row = 0; row < 3; ++row)
                        spray.m[col * 4 + row] *= kind ? 2 : 3;
                scrapeTransforms[slot][kind] = spray;
                const auto sound = originalScrapeSound(nextScrapeSound, scrapeTime,
                                                       scrapeLightRandom, kind == 0, detailedModel);
                if (sound.sound) scrapeSounds.emit(sound, car.position);
            }
            if(fieldRacing&&slot!=presentationSlot&&settings.animatedRivalsEnabled()&&
               slot<detailedOpponents.size()&&detailedOpponents[slot].available) {
                auto &pod=detailedOpponents[slot];
                auto sample=car.animationInput();const auto pose=raceField->pose(slot,raceBlend);
                sample.body=vrTransformToGame(podBodyPose(pose.position,pose.forward,pose.up));
                if(!pod.motion.initialized)pod.motion.reset(sample);
                pod.motion.update(sample,dt);pod.motion.present(sample.body,false);
                PodSteeringInput steering;
                steering.pilot=pod.pilot;steering.flags0=sample.motion.flags0;steering.flags1=sample.motion.flags1;
                steering.speed=car.speed;steering.turnRate=car.steeringAnimationTarget();
                steering.lodDistance=settings.fullRivalDetailEnabled()?-1:sample.lodDistance;
                mergePodSteeringPose(pod.steeringPose,updateOriginalPodSteering(pod.steering,steering,dt));
                PodExhaustInput exhaust;
                exhaust.pilot=pod.pilot;exhaust.flags0=sample.motion.flags0;exhaust.flags1=sample.motion.flags1;
                exhaust.engineStatus=car.heatState().engineStatus;exhaust.throttle=car.motionState().speed.throttle;
                exhaust.time=pod.exhaustTime+=dt;exhaust.present=exhaust.materials=0;
                for(const auto &part:pod.parts){exhaust.present|=part.exhaustPresence;exhaust.materials|=part.exhaustMaterials;}
                const auto exhaustPose=updateOriginalPodExhaust(pod.exhaust,exhaust,pod.exhaustRandom);
                mergePodExhaustTransforms(pod.steeringPose,exhaustPose);
                for(auto &part:pod.parts){part.animate(pod.steeringPose);for(auto &mesh:part.meshes)updatePodExhaustMaterial(mesh.effect,exhaustPose);}
                const auto changed=pod.cables.update(car.visualTurnRate(),pod.motion.parts);
                for(unsigned cable=0;cable<4;++cable)if(changed[cable]&&pod.cableMeshes[cable].vbo) {
                    const auto &vertices=pod.cables.meshes[cable].vertices;
                    glBindBuffer(GL_ARRAY_BUFFER,pod.cableMeshes[cable].vbo);
                    glBufferSubData(GL_ARRAY_BUFFER,0,vertices.size()*sizeof(Vertex),vertices.data());
                }
                EnginePlumeInput plume;
                plume.engines={pod.motion.parts[0],pod.motion.parts[1]};plume.profile=pod.plumeProfile;
                plume.speed=car.speed;plume.turn=car.visualTurnRate();plume.temperature=car.heatState().temperature;
                plume.damage=car.damageState().damage;plume.status=car.heatState().engineStatus;
                plume.flags1=sample.motion.flags1;pod.plumePose=originalEnginePlume(plume,dt);
                for(unsigned side=0;side<2;++side)for(auto &mesh:pod.plumeParts[side].meshes)
                    updateEnginePlumeMaterial(mesh.effect,pod.plumePose,side);
            }
        }
    }
    auto sample = vehicle->animationInput();
    // Use the same interpolated/smoothed body that anchors the accepted
    // seated view. Physics and controller calibration remain separate.
    sample.body = vrTransformToGame(driveBody);
    if (!podMotion.initialized)
        podMotion.reset(sample);
    if (!menu && !recoveryView.holdOldPose())
        podMotion.update(sample, dt);
    podMotion.present(sample.body, settings.stableSeat()&&!settings.fullImmersionView());
    if (!menu) {
        const size_t slot = presentationSlot;
        for (unsigned kind = 0; kind < 2; ++kind) {
            if (!scrapeVisible[slot][kind]) continue;
            auto &spray = scrapeTransforms[slot][kind];
            const auto point = originalScrapeProximity(spray.point({}), podMotion.parts[0],
                                                      podMotion.parts[1], scrapeWidth,
                                                      activePilot == 14);
            spray.m[12] = point.x; spray.m[13] = point.y; spray.m[14] = point.z;
            if (kind == 0) lastWallScrapeAnchor[slot] = point;
            spray = gameTransformToVR(spray);
        }
    }
    vehicle->setVisualEnginePositions(
        {podMotion.parts[0].point({}), podMotion.parts[1].point({})});
    if (!menu && !recoveryView.holdOldPose()) {
        PodSteeringInput input;
        input.pilot = activePilot;
        input.flags0 = sample.motion.flags0;
        input.flags1 = sample.motion.flags1;
        input.speed = vehicle->speed;
        input.turnRate = vehicle->steeringAnimationTarget();
        input.lodDistance = sample.lodDistance;
        if (settings.steeringMode == 6 && !vehicle->race().finished())
            input.airBrakes = tiltSteering.throttles().airBrakes();
        mergePodSteeringPose(podSteeringPose, updateOriginalPodSteering(podSteering, input, dt));
        PodExhaustInput exhaust;
        exhaust.pilot = activePilot;
        exhaust.flags0 = sample.motion.flags0;
        exhaust.flags1 = sample.motion.flags1;
        exhaust.throttle = vehicle->motionState().speed.throttle;
        exhaust.engineStatus = vehicle->heatState().engineStatus;
        exhaust.time = exhaustTime += dt;
        exhaust.present = exhaust.materials = 0;
        for (const auto &part : podParts) {
            exhaust.present |= part.exhaustPresence;
            exhaust.materials |= part.exhaustMaterials;
        }
        const auto effects = updateOriginalPodExhaust(podExhaust, exhaust, exhaustRandom);
        mergePodExhaustTransforms(podSteeringPose, effects);
        for (auto &part : podParts)
            for (auto &mesh : part.meshes)
                updatePodExhaustMaterial(mesh.effect, effects);
        for(auto &mesh:podReflectionCockpit.meshes)updatePodExhaustMaterial(mesh.effect,effects);
        EnginePlumeInput plume;
        plume.engines = {podMotion.parts[0], podMotion.parts[1]};
        plume.profile = plumeProfile;
        plume.speed = vehicle->speed;
        plume.turn = vehicle->visualTurnRate();
        plume.temperature = vehicle->heatState().temperature;
        plume.damage = vehicle->damageState().damage;
        plume.status = vehicle->heatState().engineStatus;
        plume.flags1 = sample.motion.flags1;
        plumePose = originalEnginePlume(plume, dt);
        DamageSmokeInput smoke;
        smoke.pilot = activePilot;
        smoke.engines = plume.engines;
        smoke.status = plume.status;
        smoke.flags0 = sample.motion.flags0;
        smoke.flags1 = sample.motion.flags1;
        updateOriginalDamageSmoke(smokePool, damageSmoke, smoke);
        for (unsigned side = 0; side < 2; ++side)
            for (auto &mesh : plumeParts[side].meshes)
                updateEnginePlumeMaterial(mesh.effect, plumePose, side);
    }
    if(!menu) {
        if(raceFieldReady())raceField->presentFlames(raceBlend,int(presentationSlot),&podMotion.parts[0]);
        else vehicle->presentFlame(sample.body,&podMotion.parts[0]);
    }
    if (!menu)
        for (unsigned slot = 0; slot < SmokePool::capacity; ++slot) {
            smokeParticles[slot] = animateOriginalSmoke(smokePool.states[slot], dt);
            for (unsigned p = 0; p < 5; ++p)
                updateSmokeMaterial(smokeMaterials[slot][p], smokeParticles[slot][p]);
        }
    for (auto &part : podParts)
        part.animate(podSteeringPose);
    podReflectionCockpit.animate(podSteeringPose);
    if (!menu) {
        fireball.advance(dt);
        const int owner = fireball.owner();
        if (owner >= 0) {
            const auto &car = fieldRacing ? raceField->vehicle(size_t(owner)) : *vehicle;
            fireball.follow(owner,
                            {{{}, car.engineEffectPosition(1), car.engineEffectPosition(2)}});
        }
        fireballPart.animate(fireball.pose);
    }
    const auto seat =
        playerPodView(podMotion, driveBody, seatedEye, seatLift,
                      settings.stableSeat()&&!settings.fullImmersionView());
    position = seat.position;
    yaw = seat.yaw;
    if (settings.raceViewMode() && recoveryView.holdOldPose()) {
        position = recoveryView.oldPosition;
        yaw = recoveryView.oldYaw;
    }
    if (settings.raceViewMode() && !recoveryView.holdOldPose()) {
        // The original chase camera trails the way the pod travels, not the way
        // it points, so the tail is seen swinging out in a slide.
        const auto view = followCamera.update(seat.position * drivingRenderScale,
                                             travelYaw(vehicle->motionState().traction.velocity, seat.yaw),
                                             settings.raceViewMode(), menu ? 0.f : dt);
        Vec3 camera = view.position * (1.f / drivingRenderScale);
        // Retract before track geometry, sampling a small head-sized volume.
        if (collision) {
            const Vec3 delta = camera - seat.position;
            const float distance = length(delta);
            if (distance > 1e-6f) {
                const Vec3 direction = delta * (1.f / distance);
                const float radius = .35f / drivingRenderScale;
                float allowed = distance;
                const Vec3 offsets[] = {{}, {radius,0,0}, {-radius,0,0}, {0,radius,0}, {0,-radius,0}};
                for (const auto offset : offsets) {
                    const auto hit = collision->raycast(seat.position + offset, direction, distance, true);
                    if (hit.hit) allowed = std::min(allowed, std::max(0.f, hit.distance - radius));
                }
                camera = seat.position + direction * allowed;
            }
        }
        position = camera;
        yaw = view.yaw;
    }
    updateRadar(dt,seat.position);
    updateRaceHud(dt);
    updateRaceCountdown();
    const auto changed = podCables.update(vehicle->visualTurnRate(), podMotion.parts);
    for (unsigned cable = 0; cable < changed.size(); ++cable)
        if (changed[cable] && cableMeshes[cable].vbo) {
            const auto &vertices = podCables.meshes[cable].vertices;
            glBindBuffer(GL_ARRAY_BUFFER, cableMeshes[cable].vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, vertices.size() * sizeof(Vertex),
                            vertices.data());
        }
    if (!binderPart.meshes.empty()) {
        const auto endpoints =
            energyBinderEndpoints(binderAnchor, podMotion.parts, activePilot == 19);
        for (unsigned beam = 0; beam < (activePilot == 19 ? 2u : 1u); ++beam) {
            updateOriginalEnergyBinder(binderPoses[beam], binderIgnition.ignitionTime,
                                       binderOrdinal, vehicle->motionState().speed.flags0,
                                       endpoints[beam][0], endpoints[beam][1]);
        }
    }
}
void App::updateWeather(float dt,const Mat4 &camera,float sceneScale,WeatherLens lens) {
    if(weatherPart.meshes.empty())return;
    auto &mesh=weatherPart.meshes[0];
    if(!settings.weatherEffects){mesh.count=0;return;}
    if(menu||!focused)return;
    const auto view=rq::weatherView(camera,sceneScale);
    if(weatherViewValid&&(length(view.position-lastWeatherView.position)>100||dot(view.forward,lastWeatherView.forward)<.25f))weather.hide();
    weather.config.velocityX=weatherConfig.velocityX*(activeMirrored?-1:1);
    weather.advance(weatherRules,dt,view,weatherRandom,false,[&](unsigned,Vec3 p){return projectWeather(p,view,lens);});
    lastWeatherView=view;weatherViewValid=true;
    const auto vertices=weatherVertices(weather,view,lens);mesh.count=GLsizei(vertices.size()/4*6);
    if(!vertices.empty()){glBindBuffer(GL_ARRAY_BUFFER,mesh.vbo);glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);}
}
void App::drawPodReflection(const Mat4 &pv,float blend,const std::array<std::array<Mat4,3>,2> *beams,const std::array<Mat4,2> *plumes) {
    lastPodReflectionDraws=0;if(!showRaceVehicles()||!settings.podReflections)return;
    const auto &motion=vehicle->motionState().speed;PodReflectionState state;
    updateOriginalPodReflection(state,true,motion.flags0,motion.flags1,vehicle->groundState().groundZ);
    if(!state.visible)return;
    const auto reflection=gameTransformToVR(state.transform());const SceneVisibility visibility(pv);
    auto submit=[&](const GpuPart &part,const Mat4 &placement,bool transparent) {
        for(const auto &mesh:part.meshes)if(mesh.translucent==transparent) {
            const auto world=placement*mesh.animationTransform;
            if(!visibility.intersects(world.point(mesh.center),mesh.radius*trackEffectStretch(world)))continue;
            draw(mesh,mesh.texture>=0?part.textures.at(mesh.texture):white,pv*world,world,true,true);++lastPodReflectionDraws;
        }
    };
    // Source reflection root shares the detailed pod's child poses. Retain the
    // exterior pilot/canopy removed for the VR seat, and omit VR instruments.
    for(bool transparent:{false,true})for(unsigned i=0;i<5;++i)
        submit(i==2?podReflectionCockpit:podParts[i],reflection*gameTransformToVR(podMotion.parts[i]),transparent);
    for(const auto &cable:cableMeshes)if(cable.vao){draw(cable,white,pv*reflection,reflection,true,true);++lastPodReflectionDraws;}
    auto shadows=vehicle->shadowTransforms(blend);
    if(settings.dynamicShadowsEnabled())
        animatePodShadowTransforms(shadows,vrTransformToGame(driveBody),podMotion.parts,podMotion.restOffsets);
    for(unsigned i=0;i<3;++i)if(shadows[i].m[14]!=-100000)
        submit(podShadowParts[i],reflection*gameTransformToVR(shadows[i]),true);
    if(beams)for(unsigned beam=0;beam<2;++beam)if(binderPoses[beam].visible)
        for(unsigned i=0;i<binderPart.meshes.size();++i) {
            const auto world=reflection*(*beams)[beam][i];
            draw(binderPart.meshes[i],binderPart.textures.at(binder.geometry.meshes[i].texture),pv*world,world,true,true);++lastPodReflectionDraws;
        }
    if(plumes)for(unsigned side=0;side<2;++side)if(plumePose.visible&(1u<<side))
        for(const auto &mesh:plumeParts[side].meshes) {
            const auto world=reflection*(*plumes)[side];
            draw(mesh,plumeParts[side].textures.at(mesh.texture),pv*world,world,true,true);++lastPodReflectionDraws;
        }
    // Source material depth-disabled effects are depth-tested in VR to protect
    // foreground geometry; original floor blending reveals the submerged copy.
}
void App::drawPodShadows(const Mat4 &pv,float blend) {
    lastPodShadowDraws=0;if(!showRaceVehicles())return;
    auto transforms=vehicle->shadowTransforms(blend);const SceneVisibility visibility(pv);
    if(settings.dynamicShadowsEnabled())
        animatePodShadowTransforms(transforms,vrTransformToGame(driveBody),podMotion.parts,podMotion.restOffsets);
    const bool depth=glIsEnabled(GL_DEPTH_TEST);
    GLboolean mask=GL_TRUE;glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
    // Use the original textured pad geometry and authored depth-disabled
    // material. Forcing depth testing buried decals under rendered slopes.
    // The two engine assets have opposite winding after root replacement.
    for(unsigned i=0;i<3;++i)if(transforms[i].m[14]!=-100000) {
        const auto placement=gameTransformToVR(transforms[i]);const float scale=trackEffectStretch(transforms[i]);
        for(const auto &source:podShadowParts[i].meshes) {
            if(!visibility.intersects(placement.point(source.center),source.radius*scale))continue;
            auto mesh=source;mesh.visibleFaces=3;
            const auto world=placement*mesh.animationTransform;
            draw(mesh,mesh.texture>=0?podShadowParts[i].textures.at(mesh.texture):white,pv*world,world);
            ++lastPodShadowDraws;
        }
    }
    glDepthMask(mask);if(depth)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
}
void App::drawRivalShadows(const Mat4 &pv) {
    if(rivalShadows.empty())return;
    const bool offset=glIsEnabled(GL_POLYGON_OFFSET_FILL),depth=glIsEnabled(GL_DEPTH_TEST);
    GLboolean mask=GL_TRUE;glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
    GLfloat factor=0,units=0;glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);
    // Retail pod-shadow materials disable depth testing. That is tolerable
    // for the player's nearby ground decal, but extended-distance rivals can
    // then show through hills. Test rival decals against the completed opaque
    // scene and pod depth; a small forward bias keeps their ground-contact
    // pixels from fighting the receiving surface.
    glEnable(GL_DEPTH_TEST);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
    for(const auto &item:rivalShadows) {
        auto mesh=*item.mesh;mesh.visibleFaces=3;
        draw(mesh,item.texture,pv*item.world,item.world,true);
    }
    glDepthMask(mask);glPolygonOffset(factor,units);if(!offset)glDisable(GL_POLYGON_OFFSET_FILL);if(!depth)glDisable(GL_DEPTH_TEST);
}
void App::drawRaceWorld(const Mat4 &pv,const Mat4 &camera,const XrFovf &fov,float sceneScale,Vec3 cam,float raceBlend,const std::array<std::array<Mat4,3>,2> &binderTransforms,const std::array<Mat4,2> &plumeTransforms,size_t localLightSlot,float sunBrightness,bool shadows,bool reflections,bool filming) {
    const SceneVisibility visibility(pv);
    translucentTrack.clear();
    rivalShadows.clear();
    if (loaded) {
        const Mat4 skyPV = courseSkyView(camera, fov, sceneScale);
        // Preserve authored tree order for undepth-tested sky layers.
        for (const auto &mesh : meshes)
            if (mesh.sky && (!driving || courseEnvironment.skyVisible()) &&
                visibleCourseMesh(mesh.visualPath, *trackEvents.flags, courseAudio.track,
                                             driving ? courseRegions.mask : 0xffffff00u))
                draw(mesh, mesh.texture >= 0 ? textures[mesh.texture] : white,
                     skyPV * mesh.animationTransform, mesh.animationTransform);
    }
    if (loaded)
        for (auto &m : meshes) {
            if (m.sky || !visibleCourseMesh(m.visualPath, *trackEvents.flags, courseAudio.track,
                                           driving ? courseRegions.mask : 0xffffff00u))
                continue;
            if ((!settings.fullSceneryEnabled() && length(m.center - cam) > 1200 + m.radius) ||
                !visibility.intersects(m.center, m.radius))
                continue;
            if (m.translucent) {
                translucentTrack.push_back(
                    {&m, m.texture >= 0 ? textures[m.texture] : white, m.animationTransform, m.center});
                continue;
            }
            draw(m, m.texture >= 0 ? textures[m.texture] : white, pv * m.animationTransform,
                 m.animationTransform);
        }
    if (loaded) {
        auto drawEffect = [&](unsigned slot, const Mat4 &gamePlacement) {
            const auto placement = gameTransformToVR(gamePlacement);
            const float scale = trackEffectStretch(gamePlacement);
            for (const auto &mesh : obstacleParts[slot].meshes) {
                const auto center = placement.point(mesh.center);
                if (!visibility.intersects(center, mesh.radius * scale))
                    continue;
                const auto texture = mesh.texture >= 0
                    ? obstacleParts[slot].textures[mesh.texture] : white;
                const auto world = placement * mesh.animationTransform;
                if (mesh.translucent)
                    translucentTrack.push_back({&mesh, texture, world, center});
                else
                    draw(mesh, texture, pv * world, world);
            }
        };
        for (unsigned slot = 0; slot < obstacleParts.size(); ++slot)
            if (obstacleEffects.standalone[slot] && obstacleEffects.slots[slot].visible)
                drawEffect(slot, obstacleEffects.slots[slot].placement);
        for (const auto &instance : obstacleEffects.attachments)
            if (obstacleEffects.slots[instance.slot].visible)
                drawEffect(instance.slot,
                           instance.placement * obstacleEffects.slots[instance.slot].placement);
        for (const auto &instance : obstacleEffects.replacements)
            if (instance.visible)
                drawEffect(instance.broken ? 4 : 3, instance.placement);
    }
    if (loaded)
        for (const auto &instance : flames.instances)
            for (const auto &mesh : flamePart.meshes) {
                const auto center = instance.world.point(mesh.center);
                if (!visibility.intersects(center, mesh.radius * instance.stretch))
                    continue;
                const auto texture = mesh.texture >= 0 ? flamePart.textures[mesh.texture] : white;
                if (mesh.translucent)
                    translucentTrack.push_back({&mesh, texture, instance.world, center});
                else
                    draw(mesh, texture, pv * instance.world, instance.world);
            }
    if (showRaceVehicles() && raceFieldReady()) {
        for (size_t slot = 0; slot < raceField->size(); ++slot) {
            if (slot == localLightSlot)
                continue;
            const auto &motion = raceField->vehicle(slot).motionState();
            if (!originalOpponentVisible(motion.speed.flags0))
                continue;
            lighting.set(podRenderLights[slot]);
            auto opponent = raceField->pose(slot, raceBlend);
            const auto lod = settings.fullRivalDetailEnabled() ? enhancedOpponentLod(motion.lodDistance)
                                                               : originalOpponentLod(motion.lodDistance);
            const bool detailed=settings.animatedRivalsEnabled()&&lod==0&&slot<detailedOpponents.size()&&
                detailedOpponents[slot].available&&detailedOpponents[slot].motion.initialized;
            if(settings.dynamicShadowsEnabled()&&lod==0&&slot<detailedOpponents.size()&&
               detailedOpponents[slot].available) {
                auto &visual=detailedOpponents[slot];
                auto shadows=raceField->vehicle(slot).visualShadowTransforms(raceBlend,
                    settings.fullRivalDetailEnabled()?2500:101,opponent.position,opponent.forward,opponent.up);
                if(visual.motion.initialized)animatePodShadowTransforms(shadows,
                    vrTransformToGame(podBodyPose(opponent.position,opponent.forward,opponent.up)),
                    visual.motion.parts,visual.motion.restOffsets);
                for(unsigned p=0;p<3;++p)if(shadows[p].m[14]!=-100000) {
                    const auto placement=gameTransformToVR(shadows[p]);
                    for(const auto &source:visual.shadows[p].meshes) {
                        if(!visibility.intersects(placement.point(source.center),source.radius))continue;
                        const auto world=placement*source.animationTransform;
                        rivalShadows.push_back({&source,source.texture>=0?
                            visual.shadows[p].textures.at(source.texture):white,world,world.point(source.center)});
                    }
                }
            }
            if(detailed) {
                auto &visual=detailedOpponents[slot];
                for(unsigned p=0;p<5;++p) {
                    const auto world=gameTransformToVR(visual.motion.parts[p]);
                    if(visual.parts[p].boundsValid&&!visibility.intersects(world.point(visual.parts[p].boundsCenter),
                        visual.parts[p].boundsRadius+.01f))continue;
                    for(const auto &mesh:visual.parts[p].meshes) {
                        const auto placed=world*mesh.animationTransform;
                        const auto texture=mesh.texture>=0?visual.parts[p].textures.at(mesh.texture):white;
                        if(mesh.translucent)translucentTrack.push_back({&mesh,texture,placed,placed.point(mesh.center)});
                        else draw(mesh,texture,pv*placed,placed);
                    }
                }
                for(const auto &cable:visual.cableMeshes)if(cable.vao)draw(cable,white,pv);
                const auto worldCamera=vrToGame(cam);
                for(unsigned side=0;side<2;++side)if(visual.plumePose.visible&(1u<<side)) {
                    const auto world=gameTransformToVR(enginePlumeMeshTransform(
                        visual.pod.plumes[side],visual.plumePose,side,worldCamera));
                    for(const auto &mesh:visual.plumeParts[side].meshes) {
                        const auto texture=mesh.texture>=0?visual.plumeParts[side].textures.at(mesh.texture):white;
                        if(mesh.translucent)translucentTrack.push_back({&mesh,texture,world,world.point(mesh.center)});
                        else draw(mesh,texture,pv*world,world);
                    }
                }
                continue;
            }
            const auto &part = opponentParts[slot][lod];
            const Mat4 world = podBodyPose(opponent.position, opponent.forward, opponent.up);
            // Opponent geometry is static in this rigid body frame. The sphere
            // encloses every mesh's sphere; retain a small boundary margin.
            if(part.boundsValid&&!visibility.intersects(world.point(part.boundsCenter),part.boundsRadius+.01f))continue;
            Mat4 matrix = pv * world;
            for (const auto &mesh : part.meshes)
                draw(mesh, mesh.texture >= 0 ? part.textures[mesh.texture] : white, matrix,
                     world);
        }
    }
    drawRivalShadows(pv);
    if (showRaceVehicles() && fireball.state.visible) {
        const int owner = fireball.owner();
        lighting.set(owner >= 0 && owner < 12 ? podRenderLights[size_t(owner)] : RenderLight{});
        const Mat4 matrix = pv * gameTransformToVR(fireball.state.transform);
        for (const auto &mesh : fireballPart.meshes)
            draw(mesh, mesh.texture >= 0 ? fireballPart.textures.at(mesh.texture) : white,
                 matrix * mesh.animationTransform,
                 gameTransformToVR(fireball.state.transform) * mesh.animationTransform);
    }
    if(reflections)drawPodReflection(pv,raceBlend,&binderTransforms,&plumeTransforms);else lastPodReflectionDraws=0;
    std::sort(translucentTrack.begin(), translucentTrack.end(),
              [&](const auto &a, const auto &b) {
                  const Vec3 da = a.center - cam, db = b.center - cam;
                  const float ad = dot(da, da), bd = dot(db, db);
                  return ad == bd ? std::less<const GpuMesh *>{}(a.mesh, b.mesh) : ad > bd;
              });
    lighting.set();
    for (const auto &item : translucentTrack)
        draw(*item.mesh, item.texture, pv * item.world, item.world);
    if(shadows)drawPodShadows(pv,raceBlend);else lastPodShadowDraws=0;
    if (showRaceVehicles()) {
        lighting.set(podRenderLights[localLightSlot]);
        for (const auto &cable : cableMeshes)
            if (cable.vao)
                draw(cable, white, pv);
        for (int part = 0; part < 5; ++part) {
            Mat4 matrix = pv * gameTransformToVR(podMotion.parts[part]);
            for (auto &mesh : podParts[part].meshes)
                if (!mesh.translucent)
                    draw(mesh, mesh.texture >= 0 ? podParts[part].textures[mesh.texture] : white,
                         matrix * mesh.animationTransform,
                         gameTransformToVR(podMotion.parts[part]) * mesh.animationTransform);
        }
        if (throttlesVisible()) drawThrottles(pv);
    }
    if (driving && !menu) {
        // Instruments are part of the cockpit: bank, world scale and
        // depth occlusion follow the actual model, independent of the seat.
        if(settings.cockpitDashboard()||!raceHudSelected())
            draw(dashboardMesh, dashboardTexture, pv * gameTransformToVR(podMotion.parts[2]));
        if(!filming&&!raceHudSelected()&&settings.raceRadarMode()&&radarPublished&&radarAlpha>0&&radarMesh.vao) {
            // Rebase the cockpit quad on the collision-adjusted rig, before head tracking.
            const Mat4 anchor = settings.raceViewMode()
                ? followRadarAnchor(position,yaw,radarLocalEye)
                : gameTransformToVR(podMotion.parts[2]);
            draw(radarMesh,radarTexture,pv*anchor);
        }
    }

    if (showRaceVehicles()) {
        lighting.set(podRenderLights[localLightSlot]);
        for (size_t slot = 0; slot < (fieldRacing ? raceField->size() : 1); ++slot)
            for (unsigned kind = 0; kind < 2; ++kind)
            if (scrapeVisible[slot][kind])
                for (unsigned index = 0; index < scrapePart.meshes.size(); ++index) {
                    const auto &mesh = scrapePart.meshes[index];
                    const int texture = scrapeAsset.geometry.meshes[index].texture;
                    draw(mesh, texture >= 0 ? scrapePart.textures.at(texture) : white,
                         pv * scrapeTransforms[slot][kind], scrapeTransforms[slot][kind]);
                }
        // Transparent windshield follows all opaque scene/pod/instrument geometry.
        if (!smokePart.meshes.empty())
            for (unsigned side = 0; side < SmokePool::capacity; ++side)
                for (unsigned p = 0; p < 5; ++p) {
                    const auto &particle = smokeParticles[side][p];
                    if (!particle.visible)
                        continue;
                    // Borrow the shared buffers; only the material varies per particle.
                    auto mesh = smokePart.meshes[0];
                    mesh.effect = smokeMaterials[side][p];
                    draw(mesh, smokePart.textures.at(mesh.texture),
                         pv * gameTransformToVR(particle.transform));
                }
        for (unsigned side = 0; side < 2; ++side)
            if (plumePose.visible & (1u << side))
                for (const auto &mesh : plumeParts[side].meshes)
                    draw(mesh, plumeParts[side].textures.at(mesh.texture),
                         pv * plumeTransforms[side]);
        for (unsigned beam = 0; beam < 2; ++beam)
            if (binderPoses[beam].visible)
                for (unsigned m = 0; m < binderPart.meshes.size(); ++m)
                    draw(binderPart.meshes[m],
                         binderPart.textures.at(binder.geometry.meshes[m].texture),
                         pv * binderTransforms[beam][m]);
        for (int part = 0; part < 5; ++part)
            for (auto &mesh : podParts[part].meshes)
                if (mesh.translucent)
                    draw(mesh, mesh.texture >= 0 ? podParts[part].textures[mesh.texture] : white,
                         pv * gameTransformToVR(podMotion.parts[part]) * mesh.animationTransform,
                         gameTransformToVR(podMotion.parts[part]) * mesh.animationTransform);
    }
    lastSunDrawCount=0;
    // Original HUD updates suns independently of the sky-mesh visibility flag.
    // Scene depth, rather than sky artwork, decides whether geometry hides them.
    GLint overlayView[4];glGetIntegerv(GL_VIEWPORT,overlayView);
    auto *counted=raceEye>=0&&!filming&&overlaySeen.ready()?&overlaySeen:nullptr;
    if(counted)counted->begin(unsigned(raceEye));
    if(loaded&&settings.sunEffects&&!courseSuns.empty()&&sunRenderer.ready()) {
        if(counted)lastSunDrawCount=sunRenderer.draw(0,overlayView[2],overlayView[3],camera,projection(fov),sunRules,courseSuns,activeMirrored,menu,true,sunBrightness,counted);
        else {
        resolveEye();
        GLint type=0,depth=0,viewport[4];glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);
        if(type==GL_TEXTURE){glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depth);glGetIntegerv(GL_VIEWPORT,viewport);
            lastSunDrawCount=sunRenderer.draw(GLuint(depth),viewport[2],viewport[3],camera,projection(fov),sunRules,courseSuns,activeMirrored,menu,true,sunBrightness);
        }
        }
    }
    drawWeather(pv);
    lastLightCandidateCount=0;
    if(loaded&&lightSprites&&settings.sceneryLights&&lightRenderer.ready()){
        const auto lightProjection=pv*uniformScale(1.f/sceneScale)*camera;
        if(counted)lastLightCandidateCount=lightRenderer.draw(0,overlayView[2],overlayView[3],camera,lightProjection,sceneScale,lightRules,track.lightStreaks,menu,sunBrightness,counted);
        else {
        resolveEye();
        GLint type=0,depth=0,viewport[4];glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);
        if(type==GL_TEXTURE){glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depth);glGetIntegerv(GL_VIEWPORT,viewport);
            lastLightCandidateCount=lightRenderer.draw(GLuint(depth),viewport[2],viewport[3],camera,lightProjection,sceneScale,lightRules,track.lightStreaks,menu,sunBrightness);
        }
        }
    }
    if(counted)counted->submit();
}
void App::drawMenuWorld(const XrFovf &fov,const Mat4 &eye) {
    if(!placeFront) {
        if(vehicleIntroViewReady())drawVehicleIntroScene(*vehicleIntroScene,vehicleIntroParts,projection(fov,500),eye);
        else if(tauntViewReady())drawCutawayScene(*tauntScene,tauntParts,projection(fov,500),eye);
        else if(unlockViewReady())drawCutawayScene(*unlockScene,unlockParts,projection(fov,500),eye);
        else if(ceremonyViewReady())drawCutawayScene(*ceremonyScene,ceremonyParts,projection(fov,500),eye);
        else if(shopSceneOpen()&&frontShopReady)drawFrontendShop(projection(fov,500),eye);
        else if((frontendOpen()||careerHubOpen()||standingsOpen())&&frontReady)drawFrontend(projection(fov,500),eye);
    }
    fog.set({});
}

#if RQ_VIDEO_CAPTURE
// Draw the existing frontend and its live UI together, without re-running input,
// transactions or animations. Keep the actual pointer but omit the hand shells.
void App::recordMenu(XrTime time,const Mat4 &head) {
    Mat4 eye=film.update(FilmCamera::Stabilised,time,{},head,{},0,
        [](Vec3 &,float){return Vec3{};},[](Vec3,Vec3 target){return target;});
    const float vertical=.505f;
    const float half=std::atan(std::tan(vertical)*16.f/9.f);
    const XrFovf fov{-half,half,vertical,-vertical};
    const Mat4 localPV=projection(fov)*inverseRigid(eye);
    glActiveTexture(GL_TEXTURE0);
    if (!capture.bindCamera()) { capture.stop(); return; }
    glUseProgram(shaderProgram);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0,0,0,1);
    glClearDepthf(1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUniform1f(brightnessLocation,menuFade.brightness());
    fog.set({});
    lighting.set();
    if (sceneMenuOpen()) drawMenuWorld(fov,eye);
    drawMenuPanel(localPV);
    capture.frame(time,capture.videoWidth(),capture.videoHeight());
    glBindFramebuffer(GL_FRAMEBUFFER,0);
}

// Render the same simulation snapshot once per output interval after releasing
// both headset images. No extra input, physics, animation or audio updates.
void App::renderFilm(int64_t time, Mat4 head, float raceBlend, float brightness) {
    constexpr float scale = drivingRenderScale;
    const auto seat = playerPodView(podMotion,driveBody,seatedEye,seatLift,true);
    Mat4 base = Mat4::translation(position*scale)*Mat4::yaw(yaw);
    if (settings.fullImmersionView()) {
        base = immersivePodView(podMotion,seatedEye,seatLift);
        for (int i=12;i<=14;++i) base.m[i]*=scale;
    }
    base.m[13]+=settings.height;
    const Vec3 anchor = seat.position*scale;
    auto station = [&](Vec3 &right,float distance) {
        // Walk the actual branch in short spline increments for a view ahead.
        if (radarRoute && timedDriving) {
            auto cursor = vehicle->routeCursor();
            try {
                for (int i=0;i<128;++i) {
                    cursor.t+=.125f;
                    const auto sample=evaluateRoutePose(*radarRoute,cursor,0);
                    Vec3 point=gameToVR(sample.position)*scale;
                    if (length(point-anchor)>=distance) {
                        if(length(point-anchor)<distance+50.f) {
                            right=gameDirectionToVR(sample.right);
                            return point;
                        }
                        break;
                    }
                }
            } catch (const std::exception &) { /* fall back to the seat heading */ }
        }
        return anchor+Mat4::yaw(seat.yaw).point({0,0,-distance});
    };
    auto retract = [&](Vec3 origin, Vec3 target) {
        Vec3 delta=target-origin;
        float distance=length(delta);
        if (!collision || distance<.001f) return target;
        auto ray=delta*(1.f/distance);
        float allowed=distance;
        for (Vec3 offset : {Vec3{},Vec3{.3f,0,0},Vec3{-.3f,0,0},Vec3{0,.3f,0},Vec3{0,-.3f,0}}) {
            auto hit=collision->raycast((origin+offset)*(1.f/scale),ray,distance/scale,true);
            if (hit.hit) allowed=std::min(allowed,std::max(0.f,hit.distance*scale-.35f));
        }
        return origin+ray*allowed;
    };
    Mat4 camera=film.update(filmMode,time,base,head,anchor,seat.yaw,station,retract);
    Vec3 cam=camera.point({})*(1.f/scale);
    const auto worldCamera=vrToGame(cam);
    std::array<Mat4,2> exhaust{};
    std::array<std::array<Mat4,3>,2> beams{};
    for (unsigned i=0;i<2;++i) {
        if (plumePose.visible & (1u<<i))
            exhaust[i]=gameTransformToVR(enginePlumeMeshTransform(plumes[i],plumePose,i,worldCamera));
        if (binderPoses[i].visible) {
            auto transforms=energyBinderMeshTransforms(binder,binderPoses[i],worldCamera);
            for (unsigned j=0;j<3;++j) beams[i][j]=gameTransformToVR(transforms[j]);
        }
    }
    float half=film.halfAngle(filmMode);
    float vertical=std::atan(std::tan(half)*9.f/16.f);
    XrFovf fov{-half,half,vertical,-vertical};
    float farClip=courseEnvironment.farDistance*.01f;
    if (settings.fullSceneryEnabled()) {
        farClip=1500.f;
        for (const auto &mesh:meshes)
            if (!mesh.sky) farClip=std::max(farClip,length(mesh.center-cam)+mesh.radius+1.f);
    }
    const auto pv=projection(fov,farClip*scale)*inverseRigid(camera)*uniformScale(scale);
    glActiveTexture(GL_TEXTURE0);
    if (capture.bindCamera()) {
        glUseProgram(shaderProgram);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        const auto color=courseEnvironment.background*brightness;
        glClearColor(color.x,color.y,color.z,1);
        glClearDepthf(1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glUniform1f(brightnessLocation,brightness);
        fog.set(courseEnvironment.fog(),.01f*scale);
        lighting.set();
        drawRaceWorld(pv,camera,fov,scale,cam,raceBlend,beams,exhaust,
                      fieldRacing&&raceField ? size_t(raceField->localIndex()) : 0,brightness,true,true,true);
        const GLenum depth=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&depth);
        capture.frame(time,capture.videoWidth(),capture.videoHeight());
        glBindFramebuffer(GL_FRAMEBUFFER,0);
    } else capture.stop();
}
#endif
void App::frame() {
    XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
    XrFrameState state{XR_TYPE_FRAME_STATE};
    XR(xrWaitFrame(session, &wi, &state));
    XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
    XR(xrBeginFrame(session, &bi));
    applyPerformance();
    auto cpuStart = std::chrono::steady_clock::now();
    float dt = previousTime ? float(state.predictedDisplayTime - previousTime) * 1e-9f : 1.f / 90;
    previousTime = state.predictedDisplayTime;
    dt = std::clamp(dt, 0.f, .05f);
    if(loaded&&focused&&menu&&movieAudienceReady()&&!cinematic.busy())startIntroduction(false);
    if(cinematic.busy()){
#if RQ_VIDEO_CAPTURE
        capture.stop();
        updateCaptureHaptics();
#endif
        updateForces(state.predictedDisplayTime, false);
        movieFrame(state);
        return;
    }
    if(loaded&&focused&&menu&&!titleVisited&&!trackJob.valid()&&!stagingTrack&&!reloadTrack&&!pendingCareerSave&&!careerWrite.valid())openTitle(true);
    if (loaded && !menu && !menuFade.busy() && focused && state.shouldRender) {
        advanceRaceGeometry(dt);
    }
    updateLan(dt);
    input(dt, state.predictedDisplayTime);
    publishLanRace();
    if(quitRequested){quitRequested=false;ANativeActivity_finish(app->activity);}
    maybeLoad();
    if(loaded&&focused&&menu&&!titleVisited&&!trackJob.valid()&&!stagingTrack&&!reloadTrack&&!pendingCareerSave&&!careerWrite.valid())openTitle(true);
    updateNameKeyboard(dt);
    maybeLoadFrontend(focused&&state.shouldRender?dt:0);
    advanceCareerLaunch(focused&&state.shouldRender);
    advanceFreeLaunch(focused&&state.shouldRender);
    if(focused&&state.shouldRender)advanceMenuFade(dt);
#if RQ_VIDEO_CAPTURE
    const bool liveRace = loaded && driving && !menu && focused && state.shouldRender && userPresent;
    const bool liveMenu = menu && focused && state.shouldRender && userPresent &&
                          !titleSettings && !pauseSettings && !pcImportOpen() && !pauseRootOpen();
    const bool liveTake = menuTake ? liveMenu : liveRace;
    if (!liveTake && capture.active()) {
        capture.stop();
        lastPanel.clear();
    }
    if (liveTake && capture.armed && !menuFade.busy() && (!menuTake || sceneMenuOpen())) {
        film.reset();
        captureHaptics.begin();
        // Exclude synchronous encoder setup from the first recorded interval.
        filmReady = state.predictedDisplayTime + 150000000;
        if (captureConfig && app->activity->externalDataPath) {
            if (capture.start(display,captureConfig,app->activity->externalDataPath,audio ? audio->sampleRate() : 0,filmHigh))
                LOG("CAPTURE_START camera=%s height=%d",menuTake ? "Setup menus" : FilmCamera::names[filmMode],capture.videoHeight());
        }
        else {
            capture.armed = false;
            capture.saved = false;
            capture.report = "unavailable";
        }
    }
#endif
    if (loaded) {
        placeRaceScenery();
    }
    if (loaded && !menu && focused && state.shouldRender) {
        advanceRaceTextures(dt);
    }
    std::array<XrCompositionLayerProjectionView, 2> views = {
        XrCompositionLayerProjectionView{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
        XrCompositionLayerProjectionView{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space = local;
    layer.viewCount = 2;
    layer.views = views.data();
    bool submitted = false;
    bool audioUpdated = false;
    if (state.shouldRender) {
        std::array<XrView, 2> eyeViews = {XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW}};
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
        locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locate.displayTime = state.predictedDisplayTime;
        locate.space = local;
        XrViewState vs{XR_TYPE_VIEW_STATE};
        uint32_t n;
        XR(xrLocateViews(session, &locate, &vs, 2, &n, eyeViews.data()));
        if ((vs.viewStateFlags & (XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT)) ==
            (XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT)) {
            XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
            XR(xrLocateSpace(viewSpace, local, state.predictedDisplayTime, &head));
            if (trackingChangeTime && state.predictedDisplayTime >= trackingChangeTime) {
                trackingChangeTime = 0;
                if (gripAlignment.active) {
                    gripAlignment.cancel();
                    status = "Grip alignment cancelled by headset recenter. Select it again when ready.";
                    lastPanel.clear();
                }
                recenterDriving = driving;
                if (!driving) tiltSteering.forgetThrottleRest();
                placePanel = true;
                placeFront = true;comfortOriginReady=false;
            }
            constexpr XrSpaceLocationFlags validHead =
                XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if (gripAlignment.active) {
                if (!menu || !focused || !driving || !loaded || careerPage || recordsPage || menuPage != 1) {
                    gripAlignment.cancel();
                    status = "Grip alignment cancelled.";
                    lastPanel.clear();
                } else {
                    constexpr XrSpaceLocationFlags trackedPose = validHead |
                        XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
                    XrSpaceLocation hands[2] = {{XR_TYPE_SPACE_LOCATION}, {XR_TYPE_SPACE_LOCATION}};
                    bool tracked = (head.locationFlags & trackedPose) == trackedPose;
                    bool heldBoth = true;
                    for (unsigned hand = 0; hand < 2; ++hand) {
                        const bool valid = XR_SUCCEEDED(xrLocateSpace(steeringSpaces[hand], local,
                            state.predictedDisplayTime, &hands[hand])) &&
                            (hands[hand].locationFlags & trackedPose) == trackedPose;
                        const bool held = analog(grip, settings.mappedHand(hand)) > .6f;
                        tracked &= valid;
                        heldBoth &= held;
                        seatGripGuides[hand] = held && valid ? pose(hands[hand].pose)
                            : drivingTrackingOrigin * Mat4::translation({hand ? .18f : -.18f, -.28f, -.35f});
                    }
                    float offset = 0;
                    if (tracked && heldBoth && gripAlignment.captureNow(pose(head.pose), pose(hands[0].pose),
                            pose(hands[1].pose), tracked, heldBoth, offset)) {
                        settings.seatYawDegrees = offset;
                        settings.cockpitSeats[activePilot] = {};
                        recenterDriving = true;
                        recenterDriving = true;
                        saveSettings();
                        feedback();
                        status = "Player position aligned. Steering center is unchanged.";
                        LOG("SEAT_GRIP_ALIGNMENT offset_deg=%.3f", offset);
                        lastPanel.clear();
                    }
                }
            }
            if (recenterDriving && (head.locationFlags & validHead) == validHead) {
                drivingTrackingOrigin = cockpitTrackingOrigin(pose(head.pose), settings.seatYawDegrees,
                                                              settings.cockpitSeats[activePilot]);
                rivalDoppler.reset();
                // Behind a menu the hands are busy, so their setting says nothing.
                if (menu) tiltSteering.forgetThrottleRest();
                else tiltSteering.rebaseThrottles();
                recenterDriving = false;
                ++seatRecenterCount;
                lastAlignmentLogTime = 0;
                LOG("SEAT_RECENTER count=%u time=%lld origin=%.3f,%.3f,%.3f eye=%.3f,%.3f,%.3f yaw_deg=%.3f",
                    seatRecenterCount, (long long)state.predictedDisplayTime, head.pose.position.x,
                    head.pose.position.y, head.pose.position.z, seatedEye.x, seatedEye.y, seatedEye.z,
                    std::atan2(drivingTrackingOrigin.m[8], drivingTrackingOrigin.m[10]) * 57.2957795f);
            }
            const bool logAlignment =
                driving && (head.locationFlags & validHead) == validHead &&
                (!lastAlignmentLogTime || state.predictedDisplayTime - lastAlignmentLogTime >= 2000000000LL);
            if (logAlignment) {
                // Read-only diagnostics: separate live head movement, vehicle banking and
                // the base heading shared by the cockpit and camera. Do not auto-correct gaze.
                const Mat4 relative = inverseRigid(drivingTrackingOrigin) * pose(head.pose);
                const Mat4 body = Mat4::yaw(-yaw) * driveBody;
                const Mat4 viewedBody = inverseRigid(relative) * body;
                constexpr float degrees = 57.2957795f;
                LOG("VIEW_ALIGNMENT time=%lld center=%u menu=%d laps=%u progress=%.5f "
                    "pod_yaw_deg=%.3f base_error_deg=%.4f pod_pitch_deg=%.3f pod_roll_deg=%.3f "
                    "head_yaw_deg=%.3f head_pitch_deg=%.3f head_roll_deg=%.3f "
                    "view_body_yaw_deg=%.3f head_pos_m=%.3f,%.3f,%.3f steering=%.3f",
                    (long long)state.predictedDisplayTime, seatRecenterCount, int(menu),
                    vehicle ? vehicle->lapEvents : 0, vehicle ? vehicle->lapProgress : 0, yaw * degrees,
                    std::atan2(body.m[8], body.m[10]) * degrees,
                    std::asin(std::clamp(-body.m[9], -1.f, 1.f)) * degrees,
                    std::atan2(body.m[1], body.m[5]) * degrees,
                    std::atan2(relative.m[8], relative.m[10]) * degrees,
                    std::asin(std::clamp(-relative.m[9], -1.f, 1.f)) * degrees,
                    std::atan2(relative.m[1], relative.m[5]) * degrees,
                    std::atan2(viewedBody.m[8], viewedBody.m[10]) * degrees, relative.m[12], relative.m[13],
                    relative.m[14], steeringInput);
                lastAlignmentLogTime = state.predictedDisplayTime;
            }
            if (!frontendOpen()) selectionRecenterPending = false;
            constexpr auto trackedHead = validHead | XR_SPACE_LOCATION_POSITION_TRACKED_BIT |
                                         XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if (selectionRecenterPending && focused && (!userPresenceSupported || userPresent) &&
                (head.locationFlags & trackedHead) == trackedHead) {
                selectionRecenterPending = false;
                comfortOriginReady = false;
                placeFront = placePanel = true;
            }
            if (placePanel && (head.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                const auto tracked=pose(head.pose);
                panelPose = titleOpen()||profileMenuOpen()
                    ? horizonMenuPanelPose(tracked)
                    : tracked * Mat4::translation({0, 0, -2});
                placePanel = false;
            }
            if(sceneMenuOpen()&&placeFront&&(head.locationFlags&validHead)==validHead) {
                const auto tracked=pose(head.pose);
                const float heading=std::atan2(tracked.m[8],tracked.m[10]);
                if(!stationaryMenus||!comfortOriginReady)frontTrackingOrigin=Mat4::translation({tracked.m[12],tracked.m[13],tracked.m[14]})*Mat4::yaw(heading);
                placeFront=false;
                if(frontendOpen()&&!garageOpen()&&frontScene) {frontScene->camera.current=frontScene->cameras[36];frontScene->camera.focus(frontScene->cameras,menuPage==6?36:37);frontScene->transition=0;}
            }
            if((head.locationFlags&validHead)==validHead) {
                if(stageSpace && stationaryMenus && comfortRoom()) {
                    XrSpaceLocation floor{XR_TYPE_SPACE_LOCATION};
                    if(XR_SUCCEEDED(xrLocateSpace(stageSpace,local,state.predictedDisplayTime,&floor)) &&
                       (floor.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT))
                        menuFloorY=floor.pose.position.y;
                }
                placeComfortMenu(pose(head.pose));
            }
            if (menu) {
                double now = std::chrono::duration<double>(cpuStart.time_since_epoch()).count();
                if (now - lastPanelTime > .25) {
                    updatePanel();
                    lastPanelTime = now;
                }
            } else if (driving) {
                double now = std::chrono::duration<double>(cpuStart.time_since_epoch()).count();
                if (now - lastDashboardTime > .1) {
                    updateDashboard();
                    lastDashboardTime = now;
                }
            }
            // Sample once per frame so each emitter and both eyes use exactly
            // the same grip transform, even when tracking changes mid-frame.
            ControllerGrips grips{};
            if(gripModelsReady && settings.controllerModelsEnabled() && !(menu && menuPage==2)) {
                for(unsigned hand=0;hand<2;++hand) {
                    XrSpaceLocation grip{XR_TYPE_SPACE_LOCATION};
                    if(XR_SUCCEEDED(xrLocateSpace(steeringSpaces[hand],local,state.predictedDisplayTime,&grip)) &&
                       (grip.locationFlags & validHead)==validHead)
                        grips[hand]=pose(grip.pose);
                }
            }
            if(beamsReady())uploadMenuBeams(grips);
            glUseProgram(shaderProgram);
            if(loaded&&driving&&!menu)pollDashboard();
            if (loaded && driving && vehicle) {
                prepareRaceVisuals(dt,fieldRacing?size_t(raceField->localIndex()):0);
                if((head.locationFlags&validHead)==validHead){
                    auto relative=inverseRigid(drivingTrackingOrigin)*pose(head.pose);
                    relative.m[12]/=settings.world;relative.m[13]/=settings.world;relative.m[14]/=settings.world;
                    Mat4 camera;
                    if(settings.fullImmersionView()) {
                        camera=immersivePodView(podMotion,seatedEye,seatLift);
                        camera.m[12]*=drivingRenderScale;camera.m[13]*=drivingRenderScale;camera.m[14]*=drivingRenderScale;
                        camera=Mat4::translation({0,settings.height,0})*camera*relative;
                    } else camera=Mat4::translation(position*drivingRenderScale+Vec3{0,settings.height,0})*Mat4::yaw(yaw)*relative;
                    const float horizontal=std::max({-std::tan(eyeViews[0].fov.angleLeft),std::tan(eyeViews[0].fov.angleRight),-std::tan(eyeViews[1].fov.angleLeft),std::tan(eyeViews[1].fov.angleRight)});
                    const float vertical=std::max({-std::tan(eyeViews[0].fov.angleDown),std::tan(eyeViews[0].fov.angleUp),-std::tan(eyeViews[1].fov.angleDown),std::tan(eyeViews[1].fov.angleUp)});
                    updateWeather(dt,camera,drivingRenderScale,{horizontal,vertical});
                }
            }
            // Publish after final cockpit/engine presentation, using this
            // frame's located centre-head pose rather than locating it again.
            updateAudio(dt,(head.locationFlags&validHead)==validHead,state.predictedDisplayTime,&head);
            audioUpdated=true;
            std::array<std::array<Mat4, 3>, 2> binderTransforms;
            std::array<Mat4, 2> plumeTransforms;
            if (showRaceVehicles()) {
                if (driving && !menu)
                    updateEnergyBinderAnimation(binder, dt);
                for (unsigned m = 0; m < binderPart.meshes.size(); ++m)
                    binderPart.meshes[m].textureMirror = binder.geometry.meshes[m].textureMirror;
                const auto &left = eyeViews[0].pose.position;
                const auto &right = eyeViews[1].pose.position;
                const Vec3 midpoint{(left.x + right.x) * .5f, (left.y + right.y) * .5f,
                                    (left.z + right.z) * .5f};
                const auto relative =
                    inverseRigid(drivingTrackingOrigin).point(midpoint) * (1.f / settings.world);
                Mat4 cameraBase;
                if(driving && settings.fullImmersionView()) {
                    cameraBase=immersivePodView(podMotion,seatedEye,seatLift);
                    cameraBase.m[12]*=drivingRenderScale;cameraBase.m[13]*=drivingRenderScale;
                    cameraBase.m[14]*=drivingRenderScale;
                    cameraBase=Mat4::translation({0,settings.height,0})*cameraBase;
                } else cameraBase=Mat4::translation(position*drivingRenderScale+Vec3{0,settings.height,0})*Mat4::yaw(yaw);
                const auto camera=cameraBase.point(relative)*(1.f/drivingRenderScale);
                const auto worldCamera = vrToGame(camera);
                for (unsigned side = 0; side < 2; ++side)
                    if (plumePose.visible & (1u << side))
                        plumeTransforms[side] = gameTransformToVR(
                            enginePlumeMeshTransform(plumes[side], plumePose, side, worldCamera));
                for (unsigned beam = 0; beam < 2; ++beam)
                    if (binderPoses[beam].visible) {
                        const auto transforms =
                            energyBinderMeshTransforms(binder, binderPoses[beam], worldCamera);
                        for (unsigned m = 0; m < 3; ++m)
                            binderTransforms[beam][m] = gameTransformToVR(transforms[m]);
                    }
            }
            float sceneBrightness = (driving&&!sceneMenuOpen() ? recoveryView.brightness() : 1)*menuFade.brightness();
            glUniform1i(glGetUniformLocation(shaderProgram, "image"), 0);
            glActiveTexture(GL_TEXTURE0);
            glDisable(GL_CULL_FACE);
            lastVisibleFaces = 3;
            glDisable(GL_BLEND);
            updateControllerAimFrames(state.predictedDisplayTime);
            overlaySeen.nextFrame();
            gpuTimer.beginFrame();
            for (int i = 0; i < 2; i++) {
                Eye &e = eyes[i];
                uint32_t imageIndex;
                XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                XR(xrAcquireSwapchainImage(e.swap, &ai, &imageIndex));
                XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
                wait.timeout = XR_INFINITE_DURATION;
                XR(xrWaitSwapchainImage(e.swap, &wait));
                gpuTimer.beginEye(unsigned(i));
                int width = int(e.width * settings.scale), height = int(e.height * settings.scale);
                glBindFramebuffer(GL_FRAMEBUFFER, e.fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                       e.images[imageIndex].image, 0);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, e.depth,0);
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    throw std::runtime_error("Incomplete eye framebuffer");
                smoothColour=smoothDepth=0;
                smoothWorld=false;
                if (settings.raceAntialiasing && !sceneMenuOpen())
                    beginSmoothWorld(e.images[imageIndex].image,e.depth,e.width,e.height);
                glViewport(0, 0, width, height);
                glScissor(0, 0, width, height);
                glEnable(GL_SCISSOR_TEST);
                const auto atmosphere = driving ? courseEnvironment.fog() : CourseFog{};
                const auto clear = driving ? courseEnvironment.background : Vec3{.32f, .48f, .65f};
                glClearColor(clear.x * sceneBrightness, clear.y * sceneBrightness,
                             clear.z * sceneBrightness, 1);
                glUniform1f(brightnessLocation, sceneBrightness);
                glClearDepthf(1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glEnable(GL_DEPTH_TEST);
                Mat4 eye = pose(eyeViews[i].pose), scaledEye = eye;
                Mat4 localPV = projection(eyeViews[i].fov) * inverseRigid(eye);
                if (logAlignment) {
                    const Mat4 eyeFromHead = inverseRigid(pose(head.pose)) * eye;
                    LOG("VIEW_EYE time=%lld eye=%d head_yaw_difference_deg=%.4f offset_m=%.4f,%.4f,%.4f",
                        (long long)state.predictedDisplayTime, i,
                        std::atan2(eyeFromHead.m[8], eyeFromHead.m[10]) * 57.2957795f, eyeFromHead.m[12],
                        eyeFromHead.m[13], eyeFromHead.m[14]);
                }
                if (showRaceVehicles())
                    scaledEye = inverseRigid(drivingTrackingOrigin) * eye;
                scaledEye.m[12] /= settings.world;
                scaledEye.m[13] /= settings.world;
                scaledEye.m[14] /= settings.world;
                float sceneScale = showRaceVehicles() ? drivingRenderScale : 1.f;
                Mat4 camera;
                if (driving && settings.fullImmersionView()) {
                    camera=immersivePodView(podMotion,seatedEye,seatLift);
                    camera.m[12]*=sceneScale;camera.m[13]*=sceneScale;camera.m[14]*=sceneScale;
                    camera=Mat4::translation({0,settings.height,0})*camera*scaledEye;
                } else
                    camera = Mat4::translation(position * sceneScale + Vec3{0, settings.height, 0}) *
                             Mat4::yaw(yaw) * scaledEye;
                fog.set(atmosphere, .01f * sceneScale);
                float farClip = driving ? courseEnvironment.farDistance * .01f : 1500.f;
                if (driving && settings.fullSceneryEnabled()) {
                    farClip=1500.f;
                    for(const auto &mesh:meshes)
                        if(!mesh.sky)farClip=std::max(farClip,length(mesh.center-Vec3{camera.m[12],camera.m[13],camera.m[14]}*(1.f/sceneScale))+mesh.radius+1.f);
                }
                Mat4 pv = projection(eyeViews[i].fov, farClip * sceneScale) * inverseRigid(camera) *
                          uniformScale(sceneScale);
                Vec3 cam = Vec3{camera.m[12], camera.m[13], camera.m[14]} * (1.f / sceneScale);
                lighting.set();
                raceEye=sceneMenuOpen()?-1:i;
                if(sceneMenuOpen()) {
                    drawMenuWorld(eyeViews[i].fov,eye);
                } else {
                drawRaceWorld(pv,camera,eyeViews[i].fov,sceneScale,cam,raceBlend,binderTransforms,plumeTransforms,fieldRacing&&raceField?size_t(raceField->localIndex()):0,sceneBrightness);
                drawRaceHud(localPV);
                drawRaceCountdown(localPV);
                }
#if RQ_VIDEO_CAPTURE
                // Capture the real right eye before drawing hands and controller annotations.
                if (i == 1 && !menuTake && filmMode == FilmCamera::Eye && state.predictedDisplayTime>=filmReady && capture.active()) {
                    resolveEye();
                    capture.frame(state.predictedDisplayTime,width,height);
                }
#endif
                glUniform1f(brightnessLocation, menuFade.brightness());
                if (gripAlignment.active) {
                    glDisable(GL_DEPTH_TEST);
                    for (const auto &guide : seatGripGuides)
                        draw(seatGripMesh, white, localPV * guide);
                }
                // Draw controllers, lasers and panels with four samples per pixel. The world
                // and its depth carry over: an antialiased race still has its own depth
                // buffer, and sun effects have already read their copy.
                if (menu || (settings.raceAntialiasing && (grips[0] || grips[1])))
                    smoothEye(e.images[imageIndex].image,e.depth);
                for (int hand = 0; hand < 2; hand++) {
                    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
                    if (XR_SUCCEEDED(
                            xrLocateSpace(handSpaces[hand], local, state.predictedDisplayTime, &loc)) &&
                        (loc.locationFlags &
                         (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) ==
                            (XR_SPACE_LOCATION_POSITION_VALID_BIT |
                             XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                        if (logAlignment && i == 0) {
                            const Mat4 relative = inverseRigid(drivingTrackingOrigin) * pose(loc.pose);
                            const Mat4 fromHead = inverseRigid(pose(head.pose)) * pose(loc.pose);
                            LOG("VIEW_HAND time=%lld hand=%d aim_yaw_from_seat_deg=%.3f "
                                "aim_yaw_from_head_deg=%.3f aim_pitch_deg=%.3f seat_pos_m=%.3f,%.3f,%.3f "
                                "flags=%llu",
                                (long long)state.predictedDisplayTime, hand,
                                std::atan2(relative.m[8], relative.m[10]) * 57.2957795f,
                                std::atan2(fromHead.m[8], fromHead.m[10]) * 57.2957795f,
                                std::asin(std::clamp(-relative.m[9], -1.f, 1.f)) * 57.2957795f,
                                relative.m[12], relative.m[13], relative.m[14],
                                (unsigned long long)loc.locationFlags);
                            XrSpaceLocation gripLocation{XR_TYPE_SPACE_LOCATION};
                            if (XR_SUCCEEDED(xrLocateSpace(steeringSpaces[hand], local,
                                                           state.predictedDisplayTime, &gripLocation)) &&
                                (gripLocation.locationFlags & validHead) == validHead) {
                                const Mat4 gripRelative =
                                    inverseRigid(drivingTrackingOrigin) * pose(gripLocation.pose);
                                LOG("VIEW_GRIP time=%lld hand=%d yaw_from_seat_deg=%.3f pitch_deg=%.3f",
                                    (long long)state.predictedDisplayTime, hand,
                                    std::atan2(gripRelative.m[8], gripRelative.m[10]) * 57.2957795f,
                                    std::asin(std::clamp(-gripRelative.m[9], -1.f, 1.f)) * 57.2957795f);
                            }
                        }
                    }
                    if (!menu && grips[hand])
                        drawTouchController(unsigned(hand),localPV,*grips[hand],driving);
                }
                if (menu) {
                    drawMenuPanel(localPV,grips);
                    if (menuPage == 2) {
                        const double seconds = double(state.predictedDisplayTime) * 1e-9;
                        const float phase = controllerDemoPhase(seconds);
                        const unsigned step = unsigned(state.predictedDisplayTime / 1500000000LL);
                        const auto guide = controllerGuide(settings.steeringMode, phase, step, settings.leftHanded);
                        for (unsigned hand = 0; hand < 2; ++hand) {
                            const int highlight = guide.highlightedHand == hand
                                ? int(guide.highlightedButton) : -1;
                            // Demonstrations are authored with their pointer level.
                            // Use the runtime's actual aim/grip relation for this controller.
                            const auto controller=panelPose*guide.poses[hand]*inverseRigid(controllerAimInGrip[hand]);
                            drawTouchController(hand,localPV,controller,true,1.8f,highlight);
                        }
                    }
                }
                raceEye=-1;
                // Colour-only OpenXR submission has no further use for eye depth.
                const GLenum unusedDepth=GL_DEPTH_ATTACHMENT;glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&unusedDepth);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                gpuTimer.endEye();
                glFlush();
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                XR(xrReleaseSwapchainImage(e.swap, &release));
                views[i].pose = eyeViews[i].pose;
                views[i].fov = eyeViews[i].fov;
                views[i].subImage.swapchain = e.swap;
                views[i].subImage.imageRect = {{0, 0}, {width, height}};
            }
#if RQ_VIDEO_CAPTURE
            if (menuTake && state.predictedDisplayTime>=filmReady && capture.due(state.predictedDisplayTime)) {
                if ((head.locationFlags&validHead)==validHead)
                    recordMenu(state.predictedDisplayTime,pose(head.pose));
            } else if (!menuTake && filmMode!=FilmCamera::Eye && vehicle && state.predictedDisplayTime>=filmReady && capture.due(state.predictedDisplayTime)) {
                Mat4 relative = (head.locationFlags&validHead)==validHead ?
                    inverseRigid(drivingTrackingOrigin)*pose(head.pose) : Mat4{};
                for(int j=12;j<=14;++j) relative.m[j]/=settings.world;
                renderFilm(state.predictedDisplayTime,relative,raceBlend,sceneBrightness);
            }
#endif
            gpuTimer.endFrame();
            submitted = true;
        }
    }
    updateForces(state.predictedDisplayTime);
#if RQ_VIDEO_CAPTURE
    updateCaptureHaptics();
#endif
    if(!audioUpdated)updateAudio(dt,false,state.predictedDisplayTime);
    XrCompositionLayerBaseHeader *layers[] = {reinterpret_cast<XrCompositionLayerBaseHeader *>(&layer)};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = state.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount = submitted ? 1 : 0;
    end.layers = submitted ? layers : nullptr;
    XR(xrEndFrame(session, &end));
    if (submitted) {
        cpuTotal +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpuStart).count();
        frameCount++;
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - metricsStart).count();
    if (elapsed >= 2) {
        gpuTimer.poll();
        gpuTiming = gpuTimer.take();
        if (gpuTimer.available())
            LOG("GPU_STATS samples=%u mean_ms=%.3f p95_ms=%.3f max_ms=%.3f skipped=%u disjoint=%u scale=%.2f "
                "refresh=%.1f",
                gpuTiming.samples, gpuTiming.averageMs(), gpuTiming.p95Ms, gpuTiming.maximumMs,
                gpuTiming.skipped, gpuTiming.disjoint, settings.scale, activeRate);
        measuredFPS = float(frameCount / elapsed);
        cpuMs = frameCount ? float(cpuTotal / frameCount) : 0;
        const bool performanceRace=loaded&&!menu&&focused&&driving&&fieldRacing&&timedDriving&&vehicle&&
            (vehicle->race().clock.flags&15u)==1;
        if(performanceRace) {
            ++performanceWindows;
            performanceMinimumFPS=performanceWindows==1?measuredFPS:std::min(performanceMinimumFPS,measuredFPS);
            const bool belowFps=activeRate<119.f||measuredFPS<118.8f;
            const bool overGpu=gpuTiming.samples&&gpuTiming.p95Ms>1000.f/120.f;
            if(belowFps||overGpu) {
                ++performanceMisses;
                unsigned sparks=0,smoke=0;
                for(const auto &slot:scrapeVisible)for(bool shown:slot)sparks+=shown;
                for(const auto &slot:smokeParticles)for(const auto &particle:slot)smoke+=particle.visible;
                LOG("PERF_ALERT fps=%.1f refresh=%.1f gpu_p95_ms=%.3f cpu_ms=%.2f sparks=%u smoke=%u hd=%d level=%d "
                    "target_fps=120 enh=%d shadow=%d scenery=%d rival_anim=%d rival_detail=%d race_view=%d",
                    measuredFPS,activeRate,gpuTiming.p95Ms,cpuMs,sparks,smoke,settings.hdTextures,performanceLevel,int(settings.enhancements),
                    int(settings.dynamicShadowsEnabled()),int(settings.fullSceneryEnabled()),
                    int(settings.animatedRivalsEnabled()),int(settings.fullRivalDetailEnabled()),settings.raceView);
            }
        }
        LOG("FRAME_STATS fps=%.1f cpu_work_ms=%.2f refresh=%.1f loaded=%d menu=%d focused=%d driving=%d "
            "speed=%.1f steering_mode=%d steering=%.3f wall_events=%u crashed=%d damage_events=%u "
            "damage=%.3f route_valid=%d route_progress=%.5f route_rebinds=%u route_failures=%u "
            "recoveries=%u recovering=%d exploding=%d laps=%u timed=%d race_state=%u race_time=%.3f field=%d "
            "rank=%d pod_contacts=%u model=%u pilot=%u mirror=%d enh=%d shadow=%d scenery=%d "
            "rival_anim=%d rival_detail=%d race_view=%d perf_windows=%u perf_misses=%u perf_min=%.1f",
            measuredFPS, cpuMs, activeRate, int(loaded), int(menu), int(focused), int(driving),
            vehicle ? vehicle->speed : 0, settings.steeringMode, steeringInput,
            vehicle ? vehicle->wallEvents : 0, int(vehicle && vehicle->crashed),
            vehicle ? vehicle->damageEvents : 0, vehicle ? vehicle->damageState().totalDamage : 0,
            int(vehicle && vehicle->routeValid), vehicle ? vehicle->lapProgress : 0,
            vehicle ? vehicle->routeRebindings : 0, vehicle ? vehicle->routeFailures : 0,
            vehicle ? vehicle->recoveryEvents : 0, int(vehicle && vehicle->recovering()),
            int(vehicle && vehicle->exploding()), vehicle ? vehicle->lapEvents : 0, int(timedDriving),
            vehicle ? vehicle->race().clock.flags & 15u : 0u, vehicle ? vehicle->race().score.totalTime : 0,
            int(fieldRacing),
            fieldRacing && raceField ? raceField->results()[raceField->localIndex()].rank : -1,
            vehicle ? vehicle->podContactEvents : 0, trackCatalog[trackIndex].model,
            unsigned(settings.pilot), int(mirrored),int(settings.enhancements),
            int(settings.dynamicShadowsEnabled()),int(settings.fullSceneryEnabled()),
            int(settings.animatedRivalsEnabled()),int(settings.fullRivalDetailEnabled()),settings.raceView,
            performanceWindows,performanceMisses,performanceMinimumFPS);
        frameCount = 0;
        if (audio)
            LOG("AUDIO_METRICS callbacks=%u underruns=%d dropped=%u error=%d", audio->callbackCount(),
                audio->underruns(), audio->droppedFrames(), audio->lastError());
        cpuTotal = 0;
        metricsStart = std::chrono::steady_clock::now();
    }
}
