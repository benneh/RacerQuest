// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../native/quest_main.cpp"
#include <fstream>
#include <iostream>
struct MenuComfortProbe {
    static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
    static bool same(const Mat4 &a,const Mat4 &b){return std::equal(a.m,a.m+16,b.m);}
    static int run(const std::string &exe,const std::string &assets,const std::string &output,unsigned pilot=0){
        ANativeActivity activity{};activity.internalDataPath=output.c_str();android_app host{};host.activity=&activity;App a(&host);a.initGL();
        require(a.stationaryMenus,"Stationary menus are not default");a.menu=a.loaded=a.focused=true;a.menuPage=6;a.selected=39;a.gameRevision="comfort-fixture";
        for(unsigned i=0;i<23;++i)a.pilotNames[i]=readPodName(exe,i);
        a.frontScene=std::make_unique<FrontendCourseScene>(loadFrontendCourseScene(assets,exe));a.frontRevision=a.gameRevision;a.frontReady=true;a.placeFront=false;
        auto uploadPart=[](GpuPart &gpu,const Track &part){while(gpu.uploadNext(part)){};};
        for(unsigned i=0;i<36;++i)uploadPart(a.frontParts[i],a.frontScene->part(i));
        a.frontRacer=std::make_unique<FrontendRacerAsset>(loadFrontendRacer(assets,exe,pilot));a.frontPilot=int(pilot);a.frontRacerReady=true;a.frontRacerRevision=a.gameRevision;
        for(unsigned i=0;i<10;++i)uploadPart(a.frontRacerParts[i],a.frontRacer->parts[i]);
        a.frontRacerPose=a.frontRacer->pose(a.frontScene->cameras[36],a.frontRacerAngle,1,0);a.frontScene->transition=1;
        const auto entry=comfortHologramView(a.frontScene->cameras[36]);
        auto prior=a.frontScene->cameras[36];auto approach=(prior.target-prior.eye)*.15f;approach.z=0;prior.eye=prior.eye+approach;
        require(std::abs(length(entry.eye-prior.eye)-20.f)<.0001f&&entry.eye.z==prior.eye.z,"Observer did not move exactly 20 cm closer at the same height");const auto fixed=a.menuCamera(a.frontScene->camera.current,1,entry);
        a.placeComfortMenu(Mat4{});const auto origin=a.frontTrackingOrigin,panel=a.panelPose;
        for(unsigned frame=0;frame<1200;++frame){a.frontScene->advance(1.f/120);const auto view=a.menuCamera(a.frontScene->camera.current,1,entry);require(same(frontendCameraPose(fixed),frontendCameraPose(view)),"Authored camera moved VR observer");}
        auto head=Mat4::translation({.1f,.04f,-.08f})*Mat4::yaw(.2f);a.placeComfortMenu(head);
        require(same(origin,a.frontTrackingOrigin)&&same(panel,a.panelPose),"Menu followed head or reset anchor within room");
        require(!same(frontendCameraPose(fixed)*inverseRigid(origin),frontendCameraPose(fixed)*inverseRigid(origin)*head),"Static viewpoint lost physical head tracking");
        // Reproduce the manual calibration before any extra observer movement.
        // The actual App panel must retain those world-space positions at every
        // later observer distance, including the header and both footer buttons.
        const auto savedView=a.menuComfortView.camera;
        for(float eyeHeight:{30.f,105.f,140.f}) {
            auto reference=prior;reference.eye.z=reference.target.z=eyeHeight;
            const auto manual=frontendCameraPose(reference)*Mat4::translation({0,.07f,.03f})*
                comfortTowerMenuPose(Mat4{},reference,a.frontScene->cameras[36].target);
            for(float nearer:{0.f,20.f,60.f}) {
                auto moved=reference;const auto direction=normalize(reference.target-reference.eye);
                moved.eye=moved.eye+direction*nearer;
                a.menuComfortView.camera=moved;a.placeComfortMenu(Mat4{});
                const auto world=frontendCameraPose(moved)*inverseRigid(a.frontTrackingOrigin)*a.panelPose;
                for(Vec3 point:{Vec3{0,.6f,0},Vec3{-.6f,-1.05f,0},Vec3{.6f,-1.05f,0},Vec3{}})
                    require(length(world.point(point)-manual.point(point))<.00001f,
                        "Observer distance changed calibrated menu header/footer world positions");
            }
        }
        a.menuComfortView.camera=savedView;a.placeComfortMenu(Mat4{});
        const auto projector=frontendProjectorPosition(a.frontScene->projector,4);
        const auto oldStats=comfortHologramStatsPose(fixed,Mat4{},projector,a.frontScene->projector.presentationHeight);
        const auto flatStats=comfortHologramStatsPose(fixed,Mat4{},projector,a.frontScene->projector.presentationHeight,true);
        require(length(flatStats.point({})-(oldStats.point({})+Vec3{-.21f,-.09f,0}))<.0001f,"Vehicle statistics did not move 21 cm left and 9 cm down");
        require(std::abs(flatStats.m[0]-1)<.0001f&&std::abs(flatStats.m[5]-1)<.0001f&&std::abs(flatStats.m[10]-1)<.0001f,"Vehicle statistics remain angled");
        for(float eyeHeight:{40.f,105.f,140.f}) {
            auto view=fixed;view.eye.z=view.target.z=eyeHeight;
            const auto center=a.frontScene->cameras[36].target;
            const auto tower=inverseRigid(frontendCameraPose(view)).point(gameToVR(center));
            const auto fitted=comfortTowerMenuPose(Mat4{},view,center);
            for(float y:{-.6375f,.6375f}) {
                const auto p=fitted.point({0,y,0});
                const float atTower=p.y*(-tower.z)/(-p.z);
                require(std::abs(atTower-tower.y)<=.3301f,"Player height moved menu outside tower opening");
            }
        }
        for(unsigned hand=0;hand<2;++hand){const Vec3 position{hand?.18f:-.18f,-.25f,-.35f};const auto forward=normalize(panel.point({})-position);const auto right=normalize(cross(forward,{0,1,0})),up=cross(right,forward);Mat4 aim;const Vec3 columns[]{right,up,forward*-1,position};for(unsigned c=0;c<4;++c){aim.m[c*4]=columns[c].x;aim.m[c*4+1]=columns[c].y;aim.m[c*4+2]=columns[c].z;}Vec3 hit;require(menuPointerHit(panel,aim,hit)&&length(hit)<.001f,"Side menu pointer aim failed for a hand");}
        constexpr int size=1024;GLuint fbo,colour,depth;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);depth=createSunDepthTexture(size,size);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Comfort FBO incomplete");
        const XrFovf fov{-.85f,.85f,.85f,-.85f};unsigned captures=0;
        std::function<void(const Mat4 &,const Mat4 &)> cutawayDraw;
        auto capture=[&](const std::string &name,unsigned scene,unsigned eye){
            const auto tracked=a.frontTrackingOrigin*Mat4::translation({eye?.032f:-.032f,0,0});const auto proj=projection(fov,500);const auto local=proj*inverseRigid(tracked);
            glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.03f,.04f,.05f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            if(scene==3)cutawayDraw(proj,tracked);else if(scene==2)a.drawFrontendShop(proj,tracked);else if(scene==1)a.drawFrontendGarage(proj,tracked);else a.drawFrontend(proj,tracked);if(scene!=3)a.drawMenuPanel(local);
            std::vector<unsigned char> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Comfort GLES error");
            std::ofstream image(output+"/"+name+"-"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(unsigned x=0;x<size;++x)image.write((char*)&pixels[(y*size+x)*4],3);++captures;
        };
        a.frontScene->projector.input.secondary=true;a.frontScene->projector.input.transition=1;
        a.frontScene->projectorFrame=a.frontScene->projector.update(0,[]{return 0u;});
        a.profileAssets=std::make_shared<FrontendProfileAssets>(loadFrontendProfileAssets(output+"/profile-images",exe));
        a.profileAssetsRevision=a.gameRevision;
        a.frontRacerTransition=1;a.maybeLoadFrontendRacer(0);a.updatePanel();
        require(a.racerSelectionHitRects.size()==4,"Tower menu lost controls");
        for(unsigned i=0;i<4;++i) {
            const auto &r=a.racerSelectionHitRects[i];
            const Vec3 target{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
            Vec3 hit;const auto aim=a.panelPose*Mat4::translation(target+Vec3{0,0,1});
            require(menuPointerHit(a.panelPose,aim,hit,towerMenuHalfHeight)&&a.pointerOption(hit)==int(i),"Relocated tower control cannot be selected");
            require(i<2?target.y>.4f:target.y<-.8f,"Tower control overlaps central projection band");
        }
        for(unsigned eye=0;eye<2;++eye)capture("hologram",false,eye);
        a.careerRules=readCareerRules(exe);
        a.menuPage=5;a.frontDetails=false;a.selected=35;a.frontCourse=0;
        a.frontScene->select(0);a.frontScene->projector.input.primary=true;a.frontScene->projector.input.secondary=false;
        a.frontScene->advance(0);a.placeComfortMenu(Mat4{});a.updatePanel();
        auto verifyCourseControls=[&] {
            for(unsigned row=0;row<a.courseOptionsHitRects.size();++row) {
                const auto &r=a.courseOptionsHitRects[row];
                const Vec3 target{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};Vec3 hit;
                require(menuPointerHit(a.panelPose,a.panelPose*Mat4::translation(target+Vec3{0,0,1}),hit,towerMenuHalfHeight)&&a.pointerOption(hit)==int(row),"Relocated course control is not selectable");
            }
        };
        verifyCourseControls();
        for(unsigned row=4;row<6;++row) {
            const auto &r=a.courseOptionsHitRects[row];
            require(r[0]==18*4&&r[1]==(row==4?73:129)*4+a.towerCalibration.header,"League control is not at original side position");
        }
        const auto &upCap=a.courseOptionsHitRects[4];
        require(a.pointerOption({((upCap[0]+upCap[2])*.5f/1280-.5f)*1.7f,(.5f-(upCap[1]+4)/960.f)*1.275f,0})==4,"Upper league cap was intercepted by horizontal course arrow");
        const auto scroll=FrontendResultsScrollbar{254,254}.draws(true,true,0,45,84,30);
        require(scroll.size()==5&&scroll[1].sprite==1&&scroll[3].sprite==1&&scroll[4].sprite==3,"Original league backplates/bar are missing");
        for(unsigned row=6;row<a.courseOptionsHitRects.size();++row)
            require(a.courseOptionsHitRects[row][1]==92*4+a.towerCalibration.header,"Course tile did not follow upper band");
        for(unsigned eye=0;eye<2;++eye)capture("planet-menu",false,eye);
        // All leagues preserve tiles, arrows, OK/Back and their hit regions.
        for(unsigned circuit=0;circuit<4;++circuit) {
            a.frontCourse=a.careerCourseCatalog(circuit,0);a.updatePanel();verifyCourseControls();
        }
        a.frontCourse=0;a.frontDetails=true;a.selected=35;a.frontScene->details=true;a.updatePanel();verifyCourseControls();
        for(unsigned eye=0;eye<2;++eye)capture("course-info",false,eye);
        // All main-menu action counts share the lower control band.
        for(bool tournament:{false,true}) {
            const auto actions=frontendHubActions(tournament,1,0);
            auto hub=renderFrontendHub(a.frontScene->fonts,a.frontScene->hubLabels,actions,0);
            const auto original=hub.hitRects;fitFrontendTowerPanel(hub,a.towerCalibration,TowerPanelLayout::Hub);
            for(unsigned row=0;row<hub.hitRects.size();++row)require(hub.hitRects[row][1]==original[row][1]+a.towerCalibration.footer,"Main menu action did not follow lower band");
        }
        a.frontDetails=false;
        a.menuPage=7;a.selected=40;a.frontGarage=std::make_unique<FrontendGarageScene>(loadFrontendGarage(assets,exe,pilot));a.frontGarageReady=true;a.frontGarageRevision=a.gameRevision;a.frontGaragePose=a.frontGarage->racer.garagePose(0);
        for(unsigned i=0;i<a.frontGarageParts.size();++i)uploadPart(a.frontGarageParts[i],a.frontGarage->part(i));a.placeComfortMenu(Mat4{});
        a.placeComfortMenu(Mat4{});
        for(float x:{-.85f,.85f})for(float y:{-.85f,.85f}){const auto point=a.panelPose.point({x,y,0});require(point.z<0&&std::abs(point.x/-point.z)<1&&std::abs(point.y/-point.z)<1,"Inspection menu leaves field of view");}
        a.maybeLoadFrontendGarage(0);
        a.change(-1,false);require(a.garageComfortStop==3,"Left did not wrap inspection viewpoint");
        a.change(1,false);require(a.garageComfortStop==0,"Right did not wrap inspection viewpoint");
        require(a.mainMenuActions()==std::vector<int>{40},"Removed inspection rows remain selectable");
        require(a.panelText().find("Back to racers")==std::string::npos,"Inspection button text remains");
        std::array<Mat4,4> stops;
        for(unsigned stop=0;stop<4;++stop){a.garageComfortStop=(stop+3)%4;const auto before=a.garageComfortStop;
            a.pendingMenuAction.reset();a.menuFade={};a.dispatchMenuAction(1,stop%2==0);
            require(a.menuFade.busy()&&a.garageComfortStop==before,"Teleport bypassed blackout");
            for(unsigned frame=0;a.pendingMenuAction&&frame<120;++frame)a.advanceMenuFade(1.f/120);
            require(!a.pendingMenuAction&&a.garageComfortStop==stop&&a.menuFade.brightness()==0,"Teleport did not commit behind black fade");
            a.menuFade={};a.placeComfortMenu(head);a.updatePanel();
            const auto bounds=frontendGarageViewBounds(a.frontGarage->shadowLocalBounds,a.frontGarage->shadowPresent,frontendGarageShadowPose(a.frontGarage->racer.profile,a.frontGarage->time));
            const auto view=a.garageMenuCamera();stops[stop]=frontendCameraPose(view);
            require(view.eye.z==8&&view.target.z==8,"Garage viewpoint is not upright at standing height");
            const auto held=stops[stop];for(unsigned frame=0;frame<120;++frame){a.maybeLoadFrontendGarage(1.f/120);require(same(held,frontendCameraPose(a.garageMenuCamera())),"Inspection animation moved observer");}
            require(!a.manipulateGarage(1,1,1,1.f/120),"Legacy orbit still moves comfort observer");
            for(unsigned eye=0;eye<2;++eye)capture("garage-"+std::to_string(stop),true,eye);
        }
        for(unsigned i=1;i<4;++i)require(!same(stops[0],stops[i]),"Teleport destinations collapsed");
        for(unsigned room=3;room<=8;++room){StationaryMenuView view;FrontendCamera authored{{100,200,165},{150,0,50}};const auto fixed=view.select(room,authored);for(unsigned frame=0;frame<600;++frame){authored.eye.x+=1;authored.target.y-=.5f;require(same(frontendCameraPose(fixed),frontendCameraPose(view.select(room,authored))),"Shop/cutaway authored camera moved observer");}}
        // Exercise actual shop state and geometry with comfort enabled. Original-camera
        // fixtures cannot establish the visibility of the adapted observer.
        a.menuPage=0;a.careerPage=a.shopPage=true;a.junkyardPage=false;a.selected=0;
        a.careerRules=readCareerRules(exe);a.careerCatalog=readCareerUpgrades(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        auto profile=a.careerSave->profile(0);profile.money=100000;profile.tracks={127,127,127};a.careerSave->setProfile(profile);
        a.careerShop.emplace(profile,a.careerCatalog);a.shopOffer=0;
        a.frontShop=std::make_unique<FrontendShopScene>(loadFrontendShopScene(assets,exe));a.frontShopRevision=a.gameRevision;a.frontShopReady=true;a.frontShopEntered=true;
        for(unsigned i=0;i<a.frontShopParts.size();++i)uploadPart(a.frontShopParts[i],a.frontShop->parts[i]);
        // This offscreen native host has no Java activity; provide the same owned
        // pilot asset normally requested through Java's imported-game directory.
        a.frontShopPilot=std::make_unique<FrontendShopPilot>(loadFrontendShopPilot(assets,exe,profile.pilot));a.frontShopPilotRevision=a.gameRevision;a.frontShopPilotReady=true;
        uploadPart(a.frontShopPilotGpu,a.frontShopPilot->model);

        auto shopView=[&]{return frontendCameraPose(a.menuCamera(a.frontShop->camera,a.comfortRoom(),a.frontShop->junkyard?a.frontShop->cameras[3]:a.frontShopDroids?a.frontShop->droidCamera:comfortPartsShopView(a.frontShop->partsCamera)));};
        for(unsigned area=0;area<3;++area){
            a.junkyardPage=area==2;a.frontShopDroids=area==1;a.frontShopDetails=false;a.selected=area==1?1:0;
            if(a.junkyardPage){a.careerShop=CareerShop::junkyard(profile,a.careerCatalog,a.junkyardRandom);a.shopOffer=a.careerShop->firstLocationOffer();}
            else {a.careerShop.emplace(profile,a.careerCatalog);a.shopOffer=0;}
            a.placeFront=false;a.maybeLoadFrontendShop(0);require(a.frontShopError.empty(),a.frontShopError.c_str());a.placeComfortMenu(Mat4{});
            const auto anchor=a.panelPose,observer=shopView();
            for(unsigned frame=0;frame<1200;++frame){a.maybeLoadFrontendShop(1.f/120);a.placeComfortMenu(head);require(same(observer,shopView())&&same(anchor,a.panelPose),"Shop area animation moved observer/menu");}
            a.updatePanel();for(unsigned eye=0;eye<2;++eye)capture("shop-"+std::to_string(area),2,eye);
            if(area!=1){a.frontShopDetails=true;
                for(unsigned frame=0;frame<1200;++frame){a.maybeLoadFrontendShop(1.f/120);require(same(observer,shopView()),"Part inspection moved observer");}
                require(a.frontShop->inspectionReady(),"Stationary shop inspection never settled");
                const auto placement=a.frontShop->layout.pose(a.shopOffer);
                const auto local=inverseRigid(observer).point(gameToVR({placement.m[12],placement.m[13],placement.m[14]}));
                require(local.z<-.1f&&std::abs(local.x/-local.z)<.6f&&std::abs(local.y/-local.z)<.6f,"Inspected part missed stationary viewing area");
                a.updatePanel();for(unsigned eye=0;eye<2;++eye)capture("shop-detail-"+std::to_string(area),2,eye);
            }
            require(a.frontShopError.empty(),a.frontShopError.c_str());
            // Return through the parts view before entering another area, as live
            // hub navigation does; this closes detail/droid actor state normally.
            a.frontShopDetails=a.frontShopDroids=false;
            for(unsigned frame=0;frame<1200;++frame)a.maybeLoadFrontendShop(1.f/120);
        }
        // Retained junkyard -> hub -> shop: the fade commits AFTER scene update
        // in the real frame loop. Draw that frame before preparing the new layout.
        for(auto action:{FrontendHubAction::Droids,FrontendHubAction::Parts}) {
            a.originalHubContext.reset();a.originalHub=false;a.careerSelection.tournament=true;
            a.careerPage=a.shopPage=true;a.menuPage=0;a.frontShopDetails=a.frontShopDroids=false;
            a.junkyardPage=true;a.careerShop=CareerShop::junkyard(profile,a.careerCatalog,a.junkyardRandom);
            a.shopOffer=a.careerShop->firstLocationOffer();a.maybeLoadFrontendShop(0);
            require(a.frontShop->layout.count==7,"Fixture did not retain junkyard layout");
            a.enterOriginalHub(1);a.placeFront=false;a.updatePanel();
            const auto actions=a.hubActions();a.selected=int(std::find(actions.begin(),actions.end(),action)-actions.begin());
            a.dispatchMenuAction();require(a.pendingMenuAction.has_value(),"Shop transition was not queued");
            for(unsigned frame=0;a.pendingMenuAction&&frame<120;++frame) {
                a.maybeLoadFrontendShop(1.f/120);a.advanceMenuFade(1.f/120);
            }
            require(!a.pendingMenuAction&&a.shopFrontendOpen(),"Shop transition did not commit");
            require(!a.shopSceneReady(),"Retained junkyard exposed stale shop geometry");
            capture(action==FrontendHubAction::Droids?"yard-droids-commit":"yard-parts-commit",2,0);
            a.maybeLoadFrontendShop(0);a.placeFront=false;a.placeComfortMenu(Mat4{});a.updatePanel();
            require(a.frontShopError.empty()&&!a.frontShop->junkyard&&a.frontShop->layout.count==a.careerShop->offers().size(),
                    "Shop layout did not recover after retained junkyard");
            require(a.shopSceneReady(),"Prepared destination remained hidden");
            capture(action==FrontendHubAction::Droids?"yard-droids-ready":"yard-parts-ready",2,0);
            a.menuFade={};
        }
        std::cout<<"PASS retained junkyard to Buy Pit Droids/parts commit-frame rendering\n";
        // Cold entry from the hologram main menu: dispatch, fade, async load,
        // GPU staging and the first purchase-panel frame (not a preloaded shop).
        a.originalHubContext.reset();a.frontCareerSelection.reset();a.frontUpgradeSlot.reset();
        a.careerSelection.tournament=true;a.enterOriginalHub(3);a.placeFront=false;
        a.frontShop.reset();a.frontShopReady=a.frontShopEntered=false;a.frontShopUpload=0;
        for(auto &part:a.frontShopParts)part.clear();
        a.frontShopRevision=a.gameRevision;a.frontDroidMoney.reset();a.updatePanel();
        const auto coldActions=a.hubActions();
        a.selected=int(std::find(coldActions.begin(),coldActions.end(),FrontendHubAction::Droids)-coldActions.begin());
        a.dispatchMenuAction();require(a.menuFade.busy(),"Cold droid entry bypassed fade");
        // Start the same asset job without needing Java in this native test host.
        a.frontShopJob=std::async(std::launch::async,[&]{return loadFrontendShopScene(assets,exe);});
        bool sawLoading=false;unsigned coldFrames=0;
        do {
            if(a.shopFrontendOpen()) {
                if(!a.frontShopReady)sawLoading=true;
                a.maybeLoadFrontendShop(1.f/120);
            }
            a.placeFront=false;a.placeComfortMenu(Mat4{});a.updatePanel();a.drawMenuPanel(Mat4{});
            a.advanceMenuFade(1.f/120);
            require(a.frontShopError.empty(),a.frontShopError.c_str());
            require(++coldFrames<10000,"Cold droid menu transition did not settle");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }while(a.menuFade.busy()||!a.shopFrontendOpen()||!a.frontShopReady);
        require(sawLoading&&a.frontShopDroids,"Cold test missed droid loading frames");
        std::cout<<"PASS cold hologram-main-menu Buy Pit Droids transition, frames="<<coldFrames<<'\n';
        a.frontShopDroids=false;
        for(unsigned frame=0;frame<1200;++frame)a.maybeLoadFrontendShop(1.f/120);
        // Reproduce the main-menu route, including every frame of droid entry.
        a.originalHubContext.reset();a.frontCareerSelection.reset();a.frontUpgradeSlot.reset();
        a.careerSelection.tournament=true;
        for(unsigned owned=0;owned<4;++owned)for(int money:{500,100000}) {
            auto p=a.careerSave->profile(0);p.pitDroids=owned;p.money=money;a.careerSave->setProfile(p);
            a.enterOriginalHub(0);a.placeFront=false;a.updatePanel();
            const auto actions=a.hubActions();const auto it=std::find(actions.begin(),actions.end(),FrontendHubAction::Droids);
            require(it!=actions.end(),"Missing Buy Pit Droids hub action");
            a.selected=int(it-actions.begin());a.changeOriginalHub(true);
            require(a.shopFrontendOpen()&&a.frontShopDroids,"Hub did not open droid shop");
            for(unsigned frame=0;frame<180;++frame) {
                a.maybeLoadFrontendShop(1.f/60);a.placeComfortMenu(Mat4{});a.updatePanel();
                a.drawMenuPanel(Mat4{});
            }
            require(a.frontShopError.empty(),a.frontShopError.c_str());
            require(a.utilityPanelHitRects.size()==6,"Missing original droid controls");
            require(a.selectPointerOption(1)&&a.selected==1,"Buy pointer was not wired");
            require(a.selectPointerOption(2)&&a.selected==2,"Cancel pointer was not wired");
            require(!a.selectPointerOption(0)&&!a.selectPointerOption(3),"Extra shop rows remain interactive");
            a.selected=1;a.changeCareer(1,true);
            if(money>=1000) {
                require(a.careerWrite.valid(),"Pit droid purchase did not start save");
                a.careerWrite.wait();a.pollCareer();
                require(!a.pendingCareerSave&&a.careerSave->profile(0).pitDroids==owned+1,
                    "Pit droid purchase failed to save");
            } else require(!a.pendingCareerSave&&a.careerSave->profile(0).pitDroids==owned,
                "Unaffordable droid purchase changed save");
            a.lastPanel.clear();a.updatePanel();a.drawMenuPanel(Mat4{});
            if(a.frontShopDroids){a.selected=2;a.changeCareer(1,true);}
            for(unsigned frame=0;frame<180;++frame)a.maybeLoadFrontendShop(1.f/60);
        }
        a.originalHub=false;a.originalHubContext.reset();a.frontShopDroids=false;
        std::cout<<"PASS eight live hub-to-pit-droid transitions and Buy/Cancel pointer mapping\n";
        a.shopPage=a.careerPage=false;a.raceResults=true;
        auto cutaway=[&](auto &scene,auto &parts,const std::string &name,unsigned room,const std::vector<unsigned> &frames,auto part){
            a.ceremonyActive=room==5;a.unlockActive=room==6;a.tauntActive=room==7;
            a.menuComfortView.valid=false;a.comfortOriginReady=false;a.placeComfortMenu(Mat4{});
            for(unsigned i=0;i<parts.size();++i)uploadPart(parts[i],part(i));
            cutawayDraw=[&](const Mat4 &proj,const Mat4 &tracked){a.drawCutawayScene(scene,parts,proj,tracked);};
            const auto observer=frontendCameraPose(a.menuCamera(scene.viewCamera,room,comfortPresentationView(room,scene.viewCamera)));unsigned tick=0;
            for(unsigned frame:frames){while(tick<frame){scene.advance(1.f/120);++tick;}
                require(same(observer,frontendCameraPose(a.menuCamera(scene.viewCamera,room,comfortPresentationView(room,scene.viewCamera)))),"Presentation scene moved observer");
                for(unsigned eye=0;eye<2;++eye)capture(name+"-"+std::to_string(frame),3,eye);
            }
            cutawayDraw={};for(auto &p:parts)p.clear();
        };
        {auto scene=loadFrontendCeremony(assets,exe,{0,14,19},{0,1,2},{0,0x40000000,0x7fffffff});std::array<GpuPart,10> parts;
         cutaway(scene,parts,"ceremony",5,{0,960,1920,2880,3840},[&](unsigned i)->const Track &{return scene.parts[i];});}
        {auto scene=loadFrontendUnlock(assets,exe,19,0,0x40000000);std::array<GpuPart,11> parts;
         // Every incoming-pod anchor must remain in front and inside the field,
         // including positions that were behind the original entry camera.
         const auto view=frontendCameraPose(comfortPresentationView(6,scene.viewCamera));
         for(float y:{0.f,300.f,600.f,900.f,1200.f}){const auto point=inverseRigid(view).point(gameToVR({0,y,50}));require(point.z<0&&std::abs(point.x/-point.z)<.85f,"Unlock approach leaves stationary field");}
         cutaway(scene,parts,"unlock",6,{0,360,720,1080,1320},[&](unsigned i)->const Track &{return scene.part(i);});}
        {auto scene=loadFrontendTaunt(assets,exe,0,19);std::array<GpuPart,21> parts;
         cutaway(scene,parts,"taunt",7,{0,240,480},[&](unsigned i)->const Track &{return scene.part(i);});}
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&colour);glDeleteTextures(1,&depth);
        std::cout<<"PASS stationary hologram/garage cameras,head tracking,tower menu fit at seated/standing heights,no added control legends,faded4stop teleports;captures="<<captures<<'\n';return 0;
    }
};
int main(int argc,char **argv){try{if(argc!=4&&argc!=5)throw std::runtime_error("menu_comfort_probe executable assets output [pilot]");return MenuComfortProbe::run(argv[1],argv[2],argv[3],argc==5?unsigned(std::stoul(argv[4])):0);}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
