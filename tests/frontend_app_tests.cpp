// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../native/quest_main.cpp"
#include <iostream>
#include <thread>
#include <sys/stat.h>
struct FrontendAppTest {
    static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
    static void introView(const std::string &exe,const std::string &assets,const std::string &output) {
        ANativeActivity activity{};activity.internalDataPath=output.c_str();android_app host{};host.activity=&activity;
        App a(&host);a.initGL();a.menu=a.loaded=a.focused=true;a.menuPage=6;
        a.gameRevision="intro-view-test";a.careerLoadRevision=1;
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        a.frontScene=std::make_unique<FrontendCourseScene>(loadFrontendCourseScene(assets,exe));
        a.frontReady=true;a.frontRacerReady=true;a.placeFront=false;
        const auto origin=Mat4::translation({.2f,1.65f,-.1f})*Mat4::yaw(.3f);
        a.menuFloorY=0;a.placeComfortMenu(origin);
        const auto anchor=a.frontTrackingOrigin;
        const auto menuView=a.menuCamera(a.frontScene->camera.current,1,comfortHologramView(a.frontScene->cameras[36]));
        a.vehicleIntroRequest=App::VehicleIntroRequest{a.careerSelection.slot,a.careerLoadRevision,a.cantinaPilotMask(),a.gameRevision,a.careerSelection.profileId,a.careerSelection.tournament};
        a.vehicleIntroActive=true;
        a.vehicleIntroScene=std::make_unique<FrontendVehicleIntroScene>(loadFrontendVehicleIntro(assets,exe,true,0x22e01));
        a.vehicleIntroRevision=a.gameRevision;a.vehicleIntroReady=true;
        auto &scene=*a.vehicleIntroScene;
        for(unsigned part=0;part<15;++part)while(a.vehicleIntroParts[part].uploadNext(scene.part(part))){};
        const auto entry=comfortVehicleIntroView(scene.cantina.cameras[36]);
        const auto view=a.menuCamera(scene.viewCamera,vehicleIntroComfortViewKey,entry);
        auto forward=menuView.target-menuView.eye;forward.z=0;forward=normalize(forward);
        const Vec3 left{-forward.y,forward.x,0};const auto shift=view.eye-menuView.eye;
        require(std::abs(dot(shift,forward)+200)<.01f&&std::abs(dot(shift,left)-180)<.01f,"Intro is not back and left of menus");
        require(view.target.x==menuView.target.x&&view.target.y==menuView.target.y&&view.eye.z==menuView.eye.z,"Intro lost hologram aim or floor height");
        for(unsigned frame=0;frame<600;++frame) {
            scene.advance(1.f/90);a.placeComfortMenu(origin*Mat4::translation({.1f,0,0}));
            const auto fixed=a.menuCamera(scene.viewCamera,vehicleIntroComfortViewKey,entry);
            require(length(fixed.eye-view.eye)==0&&length(fixed.target-view.target)==0,"Intro viewpoint drifted or menu placement overwrote it");
            require(std::equal(anchor.m,anchor.m+16,a.frontTrackingOrigin.m),"Intro reset physical tracking");
        }
        GLuint fbo,colour,depth;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,768,768,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
        glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,768,768);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Intro framebuffer incomplete");
        glViewport(0,0,768,768);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glActiveTexture(GL_TEXTURE0);
        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        a.drawVehicleIntroScene(scene,a.vehicleIntroParts,projection({-.65f,.65f,.65f,-.65f},500),origin);
        std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        std::ofstream image(output+"/intro-bar-view.ppm",std::ios::binary);image<<"P6\n768 768\n255\n";
        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)image.write((char*)&pixels[(y*768+x)*4],3);
        image.close();require(glGetError()==GL_NO_ERROR,"Intro render failed");
        for(bool skip:{true,false}) {
            if(!skip) {
                a.vehicleIntroActive=true;a.vehicleIntroRequest=App::VehicleIntroRequest{a.careerSelection.slot,a.careerLoadRevision,a.cantinaPilotMask(),a.gameRevision,a.careerSelection.profileId,a.careerSelection.tournament};
                a.menuFade={};a.menuComfortView.valid=false;
                a.menuCamera(view,vehicleIntroComfortViewKey,entry);
                a.vehicleIntroScene=std::make_unique<FrontendVehicleIntroScene>(loadFrontendVehicleIntro(assets,exe,true,0x22e01));
                while(!a.vehicleIntroScene->timeline.done)a.vehicleIntroScene->advance(1.f/90);
            }
            a.skipVehicleIntro();require(a.vehicleIntroOpen()&&a.menuFade.busy(),"Intro teleported before fade");
            for(unsigned i=0;i<300&&a.vehicleIntroOpen();++i)a.advanceMenuFade(1.f/90);
            require(!a.vehicleIntroOpen()&&a.menuFade.brightness()==0,"Intro handoff was not at black");
            a.placeComfortMenu(origin);
            const auto restored=a.menuCamera(a.frontScene->camera.current,1,comfortHologramView(a.frontScene->cameras[36]));
            require(length(restored.eye-menuView.eye)==0&&length(restored.target-menuView.target)==0,"Menu viewpoint was not restored");
            require(std::equal(anchor.m,anchor.m+16,a.frontTrackingOrigin.m),"Teleport reset physical head tracking");
        }
        std::cout<<"PASS cinematic intro back/left, tower facing, fixed floor/head tracking, GLES capture, completion/skip teleport at black and unchanged menu location\n";
    }
    static void courseNavigation(const std::string &exe,const std::string &assets) {
        App a(nullptr);
        a.menu=true;a.loaded=true;a.menuPage=5;a.selected=35;
        a.careerRules=readCareerRules(exe);
        a.frontScene=std::make_unique<FrontendCourseScene>();
        for(unsigned i=0;i<a.frontScene->courses.size();++i)a.frontScene->courses[i].originalIndex=a.recordCourse(i);
        a.frontReady=true;a.renderedPanelContext=a.panelContext();
        const auto art=loadFrontendCourseInfoArtwork(assets,exe);
        const auto fonts=readFrontendFonts(exe);
        for(unsigned circuit=0;circuit<4;++circuit) {
            a.frontCourse=a.careerCourseCatalog(circuit,0);
            const auto state=a.courseSelectionSnapshot();
            const auto panel=renderFrontendCourseSelection(fonts,art,nullptr,state,35);
            a.courseOptionsPanelReady=true;a.courseOptionsHitRects=panel.hitRects;
            auto press=[&](int row) {
                const auto &r=panel.hitRects.at(row);
                const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                require(a.pointerOption(hit)==row&&a.selectPointerOption(row),"Course pointer missed artwork");
                a.change(1);
            };
            for(unsigned i=0;i<state.count;++i) {
                press(6+i);require(a.frontCourse==a.careerCourseCatalog(circuit,i),"Tile selected wrong race");
                a.change(1,false);require(a.frontCourse==a.careerCourseCatalog(circuit,(i+1)%state.count),"Right skipped tile");
                a.change(-1,false);require(a.frontCourse==a.careerCourseCatalog(circuit,i),"Left skipped tile");
            }
            press(5);require(a.courseSelectionSnapshot().circuit==(circuit+1)%4,"Down missed league");
            press(4);require(a.courseSelectionSnapshot().circuit==circuit,"Up missed league");
        }
        std::cout<<"PASS pointer tiles, horizontal course order and league arrows on all four circuits\n";
    }
    static void cantinaVisitors(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        auto &scene=*a.frontScene;const auto savedCamera=scene.camera;const auto savedSelection=a.careerSelection;
        const auto savedSave=a.careerSave;const auto anchor=a.panelPose;const auto room=a.frontParts[0].meshes[0].vao;
        auto savedActors=std::move(static_cast<FrontendCantinaActors&>(scene));std::array<GpuPart,4> savedGpu;
        for(unsigned i=0;i<4;++i)std::swap(savedGpu[i],a.frontParts[36+i]);
        a.careerSave=CareerSave::fresh(readCareerRules(exe));
        auto queue=[&](uint32_t mask,unsigned slot) {
            auto p=a.careerSave->profile(slot);p.pilots=mask;a.careerSave->setProfile(p);a.careerSelection.slot=uint8_t(slot);
            a.frontCantinaJobRevision=a.gameRevision;a.frontCantinaJobMask=mask;a.frontCantinaJobSlot=slot;
            a.frontCantinaReady=false;
            a.frontCantinaJob=std::async(std::launch::async,[&,mask,slot]{return loadFrontendCantinaActors(assets,exe,mask,slot);});
        };
        auto settle=[&] {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned polls=0;
            do {
                a.maybeLoadCantinaActors();++polls;
                if(a.frontCantinaStaging) {
                    require(!scene.actorsPresented,"Unstaged cantina actors advanced");
                    const auto seed=scene.visitingPilots[0]->random.state;scene.advanceCantinaActors(1.f/120);
                    require(scene.visitingPilots[0]->random.state==seed,"Staged cantina consumed idle RNG");
                }
                require(std::chrono::steady_clock::now()<deadline,"Cantina actor update timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(a.frontCantinaJob.valid()||a.frontCantinaStaging||!a.frontCantinaReady);
            require(polls>0&&a.cantinaActorsMatch()&&scene.actorsPresented,"Cantina actors published for wrong profile");
            require(a.frontParts[0].meshes[0].vao==room&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Actor refresh rebuilt room or moved panel");
            require(length(scene.camera.current.eye-savedCamera.current.eye)==0&&length(scene.camera.current.target-savedCamera.current.target)==0,"Actor refresh moved camera");
            for(unsigned i=0;i<4;++i)require(a.frontParts[36+i].meshes.size()==scene.actorPart(i).meshes.size(),"Actor staging declared ready early");
        };
        queue(0x780000,0);settle();require(scene.visitingPilots[0]&&scene.visitingPilots[1],"Locked visitor was not loaded");
        for(unsigned i=0;i<2;++i) {
            auto &p=*scene.visitingPilots[i];require(p.slot==56+i&&p.state.state==17&&p.state.lastIdle==0&&p.actor.cancelAnimatedYaw,"Cantina visitor entered player walk-in state");
            const auto seed=p.random.state;const auto clock=p.model.transformAnimations.front().clock.time;
            scene.advanceCantinaActors(0);require(p.random.state==seed&&p.model.transformAnimations.front().clock.time==clock,"Paused visitor advanced");
        }
        std::array<bool,2> gestures{};
        for(unsigned frame=0;frame<1800;++frame) {
            scene.advanceCantinaActors(1.f/120);
            for(unsigned i=0;i<2;++i){const auto &p=*scene.visitingPilots[i];gestures[i]=gestures[i]||p.state.state==18;for(const auto &m:p.actor.meshTransforms)for(float v:m.m)require(std::isfinite(v),"Invalid visitor joint transform");}
        }
        require(gestures[0]&&gestures[1],"Visitor idle sequence never played a gesture");
        for(unsigned actor=0;actor<2;++actor)for(unsigned eye=0;eye<2;++eye) {
            const auto point=scene.visitingPilots[actor]->state.position;
            const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
            auto capture=[&]{glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontend(proj,tracked);std::vector<unsigned char> p(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,p.data());return p;};
            std::vector<unsigned char> shown;unsigned changed=0;
            for(unsigned angle=0;angle<12&&changed<=100;++angle) {
                const float turn=float(angle)*3.14159265f/6;scene.camera.current={point+Vec3{float(std::sin(turn))*180,float(std::cos(turn))*180,100},point+Vec3{0,0,40}};
                shown=capture();require(capture()==shown,"Visitor draw advanced animation");std::vector<GpuMesh> hidden;hidden.swap(a.frontParts[38+actor].meshes);
                const auto absent=capture();hidden.swap(a.frontParts[38+actor].meshes);changed=0;for(unsigned i=0;i<shown.size();++i)changed+=shown[i]!=absent[i];
            }
            require(changed>100,"Cantina visitor invisible through inspection orbit");
            std::ofstream out(output+"/cantina-visitors-"+std::to_string(actor)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&shown[(y*768+x)*4],3);
        }
        scene.camera=savedCamera;
        for(unsigned kind=0;kind<3;++kind) {
            std::promise<FrontendCantinaActors> stale;a.frontCantinaJob=stale.get_future();a.frontCantinaJobRevision=kind==2?"obsolete":a.gameRevision;
            auto result=loadFrontendCantinaActors(assets,exe,kind==0?0x22e01:0x780000,kind==1?1:0);stale.set_value(std::move(result));
            const auto pilot=scene.visitorSelection.standingPilot;a.maybeLoadCantinaActors();
            require(a.frontCantinaReady&&scene.visitorSelection.standingPilot==pilot&&scene.pilotMask==0x780000&&scene.profileSlot==0,"Obsolete actors replaced matching profile");
            std::promise<FrontendCantinaActors> failure;a.frontCantinaJob=failure.get_future();a.frontCantinaJobMask=kind==0?0x22e01:0x780000;a.frontCantinaJobSlot=kind==1?1:0;
            failure.set_exception(std::make_exception_ptr(std::runtime_error("obsolete visitors")));a.maybeLoadCantinaActors();require(a.frontCantinaReady,"Obsolete visitor failure hid current actors");
        }
        queue(0x22e01,1);settle();require(scene.visitingPilots[0]&&!scene.visitingPilots[1]&&a.frontParts[39].meshes.empty(),"State-zero droid placeholder became visible");
        for(unsigned i=0;i<4;++i){a.frontParts[36+i].clear();std::swap(a.frontParts[36+i],savedGpu[i]);}
        static_cast<FrontendCantinaActors&>(scene)=std::move(savedActors);a.careerSave=savedSave;a.careerSelection=savedSelection;
        a.frontCantinaReady=true;a.frontCantinaStaging=false;scene.camera=savedCamera;
        std::cout<<"PASS live cantina visitors: two pilots/gestures/stereo, hidden placeholder, profile/mask refresh, paused staging, stable room/camera/panel and obsolete success/failure guards\n";
    }
    static void finishFlow(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        require(!a.finishAssets&&!a.finishJob.valid()&&!a.pendingCareerSave,"Finish fixture requires idle assets/save");
        const auto page=a.menuPage,selection=a.selected,context=a.renderedPanelContext,course=a.frontCourse;const auto anchor=a.panelPose;
        const bool frontPlacement=a.placeFront,hubEntered=a.frontHubEntered;const float fanfare=a.resultsFanfare;
        const bool menu=a.menu,loaded=a.loaded,career=a.careerPage,active=a.careerActive,focus=a.focused,place=a.placePanel,timed=a.timedDriving,field=a.fieldRacing;
        auto *vehicle=a.vehicle;const auto save=a.careerSave;const auto rules=a.careerRules;const auto revision=a.activeGameRevision;
        const auto previousSnapshot=a.finishSnapshot;const auto oldUnlock=a.resultsUnlockedPilot;
        PracticeVehicle testVehicle(readPodStats(exe,0),readPodVisualOffsets(exe,0));a.vehicle=&testVehicle;
        auto &race=const_cast<TimedRace&>(testVehicle.race());race.score.flags=2;race.score.completedLaps=3;race.score.totalTime=90;race.score.lapTimes={31,29,30,0,0};race.bestLap=29;
        a.menu=a.loaded=a.raceResults=a.focused=a.timedDriving=true;a.careerPage=a.careerActive=a.fieldRacing=a.resultsStandings=false;
        a.menuPage=0;a.menuFade={};a.pendingMenuAction.reset();a.resultsUnlockedPilot=-1;
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        const auto defaultRace=race;
        for(int laps=1;laps<=5;++laps) {
            race.lapCount=laps;race.score.completedLaps=laps;race.score.lapTimes.fill(30);race.score.totalTime=30.f*laps;
            a.captureFinishStatistics(1);require(a.finishSnapshot&&a.finishSnapshot->lapCount==unsigned(laps)&&a.finishSnapshot->total==30.f*laps,"Finish snapshot retained fixed three-lap assumption");
        }
        race=defaultRace;
        const auto fresh=*a.careerSave;RaceScore prior;prior.flags=2;prior.completedLaps=3;prior.totalTime=85;prior.lapTimes={28,27,30,0,0};
        a.careerSave->recordRace(a.recordCourse(a.trackIndex),a.activeMirrored,prior,3,"PREVIOUS",0);a.captureFinishStatistics(1);
        require(a.finishSnapshot&&a.finishSnapshot->bestLap==27&&a.finishSnapshot->bestTotal==85,"Finish highlights ignored saved best times");a.careerSave=fresh;
        a.captureFinishStatistics(1);require(a.finishSnapshot&&a.finishSnapshot->total==90&&a.finishSnapshot->place==1&&a.finishSnapshot->racers==1,"App did not capture immutable finished statistics");
        const auto snapshot=*a.finishSnapshot;race.score.totalTime=999;race.score.lapTimes.fill(333);
        a.finishRevision=a.gameRevision;a.finishJobSerial=a.resultsSerial;
        a.finishJob=std::async(std::launch::async,[&,snapshot] {
            App::FinishAssets ready;ready.snapshot=snapshot;ready.bestTotal=snapshot.bestTotal;ready.labels=readFrontendFinishLabels(exe);
            ready.commands=frontendFinishStatistics(ready.labels,snapshot.laps,snapshot.lapCount,snapshot.total,snapshot.bestLap,ready.bestTotal,snapshot.place,snapshot.racers,0,false,ready.random);
            ready.panel=renderFrontendFinish(readFrontendFonts(exe),assets+"/out_spriteblock.bin",ready.commands);return ready;
        });
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned polls=0;
        a.placePanel=true;
        while(!a.finishReady) {
            const auto uploaded=a.finishUpload;a.maybeLoadFrontend(1.f/120);++polls;
            require(a.finishError.empty()&&a.finishUpload<=uploaded+1&&a.finishElapsed==0,"Finish loader lost staging bound or advanced before reveal");
            require(std::chrono::steady_clock::now()<deadline,"Live finish loading timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(polls>=15&&a.finishTextTextures.size()==11&&a.finishAssets->snapshot.total==90&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Finish snapshot, staged layers or menu anchor changed");
        a.placePanel=false;a.updatePanel();require(a.finishViewReady()&&a.panelHitRegions.empty()&&a.renderedPanelContext==a.panelContext(),"Ready original finish display retained utility controls");
        a.focused=false;a.maybeLoadFrontend(.2f);a.focused=true;a.maybeLoadFrontend(0);a.placePanel=true;a.maybeLoadFrontend(.2f);a.placePanel=false;
        require(a.finishElapsed==0,"Hidden/nonrendered/origin-pending finish animation advanced");
        const auto firstRandom=a.finishAssets->random.state;a.maybeLoadFrontend(.1f);require(a.finishElapsed>0&&a.finishAssets->random.state!=firstRandom,"Visible original finish colours did not animate");
        a.backMenu();require(!a.raceResults&&a.menu,"Finish could not open settings");const auto elapsed=a.finishElapsed;a.maybeLoadFinish(.2f);
        require(a.finishElapsed==elapsed,"Finish animation advanced behind settings");a.backMenu();require(a.finishOpen()&&a.finishReady,"Settings return rebaked or lost finish display");
        a.panelPose=Mat4::translation({0,1.5f,-1.75f});
        for(unsigned eye=0;eye<2;++eye) {
            const auto tracked=Mat4::translation({eye?.032f:-.032f,1.5f,0});const auto pv=projection({-.55f,.55f,.55f,-.55f},500)*inverseRigid(tracked);
            glClearColor(.055f,.07f,.09f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.fog.set({});a.lighting.set();a.drawMenuPanel(pv);
            std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            std::ofstream out(output+"/finish-live-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
        }
        for(unsigned i=0;i<110;++i)a.maybeLoadFrontend(.2f);
        require(a.finishOpen()&&!a.pendingResultsAction&&!a.menuFade.busy(),"Finish display added an automatic confirmation timeout");
        std::promise<void> saving;a.careerWrite=saving.get_future();a.pendingCareerSave=*a.careerSave;a.activateResults();
        require(!a.pendingResultsAction&&!a.finishConfirmActive,"Finish confirmed before its save completed");saving.set_value();a.careerWrite.get();
        require(a.panelText().find("retry saving")!=std::string::npos,"Finish save failure has no recovery guidance");a.pendingCareerSave.reset();
        for(unsigned hz:{72u,90u,120u}) {
            a.menuFade={};a.raceResults=true;a.resultsStandings=false;a.activateResults();require(a.pendingResultsAction==1&&a.finishConfirmActive,"Finish confirmation was not armed");
            unsigned frames=0;while(a.finishOpen()&&frames<hz){a.advanceMenuFade(1.f/hz);++frames;}
            require(a.standingsOpen()&&frames>=hz/2+1&&frames<=hz/2+4&&a.menuFade.phase==FrontendSceneFade::Phase::Loading,"Finish did not use half-second confirmation before standings");
        }
        {
            std::ifstream fade(assets+"/postrace-fade-oracle.txt");float clock;unsigned alpha,cases=0;
            while(fade>>clock>>alpha) {
                a.menuFade={};a.raceResults=true;a.resultsStandings=false;a.pendingResultsAction=1;a.pendingResultsSerial=a.resultsSerial;
                a.finishConfirmActive=a.finishConfirmFirst=true;a.finishConfirmRemaining=clock;a.menuFade.begin();a.advanceMenuFade(0);
                require(a.menuFade.ramp.drawnAlpha==alpha,"Original finish-confirmation black fade differs");++cases;
            }
            require(cases==9,"Missing original confirmation fade samples");a.finishConfirmActive=a.finishConfirmFirst=false;
        }
        a.menuFade={};a.raceResults=true;a.resultsStandings=false;a.finishError="fixture";a.activateResults();
        require(a.finishError.empty()&&!a.finishAssets&&!a.finishReady,"Failed finish assets could not retry");
        a.activeGameRevision="changed";a.maybeLoadFinish(0);require(!a.finishError.empty(),"Finish accepted game files from a different race revision");a.activeGameRevision=revision;
        a.backMenu();require(!a.raceResults,"Failed finish display trapped settings access");a.clearFinishAssets();
        for(bool failure:{false,true}) {
            std::promise<App::FinishAssets> obsolete;a.finishJob=obsolete.get_future();a.finishJobSerial=a.resultsSerial;a.finishRevision=a.gameRevision;++a.resultsSerial;
            if(failure)obsolete.set_exception(std::make_exception_ptr(std::runtime_error("obsolete")));else obsolete.set_value(App::FinishAssets{});
            a.maybeLoadFinish(0);require(!a.finishAssets&&a.finishError.empty()&&!a.finishJob.valid(),"Obsolete finish worker published data or error");
        }
        a.clearFinishAssets();a.finishSnapshot=previousSnapshot;a.finishConfirmActive=a.finishConfirmFirst=false;a.finishConfirmRemaining=-1;
        a.raceResults=a.resultsStandings=false;a.pendingResultsAction=0;a.frontMenuSounds={};a.menuFade={};a.resultsUnlockedPilot=oldUnlock;
        a.menuPage=page;a.selected=selection;a.renderedPanelContext=context;a.frontCourse=course;a.placeFront=frontPlacement;a.frontHubEntered=hubEntered;a.resultsFanfare=fanfare;a.panelPose=anchor;a.menu=menu;a.loaded=loaded;a.careerPage=career;a.careerActive=active;
        a.focused=focus;a.placePanel=place;a.timedDriving=timed;a.fieldRacing=field;a.vehicle=vehicle;a.careerSave=save;a.careerRules=rules;a.lastPanel.clear();
        std::cout<<"PASS actual App original finish capture/saved-best/loading, one-texture staging, live stereo layers, animation/focus/settings/anchor preservation, save gate, confirmation at72/90/120Hz,9original fade samples, retry and obsolete worker isolation\n";
    }
    static void finishArtwork(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        std::ifstream times(assets+"/finish-time-oracle.txt");float seconds;std::string value;unsigned timeCases=0;
        while(times>>seconds>>value){require(frontendFinishTime(seconds)==value,"Original hundredths rounding/carry differs");++timeCases;}
        require(timeCases==110,"Missing original finish time boundaries");
        const auto labels=readFrontendFinishLabels(exe);const auto fonts=readFrontendFonts(exe);
        {
            std::ifstream glyphs(assets+"/finish-glyph-oracle.txt");std::string line;unsigned entries=0,quads=0;
            constexpr unsigned addresses[]{0x4bf918,0x4bf8b0,0x4bf848,0x4bf8b0,0x4bf980,0x4bf918,0x4bf7e0};
            while(std::getline(glyphs,line)) {
                if(!line.empty()&&line.back()=='\r')line.pop_back();const auto split=line.find('|');require(split!=std::string::npos,"Truncated finish glyph entry");
                unsigned count=unsigned(std::stoul(line.substr(0,split)));FrontendFinishCommand c;c.x=100;c.y=50;c.text=line.substr(split+1);
                const auto panel=renderFrontendFinish(fonts,assets+"/out_spriteblock.bin",{c});require(panel.layers.size()==1,"Missing original finish glyph mask");
                const auto &layer=panel.layers[0];const auto &font=fonts[layer.font];int pen=100-(layer.right?font.width(layer.text):0);unsigned actualCount=0;
                for(unsigned char ch:layer.text)if(const auto *glyph=font.glyph(ch)) {
                    if(glyph->page>=0&&glyph->u>=0)for(int shadow=layer.shadow?1:0;shadow>=0;--shadow) {
                        unsigned address;std::array<int,9> expected;require(bool(glyphs>>address),"Missing finish font address");for(auto &v:expected)require(bool(glyphs>>v),"Truncated finish glyph quad");
                        const std::array<int,9> actual{pen+shadow,50+shadow,glyph->offsetX,glyph->offsetY,glyph->width,glyph->height,glyph->u,glyph->v,0};
                        require(address==addresses[layer.font]&&actual==expected,"Original finish entry font/alignment/shadow/glyph geometry differs");++actualCount;++quads;
                    }
                    pen+=glyph->advance;
                }
                require(actualCount==count,"Original finish entry glyph count differs");std::getline(glyphs,line);++entries;
            }
            require(entries==6&&quads==36,"Missing original whole-entry finish font cases");
        }
        const std::array<float,5> laps{60,65,59.999f,0,0};const auto anchor=a.panelPose;a.panelPose=Mat4::translation({0,1.5f,-1.75f});
        unsigned captures=0,pixelCases=0;
        for(unsigned place:{1u,2u,3u,12u,0u}) {
            const unsigned racers=place?12:1;OriginalRandom random;float best=200;
            const auto commands=frontendFinishStatistics(labels,laps,3,184.999f,59,best,place?place:1,racers,0,true,random);
            auto job=std::async(std::launch::async,[&]{return renderFrontendFinish(fonts,assets+"/out_spriteblock.bin",commands);});
            require(job.wait_for(std::chrono::seconds(10))==std::future_status::ready,"Finish text baking timed out");const auto panel=job.get();
            require(panel.layers.size()==(place?13u:11u),"Finish layer count differs");
            std::ifstream pixels(assets+"/finish-trophy-oracle.txt");
            for(unsigned i=0;i<3;++i) {
                unsigned sprite,width,height,visible,actualVisible=0;uint64_t checksum,actual=14695981039346656037ull;
                require(bool(pixels>>sprite>>width>>height>>checksum>>visible),"Missing original trophy pixels");const auto &texture=panel.trophies[i];
                for(auto v:texture.rgba){actual^=v;actual*=1099511628211ull;}
                for(size_t p=3;p<texture.rgba.size();p+=4)actualVisible+=texture.rgba[p]!=0;
                require(sprite==92+i&&width==unsigned(texture.width)&&height==unsigned(texture.height)&&actual==checksum&&actualVisible==visible,"Original trophy palette/page pixels differ");
                pixelCases+=texture.width*texture.height;
            }
            std::vector<GLuint> masks;std::array<GLuint,3> trophies{};std::vector<uint64_t> hashes;
            for(const auto &layer:panel.layers) {
                require(layer.texture.width>0&&layer.texture.height>0&&layer.shadow,"Finish font mask/style missing");
                if(commands[layer.command].kind==FrontendFinishCommand::Kind::Time)require(layer.font==1&&layer.right,"Finish time lost original font/alignment");
                masks.push_back(uploadTexture(layer.texture,false));uint64_t hash=0;for(auto b:layer.texture.rgba)hash=hash*31+b;hashes.push_back(hash);
            }
            for(unsigned i=0;i<3;++i)trophies[i]=uploadTexture(panel.trophies[i],false);
            const std::vector<float> frames=place==1?std::vector<float>{0,.1f,.5f,4,7.75f,8.25f}:std::vector<float>{.5f};
            std::array<std::vector<uint8_t>,2> invisibleRank;
            for(unsigned frame=0;frame<frames.size();++frame) {
                random={};best=200;const auto draws=frontendFinishStatistics(labels,laps,3,184.999f,59,best,place?place:1,racers,frames[frame],true,random);
                for(unsigned eye=0;eye<2;++eye) {
                    const auto tracked=Mat4::translation({eye?.032f:-.032f,1.5f,0});const auto pv=projection({-.55f,.55f,.55f,-.55f},500)*inverseRigid(tracked);
                    auto draw=[&]{glClearColor(.055f,.07f,.09f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.fog.set({});a.lighting.set();a.drawFinishArtwork(panel,masks,trophies,draws,pv);
                        std::vector<uint8_t> image(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,image.data());return image;};
                    const auto image=draw();require(draw()==image,"Finish layers changed between eye draws");
                    if(place==1&&frame==0)invisibleRank[eye]=image;
                    if(place==1&&frames[frame]>8)require(invisibleRank[eye]==image,"Offscreen/hidden rank leaked outside authored viewport");
                    GLint crop=-1;glGetUniformiv(a.shaderProgram,a.frontendCropLocation,&crop);require(crop==GL_FALSE,"Finish UV crop leaked into following scene");
                    std::ofstream out(output+"/finish-"+std::to_string(place)+"-"+std::to_string(frame)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&image[(y*768+x)*4],3);++captures;
                }
            }
            for(unsigned i=0;i<panel.layers.size();++i){uint64_t hash=0;for(auto b:panel.layers[i].texture.rgba)hash=hash*31+b;require(hash==hashes[i],"Finish animation rebaked immutable font mask");}
            glDeleteTextures(GLsizei(masks.size()),masks.data());glDeleteTextures(3,trophies.data());
        }
        a.panelPose=anchor;require(glGetError()==GL_NO_ERROR,"Finish artwork GL error");
        std::cout<<"PASS "<<timeCases<<" original hundredths strings,36 original whole-entry glyph/shadow quads, "<<pixelCases<<" trophy pixels, cached original-font layers, viewport clipping and "<<captures<<" stereo finish views\n";
    }
    static void originalFinishStatistics(const std::string &exe,const std::string &assets) {
        const auto labels=readFrontendFinishLabels(exe);std::ifstream input(assets+"/finish-statistics-oracle.txt");
        std::string line;unsigned cases=0,commands=0;
        while(std::getline(input,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            std::istringstream header(line);std::string marker;unsigned lapCount,place,racers,count,seed,rng;float total,bestLap,bestTotal,elapsed;bool paused;
            require(bool(header>>marker>>lapCount>>total>>bestLap>>bestTotal>>paused>>place>>racers>>elapsed>>seed>>rng>>count)&&marker=="CASE","Truncated original finish statistics case");
            std::array<float,5> laps{};for(unsigned i=0;i<lapCount;++i)laps.at(i)=total/lapCount;
            OriginalRandom random;random.state=seed;const auto draws=frontendFinishStatistics(labels,laps,lapCount,total,bestLap,bestTotal,place,racers,elapsed,paused,random);
            require(draws.size()==count&&random.state==rng,"Original finish statistics command count or RNG differs");
            for(const auto &actual:draws) {
                require(bool(std::getline(input,line)),"Missing finish command");if(!line.empty()&&line.back()=='\r')line.pop_back();const auto split=line.find('|');std::istringstream fields(line.substr(0,split));
                std::string kind;int x,y;require(bool(fields>>kind>>x>>y),"Truncated original finish command");
                require(actual.x==x&&actual.y==y,"Original finish statistics coordinates differ");
                using Kind=FrontendFinishCommand::Kind;
                if(kind=="visible")require(actual.kind==Kind::Visible,"Original finish sprite visibility differs");
                else if(kind=="position"){int z;require(bool(fields>>z)&&actual.z==z&&actual.kind==Kind::Position,"Original finish trophy position differs");}
                else {
                    if(kind=="time"){float time;require(bool(fields>>time)&&actual.seconds==time&&actual.kind==Kind::Time,"Original finish lap/total time input differs");}
                    else require(kind=="text"&&actual.kind==Kind::Text,"Original finish command type differs");
                    for(auto component:actual.colour){unsigned expected;require(bool(fields>>expected)&&component==expected,"Original finish record/rank colour differs");}
                    require(split!=std::string::npos&&actual.text==line.substr(split+1),"Original finish labels/font/shadow/alignment differ");
                }
                ++commands;
            }
            ++cases;
        }
        require(cases==4800,"Missing original finish statistics cases");
        std::cout<<"PASS "<<cases<<" original finish statistic layouts and "<<commands<<" text/time/trophy commands, paused/animated record colours and RNG state\n";
    }
    static void originalUnlockOracle(const std::string &exe,const std::string &assets) {
        std::ifstream input(assets+"/unlock-timeline-oracle.txt");unsigned which,hz,frame,stage,mode,cases=0,next=0,current=~0u;
        int skip,fade,destination;Vec3 engine,position;float remaining,worst=0;FrontendUnlockState state;
        while(input>>which>>hz>>frame>>skip>>engine.x>>engine.y>>engine.z>>remaining>>stage) {
            FrontendCamera initial,target;
            require(bool(input>>position.x>>position.y>>position.z>>initial.eye.x>>initial.eye.y>>initial.eye.z>>initial.target.x>>initial.target.y>>initial.target.z>>
                target.eye.x>>target.eye.y>>target.eye.z>>target.target.x>>target.target.y>>target.target.z>>mode>>fade>>destination),"Truncated unlock timeline");
            if(which!=current){current=which;next=0;state.reset(engine);}
            while(next<=frame){state.advance(1.f/hz,state.initial,int(next)==skip);++next;}
            worst=std::max({worst,std::abs(state.remaining-remaining),length(state.position-position)});
            require(state.retargeted==bool(stage)&&state.done==(destination==5)&&mode==stage&&fade==(state.done?-1:0),"Original unlock retarget/skip/exit timing differs");
            require(length(state.initial.eye-initial.eye)<.001f&&length(state.initial.target-initial.target)<.001f&&
                    length(state.destination.eye-target.eye)<.001f&&length(state.destination.target-target.target)<.001f,"Original unlock camera command differs");++cases;
        }
        require(cases==1311&&worst<.001f,"Original unlock clock or approach offset differs");
        state.reset({100,-200,25});state.advance(.2f,state.initial,false,false,false);
        require(state.remaining==12&&state.position.y==1200&&!state.retargeted,"Hidden unlock timeline advanced");
        state.advance(.1f,state.initial,false,true);require(state.done&&state.remaining==0,"Unlock cancel did not skip");
        std::ifstream poses(assets+"/unlock-pod-oracle.txt");unsigned pilot,posesCount=0;double time;float matrixWorst=0;
        std::array<FrontendRacerAsset,23> racers;
        for(unsigned i=0;i<23;++i){racers[i].profile=readFrontendRacerProfile(exe,i);racers[i].cables=readPodCableAttachments(exe,i);}
        while(poses>>pilot>>time>>position.x>>position.y>>position.z) {
            require(pilot<23,"Invalid unlock fixture pilot");const auto actual=racers[pilot].displayPose(time,position);
            for(const auto &matrix:actual)for(float component:matrix.m){float expected;require(bool(poses>>expected),"Truncated incoming pod matrix");matrixWorst=std::max(matrixWorst,std::abs(component-expected));}
            ++posesCount;
        }
        std::cout<<"Unlock timeline="<<cases<<" error="<<worst<<" incoming poses="<<posesCount<<" matrix error="<<matrixWorst<<'\n';
        require(posesCount==460&&matrixWorst<.002f,"Incoming full-size pod/cable assembly differs from original");
        std::cout<<"PASS original unlock12second approach/retarget/skip at72/90/120Hz and23pilot incoming engine/cockpit/cable frames\n";
    }
    static void freeLaunchFlow(const std::string &exe,const std::string &assets,const std::string &output) {
        const auto root=output+"/free-launch";require(mkdir(root.c_str(),0700)==0,"Cannot create free launch scratch");
        ANativeActivity activity{};activity.internalDataPath=root.c_str();android_app host{};host.activity=&activity;App a(&host);a.stationaryMenus=false;
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        a.track=loadTrack(assets,115,74);const auto course=readCourseRaceInfo(exe,115,74);
        a.collision=std::make_unique<CollisionWorld>(a.track.collision,originalCourseCollisionMask(course.track));
        const auto route=std::make_shared<TrackRoute>(a.track.route,*a.collision);
        auto arm=[&] {
            a.cancelFreeLaunch();a.menuFade={};a.careerSelection={};a.careerSelection.tournament=false;
            a.careerPilot=0;a.gameRevision="free-launch";a.focused=true;a.originalHubContext=a.careerSelection;
            a.originalHub=true;a.originalHubPanelReady=true;a.freeRaceOptions={2,4,1};a.mirrored=false;
            a.startFreeRace();require(a.freeLaunch&&!a.careerRun&&!a.careerActive&&!a.pendingCareerSave,"Free start created tournament transaction");
        };
        auto publish=[&] {
            a.raceField=App::makeRaceField(exe,route,course,0,std::nullopt,a.freeRaceOptions);
            a.activeRaceOptions=a.freeRaceOptions;a.activeMirrored=a.mirrored;a.resetPosition();
            a.loaded=true;a.reloadTrack=false;a.loadAttempted=true;a.activeTournament=false;
            a.activeTrackIndex=a.trackIndex;a.activePilot=a.settings.pilot;a.activeGameRevision=a.gameRevision;
            a.activeCareerRevision=a.careerLoadRevision;a.activeProfileIdentity=a.careerSelection.profileId;
            require(a.vehicle&&a.vehicle->race().countdown(),"Free grid has no countdown");
        };
        const auto save=a.careerSave->encode();arm();
        require(!a.advanceFreeLaunch(true)&&a.menu,"Free race started before load request");
        std::promise<PreparedTrack> worker;a.trackJob=worker.get_future();a.loadAttempted=true;
        require(!a.advanceFreeLaunch(true)&&a.freeLaunch,"Free race started during CPU load");worker.set_value({});a.trackJob.get();
        a.stagingTrack=true;require(!a.advanceFreeLaunch(true)&&a.freeLaunch,"Free race started during GPU upload");a.stagingTrack=false;
        publish();const auto clock=a.vehicle->race().clock.time;
        require(a.advanceFreeLaunch(true)&&!a.menu&&!a.freeLaunch&&a.vehicle->race().clock.time==clock,"Free prepared race did not resume once");
        a.menu=true;require(!a.advanceFreeLaunch(true)&&a.menu,"Consumed free intent resumed later pause");
        for(unsigned reason=0;reason<9;++reason) {
            arm();publish();
            switch(reason) {
            case 0:a.focused=false;break;case 1:a.careerSelection.tournament=true;break;
            case 2:++a.careerSelection.profileId;break;case 3:++a.careerLoadRevision;break;
            case 4:++a.trackIndex;break;case 5:a.freeRaceOptions.laps=3;break;
            case 6:a.gameRevision="changed";break;case 7:a.careerPilot=1;break;case 8:a.mirrored=true;break;
            }
            require(!a.advanceFreeLaunch(true)&&!a.freeLaunch&&a.menu,"Stale/hidden free start survived");
        }
        arm();publish();require(!a.advanceFreeLaunch(false)&&!a.freeLaunch,"Hidden free start survived");
        arm();a.menuFade.begin();a.dispatchMenuAction(1,true,true);require(!a.freeLaunch&&a.originalHubOpen()&&a.selected==0,"Back during free load did not return to main menu");
        arm();a.loadAttempted=true;a.loaded=false;
        require(!a.advanceFreeLaunch(true)&&!a.freeLaunch&&a.originalHubOpen()&&a.careerMessage.find("could not load")!=std::string::npos,"Failed free load did not return to main menu");
        arm();publish();a.activeTournament=true;
        require(!a.advanceFreeLaunch(true)&&a.originalHubOpen(),"Tournament worker published into free race");
        require(a.careerSave->encode()==save&&!a.careerRun&&!a.pendingCareerSave,"Free flow mutated tournament progress");
        bool rejected=false;try{CareerRun run(*a.careerSave,a.careerRules,a.careerSelection);}catch(const std::exception&){rejected=true;}
        require(rejected,"CareerRun accepted Free Play selection");
        auto named=NamedCareerSave::migrate(*a.careerSave);a.adoptNamedCareer(std::move(named),true);
        require(!a.careerSelection.tournament,"Named profile adoption reset Free Play mode");
        require(a.beginOriginalEntry(false)&&a.profileMenuOpen(),"Free title action did not enter profile menu");
        const auto visual=a.profileMenuKey(),data=a.profileMenuDataKey();
        a.careerSelection.tournament=true;
        require(a.profileMenuKey()!=visual&&a.profileMenuDataKey()!=data,"Profile panel accepted cross-mode pointer snapshot");
        require(a.beginOriginalEntry(true)&&a.careerSelection.tournament,"Tournament entry retained Free Play mode");
        a.pendingCareerSave=a.careerSave;require(!a.beginOriginalEntry(false)&&a.careerSelection.tournament,"Pending save allowed entry-mode mutation");a.pendingCareerSave.reset();
        std::cout<<"PASS free launch CPU/GPU gates,real configured grid/countdown,single-use resume,focus/Back/stale/mode cancellation,failed-load return and immutable tournament progress\n";
    }
    static void freeEntryFlow(App &a) {
        a.menuFade={};a.pendingMenuAction.reset();a.careerActive=false;a.careerRun.reset();a.pendingCareerSave.reset();
        a.vehicleIntroActive=false;a.vehicleIntroRequest.reset();a.clearVehicleIntroAssets();a.raceResults=false;
        a.careerSelection={};a.careerSelection.tournament=false;
        const auto save=a.careerSave->encode();
        a.confirmCareerProfile();require(a.vehicleIntroRequest&&!a.vehicleIntroRequest->tournament&&a.profileEntryValid(),"Free profile intro lost entry mode");
        a.careerSelection.tournament=true;require(!a.vehicleIntroValid()&&!a.profileEntryValid()&&!a.careerPreviewValid(),"Cross-mode intro/browser intent accepted");
        a.careerSelection.tournament=false;a.finishVehicleIntro();require(a.careerProfileConfirmed(),"Free intro confirmation lost mode");
        a.continueProfileEntry();require(a.menuPage==5&&!a.frontCareerSelection&&a.profileEntryValid(),"Free entry did not expose full planet browser");
        a.frontDetails=false;a.selected=35;
        for(unsigned i=0;i<25;++i){require(a.frontCourse>=0&&a.frontCourse<25,"Free course escaped catalog");a.change(1,false);}
        a.frontDetails=true;const auto rows=a.courseDetailRows();
        require(std::find(rows.begin(),rows.end(),FrontendCourseOption::Laps)!=rows.end()&&std::find(rows.begin(),rows.end(),FrontendCourseOption::Winnings)==rows.end(),"Free course inherited tournament purse options");
        a.selected=35;a.change(1,true);
        require(a.originalHubOpen()&&!a.profileEntrySelection&&a.hubActions()==std::vector<FrontendHubAction>({FrontendHubAction::Start,FrontendHubAction::Inspect,FrontendHubAction::Racer}),"Free course did not enter three-action original hub");
        a.backMenu();require(a.menuPage==5&&a.frontDetails&&!a.frontCareerSelection&&a.profileEntryValid(),"Free main Cancel skipped CourseInfo");
        a.backMenu();require(a.menuPage==5&&!a.frontDetails,"Free CourseInfo Cancel skipped planets");
        a.backMenu();require(a.menuPage==6&&a.frontCareerSelection&&!a.frontCareerSelection->tournament,"Free planets Cancel skipped racer browser");
        require(a.careerSave->encode()==save&&!a.pendingCareerSave,"Free navigation changed tournament save");
        a.clearProfileEntry();a.originalHubContext.reset();a.frontCareerSelection.reset();a.careerSelection.tournament=true;
        a.vehicleIntroActive=false;a.careerPage=false;a.menuPage=0;
        std::cout<<"PASS free profile/intro mode,25course browser,free options,three-action main menu,reverse course/racer route and unchanged progression\n";
    }
    static void careerLaunchFlow(const std::string &exe,const std::string &assets,const std::string &output) {
        const auto root=output+"/launch";require(mkdir(root.c_str(),0700)==0,"Cannot create launch scratch directory");
        ANativeActivity activity{};activity.internalDataPath=root.c_str();android_app host{};host.activity=&activity;App a(&host);a.stationaryMenus=false;
        a.careerRules=readCareerRules(exe);a.careerCatalog=readCareerUpgrades(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        a.track=loadTrack(assets,115,74);const auto course=readCourseRaceInfo(exe,115,74);
        a.collision=std::make_unique<CollisionWorld>(a.track.collision,originalCourseCollisionMask(course.track));
        const auto route=std::make_shared<TrackRoute>(a.track.route,*a.collision);
        RaceFieldConfig config;config.pilot=0;config.career=a.careerSave->profile(0);
        a.raceField=std::make_unique<RaceField>(exe,route,course,config);
        a.practiceVehicle=std::make_unique<PracticeVehicle>(readPodStats(exe,0),readPodVisualOffsets(exe,0),route);
        // Exercise the production reset boundary, not a test-only speech threshold.
        // Mirror records are independent, and a restart must reload the saved best
        // rather than retain the best from an abandoned session.
        for(bool mirror:{false,true}) {
            RaceScore saved;saved.flags=2;saved.completedLaps=3;saved.totalTime=mirror?165:84;
            saved.lapTimes=mirror?std::array<float,5>{56,54,55,0,0}:std::array<float,5>{29,27,28,0,0};
            a.careerSave->recordRace(a.recordCourse(a.trackIndex),mirror,saved,3,"RECORD",0);
        }
        for(bool field:{false,true})for(bool mirror:{false,true}) {
            a.driving=a.timedDriving=true;a.fieldRacing=field;a.activeMirrored=mirror;a.activePilot=0;
            a.resetPosition();const float best=mirror?54:27;
            require(a.driving&&a.vehicle&&a.vehicle->race().bestLap==best,"Race start ignored saved lap or mirror selection");
            uint32_t flags=0;
            require(originalLapRecordVoice(1,.1f,best+1,a.vehicle->race().bestLap,0,flags).category==-1,
                "Slower lap announced a saved record");
            require(originalFinishVoice(1,0,best+1,a.vehicle->race().bestLap,flags).delayedCategory==-1,
                "Slower finish queued a record announcement");
            flags=0;require(originalLapRecordVoice(1,.1f,best,a.vehicle->race().bestLap,0,flags).id==39,
                "Equal saved lap lost original record announcement");
            auto &session=const_cast<TimedRace&>(a.vehicle->race());session.score.flags=1;session.clock.flags=1;
            session.score.lapTimes[0]=best-1;uint32_t f0=0x22,f1=0;
            require(session.afterStep(f0,f1,true,0,0)&&session.bestLap==best-1,"New local record did not lower threshold");
            a.resetPosition();require(a.vehicle->race().bestLap==best,"Restart retained an unsaved session record");
            if(!field) {
                for(int laps=1;laps<=5;++laps){a.activeRaceOptions.laps=laps;a.resetPosition();require(a.vehicle->race().lapCount==laps,"Production time-trial reset ignored selected laps");}
                a.activeRaceOptions={};a.resetPosition();
            }
        }
        a.careerSave=CareerSave::fresh(a.careerRules);a.activeMirrored=false;
        std::cout<<"PASS production solo/field race start and restart use independent saved original/mirrored lap records; slow/equal/new record speech thresholds\n";
        const Mat4 anchor=Mat4::translation({.2f,1.1f,-2});a.panelPose=anchor;a.placePanel=false;
        auto awaitSave=[&] {
            const auto start=std::chrono::steady_clock::now();
            while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()-start<std::chrono::seconds(10),"Launch save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        };
        auto arm=[&](bool mirror=false) {
            a.cancelCareerLaunch();a.menuFade={};a.menu=true;a.menuPage=0;a.careerPage=true;a.originalHub=false;a.originalHubContext.reset();
            a.recordsPage=a.namePage=a.raceResults=false;a.pendingCareerSave.reset();a.careerActive=false;a.careerRun.reset();
            a.loaded=true;a.reloadTrack=false;a.loadAttempted=true;a.focused=true;a.gameRevision="launch-fixture";
            a.careerSelection={0,0,0,0,mirror};a.careerPilot=0;a.settings.pilot=0;a.careerMessage.clear();
            a.startCareer();require(a.careerLaunch&&a.pendingCareerSave&&a.careerWrite.valid(),"Start Race did not arm saved launch");
            // This suite isolates the saved/prepared resume boundary after the
            // cutaway has been consumed. careerTauntFlow exercises its live gates.
            a.careerLaunch->tauntSeen=true;
        };
        auto publish=[&] {
            // Mimic the atomic metadata publication after production GPU staging.
            // The vehicle/grid below are real original course/12-pod race objects.
            require(a.raceField->reset(TrackQueries(*a.collision)),"Cannot prepare original twelve-pod grid");
            a.vehicle=a.raceField->localVehicle();a.driving=a.timedDriving=a.fieldRacing=true;
            a.loaded=true;a.reloadTrack=false;a.loadAttempted=true;a.activeMirrored=a.careerRun->raceSelection().mirrored;
            a.activeTrackIndex=a.trackIndex;a.activePilot=a.settings.pilot;a.activeGameRevision=a.gameRevision;
            a.activeCareerRevision=a.careerLoadRevision;
            require(a.preparedCareerRace()&&a.vehicle->race().countdown(),"Prepared launch did not contain current countdown grid");
        };
        arm();require(!a.advanceCareerLaunch(true)&&a.menu,"Launch ran before save completed");awaitSave();
        require(a.panelText().find("B returns to main menu")!=std::string::npos,"Loading panel omitted automatic-start cancellation guidance");
        require(a.careerActive&&a.careerLaunch&&!a.advanceCareerLaunch(true)&&a.menu,"Launch ran before track load began");
        std::promise<PreparedTrack> worker;a.trackJob=worker.get_future();a.loadAttempted=true;
        require(!a.advanceCareerLaunch(true)&&a.menu,"Launch ran while CPU loader was pending");
        worker.set_value(PreparedTrack{});a.trackJob.get();a.stagingTrack=true;
        require(!a.advanceCareerLaunch(true)&&a.menu,"Launch ran during GPU staging");a.stagingTrack=false;
        publish();a.menuFade.begin();while(a.menuFade.phase==FrontendSceneFade::Phase::Out)a.menuFade.advance(1.f/120,false);
        a.renderedPanelContext=-1;
        const auto clock=a.vehicle->race().clock.time;const auto save=Bytes::read(root+"/career.dat").data;
        require(a.advanceCareerLaunch(true)&&!a.menu&&!a.careerLaunch&&a.vehicle->race().clock.time==clock,
            "Prepared race did not start once without advancing countdown");
        require(a.menuDestinationReady(),"Automatic race reveal waited for a hidden utility panel");
        for(unsigned tick=0;tick<120&&a.menuFade.busy();++tick)a.advanceMenuFade(1.f/120);
        require(!a.menuFade.busy(),"Automatic race reveal remained black");
        a.menu=true;require(!a.advanceCareerLaunch(true)&&a.menu,"Consumed launch intent resumed a later pause");
        require(Bytes::read(root+"/career.dat").data==save&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Launching changed committed save or panel anchor");
        for(bool beforeSave:{true,false})for(bool focusLoss:{true,false}) {
            arm();if(!beforeSave){awaitSave();publish();}
            if(focusLoss)a.focused=false;
            require(!a.advanceCareerLaunch(!focusLoss?false:true)&&a.menu&&!a.careerLaunch&&!a.careerLaunchAfterSave,"Hidden/unfocused launch was not cancelled");
            awaitSave();a.focused=true;require(!a.advanceCareerLaunch(true)&&a.menu,"Focus return restarted cancelled launch");
            if(!beforeSave){a.selected=0;a.change(1);require(!a.menu,"Focus-cancelled ready race could not resume explicitly");}
        }
        arm();a.menuFade.begin();a.dispatchMenuAction(1,true,true);
        require(!a.careerLaunch&&!a.careerLaunchAfterSave,"Back during fade did not cancel launch");awaitSave();
        require(!a.careerActive&&a.menu,"Cancelled save later launched a race");
        arm();awaitSave();a.menuFade.begin();a.dispatchMenuAction(1,true,true);
        require(!a.careerLaunch&&!a.careerActive&&!a.careerRun&&a.originalHubOpen(),"Back during career load did not return to main menu");
        require(mkdir((root+"/career.dat.tmp").c_str(),0700)==0,"Cannot block launch save");
        arm();awaitSave();require(a.pendingCareerSave&&!a.careerLaunch&&!a.careerLaunchAfterSave&&!a.careerActive,"Failed save retained automatic launch");
        require(rmdir((root+"/career.dat.tmp").c_str())==0,"Cannot clear launch save obstacle");
        a.saveCareer();awaitSave();require(!a.pendingCareerSave&&!a.careerActive&&!a.advanceCareerLaunch(true),"Save retry unexpectedly launched old intent");
        for(unsigned stale=0;stale<6;++stale) {
            arm();awaitSave();publish();
            if(stale==0)--a.activeCareerRevision;
            if(stale==1)++a.activeTrackIndex;
            if(stale==2)++a.activePilot;
            if(stale==3)a.activeGameRevision="old-assets";
            if(stale==4)a.fieldRacing=false;
            if(stale==5){a.reloadTrack=true;a.loadAttempted=true;}
            require(!a.advanceCareerLaunch(true)&&a.menu&&!a.careerLaunch&&!a.careerActive&&a.originalHubOpen(),"Old/failed prepared race was allowed to start");
            require(a.careerMessage.find("could not load")!=std::string::npos,"Failed preparation lost actionable return");
        }
        arm();awaitSave();publish();a.careerSelection.slot=1;
        require(!a.advanceCareerLaunch(true)&&!a.careerLaunch&&a.menu,"Changed profile launched stale request");
        arm();awaitSave();publish();a.recordsPage=true;
        require(!a.advanceCareerLaunch(true)&&!a.careerLaunch&&a.menu,"Changed menu launched stale request");a.recordsPage=false;
        arm();awaitSave();publish();a.careerActive=false;
        require(!a.advanceCareerLaunch(true)&&!a.careerLaunch&&a.menu&&!a.originalHubOpen(),"Leaving career mode unexpectedly reopened its launch");
        arm();awaitSave();a.selected=26;a.dispatchMenuAction();
        require(!a.careerLaunch&&a.menuPage==1&&a.menu,"Explicit settings action retained automatic launch");
        arm();awaitSave();publish();a.activeCareerRevision=0;a.selected=0;a.change(1);
        require(a.menu&&a.careerPage,"Manual resume bypassed prepared-generation check");a.cancelCareerLaunch();
        bool locked=false;try{CareerRun denied(*a.careerSave,a.careerRules,{0,0,0,0,true});}catch(const std::exception &){locked=true;}
        require(locked,"Locked tournament profile could start mirrored race");
        auto complete=a.careerSave->profile(0);complete.bestPlaces={0x3fff,0x3fff,0x3fff,0xff};complete.tracks={0x7f,0x7f,0x7f};complete.completed=15;
        a.careerSave->setProfile(complete);
        arm(true);awaitSave();require(a.mirrored&&a.careerRun->raceSelection().mirrored&&a.careerLaunch->selection.mirrored,"Saved launch dropped mirrored selection");
        publish();a.activeMirrored=false;require(!a.preparedCareerRace(),"Original layout satisfied mirrored career request");a.activeMirrored=true;
        require(a.advanceCareerLaunch(true)&&!a.menu&&!a.careerLaunch,"Matching mirrored tournament could not resume");
        arm();awaitSave();publish();a.careerSelection.mirrored=true;
        require(!a.advanceCareerLaunch(true)&&!a.careerLaunch&&a.menu,"Changed mirror choice launched stale request");
        std::cout<<"PASS actual career launch save/CPU/GPU gates, original 12-pod countdown, single-use resume, focus/visibility/back cancellation, failed-save retry, stale generation/course/pilot/assets and explicit paused resume\n";
    }
    static void careerTauntFlow(const std::string &exe,const std::string &assets,const std::string &output) {
        const auto root=output+"/taunt-start";require(mkdir(root.c_str(),0700)==0,"Cannot create taunt start scratch");
        ANativeActivity activity{};activity.internalDataPath=root.c_str();android_app host{};host.activity=&activity;App a(&host);a.stationaryMenus=false;
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        a.track=loadTrack(assets,115,74);const auto course=readCourseRaceInfo(exe,115,74);
        a.collision=std::make_unique<CollisionWorld>(a.track.collision,originalCourseCollisionMask(course.track));
        const auto route=std::make_shared<TrackRoute>(a.track.route,*a.collision);
        RaceFieldConfig config;config.pilot=9;config.career=a.careerSave->profile(0);
        a.raceField=std::make_unique<RaceField>(exe,route,course,config);
        a.frontScene=std::make_unique<FrontendCourseScene>();a.frontScene->assetDirectory=assets;a.frontScene->assetExecutable=exe;
        const Mat4 anchor=Mat4::translation({0,1.5f,-2});a.panelPose=anchor;a.placePanel=false;
        auto arm=[&](unsigned chosen=9,bool requested=true) {
            a.cancelCareerLaunch();a.menuFade={};a.menu=true;a.menuPage=0;a.careerPage=true;
            a.loaded=true;a.reloadTrack=false;a.loadAttempted=true;a.focused=true;a.gameRevision="taunt-start-fixture";
            a.careerSelection={0,0,0,0};a.careerPilot=chosen;a.settings.pilot=int(chosen);a.careerActive=false;
            auto selectedProfile=a.careerSave->profile(0);selectedProfile.pilot=uint8_t(chosen);a.careerSave->setProfile(selectedProfile);
            a.originalHub=true;a.originalHubContext=a.careerSelection;a.originalHubRoom=3;a.originalHubPanelReady=true;a.selected=0;
            a.menuTauntModifier=requested;a.dispatchMenuAction();
            require(a.pendingMenuAction&&a.pendingMenuAction->tauntModifier==requested,"Start action lost modifier before fade");a.menuTauntModifier=false;
            for(unsigned n=0;n<120&&!a.careerLaunch;++n)a.advanceMenuFade(1.f/120);
            require(a.careerLaunch&&a.careerLaunch->tauntRequested==requested,"Start Race did not snapshot held taunt modifier");
            const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
            while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()<until,"Taunt start save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            config.pilot=chosen;config.career=a.careerSave->profile(0);a.raceField=std::make_unique<RaceField>(exe,route,course,config);
            require(a.raceField->reset(TrackQueries(*a.collision)),"Cannot prepare taunt race grid");
            a.vehicle=a.raceField->localVehicle();a.driving=a.timedDriving=a.fieldRacing=true;a.activeMirrored=false;a.loaded=true;a.reloadTrack=false;
            a.activeTrackIndex=a.trackIndex;a.activePilot=int(chosen);a.activeGameRevision=a.gameRevision;a.activeCareerRevision=a.careerLoadRevision;a.planetIntroPending=false;
            require(a.preparedCareerRace()&&a.careerLaunch,"Taunt start lost committed prepared race");
            if(chosen==course.favorite||!requested) {require(a.advanceCareerLaunch(true)&&!a.menu&&!a.careerLaunch&&!a.tauntActive&&!a.pendingTauntAction,"Unrequested/self taunt interrupted race start");return;}
            require(!a.advanceCareerLaunch(true)&&(a.pendingTauntAction==1||a.tauntOpen())&&a.careerLaunch->tauntSeen&&a.menu,"Non-favourite launch skipped taunt fade");
            for(unsigned n=0;n<120&&!a.tauntOpen();++n)a.advanceMenuFade(1.f/120);
            require(a.tauntOpen()&&a.tauntLocal==chosen&&a.tauntRival==a.raceField->favoritePilot()&&!a.selectPointerOption(0),"Live taunt chose wrong racers or accepted stale menu pointer");
        };
        arm();const auto saved=Bytes::read(root+"/career.dat").data;const auto clock=a.vehicle->race().clock.time;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned polls=0;
        while(!a.tauntViewReady()) {
            a.maybeLoadFrontend(1.f/120);++polls;require(a.tauntError.empty(),"Live taunt async load failed");
            if(a.tauntScene)require(a.tauntScene->time==0,"Taunt clock advanced while staging");
            require(std::chrono::steady_clock::now()<deadline,"Live taunt staging timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(polls>1&&a.tauntUpload==23,"Taunt GPU upload was not complete/bounded");
        a.placeFront=false;a.updatePanel();for(unsigned n=0;n<120&&a.menuFade.busy();++n)a.advanceMenuFade(1.f/120);
        require(!a.menuFade.busy(),"Taunt ready view stayed black");
        a.maybeLoadFrontend(0);require(a.tauntScene->time==0&&!a.tauntScene->frame.sounds.count,"Paused taunt retained a sound request");
        for(unsigned n=0;n<1400&&a.tauntOpen();++n) {
            a.maybeLoadFrontend(1.f/120);a.advanceCareerLaunch(true);a.advanceMenuFade(1.f/120);
            require(a.vehicle->race().clock.time==clock,"Race countdown advanced during taunt");
        }
        require(!a.tauntOpen()&&a.careerLaunch&&a.careerLaunch->tauntSeen,"Completed taunt lost single-use launch intent");
        require(a.advanceCareerLaunch(true)&&!a.menu&&!a.careerLaunch,"Taunt completion did not start prepared race once");
        for(unsigned n=0;n<120&&a.menuFade.busy();++n)a.advanceMenuFade(1.f/120);
        require(!a.menuFade.busy()&&!a.tauntScene&&Bytes::read(root+"/career.dat").data==saved&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Taunt exit lost save, anchor or reveal");
        // A loading scene can be skipped, including its eventual failed worker.
        arm();std::promise<FrontendTauntScene> pending;a.tauntJob=pending.get_future();a.tauntJobGeneration=a.tauntGeneration;a.tauntRevision=a.gameRevision;
        a.dispatchMenuAction(1,true,true);require(!a.tauntOpen()&&a.careerLaunch,"B cancelled the race or waited for loading instead of skipping taunt");
        for(unsigned n=0;n<120&&a.tauntOpen();++n)a.advanceMenuFade(1.f/120);
        pending.set_exception(std::make_exception_ptr(std::runtime_error("obsolete taunt")));a.maybeLoadTaunt(0);
        require(!a.tauntOpen()&&a.tauntError.empty()&&a.careerLaunch,"Obsolete taunt failure blocked skipped race");
        require(a.advanceCareerLaunch(true)&&!a.menu,"Skipped taunt did not continue race");
        arm();a.menuFade={};a.tauntError="fixture";a.dispatchMenuAction();
        require(a.tauntOpen()&&a.tauntError.empty()&&a.careerLaunch,"Taunt load error could not retry");
        a.tauntError="fixture";a.dispatchMenuAction(1,true,true);require(a.pendingTauntAction==2&&a.careerLaunch,"Taunt load error could not skip");
        arm();a.focused=false;require(!a.advanceCareerLaunch(true)&&!a.tauntOpen()&&!a.careerLaunch&&!a.menuFade.busy(),"Focus loss retained live taunt/start intent");
        a.focused=true;require(!a.advanceCareerLaunch(true)&&a.menu,"Returning focus replayed cancelled taunt/start");
        auto profile=a.careerSave->profile(0);profile.pilots|=1u<<course.favorite;a.careerSave->setProfile(profile);arm(course.favorite);
        arm(9,false);
        a.clearTauntAssets();require(glGetError()==GL_NO_ERROR,"Live taunt staging GLES error");
        std::cout<<"PASS live career taunt:committed start,favourite selection,async21parts/2captions,paused staging/fade,countdown freeze,automatic single-use exit,B loading skip,obsolete failed worker,focus cancellation and preserved save/anchor\n";
    }
    static void writeArtwork(const std::string &path,const Texture &image) {
        // PPM has no alpha: composite straight-alpha artwork onto black.
        std::ofstream out(path,std::ios::binary);out<<"P6\n"<<image.width<<' '<<image.height<<"\n255\n";
        for(size_t p=0;p<image.rgba.size();p+=4) {
            char rgb[3];for(unsigned c=0;c<3;++c)rgb[c]=char((image.rgba[p+c]*image.rgba[p+3]+127)/255);
            out.write(rgb,3);
        }
    }
    static void garageUpgradeCameraOracle(const std::string &exe,const std::string &assets) {
        const auto block=Bytes::read(assets+"/out_modelblock.bin");
        std::array<Bytes,23> models;std::array<FrontendRacerProfile,23> profiles;
        std::array<FrontendGarageBounds,23> local;std::array<std::array<bool,3>,23> present;
        const Mat4 identity;
        for(unsigned pilot=0;pilot<23;++pilot) {
            profiles[pilot]=readFrontendRacerProfile(exe,pilot);
            models[pilot]=block.asset(readPodModelIds(exe,pilot).detailed,2,1);
            for(unsigned i=0;i<3;++i)present[pilot][i]=readOriginalFirstMeshBounds(models[pilot],models[pilot].u32(4+(62+i)*4),local[pilot][i],&identity);
        }
        unsigned pilot,header,cases=0;double time;float worst=0;
        auto compare=[&](Vec3 actual,std::istream &in){Vec3 expected;require(bool(in>>expected.x>>expected.y>>expected.z),"Truncated garage bounds/camera fixture");worst=std::max(worst,length(actual-expected));};
        std::ifstream shadows(assets+"/garage-shadow-bounds-oracle.txt");
        while(shadows>>pilot>>time>>header) {
            const auto pose=frontendGarageShadowPose(profiles.at(pilot),time).at(header-62);
            for(float value:pose.m){float expected;require(bool(shadows>>expected),"Truncated shadow matrix");worst=std::max(worst,std::abs(value-expected));}
            std::array<Vec3,2> bounds;require(readOriginalFirstMeshBounds(models[pilot],models[pilot].u32(4+header*4),bounds,&pose),"Missing original shadow bounds");
            for(auto v:bounds)compare(v,shadows);++cases;
        }
        std::cout<<"Garage shadow matrices/bounds="<<cases<<" error="<<worst<<'\n';
        require(cases==268&&worst<.0003f,"Original garage shadow bounds differ");
        std::ifstream bounds(assets+"/garage-view-bounds-oracle.txt");cases=0;worst=0;
        while(bounds>>pilot>>time) {
            const auto actual=frontendGarageViewBounds(local[pilot],present[pilot],frontendGarageShadowPose(profiles[pilot],time));
            for(auto part:actual)for(auto v:part)compare(v,bounds);++cases;
        }
        std::cout<<"Garage view bounds="<<cases<<" error="<<worst<<'\n';
        require(cases==92&&worst<.0003f,"Original missing-shadow fallbacks differ");
        std::ifstream cameras(assets+"/garage-upgrade-camera-oracle.txt");cases=0;worst=0;unsigned view;
        while(cameras>>pilot>>time>>view) {
            const auto actual=frontendGarageUpgradeCameras(frontendGaragePodPose(profiles[pilot],time),
                frontendGarageViewBounds(local[pilot],present[pilot],frontendGarageShadowPose(profiles[pilot],time))).at(view-31);
            compare(actual.eye,cameras);compare(actual.target,cameras);++cases;
        }
        std::cout<<"Garage upgrade cameras="<<cases<<" error="<<worst<<'\n';
        require(cases==368&&worst<.0003f,"Original upgrade cameras differ");
    }
    static void originalHubOracle(const std::string &exe,const std::string &assets) {
        std::ifstream lists(assets+"/hub-actions-oracle.txt");unsigned players,tournament,droids,count,cases=0;
        while(lists>>players>>tournament>>droids>>count) {
            const auto actions=frontendHubActions(tournament!=0,players,droids);require(actions.size()==count,"Original hub item count differs");
            for(auto action:actions){unsigned expected;require(bool(lists>>expected)&&unsigned(action)==expected,"Original hub item order differs");}++cases;
        }
        require(cases==40,"Missing original hub profiles");
        std::ifstream routes(assets+"/hub-routes-oracle.txt");unsigned selected,room,after,submode;int state,fade,immediate,sound;std::string mode;cases=0;
        while(routes>>droids>>selected>>room>>mode>>after>>state>>submode>>fade>>immediate>>sound)if(mode=="accept") {
            const auto target=frontendHubDestination(frontendHubActions(true,1,droids).at(selected));
            require(target.screen==state&&target.submode==submode&&sound==84,"Original hub action destination differs");
            require(fade==(target.start||target.room!=int(room)?-1:0)&&immediate==(target.room==int(room)?target.screen:-1),"Original hub same-room/fade route differs");++cases;
        }
        require(cases==52,"Missing original hub action routes");
        std::ifstream text(assets+"/hub-text-oracle.txt");float phase;unsigned row,x,y;cases=0;
        while(text>>phase>>selected>>row>>x>>y) {
            require(x==60&&y==80+row*10,"Original hub typography placement differs");
            const auto colour=frontendHubRowColour(selected==row,phase);
            for(auto value:colour){unsigned expected;require(bool(text>>expected)&&value==expected,"Original hub text pulse differs");}++cases;
        }
        require(cases==490,"Missing original hub text samples");
        const auto labels=readFrontendHubLabels(exe);std::ifstream names(assets+"/hub-labels-oracle.txt");std::string raw;
        for(unsigned i=0;i<9;++i) {
            require(bool(std::getline(names,raw)),"Missing original hub label");if(!raw.empty()&&raw.back()=='\r')raw.pop_back();
            const auto &label=i?labels.actions[i-1]:labels.title;
            require(label.text==raw.substr(raw.rfind("~s")+2)&&label.font==(i?4u:0u)&&label.centered==!i&&label.shadow,"Original hub label/style differs");
        }
        std::cout<<"PASS 40 original hub action lists, 52 destinations/fade gates, nine styled labels and 490 text colours\n";
    }
    static void junkyardOracle(const std::string &exe,const std::string &assets) {
        const auto cameras=readFrontendCameras(exe);const auto profile=readFrontendShopProfile(exe);
        const auto catalog=readCareerUpgrades(exe);CareerProfile career;career.name="TEST";
        std::ifstream in(assets+"/junkyard-scene-oracle.txt");char kind;uint32_t seed;unsigned count=0;
        FrontendShopLayout layout;std::array<int8_t,16> slots{};float error=0;
        while(in>>kind>>seed) {
            unsigned item;
            if(kind=='P') {
                for(auto &slot:slots){int value;in>>value;slot=int8_t(value);}in>>item;
                if(item==0) {
                    OriginalRandom random;random.state=seed;const auto shop=CareerShop::junkyard(career,catalog,random);
                    require(shop.locations()==slots,"Junkyard discarded original location assignments");
                    unsigned choice=shop.firstLocationOffer(),visited=0;
                    for(auto category:slots)if(category>=0) {
                        require(choice==unsigned(category),"Junkyard navigation ignores original scene order");
                        const auto next=shop.adjacentLocationOffer(choice,1);
                        require(shop.adjacentLocationOffer(next,-1)==choice,"Junkyard navigation asymmetric");choice=next;++visited;
                    }
                    require(visited==7&&choice==shop.firstLocationOffer(),"Junkyard navigation does not wrap all parts");
                    layout.resetJunkyard(cameras,slots,0);
                }
            }else {
                unsigned selected,frame;bool detail;float dt;in>>selected>>frame>>detail>>dt>>item;
                if(item==0) {
                    if(frame==0){layout.resetJunkyard(cameras,slots,selected);layout.dirty=true;}
                    const auto index=unsigned(std::find(slots.begin(),slots.end(),int8_t(selected))-slots.begin())+4;
                    layout.inspect(cameras[index],detail);layout.advance(profile,selected,dt);
                }
            }
            const auto actual=layout.pose(item);for(unsigned i=0;i<16;++i){float expected;in>>expected;error=std::max(error,std::abs(actual.m[i]-expected));}
            require(bool(in),"Truncated junkyard oracle");++count;
        }
        std::cout<<"Junkyard placement/inspection matrices="<<count<<" error="<<error<<'\n';
        require(count==7168&&error<.001f,"Junkyard layout differs from original");
    }
    static void originalResultsOracle(const std::string &assets) {
        std::ifstream rows(assets+"/results-layout-oracle.txt");std::string line;unsigned cases=0;
        while(std::getline(rows,line)) {
            std::istringstream in(line);unsigned count,row,slot;int local,x,y;float scroll,sx,sy;
            require(bool(in>>count>>local>>scroll>>row>>slot>>x>>y>>sx>>sy),"Truncated results row");
            std::vector<unsigned> pilots(count);for(unsigned i=0;i<count;++i)pilots[i]=i%4;
            const auto actual=frontendResultsRows(pilots,local,scroll).at(row);
            require(actual.spriteSlot==slot&&actual.iconX==x&&actual.iconY==y&&actual.iconScale==sx&&sx==sy,"Original results icon placement differs");
            for(auto value:actual.iconColour){unsigned expected;require(bool(in>>expected)&&value==expected,"Original results icon fade differs");}
            auto text=[&](int ax,int ay) {
                unsigned ex,ey;require(bool(in>>ex>>ey)&&unsigned(ax)==ex&&unsigned(uint16_t(ay))==ey,"Original results text baseline differs");
                for(auto value:actual.colour){unsigned expected;require(bool(in>>expected)&&value==expected,"Original results row colour differs");}
            };
            text(actual.positionX,actual.positionY);text(actual.nameX,actual.nameY);
            unsigned tx,ty;float time;require(bool(in>>tx>>ty>>time)&&tx==unsigned(actual.timeX)&&ty==unsigned(uint16_t(actual.timeY))&&time==123.25f+row*.5f,"Original results time column differs");
            require(actual.local==(int(row)==local-1?0:-1),"Wrong results player highlight");
            if(actual.local>=0)text(actual.profileX,actual.profileY);
            std::string extra;require(!(in>>extra),"Unconsumed results draw command");++cases;
        }
        require(cases==620,"Missing results layout cases");
        std::ifstream scrolling(assets+"/results-scroll-oracle.txt");unsigned count,above,below;float y,axis,dt,expected;cases=0;
        while(scrolling>>count>>y>>axis>>dt>>expected>>above>>below) {
            FrontendResultsScroll scroll;scroll.y=y;scroll.advance(count,axis,dt);
            require(std::abs(scroll.y-expected)<.00003f&&scroll.moreAbove==bool(above)&&scroll.moreBelow==bool(below),"Original results scrolling differs");++cases;
        }
        require(cases==405,"Missing results scrolling cases");
        std::ifstream routes(assets+"/results-return-oracle.txt");unsigned tournament,track,local;std::string mode;int state,fade,sound,p0,p1,p2;cases=0;
        while(routes>>tournament>>track>>local>>mode>>state>>fade>>sound>>p0>>p1>>p2) {
            const auto destination=frontendResultsDestination(tournament!=0,track,local,mode=="accept",mode=="cancel");
            require(int(destination)==state,"Original results destination differs");
            require(fade==(mode=="none"?0:-1)&&sound==(mode=="none"?-1:84),"Unexpected original results transition");
            if(state==16)require(p0==0&&p1==1&&p2==2,"Original ceremony roster does not use sorted top three");++cases;
        }
        require(cases==504,"Missing results return cases");
        FrontendResultsScroll scroll;
        for(unsigned n:{1,4,5,12,20})for(unsigned localPlace=1;localPlace<=n;++localPlace) {
            scroll.reset(n,int(localPlace));
            const auto row=frontendResultsRows(std::vector<unsigned>(n,22),int(localPlace),scroll.y).at(localPlace-1);
            require(row.colour[3]>0&&row.local==0,"Results initially hides the local player");
            require(row.spriteSlot==22+23*(localPlace-1),"Duplicate pilot sprite bank lost");
        }
        scroll.reset(12,10,2);require(scroll.y==0,"Second local player's initial scroll ignored");
        const auto pair=frontendResultsRows(std::vector<unsigned>(12,0),10,0,2);
        require(pair[9].local==0&&pair[1].local==1&&pair[0].local==-1,"Two-player result highlight lost");
        for(unsigned n:{0,21}) {
            bool rejected=false;try{scroll.reset(n,1);}catch(const std::exception &){rejected=true;}
            require(rejected,"Invalid results roster accepted");
        }
        bool rejected=false;try{frontendResultsRows({23},1,0);}catch(const std::exception &){rejected=true;}
        require(rejected,"Invalid result portrait index accepted");
        std::ifstream snapshots(assets+"/results-snapshot-oracle.txt");unsigned laps;cases=0;float worst=0;
        while(snapshots>>count>>laps>>tournament) {
            std::vector<StandingRacer> racers(count);
            for(auto &r:racers) {
                require(bool(snapshots>>r.score.flags>>r.score.completedLaps>>r.score.totalTime>>r.progress.current>>r.progress.maximum>>r.rank),"Truncated results snapshot input");
                for(auto &lap:r.score.lapTimes)require(bool(snapshots>>lap),"Truncated input lap time");
            }
            const auto before=racers;const auto actual=makeOriginalRaceResults(racers,int(laps),0,tournament!=0);
            int localPlace;require(bool(snapshots>>localPlace)&&actual.localPlace==localPlace,"Results lost pre-tie local position");
            for(const auto &r:actual.rows) {
                unsigned source,estimated;int position;float total;
                require(bool(snapshots>>source>>position>>estimated>>total)&&r.source==source&&r.position==position&&r.estimated==bool(estimated),"Original result sort/tie/source differs");
                worst=std::max(worst,std::abs(r.score.totalTime-total));
                for(unsigned i=0;i<5;++i){float lap;require(bool(snapshots>>lap),"Truncated output lap time");require(r.score.lapTimes[i]==lap,"Original results lap sanitization differs");}
            }
            for(unsigned i=0;i<count;++i)require(racers[i].score.totalTime==before[i].score.totalTime&&racers[i].rank==before[i].rank&&racers[i].score.lapTimes==before[i].score.lapTimes,"Results snapshot changed live race data");
            ++cases;
        }
        std::cout<<"Results finalization/sanitize/sort/ties="<<cases<<" maximum time error="<<worst<<'\n';
        require(cases==240&&worst<.0005f,"Original final results snapshots differ");
        std::vector<StandingRacer> unfinished(1);unfinished[0].rank=1;
        rejected=false;try{makeOriginalRaceResults(unfinished,3,0,false);}catch(const std::exception &){rejected=true;}
        require(rejected,"Unfinished local player produced final results");
        unfinished[0].score.flags=3;unfinished[0].score.totalTime=std::numeric_limits<float>::quiet_NaN();
        unfinished[0].score.lapTimes[0]=-5;
        const auto invalid=makeOriginalRaceResults(unfinished,3,0,false);
        require(invalid.rows[0].score.totalTime==3599.99f&&invalid.rows[0].score.lapTimes[0]==3599.99f,"Non-finite result was not sanitized");
        std::cout<<"PASS original results: 620 row layouts, 405 scrolling cases, 504 return routes; duplicate pilots/local visibility\n";
    }
    static void resultsArtwork(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        const auto art=loadFrontendResultsArtwork(assets,exe);std::ifstream names(assets+"/results-portraits-oracle.txt");std::string line;unsigned cases=0;
        while(std::getline(names,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            std::istringstream in(line);std::string pilot,id,first,last;
            require(bool(std::getline(in,pilot,'|')&&std::getline(in,id,'|')&&std::getline(in,first,'|')),"Truncated portrait metadata");std::getline(in,last);
            auto plain=[](std::string s){if(s.rfind("/SCREENTEXT_",0)==0)s.erase(0,s.find('/',1)+1);if(s.rfind("~~",0)==0)s.erase(0,2);return s;};
            first=plain(first);last=plain(last);const unsigned i=unsigned(std::stoul(pilot));
            require(art.labels.portraitIds.at(i)==unsigned(std::stoul(id))&&art.labels.names.at(i)==first+(last.empty()?"":" "+last),"Owned portrait/name table differs");++cases;
        }
        require(cases==23,"Missing portrait metadata");
        const auto block=Bytes::read(assets+"/out_spriteblock.bin");unsigned pixels=0;
        for(unsigned i=0;i<23;++i) {
            const auto asset=block.asset(art.labels.portraitIds[i],1,0);const auto &image=art.portraits[i];
            require(image.width==64&&image.height==64,"Unexpected pilot portrait dimensions");
            unsigned x=0,y=0,rowHeight=0;
            for(unsigned page=0;page<asset.u16(12);++page) {
                const unsigned p=asset.u32(16)+page*8,w=asset.u16(p),h=asset.u16(p+2),start=asset.u32(p+4);
                if(x+w>64){x=0;y+=rowHeight;rowHeight=0;}
                for(unsigned v=0;v<h;++v)for(unsigned u=0;u<w;++u) {
                    const unsigned raw=asset.u16(asset.u32(8)+2*asset.u8(start+v*((w+7)&~7u)+u));
                    // Original conversion rotates RGBA5551 into ARGB1555.
                    const uint16_t packed=uint16_t((raw>>1)|(raw<<15));const auto at=((y+h-1-v)*64+x+u)*4;
                    require(image.rgba[at]==((packed>>10)&31)*255/31&&image.rgba[at+1]==((packed>>5)&31)*255/31&&
                            image.rgba[at+2]==(packed&31)*255/31&&image.rgba[at+3]==((packed>>15)?255:0),"Portrait palette/page decode differs");++pixels;
                }
                x+=w;rowHeight=std::max(rowHeight,h);
            }
        }
        bool rejected=false;auto bad=block.asset(art.labels.portraitIds[0],1,0);bad.data.resize(32);
        try{decodeFrontendPortrait(bad);}catch(const std::exception &){rejected=true;}require(rejected,"Truncated portrait accepted");
        std::ifstream clocks(assets+"/results-time-oracle.txt");float time;std::string formatted;cases=0;
        while(clocks>>time>>formatted){require(frontendResultsTime(time)==formatted,"Original precise time formatting differs");++cases;}
        require(cases==90,"Missing results time fixtures");
        std::ifstream bars(assets+"/results-scrollbar-oracle.txt");unsigned up,down,held,slot;float initial,dt,upAfter,downAfter;cases=0;
        while(bars>>up>>down>>held>>initial>>dt>>upAfter>>downAfter>>slot) {
            FrontendResultsScrollbar bar;bar.upAlpha=bar.downAlpha=initial;bar.advance(up!=0,down!=0,dt);
            require(std::abs(bar.upAlpha-upAfter)<.0001f&&std::abs(bar.downAlpha-downAfter)<.0001f,"Original scrollbar fade differs");
            const auto commands=bar.draws(up!=0,down!=0,held);
            require(commands.size()==5+unsigned(up&&(held&0x4000))+unsigned(down&&(held&0x8000)),"Scrollbar input-marker visibility differs");
            const auto it=std::find_if(commands.begin(),commands.end(),[&](const auto &d){return d.slot==slot;});require(it!=commands.end(),"Missing scrollbar sprite");
            int x,y;float sx,sy;require(bool(bars>>x>>y>>sx>>sy)&&it->x==x&&it->y==y&&it->sx==sx&&std::abs(it->sy-sy)<.0001f,"Original scrollbar placement differs");
            for(auto c:it->colour){unsigned expected;require(bool(bars>>expected)&&c==expected,"Original scrollbar colour differs");}++cases;
        }
        require(cases==1056,"Missing scrollbar fixtures");
        std::vector<FrontendResultEntry> entries;std::vector<unsigned> pilots;
        for(unsigned i=0;i<12;++i){pilots.push_back(i==4?0:i);entries.push_back({pilots.back(),int(i+1),i<8?125.125f+i*.55f:-1});}
        const auto stalled=renderFrontendResults(a.frontScene->fonts,art,{{0,1,125},{1,-1,3599.99f}},1,"PLAYER",0);
        require(stalled.rows.size()==2,"A zero-progress rival prevented displaying results");
        const auto panel=renderFrontendResults(a.frontScene->fonts,art,entries,5,"PLAYER",1000);
        require(panel.rows.size()==12,"Missing cached results rows");
        const GLuint base=uploadTexture(panel.base,false);std::vector<GLuint> textures;
        for(const auto &row:panel.rows)textures.push_back(uploadTexture(row,false));
        std::array<GLuint,4> barTextures;for(unsigned i=0;i<4;++i)barTextures[i]=uploadTexture(art.scrollbar[i],false);
        const auto savedPose=a.panelPose;a.panelPose=Mat4::translation({0,0,-1.75f});
        FrontendResultsScroll scroll;scroll.reset(12,5);FrontendResultsScrollbar bar;
        std::vector<uint8_t> previous;
        for(unsigned phase=0;phase<3;++phase) {
            scroll.y=phase==0?0:phase==1?-60:-210;scroll.advance(12,0,0);bar.advance(scroll.moreAbove,scroll.moreBelow,1);
            const auto layout=frontendResultsRows(pilots,5,scroll.y);const auto commands=bar.draws(scroll.moreAbove,scroll.moreBelow,phase==1?0x8000:0);
            for(unsigned eye=0;eye<2;++eye) {
                auto capture=[&] {
                    glClearColor(.025f,.035f,.05f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    const auto view=Mat4::translation({eye?-.032f:.032f,0,0});const auto proj=projection({-.55f,.55f,.55f,-.55f},500);
                    a.drawResultsArtwork(base,textures,layout,art,barTextures,commands,proj*view);
                    std::vector<uint8_t> image(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,image.data());return image;
                };
                const auto image=capture();require(capture()==image,"Results draw advanced animation between eyes");
                if(!previous.empty()){unsigned changed=0;for(unsigned n=0;n<image.size();++n)changed+=image[n]!=previous[n];require(changed>100,"Results scroll/stereo has no visible effect");}
                previous=image;
                std::ofstream out(output+"/results-"+std::to_string(phase)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&image[(y*768+x)*4],3);
            }
        }
        a.panelPose=savedPose;glDeleteTextures(1,&base);glDeleteTextures(GLsizei(textures.size()),textures.data());glDeleteTextures(4,barTextures.data());
        {
            const auto page=a.menuPage,selection=a.selected,course=a.frontCourse,context=a.renderedPanelContext;
            const auto panelAnchor=a.panelPose,origin=a.frontTrackingOrigin;
            const bool menu=a.menu,loaded=a.loaded,career=a.careerPage,details=a.frontDetails,place=a.placeFront,hubEntered=a.frontHubEntered;
            auto scene=*a.frontScene;const auto save=a.careerSave;const auto rules=a.careerRules;auto run=std::move(a.careerRun);
            const auto careerSelection=a.careerSelection;const auto hubContext=a.originalHubContext,preview=a.frontCareerSelection;
            const bool active=a.careerActive,originalHub=a.originalHub;
            a.menu=a.loaded=a.raceResults=true;a.menuPage=0;a.careerPage=false;a.menuFade={};a.pendingMenuAction.reset();
            a.activateResults();require(a.pendingResultsAction==1&&a.menuFade.busy()&&!a.resultsStandings,"Results did not fade before changing scenes");
            for(unsigned i=0;i<120&&!a.resultsStandings;++i)a.advanceMenuFade(1.f/120);
            require(a.standingsOpen()&&a.sceneMenuOpen()&&a.menuFade.busy(),"Results transition did not reach loading");
            a.resultsJobSerial=a.resultsSerial;a.resultsAssetRevision=a.gameRevision;
            a.resultsJob=std::async(std::launch::async,[&] {
                App::ResultsAssets ready;ready.artwork=art;ready.panel=panel;ready.pilots=pilots;ready.localPlace=5;return ready;
            });
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);unsigned polls=0;
            while(!a.resultsReady) {
                const auto uploaded=a.resultsUpload;a.maybeLoadFrontend(1.f/120);++polls;
                require(a.resultsError.empty()&&a.frontError.empty(),"Live results loader failed");
                require(a.resultsUpload<=uploaded+1,"Results uploaded multiple cached textures in one frame");
                require(!a.resultsReady||a.resultsRows.size()==12,"Partially uploaded results became visible");
                a.placeFront=false; // Production head-pose publication boundary, no OpenXR session here.
                require(std::chrono::steady_clock::now()<deadline,"Results staging timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            require(polls>=18&&a.resultsUpload==17&&a.frontScene->hub&&a.frontScene->camera.camera==36&&!a.frontScene->projector.input.primary,"Results lost bounded staging or original cantina camera");
            require(std::equal(panelAnchor.m,panelAnchor.m+16,a.panelPose.m),"Results moved the existing menu anchor");
            a.updatePanel();for(unsigned i=0;i<120&&a.menuFade.busy();++i)a.advanceMenuFade(1.f/120);
            require(!a.menuFade.busy()&&a.menuDestinationReady(),"Results stayed black after all scene/artwork data became ready");
            a.scrollResults(1,.1f);require(std::abs(a.resultsScroll.y+30)<.0001f&&a.resultsHeld==0x4000,"Quest stick up did not reveal earlier results");
            a.scrollResults(-1,.1f);require(std::abs(a.resultsScroll.y+60)<.0001f&&a.resultsHeld==0x8000,"Quest stick down did not reveal later results");
            const bool focus=a.focused;a.focused=false;a.frontMenuSounds={};a.maybeLoadResults(1);
            require(a.resultsFanfare==2&&!a.frontMenuSounds.count,"Results fanfare advanced while unfocused");
            a.focused=true;a.maybeLoadResults(1);require(!a.frontMenuSounds.count,"Results fanfare played early");a.maybeLoadResults(1);
            require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==182&&a.frontMenuSounds.sounds[0].priority==7&&a.frontMenuSounds.sounds[0].pitch==.25f,"Original results fanfare missing");
            a.maybeLoadResults(1);require(a.frontMenuSounds.count==1,"Results fanfare replayed");a.focused=focus;a.frontMenuSounds={};
            a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});a.panelPose=a.frontTrackingOrigin*Mat4::translation({0,0,-1.75f});
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.55f,.55f,.55f,-.55f},500);
                glDepthMask(GL_TRUE);glClearColor(.02f,.025f,.03f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontend(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                std::vector<uint8_t> image(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,image.data());
                std::ofstream out(output+"/results-cantina-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&image[(y*768+x)*4],3);
            }
            a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);a.careerSelection={0,0,0,0};
            auto profile=a.careerSave->profile(0);profile.pilot=0;profile.pilots|=1;profile.tracks.fill(0x7f);profile.name="PLAYER";a.careerSave->setProfile(profile);
            std::promise<void> saving;a.careerWrite=saving.get_future();a.pendingCareerSave=*a.careerSave;
            a.activateResults();require(!a.pendingResultsAction&&!a.requestedResultsDestination,"Results left before progress was saved");
            saving.set_value();a.careerWrite.get();require(a.panelText().find("retry saving")!=std::string::npos,"Results save failure has no retry guidance");a.pendingCareerSave.reset();
            a.careerActive=true;a.careerRun.emplace(*a.careerSave,a.careerRules,a.careerSelection);
            a.backMenu();require(a.pendingResultsAction==3&&a.menuFade.busy(),"Standings Back did not target lap times");
            for(unsigned i=0;i<120&&a.resultsStandings;++i)a.advanceMenuFade(1.f/120);
            require(a.raceResults&&!a.resultsStandings&&a.careerActive,"Standings Back did not return to lap times");
            a.menuFade={};a.resultsStandings=true;a.placeFront=false;a.updatePanel();
            a.activateResults();require(a.pendingResultsAction==2&&a.menuFade.busy(),"Standings confirm did not continue");
            for(unsigned i=0;i<120&&a.raceResults;++i)a.advanceMenuFade(1.f/120);
            require(!a.raceResults&&!a.careerActive&&a.frontendOpen()&&a.menuPage==5&&a.frontCareerSelection&&a.originalHubContext,"Ordinary results did not return to career planet selection");
            a.backMenu();require(a.originalHubOpen()&&a.originalHubRoom==3&&!a.frontCareerSelection,"Planets Back after a career race did not return to main menu");
            {
                const auto selection=a.careerSelection;const bool confirmed=a.confirmedTournament;a.careerSelection.tournament=false;a.careerPage=false;a.originalHub=false;a.originalHubContext.reset();
                a.openPlanetsAfterRace();require(a.frontendOpen()&&a.menuPage==5&&!a.frontCareerSelection&&a.originalHubContext,"Free race did not return to planets");
                a.backMenu();require(a.originalHubOpen()&&a.originalHubRoom==3,"Planets Back after a free race did not return to main menu");
                a.originalHub=false;a.originalHubContext.reset();a.careerSelection=selection;a.confirmedTournament=confirmed;
            }
            a.menuFade={};a.raceResults=a.resultsStandings=true;a.careerPage=false;a.menuPage=0;
            auto p=a.careerSave->profile(0);p.tracks[0]=0x7f;a.careerSave->setProfile(p);
            a.careerRun.emplace(*a.careerSave,a.careerRules,CareerRaceSelection{0,0,6,0});a.careerActive=true;
            a.resultsAssets->localPlace=1;a.activateResults();
            require(a.requestedResultsDestination==FrontendResultsDestination::CircuitCeremony&&a.pendingResultsAction==4&&a.menuFade.busy()&&a.standingsOpen(),"Circuit ceremony was silently replaced by normal course selection");
            a.pendingResultsAction=0;a.menuFade={};
            a.resultsError="fixture";a.backMenu();require(a.pendingResultsAction==3,"Results loading error has no escape");
            for(unsigned i=0;i<120&&a.resultsStandings;++i)a.advanceMenuFade(1.f/120);
            require(!a.resultsStandings&&a.raceResults,"Results error could not return to lap times");a.menuFade={};a.resultsStandings=true;
            a.activateResults();require(!a.resultsAssets&&!a.resultsReady&&a.resultsError.empty(),"Results error could not retry");
            a.resultsJobSerial=a.resultsSerial;a.resultsAssetRevision=a.gameRevision;
            a.resultsJob=std::async(std::launch::async,[]{return App::ResultsAssets{};});++a.resultsSerial;a.resultsStandings=a.raceResults=false;
            while(a.resultsJob.valid()){a.maybeLoadResults(0);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(!a.resultsAssets&&!a.resultsReady,"An obsolete result worker published after its race was reset");
            a.clearResultsAssets();a.resultsStandings=a.raceResults=false;a.pendingResultsAction=0;a.requestedResultsDestination.reset();a.menuFade={};
            a.menuPage=page;a.selected=selection;a.frontCourse=course;a.renderedPanelContext=context;a.panelPose=panelAnchor;a.frontTrackingOrigin=origin;
            a.menu=menu;a.loaded=loaded;a.careerPage=career;a.frontDetails=details;a.placeFront=place;a.frontHubEntered=hubEntered;
            a.careerSave=save;a.careerRules=rules;a.careerRun=std::move(run);a.careerActive=active;a.careerSelection=careerSelection;
            a.originalHubContext=hubContext;a.frontCareerSelection=preview;a.originalHub=originalHub;*a.frontScene=std::move(scene);a.lastPanel.clear();
            std::cout<<"PASS live results scene fade/load, one-texture staging, cantina stereo, stable anchor, save guard, planet return and preserved ceremony route\n";
        }
        require(glGetError()==GL_NO_ERROR,"Results artwork GL error");
        std::cout<<"PASS 23 portrait/name mappings, "<<pixels<<" palette/page pixels, 90 original time strings, 1056 scrollbar commands and cached stereo results layers\n";
    }
    static void unlockFlow(App &a,const FrontendUnlockScene &prepared,const std::string &exe) {
        require(!a.unlockJob.valid()&&!a.pendingCareerSave,"Unlock fixture requires idle workers/save");
        const auto page=a.menuPage,selection=a.selected,course=a.frontCourse,context=a.renderedPanelContext;
        const auto anchor=a.panelPose,origin=a.frontTrackingOrigin;const auto saved=a.careerSave;const auto rules=a.careerRules;auto run=std::move(a.careerRun);
        const auto selectedCareer=a.careerSelection;const auto hubContext=a.originalHubContext,preview=a.frontCareerSelection;
        const bool menu=a.menu,loaded=a.loaded,career=a.careerPage,active=a.careerActive,focus=a.focused,place=a.placeFront,hub=a.originalHub,hubEntered=a.frontHubEntered;
        const int oldUnlock=a.resultsUnlockedPilot,oldPrize=a.resultsPrize;const bool oldPresented=a.unlockPresented;const auto assetRevision=a.activeGameRevision;
        a.menu=a.loaded=a.raceResults=a.focused=true;a.menuPage=0;a.careerPage=a.resultsStandings=false;a.menuFade={};a.pendingMenuAction.reset();
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        auto profile=a.careerSave->profile(0);profile.pilot=0;profile.pilots=1;profile.tracks.fill(0x7f);profile.completed=0xf;profile.name="PLAYER";a.careerSave->setProfile(profile);
        CareerRaceSelection chosen;bool found=false;
        for(unsigned c=0;c<4&&!found;++c)for(unsigned t=0;t<a.careerRules.counts[c];++t) {
            if(a.careerRules.courses[a.careerRules.trackIds[c*7+t]].favorite==prepared.racer.pilot){chosen={0,c,t,0};found=true;break;}
        }
        require(found,"No course can unlock the prepared favorite racer");a.careerRun.emplace(*a.careerSave,a.careerRules,chosen);a.careerActive=true;
        OriginalRandom random;const auto award=a.careerRun->finish(1,0,random);a.captureCareerAward(award);
        require(a.resultsUnlockedPilot==int(prepared.racer.pilot)&&!a.unlockPresented,"Finished career award did not retain newly unlocked racer");
        a.careerSave=a.careerRun->result();a.careerSelection=chosen;a.careerSelection.circuit=award.nextCircuit;a.careerSelection.track=award.nextTrack;
        const auto committed=a.careerSave->encode();
        std::promise<void> saving;a.careerWrite=saving.get_future();a.pendingCareerSave=*a.careerSave;
        a.activateResults();require(!a.pendingResultsAction&&!a.unlockPresented,"Unlock began before awarded save completed");
        saving.set_value();a.careerWrite.get();a.pendingCareerSave.reset();a.activateResults();
        require(a.pendingResultsAction==1&&a.menuFade.busy(),"New racer did not fade from lap results");
        for(unsigned i=0;i<120&&!a.unlockOpen();++i)a.advanceMenuFade(1.f/120);
        require(a.unlockOpen()&&a.unlockPresented&&!a.standingsOpen()&&a.sceneMenuOpen(),"Earned racer did not enter original unlock scene");
        a.unlockRevision=a.gameRevision;a.unlockJobSerial=a.resultsSerial;
        a.unlockJob=std::async(std::launch::async,[prepared]{return prepared;});
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned polls=0;
        while(!a.unlockReady) {
            a.maybeLoadFrontend(1.f/120);++polls;require(a.unlockError.empty(),"Live unlock loader failed");
            require(!a.unlockScene||a.unlockScene->timeline.remaining==12,"Unlock clock ran during staging");a.placeFront=false;
            require(std::chrono::steady_clock::now()<deadline,"Live unlock staging timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(polls>1&&a.unlockUpload==11&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Unlock lost bounded GPU staging or stable menu anchor");
        a.updatePanel();for(unsigned i=0;i<120&&a.menuFade.busy();++i)a.advanceMenuFade(1.f/120);
        require(!a.menuFade.busy()&&a.menuDestinationReady()&&a.panelHitRegions.empty(),"Unlock reveal retained utility controls or stayed black");
        a.focused=false;a.maybeLoadFrontend(.2f);a.focused=true;a.maybeLoadFrontend(0);a.placeFront=true;a.maybeLoadFrontend(.2f);a.placeFront=false;
        require(a.unlockScene->timeline.remaining==12,"Hidden/nonrendered/origin-pending unlock advanced");
        unsigned frames=0;while(!a.pendingResultsAction&&frames<1500){a.maybeLoadFrontend(1.f/120);++frames;}
        require(a.pendingResultsAction==1&&frames>=1439&&frames<=1442,"Unlock did not return after original12seconds");
        for(unsigned i=0;i<120&&a.unlockOpen();++i)a.advanceMenuFade(1.f/120);
        require(a.standingsOpen()&&!a.unlockScene&&a.careerSave->encode()==committed&&a.unlockPresented,"Unlock exit lost saved award or skipped standings");
        a.menuFade={};a.resultsStandings=false;a.activateResults();
        for(unsigned i=0;i<120&&!a.resultsStandings;++i)a.advanceMenuFade(1.f/120);
        require(a.standingsOpen()&&!a.unlockActive,"Earned unlock replayed on repeated results acceptance");
        for(bool back:{false,true}) {
            a.menuFade={};a.resultsStandings=false;a.unlockActive=a.unlockReady=true;a.unlockRevision=a.gameRevision;a.placeFront=false;
            a.unlockScene=std::make_unique<FrontendUnlockScene>(prepared);
            if(back)a.backMenu();else a.activateResults();
            require(a.pendingResultsAction==1&&a.unlockScene->timeline.done,"Unlock accept/cancel did not skip");
            for(unsigned i=0;i<120&&a.unlockOpen();++i)a.advanceMenuFade(1.f/120);
            require(a.standingsOpen(),"Skipped unlock did not return to standings");
        }
        a.menuFade={};a.resultsStandings=false;a.unlockActive=true;a.unlockError="fixture";a.activateResults();
        require(a.unlockError.empty()&&!a.unlockReady&&!a.unlockScene,"Unlock failure could not retry");
        a.activeGameRevision="changed";a.maybeLoadUnlock(0);require(!a.unlockError.empty(),"Unlock accepted assets from a different race revision");a.activeGameRevision=assetRevision;
        a.backMenu();require(a.pendingResultsAction==1,"Unlock failure could not return to results");
        for(unsigned i=0;i<120&&a.unlockOpen();++i)a.advanceMenuFade(1.f/120);
        require(a.standingsOpen(),"Failed unlock silently skipped standings");a.raceResults=a.resultsStandings=false;a.menuFade={};a.clearUnlockAssets();
        for(bool failure:{false,true}) {
            std::promise<FrontendUnlockScene> obsolete;a.unlockJob=obsolete.get_future();a.unlockJobSerial=a.resultsSerial;a.unlockRevision=a.gameRevision;++a.resultsSerial;
            if(failure)obsolete.set_exception(std::make_exception_ptr(std::runtime_error("obsolete")));else obsolete.set_value(FrontendUnlockScene{});
            a.maybeLoadUnlock(0);require(!a.unlockScene&&a.unlockError.empty()&&!a.unlockJob.valid(),"Obsolete unlock worker published data/error");
        }
        a.clearUnlockAssets();a.pendingResultsAction=0;a.frontMenuSounds={};a.menuPage=page;a.selected=selection;a.frontCourse=course;a.renderedPanelContext=context;a.panelPose=anchor;a.frontTrackingOrigin=origin;
        a.menu=menu;a.loaded=loaded;a.careerPage=career;a.careerActive=active;a.focused=focus;a.placeFront=place;a.originalHub=hub;a.frontHubEntered=hubEntered;
        a.careerSave=saved;a.careerRules=rules;a.careerRun=std::move(run);a.careerSelection=selectedCareer;a.originalHubContext=hubContext;a.frontCareerSelection=preview;
        a.resultsUnlockedPilot=oldUnlock;a.resultsPrize=oldPrize;a.unlockPresented=oldPresented;a.lastPanel.clear();
        std::cout<<"PASS actual earned racer capture, save gate, unlock fade/staging/pause/auto-return, one-time presentation, accept/cancel, retry/back, changed assets and obsolete worker isolation\n";
    }
    static void vehicleIntroScene(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        const auto origin=a.frontTrackingOrigin;a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});
        for(bool tournament:{false,true}) {
            auto scene=loadFrontendVehicleIntro(assets,exe,tournament,0x22e01);std::array<GpuPart,15> parts;unsigned upload=0,polls=0;
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
            while(upload<parts.size()) {
                const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
                do{if(!parts[upload].uploadNext(scene.part(upload)))++upload;}while(upload<parts.size()&&std::chrono::steady_clock::now()<until);
                ++polls;require(std::chrono::steady_clock::now()<deadline,"Vehicle intro GPU staging timed out");
            }
            require(polls>1&&scene.time==0,"Vehicle intro staging advanced time or lost bounded upload");
            const float times[]{0,2,6,14};
            for(unsigned capture=0;capture<4;++capture) {
                while(scene.time<times[capture]&&!scene.timeline.done)scene.advance(1.f/120);
                for(unsigned eye=0;eye<2;++eye) {
                    const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                    auto draw=[&] {
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.025f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawVehicleIntroScene(scene,parts,proj,tracked);std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                    };
                    const auto shown=draw();require(draw()==shown,"Vehicle intro rendering advanced stereo clocks");
                    if(capture==2) {
                        require(scene.timeline.phase==3,"Vehicle intro inspection missed guide-follow phase");
                        std::vector<GpuMesh> hidden;hidden.swap(parts[13+scene.selectedGuide].meshes);const auto absent=draw();hidden.swap(parts[13+scene.selectedGuide].meshes);
                        unsigned changed=0;for(unsigned i=0;i<shown.size();++i)changed+=shown[i]!=absent[i];
                        if(changed<=100)std::cerr<<"Vehicle intro tournament="<<tournament<<" eye="<<eye<<" guide pixels="<<changed<<'\n';
                        require(changed>100,"Selected intro guide missing from authored follow view");
                    }
                    std::ofstream out(output+"/vehicle-intro-"+std::to_string(tournament)+"-"+std::to_string(capture)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&shown[(y*768+x)*4],3);
                }
            }
            require(scene.timeline.done,"Composed vehicle intro did not finish");for(auto &part:parts)part.clear();
        }
        a.frontTrackingOrigin=origin;require(glGetError()==GL_NO_ERROR,"Vehicle intro GLES error");
        std::cout<<"PASS15part original cantina intro composition,projector/planet fades,pilot/droid follow-view pixel contribution,bounded staging and16repeat-stable stereo captures\n";
    }
    static void freeRaceOptionFlow(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        a.menuFade={};a.pendingMenuAction.reset();a.leaveOriginalHubToSetup();a.careerPage=false;
        a.menu=a.loaded=a.focused=true;a.careerActive=a.raceResults=false;a.frontCareerSelection.reset();
        a.menuPage=5;a.frontDetails=true;a.selected=44;a.freeRaceOptions={};a.activeRaceOptions={};a.placeFront=false;
        const auto anchor=a.panelPose,origin=a.frontTrackingOrigin;
        a.lastPanel.clear();a.updatePanel();require(a.mainMenuActions()==std::vector<int>({44,45,46,35,37})&&a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==5&&a.panelHitRegions.empty(),"Free course options lack authored pointer/action rows");
        a.dispatchMenuAction(1,false);require(a.freeRaceOptions.laps==4&&a.reloadTrack&&!a.loadAttempted,"Lap row did not request configured reload");
        a.dispatchMenuAction(1,false);a.dispatchMenuAction(1,false);require(a.freeRaceOptions.laps==1,"Free lap option did not wrap5to1");
        a.selected=45;a.dispatchMenuAction(1,false);require(a.freeRaceOptions.racers==1,"Racer option did not wrap12to1");
        a.dispatchMenuAction(1,false);require(a.freeRaceOptions.racers==2,"Racer option did not select2");
        a.selected=46;a.dispatchMenuAction(1,false);require(a.freeRaceOptions.difficulty==1,"Fast option did not map to+1");
        a.dispatchMenuAction(1,false);require(a.freeRaceOptions.difficulty==-1,"Slow option did not map to-1");
        a.dispatchMenuAction(1,false);require(a.freeRaceOptions.difficulty==0,"Average option did not map to0");
        a.lastPanel.clear();a.updatePanel();
        for(unsigned row=0;row<5;++row) {
            const auto &r=a.courseOptionsHitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
            const int previous=a.selected;a.frontMenuSounds={};
            require(a.pointerOption(hit)==int(row)&&a.selectPointerOption(int(row))&&a.selected==a.mainMenuActions()[row],"Authored option pointer selected wrong value");
            require(a.frontMenuSounds.count==unsigned(previous!=a.selected)&&(!a.frontMenuSounds.count||a.frontMenuSounds.sounds[0].sound==88),"Course option focus sound missing or duplicated");
            a.frontMenuSounds={};require(a.selectPointerOption(int(row))&&!a.frontMenuSounds.count,"Stationary option pointer repeated sound");
        }
        require(a.pointerOption({.6f,0,0})==-1,"Hologram activates course options");
        a.lastPanel.clear();a.updatePanel();const auto key=a.lastPanel;const auto texture=a.courseOptionsHighlight;
        a.originalHubPhase=.375f;a.updatePanel();require(a.lastPanel==key&&a.courseOptionsHighlight==texture&&a.courseOptionsPanelReady,"Course pulse invalidated cached artwork");
        auto rememberLoad=[&] {
            a.loadingIndex=a.trackIndex;a.loadingMirrored=a.mirrored;a.loadingPilot=a.settings.pilot;
            a.loadingRevision=a.gameRevision;a.loadingCareerRevision=a.careerLoadRevision;a.loadingRaceOptions=a.desiredRaceOptions();
        };
        rememberLoad();require(a.loadingTrackMatches(a.gameRevision),"Matching race option request rejected");
        const auto requested=a.loadingRaceOptions;
        std::promise<PreparedTrack> staleFailure;a.trackJob=staleFailure.get_future();
        a.selected=44;a.dispatchMenuAction(1,false);require(!a.loadingTrackMatches(a.gameRevision)&&a.loadingRaceOptions==requested,"Changing options mutated pending request snapshot");
        staleFailure.set_exception(std::make_exception_ptr(std::runtime_error("obsolete race-option worker failure")));
        require(a.discardObsoleteTrackJob(a.gameRevision)&&!a.trackJob.valid()&&a.reloadTrack&&!a.loadAttempted,"Obsolete options worker failure poisoned retry");
        rememberLoad();std::promise<PreparedTrack> staleSuccess;a.trackJob=staleSuccess.get_future();
        a.selected=45;a.dispatchMenuAction(1,false);staleSuccess.set_value(PreparedTrack{});
        require(a.discardObsoleteTrackJob(a.gameRevision)&&!a.trackJob.valid(),"Obsolete options worker success was accepted");
        rememberLoad();std::promise<PreparedTrack> current;a.trackJob=current.get_future();current.set_value(PreparedTrack{});
        require(!a.discardObsoleteTrackJob(a.gameRevision)&&a.trackJob.valid(),"Current options worker was discarded");a.trackJob.get();
        auto track=loadTrack(assets,115,74);CollisionWorld geometry(std::move(track.collision));TrackQueries world(geometry);
        auto route=std::make_shared<TrackRoute>(track.route,geometry);const auto course=readCourseRaceInfo(exe,115,74);
        const auto snapshot=a.desiredRaceOptions();const auto field=App::makeRaceField(exe,route,course,0,std::nullopt,snapshot);
        require(field->size()==unsigned(snapshot.racers)&&field->lapCount()==snapshot.laps&&field->reset(world),"Production field factory ignored option snapshot");
        for(size_t slot=0;slot<field->size();++slot)require(field->vehicle(slot).race().lapCount==snapshot.laps,"Published field racers lost option laps");
        a.careerActive=true;require(a.desiredRaceOptions()==RaceSessionOptions{}&&!a.changeFreeRaceOption(FrontendCourseOption::Laps,1),"Free options leaked into tournament defaults");a.careerActive=false;
        for(unsigned frame=0;frame<120;++frame){a.maybeLoadFrontend(1.f/120);a.placeFront=false;}
        const auto recordSave=a.careerSave;const bool recordMirror=a.mirrored;
        a.careerSave=CareerSave::fresh(a.careerRules);a.mirrored=false;a.lastPanel.clear();a.updatePanel();const auto emptyRecordKey=a.lastPanel;
        for(bool mirror:{false,true}) {
            RaceScore score;score.flags=2;score.completedLaps=3;score.totalTime=mirror?93:69;
            score.lapTimes=mirror?std::array<float,5>{32,31,30,0,0}:std::array<float,5>{24,23,22,0,0};
            a.careerSave->recordRace(a.recordCourse(a.frontCourse),mirror,score,3,mirror?"MIRRORED":"ORIGINAL",mirror?2:0);
        }
        a.updatePanel();require(a.lastPanel!=emptyRecordKey&&a.courseInfoSnapshot().records[0].seconds==69&&a.courseInfoSnapshot().records[1].seconds==22,"New saved records did not invalidate course art");
        const auto normalKey=a.lastPanel;a.mirrored=true;a.updatePanel();
        require(a.lastPanel!=normalKey&&a.courseInfoSnapshot().records[0].seconds==93&&a.courseInfoSnapshot().records[1].pilot==2&&a.courseInfoSnapshot().records[0].holder=="MIRRORED","Course header read wrong layout record table");
        a.mirrored=false;
        a.lastPanel.clear();a.updatePanel();
        for(unsigned eye=0;eye<2;++eye) {
            const auto tracked=origin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
            glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            a.drawFrontend(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            std::ofstream out(output+"/course-info-records-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
        }
        require(std::equal(anchor.m,anchor.m+16,a.panelPose.m)&&std::equal(origin.m,origin.m+16,a.frontTrackingOrigin.m),"Free race options moved menu origins");
        require(glGetError()==GL_NO_ERROR,"Free race options GLES error");
        a.careerSave=recordSave;a.mirrored=recordMirror;
        a.freeRaceOptions={};a.loadingRaceOptions={};a.activeRaceOptions={};a.reloadTrack=false;a.loadAttempted=false;
        a.menuPage=0;a.frontDetails=false;
        std::cout<<"PASS live free-course lap/racer/AI rows,pointers,original wrapping and-1/0/+1speed mapping,immutable load keys,stale worker success/failure isolation,production field configuration,tournament defaults and stable stereo menus\n";
    }
    static void tournamentCourseOptionFlow(App &a,const std::string &output) {
        const auto saved=a.careerSave;const auto choice=a.careerSelection;const bool mirror=a.mirrored;
        a.leaveOriginalHubToSetup();a.careerSave=CareerSave::fresh(a.careerRules);a.careerSelection={0,0,0,0};
        a.menu=a.loaded=true;a.careerActive=a.careerPage=a.raceResults=false;a.frontDetails=true;a.menuPage=5;a.frontCourse=0;
        a.frontCareerSelection=a.careerSelection;a.placeFront=false;const auto anchor=a.panelPose,origin=a.frontTrackingOrigin;
        const auto pristine=a.careerSave->encode();
        auto refresh=[&] {a.lastPanel.clear();a.updatePanel();require(a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==a.mainMenuActions().size(),"Tournament option artwork missing");};
        auto pointers=[&] {
            for(unsigned row=0;row<a.courseOptionsHitRects.size();++row) {
                const auto &r=a.courseOptionsHitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                require(a.pointerOption(hit)==int(row)&&a.selectPointerOption(int(row))&&a.selected==a.mainMenuActions()[row],"Tournament authored pointer mismatch");
            }
        };
        auto capture=[&](const char *name) {
            refresh();pointers();a.selected=a.mainMenuActions().front();refresh();
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=origin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontend(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/course-info-"+name+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
        };
        require(a.courseDetailRows()==std::vector<FrontendCourseOption>{FrontendCourseOption::Winnings}&&a.mainMenuActions()==std::vector<int>({48,35,37}),"Fresh tournament options differ from original");
        refresh();a.selected=48;
        constexpr int secondPlace[]{700,600,0};
        for(unsigned purse=0;purse<3;++purse) {
            require(a.frontCareerSelection->purse==purse,"Winnings row lost candidate purse");
            CareerRun run(*a.careerSave,a.careerRules,*a.frontCareerSelection);OriginalRandom random;
            require(run.finish(2,0,random).money==secondPlace[purse],"Displayed purse did not reach actual tournament award");
            a.dispatchMenuAction(1,false);
        }
        require(a.frontCareerSelection->purse==0&&a.careerSave->encode()==pristine,"Purse cycling changed saved profile or failed wrap");
        a.dispatchMenuAction(-1,false);require(a.frontCareerSelection->purse==2,"Winnings left wrap differs");capture("winnings");
        a.selected=35;a.change(1,true);require(a.careerSelection.purse==2&&!a.frontCareerSelection,"Use course did not commit purse");
        a.careerPage=false;a.menuPage=5;a.frontDetails=true;a.frontCareerSelection=a.careerSelection;
        a.pendingCareerSave=*a.careerSave;require(!a.changeCourseDetailOption(FrontendCourseOption::Winnings,1),"Pending save accepted option changes");a.pendingCareerSave.reset();
        auto profile=a.careerSave->profile(0);profile.tracks[0]|=2;a.careerSave->setProfile(profile);
        require(a.courseDetailRows().empty()&&!a.changeCourseDetailOption(FrontendCourseOption::Winnings,1),"Earned course prize can still change winnings");
        a.careerSave->image[8]|=0x20;require(a.courseDetailRows().empty(),"Global free mirror flag unlocked partial tournament profile");
        profile.bestPlaces={0x3fff,0x3fff,0x3fff,0xff};profile.tracks={0x7f,0x7f,0x7f};profile.completed=15;a.careerSave->setProfile(profile);
        require(a.courseDetailRows()==std::vector<FrontendCourseOption>{FrontendCourseOption::Mirror}&&a.mainMenuActions()==std::vector<int>({47,35,37}),"Completed tournament profile lacks Mirror");
        a.selected=47;a.dispatchMenuAction(1,false);require(a.frontCareerSelection->mirrored&&!a.careerSelection.mirrored,"Mirror preview did not remain a candidate");capture("mirror");
        a.selected=35;a.change(1,true);require(a.careerSelection.mirrored&&!a.frontCareerSelection,"Use course dropped mirrored candidate");
        a.careerPage=false;a.menuPage=5;a.frontDetails=true;a.frontCareerSelection=a.careerSelection;a.careerSelection.slot=1;
        require(!a.changeCourseDetailOption(FrontendCourseOption::Mirror,1)&&a.courseDetailRows().empty(),"Changed profile accepted stale option");
        a.careerSelection.slot=0;a.frontCareerSelection.reset();a.careerActive=false;a.mirrored=false;
        require(a.mainMenuActions()==std::vector<int>({47,44,45,46,35,37}),"Global unlocked free Mirror row missing");
        a.selected=47;a.dispatchMenuAction(1,false);require(a.mirrored&&a.reloadTrack&&!a.loadAttempted,"Free Mirror did not request matching race load");
        refresh();pointers();
        require(std::equal(anchor.m,anchor.m+16,a.panelPose.m)&&std::equal(origin.m,origin.m+16,a.frontTrackingOrigin.m)&&glGetError()==GL_NO_ERROR,"Tournament options changed origin or failed GLES");
        a.careerSave=saved;a.careerSelection=choice;a.mirrored=mirror;a.frontCareerSelection.reset();a.menuPage=0;a.frontDetails=false;
        a.reloadTrack=false;a.loadAttempted=false;a.lastPanel.clear();
        std::cout<<"PASS live tournament Winnings/Mirror presence,pointers,purse award binding,confirmation,save/stale-profile guards,independent free/tournament unlocks and stable stereo artwork\n";
    }
    static void vehicleIntroFlow(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        a.menuFade={};a.pendingMenuAction.reset();a.pendingVehicleIntroAction=0;
        a.vehicleIntroActive=false;a.clearVehicleIntroAssets();a.vehicleIntroRequest.reset();
        a.leaveOriginalHubToSetup();a.menu=true;a.careerPage=false;a.careerActive=false;a.raceResults=false;
        a.menuPage=0;a.careerSelection={0,0,0,0};a.confirmedCareerProfile.reset();a.confirmedCareerAssets.clear();a.focused=true;
        {auto profile=a.careerSave->profile(0);profile.name="VR flow";a.careerSave->setProfile(profile);}
        const auto anchor=a.panelPose,origin=a.frontTrackingOrigin;
        const auto saved=a.careerSave->encode();
        auto tick=[&](float dt=1.f/120) {
            a.maybeLoadFrontend(dt);
            if(a.vehicleIntroViewReady()||(a.frontendOpen()&&!a.vehicleIntroOpen()&&a.frontReady&&a.frontRacerReady)||a.originalHubOpen()) {
                a.placeFront=false;a.updatePanel();
            }else a.renderedPanelContext=a.panelContext(); // Android utility loading/status surface.
            a.pollCareer();a.advanceMenuFade(dt);
            require(a.vehicleIntroError.empty(),"Live intro failed unexpectedly");
        };
        auto until=[&](auto ready) {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(45);
            do{tick();require(std::chrono::steady_clock::now()<deadline,"Live intro/profile route timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(!ready());
        };
        a.selected=23;a.dispatchMenuAction();until([&]{return !a.menuFade.busy();});
        require(a.careerPage&&!a.originalHubOpen()&&!a.vehicleIntroOpen()&&!a.careerProfileConfirmed(),"First Tournament bypassed explicit profile confirmation");
        a.selected=0;a.dispatchMenuAction();until([&]{return a.vehicleIntroViewReady()&&!a.menuFade.busy();});
        require(a.vehicleIntroScene->selectedGuide==1&&a.vehicleIntroUpload==15&&a.frontCareerSelection&&a.menuPage==6,"Profile confirmation did not enter staged original screen18");
        require(!a.selectPointerOption(0)&&a.pointerOption({0,0,0})==-1,"Intro accepted stale browser pointers");
        const auto stopped=a.vehicleIntroScene->time;a.focused=false;
        for(int i=0;i<20;++i)tick(.1f);
        require(a.vehicleIntroScene->time==stopped&&!a.vehicleIntroScene->sounds.count,"Focus-paused live intro advanced/sounded");a.focused=true;
        a.placeFront=true;a.maybeLoadFrontend(.1f);require(a.vehicleIntroScene->time==stopped,"Unplaced live intro advanced");a.placeFront=false;
        bool captured=false;
        for(unsigned i=0;i<6000&&a.vehicleIntroOpen();++i) {
            tick();
            if(a.vehicleIntroViewReady()&&a.vehicleIntroScene->timeline.phase==3&&!captured) {
                captured=true;
                for(unsigned eye=0;eye<2;++eye) {
                    const auto tracked=origin*Mat4::translation({eye?.032f:-.032f,0,0});
                    const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawVehicleIntroScene(*a.vehicleIntroScene,a.vehicleIntroParts,proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                    std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    std::ofstream out(output+"/vehicle-intro-live-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                }
            }
        }
        until([&]{return !a.menuFade.busy()&&a.menuDestinationReady();});
        require(captured&&!a.vehicleIntroOpen()&&a.careerProfileConfirmed()&&a.frontendOpen()&&a.menuPage==6&&a.frontRacerReady,"Completed intro failed to reveal racer browser");
        require(a.careerSave->encode()==saved&&!a.pendingCareerSave,"Profile intro changed career save");
        require(std::equal(anchor.m,anchor.m+16,a.panelPose.m)&&std::equal(origin.m,origin.m+16,a.frontTrackingOrigin.m),"Intro/browser handoff moved tracked origins");
        // The initial choice waits for its save, exposes retry on failure, and
        // follows the owned initial-entry route to planet selection.
        std::promise<void> racerSave;a.careerWrite=racerSave.get_future();
        a.selected=39;a.dispatchMenuAction();tick();
        require(a.profileRacerSaving&&a.menuPage==6&&a.pendingCareerSave&&!a.namePage,"Initial racer escaped its save gate");
        racerSave.set_exception(std::make_exception_ptr(std::runtime_error("fixture racer save failure")));tick();
        require(a.profileRacerSaving&&a.pendingCareerSave&&!a.careerWrite.valid()&&a.menuPage==6,"Failed initial racer save lost retry or navigated");
        a.dispatchMenuAction();until([&]{return !a.careerWrite.valid()&&!a.menuFade.busy()&&a.menuDestinationReady();});
        require(a.menuPage==5&&a.selected==35&&a.profileEntrySelection&&a.profileEntryStage==App::ProfileEntryStage::Planet&&!a.profileRacerSaving,"Saved initial racer skipped planet selection or retained the removed course action");
        a.lastPanel.clear();a.updatePanel();
        require(a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==6+a.courseSelectionSnapshot().count,
            "Saved initial racer could not immediately render the retail planet selector");
        require(readCareerSave(output+"/career.dat").profile(0).pilot==a.careerPilot,"Initial racer selection was not persisted");
        a.dispatchMenuAction(1,true,true);until([&]{return !a.menuFade.busy()&&a.menuDestinationReady();});
        require(a.menuPage==6&&a.profileEntryStage==App::ProfileEntryStage::Racer&&!a.vehicleIntroOpen(),"Initial planet Back did not return to racer selection");
        a.selected=39;a.dispatchMenuAction();until([&]{return !a.careerWrite.valid()&&a.menuPage==5&&a.menuDestinationReady();});
        a.selected=35;a.dispatchMenuAction();tick();a.dispatchMenuAction();until([&]{return a.originalHubOpen()&&!a.menuFade.busy()&&a.menuDestinationReady();});
        require(!a.profileEntrySelection,"Confirmed initial course retained profile-entry intent");
        // A normal Change Vehicle action bypasses screen18.
        a.updatePanel();
        const auto actions=a.hubActions();a.selected=int(std::find(actions.begin(),actions.end(),FrontendHubAction::Racer)-actions.begin());
        a.dispatchMenuAction();until([&]{return !a.menuFade.busy()&&a.menuDestinationReady();});
        require(a.menuPage==6&&!a.vehicleIntroOpen(),"Change Vehicle replayed initial profile intro");
        a.leaveFrontend();
        // Legacy unnamed Quest saves use recovered profile artwork as a VR fallback. The PC ENTER_NAME state itself is an immediate save step.
        a.profileAssetsRevision=a.gameRevision;
        a.profileAssetsJob=std::async(std::launch::async,[&]{return loadFrontendProfileAssets(output+"/profile-images",exe);});
        {auto profile=a.careerSave->profile(0);profile.name.clear();a.careerSave->setProfile(profile);}
        a.confirmCareerProfile();a.menuFade.phase=FrontendSceneFade::Phase::Loading;a.menuFade.ramp.alpha=a.menuFade.ramp.drawnAlpha=255;a.skipVehicleIntro();
        until([&]{return !a.menuFade.busy()&&a.menuDestinationReady();});
        a.selected=39;a.dispatchMenuAction();until([&]{return !a.careerWrite.valid()&&a.namePage&&a.profileMenuReady()&&!a.menuFade.busy();});
        require(a.profileEntryStage==App::ProfileEntryStage::Name&&a.nameDraft.empty(),"New initial profile skipped name entry");
        require(a.profileMenuOpen()&&a.profileCaret&&a.profileActions.size()==5,"Initial name fallback lacks original field/caret/five VR actions");
        for(unsigned eye=0;eye<2;++eye) {
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            const auto tracked=origin*Mat4::translation({eye?.032f:-.032f,0,0});
            a.drawMenuPanel(projection({-.65f,.65f,.65f,-.65f},500)*inverseRigid(tracked));
            std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            std::ofstream out(output+"/initial-name-live-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
        }
        a.dispatchMenuAction(1,true,true);until([&]{return a.menuPage==6&&!a.menuFade.busy()&&a.menuDestinationReady();});
        require(!a.namePage&&a.profileEntryStage==App::ProfileEntryStage::Racer,"Name cancel did not restore initial racer selection");
        a.selected=39;a.dispatchMenuAction();until([&]{return !a.careerWrite.valid()&&a.namePage&&a.profileMenuReady();});
        a.selected=3;a.dispatchMenuAction();require(!a.pendingCareerSave&&a.namePage,"Empty profile name was accepted");
        a.nameDraft="Stale";require(!a.profileInputReady()&&!a.selectPointerOption(0),"Changed initial name kept stale character target");
        a.dispatchMenuAction();require(!a.pendingCareerSave,"Stale initial name accepted A");until([&]{return a.profileMenuReady();});
        const auto ok=std::find(a.profileActions.begin(),a.profileActions.end(),3);require(ok!=a.profileActions.end()&&a.selectPointerOption(int(ok-a.profileActions.begin())),"Original initial-name OK pointer missing");
        std::string typedReply;a.nameKeyboard.show=[&](int request,const std::string &text,unsigned){typedReply=std::to_string(request)+":o:"+text;};
        a.nameKeyboard.read=[&]{return typedReply;};until([&]{a.updateNameKeyboard(.01f);return a.nameKeyboard.open;});
        typedReply=std::to_string(a.nameKeyboard.request)+":d:Quest VR ";
        until([&]{a.updateNameKeyboard(.01f);return !a.nameKeyboard.open&&!a.nameKeyboard.submit;});a.nameKeyboard.show=nullptr;
        until([&]{return !a.careerWrite.valid()&&!a.namePage&&a.menuPage==5&&a.menuDestinationReady();});
        require(readCareerSave(output+"/career.dat").profile(0).name=="Quest VR","Initial profile name was not saved before planet entry");
        a.selected=35;a.dispatchMenuAction();tick();a.dispatchMenuAction();until([&]{return a.originalHubOpen()&&a.menuDestinationReady();});
        require(std::equal(anchor.m,anchor.m+16,a.panelPose.m)&&std::equal(origin.m,origin.m+16,a.frontTrackingOrigin.m),"Initial name/course routes moved tracked origins");
        // Skip during black loading does not wait for a worker or publish its failure.
        std::promise<FrontendVehicleIntroScene> delayed;a.vehicleIntroJob=delayed.get_future();
        a.confirmCareerProfile();a.menuFade.phase=FrontendSceneFade::Phase::Loading;
        a.menuFade.ramp.alpha=a.menuFade.ramp.drawnAlpha=255;
        a.vehicleIntroJobGeneration=a.vehicleIntroGeneration;a.vehicleIntroRevision=a.gameRevision;
        a.dispatchMenuAction(1,true,true);
        require(!a.vehicleIntroOpen()&&a.vehicleIntroJob.valid()&&a.menuPage==6,"Loading skip blocked on intro worker");
        delayed.set_exception(std::make_exception_ptr(std::runtime_error("obsolete intro failure")));
        until([&]{return !a.menuFade.busy()&&!a.vehicleIntroJob.valid();});
        require(a.vehicleIntroError.empty()&&!a.vehicleIntroScene,"Skipped obsolete intro failure was published");
        // Current failure offers retry; stale assets/profile cancel rather than reveal.
        a.confirmCareerProfile();a.vehicleIntroError="fixture failure";a.renderedPanelContext=a.panelContext();
        a.dispatchMenuAction();require(a.vehicleIntroError.empty()&&a.vehicleIntroOpen(),"Intro retry did not clear current failure");
        until([&]{return a.vehicleIntroViewReady()&&!a.menuFade.busy();});
        a.careerSelection.slot=1;tick();
        require(!a.vehicleIntroOpen()&&!a.vehicleIntroRequest&&a.careerPage&&!a.originalHubContext,"Changed profile retained stale intro");
        a.careerSelection.slot=0;a.menuFade={};a.placeFront=false;
        require(glGetError()==GL_NO_ERROR,"Live intro flow GLES error");
        std::cout<<"PASS live loaded-profile confirmation,15part asynchronous intro/stereo,focus/origin pause,initial racer save/failure/retry -> name/planet/course -> main routes,name validation/cancel/save,planet Back,stable origins,Change Vehicle bypass,loading skip,obsolete failure,retry and profile cancellation\n";
    }
    static void tauntScene(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        auto scene=loadFrontendTaunt(assets,exe,0,19);std::array<GpuPart,21> parts;unsigned upload=0,polls=0;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(upload<parts.size()) {
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do{if(!parts[upload].uploadNext(scene.part(upload)))++upload;}while(upload<parts.size()&&std::chrono::steady_clock::now()<until);
            ++polls;require(std::chrono::steady_clock::now()<deadline,"Taunt GPU staging timed out");
        }
        std::array<GLuint,2> captions;for(unsigned i=0;i<2;++i)captions[i]=uploadTexture(scene.captions[i].texture,false);
        const auto panel=a.panelPose;const auto origin=a.frontTrackingOrigin;a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});
        a.panelPose=a.frontTrackingOrigin*Mat4::translation({0,0,-1.6f});unsigned tick=0;
        const unsigned frames[]{180,720};
        for(unsigned capture=0;capture<2;++capture) {
            while(tick<frames[capture]){scene.advance(1.f/120);++tick;}
            require(scene.frame.captions[capture],"Taunt capture missed original speech window");
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                auto draw=[&](bool caption=true) {
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.025f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawCutawayScene(scene,parts,proj,tracked);if(caption)a.drawTauntCaptions(scene,captions,proj*inverseRigid(tracked));
                    std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                };
                const auto shown=draw();require(draw()==shown,"Taunt eye rendering advanced animation");
                const auto noCaption=draw(false);unsigned letters=0;
                for(unsigned i=0;i<shown.size();++i)letters+=shown[i]!=noCaption[i];require(letters>100,"Taunt caption missing from stereo composition");
                // Each speaking pilot must contribute pixels in its authored view.
                const unsigned actor=capture?0:1;std::vector<GpuMesh> hidden;hidden.swap(parts[10+actor*10].meshes);
                const auto absent=draw();hidden.swap(parts[10+actor*10].meshes);unsigned changed=0;
                for(unsigned i=0;i<shown.size();++i)changed+=shown[i]!=absent[i];
                if(changed<=100)std::cerr<<"Taunt camera="<<capture<<" eye="<<eye<<" pilot pixels="<<changed<<'\n';
                require(changed>100,"Taunt speaking pilot missing from original camera");
                std::ofstream out(output+"/taunt-"+std::to_string(capture)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&shown[(y*768+x)*4],3);
            }
        }
        for(auto &part:parts)part.clear();glDeleteTextures(2,captions.data());a.frontTrackingOrigin=origin;a.panelPose=panel;require(glGetError()==GL_NO_ERROR,"Taunt GLES error");
        std::cout<<"PASS original two-pod/two-pilot taunt composition,bounded staging in "<<polls<<" polls,authored rival/local cameras,speaking-pilot pixel contribution and repeat-stable stereo\n";
        careerTauntFlow(exe,assets,output);
    }
    static void unlockScene(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        const auto profile=readFrontendDroidProfile(exe,0,16);std::ifstream clips(assets+"/unlock-droid-oracle.txt");
        float speed,start,begin,end,transition,loopTransition;unsigned loop,profiles=0;
        while(clips>>speed>>start>>begin>>end>>loop>>transition>>loopTransition) {
            require(profile.start==start&&start==begin&&profile.end==end&&profile.loop==bool(loop)&&
                    profile.transition==transition&&profile.loopTransition==loopTransition,"Original unlock droid clip differs");++profiles;
        }
        require(profiles==3,"Missing unlock droid clip cases");
        auto job=std::async(std::launch::async,[&]{return loadFrontendUnlock(assets,exe,19,0,0x40000000);});
        require(job.wait_for(std::chrono::seconds(30))==std::future_status::ready,"Unlock asset loading timed out");auto scene=job.get();
        require(scene.racer.pilot==19&&scene.droid.profile.model==109&&scene.droid.profile.scale==.3f&&scene.droid.profile.position.y==-1000&&
                scene.timeline.initial.eye.y==-500&&scene.camera.camera==26,"Original unlock scene entry differs");
        scene.advance(.1f,false,false,false);require(scene.time==0&&scene.timeline.remaining==12,"Hidden unlock scene animated");
        {
            auto reference=scene;std::ifstream cameras(assets+"/unlock-camera-oracle.txt");unsigned frame,steps=0,samples=0;float worst=0;
            while(cameras>>frame) {
                FrontendCamera expected;float eyeSpeed,lookSpeed;
                require(bool(cameras>>expected.eye.x>>expected.eye.y>>expected.eye.z>>expected.target.x>>expected.target.y>>expected.target.z>>eyeSpeed>>lookSpeed),"Truncated unlock camera");
                while(steps<(frame+1)*4){reference.advance(1.f/120);++steps;}
                worst=std::max({worst,length(reference.camera.current.eye-expected.eye),length(reference.camera.current.target-expected.target),
                    std::abs(reference.camera.eyeSpeed-eyeSpeed),std::abs(reference.camera.targetSpeed-lookSpeed)});++samples;
            }
            std::cout<<"Unlock30Hz camera with idle samples="<<samples<<" error="<<worst<<'\n';
            require(samples==72&&worst<.05f&&reference.idleSeeded,"Original unlock camera motion/idle pace differs");
        }
        const auto prepared=scene;
        std::array<GpuPart,11> parts;unsigned upload=0,polls=0;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(upload<parts.size()) {
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do{if(!parts[upload].uploadNext(scene.part(upload)))++upload;}while(upload<parts.size()&&std::chrono::steady_clock::now()<until);
            ++polls;require(std::chrono::steady_clock::now()<deadline,"Unlock GPU staging timed out");
        }
        const auto origin=a.frontTrackingOrigin;a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});unsigned tick=0;
        const unsigned frames[]{0,240,600,1080,1441};
        for(unsigned capture=0;capture<std::size(frames);++capture) {
            while(tick<frames[capture]){scene.advance(1.f/120);++tick;}
            for(unsigned i=0;i<11;++i){require(scene.meshTransforms[i].size()==parts[i].meshes.size(),"Unlock part transform count differs");for(const auto &m:scene.meshTransforms[i])for(float v:m.m)require(std::isfinite(v),"Nonfinite unlock pose");}
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                auto draw=[&]{glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.025f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawCutawayScene(scene,parts,proj,tracked);std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;};
                const auto pixels=draw();require(draw()==pixels,"Unlock advanced during eye rendering");
                std::ofstream out(output+"/unlock-"+std::to_string(capture)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
        }
        require(scene.timeline.done,"Unlock scene did not finish");for(auto &part:parts)part.clear();a.frontTrackingOrigin=origin;
        require(glGetError()==GL_NO_ERROR,"Unlock renderer GL error");
        unlockFlow(a,prepared,exe);
        std::cout<<"PASS original unlock garage/pit droid, zero-power approaching craft, authored camera/idle, bounded staging in "<<polls<<" polls and10stereo views\n";
    }
    static void ceremonyFlow(App &a,FrontendCeremonyScene prepared,const std::string &exe,const std::string &output) {
        require(!a.resultsAssets&&!a.ceremonyJob.valid()&&!a.pendingCareerSave,"Ceremony fixture requires idle results workers");
        const auto page=a.menuPage,selection=a.selected,course=a.frontCourse,context=a.renderedPanelContext;
        const auto panel=a.panelPose,origin=a.frontTrackingOrigin;auto front=*a.frontScene;
        const bool menu=a.menu,loaded=a.loaded,career=a.careerPage,place=a.placeFront,focus=a.focused,hubEntered=a.frontHubEntered;
        const bool active=a.careerActive,hub=a.originalHub,details=a.frontDetails;
        const auto save=a.careerSave;const auto rules=a.careerRules;auto run=std::move(a.careerRun);
        const auto selectedCareer=a.careerSelection;const auto hubContext=a.originalHubContext,preview=a.frontCareerSelection;
        a.menu=a.loaded=a.raceResults=a.resultsStandings=a.focused=true;a.menuPage=0;a.careerPage=false;a.menuFade={};
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        auto profile=a.careerSave->profile(0);profile.pilot=0;profile.pilots|=1;profile.tracks.fill(0x7f);profile.name="PLAYER";a.careerSave->setProfile(profile);
        a.careerSelection={0,0,6,0};a.careerRun.emplace(*a.careerSave,a.careerRules,a.careerSelection);a.careerActive=true;
        OriginalRandom random;const auto award=a.careerRun->finish(1,0,random);a.careerSave=a.careerRun->result();
        a.careerSelection.circuit=award.nextCircuit;a.careerSelection.track=award.nextTrack;const auto committed=a.careerSave->encode();
        a.resultsAssets=std::make_unique<App::ResultsAssets>();a.resultsAssets->pilots={0,14,19};a.resultsAssets->originalRoster={0,1,2};a.resultsAssets->localPlace=1;
        a.resultsReady=true;a.resultsAssetRevision=a.gameRevision;a.resultsError.clear();
        a.activateResults();require(a.pendingResultsAction==4&&a.ceremonyCircuit==0&&a.ceremonyWinners==prepared.winners&&a.ceremonyRoster==std::array<unsigned,3>{0,1,2},"Ceremony lost completed circuit, sorted winners or original roster");
        for(unsigned i=0;i<120&&!a.ceremonyOpen();++i)a.advanceMenuFade(1.f/120);
        require(a.ceremonyOpen()&&!a.standingsOpen()&&a.menuFade.busy(),"Standings did not fade into ceremony loading");
        prepared.timeline.reset(prepared.metadata,a.ceremonyRoster,a.ceremonyRandom);
        prepared.cameraTimeline.reset(prepared.metadata,a.ceremonyRoster,a.ceremonyRandom);
        a.ceremonyRevision=a.gameRevision;a.ceremonyJobSerial=a.resultsSerial;
        a.ceremonyJob=std::async(std::launch::async,[prepared=std::move(prepared)]()mutable{return std::move(prepared);});
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned polls=0;
        while(!a.ceremonyReady) {
            a.maybeLoadFrontend(1.f/120);++polls;
            require(a.ceremonyError.empty(),"Actual App ceremony loader failed");
            require(!a.ceremonyScene||a.ceremonyScene->timeline.remaining==33,"Loading ceremony advanced its clock");
            a.placeFront=false; // Supply the production head-pose publication boundary without OpenXR.
            require(std::chrono::steady_clock::now()<deadline,"Live ceremony staging timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(polls>1&&a.ceremonyUpload==10&&std::equal(panel.m,panel.m+16,a.panelPose.m),"Live podium lost bounded staging or stationary menu anchor");
        a.updatePanel();for(unsigned i=0;i<120&&a.menuFade.busy();++i)a.advanceMenuFade(1.f/120);
        require(!a.menuFade.busy()&&a.menuDestinationReady()&&a.panelHitRegions.empty(),"Ready podium did not reveal without utility controls");
        a.activateResults();a.backMenu();require(!a.pendingResultsAction&&!a.menuFade.busy(),"Ordinary input skipped original ceremony");
        a.focused=false;a.maybeLoadFrontend(.2f);a.focused=true;a.maybeLoadFrontend(0);a.placeFront=true;a.maybeLoadFrontend(.2f);a.placeFront=false;
        require(a.ceremonyScene->timeline.remaining==33,"Hidden, recentering or non-rendered podium advanced");
        a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});unsigned frames=0;
        while(!a.pendingResultsAction&&frames<4100) {
            a.maybeLoadFrontend(1.f/120);++frames;
            if(frames==600)for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                glDepthMask(GL_TRUE);glClearColor(.025f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawCutawayScene(*a.ceremonyScene,a.ceremonyParts,proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/ceremony-live-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
        }
        require(a.pendingResultsAction==2&&frames>=3959&&frames<=3962&&a.menuFade.busy(),"Ceremony did not queue automatic original planet return at33seconds");
        for(unsigned i=0;i<120&&a.ceremonyOpen();++i)a.advanceMenuFade(1.f/120);
        require(!a.raceResults&&!a.ceremonyActive&&!a.careerActive&&!a.careerRun&&a.menuPage==5&&a.frontCareerSelection&&
                a.frontCareerSelection->circuit==award.nextCircuit&&a.frontCareerSelection->track==award.nextTrack&&a.careerSave->encode()==committed,
                "Ceremony lost saved award or advanced course selection");
        a.menuFade={};a.menuPage=0;a.careerPage=false;a.raceResults=a.resultsStandings=a.ceremonyActive=true;
        a.ceremonyError="fixture";a.activateResults();require(a.ceremonyError.empty()&&!a.ceremonyReady&&!a.ceremonyScene,"Failed podium could not retry");
        a.ceremonyError="fixture";a.backMenu();require(a.pendingResultsAction==5,"Failed podium has no return to standings");
        for(unsigned i=0;i<120&&a.ceremonyOpen();++i)a.advanceMenuFade(1.f/120);
        require(a.standingsOpen()&&!a.ceremonyActive,"Podium error silently skipped standings");
        a.raceResults=a.resultsStandings=false;a.clearCeremonyAssets();a.menuFade={};
        for(bool failure:{false,true}) {
            std::promise<FrontendCeremonyScene> obsolete;a.ceremonyJob=obsolete.get_future();a.ceremonyJobSerial=a.resultsSerial;a.ceremonyRevision=a.gameRevision;++a.resultsSerial;
            if(failure)obsolete.set_exception(std::make_exception_ptr(std::runtime_error("obsolete")));else obsolete.set_value(FrontendCeremonyScene{});
            a.maybeLoadCeremony(0);require(!a.ceremonyScene&&a.ceremonyError.empty()&&!a.ceremonyJob.valid(),"Obsolete ceremony worker published data or error");
        }
        a.clearCeremonyAssets();a.clearResultsAssets();a.pendingResultsAction=0;a.requestedResultsDestination.reset();a.frontMenuSounds={};
        a.menuPage=page;a.selected=selection;a.frontCourse=course;a.renderedPanelContext=context;a.panelPose=panel;a.frontTrackingOrigin=origin;
        a.menu=menu;a.loaded=loaded;a.careerPage=career;a.placeFront=place;a.focused=focus;a.frontHubEntered=hubEntered;
        a.careerActive=active;a.originalHub=hub;a.frontDetails=details;a.careerSave=save;a.careerRules=rules;a.careerRun=std::move(run);
        a.careerSelection=selectedCareer;a.originalHubContext=hubContext;a.frontCareerSelection=preview;*a.frontScene=std::move(front);a.lastPanel.clear();
        std::cout<<"PASS actual App podium transition, ten-part staging, fade/pause/no-skip, stereo render,33second automatic advanced course return, save preservation, retry/back and obsolete worker isolation\n";
    }
    static void ceremonyScene(App &a,const std::string &exe,const std::string &assets,const std::string &output) {
        const auto metadata=readFrontendCeremonyMetadata(exe);std::ifstream meta(assets+"/ceremony-metadata-oracle.txt");
        for(auto actual:metadata.phaseRates){float value;require(bool(meta>>value)&&value==actual,"Original ceremony rate differs");}
        for(auto actual:metadata.announcer){int value;require(bool(meta>>value)&&value==actual,"Original circuit announcer cue differs");}
        for(auto actual:metadata.delayedPilotCue){int value;require(bool(meta>>value)&&value==actual,"Original podium pilot reply differs");}
        std::ifstream in(assets+"/ceremony-timeline-oracle.txt");unsigned hz,frame,stage,changed,cases=0,currentHz=0,next=0;float time,worst=0;int destination;
        FrontendCeremonyState timeline;
        while(in>>hz>>frame>>time>>stage>>changed) {
            Vec3 eye,target;std::array<float,3> phases,heights;
            require(bool(in>>eye.x>>eye.y>>eye.z>>target.x>>target.y>>target.z),"Truncated podium camera sample");
            for(auto &v:phases)require(bool(in>>v),"Truncated podium phase sample");for(auto &v:heights)require(bool(in>>v),"Truncated podium height sample");
            require(bool(in>>destination),"Truncated podium destination");
            if(hz!=currentHz){currentHz=hz;next=0;timeline.reset(metadata,{0,1,2},{0,0x40000000,0x7fffffff});}
            while(next<=frame){timeline.advance(1.f/hz);++next;}
            require(timeline.stage==stage&&timeline.cameraChanged==bool(changed)&&timeline.done==(destination==12),"Original podium stage/exit timing differs");
            worst=std::max(worst,std::abs(timeline.remaining-time));
            require(length(timeline.destination.eye-eye)<.0001f&&length(timeline.destination.target-target)<.0001f,"Original podium camera destination differs");
            for(unsigned i=0;i<3;++i){worst=std::max(worst,std::abs(timeline.phase[i]-phases[i]));worst=std::max(worst,std::abs(timeline.height[i]-heights[i]));}++cases;
        }
        std::cout<<"Podium timeline samples="<<cases<<" error="<<worst<<'\n';require(cases==946&&worst<.001f,"Original podium timeline differs");
        auto job=std::async(std::launch::async,[&]{return loadFrontendCeremony(assets,exe,{0,14,19},{0,1,2},{0,0x40000000,0x7fffffff});});
        require(job.wait_for(std::chrono::seconds(30))==std::future_status::ready,"Podium CPU loading timed out");auto scene=job.get();
        std::ifstream poses(assets+"/ceremony-entry-oracle.txt");unsigned slot,state,actors=0;Vec3 position,target;float heading,aim;
        while(poses>>slot>>state>>position.x>>position.y>>position.z>>target.x>>target.y>>target.z>>heading>>aim) {
            require(slot==28+actors&&state==28&&length(scene.actors.at(actors).profile.position-position)<.0001f&&heading==-90&&aim==-90&&scene.actors[actors].profile.scale==.1f,"Original podium actor entry differs");++actors;
        }
        require(actors==3,"Missing podium actor entry fixtures");
        scene.advance(.1f,false);require(scene.timeline.remaining==33&&scene.timeline.stage==0,"Hidden podium advanced");
        {
            auto cameraScene=scene;std::ifstream cameras(assets+"/ceremony-camera-oracle.txt");unsigned frame,steps=0,samples=0;float error=0;
            while(cameras>>frame) {
                FrontendCamera expected;float eyeSpeed,lookSpeed;
                require(bool(cameras>>expected.eye.x>>expected.eye.y>>expected.eye.z>>expected.target.x>>expected.target.y>>expected.target.z>>eyeSpeed>>lookSpeed),"Truncated authored podium camera");
                while(steps<(frame+1)*4){cameraScene.advance(1.f/120);++steps;}
                error=std::max({error,length(cameraScene.camera.current.eye-expected.eye),length(cameraScene.camera.current.target-expected.target),
                    std::abs(cameraScene.camera.eyeSpeed-eyeSpeed),std::abs(cameraScene.camera.targetSpeed-lookSpeed)});++samples;
            }
            std::cout<<"Authored 30-Hz podium camera samples="<<samples<<" error="<<error<<'\n';
            require(samples==105&&error<.05f,"Podium camera pace differs from original at 30Hz");
        }
        auto prepared=scene;
        std::array<GpuPart,10> parts;unsigned upload=0,polls=0;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(upload<parts.size()) {
            const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(750);
            do{if(!parts[upload].uploadNext(scene.parts[upload]))++upload;}while(upload<parts.size()&&std::chrono::steady_clock::now()<until);
            ++polls;require(std::chrono::steady_clock::now()<deadline,"Podium GPU staging timed out");
        }
        const auto origin=a.frontTrackingOrigin;a.frontTrackingOrigin=Mat4::translation({0,1.5f,0});
        const unsigned frames[]{60,240,600,1440,1920,2640,3480,3960};unsigned tick=0;
        for(unsigned capture=0;capture<std::size(frames);++capture) {
            while(tick<=frames[capture]){scene.advance(1.f/120);++tick;}
            for(unsigned i=0;i<10;++i) {
                require(scene.meshTransforms[i].size()==parts[i].meshes.size()&&!parts[i].meshes.empty(),"Podium part has no drawable transforms");
                for(const auto &m:scene.meshTransforms[i])for(float v:m.m)require(std::isfinite(v),"Non-finite podium transform");
            }
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                auto draw=[&]{glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.025f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawCutawayScene(scene,parts,proj,tracked);
                    std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;};
                const auto pixels=draw();require(draw()==pixels,"Podium animation advanced during an eye draw");
                std::ofstream out(output+"/ceremony-"+std::to_string(capture)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
        }
        require(scene.timeline.done,"Podium did not complete after its original duration");
        for(auto &part:parts)part.clear();a.frontTrackingOrigin=origin;
        ceremonyFlow(a,std::move(prepared),exe,output);
        require(glGetError()==GL_NO_ERROR,"Podium renderer GL error");
        std::cout<<"PASS original 33-second podium timeline at72/90/120Hz, three actor entries, ten model parts, bounded staging in "<<polls<<" polls and 16 stable stereo captures\n";
    }
    static void profileMenuFlow(App &a,const std::string &exe,const std::string &output) {
        const auto root=output+"/profile-flow";require(mkdir(root.c_str(),0700)==0,"Cannot create profile flow scratch directory");
        const auto previousPath=a.app->activity->internalDataPath;a.app->activity->internalDataPath=root.c_str();
        auto legacy=CareerSave::fresh(a.careerRules);auto p=legacy.profile(0);p.name="Original";legacy.setProfile(p);writeCareerSave(root+"/career.dat",legacy);
        auto named=NamedCareerSave::migrate(legacy);for(unsigned i=0;i<18;++i)named.create(a.careerRules,"QA"+std::to_string(i+1));
        writeNamedCareerSave(root+"/named-career.dat",named,0);a.menuFade={};a.careerActive=false;a.careerRun.reset();a.pendingCareerSave.reset();
        a.adoptNamedCareer(std::move(named),true);a.openProfileMenu();a.profileAssets.reset();a.profileAssetsRevision=a.gameRevision;
        a.profileAssetsJob=std::async(std::launch::async,[&]{return loadFrontendProfileAssets(output+"/profile-images",exe);});
        a.focused=true;a.placePanel=false;const auto anchor=Mat4::translation({0,0,-1.3f});a.panelPose=anchor;
        auto settle=[&] {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
            do {
                a.pollCareer();if(a.profileMenuOpen()){a.maybeLoadFrontend(0);if(a.profileAssets)a.updatePanel();}
                require(a.profileAssetsError.empty(),a.profileAssetsError.c_str());require(std::chrono::steady_clock::now()<deadline,"Profile menu did not settle");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(a.careerWrite.valid()||!a.profileMenuReady()||a.profilePanelJob.valid()||a.profileAssetsJob.valid());
            require(!a.placePanel&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Profile operation moved VR panel");
        };
        auto focus=[&](int action){a.selected=action;settle();};
        auto saveDone=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()<deadline,"Profile save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
        auto capture=[&](const std::string &name) {
            std::array<std::vector<uint8_t>,2> images;const auto projectionMatrix=projection({-.7f,.7f,.7f,-.7f},500);
            for(unsigned eye=0;eye<2;++eye) {
                glViewport(0,0,768,768);glDepthMask(GL_TRUE);glClearColor(.02f,.02f,.02f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                const auto tracked=Mat4::translation({eye?.032f:-.032f,0,0});a.drawMenuPanel(projectionMatrix*inverseRigid(tracked));
                auto &pixels=images[eye];pixels.resize(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                unsigned visible=0;for(size_t i=0;i<pixels.size();i+=4)visible+=std::max({pixels[i],pixels[i+1],pixels[i+2]})>40;
                require(visible>10000,"Profile menu was not rendered on GPU");
                std::ofstream out(output+"/profile-menu-"+name+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(int x=0;x<768;++x)out.write(reinterpret_cast<const char *>(&pixels[(y*768+x)*4]),3);
            }require(images[0]!=images[1],"Profile panel did not preserve stereo eye transforms");return images;
        };
        settle();require(a.profileActions.size()>4&&!a.careerHubOpen(),"Original profile menu did not replace utility/cantina view");
        {
            const auto active=a.careerSelection.profileId,generation=a.namedCareer->generation();const auto count=int(a.namedCareer->profiles().size());
            a.selected=count+2;a.moveMenuFocus(1,0);require(a.selected==count+3,"Back to OK");
            a.moveMenuFocus(-1,0);require(a.selected==count+2,"OK to Back");
            a.moveMenuFocus(0,-1);require(a.selected==count+1,"Back to Remove");
            a.moveMenuFocus(0,-1);require(a.selected==count,"Remove to Create");
            a.moveMenuFocus(1,0);require(a.selected>=0&&a.selected<count,"Create to roster");
            a.moveMenuFocus(-1,0);require(a.selected==count,"Roster to Create");
            a.frontMenuSounds={};
            auto arrow=std::find(a.profileActions.begin(),a.profileActions.end(),count+5);require(arrow!=a.profileActions.end(),"Long roster omitted down control");
            const auto at=int(arrow-a.profileActions.begin());const auto r=a.profileHitRects[at];
            const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
            require(a.pointerOption(hit)==at&&a.profilePointerInput({at,-1},{true,false},{true,false})&&a.profilePressedHand==-1,"Roster scroll cap did not retain immediate input");
            a.frontMenuSounds={};a.changeCareer(1,true);
            require(a.profileFirst==1&&!a.profileInputReady()&&!a.selectPointerOption(at),"Scroll accepted stale roster target or failed to move");settle();capture("scroll");
            require(a.careerSelection.profileId==active&&a.namedCareer->generation()==generation&&!a.careerWrite.valid()&&!a.pendingCareerSave&&a.frontMenuSounds.count&&a.frontMenuSounds.sounds[0].sound==72,"Scrolling selected/saved another racer or lost original sound");
            arrow=std::find(a.profileActions.begin(),a.profileActions.end(),count+4);require(arrow!=a.profileActions.end()&&a.selectPointerOption(int(arrow-a.profileActions.begin())),"Roster up pointer unavailable");a.changeCareer(1,true);settle();
            require(a.profileFirst==0,"Roster up control did not restore first row");a.selected=0;settle();
        }
        const auto row=std::find(a.profileActions.begin(),a.profileActions.end(),4);require(row!=a.profileActions.end(),"Profile row pointer missing");
        require(a.profilePointerInput({-1,int(row-a.profileActions.begin())},{false,true},{false,true})&&a.profilePressedHand==-1,"Profile pointer rejected immediate roster row");
        // Hover may start a highlight bake, but the existing authoritative row
        // layout must still support a single trigger press in this same frame.
        require(a.profileInputReady(),"Highlight bake disabled valid first-click pointer input");a.changeCareer(1,true);
        require(a.pendingNamedSelection==5,"Pointer selected the wrong stable racer");settle();require(a.careerSelection.profileId==5,"Roster selection did not commit");
        a.selected=0;
        for(int i=1;i<=13;++i){a.moveMenuFocus(0,1);settle();require(a.selected==i,"Stick skipped roster entry");}
        require(a.profileFirst>0&&std::find(a.profileActions.begin(),a.profileActions.end(),13)!=a.profileActions.end(),"Profile scroll did not keep focus visible");capture("roster");
        focus(int(a.namedCareer->profiles().size()));
        auto actionRow=[&](int action){const auto p=std::find(a.profileActions.begin(),a.profileActions.end(),action);require(p!=a.profileActions.end(),"Missing profile pointer action");return int(p-a.profileActions.begin());};
        const int createRow=actionRow(a.selected);const auto normalCreate=capture("create-focus");
        a.frontMenuSounds={};
        require(!a.profilePointerInput({createRow,-1},{true,false},{true,false})&&!a.namePage&&a.profilePressedAction==a.selected,"Profile Create activated before release");
        settle();const auto pressedCreate=capture("create-pressed");require(normalCreate!=pressedCreate,"Pressed Create artwork did not change");
        require(!a.profilePointerInput({createRow,createRow},{true,true},{false,true})&&a.profilePressedHand==0,"Other hand stole profile button capture");
        require(!a.profilePointerInput({-1,createRow},{false,true},{false,false})&&!a.namePage&&a.profilePressedHand==-1,"Outside profile release activated Create");
        require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Outside profile release lost original click");settle();
        require(!a.profilePointerInput({createRow,-1},{true,false},{true,false}),"Profile press activated before save guard");
        a.pendingCareerSave=*a.careerSave;a.frontMenuSounds={};
        require(!a.profilePointerInput({createRow,-1},{false,false},{false,false})&&a.profilePressedHand==-1&&!a.frontMenuSounds.count,"Pending save retained profile press");
        a.pendingCareerSave.reset();settle();
        require(!a.profilePointerInput({createRow,-1},{false,false},{false,false})&&!a.namePage,"Save completion replayed old profile release");
        require(!a.profilePointerInput({-1,createRow},{false,true},{false,true}),"Right hand activated Create before release");
        // A complete short press remains valid before a pressed-art upload.
        require(a.profilePointerInput({-1,createRow},{false,false},{false,false}),"Right hand profile release failed");
        a.changeCareer(1,true);require(a.namePage&&a.creatingNamedProfile,"Create release did not open name entry");
        settle();auto nameActions=a.profileActions;std::sort(nameActions.begin(),nameActions.end());
        require(nameActions==std::vector<int>{0,1,2,3,4}&&a.profileCaret,"Inline name page exposed roster controls or missed caret");
        {   // The headset keyboard replaces the picker wherever it opens.
            const auto generation=a.namedCareer->generation();const auto roster=int(a.namedCareer->profiles().size());
            int shown=0,hidden=0;std::string reply,offered;unsigned limit=0; a.nameKeyboard={};
            a.nameKeyboard.show=[&](int request,const std::string &text,unsigned size){++shown;offered=text;limit=size;reply=std::to_string(request)+":o:"+text;};
            a.nameKeyboard.read=[&]{return reply;};a.nameKeyboard.hide=[&]{++hidden;};
            auto answer=[&](const char *phase,const std::string &text){reply=std::to_string(a.nameKeyboard.request)+":"+phase+":"+text;a.updateNameKeyboard(.01f);};
            auto leave=[&]{a.focused=false;a.updateNameKeyboard(.01f);};auto back=[&]{a.focused=true;};
            settle();a.updateNameKeyboard(.01f);
            require(shown==1&&offered.empty()&&limit==24&&a.nameKeyboard.open,"Name page did not open the headset keyboard by itself");
            leave();answer("o","Be");require(a.nameDraft=="Be"&&!a.pendingCareerSave,"Typing was not shown live, or saved early");
            back();for(unsigned i=0;i<60;++i)a.updateNameKeyboard(.01f);
            require(!a.nameKeyboard.open&&a.namePage&&a.nameDraft=="Be"&&hidden==1&&a.selected==3&&!a.pendingCareerSave,"Closing the keyboard lost the draft or saved it");
            settle();a.updateNameKeyboard(.01f);require(shown==1,"Closed keyboard reopened by itself");
            auto reopen=[&]{focus(0);a.changeCareer(1,true);require(a.nameKeyboard.open,"Type name did not reopen the keyboard");leave();};
            reopen();require(shown==2&&offered=="Be","Reopened keyboard lost the draft");answer("d","   ");back();settle();a.updateNameKeyboard(.01f);
            require(a.namePage&&a.nameDraft.empty()&&!a.pendingCareerSave&&!a.careerMessage.empty()&&a.selected==0,"Empty typed name was accepted or unexplained");
            reopen();answer("d","Be\xF0\x9F\x98\x80n!");back();settle();a.updateNameKeyboard(.01f);
            require(a.nameDraft=="Ben"&&a.namePage&&!a.pendingCareerSave&&a.careerMessage.find("removed")!=std::string::npos&&a.selected==3,"Unsupported characters were saved or not explained");
            reopen();answer("d",std::string(40,'W'));require(a.nameDraft.size()==24&&!a.nameKeyboard.submit,"Long typed name was not limited");
            back();settle();reopen();answer("d","QA1");back();settle();a.updateNameKeyboard(.01f);
            require(a.namePage&&!a.pendingCareerSave&&a.careerMessage.find("already")!=std::string::npos&&a.selected==0,"Duplicate typed name was not explained");
            reopen();a.nameKeyboard.request+=0;reply="0:d:Stale";a.updateNameKeyboard(.01f);require(a.nameKeyboard.open&&a.nameDraft!="Stale","Old keyboard result was used");
            back();settle();for(unsigned i=0;i<60;++i)a.updateNameKeyboard(.01f);
            a.backMenu();a.updateNameKeyboard(.01f);require(!a.namePage&&!a.nameKeyboard.offered&&a.namedCareer->generation()==generation,"Back did not cancel name entry");
            settle();focus(roster);a.changeCareer(1,true);settle();a.updateNameKeyboard(.01f);require(a.nameKeyboard.open,"Second visit did not open the keyboard");
            for(unsigned i=0;i<600&&!a.nameKeyboard.failed;++i)a.updateNameKeyboard(.01f);
            require(a.nameKeyboard.failed&&a.namePage&&!a.careerMessage.empty(),"Missing keyboard left no way to enter a name");settle();
            require(a.profileActions.size()==5,"Fallback character picker did not return");
            a.nameKeyboard.failed=a.nameKeyboard.open=false;a.nameKeyboard.show=nullptr;a.nameDraft.clear();a.careerMessage.clear();a.selected=0;settle();
            std::cout<<"PASS headset keyboard name entry: opens itself, live text, close/reopen, empty, unsupported, long, duplicate, stale result, Back and fallback\n";
        }
        const auto beforeTyping=a.namedCareer->generation();a.nameCharacter=unsigned(std::strlen(a.activeNameCharacters())-1);settle();
        a.changeCareer(1,true);require(a.nameDraft.empty(),"Original name entry accepted a leading space");
        for(char letter:std::string("BEN")) {
            while(a.activeNameCharacters()[a.nameCharacter]!=letter)a.changeCareer(1,false);
            require(!a.profileInputReady()&&!a.selectPointerOption(0),"Stale character label accepted a different input");settle();
            a.changeCareer(1,true);settle();
        }require(a.nameDraft=="BEN"&&a.namedCareer->generation()==beforeTyping,"Controller name entry changed profile before confirmation");
        a.profileCaretPhase=.1f;const auto caretKey=a.profilePublishedKey;const auto caretTexture=a.profileTexture;const auto caretOn=capture("name");
        a.profileCaretPhase=.35f;const auto caretOff=capture("name-caret-off");
        require((caretOn[0]!=caretOff[0]||caretOn[1]!=caretOff[1])&&a.profileTexture==caretTexture&&a.profilePublishedKey==caretKey&&!a.profilePanelJob.valid(),"Caret blink was invisible or rebaked the menu");
        focus(1);a.changeCareer(1,true);settle();require(a.nameDraft=="BE","Inline name backspace failed");
        focus(2);a.changeCareer(1,true);settle();require(a.nameDraft.empty(),"Inline name clear failed");
        a.selected=0;while(a.activeNameCharacters()[a.nameCharacter]!='W')a.changeCareer(1,false);settle();
        for(unsigned i=0;i<25;++i){a.changeCareer(1,true);settle();}
        require(a.nameDraft==std::string(24,'W')&&a.profileCaret&&(*a.profileCaret)[0]<=420,"Long native name escaped field or exceeded original limit");
        a.profileCaretPhase=.1f;capture("name-long");
        a.frontMenuSounds={};focus(4);a.changeCareer(1,true);settle();
        require(!a.namePage&&!a.creatingNamedProfile&&a.namedCareer->generation()==beforeTyping&&a.frontMenuSounds.count&&a.frontMenuSounds.sounds[0].sound==71,"Name cancellation changed progress or lost original Escape sound");
        focus(int(a.namedCareer->profiles().size()));a.changeCareer(1,true);settle();
        a.nameDraft="QA1";focus(3);a.changeCareer(1,true);require(!a.pendingCareerSave&&a.namePage&&a.careerMessage.find("already")!=std::string::npos,"Duplicate create name did not validate");
        a.nameDraft="Quest Fresh";focus(3);require(mkdir((root+"/named-career.dat.tmp").c_str(),0700)==0,"Cannot block name creation save");
        a.frontMenuSounds={};a.changeCareer(1,true);a.backMenu();require(a.namePage&&a.pendingNamedSelection,"Back escaped a pending name creation");saveDone();
        require(a.namePage&&a.creatingNamedProfile&&!a.pendingCareerSave&&a.nameDraft=="Quest Fresh"&&a.namedCareer->generation()==beforeTyping,"Failed name creation lost draft or changed progress");
        require(rmdir((root+"/named-career.dat.tmp").c_str())==0,"Cannot unblock name creation");settle();a.frontMenuSounds={};
        a.changeCareer(1,true);require(a.pendingNamedSelection&&a.careerWrite.valid()&&a.frontMenuSounds.count&&a.frontMenuSounds.sounds[0].sound==70,"Named creation did not save asynchronously or emit original Enter sound");settle();
        const auto created=a.careerSelection.profileId;require(created==23&&a.namedCareer->profile(created).name=="Quest Fresh"&&!a.namePage&&!a.creatingNamedProfile,"Created racer was not selected/persisted");
        auto progress=*a.careerSave;RaceScore score;score.flags=2;score.completedLaps=3;score.totalTime=90;score.lapTimes={31,29,30,0,0};
        progress.recordRace(0,false,score,3,"Shared record",0);a.pendingCareerSave=progress;a.saveCareer();settle();
        const auto count=a.namedCareer->profiles().size();focus(int(count+1));a.changeCareer(1,true);settle();
        require(a.profileRemoveConfirmation&&a.selected==0&&a.profileActions==std::vector<int>{0,1},"Removal lost original first-button focus or actions");capture("remove-default");
        require(!a.profilePointerInput({0,-1},{true,false},{false,false})&&!a.pendingCareerSave,"Held opening trigger confirmed removal");
        a.moveMenuFocus(1,0);require(a.selected==1,"Right missed No");settle();const auto normalRemove=capture("remove");
        a.frontMenuSounds={};require(!a.profilePointerInput({1,-1},{true,false},{true,false}),"Removal No activated before release");
        settle();require(normalRemove!=capture("remove-pressed"),"Removal dialog pressed artwork did not change");
        require(a.profilePointerInput({1,-1},{false,false},{false,false}),"Removal No did not release");
        a.changeCareer(1,true);require(!a.profileRemoveConfirmation&&!a.pendingCareerSave&&a.namedCareer->profiles().size()==count,"Removal No changed progress");
        require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Removal No used Escape sound or doubled click");settle();
        focus(int(count+1));a.changeCareer(1,true);settle();
        require(!a.profilePointerInput({0,-1},{true,false},{true,false}),"Removal Yes activated on press");a.focused=false;a.frontMenuSounds={};
        require(!a.profilePointerInput({0,-1},{false,false},{false,false})&&a.profilePressedHand==-1&&!a.frontMenuSounds.count&&!a.pendingCareerSave,"Focus loss kept destructive profile capture");
        a.focused=true;settle();require(!a.profilePointerInput({0,-1},{false,false},{false,false})&&!a.pendingCareerSave,"Focus return replayed removal");
        require(mkdir((root+"/named-career.dat.tmp").c_str(),0700)==0,"Cannot block profile removal write");
        a.changeCareer(1,true);saveDone();require(!a.pendingCareerSave&&a.profileRemoveConfirmation&&a.careerSelection.profileId==created&&readNamedCareerSave(root+"/named-career.dat").profiles().size()==count,"Failed removal lost active racer or confirmation");
        require(rmdir((root+"/named-career.dat.tmp").c_str())==0,"Cannot unblock profile removal");settle();a.changeCareer(1,true);settle();
        require(a.careerSelection.profileId==0&&!a.profileRemoveConfirmation&&a.namedCareer->profiles().size()==count-1,"Removal implicitly selected another racer or failed to commit");
        require(a.careerSave->record(0,false,true).name=="Shared record"&&a.careerSave->profile(0).name.empty(),"Unselected runtime restored old records or exposed removed racer");
        PreparedTrack restarted;App::readCareerState(restarted,exe,root+"/career.dat",root+"/named-career.dat");
        require(!restarted.namedCareer->selectedProfile()&&restarted.career->record(0,false,true).name=="Shared record","Unselected restart lost current shared records");
        focus(int(a.namedCareer->profiles().size()));a.changeCareer(1,true);a.nameDraft="After Delete";focus(3);a.changeCareer(1,true);settle();
        require(a.careerSelection.profileId>created,"Creating with no active racer failed or reused removed identity");
        const auto oldToken=a.namedCareer->snapshot().token;require(a.selectNamedCareer(1),"Cannot switch after creation");settle();
        require(!a.removeNamedCareer(oldToken),"Stale removal confirmation deleted a different racer");
        require(readCareerSave(root+"/career.dat").encode()==legacy.encode(),"Profile UI rewrote legacy recovery data");
        const auto loadedAssets=a.profileAssets;
        std::promise<FrontendProfilePanel> obsolete;a.profilePanelJob=obsolete.get_future();a.profilePanelJobKey=a.profileMenuKey();a.careerMessage="New profile status";
        obsolete.set_exception(std::make_exception_ptr(std::runtime_error("Injected obsolete profile bake")));settle();
        std::promise<FrontendProfileAssets> obsoleteAssets;a.profileAssetsJob=obsoleteAssets.get_future();a.profileAssetsRevision="obsolete";
        obsoleteAssets.set_exception(std::make_exception_ptr(std::runtime_error("Injected obsolete profile images")));a.maybeLoadProfileMenu();
        require(a.profileAssetsError.empty()&&!a.profileAssetsJob.valid(),"Obsolete profile asset failure poisoned current page");a.profileAssets=loadedAssets;a.profileAssetsRevision=a.gameRevision;settle();
        focus(int(a.namedCareer->profiles().size()+2));const int backRow=actionRow(a.selected);a.frontMenuSounds={};
        require(!a.profilePointerInput({backRow,-1},{true,false},{true,false})&&a.profilePointerInput({backRow,-1},{false,false},{false,false}),"Profile Back press/release failed");
        a.dispatchMenuAction();require(a.pendingMenuAction.has_value(),"Profile Back did not use scene transition");
        for(unsigned tick=0;tick<120&&a.pendingMenuAction;++tick)a.advanceMenuFade(1.f/120);
        require(!a.profileMenuOpen()&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Profile Back transition lost or doubled original click");
        a.menuFade={};a.openProfileMenu();settle();focus(int(a.namedCareer->profiles().size()+3));a.frontMenuSounds={};a.dispatchMenuAction();
        for(unsigned tick=0;tick<120&&a.pendingMenuAction;++tick)a.advanceMenuFade(1.f/120);
        require(!a.profilePage&&a.vehicleIntroOpen()&&a.vehicleIntroRequest->profileId==a.careerSelection.profileId,"Profile OK did not enter identity-bound original intro");
        require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Profile OK cleared original click with intro state");
        a.lastPanel.clear();a.updatePanel();
        require(!a.utilityPanelReady&&a.panelHitRegions.empty(),"Profile intro loading message became an actionable settings menu");
        require(a.renderedPanelContext==a.panelContext(),"Profile intro loading frame did not render");
        a.menuFade={};a.vehicleIntroActive=false;a.vehicleIntroRequest.reset();a.clearVehicleIntroAssets();a.leaveOriginalHubToSetup();settle();a.backMenu();
        require(!a.profilePage&&!a.careerPage&&a.selected==23,"Profile Back did not return to race menu");
        a.app->activity->internalDataPath=previousPath;
        std::cout<<"PASS live original profile assets/background worker,stereo,pointers/single-click,scroll,stable anchor,create/duplicate,removal No/Yes/failure/retry,no implicit selection,stale confirmation/worker rejection and identity-bound intro/back\n";
        std::cout<<"PASS live inline original name field,controller characters,leading-space guard,stale character pointers,24character cap/long-name scrolling,backspace/clear,cancel,failed-create draft/retry,Enter/Escape sounds and GPU-only caret blink\n";
    }
    static void titleFlow(App &a,const std::string &exe,const std::string &output) {
        a.pendingCareerSave.reset();a.careerActive=false;a.careerRun.reset();a.focused=true;
        a.openTitle(true);a.titleAssetsRevision=a.gameRevision;a.titleLabels=readFrontendStartLabels(exe);
        a.placePanel=a.placeFront=false;a.menuFade={};a.menuBeams={};
        const auto anchor=Mat4::translation({0,0,-1.6f});a.panelPose=anchor;
        auto settle=[&] {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
            do{a.maybeLoadFrontend(0);a.updatePanel();a.advanceMenuFade(1.f/120);require(a.titleError.empty(),a.titleError.c_str());
                require(std::chrono::steady_clock::now()<deadline,"Title artwork did not settle");std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(!a.titleReady()||a.titleJob.valid()||a.titleStaging||a.menuFade.busy());
            require(std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Title changed physical panel anchor");
        };
        auto capture=[&](const std::string &name) {
            std::array<std::vector<uint8_t>,2> images;
            for(unsigned eye=0;eye<2;++eye) {
                const auto view=Mat4::translation({eye?.032f:-.032f,0,0});
                glDepthMask(GL_TRUE);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawMenuPanel(projection({-.65f,.65f,.65f,-.65f},500)*inverseRigid(view));
                auto &pixels=images[eye];pixels.resize(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                unsigned visible=0;for(size_t at=0;at<pixels.size();at+=4)visible+=pixels[at]>30||pixels[at+1]>30||pixels[at+2]>30;
                require(visible>70000,"Title GPU composition is empty");
                std::ofstream out(output+"/title-live-"+name+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }return images;
        };
        settle();require(a.titleActions==std::vector<int>({14,12,13,15,16})&&a.titleHitRects.size()==5,"Live title lost original action IDs/order");
        {
            const float volume=a.settings.musicVolume;a.settings.musicVolume=.37f;a.frontendMusic={};
            auto packet=[&](bool audible=true){AudioFrame f;SoundEvents pending;applyMenuAudio(f,pending,true,audible);a.routeFrontendMusic(f,1.f/120,audible);return f;};
            packet();const auto theme=packet();
            require(theme.frontendMusicContext&&theme.musicVolume==.37f&&theme.events.count==1&&theme.events.sounds[0].sound==143&&theme.events.sounds[0].loop,"Live title did not route source music143");
            a.titlePage=false;a.titleSettings=true;const auto settings=packet();
            require(settings.events.count==1&&settings.events.sounds[0].sound==143,"Title Settings lost source menu music");
            {
                // Adding a texture pack renews the game revision. Options must keep the original menu style.
                const auto revision=a.gameRevision;const int page=a.menuPage,row=a.selected;const auto assets=a.profileAssets;
                a.gameRevision+="|hd8|stamp";a.menuPage=4;a.selected=89;a.lastPanel.clear();
                a.maybeLoadProfileMenu();a.updatePanel();
                require(a.utilityPanelReady&&a.panelHitRegions.empty()&&a.utilityPanelHitRects.size()==a.mainMenuActions().size()&&a.profileAssets==assets,"Adding HD textures dropped the original options menu");
                a.showMissingTexturePack();a.updatePanel();
                require(a.utilityPanelReady&&a.utilityPanelHitRects.size()==4,"Download offer left the original options menu");
                a.gameRevision=revision;a.menuPage=page;a.selected=row;a.lastPanel.clear();
                // Draw the title again, as the live loop does on return.
                a.titlePage=true;a.titleSettings=false;a.updatePanel();a.titlePage=false;a.titleSettings=true;
            }
            a.titleSettings=false;const auto pause=packet();
            require(!pause.frontendMusicContext&&pause.musicVolume==0&&!pause.events.count&&a.frontendMusic.queued==-1,"Ordinary VR menu retained title theme");
            a.titlePage=true;packet();const auto hidden=packet(false);
            require(!hidden.frontendMusicContext&&!hidden.active&&!hidden.events.count&&a.frontendMusic.queued==-1,"Hidden title leaked music or consumed retained state");
            a.settings.musicVolume=volume;
        }
        for(unsigned row=0;row<5;++row) {
            const auto &r=a.titleHitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
            require(a.pointerOption(hit)==int(row),"Title pointer does not match authored button");
        }
        require(a.selectPointerOption(1)&&a.titleInputReady(),"Title first-click focus invalidated stable action map");a.selected=0;settle();
        // Navigation and pointer focus share the published page's readiness and
        // placement/focus guards; rejected input must not leave audible events.
        for(unsigned guard=0;guard<5;++guard) {
            const auto published=a.titlePublishedDataKey;const int selection=a.selected;
            if(guard==0)a.focused=false;
            if(guard==1)a.placePanel=true;
            if(guard==2)a.placeFront=true;
            if(guard==3)a.titlePublishedDataKey.clear();
            if(guard==4)a.menuFade.begin();
            a.frontMenuSounds={};a.moveMenuSelection(1);
            require(!a.selectPointerOption(1)&&a.selected==selection&&!a.frontMenuSounds.count,"Unready title accepted focus or emitted sound");
            a.focused=true;a.placePanel=a.placeFront=false;a.titlePublishedDataKey=published;a.menuFade={};
        }
        a.frontMenuSounds={};a.moveMenuSelection(0);a.moveMenuSelection(5);
        require(a.selected==0&&!a.frontMenuSounds.count,"Stationary title navigation emitted sound");
        a.moveMenuSelection(-1);require(a.selected==4&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Title wrap focus sound differs");
        a.frontMenuSounds={};require(a.selectPointerOption(4)&&!a.frontMenuSounds.count,"Stationary title pointer emitted sound");
        require(a.selectPointerOption(0)&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Title pointer focus sound missing");settle();
        a.selected=0;a.frontMenuSounds={};
        a.beamContext=a.panelContext();
        auto point=[&](unsigned hand,int row) {
            const auto aim=anchor*Mat4::translation(menuRectCenter(a.titleHitRects.at(row))+Vec3{0,0,1});
            return a.updateMenuBeam(hand,aim,false,false,1.f/72,0);
        };
        require(point(0,1)==1&&point(1,3)==3&&a.menuBeams[0].visible&&a.menuBeams[1].visible&&
                a.selected==0&&!a.frontMenuSounds.count,"Simultaneous beams stole title focus");
        a.moveMenuFocus(0,1);
        require(point(0,2)==2&&point(1,4)==4&&a.selected==1,"Hover overrode stick navigation");
        a.uploadMenuBeams({});capture("both-beams");a.menuBeams={};
        require(!a.titleSelectionTrigger({-1,-1},{false,false}),"Held/nonedge trigger activated title");
        require(a.titleSelectionTrigger({-1,-1},{true,false}),"Fresh trigger failed on highlighted title item");
        require(!a.titleSelectionTrigger({-1,3},{true,false})&&a.selected==1,"Blank trigger activated the other beam");
        require(a.titleSelectionTrigger({2,3},{true,false})&&a.selected==2,"Left trigger missed its own title control");
        require(a.titleSelectionTrigger({2,3},{false,true})&&a.selected==3,"Right trigger missed its own title control");
        a.focused=false;require(!a.titleSelectionTrigger({-1,-1},{false,true}),"Unfocused title accepted fallback trigger");a.focused=true;
        a.selected=0;settle();
        capture("initial");const auto texture=a.titleControls;const auto key=a.titlePublishedKey;
        const auto initial=a.titleTimeline.slide;a.focused=false;a.maybeLoadFrontend(.1f);require(a.titleTimeline.slide==initial,"Unfocused title advanced");a.focused=true;
        a.placeFront=true;a.maybeLoadFrontend(.1f);require(a.titleTimeline.slide==initial,"Unplaced title advanced");a.placeFront=false;
        for(unsigned i=0;i<180;++i)a.maybeLoadFrontend(1.f/120);capture("slide");
        for(unsigned i=0;i<240;++i)a.maybeLoadFrontend(1.f/120);capture("complete");
        require(a.titleControls==texture&&a.titlePublishedKey==key&&!a.titleJob.valid()&&!a.titleStaging&&a.titleTimeline.racer==0,"Title animation rebaked controls or failed to finish");
        const auto timeline=a.titleTimeline;a.drawMenuPanel(projection({-.65f,.65f,.65f,-.65f},500));
        require(a.titleTimeline.slide==timeline.slide&&a.titleTimeline.racer==timeline.racer,"Eye rendering advanced title clock");
        const auto beforeCredits=a.panelPose;const auto creditsTimeline=a.titleTimeline;
        a.frontMenuSounds={};require(a.toggleTitleCredits()&&a.titleAlternate&&!a.titleInputReady(),"Credits toggle kept stale main actions");
        require(!a.selectPointerOption(0),"Credits loading accepted a main-menu pointer");
        a.moveMenuSelection(1);a.dispatchMenuAction();require(a.titleOpen()&&a.titleAlternate&&!a.frontMenuSounds.count,"Credits activated hidden controls or emitted focus sound");
        settle();require(a.titleActions.empty()&&a.titleHitRects.empty()&&a.titleTimeline.racer==creditsTimeline.racer,"Credits retained hidden action targets or reset logo clock");capture("credits");
        const auto creditsKey=a.titlePublishedKey;for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
        require(a.titlePublishedKey==creditsKey&&!a.titleJob.valid()&&!a.titleStaging,"Credits rebaked unchanged artwork");
        require(std::equal(beforeCredits.m,beforeCredits.m+16,a.panelPose.m),"Credits moved menu anchor");
        a.focused=false;require(!a.toggleTitleCredits(),"Unfocused credits accepted toggle");a.focused=true;
        a.backMenu();require(!a.titleAlternate&&!a.titleInputReady(),"Credits Back failed to restore main page safely");settle();
        require(a.titleActions.size()==5&&a.titleTimeline.racer==0,"Credits Back lost main controls or restarted logo");
        require(a.toggleTitleCredits(),"Credits second toggle failed");a.maybeLoadFrontend(0);a.backMenu();settle();
        require(!a.titleAlternate&&a.titleActions.size()==5,"Obsolete credits worker replaced main controls");
        require(a.toggleTitleCredits(),"Credits upload cancellation setup failed");
        const auto uploadDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
        do {
            a.maybeLoadFrontend(0);require(a.titleError.empty(),a.titleError.c_str());
            require(std::chrono::steady_clock::now()<uploadDeadline,"Credits control upload did not arrive");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }while(!a.titleStaging||a.titleUpload!=10);
        a.backMenu();require(!a.titleInputReady()&&!a.selectPointerOption(0),"Abandoned credits GPU upload exposed old main action map");
        settle();require(!a.titleAlternate&&a.titleActions.size()==5,"Main controls failed to rebuild after abandoned credits upload");
        capture("credits-return");
        a.selected=3;settle();a.dispatchMenuAction();require(a.titleSettings&&!a.titleOpen()&&a.menuPage==0,"Title Settings did not open settings categories");
        require(a.mainMenuActions()==std::vector<int>({26,27,28,29,82,75,30}),"Title settings hid a category or exposed race actions");
        require(a.panelText().find("Back to title")!=std::string::npos,"Settings hub mislabeled its return destination");
        a.lastPanel.clear();a.updatePanel();
        require(a.utilityPanelReady&&a.utilityPanelHitRects.size()==a.mainMenuActions().size()&&a.panelHitRegions.empty(),
            "Title settings hub did not use the shared pause-format panel");
        const std::array<int,4> settingsRows{0,1,2,3};
        for(int page=0;page<4;++page) {
            a.lastPanel.clear();a.updatePanel();require(a.selectPointerOption(settingsRows[page]),"Settings category rejected pointer focus");a.dispatchMenuAction();
            require(a.titleSettings&&a.menuPage==page+1&&!a.titleOpen(),"Settings category did not open from title");
            require(a.panelText().find("Back to options")!=std::string::npos,"Settings child mislabeled its return destination");
            a.lastPanel.clear();a.updatePanel();
            require(a.utilityPanelReady&&a.utilityPanelHitRects.size()==a.mainMenuActions().size()&&a.panelHitRegions.empty(),
                "Settings child did not use the shared pause-format panel");
            if(page==0) {
                const auto sheet=renderFrontendPausePanel(a.profileAssets->fonts,a.panelText()).texture;
                std::ofstream out(output+"/settings-vr.ppm",std::ios::binary);out<<"P6\n"<<sheet.width<<' '<<sheet.height<<"\n255\n";
                for(size_t at=0;at<sheet.rgba.size();at+=4)out.write((const char *)&sheet.rgba[at],3);
            }
            if(page==2) {
                const float effects=a.settings.effectsVolume;const int direction=effects<.95f?1:-1;
                a.renderedPanelContext=a.panelContext();
                require(a.selectPointerOption(0)&&a.selected==17,"Title Audio pointer did not select effects volume");
                a.dispatchMenuAction(direction,false);
                require(a.settings.effectsVolume!=effects,"Title Audio failed to adjust effects volume");
                a.dispatchMenuAction(-direction,false);require(std::abs(a.settings.effectsVolume-effects)<.001f,"Title Audio failed to restore effects volume");
            }
            if(page%2){a.selected=30;a.dispatchMenuAction();}else a.backMenu();
            require(a.titleSettings&&a.menuPage==0&&a.selected==26+page&&a.menu,"Settings Back lost category focus or closed the menu");
        }
        a.backMenu();settle();require(a.titleOpen()&&!a.titleSettings&&a.titleTimeline.racer==0,"Settings Back did not restore title");
        a.selected=2;settle();a.dispatchMenuAction();require(a.titleState.pendingDialog==13&&!a.titleInputReady(),"Multiplayer did not invalidate old pointer map");
        a.frontMenuSounds={};a.moveMenuSelection(1);require(a.selected==0&&!a.frontMenuSounds.count&&!a.selectPointerOption(0),"Unpublished modal accepted focus or sound");settle();capture("network");
        require(!a.quitRequested&&a.titleDialogRects.size()==1,"Unavailable network dialog enabled host actions");
        a.frontMenuSounds={};for(int step:{-1,0,1,2,-2})a.moveMenuSelection(step);
        require(a.selected==0&&a.selectPointerOption(0)&&!a.frontMenuSounds.count,"One-button modal repeated focus sound");a.backMenu();settle();
        a.selected=4;settle();a.dispatchMenuAction();require(a.titleState.pendingDialog==16&&a.selected==0&&a.titleDialogOrigin==4,"Quit confirmation lost original first-button focus");settle();
        require(!a.titlePointerInput({0,0},{true,true},{false,false})&&!a.quitRequested&&a.titleState.pendingDialog==16,"Held opening triggers confirmed Quit");
        for(unsigned row=0;row<a.titleDialogRects.size();++row) {
            const auto &r=a.titleDialogRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
            require(a.pointerOption(hit)==int(row),"Original modal pointer differs from button artwork");
        }
        const auto modalPixels=capture("quit");const auto parentTexture=a.titleControls;
        a.titleControls=a.white;
        require(capture("quit-hidden-parent")==modalPixels,"Hidden title controls affected modal pixels");
        a.titleControls=parentTexture;
        // Original buttons show their pressed frame until release. Release
        // outside still clicks audibly, but cannot activate another target.
        a.frontMenuSounds={};
        require(!a.titlePointerInput({1,-1},{true,false},{true,false})&&a.titlePressedRow==1&&a.titleState.pendingDialog==16,"Title trigger press activated dialog early");
        settle();capture("quit-pressed");
        require(!a.titlePointerInput({1,0},{true,true},{false,true})&&a.titlePressedHand==0,"Second hand stole captured title press");
        a.frontMenuSounds={};
        require(!a.titlePointerInput({-1,0},{false,true},{false,false})&&a.titlePressedRow==-1&&a.titleState.pendingDialog==16,"Outside release activated title dialog");
        require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Outside title release lost original click sound");
        settle();a.frontMenuSounds={};
        require(!a.titlePointerInput({-1,1},{false,true},{false,true})&&a.titlePressedHand==1,"Right hand could not press title dialog");
        require(a.titlePointerInput({-1,1},{false,false},{false,false}),"Inside release did not activate captured title button");
        a.dispatchMenuAction();settle();
        require(!a.quitRequested&&!a.titleState.pendingDialog&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==84,"Released No activated twice or lost click");
        a.selected=4;settle();a.dispatchMenuAction();settle();
        require(!a.titlePointerInput({0,-1},{true,false},{true,false}),"Captured Yes activated on press");
        a.focused=false;a.frontMenuSounds={};
        require(!a.titlePointerInput({0,-1},{false,false},{false,false})&&a.titlePressedRow==-1&&!a.frontMenuSounds.count,"Focus loss retained destructive title press");
        a.focused=true;settle();
        require(!a.titlePointerInput({0,-1},{false,false},{false,false})&&!a.quitRequested,"Focus return replayed title release");
        require(!a.titlePointerInput({0,-1},{true,false},{true,false}),"Title press activated before Back");
        a.backMenu();settle();a.selected=4;settle();a.dispatchMenuAction();settle();
        require(!a.titlePointerInput({0,-1},{false,false},{false,false})&&a.titlePressedRow==-1&&!a.quitRequested,"Old dialog release activated new dialog");
        require(a.selectPointerOption(1),"Quit No pointer unavailable after cancellation");a.frontMenuSounds={};require(a.selectPointerOption(1)&&!a.frontMenuSounds.count,"Quit stationary pointer emitted sound");
        a.moveMenuSelection(-1);require(a.selected==0&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Quit Yes focus sound missing");
        a.frontMenuSounds={};a.moveMenuSelection(2);require(a.selected==0&&!a.frontMenuSounds.count,"Quit unchanged navigation emitted sound");
        a.moveMenuSelection(1);require(a.selected==1&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Quit No focus sound missing");settle();
        require(!a.toggleTitleCredits(),"Modal title accepted credits chord");
        const auto paused=a.titleTimeline.slide;a.maybeLoadFrontend(.1f);require(a.titleTimeline.slide==paused,"Modal title advanced animation");
        a.dispatchMenuAction();settle();require(!a.quitRequested&&!a.titleState.pendingDialog,"Quit No requested exit");
        for(bool tournament:{false,true}) {
            a.selected=tournament?1:0;settle();
            const int row=tournament?0:1;
            require(a.selectPressedPointer({-1,row},{false,true})&&a.selected==row,"Trigger missed single-player title entry");
            if(tournament)require(a.titleSelectionTrigger({-1,-1},{false,true}),"Tournament highlight did not accept fresh trigger");
            a.dispatchMenuAction();
            require(a.profileMenuOpen()&&!a.titleOpen()&&a.careerSelection.tournament==tournament&&a.titleEntry,"Title single-player action lost entry mode");
            if(tournament) {
                const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
                do{a.maybeLoadFrontend(0);a.updatePanel();std::this_thread::sleep_for(std::chrono::milliseconds(1));require(std::chrono::steady_clock::now()<deadline,"Profile Back panel did not settle");}while(!a.profileMenuReady());
                a.selected=int(a.namedCareer->profiles().size()+2);a.dispatchMenuAction();
            }else a.dispatchMenuAction(1,true,true);
            settle();require(a.titleOpen(),"Profile Back button/Cancel did not return to title");
        }
        a.selected=4;settle();a.dispatchMenuAction();settle();a.selected=0;settle();a.dispatchMenuAction();
        require(a.quitRequested&&!a.titleState.pendingDialog,"Confirmed Quit did not request activity finish");a.quitRequested=false;
        require(glGetError()==GL_NO_ERROR,"Title GPU state error");
        a.titlePage=false;a.titleEntry=false;a.titleSettings=false;a.careerSelection.tournament=true;
        std::cout<<"PASS live staged original title artwork/logo clipping/stereo,clock-only animation,focus/origin/modal pause,Settings/profile return,both mode routes,unavailable multiplayer and guarded Quit requests\n";
    }
    static void pcImportFlow(App &a,const std::string &output) {
        const auto root=output+"/pc-import",player=root+"/player";require(mkdir(root.c_str(),0700)==0&&mkdir(player.c_str(),0700)==0,"Cannot create PC import QA directory");
        const auto previousPath=a.app->activity->internalDataPath;a.app->activity->internalDataPath=root.c_str();
        auto write=[](const std::string &path,const std::vector<uint8_t> &bytes){std::ofstream f(path,std::ios::binary);f.write((const char*)bytes.data(),bytes.size());require(bool(f),"Cannot write PC import fixture");};
        const auto pc=Bytes::read(output+"/pc-player/ANAKIN.sav").data,global=Bytes::read(output+"/pc-player/tgfd.dat").data;
        write(player+"/ANAKIN.sav",pc);write(player+"/tgfd.dat",global);
        for(unsigned i=0;i<2;++i) {
            auto bytes=pc;std::fill_n(bytes.begin()+4,32,0);const std::string name=i?"PC THIRD":"PC SECOND";
            std::copy(name.begin(),name.end(),bytes.begin()+4);write(player+(i?"/third.sav":"/second.sav"),bytes);
        }
        a.menuFade={};a.pendingMenuAction.reset();a.careerActive=false;a.careerRun.reset();a.titlePage=false;
        auto initial=*a.namedCareer;if(!initial.selectedProfile())initial.select(initial.profiles().front().id);
        writeNamedCareerSave(root+"/named-career.dat",initial,0);a.adoptNamedCareer(initial,true);writeCareerSave(root+"/career.dat",*a.careerSave);
        const auto legacy=Bytes::read(root+"/career.dat").data,committed=Bytes::read(root+"/named-career.dat").data;
        const auto runtime=initial.runtime(a.careerRules).encode();const auto active=a.careerSelection.profileId;
        const auto generation=initial.generation();const auto profiles=initial.profiles().size();const auto loadRevision=a.careerLoadRevision;
        a.careerPage=a.profilePage=false;a.menuPage=4;a.selected=49;a.placePanel=a.placeFront=false;
        const auto anchor=a.panelPose;require(std::find(a.mainMenuActions().begin(),a.mainMenuActions().end(),49)!=a.mainMenuActions().end(),"Game Files omitted PC import action");
        a.change(1);require(a.pcImportOpen()&&a.menuPage==4,"Game Files action did not open PC import");
        auto inject=[&] {a.pcScanTicket=a.pcRequestedTicket;a.pcScanAssets=a.gameRevision;a.pcScanJob=std::async(std::launch::async,[player]{return discoverPcCareerFiles(player);});};
        inject();
        auto settle=[&] {
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
            do{a.pollCareer();a.maybeLoadFrontend(0);a.updatePanel();require(std::chrono::steady_clock::now()<deadline,"PC import page did not settle");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            while(a.careerWrite.valid()||a.pcScanJob.valid()||a.pcPanelJob.valid()||!a.pcInputReady());
            require(std::equal(anchor.m,anchor.m+16,a.panelPose.m),"PC import moved physical panel");
        };
        auto capture=[&](const std::string &name) {
            for(unsigned eye=0;eye<2;++eye) {
                glDepthMask(GL_TRUE);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawMenuPanel(projection({-.7f,.7f,.7f,-.7f},500)*inverseRigid(Mat4::translation({eye?.032f:-.032f,0,0})));
                std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/pc-import-"+name+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
        };
        settle();require(a.pcFiles&&a.pcFiles->racers.size()==3&&a.pcFiles->global.size()==1&&a.pcChoices().size()==5,"PC inventory/page missing");capture("found");
        require(a.utilityPanelReady&&a.utilityPanelHitRects.size()==a.pcChoices().size()&&a.panelHitRegions.empty(),
            "PC import did not use the shared pause-format panel");
        const auto &first=a.utilityPanelHitRects[0];const Vec3 hit{0,(.5f-(first[1]+first[3])*.5f/960)*1.275f,0};
        require(a.pointerOption(hit)==0&&a.selectPointerOption(0),"PC import pointer missed first racer");
        {const auto vehicle=a.vehicle;a.careerActive=true;a.vehicle=nullptr;a.dispatchMenuAction();
         require(!a.careerWrite.valid()&&!a.pcImportSaving&&a.namedCareer->generation()==generation,"Unprepared tournament allowed PC import");
         a.careerActive=false;a.vehicle=vehicle;settle();}
        {auto &name=a.pcFiles->racers[0].profile.name;const auto before=name;name="PC\n  injected\n> row";
         require(renderFrontendPausePanel(a.profileAssets->fonts,a.pcPanelText()).hitRects.size()==a.pcChoices().size(),"PC name injected extra menu actions");name=before;}
        require(mkdir((root+"/named-career.dat.tmp").c_str(),0700)==0,"Cannot block PC import save");
        a.dispatchMenuAction();require(a.pcImportSaving&&a.pendingNamedSelection&&a.careerWrite.valid(),"PC racer did not enter atomic transaction");
        a.backMenu();require(a.pcImportOpen(),"Back escaped pending import");settle();
        require(!a.pcImportSaving&&a.namedCareer->generation()==generation&&Bytes::read(root+"/named-career.dat").data==committed,"Failed import changed committed racers");
        require(rmdir((root+"/named-career.dat.tmp").c_str())==0,"Cannot unblock PC import save");
        a.selected=0;a.dispatchMenuAction();settle();
        require(a.pcImportOpen()&&!a.pcImportSaving&&a.namedCareer->profiles().size()==profiles+1&&a.namedCareer->generation()==generation+1,"PC import did not commit/reveal once");
        const auto imported=a.namedCareer->profiles().back().id;
        require(a.namedCareer->exportPcProfile(imported)==pc&&a.careerSelection.profileId==active&&a.namedCareer->selectedProfile()==active&&a.careerLoadRevision==loadRevision,"PC import changed profile bytes/current racer/scene");
        require(a.namedCareer->runtime(a.careerRules).encode()==runtime&&Bytes::read(root+"/career.dat").data==legacy,"PC import replaced shared records or legacy recovery");
        capture("added");
        const auto saved=Bytes::read(root+"/named-career.dat").data;a.selected=0;a.dispatchMenuAction();settle();
        require(!a.careerWrite.valid()&&a.namedCareer->generation()==generation+1&&Bytes::read(root+"/named-career.dat").data==saved&&a.pcImportMessage.find("already")!=std::string::npos,"Repeated import overwrote duplicate name");capture("duplicate");
        auto choices=a.pcChoices();unsigned next=0;while(next<choices.size()&&choices[next].kind!=App::PcChoice::Next)++next;
        require(next<choices.size(),"PC paging control missing");a.selected=int(next);a.dispatchMenuAction();require(a.pcImportFirst==2&&!a.pcInputReady()&&!a.selectPointerOption(0),"PC paging kept stale import target");settle();
        require(a.pcChoices().front().index==2,"PC second page selected wrong file");
        const auto current=*a.namedCareer;auto newer=current;auto other=pc;std::fill_n(other.begin()+4,32,0);std::copy_n("NEW GENERATION",14,other.begin()+4);newer.importPcProfile(other);a.namedCareer=newer;
        require(!a.pcInputReady()&&!a.selectPointerOption(0),"PC pointer accepted changed named generation");a.namedCareer=current;
        const auto revision=a.gameRevision;a.gameRevision="changed-pc-source";require(!a.pcInputReady(),"PC import accepted changed game assets");a.gameRevision=revision;
        a.backMenu();require(!a.pcImportOpen()&&a.menuPage==4&&a.selected==49,"PC Back did not return to Game Files");
        a.openPcImport();inject();a.focused=false;settle();a.focused=true;
        require(a.namedCareer->profiles().size()==profiles+1&&a.namedCareer->generation()==generation+1,"PC rescan/focus transition reimported racers");
        a.closePcImport();require(readNamedCareerSave(root+"/named-career.dat").exportPcProfile(imported)==pc,"PC imported racer did not survive restart read");
        require(Bytes::read(player+"/ANAKIN.sav").data==pc&&Bytes::read(player+"/tgfd.dat").data==global,"PC UI changed source files");
        require(glGetError()==GL_NO_ERROR,"PC import GPU error");a.app->activity->internalDataPath=previousPath;
        std::cout<<"PASS actual PC import async inventory/fonts/panel,paged/pointer/stale generation/assets guards,failure/Back/retry,single durable addition,duplicate rejection,unchanged active racer/records/legacy/source,focus/rescan,restart and stereo\n";
    }
    static void run(const std::string &exe,const std::string &assets,const std::string &output,bool profileOnly=false) {
        originalFinishStatistics(exe,assets);
        originalUnlockOracle(exe,assets);
        originalResultsOracle(assets);
        careerLaunchFlow(exe,assets,output);
        freeLaunchFlow(exe,assets,output);
        junkyardOracle(exe,assets);
        garageUpgradeCameraOracle(exe,assets);
        originalHubOracle(exe,assets);
        {
            const auto block=Bytes::read(assets+"/out_spriteblock.bin");std::ifstream in(assets+"/frontend-sprite-pages-oracle.txt");
            unsigned sprite,page,cases=0,pixels=0;int right,bottom,left,top;float u,v;
            while(in>>sprite>>page>>right>>bottom>>left>>top>>u>>v) {
                const auto asset=block.asset(sprite,1,0);const unsigned pw=asset.u16(20+page*8),ph=asset.u16(22+page*8),offset=asset.u32(24+page*8);
                require(right-left==int(pw)&&bottom-top==int(ph)&&u>0&&v>0,"Unexpected original page quad");
                for(bool saturated:{false,true}) {
                    const auto image=decodeFrontendIntensitySprite(asset,saturated);const unsigned stride=((pw+15)&~15u)/2;
                    // Original Quad3 vertices give bottom V=0, top V=max.
                    for(unsigned y=0;y<ph;++y)for(unsigned x=0;x<pw;++x) {
                        const auto packed=asset.u8(offset+(ph-1-y)*stride+x/2);const uint8_t value=((x&1)?packed&15:packed>>4)*17;
                        const auto *p=&image.rgba[((top+y)*image.width+left+x)*4];
                        require(p[3]==value&&p[0]==(saturated?255:value)&&p[1]==p[0]&&p[2]==p[0],"Sprite page orientation or saturation differs");++pixels;
                    }
                }
                ++cases;
            }
            require(cases==74&&pixels>10000,"Missing multipart sprite coverage");
            std::cout<<"PASS 74 original sprite page quads, "<<pixels<<" pixel orientation/saturation comparisons\n";
        }
        {
            std::ifstream grid(assets+"/garage-upgrade-grid-oracle.txt");unsigned index,cases=0;Vec3 expected;float worst=0;
            while(grid>>index>>expected.x>>expected.y>>expected.z){worst=std::max(worst,length(frontendUpgradeGridPosition(index)-expected));++cases;}
            require(cases==8&&worst<.00001f,"Original upgrade grid positions differ");
            std::ifstream poses(assets+"/garage-upgrade-pose-oracle.txt");FrontendCamera camera;unsigned selected;float phase,angle;cases=0;worst=0;
            while(poses>>camera.eye.x>>camera.eye.y>>camera.eye.z>>camera.target.x>>camera.target.y>>camera.target.z>>selected>>phase>>angle>>index) {
                const auto actual=frontendUpgradeGridPose(camera,index,selected,phase,angle);
                for(float value:actual.m){float expected;require(bool(poses>>expected),"Truncated upgrade pose");worst=std::max(worst,std::abs(value-expected));}++cases;
            }
            std::cout<<"Original upgrade grid poses="<<cases<<" error="<<worst<<'\n';
            require(cases==768&&worst<.0002f,"Original upgrade model poses differ");
            std::ifstream sprites(assets+"/garage-upgrade-sprite-oracle.txt");cases=0;unsigned slot;
            while(sprites>>selected>>phase>>slot) {
                std::array<uint8_t,7> health;for(unsigned i=0;i<7;++i)health[i]=uint8_t(selected*31+i*43);
                const auto commands=frontendUpgradeGridDraws(selected,health,phase);
                const auto found=std::find_if(commands.begin(),commands.end(),[&](const auto &d){return d.slot==slot;});
                require(found!=commands.end(),"Upgrade sprite missing");int x,y;float sx,sy;sprites>>x>>y>>sx>>sy;
                if(found->x!=x||found->y!=y||std::abs(found->sx-sx)>=.00001f||std::abs(found->sy-sy)>=.00001f) {
                    std::cerr<<"Upgrade draw selected="<<selected<<" slot="<<slot<<" actual="<<found->x<<','<<found->y<<','<<found->sx<<','<<found->sy<<" expected="<<x<<','<<y<<','<<sx<<','<<sy<<'\n';
                    require(false,"Upgrade sprite position/dimensions differ");
                }
                for(auto value:found->colour){unsigned expected;require(bool(sprites>>expected)&&value==expected,"Upgrade sprite colour differs");}++cases;
            }
            require(cases==992,"Missing upgrade artwork/gauge fixtures");
            std::cout<<"PASS 992 original upgrade grid frames, selection markers and condition gauges\n";
            std::ifstream navigation(assets+"/garage-upgrade-navigation-oracle.txt");int x,y;unsigned destination;cases=0;
            while(navigation>>selected>>x>>y>>destination){require(frontendUpgradeNavigate(selected,x,y)==destination,"Original upgrade navigation differs");++cases;}
            require(cases==72,"Missing upgrade grid navigation fixtures");
        }
        {
            std::ifstream in(assets+"/scene-fade-oracle.txt");FrontendFadeRamp ramp;
            bool reveal,done;float dt;unsigned expected,count=0;
            while(in>>reveal>>ramp.alpha>>ramp.initialFrames>>ramp.endFrames>>dt>>expected>>done) {
                ramp.drawnAlpha=0;
                const bool actual=ramp.step(reveal,dt);
                require(actual==done&&ramp.drawnAlpha==expected,"Scene fade differs from original opacity/frame gates");++count;
            }
            require(count==360,"Missing original scene fade cases");
            for(float rate:{72.f,90.f,120.f}) {
                FrontendSceneFade fade;fade.begin();unsigned commits=0;
                for(unsigned frame=0;frame<120;++frame)commits+=fade.advance(1/rate,false);
                require(commits==1&&fade.phase==FrontendSceneFade::Phase::Loading&&fade.brightness()==0,"Fade failed one-time commit/black loading hold");
                for(unsigned frame=0;frame<120;++frame)commits+=fade.advance(1/rate,true);
                require(commits==1&&!fade.busy()&&fade.brightness()==1&&!fade.timedOut,"Fade did not reveal ready scene");
            }
            FrontendSceneFade fade;fade.begin();
            for(unsigned frame=0;frame<720;++frame)fade.advance(1.f/120,false);
            require(!fade.busy()&&fade.timedOut&&fade.brightness()==1,"Failed loader trapped user behind black");
            std::cout<<"PASS 360 original fade cases, scene commit/ready gates at 72/90/120 Hz and loading timeout\n";
        }
        {
            std::ifstream in(assets+"/card-transition-oracle.txt");FrontendCardSlide slide;
            float dt,expected,error=0;int direction;unsigned count=0;
            while(in>>slide.offset>>slide.direction>>dt>>expected>>direction) {
                slide.advance(dt);error=std::max(error,std::abs(slide.offset-expected));
                require(slide.direction==direction,"Card transition endpoint differs from original");++count;
            }
            require(count==309&&error<.0001f,"Card slide differs from owned game");
            std::cout<<"Original card transition cases="<<count<<" error="<<error<<'\n';
        }
        {
            const auto cameras=readFrontendCameras(exe);const auto profile=readFrontendShopProfile(exe);
            std::ifstream in(assets+"/shop-camera-oracle.txt");char kind;unsigned cases=0;float error=0;
            auto vec=[&](){Vec3 v;in>>v.x>>v.y>>v.z;return v;};
            while(in>>kind) {
                if(kind=='T') {
                    unsigned index;bool inspect;int pending;OriginalRandom random;uint32_t expectedSeed;
                    in>>index>>inspect>>pending>>random.state;FrontendCamera destination{vec(),vec()};in>>expectedSeed;
                    const FrontendCamera expected{vec(),vec()};
                    const auto actual=originalShopInspectionCamera(profile,cameras[index],destination,index,inspect,pending!=-1,random);
                    error=std::max({error,length(actual.eye-expected.eye),length(actual.target-expected.target)});
                    require(random.state==expectedSeed,"Inspection camera RNG differs");
                }else if(kind=='P') {
                    unsigned index;in>>index;const auto expected=vec();float aim;in>>aim;
                    const auto target=frontendJunkyardPilotTarget(cameras[index]);
                    error=std::max({error,length(target-expected),std::abs(frontendDroidHeading(target.x-cameras[index].target.x,cameras[index].target.y-target.y)-aim)});
                }else {
                    const auto position=vec(),target=vec();const FrontendCamera camera{vec(),vec()};float dt;in>>dt;const auto expected=vec();
                    error=std::max(error,length(originalJunkyardWalkingCorrection(position,target,camera,dt)-expected));
                }
                require(bool(in),"Truncated camera oracle");++cases;
            }
            std::cout<<"Shop camera/walking cases="<<cases<<" error="<<error<<'\n';
            require(cases==1168&&error<.001f,"Original shop inspection camera/walking mismatch");
        }
        ANativeActivity activity{};activity.internalDataPath=output.c_str();android_app host{};host.activity=&activity;
        App a(&host);a.stationaryMenus=false;a.loaded=true;a.menu=true;a.placePanel=false;a.selected=10;
        a.careerRules=readCareerRules(exe);
        std::array<bool,7> inspectionStages{};
        auto checkInspectionStage=[&] {
            const auto phase=a.frontShop->inspectionPhase;inspectionStages.at(phase)=true;
            if(phase==1)require(!a.frontShop->layout.details,"Part moved forward before camera arrival");
            if(phase==1)require(!a.frontShop->dealSlide.visible(),"Junkyard card appeared before camera arrival");
            if(phase==5)require(!a.frontShop->layout.details&&!a.frontShop->layout.returning&&!a.frontShop->layout.moving,"Camera returned before part reached shelf");
        };
        auto settleInspection=[&](bool detail) {
            for(unsigned frame=0;frame<1800;++frame) {
                a.maybeLoadFrontend(1.f/120);
                checkInspectionStage();
                if(detail?a.frontShop->inspectionReady():(!a.frontShop->inspectionPhase&&!a.frontShop->layout.moving&&!a.frontShop->inspectionBusy()))return;
            }
            throw std::runtime_error("Shop inspection choreography did not settle");
        };
        a.panelPose=Mat4::translation({.2f,1.3f,-2});const auto anchor=a.panelPose;
        a.change(1);require(a.frontendOpen()&&a.frontCourse==0,"Course selection did not open");
        const auto firstCourse=a.courseSelectionSnapshot();
        const int nextCourse=a.careerCourseCatalog(firstCourse.circuit,(firstCourse.selected+1)%firstCourse.count);
        a.change(1,false);require(a.frontCourse==nextCourse&&a.trackIndex==0&&!a.reloadTrack,"Browsing changed active course");
        a.renderedPanelContext=a.panelContext();
        require(a.selectPointerOption(2)&&a.selected==35,"Planet pointer OK did not select course");
        a.change(1);require(a.frontDetails&&a.trackIndex==0,"Details committed course early");
        require(!a.selectPointerOption(0),"Stale planet panel click accepted on details");
        a.renderedPanelContext=a.panelContext();
        require(a.selectPointerOption(3)&&a.selected==35&&!a.selectPointerOption(5),"Course details pointer rows mismatch");
        a.backMenu();require(a.frontendOpen()&&!a.frontDetails,"Details back left selection");
        a.selected=35;a.change(1);a.change(1);require(!a.frontendOpen()&&a.trackIndex==nextCourse&&a.reloadTrack,"Course confirmation failed");
        a.selected=10;a.change(1);a.selected=35;a.change(1,false);a.backMenu();
        require(a.trackIndex==nextCourse&&!a.frontendOpen(),"Cancel changed active course");
        const std::array<int,9> expectedSounds{84,88,84,77,84,84,84,88,77};
        require(a.frontMenuSounds.count==expectedSounds.size(),"Menu sound count mismatch");
        for(unsigned i=0;i<expectedSounds.size();++i)
            require(a.frontMenuSounds.sounds[i].sound==expectedSounds[i],"Menu action sound mismatch");
        a.frontMenuSounds={};
        a.selected=10;a.change(1);a.frontMenuSounds={};
        a.moveMenuSelection(1);require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Row navigation sound missing");
        a.frontDetails=true;a.pendingCareerSave.emplace();a.selected=35;a.frontMenuSounds={};
        a.change(1);require(a.frontMenuSounds.count==0,"Blocked confirmation emitted accept sound");
        a.pendingCareerSave.reset();a.frontDetails=false;a.backMenu();a.frontMenuSounds={};
        require(!a.placePanel&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Course navigation moved panel");
        const int oldPilot=a.settings.pilot;a.selected=21;a.change(1);
        require(a.menuPage==6&&a.frontPilot==oldPilot,"Racer browser did not open");
        a.change(1,false);require(a.settings.pilot==oldPilot,"Browsing committed racer early");
        require(a.mainMenuActions()==std::vector<int>({70,71,39,37}),"Racer selector does not expose the original arrows, OK and Back controls");
        a.renderedPanelContext=a.panelContext();a.selected=70;
        require(!a.selectPressedPointer({2,1},{false,false})&&a.selected==70,
            "Racer menu hover changed stick focus");
        require(a.selectPressedPointer({2,1},{true,false})&&a.selected==39,
            "Trigger did not select the pointed racer action");
        a.backMenu();require(a.menuPage==0&&a.selected==21&&a.settings.pilot==oldPilot,"Racer cancellation changed pilot");
        a.change(1);a.change(1,false);a.selected=39;a.change(1);
        require(a.settings.pilot==(oldPilot+1)%23&&a.menuPage==0&&a.reloadTrack,"Racer confirmation failed");
        require(!a.placePanel&&std::equal(anchor.m,anchor.m+16,a.panelPose.m),"Racer navigation moved panel");
        a.initGL();a.selected=10;a.change(1);a.frontRevision=a.gameRevision="fixture";a.placeFront=false;
        a.frontTrackingOrigin=Mat4::translation({1,1.5f,2})*Mat4::yaw(.4f);
        a.frontJob=std::async(std::launch::async,[&](){return loadFrontendCourseScene(assets,exe);});
        const auto start=std::chrono::steady_clock::now();unsigned polls=0;
        while(!a.frontReady) {
            a.maybeLoadFrontend(0);++polls;
            require(a.frontError.empty(),a.frontError.c_str());
            require(std::chrono::steady_clock::now()-start<std::chrono::seconds(30),"Front-end load timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::cout<<"Loaded "<<a.frontParts.size()<<" original scene parts in "<<polls<<" bounded upload polls\n";
        if(profileOnly) {
            a.careerSave=CareerSave::fresh(a.careerRules);a.careerSelection={0,0,0,0};a.careerPilot=0;
            a.profileAssets=std::make_shared<FrontendProfileAssets>(loadFrontendProfileAssets(output+"/profile-images",exe));
            a.profileAssetsRevision=a.gameRevision;
            a.confirmCareerProfile();
            require(a.vehicleIntroOpen()&&!a.vehicleIntroViewReady(),"Profile OK did not enter the asynchronous intro");
            a.lastPanel.clear();a.updatePanel();
            require(!a.utilityPanelReady&&a.panelHitRegions.empty()&&a.renderedPanelContext==a.panelContext(),
                    "Profile intro loading message was treated as settings actions");
            a.vehicleIntroError="Injected intro failure";a.lastPanel.clear();a.updatePanel();
            require(!a.utilityPanelReady&&a.panelHitRegions.empty(),"Profile intro error message was treated as settings actions");
            std::cout<<"PASS profile confirmation loading and error frames use original-font status rendering without settings actions\n";
            return;
        }
        {
            std::ifstream profiles(assets+"/frontend-pilot-profile-oracle.txt");unsigned pilot,model,count=0;float start,end;Vec3 position;
            while(profiles>>pilot>>model>>start>>end>>position.x>>position.y>>position.z) {
                const auto p=readFrontendPilotProfile(exe,pilot);
                require(p.model==model&&std::abs(p.start-start)<.00001f&&std::abs(p.end-end)<.00001f&&length(p.finalPosition-position)<.00001f,"Original standing pilot metadata differs");++count;
            }
            require(count==23,"Missing pilot profile fixtures");
            std::ifstream poses(assets+"/frontend-pilot-pose-oracle.txt");Vec3 platform;float t,angle,pivot,worst=0;count=0;
            while(poses>>platform.x>>platform.y>>platform.z>>t>>angle>>pivot) {
                const auto actual=frontendPilotPose(platform,position,t,angle,pivot);
                for(float value:actual.m){float expected;require(bool(poses>>expected),"Truncated pilot pose");worst=std::max(worst,std::abs(value-expected));}++count;
            }
            require(count==72&&worst<.0001f,"Original standing pilot placement differs");
            std::cout<<"PASS 23 pilot profiles and "<<count<<" original platform/scale/pivot poses, error="<<worst<<"\n";
            for(float angle:{0.f,91.f,359.f})for(float pivot:{-12.f,0.f,18.f}) {
                const Vec3 platform{31,-47,-6};constexpr float height=30;
                const auto pose=frontendPilotProjectionPose(platform,height,1,angle,pivot);
                require(length(pose.point({0,pivot,0})-Vec3{platform.x,platform.y,height})<.0001f,
                    "VR pilot did not rise to the pod hologram height");
            }
            std::ifstream blends(assets+"/frontend-pilot-blend-oracle.txt");unsigned type;float time,factor;worst=0;count=0;
            while(blends>>type>>time>>factor) {
                Track g;g.animationTargets.resize(1);g.transformNodes.resize(1);g.transformNodes[0].animationTarget=0;g.animatedWorldTransforms.resize(1);
                CourseTransformAnimation ch;ch.target=0;ch.times={0,1,2};auto &s=ch.clock;
                s.flags=0x31000000|type;s.time=time;s.key=int(time>=1);s.start=0;s.end=s.duration=s.outsideDuration=2;
                s.transitionFactor=factor;s.transitionDuration=1;s.transitionKey=s.transitionTime=0;
                for(unsigned i=0;i<3;++i) {
                    if(type==9){Vec3 v;require(bool(blends>>v.x>>v.y>>v.z),"Truncated translation sample");ch.translations.push_back(v);}
                    else{AxisAngle v;for(auto &x:v)require(bool(blends>>x),"Truncated rotation sample");ch.rotations.push_back(v);}
                }
                g.transformAnimations.push_back(ch);updateTrackTransformAnimations(g,0);
                for(float value:g.animatedWorldTransforms[0].m){float expected;require(bool(blends>>expected),"Truncated transition matrix");worst=std::max(worst,std::abs(value-expected));}++count;
            }
            require(count==160&&worst<.0003f,"Original character transition blend differs");
            std::cout<<"PASS "<<count<<" original translation/quaternion transition matrices, error="<<worst<<"\n";
        }
        {
            std::ifstream fixtures(assets+"/frontend-stat-bars-oracle.txt");unsigned cases=0;float worst=0;
            std::array<float,15> input{};
            while(fixtures>>input[0]) {
                for(unsigned i=1;i<input.size();++i)require(bool(fixtures>>input[i]),"Truncated stat input");
                PodStats stats;static_assert(sizeof(stats)==sizeof(input));std::memcpy(&stats,input.data(),sizeof(stats));
                const auto actual=frontendStatBars(stats);
                for(float value:actual){float expected;require(bool(fixtures>>expected),"Truncated stat output");worst=std::max(worst,std::abs(expected-value));}
                ++cases;
            }
            require(cases==161&&worst<.000002f,"Vehicle meters differ from original calculation");
            auto sprite=Bytes::read(assets+"/out_spriteblock.bin").asset(145,1,0);
            for(unsigned mode=0;mode<4;++mode) {
                auto corrupt=sprite;
                if(mode==0)corrupt.data.resize(19);
                if(mode==1)corrupt.data[4]=2;
                if(mode==2)corrupt.data[12]=255;
                if(mode==3)std::fill(corrupt.data.begin()+24,corrupt.data.begin()+28,255);
                bool rejected=false;try{decodeFrontendIntensitySprite(corrupt);}catch(const std::exception &){rejected=true;}
                require(rejected,"Malformed sprite accepted");
            }
            const auto image=renderFrontendStats(a.frontScene->fonts,a.frontScene->statSprites,frontendStatBars(readPodStats(exe,0)));
            std::ofstream out(output+"/vehicle-statistics.ppm",std::ios::binary);out<<"P6\n1024 1024\n255\n";
            for(size_t p=0;p<image.rgba.size();p+=4) {
                char rgb[3];for(unsigned c=0;c<3;++c)rgb[c]=char(image.rgba[p+c]*image.rgba[p+3]/255);
                out.write(rgb,3);
            }
            std::cout<<"PASS "<<cases<<" original stat conversions, maximum error="<<worst<<", bounded sprite decoding\n";
        }
        {
            std::array<FrontendRacerAsset,23> profiles;
            for(unsigned i=0;i<23;++i){profiles[i].profile=readFrontendRacerProfile(exe,i);profiles[i].cables=readPodCableAttachments(exe,i);}
            const auto &hologramCamera=a.frontScene->cameras[36];
            const auto comfortCamera=comfortHologramView(hologramCamera);
            require(std::abs(length(comfortCamera.target-comfortCamera.eye)-
                (length(hologramCamera.target-hologramCamera.eye)*.85f-20.f))<.0001f&&comfortCamera.eye.z==hologramCamera.eye.z,
                "Hologram observer was not moved closer at the accepted eye height");
            const auto menuPose=comfortMenuPanelPose(Mat4{});
            require(length(menuPose.point({})-Vec3{0,0,-1.65f})<.0001f&&
                std::abs(menuPose.m[0]-1)<.0001f&&std::abs(menuPose.m[8])<.0001f,
                "Race-setup menu is not centered squarely in front of the observer");
            const auto savedPage=a.menuPage;a.menuPage=6;
            const auto vehiclePanel=a.panelText();a.menuPage=savedPage;
            require(vehiclePanel.find("Change racer")==std::string::npos&&
                vehiclePanel.find("Use this racer")==std::string::npos&&
                vehiclePanel.find("Inspect vehicle")==std::string::npos,
                "Vehicle panel retained port-specific action rows");
            const auto racerPanel=renderFrontendRacerSelection(a.frontScene->fonts,
                a.frontScene->courseInfoArtwork.axis,a.profileAssets?&a.profileAssets->theme:nullptr,
                readPodName(exe,a.frontPilot),39,0);
            require(racerPanel.hitRects.size()==4&&frontendHubPointerOption({-.65f,.25f,0},racerPanel.hitRects)==0&&
                frontendHubPointerOption({.65f,.25f,0},racerPanel.hitRects)==1,
                "Retail racer arrows/OK/Back pointer layout is incomplete");
            const auto bareRacerPanel=renderFrontendRacerSelection(a.frontScene->fonts,
                a.frontScene->courseInfoArtwork.axis,nullptr,readPodName(exe,a.frontPilot),39,0);
            FrontendHorizontalAxisArtwork emptyAxis;
            for(auto &sprite:emptyAxis.sprites){sprite.width=sprite.height=1;sprite.rgba={0,0,0,0};}
            const auto labelOnlyRacerPanel=renderFrontendRacerSelection(a.frontScene->fonts,
                emptyAxis,nullptr,readPodName(exe,a.frontPilot),39,0);
            const auto centreAlpha=racerPanel.base.rgba[(size_t(600)*racerPanel.base.width+640)*4+3];
            const auto bareCentreAlpha=bareRacerPanel.base.rgba[(size_t(600)*bareRacerPanel.base.width+640)*4+3];
            const auto labelCentreAlpha=labelOnlyRacerPanel.base.rgba[(size_t(600)*labelOnlyRacerPanel.base.width+640)*4+3];
            if(centreAlpha!=0)throw std::runtime_error("Vehicle selection backing still blocks the hologram (themed="+
                std::to_string(centreAlpha)+", bare="+std::to_string(bareCentreAlpha)+", labels="+
                std::to_string(labelCentreAlpha)+")");
            const auto alphaAt=[&](const FrontendHubPanel &panel,size_t at){return panel.base.rgba[at+3]||panel.highlight.rgba[at+3];};
            const auto &okRect=racerPanel.hitRects[2];unsigned okInk=0;
            for(int y=okRect[1]+(okRect[3]-okRect[1])/4;y<okRect[3]-(okRect[3]-okRect[1])/4;++y)
                for(int x=okRect[0]+(okRect[2]-okRect[0])/4;x<okRect[2]-(okRect[2]-okRect[0])/4;++x)
                    okInk+=alphaAt(racerPanel,(size_t(y)*racerPanel.base.width+x)*4);
            require(okInk>5,"Vehicle selection OK label has no visible interior pixels");
            auto centredLabel=[&](const std::array<int,4> &rect,const char *name) {
                int left=rect[2],right=rect[0],top=rect[3],bottom=rect[1];
                for(int y=rect[1];y<=rect[3];++y)for(int x=rect[0];x<=rect[2];++x)
                    if(alphaAt(labelOnlyRacerPanel,(size_t(y)*labelOnlyRacerPanel.base.width+x)*4)) {
                        left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);
                    }
                if(right<left||bottom<top)throw std::runtime_error(std::string(name)+" label is missing");
                if(std::abs(left+right-rect[0]-rect[2])>12||
                        std::abs(top+bottom-rect[1]-rect[3])>12)
                    throw std::runtime_error(std::string(name)+" label is not centred on its button");
            };
            centredLabel(labelOnlyRacerPanel.hitRects[2],"OK");
            centredLabel(labelOnlyRacerPanel.hitRects[3],"Back");
            const auto midpoint=(hologramCamera.eye+hologramCamera.target)*.5f;
            const auto aligned=comfortHologramContentTransform(hologramCamera).point(gameToVR(midpoint));
            require(length(aligned-gameToVR(hologramCamera.target))<.00001f&&
                length(gameToVR(hologramCamera.target)-gameToVR(midpoint))>.5f,
                "Racer/pilot preview did not align with the planet hologram plane");
            const auto gameCamera=vrTransformToGame(frontendCameraPose(comfortCamera));
            const auto originalTrack=frontendTrackPreviewTransform(0,gameCamera,hologramCamera.target,.5f);
            const auto alignedTrack=comfortTrackPreviewPose(originalTrack,gameCamera,hologramCamera.target);
            const Vec3 gameEye{gameCamera.m[12],gameCamera.m[13],gameCamera.m[14]};
            const auto expected=hologramCamera.target+normalize(gameEye-hologramCamera.target)*30.f+
                frontendTrackPreview(0).offset;
            require(length(alignedTrack.point({})-expected)<.001f&&
                    length(alignedTrack.point({})-gameEye)>length(originalTrack.point({})-gameEye),
                "Circuit preview did not move from the PC camera into the planet hologram area");
            for(unsigned planet=0;planet<8;++planet) {
                const auto &preview=a.frontScene->courseInfoArtwork.planetPreviews[planet];
                require(preview.width==128&&preview.height==64&&!preview.rgba.empty(),
                    "CourseInfo did not load the original 2:1 planet preview");
                const auto slot=a.frontScene->planetSurfaceTextures[planet];
                const auto &textures=a.frontScene->planets[planet].textures;
                require(slot<textures.size(),"Planet globe surface texture is missing");
                const auto area=size_t(textures[slot].width)*textures[slot].height;
                for(const auto &texture:textures)
                    require(area>=size_t(texture.width)*texture.height,"Planet globe did not select its authored full surface image");
            }
            const Vec3 thirdProjector{22.7f,-353,-31.5f};
            const auto statsPose=comfortHologramStatsPose(comfortCamera,Mat4{},thirdProjector,hologramCamera.target.z);
            auto chartPoint=thirdProjector;chartPoint.z=hologramCamera.target.z-5;
            require(length(statsPose.point({})-(inverseRigid(frontendCameraPose(comfortCamera)).point(gameToVR(chartPoint))+Vec3{.22f,0,0}))<.0001f,
                "Vehicle statistics left the third projector anchor");
            std::ifstream fixtures(assets+"/frontend-racer-oracle.txt");unsigned pilot,cases=0;float angle,t,expectedAngle,worst=0;
            while(fixtures>>pilot>>angle>>t>>expectedAngle) {
                const auto pose=profiles.at(pilot).pose(a.frontScene->cameras[36],angle,t,1.f/120);
                require(std::abs(angle-expectedAngle)<.0003f,"Preview clock differs");
                for(const auto &part:pose)for(float value:part.m) {
                    float expected;require(bool(fixtures>>expected),"Truncated racer fixture");
                    worst=std::max(worst,std::abs(value-expected));
                }
                ++cases;
            }
            std::cout<<"Racer preview cases="<<cases<<" maximum error="<<worst<<"\n";
            require(cases==690&&worst<.001f,"Original racer preview pose differs");
            std::ifstream garageRoots(assets+"/garage-root-oracle.txt");cases=0;worst=0;
            while(garageRoots>>pilot) {
                for(float value:frontendGarageRoot(profiles.at(pilot).profile).m) {
                    float expected;require(bool(garageRoots>>expected),"Truncated garage root");
                    worst=std::max(worst,std::abs(value-expected));
                }
                ++cases;
            }
            require(cases==23&&worst==0,"Original garage placement differs");
            std::ifstream garage(assets+"/garage-pod-oracle.txt");cases=0;worst=0;double time;
            while(garage>>pilot>>time) {
                for(const auto &part:profiles.at(pilot).garagePose(time))for(float value:part.m) {
                    float expected;require(bool(garage>>expected),"Truncated garage pose");
                    worst=std::max(worst,std::abs(value-expected));
                }
                ++cases;
            }
            std::cout<<"Garage pod/cable cases="<<cases<<" maximum error="<<worst<<"\n";
            require(cases==230&&worst<.001f,"Original garage animation differs");
            std::ifstream cameras(assets+"/garage-camera-oracle.txt");unsigned view;bool preserve;OriginalRandom random;uint32_t expectedSeed;
            cases=0;worst=0;
            while(cameras>>pilot>>time>>view>>preserve>>random.state) {
                auto vec=[&](){Vec3 v;cameras>>v.x>>v.y>>v.z;return v;};
                const FrontendCamera current{vec(),vec()};cameras>>expectedSeed;const FrontendCamera expected{vec(),vec()};
                require(bool(cameras),"Truncated garage camera fixture");
                const auto actual=frontendGarageCamera(frontendGaragePodPose(profiles.at(pilot).profile,time),view,current,preserve,random);
                require(random.state==expectedSeed,"Garage camera RNG differs");
                worst=std::max({worst,length(actual.eye-expected.eye),length(actual.target-expected.target)});++cases;
            }
            std::cout<<"Garage camera cases="<<cases<<" maximum error="<<worst<<'\n';
            require(cases==2760&&worst<.001f,"Original garage camera target differs");
            std::ifstream props(assets+"/garage-props-oracle.txt");unsigned index;cases=0;worst=0;
            while(props>>index) {
                for(float value:frontendGaragePropPose(index).m) {
                    float expected;require(bool(props>>expected),"Truncated garage equipment fixture");worst=std::max(worst,std::abs(value-expected));
                }
                ++cases;
            }
            require(cases==4&&worst<.000001f,"Garage equipment placement differs");
            std::ifstream entries(assets+"/garage-pilot-entry-oracle.txt");cases=0;worst=0;
            while(entries>>pilot) {
                const auto p=readFrontendGaragePilotProfile(exe,pilot);
                for(float value:{p.position.x,p.position.y,p.position.z,p.target.x,p.target.y,p.target.z,p.heading,p.targetHeading}) {
                    float expected;require(bool(entries>>expected),"Truncated garage pilot entry");worst=std::max(worst,std::abs(value-expected));
                }
                ++cases;
            }
            require(cases==23&&worst<.0001f,"Garage pilot entry differs");
            std::ifstream focus(assets+"/garage-pilot-camera-oracle.txt");cases=0;worst=0;
            while(focus>>pilot) {
                auto vec=[&](){Vec3 v;focus>>v.x>>v.y>>v.z;return v;};
                FrontendGarageScene garage;garage.pilotEntry=readFrontendGaragePilotProfile(exe,pilot);garage.pilotActor.state.position=vec();
                garage.camera.current={vec(),vec()};const FrontendCamera expected{vec(),vec()};require(bool(focus),"Truncated garage pilot focus");
                garage.focusView(30,true);worst=std::max({worst,length(garage.camera.target.eye-expected.eye),length(garage.camera.target.target-expected.target)});++cases;
            }
            require(cases==69&&worst<.0001f,"Garage pilot camera differs");
            std::cout<<"PASS four original equipment transforms, 23 pilot entry poses and 69 pilot camera targets\n";
            std::ifstream orbits(assets+"/garage-orbit-oracle.txt");FrontendInspectionOrbit orbit;cases=0;worst=0;
            while(orbits>>orbit.heading>>orbit.pitch>>orbit.radius) {
                Vec3 target,expected;float x,y,zoom,dt,h,p,r;
                orbits>>target.x>>target.y>>target.z>>x>>y>>zoom>>dt>>expected.x>>expected.y>>expected.z>>h>>p>>r;
                require(bool(orbits),"Truncated garage orbit fixture");const auto actual=orbit.step(target,x,y,zoom,dt);
                worst=std::max({worst,length(actual.eye-expected),std::abs(orbit.heading-h),std::abs(orbit.pitch-p),std::abs(orbit.radius-r)});++cases;
            }
            std::cout<<"Garage orbit/zoom cases="<<cases<<" error="<<worst<<'\n';
            require(cases==512&&worst<.002f,"Original garage orbit/zoom differs");
        }
        {
            std::ifstream fixtures(assets+"/frontend-font-oracle.txt");int slot,ch,width,drawable;unsigned cases=0,quads=0;
            while(fixtures>>slot>>ch>>width>>drawable) {
                std::array<int,9> original{};for(auto &v:original)require(bool(fixtures>>v),"Truncated glyph fixture");
                const auto &font=a.frontScene->fonts.at(slot);
                require(font.width(std::string(1,char(ch)))==width,"Original font advance differs");
                const auto *g=font.glyph(ch);
                require(bool(g&&g->page>=0&&g->u>=0)==bool(drawable),"Original glyph presence differs");
                if(g&&g->page>=0&&g->u>=0) {
                    const std::array<int,9> native{100-g->width/2,50+g->height/2,g->offsetX,g->offsetY,
                        g->width,g->height,g->u,g->v,g->flags};
                    require(native==original,"Original glyph rectangle differs");++quads;
                }
                ++cases;
            }
            std::cout<<"Original font cases="<<cases<<" drawable="<<quads<<"\n";
            require(cases==665,"Missing original font coverage");
            a.frontDetails=false;a.selected=35;a.lastPanel.clear();a.updatePanel();
            require(a.courseOptionsArtworkOpen()&&a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==6+a.courseSelectionSnapshot().count&&a.panelHitRegions.empty(),
                "Original course-selection artwork lost pointer rows");
            const auto selection=a.courseSelectionSnapshot();
            require(selection.count==a.careerRules.counts[selection.circuit]&&selection.selected<selection.count&&
                selection.tracks[selection.selected]==a.recordCourse(a.frontCourse),"Course-selection circuit/status mapping differs from retail catalog");
            for(const auto &r:a.courseOptionsHitRects)
                require(r[0]>=0&&r[0]<r[2]&&r[2]<=1280&&r[1]>=0&&r[1]<r[3]&&r[3]<=960,"Invalid original course pointer region");
            auto panel=renderFrontendTextPanel(a.frontScene->fonts,a.panelText());
            for(unsigned row=0;row+1<panel.hitRegions.size()/2;++row)
                require(panel.hitRegions[row*2+1]==panel.hitRegions[row*2+2],"Adjacent utility-menu pointer bands retain a dead strip");
            for(int y=240;y<700;++y)for(int x=0;x<1024;++x)
                require(panel.texture.rgba[(y*1024+x)*4+3]==0,"Menu obscures hologram window");
            require(menuPointerRow({},panel.hitRegions)==-1,"Hologram window activates a row");
            for(unsigned row=0;row<panel.hitRegions.size()/2;++row) {
                const float y=(panel.hitRegions[row*2]+panel.hitRegions[row*2+1])*.5f;
                Vec3 hit;const Vec3 target{0,(.5f-y/1024)*1.7f,0};
                const auto aim=a.panelPose*Mat4::translation(target+Vec3{0,0,1});
                require(menuPointerHit(a.panelPose,aim,hit)&&menuPointerRow(hit,panel.hitRegions)==int(row),"Composed row pointer misses");
            }
            std::ofstream preview(output+"/font-panel.ppm",std::ios::binary);preview<<"P6\n1024 1024\n255\n";
            for(size_t p=0;p<panel.texture.rgba.size();p+=4)preview.write((char*)&panel.texture.rgba[p],3);
            a.frontDetails=true;a.lastPanel.clear();a.updatePanel();require(a.courseOptionsArtworkOpen()?a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==a.mainMenuActions().size()&&a.panelHitRegions.empty():a.panelHitRegions.size()==a.mainMenuActions().size()*2,"Details font pointer rows mismatch");
            std::cout<<"PASS "<<cases<<" original font widths, "<<quads<<" glyph rectangles and actual panel upload/hit regions\n";
        }
        std::array<bool,25> seen{};
        for(const auto &course:a.frontScene->courses) {
            require(course.originalIndex<25&&!seen[course.originalIndex],"Duplicate or invalid original map mapping");seen[course.originalIndex]=true;
        }
        GLuint fbo,colour,depth;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,768,768,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
        glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,768,768);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Preview framebuffer incomplete");
        glViewport(0,0,768,768);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glActiveTexture(GL_TEXTURE0);
        {
            auto &scene=*a.frontScene;const auto savedCamera=scene.camera;
            for(unsigned i=0;i<2;++i)require(!scene.backgroundGeometry[i].meshes.empty()&&a.frontParts[36+i].meshes.size()==scene.backgroundGeometry[i].meshes.size(),"Cantina background was not fully staged");
            std::array<float,2> clocks;for(unsigned i=0;i<2;++i)clocks[i]=scene.backgroundGeometry[i].transformAnimations.front().clock.time;
            a.maybeLoadFrontend(0);
            for(unsigned i=0;i<2;++i)require(clocks[i]==scene.backgroundGeometry[i].transformAnimations.front().clock.time,"Paused cantina actor clock advanced");
            for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
            for(unsigned i=0;i<2;++i)require(std::abs(clocks[i]-scene.backgroundGeometry[i].transformAnimations.front().clock.time)>.001f,"Cantina actor animation stopped");
            glViewport(0,0,768,768);
            for(unsigned actor=0;actor<2;++actor)for(unsigned eye=0;eye<2;++eye) {
                const auto point=scene.backgroundActors[actor].profile.position;
                scene.camera.current={point+Vec3{180,-300,160},point+Vec3{0,0,50}};
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                auto capture=[&] {
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontend(proj,tracked);
                    std::vector<unsigned char> p(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,p.data());return p;
                };
                std::vector<unsigned char> shown;unsigned changed=0;
                for(unsigned angle=0;angle<12&&changed<=100;++angle) {
                    const float turn=float(angle)*3.14159265f/6;
                    scene.camera.current={point+Vec3{float(std::sin(turn))*180,float(std::cos(turn))*180,100},point+Vec3{0,0,40}};
                    shown=capture();require(capture()==shown,"Cantina draw advances actor animation");
                    std::vector<GpuMesh> hidden;hidden.swap(a.frontParts[36+actor].meshes);const auto absent=capture();hidden.swap(a.frontParts[36+actor].meshes);
                    changed=0;for(unsigned i=0;i<shown.size();++i)changed+=shown[i]!=absent[i];
                }
                if(changed<=100)std::cerr<<"Cantina actor="<<actor<<" eye="<<eye<<" changed="<<changed<<'\n';
                std::ofstream out(output+"/cantina-background-"+std::to_string(actor)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&shown[(y*768+x)*4],3);
                require(changed>100,"Cantina background actor invisible through full focused inspection orbit");
            }
            scene.camera=savedCamera;
            std::cout<<"PASS two original cantina background actors, bounded staging, paused/active clocks and stable stereo pixel contribution\n";
        }
        cantinaVisitors(a,exe,assets,output);
        resultsArtwork(a,exe,assets,output);
        ceremonyScene(a,exe,assets,output);
        unlockScene(a,exe,assets,output);
        tauntScene(a,exe,assets,output);
        vehicleIntroScene(a,exe,assets,output);
        finishArtwork(a,exe,assets,output);
        finishFlow(a,exe,assets,output);
        {
            const bool saved=a.panelMesh.translucent;
            glDisable(GL_DEPTH_TEST);
            for(bool prior:{false,true})for(unsigned alpha:{0u,17u,68u,128u,238u,255u}) {
                Texture art;art.width=art.height=1;art.rgba={200,100,50,uint8_t(alpha)};
                const auto texture=uploadTexture(art,false);
                a.panelMesh.translucent=prior;glClearColor(20.f/255,40.f/255,80.f/255,1);glClear(GL_COLOR_BUFFER_BIT);
                a.drawFrontendOverlay(texture,Mat4{});
                uint8_t pixel[4];glReadPixels(384,384,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
                const unsigned background[]{20,40,80};
                for(unsigned c=0;c<3;++c) {
                    const int expected=int((art.rgba[c]*alpha+background[c]*(255-alpha)+127)/255);
                    require(std::abs(int(pixel[c])-expected)<=2,"Frontend overlay lost smooth source alpha");
                }
                require(a.panelMesh.translucent==prior,"Artwork changed following panel opacity");
                glDeleteTextures(1,&texture);
            }
            a.panelMesh.translucent=saved;glEnable(GL_DEPTH_TEST);
            std::cout<<"PASS 12 GLES overlay alpha blends across opaque/translucent prior panels\n";
        }
        {
            const auto material=a.panelMesh.courseMaterial;const bool transparent=a.panelMesh.translucent;
            a.panelMesh.courseMaterial=decodeCourseMaterial({0x1f1f1f03,0x07030103,0x1f1f1f00,0x07070700},0x0c1841c8,{0,0,0,64});
            require(a.panelMesh.courseMaterial.mode==12&&!a.panelMesh.courseMaterial.depthTest&&!a.panelMesh.courseMaterial.depthWrite,"Original floor-shadow material differs");
            a.panelMesh.translucent=true;a.fog.set({});a.lighting.set();
            for(unsigned alpha:{0u,17u,68u,128u,238u,255u}) {
                Texture art;art.width=art.height=1;art.rgba={255,255,255,uint8_t(alpha)};const auto texture=uploadTexture(art,false);
                glClearColor(20.f/255,40.f/255,80.f/255,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.draw(a.panelMesh,texture,Mat4{},Mat4{});
                uint8_t pixel[4];glReadPixels(384,384,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
                const float opacity=(1-alpha/255.f)*(64/255.f);const unsigned background[]={20,40,80};
                for(unsigned c=0;c<3;++c)require(std::abs(int(pixel[c])-int(std::lround(background[c]*(1-opacity))))<=2,"Ground-shadow GPU inverse-alpha blend differs");
                glDeleteTextures(1,&texture);
            }
            a.panelMesh.courseMaterial=material;a.panelMesh.translucent=transparent;
            std::cout<<"PASS six original floor-shadow inverse-alpha GPU blends and depth policy\n";
        }
        {
            const FrontendCamera camera{{0,-400,0},{0,0,0}};const auto catalog=readCareerUpgrades(exe);
            for(unsigned level=0;level<6;++level) {
                CareerProfile profile;profile.levels.fill(uint8_t(level));for(unsigned i=0;i<7;++i)profile.health[i]=uint8_t(i*42);
                auto display=loadFrontendGarageUpgrades(assets,exe,profile);display.advance(.4f,true);
                std::array<GpuPart,8> gpu;
                for(unsigned i=0;i<8;++i) {
                    require(!display.models[i].meshes.empty(),"Missing fitted upgrade/droid geometry");
                    require(display.modelIds[i]==(i<7?catalog[i*6+level].model:109),"Wrong fitted upgrade model");
                    while(gpu[i].uploadNext(display.models[i])){}
                }
                for(unsigned selected:{0u,7u}) {
                    display.selected=selected;display.place(camera);
                    for(unsigned eye=0;eye<2;++eye) {
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.02f,.02f,.02f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        const auto pose=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                        a.drawGarageUpgrades(display,gpu,camera,projection({-.6f,.6f,.6f,-.6f},500),pose);
                        std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                        unsigned visible=0;for(size_t p=0;p<pixels.size();p+=4)visible+=pixels[p]>10||pixels[p+1]>10||pixels[p+2]>10;
                        require(visible>500,"Upgrade grid models not visible");
                        if(level==0||level==5) {
                            std::ofstream out(output+"/garage-upgrades-models-"+std::to_string(level)+"-"+std::to_string(selected)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                        }
                    }
                }
                const auto art=renderFrontendUpgradeGrid(display.sprites,display.selected,display.health,display.phase);
                if(level==0||level==5) {
                    // Original garage viewport (8,8)-(312,232), horizontal FOV45.
                    // A mono reference checks artwork/model composition separately
                    // from the stereo geometry checks above and future VR placement.
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    glViewport(19,19,730,538);
                    const float h=3.14159265358979323846f/8,v=std::atan(std::tan(h)*224.f/304);
                    a.drawGarageUpgrades(display,gpu,camera,projection({-h,h,v,-v},500),a.frontTrackingOrigin);
                    const auto texture=uploadTexture(art,false);Mat4 screen;screen.m[0]=screen.m[5]=1.f/.85f;
                    glViewport(0,0,768,576);glDisable(GL_DEPTH_TEST);a.drawFrontendOverlay(texture,screen);glDeleteTextures(1,&texture);
                    std::vector<uint8_t> pixels(768*576*4);glReadPixels(0,0,768,576,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    std::ofstream out(output+"/garage-upgrades-composed-"+std::to_string(level)+".ppm",std::ios::binary);out<<"P6\n768 576\n255\n";
                    for(int y=575;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                    glViewport(0,0,768,768);glEnable(GL_DEPTH_TEST);
                }
                if(level==0) {
                    std::ofstream out(output+"/garage-upgrades-artwork.ppm",std::ios::binary);out<<"P6\n"<<art.width<<' '<<art.height<<"\n255\n";
                    for(size_t p=0;p<art.rgba.size();p+=4){char rgb[3];for(unsigned c=0;c<3;++c)rgb[c]=char(art.rgba[p+c]*art.rgba[p+3]/255);out.write(rgb,3);}
                }
                for(auto &part:gpu)part.clear();
            }
            std::cout<<"PASS all42 fitted upgrade models, static droid, selected lighting/spin and original artwork rendered offscreen\n";
        }
        std::array<bool,8> planets{};unsigned images=0;
        a.panelPose=a.frontTrackingOrigin*Mat4::translation({0,0,-2});
        a.status.clear();
        for(unsigned pilot=0;pilot<23;++pilot)a.pilotNames[pilot]=readPodName(exe,pilot);
        for(unsigned course=0;course<25;++course) {
            const auto planet=a.frontScene->courses[course].planet;if(planets[planet])continue;planets[planet]=true;
            a.frontCourse=int(course);a.frontDetails=true;
            for(unsigned tick=0;tick<240;++tick)a.maybeLoadFrontend(1.f/120);
            for(unsigned eye=0;eye<2;++eye) {
                a.selected=35;a.lastPanel.clear();a.updatePanel();
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.02f,.02f,.02f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                const auto eyePose=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto projectionMatrix=projection({-1.f,1.f,1.f,-1.f},500);
                a.drawFrontend(projectionMatrix,eyePose);
                std::vector<unsigned char> before(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,before.data());
                a.drawMenuPanel(projectionMatrix*inverseRigid(eyePose));
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                unsigned changed=0;
                for(int y=369;y<399;++y)for(int x=369;x<399;++x)for(int c=0;c<3;++c)
                    require(pixels[(y*768+x)*4+c]==before[(y*768+x)*4+c],"Composed GPU panel obscures center");
                for(size_t p=0;p<pixels.size();++p)changed+=pixels[p]!=before[p];
                require(changed>1000,"Composed GPU controls were not drawn");
                require(glGetError()==GL_NO_ERROR,"Actual app front-end GLES failure");
                const auto path=output+"/planet-"+std::to_string(planet)+"-"+std::to_string(eye)+".ppm";
                std::ofstream out(path,std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                require(bool(out),"Preview write failed");++images;
            }
        }
        {
            // Regression for the reported course-three preview exit. Exercise
            // both the authored Back widget and the physical back action while
            // the camera/projector are moving from CourseInfo13 to Planets12.
            const auto savedCareerSelection=a.frontCareerSelection;
            const auto savedContext=a.originalHubContext;
            a.menu=true;a.careerPage=false;a.menuPage=5;a.frontCourse=2;a.frontScene->select(2);
            a.frontCareerSelection.reset();a.originalHubContext.reset();a.placeFront=false;
            auto leavePreview=[&](bool physicalBack) {
                // A tracked ray can move focus from OK onto a detail-only row
                // before B is pressed.  Returning must not carry that action
                // into the four-control planet selector.
                a.frontDetails=true;a.selected=physicalBack?44:37;a.frontScene->details=true;
                for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
                a.dispatchMenuAction(1,!physicalBack,physicalBack);
                require(!a.frontDetails&&a.frontendOpen()&&a.menuPage==5&&a.selected==35,
                    "Course-three Back left the planet browser or retained its preview");
                for(unsigned frame=0;frame<180;++frame) {
                    a.maybeLoadFrontend(1.f/120);a.lastPanel.clear();a.updatePanel();
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontend(projection({-1.f,1.f,1.f,-1.f},500),a.frontTrackingOrigin);
                    a.drawMenuPanel(projection({-1.f,1.f,1.f,-1.f},500)*inverseRigid(a.frontTrackingOrigin));
                    require(glGetError()==GL_NO_ERROR,"Course-three Back transition GLES failure");
                }
                require(a.courseOptionsPanelReady&&a.courseOptionsHitRects.size()==6+a.courseSelectionSnapshot().count,
                    "Course-three Back did not restore planet selector controls");
            };
            leavePreview(false);leavePreview(true);
            a.frontCareerSelection=savedCareerSelection;a.originalHubContext=savedContext;
        }
        a.menuPage=6;a.frontDetails=false;a.status.clear();a.frontScene->camera.current=a.frontScene->cameras[36];
        a.frontScene->camera.moving=false;a.frontRacerRevision=a.gameRevision;a.stagingTrack=false;a.placeFront=false;
        for(unsigned pilot=0;pilot<23;++pilot) {
            a.frontPilot=int(pilot);a.frontRacerJob=std::async(std::launch::async,[&,pilot]{return loadFrontendRacer(assets,exe,pilot);});
            const auto start=std::chrono::steady_clock::now();
            do {
                a.maybeLoadFrontendRacer(1.f/120);
                require(a.frontRacerError.empty(),a.frontRacerError.c_str());
                require(std::chrono::steady_clock::now()-start<std::chrono::seconds(30),"Racer staging timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(!a.frontRacerReady||a.frontRacer->pilot!=pilot||a.frontRacerJob.valid());
            require(a.frontRacer->statBars==frontendStatBars(readPodStats(exe,pilot)),"Loaded statistics belong to a different racer");
            require(!a.frontRacer->parts[9].meshes.empty()&&!a.frontRacer->parts[9].transformAnimations.empty(),"Standing pilot missing");
            for(unsigned tick=0;tick<120;++tick)a.maybeLoadFrontend(1.f/120);
            unsigned effectMeshes=0;
            for(unsigned part=0;part<9;++part) {
                const auto &source=a.frontRacer->parts[part];
                for(unsigned i=0;i<source.meshes.size();++i) {
                    const auto &mesh=source.meshes[i];const auto &gpu=a.frontRacerParts[part].meshes[i];
                    require(gpu.effect.offset==mesh.effect.offset&&gpu.effect.alpha==mesh.effect.alpha,"Preview effect material was not uploaded");
                    for(float value:gpu.animationTransform.m)require(std::isfinite(value),"Invalid preview joint transform");
                    effectMeshes+=mesh.effect.part>=0;
                }
            }
            require(effectMeshes>0&&a.frontRacer->exhaustTime>0,"Preview exhaust not advancing");
            unsigned cables=0;
            for(unsigned part=5;part<9;++part)for(const auto &mesh:a.frontRacer->parts[part].meshes) {
                require(mesh.vertices.size()==27&&mesh.indices.size()==144,"Preview cable deformation missing");++cables;
            }
            // DisplayPod retains Neva's authored pair; the live racing path hides it.
            if(cables!=(pilot==19?4u:2u))
                throw std::runtime_error("Preview cable presence pilot="+std::to_string(pilot)+" count="+std::to_string(cables));
            glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClearColor(.02f,.02f,.02f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            a.drawFrontend(projection({-1.f,1.f,1.f,-1.f},500),a.frontTrackingOrigin);
            require(glGetError()==GL_NO_ERROR,"Actual racer preview GLES failure");
            if(pilot==0) {
                std::vector<unsigned char> animated(768*768*4),staticPreview(animated.size()),secondEye(animated.size());
                glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,animated.data());
                std::array<std::vector<GpuMesh>,9> saved;
                for(unsigned part=0;part<9;++part) {
                    saved[part]=a.frontRacerParts[part].meshes;
                    for(auto &mesh:a.frontRacerParts[part].meshes) {
                        mesh.animationTransform={};resetPodExhaustMaterial(mesh.effect);
                    }
                }
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontend(projection({-1.f,1.f,1.f,-1.f},500),a.frontTrackingOrigin);
                glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,staticPreview.data());
                for(unsigned part=0;part<9;++part)a.frontRacerParts[part].meshes=std::move(saved[part]);
                unsigned changed=0;for(unsigned i=0;i<animated.size();++i)changed+=animated[i]!=staticPreview[i];
                require(changed>10,"Animated exhaust has no visible GPU contribution");
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontend(projection({-1.f,1.f,1.f,-1.f},500),a.frontTrackingOrigin);
                glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,secondEye.data());
                require(secondEye==animated,"Drawing an additional eye advanced preview effects");
                std::cout<<"PASS animated preview exhaust changes "<<changed<<" framebuffer components; repeat draw is stable\n";
            }
            if(pilot==0||pilot==14||pilot==19) {
                a.selected=39;a.lastPanel.clear();a.updatePanel();
                for(unsigned eye=0;eye<2;++eye) {
                    const auto eyePose=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                    const auto projectionMatrix=projection({-1.f,1.f,1.f,-1.f},500);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontend(projectionMatrix,eyePose);
                    a.frontRacerReady=false;a.drawMenuPanel(projectionMatrix*inverseRigid(eyePose));a.frontRacerReady=true;
                    std::vector<unsigned char> withoutStats(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,withoutStats.data());
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontend(projectionMatrix,eyePose);
                    a.drawMenuPanel(projectionMatrix*inverseRigid(eyePose));
                    std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    unsigned statsPixels=0;
                    for(int y=0;y<768;++y)for(int x=0;x<768;++x)for(int c=0;c<3;++c)
                        statsPixels+=pixels[(y*768+x)*4+c]!=withoutStats[(y*768+x)*4+c];
                    require(statsPixels>500,"Original statistics not visible beside preview");
                    for(int y=369;y<399;++y)for(int x=369;x<399;++x)for(int c=0;c<3;++c)
                        require(pixels[(y*768+x)*4+c]==withoutStats[(y*768+x)*4+c],"Statistics cover central racer preview");
                    // Capture a single pass so translucent controls are not artificially darkened.
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontend(projectionMatrix,eyePose);a.drawMenuPanel(projectionMatrix*inverseRigid(eyePose));
                    glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    std::ofstream out(output+"/racer-"+std::to_string(pilot)+(eye?"-right":"")+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                }
                const auto savedCamera=a.frontScene->camera.current;
                Vec3 low{1e6f,1e6f,1e6f},high{-1e6f,-1e6f,-1e6f};
                const auto &geometry=a.frontRacer->parts[9];
                for(unsigned i=0;i<geometry.meshes.size();++i) {
                    const auto &source=geometry.meshes[i];const auto &gpu=a.frontRacerParts[9].meshes[i];
                    for(const auto &v:source.vertices) {
                        const auto p=gpu.animationTransform.point(v.referencePart>.5f?gpu.referenceTransform.point(v.p):v.p);
                        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
                        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
                    }
                }
                const auto center=vrToGame((low+high)*.5f);const float distance=std::max(.1f,length(high-low))*150;
                a.frontScene->camera.current={center+Vec3{0,distance,distance*.15f},center};
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontend(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/pilot-"+std::to_string(pilot)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                a.frontScene->camera.current=savedCamera;
            }
            // Exercise a complete idle loop with a stationary projector: joint
            // animation must move independently of platform spin, including seams.
            auto &character=*a.frontRacer;const auto before=character.parts[9].animationTargets;
            for(unsigned tick=0;tick<720;++tick)character.advancePilot(a.frontScene->projector,1.f/120);
            bool moved=false;
            for(unsigned i=0;i<before.size();++i)for(unsigned c=0;c<16;++c) {
                const float v=character.parts[9].animationTargets[i].local.m[c];require(std::isfinite(v),"Nonfinite pilot animation");
                moved|=std::abs(v-before[i].local.m[c])>.00001f;
            }
            require(moved,"Standing pilot idle pose does not animate");
            for(const auto &ch:character.parts[9].transformAnimations)
                require(ch.clock.time>=character.pilotProfile.start-.001f&&ch.clock.time<=character.pilotProfile.end+.001f,"Pilot escaped original idle clip");
        }
        std::cout<<"PASS actual racer browse/commit/cancel, stable panel, 23 asynchronous racer/character loads, animated idle loops and rendered previews; three composed stereo panels and three pilot closeups\n";
        {
            const auto pilotBefore=a.settings.pilot;const auto trackBefore=a.trackIndex;const auto reloadBefore=a.reloadTrack;
            const auto garageAnchor=a.panelPose;
            const auto crewSave=a.careerSave;
            for(unsigned pilot:{0u,14u,19u}) {
                if(pilot==0){if(!a.careerSave)a.careerSave=CareerSave::fresh(readCareerRules(exe));auto p=a.careerSave->profile(a.careerSelection.slot);p.pitDroids=4;a.careerSave->setProfile(p);}
                a.menuPage=7;a.frontPilot=int(pilot);a.selected=40;a.frontDetails=false;a.frontMenuSounds={};
                require(a.garageOpen(),"Garage fixture did not open");
                a.frontGarageRevision=a.gameRevision;a.frontGarageReady=false;
                a.frontGarageJob=std::async(std::launch::async,[&exe,&assets,pilot,droids=a.garageDroidCount()]{return loadFrontendGarage(assets,exe,pilot,droids);});
                const auto start=std::chrono::steady_clock::now();a.placeFront=false;
                while(!a.frontGarageReady) {
                    a.maybeLoadFrontend(0);require(a.frontGarageError.empty(),a.frontGarageError.c_str());
                    require(std::chrono::steady_clock::now()-start<std::chrono::seconds(30),"Garage load timed out");
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                auto &garage=*a.frontGarage;
                require(!garage.room.meshes.empty()&&garage.camera.camera==20,"Garage room/entry camera missing");
                require(garage.ownedDroids==a.garageDroidCount(),"Garage ignored saved owned-droid count");
                for(unsigned i=0;i<4;++i)require(garage.workerGeometry[i].meshes.empty()==(i>=garage.ownedDroids),"Garage staged missing/unowned worker geometry");
                const auto workerRandom=garage.workerRandom.state;
                std::array<float,2> backgroundClocks{};
                for(unsigned i=0;i<2;++i) {
                    require(garage.backgroundActors[i].profile.model==111+i&&!garage.backgroundGeometry[i].meshes.empty(),"Original garage background model missing");
                    backgroundClocks[i]=garage.backgroundGeometry[i].transformAnimations.front().clock.time;
                }
                std::array<float,4> workerClocks{};for(unsigned i=0;i<garage.ownedDroids;++i)workerClocks[i]=garage.workerGeometry[i].transformAnimations.front().clock.time;
                a.maybeLoadFrontend(0);
                require(garage.workerRandom.state==workerRandom,"Paused garage consumed worker random draws");
                for(unsigned i=0;i<2;++i)require(garage.backgroundGeometry[i].transformAnimations.front().clock.time==backgroundClocks[i],"Paused background animation advanced");
                for(unsigned i=0;i<garage.ownedDroids;++i)require(garage.workerGeometry[i].transformAnimations.front().clock.time==workerClocks[i],"Paused garage advanced worker animation");
                for(unsigned part=0;part<a.frontGarageParts.size();++part)require(a.frontGarageParts[part].meshes.size()==
                    garage.part(part).meshes.size(),"Garage declared ready before complete upload");
                require(garage.racer.parts[9].meshes.empty()&&garage.racer.garage,"Garage uses miniature preview puppet or exhaust mode");
                // Actual App draw path: owned floor shadows in asymmetric stereo,
                // plus a near-depth cover and preservation of caller raster state.
                {
                    const auto saved=garage.camera.current;
                    const auto shadows=frontendGarageShadowPose(garage.racer.profile,garage.time);
                    Vec3 target{};unsigned present=0;
                    for(unsigned i=0;i<3;++i) {
                        require(garage.racer.shadows[i].meshes.empty()==!garage.shadowPresent[i],"Garage lost authored shadow slot");
                        if(garage.shadowPresent[i]){target=target+Vec3{shadows[i].m[12],shadows[i].m[13],shadows[i].m[14]};++present;}
                    }
                    require(present>0,"Garage has no original shadows");target=target*(1.f/present);
                    garage.camera.current={target+Vec3{400,-650,500},target};
                    std::array<std::vector<unsigned char>,2> stereo;
                    for(unsigned eye=0;eye<2;++eye) {
                        const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                        const auto proj=projection({-.8f,.7f,.75f,-.65f},500);
                        const auto camera=frontendCameraPose(garage.camera.current)*inverseRigid(a.frontTrackingOrigin)*tracked;
                        const auto pv=proj*inverseRigid(camera);
                        auto base=[&] {
                            glClearDepthf(1);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glDisable(GL_POLYGON_OFFSET_FILL);
                            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendGarage(proj,tracked,false);
                            std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                        };
                        const auto without=base();
                        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(3,7);a.drawFrontendGarageShadows(pv);
                        GLfloat factor=0,units=0;GLboolean writes=GL_FALSE;
                        glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);glGetBooleanv(GL_DEPTH_WRITEMASK,&writes);
                        require(glIsEnabled(GL_POLYGON_OFFSET_FILL)&&glIsEnabled(GL_DEPTH_TEST)&&factor==3&&units==7&&writes,"Garage shadow leaked raster/depth state");
                        stereo[eye].resize(without.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,stereo[eye].data());
                        unsigned changed=0;for(unsigned i=0;i<without.size();++i)changed+=without[i]!=stereo[eye][i];
                        std::cout<<"Garage shadow pilot="<<pilot<<" eye="<<eye<<" changed="<<changed<<'\n';
                        require(changed>60,"Garage shadow not visible in stereo ground view");
                        std::ofstream image(output+"/garage-shadow-"+std::to_string(pilot)+"-"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)image.write((char*)&stereo[eye][(y*768+x)*4],3);
                        const auto covered=base();glClearDepthf(0);glDepthMask(GL_TRUE);glClear(GL_DEPTH_BUFFER_BIT);a.drawFrontendGarageShadows(pv);
                        std::vector<unsigned char> occluded(covered.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,occluded.data());
                        require(covered==occluded,"Garage shadow darkened foreground depth cover");
                        glClearDepthf(1);glDisable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0,0);
                    }
                    require(stereo[0]!=stereo[1],"Garage shadow capture lost stereo");garage.camera.current=saved;
                }

                PodCableGeometry cable;deformOriginalPodCable(cable,readPodCableTemplate(exe),1.3f,0,50);
                const auto cableMesh=podCableRenderMesh(cable);
                for(unsigned part=5;part<9;++part)if(!garage.racer.parts[part].meshes.empty()) {
                    const auto &vertices=garage.racer.parts[part].meshes[0].vertices;require(vertices.size()==cableMesh.vertices.size(),"Garage cable topology mismatch");
                    for(unsigned i=0;i<vertices.size();++i)require(length(vertices[i].p-cableMesh.vertices[i].p)<.000001f,"Garage uses preview cable bend");
                }
                a.updatePanel();require(a.panelHitRegions.empty(),"Removed inspection controls remain visible");
                require(!a.selectPointerOption(0),"Garage accepted a pointer during fade");
                require(a.menuDestinationReady(),"Ready garage blocked scene reveal");
                for(unsigned frame=0;a.menuFade.busy();++frame){require(frame<240,"Garage reveal did not finish");a.advanceMenuFade(1.f/120);}
                require(!a.frontMenuSounds.count,"Garage reveal emitted a sound without menu input");
                require(!a.selectPointerOption(0)&&!a.selectPointerOption(4),"Removed garage pointer controls remain active");
                for(unsigned frame=0;garage.camera.moving;++frame){require(frame<1800,"Garage entry camera did not settle");a.maybeLoadFrontend(1.f/120);}
                for(unsigned step=0;step<garage.views.size();++step) {
                    a.change(1,false);unsigned frames=0;
                    do {a.maybeLoadFrontend(1.f/120);require(++frames<1800,"Garage camera did not settle");}while(garage.camera.moving);
                    const auto &expected=garage.cameras[garage.camera.camera];
                    require(length(expected.eye-garage.camera.current.eye)<.001f&&length(expected.target-garage.camera.current.target)<.001f,"Garage viewpoint differs from authored camera");
                }
                require(garage.camera.camera==20,"Inspection views did not wrap to overview");
                const auto model=readPodModelIds(exe,pilot).detailed;
                require(garage.views.size()==(model==30?3u:model==40?7u:5u),"Inspection exposes missing engines or omits pilot");
                for(unsigned frame=0;garage.pilotActor.state.state!=0x11;++frame) {
                    require(frame<3600,"Garage pilot did not reach standing idle");a.maybeLoadFrontend(1.f/120);
                }
                require(length(garage.pilotActor.state.position-garage.pilotEntry.target)<11,"Garage pilot stopped away from original target");
                const auto before=garage.racer.garagePose(garage.time);
                std::array<Vec3,4> workersBefore{};for(unsigned i=0;i<garage.ownedDroids;++i)workersBefore[i]=garage.workers[i].profile.position;
                for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
                require(std::abs(before[0].m[14]-a.frontGaragePose[0].m[14])>.001f,"Garage idle motion stopped");
                if(pilot==0){unsigned moved=0;for(unsigned i=0;i<garage.ownedDroids;++i) {
                    const auto &p=garage.workers[i].profile.position;moved+=length(workersBefore[i]-p)>.001f;
                }require(moved>0,"Working droids lost their moving craft attachments");}
                unsigned workerPixels=0;
                for(unsigned view:{20u,21u,22u,30u})for(unsigned eye=0;eye<2;++eye) {
                    if(std::find(garage.views.begin(),garage.views.end(),view)==garage.views.end())continue;
                    garage.focusView(view,true);
                    for(unsigned frame=0;garage.camera.moving;++frame){require(frame<1800,"Garage focus did not settle");a.maybeLoadFrontend(1.f/120);}
                    a.lastPanel.clear();a.updatePanel();
                    const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                    const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                    auto capture=[&] {
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawFrontend(proj,tracked);
                        std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                    };
                    auto pixels=capture();require(capture()==pixels,"Stereo draw advanced garage animation");
                    if(pilot==0&&view==20) {
                        const auto savedEffects=garage.workerEffects;const int savedTexture=a.frontGarageParts[19].meshes[0].texture;
                        unsigned bestTexture=0,bestAlpha=0;
                        for(const auto &animation:garage.welding.animations)for(unsigned texture:animation.textureFrames) {
                            unsigned alpha=0;const auto &rgba=garage.welding.geometry.textures.at(texture).rgba;
                            for(size_t p=3;p<rgba.size();p+=4)alpha+=rgba[p];if(alpha>bestAlpha){bestAlpha=alpha;bestTexture=texture;}
                        }
                        require(bestAlpha>0,"Welding texture frames are empty");a.frontGarageParts[19].meshes[0].texture=int(bestTexture);
                        std::array<Vec3,4> positions;std::array<float,4> clocks;clocks.fill(float((garage.effectMetadata.begin+garage.effectMetadata.end)*.5));
                        for(unsigned i=0;i<4;++i)positions[i]=garage.workers[i].profile.position;
                        OriginalRandom effectRandom;garage.workerEffects.advance(garage.effectMetadata,4,positions,clocks,garage.camera.current,effectRandom);
                        const auto withEffects=capture();require(capture()==withEffects,"Stereo render mutated welding effects");
                        std::vector<GpuMesh> hidden;hidden.swap(a.frontGarageParts[19].meshes);const auto noSparks=capture();hidden.swap(a.frontGarageParts[19].meshes);
                        unsigned sparkPixels=0;for(size_t p=0;p<withEffects.size();++p)sparkPixels+=withEffects[p]!=noSparks[p];require(sparkPixels>10,"Staged welding sparks are not visible");
                        hidden.swap(a.frontGarageParts[21].meshes);const auto noGround=capture();hidden.swap(a.frontGarageParts[21].meshes);
                        unsigned groundPixels=0;for(size_t p=0;p<withEffects.size();++p)groundPixels+=withEffects[p]!=noGround[p];require(groundPixels>10,"Staged floor shadows are not visible");
                        capture();a.drawMenuPanel(proj*inverseRigid(tracked));std::vector<uint8_t> composed(withEffects.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,composed.data());
                        std::ofstream out(output+"/garage-welding-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&composed[(y*768+x)*4],3);
                        garage.workerEffects=savedEffects;a.frontGarageParts[19].meshes[0].texture=savedTexture;
                    }
                    if(pilot==0) {
                        std::array<std::vector<GpuMesh>,4> hidden;
                        for(unsigned i=0;i<4;++i)hidden[i].swap(a.frontGarageParts[15+i].meshes);
                        const auto absent=capture();for(unsigned i=0;i<pixels.size();++i)workerPixels+=pixels[i]!=absent[i];
                        for(unsigned i=0;i<4;++i)hidden[i].swap(a.frontGarageParts[15+i].meshes);
                    }
                    a.frontGarageReady=false;const auto empty=capture();a.frontGarageReady=true;
                    unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=empty[i];require(changed>10000,"Garage scene not visible");
                    std::array<std::vector<GpuMesh>,9> meshes;
                    for(unsigned i=0;i<9;++i)meshes[i].swap(a.frontGarageParts[i].meshes);
                    const auto room=capture();for(unsigned i=0;i<9;++i)meshes[i].swap(a.frontGarageParts[i].meshes);
                    unsigned podPixels=0;for(unsigned i=0;i<pixels.size();++i)podPixels+=pixels[i]!=room[i];
                    if(view!=30)require(podPixels>100,"Garage pod invisible at inspection focus");
                    if(view==30) {
                        std::vector<GpuMesh> pilotMeshes;pilotMeshes.swap(a.frontGarageParts[14].meshes);
                        auto noPilot=capture();pilotMeshes.swap(a.frontGarageParts[14].meshes);
                        unsigned pilotPixels=0;for(unsigned i=0;i<pixels.size();++i)pilotPixels+=pixels[i]!=noPilot[i];
                        for(unsigned angle=0;pilotPixels<=100&&angle<16;++angle) {
                            a.selected=42;require(a.manipulateGarage(1,0,0,.25f),"Inspection orbit input rejected");pixels=capture();
                            pilotMeshes.swap(a.frontGarageParts[14].meshes);noPilot=capture();pilotMeshes.swap(a.frontGarageParts[14].meshes);
                            pilotPixels=0;for(unsigned i=0;i<pixels.size();++i)pilotPixels+=pixels[i]!=noPilot[i];
                        }
                        if(pilotPixels<=100) {
                            std::ofstream debug(output+"/garage-pilot-failure.ppm",std::ios::binary);debug<<"P6\n768 768\n255\n";
                            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)debug.write((char*)&pixels[(y*768+x)*4],3);
                            const auto p=garage.pilotActor.state.position,t=garage.camera.current.target,e=garage.camera.current.eye;
                            std::cerr<<"Pilot="<<pilot<<" pixels="<<pilotPixels<<" position="<<p.x<<','<<p.y<<','<<p.z<<" target="<<t.x<<','<<t.y<<','<<t.z<<" eye="<<e.x<<','<<e.y<<','<<e.z<<"\n";
                            for(const auto &mesh:a.frontGarageParts[14].meshes)std::cerr<<"mesh center="<<mesh.center.x<<','<<mesh.center.y<<','<<mesh.center.z<<" radius="<<mesh.radius<<'\n';
                        }
                        require(pilotPixels>100,"Garage pilot remains hidden through a complete inspection orbit");a.selected=40;a.lastPanel.clear();a.updatePanel();
                    }
                    capture();a.drawMenuPanel(proj*inverseRigid(tracked));
                    std::vector<unsigned char> composed(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,composed.data());
                    std::ofstream out(output+"/garage-"+std::to_string(pilot)+"-"+std::to_string(view)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&composed[(y*768+x)*4],3);
                    require(glGetError()==GL_NO_ERROR,"Garage GLES error");
                }
                if(pilot==0)require(workerPixels>100,"Staged garage workers are not visible in inspection views");
                if(pilot==0) {
                    const auto savedCamera=garage.camera.current;
                    for(unsigned actor=0;actor<2;++actor)for(unsigned eye=0;eye<2;++eye) {
                        const auto point=garage.backgroundActors[actor].profile.position;
                        garage.camera.current={point+Vec3{300,-600,250},point+Vec3{0,0,60}};
                        const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                        const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                        auto capture=[&] {
                            glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontend(proj,tracked);
                            std::vector<unsigned char> p(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,p.data());return p;
                        };
                        const auto shown=capture();require(capture()==shown,"Background stereo draw advances animation");
                        std::vector<GpuMesh> hidden;hidden.swap(a.frontGarageParts[22+actor].meshes);
                        const auto absent=capture();hidden.swap(a.frontGarageParts[22+actor].meshes);
                        unsigned changed=0;for(unsigned i=0;i<shown.size();++i)changed+=shown[i]!=absent[i];
                        require(changed>100,"Garage background actor has no visible GPU contribution");
                        std::ofstream out(output+"/garage-background-"+std::to_string(actor)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&shown[(y*768+x)*4],3);
                    }
                    garage.camera.current=savedCamera;
                }
                a.selected=42;const auto beforeOrbit=garage.camera.current;
                require(a.manipulateGarage(.1f,-.1f,0,1)&&length(beforeOrbit.eye-garage.camera.current.eye)==0,"Orbit deadzone drifted");
                a.menuFade.begin();require(!a.manipulateGarage(1,1,1,1),"Orbit input escaped fade gate");a.menuFade={};
                require(a.manipulateGarage(0,0,1,.1f),"Inspection zoom rejected");
                const auto close=length(garage.camera.current.eye-garage.camera.current.target);
                require(a.manipulateGarage(0,0,-1,.1f)&&length(garage.camera.current.eye-garage.camera.current.target)>close,"Grip zoom directions reversed");
                garage.focusView(20,false);a.selected=40;
                if(pilot==0) {
                    // Publish the newly requested overview camera's cached target
                    // before measuring a count-only reload of that same view.
                    a.maybeLoadFrontend(0);
                    const auto camera=garage.camera.current;const double time=garage.time;
                    auto profile=a.careerSave->profile(a.careerSelection.slot);profile.pitDroids=2;a.careerSave->setProfile(profile);
                    require(!a.menuDestinationReady(),"Changed crew count revealed stale workers");a.selected=42;
                    require(!a.manipulateGarage(1,0,0,.1f),"Stale crew accepted orbit input");
                    a.frontGarageReady=false;a.frontGarageJob=std::async(std::launch::async,[&exe,&assets,time]{return loadFrontendGarage(assets,exe,0,2,time);});
                    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
                    while(!a.frontGarageReady){a.maybeLoadFrontend(0);require(a.frontGarageError.empty(),a.frontGarageError.c_str());require(std::chrono::steady_clock::now()<deadline,"Crew refresh timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
                    require(a.frontGarage->ownedDroids==2&&a.frontGarage->time==time&&length(a.frontGarage->camera.current.eye-camera.eye)==0&&
                        length(a.frontGarage->camera.current.target-camera.target)==0,"Crew refresh changed garage clock or viewing camera");
                    std::promise<FrontendGarageScene> stale;a.frontGarageJob=stale.get_future();stale.set_value(FrontendGarageScene{});
                    const auto *published=a.frontGarage.get();a.maybeLoadFrontend(0);
                    require(a.frontGarage.get()==published&&a.frontGarageReady&&a.frontGarage->ownedDroids==2,"Obsolete crew replaced matching garage");
                    auto failJob=[&](int pilot,unsigned count,const std::string &revision) {
                        a.frontGarageJobPilot=pilot;a.frontGarageJobDroids=count;a.frontGarageJobRevision=revision;
                        std::promise<FrontendGarageScene> failed;a.frontGarageJob=failed.get_future();
                        failed.set_exception(std::make_exception_ptr(std::runtime_error("injected garage load failure")));
                    };
                    for(unsigned kind=0;kind<3;++kind) {
                        failJob(kind==0?1:0,kind==1?4:2,kind==2?"obsolete-import":a.gameRevision);
                        a.maybeLoadFrontend(0);
                        require(a.frontGarage.get()==published&&a.frontGarageReady&&a.frontGarageError.empty(),"Obsolete failed garage load invalidated matching scene");
                        require(length(a.frontGarage->camera.current.eye-camera.eye)==0&&a.frontGarage->time==time,"Obsolete failed load changed garage camera/time");
                    }
                    profile.pitDroids=3;a.careerSave->setProfile(profile);failJob(0,3,a.gameRevision);a.maybeLoadFrontend(0);
                    require(!a.frontGarageReady&&a.frontGarageError=="injected garage load failure"&&a.menuDestinationReady(),"Current failed garage load did not expose recoverable error");
                    profile.pitDroids=2;a.careerSave->setProfile(profile);a.frontGarageError.clear();a.maybeLoadFrontend(0);
                    require(a.frontGarage.get()==published&&a.frontGarageReady&&a.frontGarageError.empty(),"Garage retry did not recover matching cached scene");
                    a.selected=41;
                }
                a.backMenu();require(a.menuPage==6&&a.selected==39&&!a.garageSceneOpen(),"Garage back did not return to racer selection");
                require(a.settings.pilot==pilotBefore&&a.trackIndex==trackBefore&&a.reloadTrack==reloadBefore,"Inspecting changed live race");
                require(!a.placePanel&&std::equal(garageAnchor.m,garageAnchor.m+16,a.panelPose.m),"Garage moved physical panel");
                if(pilot==0)a.careerSave=crewSave;
            }
            a.placeFront=false;
            std::cout<<"PASS garage saved crew count/four visible workers, retained moving attachments, paused worker clocks/RNG, asynchronous room/pod upload, original idle cable shape, authored camera navigation, stable stereo draws, pointer controls and isolated return to racer selection\n";
        }
        {
            const auto actors=readFrontendShopActors(exe);
            std::ifstream reactions(assets+"/shop-reaction-oracle.txt");unsigned accepted,reactionCases=0;
            float startTime,clipStart,clipEnd,loop,entryBlend,loopBlend;
            while(reactions>>accepted>>startTime>>clipStart>>clipEnd>>loop>>entryBlend>>loopBlend) {
                const auto profile=readFrontendShopReaction(exe,accepted!=0);
                require(profile.start==startTime&&profile.start==clipStart&&profile.end==clipEnd&&
                    profile.loop==bool(loop)&&profile.transition==entryBlend&&profile.loopTransition==loopBlend,
                    "Original Watto reaction timing differs");++reactionCases;
            }
            require(reactionCases==2,"Missing Watto reaction coverage");
            {
                const auto clips=readShopPilotClips(exe,0);const auto target=readFrontendCameras(exe)[1].target;
                std::ifstream oracle(assets+"/shop-pilot-clips-oracle.txt");int next;unsigned cases=0;
                while(oracle>>next) {
                    ShopPilotState s;OriginalRandom random;int wantClip,wantIdle;float wantSpeed;uint32_t wantRandom;unsigned settings;
                    oracle>>s.state>>s.clip>>s.lastIdle>>random.state>>s.heading>>s.targetHeading>>s.speed>>s.position.x>>s.position.y>>s.position.z>>s.target.x>>s.target.y>>s.target.z;
                    oracle>>wantClip>>wantIdle>>wantSpeed>>wantRandom>>settings;
                    const auto restart=frontendShopPilotEntry(s,next,random,target);
                    require(s.clip==wantClip&&s.lastIdle==wantIdle&&s.speed==wantSpeed&&restart==bool(settings),"Original shop pilot clip selection differs");
                    if(next==0x12||next==0x13||next==0x14)require(random.state==wantRandom,"Pilot idle selection RNG differs");
                    if(settings) {
                        float start,low,high,entry,blend;bool loop;oracle>>start>>low>>high>>loop>>entry>>blend;
                        const auto &p=clips.at(s.clip);
                        require(p.start==low&&p.end==high&&(s.speed<0?p.end-.1f:p.start)==start&&s.loop==loop&&p.transition==entry&&s.loopTransition==blend,"Original shop pilot animation settings differ");
                    }
                    require(bool(oracle),"Truncated shop pilot oracle");++cases;
                }
                require(cases==600,"Missing shop pilot cases");std::cout<<"PASS 600 original shop pilot clip/entry/reverse-turn cases\n";
            }
            std::ifstream droidClips(assets+"/droid-clips-oracle.txt");int droidState;float droidSpeed;unsigned droidCases=0;
            while(droidClips>>droidState>>droidSpeed>>startTime>>clipStart>>clipEnd>>loop>>entryBlend>>loopBlend) {
                const auto profile=readFrontendDroidProfile(exe,0,droidState);
                require(profile.start==startTime&&profile.start==clipStart&&profile.end==clipEnd&&profile.loop==bool(loop)&&
                    profile.transition==entryBlend&&profile.loopTransition==loopBlend,"Original droid clip/settings differ");++droidCases;
            }
            require(droidCases==18,"Missing droid clip coverage");
            std::ifstream movement(assets+"/droid-movement-oracle.txt");char kind;unsigned movementCases=0;float motionError=0,turnError=0;
            const auto departureRoute=readFrontendDroidRoute(exe);
            while(movement>>kind) {
                if(kind=='M') {
                    FrontendActorProfile p;float previous,current;uint32_t flags;Vec3 expected;
                    movement>>p.position.x>>p.position.y>>p.position.z>>p.heading>>p.scale>>previous>>current>>flags>>expected.x>>expected.y>>expected.z;
                    const auto got=frontendActorRootMotion(p,previous,current,flags);motionError=std::max(motionError,length(got-expected));
                }else if(kind=='T') {
                    Vec3 p,target;float heading,dt,expected,aim;bool reached;
                    movement>>p.x>>p.y>>p.z>>target.x>>target.y>>target.z>>heading>>dt>>expected>>aim>>reached;
                    const auto got=frontendDroidTurn(p,target,heading,dt);
                    turnError=std::max({turnError,std::abs(got.heading-expected),std::abs(got.targetHeading-aim)});
                    require(got.reached==reached,"Original droid arrival gate differs");
                }else {
                    int index,state,reached;Vec3 start,expected;
                    movement>>index>>start.x>>start.y>>start.z>>expected.x>>expected.y>>expected.z>>state>>reached;
                    const int next=frontendDroidNextWaypoint(index);
                    if(index<3)require(length(departureRoute[index]-start)==0,"Original departure waypoint differs");
                    const auto target=next>=0&&next<3?departureRoute[next]:start;
                    require(length(target-expected)==0&&(next<0?0:11)==state,"Original departure transition differs");
                }
                require(bool(movement),"Truncated movement oracle");++movementCases;
            }
            std::cout<<"Droid root error="<<motionError<<" turn error="<<turnError<<'\n';
            require(movementCases==1204&&motionError<.001f&&turnError<.001f,"Original droid movement differs");
            std::ifstream speeds(assets+"/droid-speed-oracle.txt");unsigned speedIndex;uint32_t word;float expectedSpeed;unsigned speedCases=0;
            while(speeds>>speedIndex>>word>>expectedSpeed){require(frontendDroidSpeed(speedIndex,word)==expectedSpeed,"Original droid speed differs");++speedCases;}
            require(speedCases==32,"Missing droid speed coverage");
            std::ifstream droidCard(assets+"/droid-card-oracle.txt");float droidOffset;unsigned droidSlot;droidCases=0;
            while(droidCard>>droidOffset>>droidSlot) {
                auto draws=frontendDroidDealDraws(droidOffset);auto found=std::find_if(draws.begin(),draws.end(),[&](const auto &d){return d.slot==droidSlot;});
                require(found!=draws.end(),"Missing original droid card sprite");
                int x,y;float sx,sy;std::array<unsigned,4> c;droidCard>>x>>y>>sx>>sy;for(auto &v:c)droidCard>>v;
                require(found->x==x&&found->y==y&&found->sx==sx&&found->sy==sy,"Droid sprite placement differs");
                for(unsigned i=0;i<4;++i)require(found->colour[i]==c[i],"Droid sprite colour differs");++droidCases;
            }
            require(droidCases==18,"Missing droid card comparisons");
            std::cout<<"PASS 18 original droid clip/settings cases, 18 purchase-card commands, 1204 movement/route cases and 32 speed cases\n";
            std::ifstream statOracle(assets+"/frontend-shop-stats-oracle.txt");
            unsigned statPilot,statCases=0;float statWorst=0;
            while(statOracle>>statPilot) {
                CareerProfile profile;profile.pilot=uint8_t(statPilot);unsigned value,level,health;int category;
                for(auto &v:profile.levels){require(bool(statOracle>>value),"Truncated upgrade levels");v=uint8_t(value);}
                for(auto &v:profile.health){require(bool(statOracle>>value),"Truncated upgrade condition");v=uint8_t(value);}
                require(bool(statOracle>>category>>level>>health),"Truncated upgrade selection");
                const auto actual=frontendUpgradeComparison(readPodStats(exe,statPilot),profile,category,level,health);
                for(const auto &bars:{actual.base,actual.current,actual.preview})for(float v:bars) {
                    float expected;require(bool(statOracle>>expected),"Truncated upgrade bars");statWorst=std::max(statWorst,std::abs(v-expected));
                }
                for(int i=0;i<7;++i){int expected;require(bool(statOracle>>expected)&&expected==int(actual.changed==i),"Wrong selected upgrade statistic");}
                ++statCases;
            }
            require(statCases==552&&statWorst<.00001f,"Original upgrade comparison mismatch");
            std::ifstream drawOracle(assets+"/frontend-shop-stat-sprites-oracle.txt");unsigned drawCase,slot,drawCases=0;
            while(drawOracle>>drawCase>>slot) {
                FrontendStatComparison comparison;comparison.current.fill(.5f);comparison.preview=drawCase?
                    std::array<float,7>{.5f,.8f,.2f,.05f,1.f,.51f,.49f}:comparison.current;comparison.changed=int(drawCase);
                const auto draws=frontendStatDraws(comparison,drawCase==2?0x7fffffffu:0);
                const auto found=std::find_if(draws.begin(),draws.end(),[&](const auto &d){return d.slot==slot;});
                require(found!=draws.end(),"Missing original stat sprite");
                const float values[]{float(found->x),float(found->y),found->sx,found->sy,float(found->colour[0]),float(found->colour[1]),float(found->colour[2]),float(found->colour[3])};
                for(float v:values){float expected;require(bool(drawOracle>>expected)&&std::abs(v-expected)<.00001f,"Original comparison sprite differs");}++drawCases;
            }
            require(drawCases==66,"Missing original comparison sprite coverage");
            std::cout<<"PASS 552 original upgrade comparisons and 66 original stat sprite commands; bar error="<<statWorst<<"\n";
            std::ifstream dealOracle(assets+"/frontend-shop-deal-sprites-oracle.txt");unsigned offeredCondition,fittedCondition;float dealOffset;drawCases=0;
            while(dealOracle>>drawCase>>offeredCondition>>fittedCondition>>dealOffset>>slot) {
                const auto draws=frontendDealDraws(offeredCondition,fittedCondition,dealOffset);
                const auto found=std::find_if(draws.begin(),draws.end(),[&](const auto &d){return d.slot==slot;});
                require(found!=draws.end(),"Missing original deal sprite");
                const float values[]{float(found->x),float(found->y),found->sx,found->sy,float(found->colour[0]),float(found->colour[1]),float(found->colour[2]),float(found->colour[3])};
                unsigned component=0;for(float v:values){float expected;require(bool(dealOracle>>expected),"Truncated deal fixture");if(std::abs(v-expected)>=.00001f)std::cout<<"Deal mismatch case="<<drawCase<<" slot="<<slot<<" component="<<component<<" actual="<<v<<" expected="<<expected<<"\n";require(std::abs(v-expected)<.00001f,"Original deal sprite differs");++component;}++drawCases;
            }
            require(drawCases==432,"Missing deal sprite coverage");
            std::cout<<"PASS 432 original price-card and condition-gauge sprite commands\n";
            std::ifstream actorProfiles(assets+"/frontend-shop-actor-profile-oracle.txt");
            unsigned actorIndex,actorModel,actorCases=0;float actorWorst=0;
            while(actorProfiles>>actorIndex>>actorModel) {
                const auto &a=actors.at(actorIndex);require(a.model==actorModel,"Incorrect original shop actor model");
                const float values[]={a.position.x,a.position.y,a.position.z,a.heading,a.scale,a.speed,a.start,a.start,a.end,float(a.loop),a.transition,a.loopTransition};
                for(float actual:values){float expected;require(bool(actorProfiles>>expected),"Truncated actor profile");actorWorst=std::max(actorWorst,std::abs(actual-expected));}++actorCases;
            }
            require(actorCases==5&&actorWorst<.001f,"Original shop actor profile mismatch");
            std::ifstream actorPoses(assets+"/frontend-shop-actor-pose-oracle.txt");float pivot;actorCases=0;
            while(actorPoses>>actorIndex>>pivot) {
                const auto actual=frontendActorPose(actors.at(actorIndex),pivot);
                for(float value:actual.m){float expected;require(bool(actorPoses>>expected),"Truncated actor pose");actorWorst=std::max(actorWorst,std::abs(value-expected));}++actorCases;
            }
            require(actorCases==15&&actorWorst<.001f,"Original shop actor pivot placement mismatch");
            std::cout<<"PASS 5 original shop actor profiles and 15 pivot placements; error="<<actorWorst<<"\n";
            const auto profile=readFrontendShopProfile(exe);std::ifstream oracle(assets+"/frontend-shop-oracle.txt");
            unsigned item,selected,cases=0;float worst=0;
            while(oracle>>item>>selected) {
                const auto actual=frontendShopPartPose(profile,item,selected);
                for(float value:actual.m){float expected;require(bool(oracle>>expected),"Truncated shop fixture");worst=std::max(worst,std::abs(value-expected));}++cases;
            }
            std::cout<<"Shop pose cases="<<cases<<" maximum error="<<worst<<"\n";
            require(cases==245&&worst<.001f,"Original shop part placement differs");
            FrontendShopLayout motion;motion.reset(profile,35,0);motion.swingTime=1.2f;motion.swingAmount=-.7f;
            std::ifstream motionOracle(assets+"/frontend-shop-motion-oracle.txt");
            unsigned frame,camera,lastFrame=~0u;float frameTime;cases=0;worst=0;
            while(motionOracle>>frame>>selected>>frameTime>>camera>>item) {
                if(frame!=lastFrame){motion.advance(profile,selected,frameTime,camera!=0);lastFrame=frame;}
                const auto actual=motion.pose(item);
                for(float value:actual.m){float expected;require(bool(motionOracle>>expected),"Truncated shop motion fixture");worst=std::max(worst,std::abs(value-expected));}++cases;
            }
            std::cout<<"Shop motion cases="<<cases<<" maximum error="<<worst<<"\n";
            require(cases==6755&&worst<.001f,"Original shop browsing motion differs");
            std::ifstream detailOracle(assets+"/frontend-shop-detail-oracle.txt");unsigned detailCase,detailFlag,lastCase=~0u;
            FrontendCamera detailCamera;lastFrame=~0u;cases=0;worst=0;
            while(detailOracle>>detailCase>>frame>>selected>>detailFlag>>frameTime>>detailCamera.eye.x>>detailCamera.eye.y>>detailCamera.eye.z>>detailCamera.target.x>>detailCamera.target.y>>detailCamera.target.z>>item) {
                if(detailCase!=lastCase){motion.reset(profile,35,selected);lastCase=detailCase;lastFrame=~0u;}
                if(frame!=lastFrame){motion.inspect(detailCamera,detailFlag!=0);motion.advance(profile,selected,frameTime);lastFrame=frame;}
                const auto actual=item<42?motion.pose(item):motion.fittedPose();
                unsigned component=0;for(float v:actual.m){float expected;require(bool(detailOracle>>expected),"Truncated inspection fixture");if(std::abs(v-expected)>worst){worst=std::abs(v-expected);if(worst>.001f)std::cout<<"Inspection mismatch case="<<detailCase<<" frame="<<frame<<" item="<<item<<" component="<<component<<" actual="<<v<<" expected="<<expected<<"\n";}++component;}++cases;
            }
            std::cout<<"Shop inspection cases="<<cases<<" maximum error="<<worst<<"\n";
            require(cases==1284&&worst<.001f,"Original shop inspection differs");
            a.careerRules=readCareerRules(exe);a.careerCatalog=readCareerUpgrades(exe);a.careerSave=CareerSave::fresh(a.careerRules);
            auto p=a.careerSave->profile(0);p.money=100000;p.tracks={127,127,127};a.careerSave->setProfile(p);
            a.careerPage=a.shopPage=true;a.junkyardPage=false;a.shopOffer=0;a.careerMessage.clear();a.selected=0;
            a.careerShop.emplace(p,a.careerCatalog);a.frontShopRevision=a.gameRevision;
            a.frontShopJob=std::async(std::launch::async,[&]{return loadFrontendShopScene(assets,exe);});
            // Supply the owned fixture path directly; this offscreen host has no Java activity.
            a.frontShopPilotRevision=a.gameRevision;
            a.frontShopPilotJob=std::async(std::launch::async,[&]{return loadFrontendShopPilot(assets,exe,a.careerSave->profile(0).pilot);});
            const auto start=std::chrono::steady_clock::now();
            do {
                a.maybeLoadFrontend(1.f/120);require(a.frontShopError.empty(),a.frontShopError.c_str());
                require(std::chrono::steady_clock::now()-start<std::chrono::seconds(30),"Shop staging timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(!a.frontShopReady);
            a.placeFront=false;
            for(unsigned i=43;i<48;++i)require(!a.frontShop->parts[i].meshes.empty(),"Missing shop actor geometry");
            const auto before=a.frontShop->parts[43].animationTargets;
            for(unsigned tick=0;tick<720;++tick)a.maybeLoadFrontend(1.f/120);
            bool animated=false;
            for(unsigned i=0;i<before.size();++i)for(unsigned j=0;j<16;++j) {
                const float value=a.frontShop->parts[43].animationTargets[i].local.m[j];require(std::isfinite(value),"Invalid Watto joint");
                animated|=std::abs(value-before[i].local.m[j])>.00001f;
            }
            require(animated,"Watto hover does not animate");
            for(unsigned actor=0;actor<5;++actor)for(const auto &channel:a.frontShop->parts[43+actor].transformAnimations) {
                const auto &profile=a.frontShop->actors[actor].profile;
                require(channel.clock.time>=profile.start-.001f&&channel.clock.time<=profile.end+.001f,"Shop actor escaped selected original clip");
            }
            require(a.frontShop->parts[0].meshes.size()>50,"Original shop environment missing");
            for(unsigned i=1;i<43;++i)require(!a.frontShop->parts[i].meshes.empty(),"Original catalog model missing");
            const auto anchor=a.panelPose;const auto count=a.careerShop->offers().size();require(count>7,"Missing shop selection coverage");
            a.selected=0;a.changeCareer(-1,false);require(a.shopOffer==0,"Shop browsed beyond first offer");
            a.changeCareer(1,false);require(a.shopOffer==1,"Shop next action failed");
            a.maybeLoadFrontend(.05f);
            const auto halfway=a.frontShop->layout.parts[1].position;
            require(length(halfway-a.frontShop->profile.counter)>1,"Shop selection teleported to counter");
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(proj,tracked);
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/shop-motion-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                require(length(a.frontShop->layout.parts[1].position-halfway)==0,"Stereo draw advanced shop motion");
            }
            a.changeCareer(1,false);a.maybeLoadFrontend(0);
            require(length(a.frontShop->layout.parts[1].position-halfway)<.0001f,"Interrupted browse jumped in position");
            a.maybeLoadFrontend(.2f);a.maybeLoadFrontend(0);
            require(length(a.frontShop->layout.parts[2].position-a.frontShop->profile.counter)<.0001f,"Shop move did not finish at counter");
            require(std::equal(std::begin(anchor.m),std::end(anchor.m),std::begin(a.panelPose.m)),"Shop animation moved physical menu");
            std::cout<<"PASS actual shop animated navigation, interrupted move, stationary stereo pose and panel anchor\n";
            for(unsigned offer=0;offer<count;++offer) {
                a.shopOffer=offer;a.lastPanel.clear();a.updatePanel();
                require(bool(a.frontShopStats)&&a.frontShopStats->changed==int(a.careerShop->item(offer).category),"Shop stats did not follow selected offer");
                a.maybeLoadFrontend(.21f);a.maybeLoadFrontend(0);
                require(a.panelHitRegions.empty()&&a.utilityPanelReady&&a.utilityPanelHitRects.size()==6,"Shop pointer controls missing");
                for(int row:{0,4,5}) {
                    const auto &r=a.utilityPanelHitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                    require(r[2]>r[0]&&r[3]>r[1]&&a.pointerOption(hit)==row,"Shop control rectangle selects wrong action");
                    const int previous=a.selected;a.frontMenuSounds={};require(a.selectPointerOption(row)&&a.selected==row,"Shop pointer selects incorrect action");
                    require(a.frontMenuSounds.count==unsigned(previous!=row)&&(!a.frontMenuSounds.count||a.frontMenuSounds.sounds[0].sound==88),"Shop focus sound missing or duplicated");
                    a.frontMenuSounds={};require(a.selectPointerOption(row)&&!a.frontMenuSounds.count,"Stationary shop pointer repeated sound");
                }
                for(int row:{1,2,3,6})require(!a.selectPointerOption(row),"Shop accepts invalid pointer row");
                for(unsigned eye=0;eye<2;++eye) {
                    const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                    const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontendShop(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                    require(glGetError()==GL_NO_ERROR,"Shop GLES rendering failure");
                    if(offer==0||offer==count/2||offer==count-1) {
                        std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                        unsigned covered=0;for(unsigned i=0;i<pixels.size();i+=4)covered+=pixels[i]>12||pixels[i+1]>12||pixels[i+2]>12;
                        require(covered>768*768/2,"Shop environment does not fill the view");
                        // Check each small shelf model independently of the animated player
                        // standing at the counter. Keep the full composition in the capture;
                        // the following inspection checks still include the player.
                        auto pilotMeshes=std::move(a.frontShopPilotGpu.meshes);
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawFrontendShop(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                        std::vector<unsigned char> modelBaseline(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,modelBaseline.data());
                        const auto slot=a.careerShop->offers()[offer].item+1;
                        auto selectedMeshes=std::move(a.frontShopParts[slot].meshes);
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawFrontendShop(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                        std::vector<unsigned char> without(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,without.data());
                        a.frontShopParts[slot].meshes=std::move(selectedMeshes);
                        a.frontShopPilotGpu.meshes=std::move(pilotMeshes);
                        unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=modelBaseline[i]!=without[i];
                        std::cout<<"Shop selected part "<<offer<<" eye="<<eye<<" changed components="<<changed<<"\n";
                        require(changed>6,"Selected shelf model missing from shop view");
                        std::ofstream out(output+"/shop-"+std::to_string(offer)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                    }
                }
                require(std::equal(std::begin(anchor.m),std::end(anchor.m),std::begin(a.panelPose.m)),"Shop action moved panel anchor");
                if(offer==0||offer==count/2||offer==count-1) {
                    const auto funds=a.careerSave->profile(0).money;
                    a.selected=1;a.changeCareer(1,true);
                    require(a.frontShopDetails&&!a.pendingCareerSave,"Inspect action purchased a part");
                    require(!a.selectPointerOption(1),"Stale browsing pointer accepted on inspection");
                    a.maybeLoadFrontend(.05f);a.changeCareer(1,true);
                    require(!a.pendingCareerSave,"Inspection transition allowed purchase");
                    require(a.frontShop->dealSlide.visible()&&!a.frontShop->dealSlide.settled(),"Inspection card did not slide in");
                    settleInspection(true);a.updatePanel();
                    require(a.frontShop->layout.details&&!a.frontShop->layout.moving,"Inspection did not settle");
                    const auto dealQuote=a.careerShop->quote(a.careerSave->profile(0),offer);
                    require(a.frontShopDeal&&a.frontShopDeal->price==dealQuote.price&&a.frontShopDeal->trade==dealQuote.tradeIn&&a.frontShopDeal->money==funds,"Deal card disagrees with purchase quote");
                    if(offer==0) {
                        // Actual shader clips the moving artwork to its stationary VR surface.
                        const auto oldTexture=a.frontendDealTexture;const auto oldSlide=a.frontShop->dealSlide;
                        a.frontendDealTexture=uploadTexture(Texture{});
                        const auto pv=Mat4::translation({-.09296875f,-.0962890625f,0})*inverseRigid(a.panelPose);
                        auto sample=[&](float offset) {
                            a.frontShop->dealSlide.offset=offset;glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                            a.drawMenuPanel(pv);std::array<unsigned char,4> top{},bottom{};
                            glReadPixels(500,500,1,1,GL_RGBA,GL_UNSIGNED_BYTE,top.data());
                            glReadPixels(500,260,1,1,GL_RGBA,GL_UNSIGNED_BYTE,bottom.data());
                            return std::array<unsigned,2>{top[0],bottom[0]};
                        };
                        const auto full=sample(20),half=sample(-140),hidden=sample(-300);
                        require(full[0]>240&&full[1]>240&&half[0]>240&&half[1]==hidden[1]&&half[1]<100,
                            "Card texture slide wraps, shifts its surface, or fails clipping");
                        float leaked=1;glGetUniformfv(a.shaderProgram,a.panelSlideLocation,&leaked);
                        require(leaked==0,"Card offset leaked into scene rendering");
                        glDeleteTextures(1,&a.frontendDealTexture);a.frontendDealTexture=oldTexture;a.frontShop->dealSlide=oldSlide;
                        auto emptyWallet=a.careerSave->profile(0);emptyWallet.money=0;a.careerSave->setProfile(emptyWallet);a.updatePanel();
                        require(a.frontShopDeal&&a.frontShopDeal->money==0,"Deal card cached old wallet balance");
                        emptyWallet.money=funds;a.careerSave->setProfile(emptyWallet);a.updatePanel();
                    }
                    for(unsigned eye=0;eye<2;++eye) {
                        const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                        const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                        auto render=[&](){glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendShop(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;};
                        const auto pixels=render();a.frontShop->layout.moving=true;const auto without=render();a.frontShop->layout.moving=false;
                        unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=without[i];
                        require(changed>6,"Fitted part missing in inspection");
                        std::cout<<"Inspection fitted part offer="<<offer<<" eye="<<eye<<" changed components="<<changed<<"\n";
                        const auto savedDeal=a.frontShopDeal;a.frontShopDeal.reset();const auto noDeal=render();a.frontShopDeal=savedDeal;
                        changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=noDeal[i];
                        require(changed>100,"Deal card missing in composed inspection");
                        std::cout<<"Inspection deal card offer="<<offer<<" eye="<<eye<<" changed components="<<changed<<"\n";
                        std::ofstream out(output+"/shop-detail-"+std::to_string(offer)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                        require(glGetError()==GL_NO_ERROR,"Inspection GLES failed");
                    }
                    a.backMenu();require(a.shopPage&&!a.frontShopDetails,"Inspection cancel left shop");
                    a.maybeLoadFrontend(.05f);a.selected=1;a.changeCareer(1,true);
                    require(!a.frontShopDetails,"Return transition allowed re-entry");
                    settleInspection(false);a.updatePanel();
                    require(!a.frontShop->dealSlide.visible()&&!a.frontShopDeal,"Cancelled card remained visible after return");
                    require(!a.frontShop->layout.returning&&a.careerSave->profile(0).money==funds,"Inspection cancel changed money or failed return");
                    require(std::equal(std::begin(anchor.m),std::end(anchor.m),std::begin(a.panelPose.m)),"Inspection moved panel anchor");
                }
            }
            std::cout<<"PASS actual shop async staging, 42 catalog models, "<<count<<" offered parts in both eyes and three pointer controls\n";
            for(unsigned loss=0;loss<2;++loss) {
                CareerProfile comparisonProfile;comparisonProfile.levels.fill(loss?5:0);
                const auto comparison=frontendUpgradeComparison(a.frontShop->baseStats[0],comparisonProfile,0,loss?1:5,255);
                const auto image=renderFrontendStats(a.frontShop->fonts,a.frontShop->statSprites,comparison);
                writeArtwork(output+"/shop-stat-"+(loss?std::string("loss"):std::string("gain"))+".ppm",image);
            }
            for(unsigned state=0;state<3;++state) {
                FrontendDeal deal{a.careerCatalog[5].name,a.careerCatalog[0].name,state==2?0u:255u,state==1?127u:255u,14000,250,state==2?0:100000};
                const auto image=renderFrontendDeal(a.frontShop->fonts,a.frontShop->dealSprites,deal);
                writeArtwork(output+"/shop-deal-"+std::to_string(state)+".ppm",image);
            }
            const auto previousComparison=*a.frontShopStats;const auto savedText=a.lastPanel;
            const auto savedPilot=p.pilot;p.pilot=19;a.careerSave->setProfile(p);a.updatePanel();
            require(a.lastPanel==savedText&&!(*a.frontShopStats==previousComparison),"Comparison stale when pilot changes without panel text");
            p.pilot=savedPilot;a.careerSave->setProfile(p);a.updatePanel();
            require(*a.frontShopStats==previousComparison,"Restoring pilot did not restore comparison");
            auto comparisonPixels=[&]() {
                const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(proj,a.frontTrackingOrigin);a.drawMenuPanel(proj*inverseRigid(a.frontTrackingOrigin));
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
            };
            a.frontShopStatAlpha=100.f/255;const auto dim=comparisonPixels();
            a.frontShopStatAlpha=254.f/255;const auto bright=comparisonPixels();unsigned pulsed=0;
            for(unsigned i=0;i<dim.size();++i)pulsed+=dim[i]!=bright[i];
            require(pulsed>0&&bright==comparisonPixels(),"Comparison pulse missing or changes between eye draws");
            require(glGetError()==GL_NO_ERROR,"Shop comparison GLES failure");
            std::cout<<"PASS shop comparison follows pilot/offer and pulse changes "<<pulsed<<" framebuffer components without re-upload\n";
            const auto savedCamera=a.frontShop->camera;
            for(unsigned actor : {0u,1u}) {
                Vec3 low{1e6f,1e6f,1e6f},high{-1e6f,-1e6f,-1e6f};const auto &g=a.frontShop->parts[43+actor];
                for(unsigned i=0;i<g.meshes.size();++i)for(const auto &v:g.meshes[i].vertices) {
                    const auto &gpu=a.frontShopParts[43+actor].meshes[i];
                    const auto point=gpu.animationTransform.point(v.referencePart>.5f?gpu.referenceTransform.point(v.p):v.p);
                    low={std::min(low.x,point.x),std::min(low.y,point.y),std::min(low.z,point.z)};
                    high={std::max(high.x,point.x),std::max(high.y,point.y),std::max(high.z,point.z)};
                }
                const auto center=vrToGame((low+high)*.5f);const float distance=std::max(.1f,length(high-low))*150;
                a.frontShop->camera={center+Vec3{0,-distance,distance*.1f},center};
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/shop-actor-"+std::to_string(actor)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                if(actor==0)for(bool accepted:{false,true}) {
                    for(int i=0;i<300;++i)a.maybeLoadFrontend(1.f/120);
                    a.frontShop->setWattoState(0x1d);
                    a.shopTradeReaction(accepted);
                    require(a.frontShop->watto.state==(accepted?0x23:0x24),"Trade did not trigger Watto gesture");
                    for(int i=0;i<60;++i)a.maybeLoadFrontend(1.f/120);
                    require(a.frontShop->watto.state!=(0x1d),"Reaction ended early");
                    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                    std::vector<unsigned char> reaction(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,reaction.data());
                    unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=reaction[i];
                    require(changed>100,"Watto gesture not visible");
                    std::ofstream capture(output+"/shop-reaction-"+std::to_string(accepted)+".ppm",std::ios::binary);capture<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)capture.write((char*)&reaction[(y*768+x)*4],3);
                    for(int i=0;i<300;++i)a.maybeLoadFrontend(1.f/120);
                    require(a.frontShop->watto.state==0x1d&&a.frontShop->actors[0].profile.loop,"Watto did not resume hovering");
                    std::cout<<"PASS original Watto reaction "<<accepted<<", return to hover; changed components="<<changed<<'\n';
                }
                if(actor==1) {
                    const auto originalOwned=p.pitDroids;p.pitDroids=4;a.careerSave->setProfile(p);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                    std::vector<unsigned char> sold(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,sold.data());
                    unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=sold[i];
                    require(changed>100,"Buying all droids did not remove their rendered models");
                    p.pitDroids=originalOwned;a.careerSave->setProfile(p);
                    std::cout<<"Shop sold-droid render changed components="<<changed<<"\n";
                }
            }
            a.frontShop->camera=savedCamera;
            // Use real App navigation and async saving, not a parallel mock shop.
            p.pitDroids=1;p.money=500;a.careerSave->setProfile(p);
            const auto droidAnchor=a.panelPose;
            a.frontShopDetails=false;a.selected=2;a.updatePanel();
            a.changeCareer(1,true);require(a.frontShopDroids&&!a.pendingCareerSave,"Droid entry purchased immediately");
            require(!a.selectPointerOption(1),"Stale parts pointer purchased a droid");
            a.maybeLoadFrontend(0);a.updatePanel();
            require(a.frontShop->inspectionBusy()&&a.frontShop->droidStates[2]!=3,"Droid unfolded before camera arrival");
            settleInspection(false);
            require(a.frontShop->inspectedDroid==2&&a.frontShop->droidStates[2]==3,"Wrong sale droid unfolded");
            require(length(a.frontShop->camera.eye-readFrontendCameras(exe)[2].eye)<.0001f,"Wrong original droid camera");
            require(!a.frontShopStats&&!a.frontShopDeal&&a.frontDroidMoney==500,"Droid page retained part comparison");
            {
                const auto card=renderFrontendDroidDeal(a.frontShop->fonts,a.frontShop->dealSprites,500);
                writeArtwork(output+"/shop-droid-card.ppm",card);
            }
            for(int tick=0;tick<480;++tick)a.maybeLoadFrontend(1.f/120);
            require(a.frontShop->droidStates[2]==2,"Unfold did not enter original inspection pose");
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto projectionMatrix=projection({-.65f,.65f,.65f,-.65f},500);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendShop(projectionMatrix,tracked);
                a.drawMenuPanel(projectionMatrix*inverseRigid(tracked));
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                require(glGetError()==GL_NO_ERROR,"Droid inspection GLES failure");
                auto meshes=std::move(a.frontShopParts[46].meshes);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(projectionMatrix,tracked);a.drawMenuPanel(projectionMatrix*inverseRigid(tracked));
                std::vector<unsigned char> hidden(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,hidden.data());
                a.frontShopParts[46].meshes=std::move(meshes);
                unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=hidden[i];
                require(changed>100,"Selected unfolded droid not visible in composed eye view");
                std::cout<<"Selected droid visible in eye "<<eye<<", changed components="<<changed<<'\n';
                std::ofstream out(output+"/shop-droids-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
            a.selected=1;a.changeCareer(1,true);require(!a.pendingCareerSave&&a.careerSave->profile(0).pitDroids==1,"Insufficient funds purchased droid");
            a.backMenu();a.maybeLoadFrontend(0);
            require(a.shopPage&&!a.frontShopDroids&&a.frontShop->droidStates[2]==4,"Cancel did not fold droid");
            settleInspection(false);
            require(length(a.frontShop->camera.eye-a.frontShop->inspectionCamera.target.eye)<.0001f&&a.frontShop->inspectionCamera.camera==1,"Cancel did not reach original parts camera target");
            for(int tick=0;tick<480;++tick)a.maybeLoadFrontend(1.f/120);
            require(a.frontShop->parts[46].transformAnimations.front().clock.time>=a.frontShop->actors[3].profile.end,"Cancelled droid did not finish folding");
            p.money=100000;a.careerSave->setProfile(p);a.selected=2;a.changeCareer(1,true);a.maybeLoadFrontend(0);
            settleInspection(false);
            for(unsigned owned=1;owned<4;++owned) {
                const std::string invalidPath=output+"/career.dat/not-a-directory";
                if(owned==1)activity.internalDataPath=invalidPath.c_str();
                a.selected=1;a.changeCareer(1,true);require(bool(a.pendingCareerSave),"Droid confirmation did not save");
                const auto wallet=a.careerSave->profile(0).money;a.changeCareer(1,true);
                const auto since=std::chrono::steady_clock::now();
                while(a.careerWrite.valid()) {
                    a.pollCareer();require(std::chrono::steady_clock::now()-since<std::chrono::seconds(5),"Droid save timed out");
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                if(owned==1) {
                    require(a.pendingCareerSave&&a.pendingDroidDeparture==2&&a.careerSave->profile(0).pitDroids==1&&!a.frontShop->droidDeparting(2),"Failed save started departure or committed ownership");
                    activity.internalDataPath=output.c_str();a.saveCareer();
                    while(a.careerWrite.valid()) {
                        a.pollCareer();require(std::chrono::steady_clock::now()-since<std::chrono::seconds(5),"Droid save retry timed out");
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }
                }
                require(a.careerSave->profile(0).pitDroids==owned+1&&a.careerSave->profile(0).money==wallet-1000,"Droid save charged twice or lost ownership");
                require(a.frontShop->droidDeparting(3-owned)&&a.frontShop->droidStates[3-owned]==10,"Purchased droid disappeared instead of departing");
                if(owned<3){a.maybeLoadFrontend(0);require(a.frontShop->inspectedDroid==int(2-owned),"Next available droid not selected");}
                if(owned==1) {
                    const auto start=a.frontShop->actors[3].profile.position;
                    for(int tick=0;tick<120;++tick)a.maybeLoadFrontend(1.f/120);
                    require(length(a.frontShop->actors[3].profile.position-start)>1,"Purchased droid did not advance from animation root motion");
                    const auto projectionMatrix=projection({-.65f,.65f,.65f,-.65f},500);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontendShop(projectionMatrix,a.frontTrackingOrigin);
                    std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    auto meshes=std::move(a.frontShopParts[46].meshes);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendShop(projectionMatrix,a.frontTrackingOrigin);
                    std::vector<unsigned char> hidden(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,hidden.data());a.frontShopParts[46].meshes=std::move(meshes);
                    unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=hidden[i];require(changed>100,"Departing owned droid no longer rendered");
                    std::ofstream out(output+"/shop-droid-departure.ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                    std::cout<<"Departing owned droid visible, changed components="<<changed<<'\n';
                }
            }
            require(!a.shopPage&&!a.frontShopDroids&&a.selected==8,"Last droid did not return to tournament");
            require(std::equal(std::begin(droidAnchor.m),std::end(droidAnchor.m),std::begin(a.panelPose.m)),"Droid actions moved physical menu");
            require(readCareerSave(output+"/career.dat").profile(0).pitDroids==4,"Droid ownership not persisted");
            unsigned departureFrames=0;
            while(a.frontShop->hasDepartingDroids()&&departureFrames<24000){a.maybeLoadFrontend(1.f/120);++departureFrames;}
            if(a.frontShop->hasDepartingDroids())for(unsigned i=0;i<4;++i) {
                const auto &p=a.frontShop->actors[i+1].profile;
                std::cerr<<"Droid "<<i<<" state="<<a.frontShop->droidStates[i]<<" waypoint="<<a.frontShop->droidWaypoints[i]<<" position="<<p.position.x<<','<<p.position.y<<" heading="<<p.heading<<'\n';
            }
            require(!a.frontShop->hasDepartingDroids(),"Purchased droids failed to finish departure route");
            for(unsigned i=0;i<3;++i)require(a.frontShop->droidStates[i]==0&&length(a.frontShop->actors[i+1].profile.position-departureRoute[2])<=10,"Droid vanished before final waypoint");
            std::cout<<"PASS three purchased droids complete original departure route while shop closed in "<<departureFrames<<" frames\n";
            a.shopPage=true;p=a.careerSave->profile(0);a.selected=2;a.changeCareer(1,true);
            require(!a.frontShopDroids&&!a.pendingCareerSave,"Fifth droid offered");
            a.maybeLoadFrontend(0);a.placeFront=false; // Simulate valid tracked-head placement after shop re-entry.
            settleInspection(false);
            a.updatePanel();
            std::cout<<"PASS real droid entry, stale-pointer guard, original camera/poses, cancellation, funds/ownership limits and three async purchases; physical anchor unchanged\n";
            for(unsigned owned=1;owned<=4;++owned){p.pitDroids=owned;a.careerSave->setProfile(p);require(a.shopDroidsForSale()==4-owned,"Sold droid remains visible");}
            a.shopOffer=0;a.maybeLoadFrontend(.21f);a.maybeLoadFrontend(0);a.selected=1;a.changeCareer(1,true);
            settleInspection(true);a.frontShop->setWattoState(0x1d);a.changeCareer(1,true);
            if(!a.pendingCareerSave)std::cerr<<"Part purchase state: selected="<<a.selected<<" detail="<<a.frontShopDetails<<" droids="<<a.frontShopDroids<<" moving="<<a.frontShop->layout.moving<<" returning="<<a.frontShop->layout.returning<<" message="<<a.careerMessage<<'\n';
            require(bool(a.pendingCareerSave),"Inspected purchase did not start saving");
            require(a.frontShop->watto.state==0x23,"Confirmed purchase missed Watto reaction");
            a.maybeLoadFrontend(.05f);const auto returningPosition=a.frontShop->layout.parts[0].position;
            const auto waitStart=std::chrono::steady_clock::now();
            while(a.careerWrite.valid()) {
                a.pollCareer();require(std::chrono::steady_clock::now()-waitStart<std::chrono::seconds(5),"Purchase save timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            require(!a.pendingCareerSave&&a.careerSave->profile(0).money<p.money,"Inspected purchase did not commit");
            a.maybeLoadFrontend(0);
            require(a.frontShop->layout.returning&&length(a.frontShop->layout.parts[0].position-returningPosition)<.0001f,"Saved trade reset the return animation");
            a.maybeLoadFrontend(.15f);require(!a.frontShop->layout.returning,"Saved trade did not finish returning");
            settleInspection(false);
            std::cout<<"PASS inspection purchase commits and replaces traded model without resetting return motion\n";
            std::cout<<"PASS Watto idle loop, settled sale-droid clips, original placement and owned-droid visibility\n";
            a.careerSelection.slot=1;a.maybeLoadFrontend(0);
            require(!a.frontShop->hasDepartingDroids(),"Profile switch retained another profile's droid route");
            for(unsigned i=0;i<4;++i)require(a.frontShop->droidStates[i]==5&&length(a.frontShop->actors[i+1].profile.position-actors[i+1].position)<.0001f,"Profile switch retained sold droid placement");
            std::cout<<"PASS failed droid save/retry and sale-droid reset on profile switch\n";
            a.careerSelection.slot=0;a.maybeLoadFrontend(0);
            auto &shop=*a.frontShop;shop.watto.position=shop.watto.target=shop.wattoRoute[1];shop.watto.heading=shop.watto.targetHeading=shop.wattoProfiles[0].heading;
            shop.wattoRandom.state=0x2750250;shop.setWattoState(0x1d);
            std::array<bool,11> seen{};unsigned tick=0;bool returned=false;
            auto captureWatto=[&](const std::string &name) {
                Vec3 low{1e9f,1e9f,1e9f},high{-1e9f,-1e9f,-1e9f};const auto &g=shop.parts[43];
                for(unsigned i=0;i<g.meshes.size();++i)for(const auto &v:g.meshes[i].vertices) {
                    const auto &gpu=a.frontShopParts[43].meshes[i];const auto point=gpu.animationTransform.point(v.referencePart>.5f?gpu.referenceTransform.point(v.p):v.p);
                    low={std::min(low.x,point.x),std::min(low.y,point.y),std::min(low.z,point.z)};
                    high={std::max(high.x,point.x),std::max(high.y,point.y),std::max(high.z,point.z)};
                }
                const auto previous=shop.camera;const auto center=vrToGame((low+high)*.5f);const float distance=std::max(.1f,length(high-low))*150;
                shop.camera={center+Vec3{0,-distance,distance*.1f},center};
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                require(glGetError()==GL_NO_ERROR,"Watto behavior rendering failed");
                std::ofstream out(output+"/shop-watto-"+name+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                shop.camera=previous;
            };
            for(;tick<21600;++tick) {
                a.maybeLoadFrontend(1.f/120);const auto state=shop.watto.state;
                if(state==0x20&&!seen[state-0x1d])captureWatto("seated");
                seen[state-0x1d]=true;
                if(seen[0x21-0x1d]&&state==0x1d&&length(shop.watto.position-shop.wattoRoute[1])<=10)returned=true;
                if(returned&&seen[0x27-0x1d])break;
            }
            for(int state:{0x1d,0x1e,0x1f,0x20,0x21,0x22,0x27})require(seen[state-0x1d],"Missing automatic Watto hover/travel/sit/stand/ambient state");
            require(returned,"Watto did not return to the counter");
            // Both seated trade gestures must resume the seated loop, not jump to hovering.
            shop.watto.position=shop.watto.target=shop.wattoRoute[0];shop.setWattoState(0x20);
            for(bool accepted:{false,true}) {
                shop.setWattoState(0x20);a.shopTradeReaction(accepted);
                require(shop.watto.state==(accepted?0x25:0x26),"Seated trade selected hovering gesture");
                for(int frame=0;frame<60;++frame)a.maybeLoadFrontend(1.f/120);
                captureWatto(accepted?"seated-buy":"seated-cancel");
                for(int frame=0;frame<240&&shop.watto.state!=0x20;++frame)a.maybeLoadFrontend(1.f/120);
                require(shop.watto.state==0x20,"Seated trade failed to resume sitting");
            }
            std::cout<<"PASS automatic Watto hover, travel, sit, stand, return and ambient cycle in "<<tick<<" frames; both seated trade gestures rendered\n";
            // Exercise the actual independent loader and bounded upload for every playable pilot.
            for(unsigned pilot=0;pilot<23;++pilot) {
                auto profile=a.careerSave->profile(0);profile.pilot=uint8_t(pilot);a.careerSave->setProfile(profile);
                a.frontShopPilotReady=false;a.frontShopPilotRevision=a.gameRevision;
                a.frontShopPilotJob=std::async(std::launch::async,[&assets,&exe,pilot]{return loadFrontendShopPilot(assets,exe,pilot);});
                const auto start=std::chrono::steady_clock::now();
                do {a.maybeLoadFrontendShopPilot(0);require(a.frontShopPilotError.empty(),a.frontShopPilotError.c_str());require(std::chrono::steady_clock::now()-start<std::chrono::seconds(15),"Shop pilot load timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(!a.frontShopPilotReady);
                auto &actor=*a.frontShopPilot;
                require(a.frontShopPilotGpu.meshes.size()==actor.model.meshes.size()&&!actor.model.meshes.empty(),"Pilot marked ready before geometry upload completed");
                for(unsigned frame=0;frame<2400&&actor.state.state!=0x11;++frame)a.maybeLoadFrontendShopPilot(1.f/120);
                require(actor.state.state==0x11&&length(actor.state.position-actor.state.target)<=10,"Shop pilot failed to reach counter");
                auto voice=std::make_shared<RaceVoiceAssets>();voice->catalog.sounds[0].resize(23);
                voice->catalog.sounds[0][pilot].resize(19,100+pilot);voice->durationMilliseconds.resize(123,1000);
                a.shopVoices.bind(voice);std::array<int,16> silent;silent.fill(-1);
                a.shopVoices.advance(10,0,true,silent);a.frontMenuSounds={};a.focused=true;
                actor.random.state=0;actor.enter(0x11);
                require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==int(100+pilot),"Idle entry did not reach App pilot sound queue");
                a.frontMenuSounds={};a.focused=false;actor.random.state=0;actor.enter(0x11);
                require(!a.frontMenuSounds.count&&actor.random.state==0,"Unfocused pilot idle queued audio or consumed speech RNG");
                a.shopVoices.bind(nullptr);
                for(bool accepted:{false,true}) {
                    a.shopTradeReaction(accepted);require(actor.state.state==(accepted?0x19:0x1a),"Shop pilot trade did not trigger");
                    for(unsigned frame=0;frame<60;++frame)a.maybeLoadFrontendShopPilot(1.f/120);
                    if(pilot==0||pilot==14||pilot==19) {
                        const auto saved=shop.camera;Vec3 low{1e9f,1e9f,1e9f},high{-1e9f,-1e9f,-1e9f};
                        for(unsigned i=0;i<actor.model.meshes.size();++i)for(const auto &v:actor.model.meshes[i].vertices) {
                            const auto &gpu=a.frontShopPilotGpu.meshes[i];const auto point=gpu.animationTransform.point(v.referencePart>.5f?gpu.referenceTransform.point(v.p):v.p);
                            low={std::min(low.x,point.x),std::min(low.y,point.y),std::min(low.z,point.z)};high={std::max(high.x,point.x),std::max(high.y,point.y),std::max(high.z,point.z)};
                        }
                        const auto center=vrToGame((low+high)*.5f);const float distance=std::max(.1f,length(high-low))*150;
                        shop.camera={center+Vec3{0,-distance,distance*.1f},center};
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                        std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                        auto meshes=std::move(a.frontShopPilotGpu.meshes);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                        std::vector<unsigned char> hidden(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,hidden.data());a.frontShopPilotGpu.meshes=std::move(meshes);
                        unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=hidden[i];
                        std::cout<<"Shop pilot="<<pilot<<" accepted="<<accepted<<" changed="<<changed<<" bounds center="<<center.x<<','<<center.y<<','<<center.z<<" distance="<<distance<<'\n';
                        std::ofstream out(output+"/shop-pilot-"+std::to_string(pilot)+"-"+std::to_string(accepted)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);out.close();shop.camera=saved;
                        require(changed>100,"Shop pilot missing from rendered scene");
                    }
                    for(unsigned frame=0;frame<600&&actor.state.state!=0x11;++frame)a.maybeLoadFrontendShopPilot(1.f/120);
                    require(actor.state.state==0x11,"Shop pilot trade did not return to idle");
                }
            }
            std::cout<<"PASS 23 shop pilots: async loading, walk to counter, buy/cancel and return to idle; six rendered reactions\n";
            // Same actual App renderer/controller, now using the separate junkyard
            // room, original randomized location order and inspection/purchase flow.
            a.frontShopDetails=false;a.frontShopDroids=false;a.junkyardPage=true;a.placeFront=false;
            auto yardProfile=a.careerSave->profile(0);yardProfile.money=100000;a.careerSave->setProfile(yardProfile);
            OriginalRandom yardRandom;yardRandom.state=4001;
            a.careerShop=CareerShop::junkyard(yardProfile,a.careerCatalog,yardRandom);
            a.shopOffer=a.careerShop->firstLocationOffer();const auto firstOffer=a.shopOffer;
            a.maybeLoadFrontend(0);
            std::ifstream entries(assets+"/junkyard-entry-oracle.txt");unsigned cameraIndex,entrySlot,state,entryCount=0;entries>>cameraIndex;
            require(cameraIndex==shop.junkyardCamera.camera,"Junkyard starts at different original camera");
            while(entries>>entrySlot>>state) {
                Vec3 position,target;float heading,aim;entries>>position.x>>position.y>>position.z>>target.x>>target.y>>target.z>>heading>>aim;
                const auto &pilot=a.frontShopPilot->state;
                const auto actualPosition=entrySlot==28?pilot.position:shop.watto.position;
                const auto actualTarget=entrySlot==28?pilot.target:shop.watto.target;
                const float actualHeading=entrySlot==28?pilot.heading:shop.watto.heading,actualAim=entrySlot==28?pilot.targetHeading:shop.watto.targetHeading;
                require(length(actualPosition-position)<.001f&&length(actualTarget-target)<.001f&&std::abs(actualHeading-heading)<.001f&&std::abs(actualAim-aim)<.001f,"Junkyard pilot/Watto entry differs from original");
                require(state==unsigned(entrySlot==28?pilot.state:shop.watto.state),"Junkyard entry uses wrong actor state");++entryCount;
            }
            require(entryCount==2,"Missing original junkyard actor entries");
            const auto yardAnchor=a.panelPose;std::array<bool,7> visited{};
            auto settleYard=[&] {
                for(unsigned frame=0;frame<1200;++frame) {
                    a.maybeLoadFrontend(1.f/120);
                    checkInspectionStage();
                    if(!shop.layout.moving&&!shop.junkyardCamera.moving&&!shop.inspectionBusy()&&
                        (a.frontShopDetails?shop.inspectionReady():!shop.inspectionPhase))return;
                }
                throw std::runtime_error("Junkyard transition did not settle");
            };
            auto captureYard=[&](const std::string &name,bool visibility) {
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                if(visibility) {
                    auto &gpu=a.frontShopParts.at(a.careerShop->offers()[a.shopOffer].item+1);auto meshes=std::move(gpu.meshes);
                    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawFrontendShop(projection({-.65f,.65f,.65f,-.65f},500),a.frontTrackingOrigin);
                    std::vector<unsigned char> hidden(pixels.size());glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,hidden.data());gpu.meshes=std::move(meshes);
                    unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=hidden[i];
                    std::cout<<"Junkyard offer="<<a.shopOffer<<" changed="<<changed<<'\n';require(changed>20,"Junkyard selected part not visible");
                }
                std::ofstream out(output+"/junkyard-"+name+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            };
            for(unsigned i=0;i<7;++i) {
                settleYard();require(shop.junkyard&&shop.layout.junkyard&&a.frontShopPilot->junkyard,"Junkyard scene/actor mode missing");
                require(!visited[a.shopOffer],"Repeated junkyard offer before completing circuit");visited[a.shopOffer]=true;
                captureYard("browse-"+std::to_string(i),true);
                a.selected=1;a.changeCareer(1,true);require(a.frontShopDetails&&!a.pendingCareerSave,"Junkyard inspect purchased immediately");
                settleYard();captureYard("detail-"+std::to_string(i),true);
                a.backMenu();require(!a.frontShopDetails&&a.shopPage,"Junkyard detail back left shop");settleYard();
                a.selected=0;a.changeCareer(1,false);
            }
            require(a.shopOffer==firstOffer&&std::equal(std::begin(a.panelPose.m),std::end(a.panelPose.m),std::begin(yardAnchor.m)),"Junkyard navigation failed wrap or moved panel");settleYard();
            const auto offered=a.careerShop->offers()[a.shopOffer];const auto category=a.careerShop->item(a.shopOffer).category;
            a.selected=1;a.changeCareer(1,true);settleYard();a.changeCareer(1,true);
            require(bool(a.pendingCareerSave),"Inspected junkyard purchase did not start save");
            const auto saveStart=std::chrono::steady_clock::now();
            while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()-saveStart<std::chrono::seconds(5),"Junkyard save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(!a.pendingCareerSave&&a.careerSave->profile(0).health[category]==offered.health,"Junkyard purchase lost worn condition");
            settleYard();a.selected=2;a.changeCareer(1,true);settleYard();
            require(!a.junkyardPage&&!shop.junkyard&&!shop.layout.junkyard&&!a.frontShopPilot->junkyard,"Returning from junkyard retained yard scene");
            for(unsigned phase=1;phase<7;++phase)require(inspectionStages[phase],"Missing inspection choreography stage");
            a.selected=1;a.changeCareer(1,true);a.maybeLoadFrontend(.05f);
            require(shop.inspectionBusy(),"Missing camera move for interrupted re-entry check");
            a.selected=3;a.changeCareer(1,true);a.maybeLoadFrontend(0);
            a.selected=8;a.changeCareer(1,true);a.openUpgradeShop();a.frontUpgradeSlot.reset();a.maybeLoadFrontend(0);a.placeFront=false;
            require(shop.inspectionPhase==6&&!shop.layout.details&&!a.frontShopDetails,"Reopening shop retained interrupted inspection");settleInspection(false);
            std::cout<<"PASS original junkyard room, seven occupied locations, inspection/return, worn trade/save, stable panel and return to parts shop\n";
        }
        {
            // Input dispatcher owns presentation transitions; raw menu methods above
            // still exercise actions independently of timing and XR input delivery.
            const auto panel=a.panelPose,origin=a.frontTrackingOrigin;
            require(a.shopFrontendOpen(),"Missing shop for scene transition integration");
            a.frontShopDetails=false;a.frontShopDroids=false;a.selected=3;
            a.renderedPanelContext=a.panelContext();
            a.frontMenuSounds={};
            a.dispatchMenuAction();
            require(a.menuFade.busy()&&a.shopPage&&a.pendingMenuAction,"Scene changed before fading to black");
            require(a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==77,"Exit sound was delayed until black");
            a.dispatchMenuAction();a.dispatchMenuAction(1,true,true);a.moveMenuSelection(1);
            require(a.selected==3&&!a.selectPointerOption(0),"Transition accepted repeated input");
            a.advanceMenuFade(.1f);
            require(a.shopPage&&a.menuFade.brightness()>0&&a.menuFade.brightness()<1,"Missing outgoing fade");
            auto fadePixels=[&](float brightness) {
                glUniform1f(a.brightnessLocation,brightness);glClearColor(0,0,0,1);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                const auto proj=projection({-1.f,1.f,1.f,-1.f},500);
                a.drawFrontendShop(proj,a.frontTrackingOrigin);a.drawMenuPanel(proj*inverseRigid(a.frontTrackingOrigin));
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
            };
            auto total=[](const auto &pixels){uint64_t sum=0;for(unsigned i=0;i<pixels.size();++i)if(i%4!=3)sum+=pixels[i];return sum;};
            const auto full=fadePixels(1),partial=fadePixels(a.menuFade.brightness()),black=fadePixels(0);
            require(total(full)>1000&&total(black)==0&&total(partial)>total(full)*.5&&total(partial)<total(full)*.8,
                "Scene/panel fade did not cover the complete composed view");
            glUniform1f(a.brightnessLocation,1);
            std::ofstream capture(output+"/shop-fade-partial.ppm",std::ios::binary);capture<<"P6\n768 768\n255\n";
            for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)capture.write((char*)&partial[(y*768+x)*4],3);
            for(unsigned frame=0;frame<120&&a.pendingMenuAction;++frame)a.advanceMenuFade(1.f/120);
            require(!a.shopPage&&a.careerPage&&!a.pendingMenuAction&&a.menuFade.brightness()==0,"Shop exit did not commit exactly at black");
            require(a.frontMenuSounds.count==1,"Commit duplicated exit sound");
            for(unsigned frame=0;frame<12;++frame)a.advanceMenuFade(1.f/120);
            require(a.menuFade.phase==FrontendSceneFade::Phase::Loading,"Stale panel was revealed");
            a.reloadTrack=false;a.stagingTrack=false;a.renderedPanelContext=a.panelContext();
            for(unsigned frame=0;frame<120&&a.menuFade.busy();++frame){a.maybeLoadFrontend(1.f/120);a.placeFront=false;a.updatePanel();a.advanceMenuFade(1.f/120);}
            require(!a.menuFade.busy()&&!a.menuFade.timedOut,"Ready career page remained black");
            a.selected=9;a.dispatchMenuAction();
            for(unsigned frame=0;frame<120&&a.pendingMenuAction;++frame)a.advanceMenuFade(1.f/120);
            require(a.shopPage&&a.junkyardPage&&a.menuFade.brightness()==0,"Junkyard entry not deferred to black");
            a.maybeLoadFrontend(0);a.placeFront=false;a.updatePanel();
            const auto ready=a.frontShopPilotReady;a.frontShopPilotReady=false;
            require(!a.menuDestinationReady(),"Junkyard exposed missing pilot asset");
            a.frontShopPilotError="test load failure";
            require(a.menuDestinationReady(),"Error menu cannot be revealed");a.frontShopPilotError.clear();
            a.frontShopPilotReady=ready;
            for(unsigned frame=0;frame<240&&a.menuFade.busy();++frame){a.maybeLoadFrontend(1.f/120);a.updatePanel();a.advanceMenuFade(1.f/120);}
            require(!a.menuFade.busy()&&!a.menuFade.timedOut&&a.shopPage,"Loaded junkyard not revealed");
            require(std::equal(std::begin(panel.m),std::end(panel.m),std::begin(a.panelPose.m))&&
                    std::equal(std::begin(origin.m),std::end(origin.m),std::begin(a.frontTrackingOrigin.m)),"Fade changed physical view/panel origin");
            // Routing includes both browsers, confirmation/cancel, and excludes in-scene details.
            App route(&host);route.loaded=true;route.menu=true;
            for(int action:{10,21}){route.selected=action;require(route.changesScene({}),"Browser entry omitted from fade routing");}
            route.menuPage=5;route.selected=35;
            require(!route.changesScene({}),"Course detail incorrectly changes scene");route.frontDetails=true;
            require(route.changesScene({})&&!route.changesScene({1,true,true}),"Course confirmation/detail-back fade routing differs");
            route.frontDetails=false;route.selected=37;require(route.changesScene({})&&route.changesScene({1,true,true}),"Browser cancel omitted from fades");
            route.menuPage=6;route.selected=39;require(route.changesScene({}),"Pilot confirmation omitted from fades");
            route.pendingCareerSave.emplace();require(!route.changesScene({}),"Blocked pilot confirmation starts fade");
            route.pendingCareerSave.reset();route.menuPage=0;route.selected=21;route.dispatchMenuAction();
            route.menuPage=1; // An external state change invalidates the queued button.
            for(unsigned frame=0;frame<120&&route.pendingMenuAction;++frame)route.advanceMenuFade(1.f/120);
            require(route.menuPage==1&&!route.pendingMenuAction,"Stale queued action affected a different menu");
            std::cout<<"PASS actual input-dispatch fade, black-only navigation, duplicate/stale-pointer gates, destination/error readiness and stable VR origins\n";
        }
        {
            a.shopPage=false;a.careerPage=true;a.menuPage=0;a.careerActive=false;a.reloadTrack=false;a.loadAttempted=true;
            a.careerSelection={0,0,0,0};a.careerPilot=22;
            auto p=a.careerSave->profile(0);p.pilot=22;p.pilots=(1u<<0)|(1u<<22);p.tracks={127,127,127};p.completed=15;p.levels.fill(3);a.careerSave->setProfile(p);
            const auto saved=a.careerSave->encode();const auto anchor=a.panelPose;
            a.maybeLoadFrontend(0);a.placeFront=false;a.maybeLoadFrontend(1.f/120);a.updatePanel();
            require(a.panelHitRegions.size()==22,"Career hub lost pointer rows");
            for(unsigned row=0;row<11;++row) {
                require(a.panelHitRegions[row*2]>=0&&a.panelHitRegions[row*2+1]<1024&&
                    (!row||a.panelHitRegions[row*2]>=a.panelHitRegions[row*2-1]),"Career hit rows overlap or leave the panel");
                require(a.selectPointerOption(int(row))&&a.selected==int(row),"Career pointer selected wrong action");
            }
            a.selected=0;a.updatePanel();
            require(a.careerHubOpen()&&a.sceneMenuOpen()&&a.frontScene->hub&&!a.frontScene->projector.input.primary&&
                !a.frontScene->projector.input.secondary&&a.frontScene->transition==0,"Career hub retained planet/racer hologram");
            const auto main=setupFrontendScreen(FrontendScreen::Main,FrontendScreen::Track);
            require(a.frontScene->camera.camera==main.camera&&length(a.frontScene->camera.current.eye-a.frontScene->cameras[main.camera].eye)<.0001f,
                "Career hub does not use original main-menu camera");
            for(unsigned eye=0;eye<2;++eye) {
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                const auto proj=projection({-1.f,1.f,1.f,-1.f},500);a.drawFrontend(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                require(a.panelMesh.translucent,"Career menu obscures its original room with an opaque panel");
                std::vector<unsigned char> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                std::ofstream out(output+"/career-hub-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
            }
            const int activeCourse=a.trackIndex,activePilot=a.settings.pilot;
            for(unsigned droids:{1u,4u}) {
                const auto actions=frontendHubActions(true,1,droids);
                const auto panel=renderFrontendHub(a.frontScene->fonts,a.frontScene->hubLabels,actions,0);
                require(panel.hitRects.size()==actions.size(),"Original hub pointer count differs");
                for(unsigned row=0;row<panel.hitRects.size();++row) {
                    const auto &r=panel.hitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                    require(frontendHubPointerOption(hit,panel.hitRects)==int(row),"Original hub pointer selects wrong row");
                }
                require(frontendHubPointerOption({0,.5f,0},panel.hitRects)==-1,"Original hub title activates a row");
                const auto base=uploadTexture(panel.base,false),highlight=uploadTexture(panel.highlight,false);
                for(unsigned eye=0;eye<2;++eye) {
                    std::vector<uint8_t> previous;
                    for(unsigned pulse=0;pulse<2;++pulse) {
                        const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                        const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        a.drawFrontend(proj,tracked);a.drawOriginalHubPanel(base,highlight,pulse?.75f:.25f,proj*inverseRigid(tracked));
                        std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                        if(!previous.empty()){unsigned changed=0;for(unsigned i=0;i<pixels.size();++i)changed+=previous[i]!=pixels[i];require(changed>100,"Original hub selection pulse invisible");}
                        previous=pixels;
                        std::ofstream out(output+"/career-original-hub-"+std::to_string(droids)+"-"+std::to_string(eye)+"-"+std::to_string(pulse)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                        for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                    }
                }
                glDeleteTextures(1,&base);glDeleteTextures(1,&highlight);
            }
            std::cout<<"PASS original main-menu typography/pointer rectangles and GPU selection pulse in stereo\n";
            unsigned courses=0;
            for(unsigned circuit=0;circuit<4;++circuit) {
                a.careerSelection.circuit=circuit;a.careerSelection.track=0;a.selected=3;
                a.changeCareer(1,true);require(a.frontendOpen()&&a.frontCareerSelection&&!a.careerPage,"Career course preview did not open");
                for(unsigned item=0;item<a.careerRules.counts[circuit];++item) {
                    require(a.recordCourse(a.frontCourse)==a.careerRules.trackIds.at(circuit*7+item),"Career preview chose wrong retail course");
                    require(a.careerSelection.track==0&&a.trackIndex==activeCourse&&!a.reloadTrack,"Browsing committed career course early");
                    a.selected=35;a.change(1,false);++courses;
                }
                require(a.frontCareerSelection->track==0,"Career preview did not wrap circuit");
                a.change(-1,false);const auto chosen=a.frontCareerSelection->track;a.selected=35;a.change(1);a.change(1);
                require(a.careerPage&&!a.frontCareerSelection&&a.selected==3&&a.careerSelection.track==chosen&&!a.reloadTrack,"Career course confirmation altered live race or lost return destination");
            }
            require(courses==25,"Career previews do not cover all tournament courses");
            a.careerSelection={0,0,0,0};p.tracks={1,1,1};p.completed=0;a.careerSave->setProfile(p);
            a.selected=3;a.changeCareer(1,true);a.change(1,false);a.selected=35;a.change(1);a.change(1);
            require(a.frontendOpen()&&a.frontDetails&&a.careerSelection.track==0&&a.panelText().find("COURSE LOCKED")!=std::string::npos,
                "Locked career course could be selected through 3D preview");
            require(!a.changesScene({}),"Locked course confirmation fades to a blocked action");
            a.backMenu();a.backMenu();require(a.careerPage&&a.careerSelection.track==0,"Cancel did not retain career course");
            a.selected=4;a.changeCareer(1,true);require(a.frontPilot==22&&a.frontCareerSelection,"Career pilot entry chose standalone racer");
            a.change(1,false);require(a.frontPilot==0&&a.careerPilot==22,"Career racer browse ignored unlocks or committed early");
            a.change(-1,false);require(a.frontPilot==22,"Career racer wrap is asymmetric");
            a.frontRacerJob=std::async(std::launch::async,[&]{return loadFrontendRacer(assets,exe,22);});
            const auto start=std::chrono::steady_clock::now();
            do {
                a.maybeLoadFrontendRacer(1.f/120);require(std::chrono::steady_clock::now()-start<std::chrono::seconds(30),"Career racer load timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(a.frontRacerJob.valid()||!a.frontRacerReady||a.frontRacer->pilot!=22);
            a.updatePanel();
            const auto expected=renderFrontendStats(a.frontScene->fonts,a.frontScene->statSprites,frontendStatBars(upgradedPodStats(readPodStats(exe,22),p)));
            GLuint statsFbo=0;glGenFramebuffers(1,&statsFbo);glBindFramebuffer(GL_FRAMEBUFFER,statsFbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,a.frontendStatsTexture,0);
            require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Career statistics texture not readable");
            std::vector<unsigned char> actual(1024*1024*4);glReadPixels(0,0,1024,1024,GL_RGBA,GL_UNSIGNED_BYTE,actual.data());
            require(actual==expected.rgba,"Career racer card omitted fitted upgrades/condition");glBindFramebuffer(GL_FRAMEBUFFER,fbo);glDeleteFramebuffers(1,&statsFbo);
            const auto beforeInspect=a.careerSave->encode();
            require(a.mainMenuActions()==std::vector<int>({70,71,39,37})&&
                std::find(a.mainMenuActions().begin(),a.mainMenuActions().end(),40)==a.mainMenuActions().end(),
                "Career racer browser retained the added Inspect Vehicle action");
            a.careerSelection.slot=0;a.selected=70;
            require(a.careerSave->encode()==beforeInspect&&!a.pendingCareerSave,"Racer browsing mutated save");
            a.change(1,false);a.selected=39;a.change(1);
            require(a.careerPage&&a.careerPilot==0&&a.settings.pilot==activePilot&&!a.reloadTrack&&a.pendingCareerSave,"Career pilot confirm did not stage its profile save");
            const auto choiceSaveStart=std::chrono::steady_clock::now();
            while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()-choiceSaveStart<std::chrono::seconds(10),"Racer choice save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(!a.pendingCareerSave&&!a.pendingRacerChoiceSlot&&a.careerSave->profile(0).pilot==0&&readCareerSave(output+"/career.dat").profile(0).pilot==0,
                "Confirmed racer did not persist before garage/race entry");
            a.selected=4;a.changeCareer(1,true);a.change(1,false);a.backMenu();require(a.careerPilot==0&&a.selected==4,"Racer cancel committed selection");
            const auto committedChoice=Bytes::read(output+"/career.dat").data;
            require(mkdir((output+"/career.dat.tmp").c_str(),0700)==0,"Cannot prepare racer-choice failed-write check");
            a.selected=4;a.changeCareer(1,true);a.change(1,false);a.selected=39;a.change(1);
            const auto retryPilot=a.careerPilot;
            auto awaitChoice=[&]{const auto start=std::chrono::steady_clock::now();while(a.careerWrite.valid()){
                a.pollCareer();require(std::chrono::steady_clock::now()-start<std::chrono::seconds(10),"Racer choice retry timed out");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
            awaitChoice();
            require(a.pendingCareerSave&&a.pendingRacerChoiceSlot==0&&a.careerSave->profile(0).pilot==0&&
                Bytes::read(output+"/career.dat").data==committedChoice,"Failed racer choice changed committed profile");
            a.selected=1;a.changeCareer(1,true);require(a.careerSelection.slot==0,"Pending racer choice allowed profile change");
            require(rmdir((output+"/career.dat.tmp").c_str())==0,"Cannot remove racer-choice test obstacle");
            a.selected=6;a.changeCareer(1,true);awaitChoice();
            require(!a.pendingCareerSave&&!a.pendingRacerChoiceSlot&&a.careerSave->profile(0).pilot==retryPilot&&
                readCareerSave(output+"/career.dat").profile(0).pilot==retryPilot,"Racer-choice retry lost selection");
            a.selected=3;a.changeCareer(1,true);a.careerSelection.slot=1;a.selected=35;a.change(1);
            require(!a.frontDetails&&a.panelText().find("Selection changed")!=std::string::npos,"Stale profile preview accepted an action");a.backMenu();a.careerSelection.slot=0;
            a.careerSave->setProfile(CareerSave::decode(saved).profile(0));
            require(a.careerSave->encode()==saved&&std::equal(std::begin(anchor.m),std::end(anchor.m),std::begin(a.panelPose.m)),"Career previews mutated save or moved panel");
            a.frontMenuSounds={};a.selected=7;a.dispatchMenuAction();
            require(a.pendingMenuAction&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==77,"Career exit omitted original back sound/fade");
            std::cout<<"PASS original cantina hub camera/projector flags, 25 career course mappings, locked-course gate, unlocked racer wrap, upgraded statistics, confirm/cancel/stale-profile isolation\n";
        }
        {
            a.menuFade={};a.pendingMenuAction.reset();a.frontCareerSelection.reset();a.frontUpgradeSlot.reset();
            a.menu=true;a.careerPage=true;a.shopPage=a.recordsPage=a.namePage=a.raceResults=false;a.menuPage=0;
            a.careerSelection={0,0,0,0};a.careerActive=false;a.pendingCareerSave.reset();
            auto p=a.careerSave->profile(0);p.pilot=0;p.levels.fill(0);p.health.fill(255);p.money=100000;p.pitDroids=1;
            a.careerSave->setProfile(p);writeCareerSave(output+"/career.dat",*a.careerSave);
            const auto anchor=a.panelPose;const int racePilot=a.settings.pilot,raceCourse=a.trackIndex;
            a.selected=8;require(a.changesScene({}),"Upgrade entry omitted scene fade");a.changeCareer(1,true);
            require(a.upgradesOpen()&&a.frontUpgradeSlot==0&&!a.shopPage,"Career did not open garage upgrade grid");
            a.updatePanel();require(a.panelHitRegions.size()==4,"Upgrade loading page lost back action");
            const Vec3 loadingBack{0,(.5f-(a.panelHitRegions[2]+a.panelHitRegions[3])*.5f/1024)*1.7f,0};
            require(a.pointerOption(loadingBack)==9&&a.selectPointerOption(9),"Upgrade loading page back pointer inactive");a.selected=43;
            auto load=[&] {
                if(!a.frontGarage||a.frontGarage->racer.pilot!=unsigned(a.frontPilot)) {
                    a.frontGarageRevision=a.gameRevision;a.frontGarageReady=false;
                    const unsigned pilot=unsigned(a.frontPilot);
                    a.frontGarageJob=std::async(std::launch::async,[&,pilot,droids=a.garageDroidCount()]{return loadFrontendGarage(assets,exe,pilot,droids);});
                }
                const auto profile=a.careerSave->profile(*a.frontUpgradeSlot);a.frontUpgradeKey=a.upgradeAssetKey();a.frontUpgradesReady=false;
                a.frontUpgradesJob=std::async(std::launch::async,[&,profile]{return loadFrontendGarageUpgrades(assets,exe,profile);});
                const auto started=std::chrono::steady_clock::now();unsigned polls=0;
                do {
                    a.maybeLoadFrontend(1.f/120);a.placeFront=false;++polls;
                    require(a.frontUpgradeError.empty(),a.frontUpgradeError.c_str());require(a.frontGarageError.empty(),a.frontGarageError.c_str());
                    require(std::chrono::steady_clock::now()-started<std::chrono::seconds(30),"Upgrade async staging timed out");
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }while(!a.upgradeReady()||!a.frontGarageReady||a.frontUpgradesJob.valid());
                require(a.frontUpgradeUpload==8&&polls>1,"Upgrade models did not use complete bounded staging");
                for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
                a.updatePanel();
                if(!a.menuDestinationReady())std::cerr<<"Upgrade readiness context="<<a.renderedPanelContext<<'/'<<a.panelContext()
                    <<" front="<<a.frontReady<<" placed="<<!a.placeFront<<" garage="<<a.frontGarageReady<<" pilot="<<a.frontGarage->racer.pilot<<'/'<<a.frontPilot
                    <<" revision="<<a.frontRevision<<'/'<<a.frontGarageRevision<<'/'<<a.gameRevision<<" upgrade="<<a.upgradeReady()<<'\n';
                require(a.menuDestinationReady(),"Loaded upgrade page cannot reveal");
            };
            load();const auto unchanged=a.careerSave->encode();
            require(upgradePointerOption({-.8f,.6f,0})==-1,"Upgrade title activates an item");
            for(unsigned i=0;i<8;++i) {
                const float x=230.f+40*(i%2),y=35.f+35*(i/2);
                const Vec3 hit{(x/320-.5f)*1.7f,(.5f-y/240)*1.275f,0};
                const bool changed=a.selected!=43||a.frontUpgradeSelected!=i;a.frontMenuSounds={};
                require(upgradePointerOption(hit)==int(i)&&a.selectPointerOption(int(i)),"Upgrade grid pointer mapping differs");
                require(a.frontMenuSounds.count==unsigned(changed)&&(!changed||a.frontMenuSounds.sounds[0].sound==88),"Upgrade focus sound missing or duplicated");
                a.frontMenuSounds={};require(a.selectPointerOption(int(i))&&!a.frontMenuSounds.count,"Stationary upgrade pointer repeated sound");
                require(a.frontUpgradeSelected==i&&a.frontGarage->camera.camera==(i==7?26:31+i%4),"Upgrade selection lost original category camera");
                a.updatePanel();
            }
            a.frontMenuSounds={};require(a.selectPointerOption(9)&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Upgrade Back focus omitted sound");
            a.frontMenuSounds={};require(a.selectPointerOption(7)&&a.frontMenuSounds.count==1&&a.frontMenuSounds.sounds[0].sound==88,"Upgrade return to unchanged category omitted sound");
            a.frontMenuSounds={};require(!a.selectPointerOption(10)&&!a.frontMenuSounds.count,"Invalid upgrade pointer emitted sound");
            a.frontUpgradeSelected=0;a.navigateUpgrades(0,0);a.moveMenuSelection(1);require(a.frontUpgradeSelected==2,"Upgrade stick vertical moves by wrong row");
            a.change(1,false);require(a.frontUpgradeSelected==3,"Upgrade stick horizontal moves by wrong column");
            require(a.careerSave->encode()==unchanged&&a.settings.pilot==racePilot&&a.trackIndex==raceCourse,"Upgrade browsing changed race/save");
            for(unsigned chosen:{0u,7u})for(unsigned eye=0;eye<2;++eye) {
                a.selectPointerOption(int(chosen));a.updatePanel();for(unsigned frame=0;frame<120;++frame)a.maybeLoadFrontend(1.f/120);
                const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                auto render=[&] {
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawFrontend(proj,tracked);a.drawMenuPanel(proj*inverseRigid(tracked));
                    std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                };
                const auto pixels=render();std::vector<GLsizei> counts;
                for(auto &part:a.frontUpgradeParts)for(auto &mesh:part.meshes){counts.push_back(mesh.count);mesh.count=0;}
                const auto without=render();unsigned index=0,changed=0;
                for(auto &part:a.frontUpgradeParts)for(auto &mesh:part.meshes)mesh.count=counts[index++];
                for(unsigned i=0;i<pixels.size();++i)changed+=pixels[i]!=without[i];
                require(changed>100,"Live upgrade panel lost 3D models");
                std::ofstream out(output+"/garage-upgrade-live-"+std::to_string(chosen)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                require(glGetError()==GL_NO_ERROR,"Upgrade composition GLES error");
            }
            a.selectPointerOption(7);a.change(1);require(a.shopFrontendOpen()&&a.frontShopDroids,"Droid grid entry opened parts instead");
            a.selected=3;a.changeCareer(1,true);a.maybeLoadFrontend(1.f/120);a.placeFront=false;a.updatePanel();
            require(a.upgradesOpen()&&a.frontUpgradeSelected==7,"Droid shop return lost upgrade grid");
            a.selectPointerOption(4);a.change(1);require(a.shopFrontendOpen()&&a.careerShop->item(a.shopOffer).category==4,"Upgrade did not open matching shop category");
            a.selected=3;a.changeCareer(1,true);require(a.upgradesOpen()&&a.frontUpgradeSelected==4,"Shop return lost upgrade category");
            load();a.selectPointerOption(0);a.change(1);
            if(!a.frontShopPilot||a.frontShopPilot->pilot!=0) {
                a.frontShopPilotRevision=a.gameRevision;
                a.frontShopPilotJob=std::async(std::launch::async,[&]{return loadFrontendShopPilot(assets,exe,0);});
            }
            for(unsigned tick=0;tick<800;++tick){a.maybeLoadFrontend(1.f/120);a.placeFront=false;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            a.selected=1;a.changeCareer(1,true);
            for(unsigned tick=0;tick<800;++tick)a.maybeLoadFrontend(1.f/120);
            require(a.frontShopDetails&&a.frontShop->inspectionReady(),"Upgrade shop inspection unavailable");
            a.changeCareer(1,true);
            const auto saveStart=std::chrono::steady_clock::now();
            while(a.careerWrite.valid()){a.pollCareer();require(std::chrono::steady_clock::now()-saveStart<std::chrono::seconds(10),"Upgrade purchase save timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(!a.pendingCareerSave&&readCareerSave(output+"/career.dat").profile(0).levels[0]==1,"Upgrade purchase did not persist");
            a.selected=3;a.changeCareer(1,true);require(a.upgradesOpen()&&!a.upgradeReady(),"Return reused old fitted part models");
            load();require(a.frontUpgrades->levels[0]==1,"Saved upgrade did not replace fitted display");
            a.careerSelection.slot=1;a.selected=43;a.change(1);
            require(a.upgradesOpen()&&!a.upgradeReady()&&!a.shopPage,"Stale profile could enter upgrade shop");
            a.backMenu();require(a.careerHubOpen()&&!a.frontUpgradeSlot,"Stale upgrade back did not restore hub");
            require(std::equal(std::begin(anchor.m),std::end(anchor.m),std::begin(a.panelPose.m)),"Upgrade selection or shop return moved physical menu");
            std::cout<<"PASS live upgrade async uploads, eight grid pointers/cameras, stereo models/artwork, category shop route, persisted purchase/refreshed models and stale-profile/anchor isolation\n";
        }
        {
            a.menuFade={};a.pendingMenuAction.reset();a.leaveOriginalHubToSetup();
            a.careerPage=false;a.menuPage=0;a.menu=true;a.careerActive=false;a.careerSelection={0,0,0,0};
            // Exercise returning-player hub routes here; first confirmation and
            // its intro are covered separately by vehicleIntroFlow below.
            a.confirmedCareerProfile=0;a.confirmedCareerAssets=a.gameRevision;
            std::array<std::array<int,2>,14> courseRoutes;for(auto &row:courseRoutes)row.fill(-1);
            std::ifstream routeFile(assets+"/course-menu-routes-oracle.txt");int page,cancel,course,mode,target;unsigned routeCases=0;
            while(routeFile>>page>>cancel>>course>>mode>>target) {
                require(page>=0&&page<14&&cancel>=0&&cancel<2&&course>=0&&course<25&&mode>=0&&mode<2,"Invalid owned course-route fixture");
                auto &slot=courseRoutes[page][cancel];require(slot<0||slot==target,"Course route unexpectedly depends on course/mode");slot=target;++routeCases;
            }
            require(routeCases==250,"Missing owned course-menu route coverage");
            auto screen=[&]{return a.originalHubOpen()?3:a.frontendOpen()?a.menuPage==6?9:a.menuPage==5?a.frontDetails?13:12:-1:-1;};
            auto p=a.careerSave->profile(0);p.pilot=0;p.pitDroids=1;p.pilots=(1u<<23)-1;p.tracks={127,127,127};p.completed=15;p.money=100000;
            a.careerSave->setProfile(p);writeCareerSave(output+"/career.dat",*a.careerSave);
            const auto anchor=a.panelPose;const auto origin=a.frontTrackingOrigin;
            auto pump=[&] {
                const auto start=std::chrono::steady_clock::now();
                do {
                    // Supply only the filesystem lookup normally provided by Java;
                    // production workers, staging, renderer and actions run unchanged.
                    if(a.garageSceneOpen()&&!a.frontGarageJob.valid()&&(!a.frontGarage||a.frontGarage->racer.pilot!=unsigned(a.frontPilot))) {
                        const auto pilot=unsigned(a.frontPilot);a.frontGarageRevision=a.gameRevision;
                        a.frontGarageJob=std::async(std::launch::async,[&,pilot,droids=a.garageDroidCount()]{return loadFrontendGarage(assets,exe,pilot,droids);});
                    }
                    if(a.upgradesOpen()&&!a.frontUpgradesJob.valid()&&(!a.frontUpgrades||a.frontUpgradeKey!=a.upgradeAssetKey())) {
                        const auto profile=a.careerSave->profile(a.careerSelection.slot);a.frontUpgradeKey=a.upgradeAssetKey();a.frontUpgradesReady=false;a.frontUpgrades.reset();
                        a.frontUpgradesJob=std::async(std::launch::async,[&,profile]{return loadFrontendGarageUpgrades(assets,exe,profile);});
                    }
                    if(a.frontendOpen()&&a.menuPage==6&&!a.frontRacerJob.valid()&&(!a.frontRacer||a.frontRacer->pilot!=unsigned(a.frontPilot))) {
                        const auto pilot=unsigned(a.frontPilot);a.frontRacerRevision=a.gameRevision;
                        a.frontRacerJob=std::async(std::launch::async,[&,pilot]{return loadFrontendRacer(assets,exe,pilot);});
                    }
                    a.maybeLoadFrontend(1.f/120);a.placeFront=false;
                    if(a.sceneMenuOpen())a.updatePanel();else a.renderedPanelContext=a.panelContext(); // Android utility panel is outside this GLES fixture.
                    a.pollCareer();a.advanceMenuFade(1.f/120);
                    require(a.frontError.empty()&&a.frontShopError.empty()&&a.frontGarageError.empty()&&a.frontUpgradeError.empty(),"Original hub destination failed loading");
                    require(std::chrono::steady_clock::now()-start<std::chrono::seconds(45),"Original hub destination did not become ready");
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }while(a.menuFade.busy()||!a.menuDestinationReady()||a.careerWrite.valid());
                if(a.sceneMenuOpen())a.updatePanel();
                require(std::equal(anchor.m,anchor.m+16,a.panelPose.m)&&std::equal(origin.m,origin.m+16,a.frontTrackingOrigin.m),"Main-menu navigation moved physical VR origins");
            };
            auto choose=[&](FrontendHubAction action,bool fade) {
                require(a.originalHubOpen()&&a.originalHubPanelReady,"Missing interactive original main menu");
                const auto actions=a.hubActions();const int row=int(std::find(actions.begin(),actions.end(),action)-actions.begin());
                require(size_t(row)<actions.size(),"Main menu missing requested action");
                const auto r=a.originalHubHitRects.at(row);const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                const int previous=a.selected;a.frontMenuSounds={};
                require(a.pointerOption(hit)==row&&a.selectPointerOption(row),"Live original main-menu pointer selected wrong action");
                require(a.frontMenuSounds.count==unsigned(previous!=row)&&(!a.frontMenuSounds.count||a.frontMenuSounds.sounds[0].sound==88),"Hub focus sound missing or duplicated");
                a.frontMenuSounds={};require(a.selectPointerOption(row)&&!a.frontMenuSounds.count,"Stationary hub pointer repeated sound");
                require(!a.selectPointerOption(int(actions.size()))&&!a.frontMenuSounds.count,"Invalid hub pointer emitted sound");
                a.frontMenuSounds={};require(a.changesScene({})==fade,"Main-menu room fade differs from original route");
                a.dispatchMenuAction();pump();
                require(a.frontMenuSounds.count>=1&&a.frontMenuSounds.sounds[0].sound==84,"Main-menu action omitted original accept sound");
                unsigned accepts=0;for(unsigned i=0;i<a.frontMenuSounds.count;++i)accepts+=a.frontMenuSounds.sounds[i].sound==84;
                std::cout<<"Main-menu action="<<int(action)<<" accept sounds="<<accepts<<std::endl;require(accepts==1,"Main-menu action duplicated accept sound");
            };
            auto captureHub=[&](unsigned room) {
                require(a.originalHubOpen()&&a.originalHubRoom==room&&a.originalHubPanelReady,"Main menu returned over wrong room");
                for(unsigned eye=0;eye<2;++eye) {
                    const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});
                    const auto proj=projection({-.65f,.65f,.65f,-.65f},500);
                    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    if(a.shopSceneOpen())a.drawFrontendShop(proj,tracked);else a.drawFrontend(proj,tracked);
                    a.drawMenuPanel(proj*inverseRigid(tracked));
                    std::vector<uint8_t> pixels(768*768*4);glReadPixels(0,0,768,768,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    require(glGetError()==GL_NO_ERROR,"Live original main menu GLES error");
                    std::ofstream out(output+"/career-main-live-"+std::to_string(room)+"-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n768 768\n255\n";
                    for(int y=767;y>=0;--y)for(unsigned x=0;x<768;++x)out.write((char*)&pixels[(y*768+x)*4],3);
                }
            };
            auto roomBack=[&](unsigned room,FrontendHubAction restore) {
                const auto saved=a.careerSave->encode();
                a.dispatchMenuAction(1,true,true);pump();require(screen()==courseRoutes[3][1],"Room main-menu Back differs from original course-info route");
                a.selected=35;a.dispatchMenuAction();pump();require(screen()==courseRoutes[13][0],"Course-info confirm differs from original main-menu route");
                choose(restore,true);
                if(restore==FrontendHubAction::Inspect)a.dispatchMenuAction(1,true,true);else {a.selected=3;a.dispatchMenuAction();}
                pump();require(a.originalHubOpen()&&a.originalHubRoom==room&&a.careerSave->encode()==saved,"Course-info return changed room/career state");
            };
            a.selected=23;a.dispatchMenuAction();pump();captureHub(3);
            a.moveMenuSelection(-1);require(a.selected==6,"Original main menu up did not wrap");a.moveMenuSelection(1);require(a.selected==0,"Original main menu down did not wrap");
            choose(FrontendHubAction::Inspect,true);require(a.garageOpen()&&a.hubDirectInspection,"Inspect Vehicle did not enter direct garage");
            a.dispatchMenuAction(1,true,true);pump();captureHub(2);
            require(a.hubActions().at(a.selected)==FrontendHubAction::Inspect,"Garage Back lost main-menu focus");
            roomBack(2,FrontendHubAction::Inspect);
            choose(FrontendHubAction::Upgrades,false);require(a.upgradesOpen(),"Main-menu upgrades route lost grid");
            a.selectPointerOption(3);a.dispatchMenuAction();pump();require(a.shopFrontendOpen()&&a.careerShop->item(a.shopOffer).category==3,"Hub upgrade category lost shop route");
            a.selected=3;a.dispatchMenuAction();pump();require(a.upgradesOpen()&&a.frontUpgradeSelected==3,"Hub shop return skipped upgrade grid");
            a.dispatchMenuAction(1,true,true);pump();captureHub(2);
            choose(FrontendHubAction::Parts,true);require(a.shopFrontendOpen()&&!a.frontShopDroids&&!a.junkyardPage,"Buy Parts did not enter parts shop");
            a.selected=3;a.dispatchMenuAction();pump();captureHub(0);
            roomBack(0,FrontendHubAction::Parts);
            // Both the B button and the on-screen Cancel return to the menu that opened the droids.
            for(bool button:{true,false}) {
                choose(FrontendHubAction::Droids,false);require(a.frontShopDroids,"Buy Pit Droids did not enter droid view");
                if(button)a.dispatchMenuAction(1,true,true);else {a.selected=2;a.dispatchMenuAction();}
                pump();captureHub(0);
            }
            choose(FrontendHubAction::Upgrades,true);
            for(bool button:{true,false}) {
                a.selectPointerOption(7);a.dispatchMenuAction();pump();require(a.shopFrontendOpen()&&a.frontShopDroids,"Upgrade droids lost shop route");
                if(button)a.dispatchMenuAction(1,true,true);else {a.selected=2;a.dispatchMenuAction();}
                pump();require(a.upgradesOpen()&&a.frontUpgradeSelected==7,"Upgrade droids Back skipped the upgrade grid");
            }
            a.dispatchMenuAction(1,true,true);pump();captureHub(2);
            choose(FrontendHubAction::Junkyard,true);require(a.shopFrontendOpen()&&a.junkyardPage,"Junkyard action lost yard");
            a.selected=3;a.dispatchMenuAction();pump();captureHub(1);
            roomBack(1,FrontendHubAction::Junkyard);
            choose(FrontendHubAction::Racer,true);require(a.menuPage==6&&a.frontCareerSelection,"Change Vehicle did not enter racer browser");
            a.selected=39;a.dispatchMenuAction();pump();captureHub(3);
            require(readCareerSave(output+"/career.dat").profile(0).pilot==0,"Main-menu racer confirmation did not save");
            a.dispatchMenuAction(1,true,true);pump();require(screen()==courseRoutes[3][1]&&a.frontCareerSelection,"Main-menu cancel did not enter original course details");
            a.selected=35;a.change(1);pump();require(screen()==courseRoutes[13][0],"Course confirmation did not return to original main menu");
            a.dispatchMenuAction(1,true,true);pump();require(a.frontDetails,"Main-menu Back skipped course details");
            a.dispatchMenuAction(1,true,true);pump();require(screen()==courseRoutes[13][1],"Details Back differs from original planet route");
            a.selected=35;a.dispatchMenuAction();pump();require(screen()==courseRoutes[12][0],"Planet confirmation differs from original course-info route");
            a.dispatchMenuAction(1,true,true);pump();
            a.dispatchMenuAction(1,true,true);pump();require(screen()==courseRoutes[12][1]&&a.profileEntrySelection&&!a.vehicleIntroOpen(),"Planet Back skipped racers or replayed intro");
            a.dispatchMenuAction(1,true,true);pump();
            require(a.careerPage&&!a.originalHubOpen()&&!a.originalHubContext,"Course cancel trapped player away from profile setup");
            // The returning-player shortcut is distinct from cancelling all
            // the way to profile setup, which deliberately clears confirmation.
            a.confirmedCareerProfile=a.careerSelection.slot;a.confirmedCareerAssets=a.gameRevision;
            a.selected=0;a.dispatchMenuAction();pump();require(a.originalHubOpen(),"Tournament setup could not return to original main menu");
            p=a.careerSave->profile(0);p.pitDroids=4;a.careerSave->setProfile(p);a.updatePanel();
            require(a.originalHubHitRects.size()==6&&a.hubActions().back()==FrontendHubAction::Racer,"Owned-four menu retained droid action or lost racer");
            a.careerSelection.slot=1;a.lastPanel.clear();a.updatePanel();a.selected=0;a.change(1);
            require(!a.pendingCareerSave&&!a.selectPointerOption(0),"Stale main-menu profile accepted input");
            a.backMenu();require(!a.originalHubContext&&!a.originalHubOpen(),"Stale main menu could not escape to setup");
            a.careerSelection.slot=0;a.enterOriginalHub();a.updatePanel();a.pendingCareerSave=*a.careerSave;a.lastPanel.clear();a.updatePanel();
            require(a.originalHubFooter().find("retry")!=std::string::npos&&!a.selectPointerOption(0),"Failed-save main menu lost retry guidance/input guard");
            a.backMenu();require(!a.originalHubContext&&a.selected==6,"Failed-save main menu did not expose retry");a.pendingCareerSave.reset();
            std::cout<<"PASS live original main-menu pointers/wrap, seven destinations, same-room fades, four stereo room returns, nested upgrade shop, racer save, course/setup escape, max-droid and stale/pending-save guards\n";
        }
        freeRaceOptionFlow(a,exe,assets,output);
        tournamentCourseOptionFlow(a,output);
        vehicleIntroFlow(a,exe,assets,output);
        freeEntryFlow(a);
        profileMenuFlow(a,exe,output);
        titleFlow(a,exe,output);
        pcImportFlow(a,output);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&colour);glDeleteRenderbuffers(1,&depth);
        require(images==16,"Missing planet coverage");
        std::cout<<"PASS actual App course browse/details/confirm/cancel, pointer rows/stale clicks, panel stability, asynchronous scene staging, 25 course mappings and "<<images<<" composed stereo views; transparent center preserved on GPU\n";
    }
};
int main(int argc,char **argv) {
    try {if(argc==5&&std::string(argv[4])=="intro-view"){FrontendAppTest::introView(argv[1],argv[2],argv[3]);return 0;}
        if(argc==5&&std::string(argv[4])=="course-navigation"){FrontendAppTest::courseNavigation(argv[1],argv[2]);return 0;}
        if(argc!=4&&!(argc==5&&std::string(argv[4])=="profile-loading"))throw std::runtime_error("frontend_app_tests executable assets output-directory [profile-loading]");FrontendAppTest::run(argv[1],argv[2],argv[3],argc==5);return 0;}
    catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
