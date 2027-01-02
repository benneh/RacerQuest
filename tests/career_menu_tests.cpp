// Exercise the actual app menu/save handlers without starting OpenXR or touching app data.
#include "../native/quest_main.cpp"
#include <iostream>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
struct CareerMenuTest {
    static void check(bool ok, const char *message) {
        if (!ok)
            throw std::runtime_error(message);
    }
    static void awaitSave(App &a) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (a.careerWrite.valid() && std::chrono::steady_clock::now() < deadline) {
            a.pollCareer();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(!a.careerWrite.valid(), "Save job did not finish");
    }
    static void capture(const App &a, const std::string &root, const char *name) {
        std::ofstream(root + "/" + name + ".txt") << a.careerPanel();
    }
    static void controlsAndSebulba(const std::string &exe,const std::string &root) {
        check(mkdir(root.c_str(),0700)==0,"Cannot create isolated control-test directory");
        ANativeActivity activity{};activity.internalDataPath=root.c_str();android_app host{};host.activity=&activity;App a(&host);
        a.loaded=true;a.titlePage=false;a.menu=false;
        a.careerRules=readCareerRules(exe);a.careerSave=CareerSave::fresh(a.careerRules);
        auto profile=a.careerSave->profile(0);profile.pilot=0;profile.pilots=(profile.pilots|1u)&~4u;a.careerSave->setProfile(profile);
        const auto before=a.careerSave->encode();const auto path=root+"/career.dat";
        {std::ofstream f(path,std::ios::binary);f.write((const char*)before.data(),before.size());}
        std::array<Mat4,2> poses{};const std::array<bool,2> tracked{true,true};float value=0;
        check(a.tiltSteering.update(poses,tracked,4,60,.02f,value,false,3,1),"Cannot establish neutral fixture");
        poses[1].m[5]=poses[1].m[10]=.8660254f;poses[1].m[6]=.5f;poses[1].m[9]=-.5f;
        check(a.tiltSteering.update(poses,tracked,4,60,.02f,value,false,3,1)&&value<-.01f,"Fixture does not steer");
        for(bool y:{true,false,true,false}) {
            a.referenceAndCreditsInput(y,true,false);
            check(a.tiltSteering.ready(),"Y changed steering calibration during driving");
            check(a.tiltSteering.update(poses,tracked,4,60,.02f,value,false,3,1)&&value<-.01f,"Y silently re-zeroed asymmetric tips");
        }
        a.referenceAndCreditsInput(false,false,true);check(!a.tiltSteering.ready(),"Meta reference change did not reset steering tracking basis");
        poses={};a.tiltSteering.update(poses,tracked,4,60,.02f,value,false,3,1);
        a.menu=true;a.menuPage=2;
        check(a.mainMenuActions()==std::vector<int>({12,13,14,15,77,30}),"Unexpected Controls entries");
        a.menuPage=4;
        check(a.mainMenuActions()==std::vector<int>({1,89,33,49,30}),"Unexpected Game Files entries");
    }
    static void namedProfiles(const std::string &exe,const std::string &root) {
        check(mkdir(root.c_str(),0700)==0,"Cannot create named App test directory");
        const auto legacyPath=root+"/career.dat",path=root+"/named-career.dat";
        const auto rules=readCareerRules(exe);auto legacy=CareerSave::fresh(rules);
        auto pilot=legacy.profile(0);pilot.name="BEN";pilot.money=12345;legacy.setProfile(pilot);
        pilot=legacy.profile(1);pilot.name="Second";pilot.money=678;legacy.setProfile(pilot);
        writeCareerSave(legacyPath,legacy);const auto original=legacy.encode();
        PreparedTrack ready;App::readCareerState(ready,exe,legacyPath,path);
        check(ready.namedCareer&&ready.career&&ready.namedCareer->profiles().size()==4,"Production loader did not migrate profiles");
        check(readCareerSave(legacyPath).encode()==original,"Migration modified legacy progress");
        ANativeActivity activity{};activity.internalDataPath=root.c_str();android_app host{};host.activity=&activity;
        App a(&host);a.careerRules=ready.careerRules;a.careerCatalog=ready.careerCatalog;
        a.adoptNamedCareer(std::move(*ready.namedCareer),false);a.loaded=true;a.careerPage=true;a.gameRevision="named-test";
        check(a.careerSelection.slot==0&&a.careerSelection.profileId==1&&a.careerSave->profile(0).money==12345,"Initial selected named runtime");
        auto expanded=*a.namedCareer;const auto expected=expanded.generation();
        const auto fifth=expanded.create(rules,"Fifth"),sixth=expanded.create(rules,"Sixth");
        writeNamedCareerSave(path,expanded,expected);a.adoptNamedCareer(std::move(expanded),false);
        a.junkyards[1]=CareerShop::junkyard(a.careerSave->profile(0),a.careerCatalog,a.junkyardRandom);
        for(uint64_t id:{2,3,4,5}) {
            a.selected=1;a.changeCareer(1,false);
            check(a.pendingNamedSelection==id&&a.pendingCareerSave,"Profile cycle did not start serialized selection");
            const auto previous=a.careerSelection.profileId;a.backMenu();
            check(a.careerPage&&a.careerSelection.profileId==previous,"Pending selection navigated or committed early");
            awaitSave(a);check(a.careerSelection.profileId==id&&!a.pendingCareerSave&&!a.pendingNamedSelection,"Named selection did not commit");
        }
        check(a.careerSelection.profileId==fifth&&a.careerPanel().find("5 of 6")!=std::string::npos,"Fifth profile remains limited to legacy slots");
        a.junkyards[fifth]=CareerShop::junkyard(a.careerSave->profile(0),a.careerCatalog,a.junkyardRandom);
        check(a.selectNamedCareer(1),"Select first profile");awaitSave(a);
        check(a.careerSave->profile(0).money==12345&&a.junkyards[1]&&a.junkyards[fifth],"Named selection lost identity-specific state");

        a.namePage=true;a.selected=3;a.nameDraft="Second";a.changeCareer(1,true);
        check(!a.pendingCareerSave&&!a.careerWrite.valid(),"Duplicate named App rename accepted");
        a.nameDraft=std::string(25,'Z');a.changeCareer(1,true);
        check(!a.pendingCareerSave,"Overlong named App rename accepted");
        a.nameDraft="Named Ben";a.changeCareer(1,true);awaitSave(a);
        check(!a.pendingCareerSave&&readNamedCareerSave(path).profile(1).name=="Named Ben","Named App rename did not persist");
        a.namePage=true;a.selected=0;a.nameDraft.clear();for(unsigned i=0;i<25;++i)a.changeCareer(1,true);
        check(a.nameDraft.size()==24,"Named UI did not enforce original 24-character cap");a.namePage=false;

        auto next=*a.careerSave;pilot=next.profile(0);pilot.money+=25;next.setProfile(pilot);
        check(mkdir((path+".tmp").c_str(),0700)==0,"Cannot block named App save");
        a.pendingCareerSave=next;a.saveCareer();awaitSave(a);
        check(a.pendingCareerSave&&a.pendingNamedToken&&a.careerSave->profile(0).money==12345,"Failed named save changed committed runtime");
        check(!a.selectNamedCareer(fifth),"Pending named save allowed profile switching");
        check(rmdir((path+".tmp").c_str())==0,"Cannot unblock named App save");
        a.saveCareer();awaitSave(a);
        check(!a.pendingCareerSave&&!a.pendingNamedToken&&a.careerSave->profile(0).money==12370&&readNamedCareerSave(path).profile(1).money==12370,"Named App retry lost purchase/progress");
        check(readCareerSave(legacyPath).encode()==original,"Named saves rewrote legacy recovery image");

        check(mkdir((path+".tmp").c_str(),0700)==0,"Cannot block named selection");
        check(a.selectNamedCareer(sixth),"Selection did not begin");awaitSave(a);
        check(!a.pendingCareerSave&&!a.pendingNamedSelection&&a.careerSelection.profileId==1,"Failed named selection changed active racer or trapped retry");
        check(rmdir((path+".tmp").c_str())==0,"Cannot unblock named selection");
        check(a.selectNamedCareer(sixth),"Selection retry did not begin");awaitSave(a);
        check(a.careerSelection.profileId==sixth,"Selection retry did not complete");
        check(a.selectNamedCareer(1),"Select first after retry");awaitSave(a);

        // An independently committed rename must never be overwritten by an
        // older App snapshot, including a retry of that stale snapshot.
        auto external=readNamedCareerSave(path);const auto generation=external.generation();external.rename(sixth,"External Sixth");writeNamedCareerSave(path,external,generation);
        next=*a.careerSave;pilot=next.profile(0);pilot.money++;next.setProfile(pilot);a.pendingCareerSave=next;a.saveCareer();awaitSave(a);
        const auto disk=readNamedCareerSave(path).encode();
        check(a.pendingCareerSave&&a.pendingNamedToken&&disk==external.encode(),"Stale App save overwrote newer named data");
        a.saveCareer();awaitSave(a);check(a.pendingCareerSave&&readNamedCareerSave(path).encode()==disk,"Stale retry overwrote newer named data");
        a.pendingCareerSave.reset();a.pendingNamedToken.reset();a.namedWriteResult.reset();a.adoptNamedCareer(external,false);
        const auto token=a.namedCareer->snapshot().token;next=*a.careerSave;pilot=next.profile(0);pilot.money++;next.setProfile(pilot);
        const auto committed=commitNamedCareerRuntime(path,token,next);
        const auto recovered=App::commitNamedRuntime(path,token,next);
        check(recovered.encode()==committed.encode()&&readNamedCareerSave(path).encode()==committed.encode(),"Exact committed-image recovery rewrote or rejected prior commit");
        a.adoptNamedCareer(recovered,false);

        a.startCareer();check(a.pendingCareerSave&&a.careerLaunch&&a.careerLaunch->selection.profileId==1,"Named launch omitted racer identity");awaitSave(a);
        check(a.careerRun&&a.careerRun->raceSelection().profileId==1&&a.careerActive&&!a.pendingCareerSave,"Named launch did not commit selected career");
        a.cancelCareerLaunch();a.careerActive=false;a.careerRun.reset();a.careerPage=true;
        a.practiceVehicle=std::make_unique<PracticeVehicle>(readPodStats(exe,0),readPodVisualOffsets(exe,0));a.vehicle=a.practiceVehicle.get();
        auto &race=const_cast<TimedRace &>(a.vehicle->race());race.score.flags=2;race.score.completedLaps=3;race.score.totalTime=90;race.score.lapTimes={31,29,30,0,0};
        a.activeProfileIdentity=sixth;a.finishRecords();check(!a.pendingCareerSave&&!a.careerWrite.valid(),"Stale named race wrote a record for another racer");
        a.activeProfileIdentity=1;a.finishRecords();awaitSave(a);
        check(readNamedCareerSave(path).snapshot().runtime.record(0,false,true).name=="Named Ben"&&readNamedCareerSave(path).snapshot().runtime.record(0,false,false).seconds==29,"Named App records did not persist with holder");
        a.vehicle=nullptr;a.practiceVehicle.reset();

        // Every named runtime occupies PC slot0: stable identity must therefore
        // be checked independently of slot, pilot, course and asset revision.
        a.careerPage=true;a.menuPage=0;a.renderedPanelContext=a.panelContext();a.renderedProfileIdentity=sixth;
        check(!a.selectPointerOption(1),"Stale named pointer texture accepted input");a.renderedProfileIdentity=1;
        check(a.selectPointerOption(1),"Current named pointer texture rejected");
        a.frontCareerSelection=a.careerSelection;check(a.careerPreviewValid(),"Current named preview rejected");
        a.frontCareerSelection->profileId=sixth;check(!a.careerPreviewValid(),"Stale named preview accepted");a.frontCareerSelection.reset();
        a.frontUpgradeSlot=0;a.frontPilot=a.careerSave->profile(0).pilot;a.frontUpgradeProfileIdentity=sixth;
        check(!a.upgradeContextValid(),"Stale named upgrades accepted");a.frontUpgradeProfileIdentity=1;check(a.upgradeContextValid(),"Current upgrades rejected");a.frontUpgradeSlot.reset();
        a.vehicleIntroRequest=App::VehicleIntroRequest{0,a.careerLoadRevision,a.cantinaPilotMask(),a.gameRevision,sixth};
        check(!a.vehicleIntroValid(),"Stale named intro accepted");a.vehicleIntroRequest->profileId=1;check(a.vehicleIntroValid(),"Current named intro rejected");a.vehicleIntroRequest.reset();
        a.originalHubContext=a.careerSelection;a.originalHubContext->profileId=sixth;check(!a.originalHubValid(),"Stale named hub accepted");a.originalHubContext.reset();
        a.profileEntrySelection=a.careerSelection;a.profileEntryAssets=a.gameRevision;a.profileEntrySelection->profileId=sixth;
        check(!a.profileEntryValid(),"Stale named entry accepted");a.clearProfileEntry();
        a.loadingIndex=a.trackIndex;a.loadingMirrored=a.mirrored;a.loadingPilot=a.settings.pilot;a.loadingRevision=a.gameRevision;
        a.loadingCareerRevision=a.careerLoadRevision;a.loadingRaceOptions=a.desiredRaceOptions();a.loadingProfileIdentity=sixth;
        check(!a.loadingTrackMatches(a.gameRevision),"Stale named track accepted");a.loadingProfileIdentity=1;check(a.loadingTrackMatches(a.gameRevision),"Current named track rejected");
        a.careerSelection.profileId=sixth;a.selected=10;a.changeCareer(1,true);check(!a.namePage,"Inconsistent named context allowed rename");
        a.careerSelection.profileId=1;a.careerSelection.slot=1;check(!a.namedContextValid(),"Named runtime accepted a different legacy slot");a.careerSelection.slot=0;
        PreparedTrack restarted;App::readCareerState(restarted,exe,legacyPath,path);
        check(restarted.namedCareer->encode()==readNamedCareerSave(path).encode()&&readCareerSave(legacyPath).encode()==original,"Production restart lost named or legacy data");
        std::cout<<"PASS actual App named migration, six-racer selection, identity state, naming, async failures/retries, stale writes and restart\n";
        std::cout<<"PASS actual App named pointer/intro/hub/entry/upgrades/preview/track identity guards\n";
        std::cout<<"PASS actual App named launch identity, shared record persistence and stale finished-race rejection\n";
    }
    static void run(const std::string &exe, const std::string &root) {
        mkdir(root.c_str(), 0700);
        controlsAndSebulba(exe,root+"/controls-sebulba");
        namedProfiles(exe,root+"/named-app");
        ANativeActivity activity{};
        activity.internalDataPath = root.c_str();
        android_app host{};
        host.activity = &activity;
        App a(&host);
        // Changing game state must not re-anchor an already visible VR panel.
        a.placePanel = false;
        const Mat4 anchor = Mat4::translation({.3f, 1.2f, -2});
        a.panelPose = anchor;
        a.resetPosition();
        check(!a.placePanel, "Racer reset moved the open menu");
        a.loaded = true;
        a.menuPage = 1;
        a.backMenu();
        check(a.menu && !a.menuPage && !a.placePanel, "Back re-anchored the menu");
        a.driving = true;
        a.settings.steeringMode = 1;
        a.focused = false;
        a.input(.01f, 0);
        check(!a.placePanel, "Focus loss re-anchored an open menu");
        a.menu = false;
        a.input(.01f, 0);
        check(a.menu && a.placePanel, "Focus loss failed to place a newly opened menu");
        a.placePanel = false;
        a.input(.01f, 0);
        check(!a.placePanel, "Repeated focus loss moved the menu");
        a.driving = false;
        a.backMenu();
        check(!a.menu && !a.placePanel, "Closing menu requested placement");
        a.backMenu();
        check(a.menu && a.placePanel, "Opening menu failed to request placement");
        a.placePanel = false;
        for (int action : {5,12,13,14,15,16,17,18,26,30}) {
            a.selected = action;
            a.change(1);
            check(!a.placePanel && std::equal(anchor.m, anchor.m+16, a.panelPose.m),
                  "Settings action moved the menu");
        }
        a.settings = Settings{};
        a.loaded = false;
        a.menuPage = a.selected = 0;
        std::cout << "PASS stable menu anchor across reset, navigation, settings and repeated focus loss\n";
        a.renderedPanelContext = a.panelContext();
        check(a.selectPointerOption(1) && a.selected == 1, "Setup pointer row");
        check(!a.selectPointerOption(-1) && !a.selectPointerOption(3), "Invalid setup pointer row");
        a.loaded = true;
        check(!a.selectPointerOption(0), "Stale setup pointer layout activated race menu");
        for (int page = 0; page < 5; ++page) {
            a.menuPage = page;
            a.renderedPanelContext = a.panelContext();
            for (size_t row = 0; row < a.mainMenuActions().size(); ++row)
                check(a.selectPointerOption(int(row)) && a.selected == a.mainMenuActions()[row],
                      "Pointer action mapping differs from displayed page order");
            check(!a.selectPointerOption(int(a.mainMenuActions().size())), "Outside pointer row accepted");
        }
        a.menuPage=4;a.selected=33;
        a.change(1,false);
        check(!a.cinematic.busy(),"Adjusting selection started a movie");
        check(a.panelText().find("Replay opening movies")!=std::string::npos,
              "Introduction action missing from game files menu");
        a.careerPage = true;
        check(!a.selectPointerOption(0), "Stale page activated tournament");
        a.renderedPanelContext = a.panelContext();
        check(a.selectPointerOption(10) && a.selected == 10 && !a.selectPointerOption(11),
              "Career pointer mapping");
        a.raceResults = true;
        a.renderedPanelContext = a.panelContext();
        check(!a.selectPointerOption(0), "Results treated as option rows");
        a.raceResults = a.careerPage = a.loaded = false;
        a.menuPage = a.selected = 0;
        std::cout << "PASS actual app pointer selection across setup, five settings pages, career and stale/results rejection\n";
        a.status = "Select Set up game, or Choose game ZIP manually.";
        std::ofstream(root + "/setup.txt") << a.panelText();
        check(a.panelText().find("Include SWEP1RCR.EXE") != std::string::npos &&
                  a.panelText().find("Refresh target") == std::string::npos,
              "Setup instructions were not isolated");
        a.gameRevision="imported-fixture";
        check(a.panelText().empty(),
              "Returning startup exposed the RacerQuest setup/loading panel");
        a.gameRevision.clear();
        a.status = "Import failed: Missing game file: data/lev01/out_textureblock.bin";
        std::ofstream(root + "/setup-error.txt") << a.panelText();
        check(a.panelText().find(a.status) != std::string::npos, "Setup error was truncated");
        a.status.clear();
        a.careerRules = readCareerRules(exe);
        a.careerCatalog = readCareerUpgrades(exe);
        a.careerSave = CareerSave::fresh(a.careerRules);
        a.loaded = true;
        for (unsigned p = 0; p < 23; ++p)
            a.pilotNames[p] = readPodName(exe, p);
        a.selected = 0;
        std::ofstream(root + "/race-setup.txt") << a.panelText();
        check(a.panelText().find("Refresh target:") == std::string::npos &&
                  a.panelText().find("VR settings") != std::string::npos,
              "Settings leaked into race setup");
        a.moveMenuSelection(-1);
        check(a.selected == 75, "Race menu wrap failed");
        a.moveMenuSelection(1);
        check(a.selected == 0, "Race menu reverse wrap failed");
        // Race setup is deliberately confirm-forward: OK on a planet opens
        // CourseInfo focused on Use Course, then confirmation opens the
        // original Main Menu focused on Start Race even if a prior visit had
        // another row selected.
        a.menu=true;a.careerPage=false;a.careerSelection={};a.careerSelection.tournament=false;
        a.originalHubContext=a.careerSelection;a.originalHubSelection=2;
        a.frontCareerSelection.reset();a.menuPage=5;a.frontCourse=0;a.frontDetails=false;a.selected=35;
        a.change(1,true);
        check(a.frontendOpen()&&a.frontDetails&&a.selected==35,
              "CourseInfo did not default to Use Course");
        a.change(1,true);
        check(a.originalHubOpen()&&a.selected==0&&!a.hubActions().empty()&&
              a.hubActions().front()==FrontendHubAction::Start,
              "Confirmed course did not default to Start Race");
        a.originalHub=false;a.originalHubContext.reset();a.originalHubPanelReady=false;
        a.careerPage=false;a.menuPage=0;a.frontDetails=false;a.selected=0;
        std::cout<<"PASS race setup defaults to Use Course then Start Race for consecutive A presses\n";
        a.practiceVehicle=std::make_unique<PracticeVehicle>(readPodStats(exe,0),readPodVisualOffsets(exe,0));
        a.vehicle=a.practiceVehicle.get();a.driving=true;a.menu=true;a.menuPage=0;a.selected=66;
        a.reloadTrack=false; // Course-selection fixture has now completed loading.
        check(a.pauseRootOpen()&&a.mainMenuActions()==std::vector<int>({66,67,69,68})&&
              a.panelText()=="> Continue\n  Restart Race\n  VR Options\n  Quit Race\n",
              "Active gameplay did not open the retail pause-menu structure");
        a.selected=69;a.change(1);check(a.pauseSettings&&a.menuPage==0&&a.selected==26,
              "VR Options did not open the pause settings hub");
        a.selected=26;a.change(1);check(a.pauseSettings&&a.menuPage==1&&a.selected==5,
              "Pause enhancements page did not open");
        a.reloadTrack=false;a.careerActive=true;a.timedDriving=true;a.fieldRacing=true;
        const auto savedPosition=a.position;const auto savedYaw=a.yaw;
        a.selected=73;a.change(1);
        check(a.freeRoam&&!a.driving&&a.careerActive&&a.timedDriving&&a.fieldRacing,"Free roam discarded race or career state");
        check(!a.menu && !a.pauseSettings && a.menuPage==0,"Free roam did not close settings");
        check(a.navigationSpeed(0)==1.875f && a.navigationSpeed(1)==15.f,"Free roam speed range");
        check(a.showRaceVehicles(),"Paused vehicles hidden in free roam");
        a.turnFreeRoam(.1f,1);
        check(a.yaw==savedYaw,"Stick drift turned free roam");
        a.turnFreeRoam(1,1);
        check(std::abs(a.yaw-savedYaw+1.57079633f)<.0001f && length(a.position-savedPosition)<.0001f,
              "Right stick should pivot in place");
        a.position={123,456,789};
        a.backMenu();
        check(a.pauseRootOpen()&&a.mainMenuActions()==std::vector<int>({66,67,69,68}),"Free roam exposed old debug menu");
        a.pauseSettings=true;a.menuPage=1;a.selected=73;a.change(1);
        check(!a.freeRoam&&a.driving&&length(a.position-savedPosition)<.0001f&&a.yaw==savedYaw&&a.careerActive,"Free roam failed to restore paused race");
        a.careerActive=a.timedDriving=a.fieldRacing=false;
        std::cout<<"PASS free roam preserves race/career and returns through retail pause menu\n";
        a.selected=30;a.change(1);check(a.pauseSettings&&a.menuPage==0&&a.selected==26,
              "Pause settings child did not return to its hub");
        a.backMenu();check(a.pauseRootOpen()&&!a.pauseSettings&&a.selected==69,
              "Pause settings hub did not return to the original pause menu");
        a.selected=66;a.change(1);check(!a.menu,"Continue did not resume gameplay");
        a.backMenu();check(a.pauseRootOpen()&&a.selected==66,"Reopened pause menu did not focus Continue");
        a.selected=68;a.change(1);check(a.menu&&a.menuPage==5&&!a.pauseRootOpen(),"Quit Race did not return to course selection");
        a.vehicle=nullptr;a.practiceVehicle.reset();a.driving=false;a.menuPage=0;a.selected=0;a.pauseSettings=false;
        std::cout<<"PASS retail Continue/Restart/VR Options/Quit Race pause structure and nested VR settings return flow\n";
        for(bool title:{false,true}) {
            a.titleSettings=title;a.menuPage=0;a.selected=26;
            check(a.mainMenuActions()==(title?std::vector<int>{26,27,28,93,29,82,75,30}:std::vector<int>{0,26,27,28,93,82,75}),"Incorrect settings categories");
            a.change(1);
            check(a.menuPage==1&&a.mainMenuActions()==std::vector<int>({5,31,50,51,52,53,86,88,72,92,73,59,87,62,63,64,65,16,22,74,56,54,30}),"Incorrect merged settings");
            check(a.panelText().find("Align Player Position")!=std::string::npos,"Alignment missing");
            a.selected=30;a.change(1);check(a.menuPage==0&&a.selected==26,"Back lost VR settings");
        }
        for(bool pause : {false,true}) {
            a.titleSettings=!pause; a.pauseSettings=pause;a.menuPage=0;a.settings.force={};
            a.selected=93;a.change(1,false);check(a.menuPage==0,"Stick movement opened the force feedback page");
            a.change(1);
            check(a.menuPage==12&&a.selected==94&&a.mainMenuActions()==std::vector<int>({94,95,96,97,98,99,100,101,102,103,30}),"Force feedback page rows");
            const auto shows=[&](const char *row){check(a.panelText().find(row)!=std::string::npos,row);};
            for(const char *row:{"FORCE FEEDBACK SETTINGS\n","Enable Force Feedback: on\n","Overall Force Strength: HIGH\n","Auto-Center Stiffness: HIGH\n",
                "Collision Effects: MED\n","Damage Effects: MED\n","Terrain Effects: MED\n","Pod Action Effects: MED\n",
                "Enable G-Forces: on\n","Enable Engine Rumble: off\n","Defaults\n","Back to options\n"})shows(row);
            a.change(-1,false);shows("Enable Force Feedback: off\n");
            a.selected=95;a.change(1,false);shows("Overall Force Strength: LOW\n");a.change(-1,false);shows("Overall Force Strength: HIGH\n");a.change(-1,false);shows("Overall Force Strength: MED\n");
            a.selected=97;a.change(1,false);shows("Collision Effects: HIGH\n");a.change(1,false);shows("Collision Effects: OFF\n");a.change(-1,false);shows("Collision Effects: HIGH\n");
            a.selected=98;a.change(-1,false);a.change(-1,false);shows("Damage Effects: OFF\n");
            a.selected=99;a.change(-1,false);shows("Terrain Effects: LOW\n");
            a.selected=101;a.change(1);shows("Enable G-Forces: off\n");
            a.selected=102;a.change(1);shows("Enable Engine Rumble: on\n");
            const auto chosen=a.settings.force;a.settings.force={};a.loadSettings();
            check(!a.settings.force.enabled&&a.settings.force.strength==2&&a.settings.force.autoCenter==3&&a.settings.force.collisions==3&&
                  a.settings.force.damage==0&&a.settings.force.terrain==1&&a.settings.force.podActions==2&&!a.settings.force.gForces&&
                  a.settings.force.engineRumble&&!chosen.enabled,"Force feedback options did not persist");
            {
                const std::string file=root+"/vr-settings.txt";std::ifstream in(file);std::string all((std::istreambuf_iterator<char>(in)),{});in.close();
                const auto at=all.find(" force_feedback_v2 ");check(at!=std::string::npos,"Force feedback tag missing");
                {std::ofstream legacy(file);legacy<<all.substr(0,at);}
                const bool levers=a.settings.throttleLevers;a.loadSettings();
                check(a.settings.force.enabled&&a.settings.force.strength==3&&a.settings.throttleLevers==levers,"Older settings lost the force feedback defaults or a preference");
                {std::ofstream earlier(file);earlier<<all.substr(0,at)<<" force_feedback_v1 1 2 3 1 2 0 2 0 1";}
                a.loadSettings();check(!a.settings.force.engineRumble&&a.settings.force.enabled&&a.settings.force.strength==2&&a.settings.force.collisions==1&&
                    a.settings.force.terrain==0&&!a.settings.force.gForces&&a.settings.throttleLevers==levers,"Build 239 settings kept its rumble default or lost a choice");
                a.settings.force.engineRumble=true;a.saveSettings();a.settings.force={};a.loadSettings();check(a.settings.force.engineRumble,"Chosen engine rumble did not persist");
                {std::ofstream broken(file);broken<<all.substr(0,at)<<" force_feedback_v2 1 9 3 2 2 2 2 1 1";}
                a.loadSettings();
                check(a.settings.force.strength==3,"Broken force feedback options were accepted");
            }
            a.settings.force.damage=0;a.selected=103;a.change(1,false);check(a.settings.force.damage==0,"Stick movement restored the defaults");
            a.change(1);check(a.settings.force.damage==2&&a.menuPage==12,"Force feedback defaults");
            a.backMenu();check(a.menuPage==0&&a.selected==93&&a.titleSettings==!pause&&a.pauseSettings==pause,"Force feedback Back lost its row");
            a.change(1);a.selected=30;a.change(1);check(a.menuPage==0&&a.selected==93,"Force feedback on-screen Back lost its row");
        }
        std::cout<<"PASS force feedback options, defaults, persistence and Back\n";
        for(bool pause : {false,true}) {
            a.titleSettings=!pause; a.pauseSettings=pause;
            a.settings.pilot=3; a.settings.height=.45f; a.settings.musicVolume=.1f;
            a.settings.showRadar=true; a.settings.steeringMode=1;
            a.settings.cockpitSeats[2].active=true;
            a.selected=75; a.change(1);
            check(a.menuPage==9 && a.selected==30 && a.panelText().find("Cancel")!=std::string::npos,"Reset confirmation missing");
            a.backMenu();
            check(a.menuPage==0 && a.selected==75 && a.settings.height==.45f,"Back reset settings");
            a.change(1); a.change(1);
            check(a.menuPage==0 && a.settings.height==.45f,"Default confirmation reset settings");
            a.change(1); a.moveMenuSelection(1); a.change(1,false);
            check(a.menuPage==9 && a.settings.showRadar,"Right stick triggered reset");
            a.change(1);
            check(a.menuPage==0 && a.selected==75 && !a.settings.showRadar,"Reset failed");
            a.settings.height=.45f; a.loadSettings();
            check(a.settings.height==0 && a.settings.musicVolume==Settings{}.musicVolume &&
                  a.settings.steeringMode==Settings{}.steeringMode && !a.settings.cockpitSeats[2].active &&
                  a.settings.pilot==3,"Reset did not persist defaults or changed pilot");
        }
        a.pauseSettings=false;
        a.titleSettings=true;a.menuPage=10;a.selected=30;a.legalPage="ABOUT & LICENCES\nSummary\n";
        check(a.mainMenuActions()==std::vector<int>{30}&&a.panelText()=="ABOUT & LICENCES\nSummary\n\n> Back\n","Licence summary is not a single page");
        a.change(1);check(a.menuPage==0&&a.selected==82,"Licence summary Back lost its row");
        a.titleSettings=false;a.settings=Settings{};a.menuPage=0;a.selected=0;
        a.titleSettings=true;
        const char *pages[] = {"vr-options", "controls", "audio", "game-files"};
        for (int page = 1; page <= 4; ++page) {
            a.selected = page + 25;
            a.change(1, false);
            check(a.menuPage == 0, "Stick movement activated a settings page");
            a.change(1);
            check(a.menuPage == page && a.selected == a.mainMenuActions().front(),
                  "Settings page did not open");
            std::ofstream(root + "/" + pages[page - 1] + ".txt") << a.panelText();
            a.moveMenuSelection(-1);
            check(a.selected == 30, "Settings menu did not wrap to Back");
            a.change(1, false);
            check(a.menuPage == page, "Stick movement activated Back");
            a.change(1);
            check(a.menuPage == 0 && a.selected == page + 25, "Back lost parent selection");
        }
        a.titleSettings=false;
        a.driving = true;
        a.previousTime = 100;
        for (int action : {0, 1, 9, 23, 24, 31}) {
            a.selected = action;
            a.change(1, false);
            check(!a.gripAlignment.active && !a.careerPage && !a.recordsPage && a.menu,
                  "Adjustment stick activated a menu action");
        }
        a.menuPage = 1;
        a.selected = 31;
        a.change(1);
        check(a.gripAlignment.active && a.menu,
              "Grip alignment did not start while paused");
        std::ofstream(root + "/grip-alignment.txt") << a.panelText();
        a.change(1);
        check(!a.gripAlignment.active, "Grip alignment could not be cancelled");
        a.settings.cockpitSeats[0]={true,{8,{.04f,-.03f,-.12f}}};
        a.settings.cockpitSeats[1]={true,{-4,{0,.1f,0}}};
        a.settings.sunEffects=false;
        a.settings.weatherEffects=false;
        a.settings.sceneryLights=false;
        a.settings.podReflections=false;
        a.settings.rivalDoppler=false;
        a.settings.rivalHeadphones=true;
        a.settings.controllerModels=false;
        a.saveSettings();
        a.settings.cockpitSeats={};
        a.settings.sunEffects=true;
        a.settings.weatherEffects=true;
        a.settings.sceneryLights=true;
        a.settings.podReflections=true;
        a.settings.rivalDoppler=true;
        a.settings.rivalHeadphones=false;
        a.settings.controllerModels=true;
        a.loadSettings();
        check(!a.settings.sunEffects,"Sun effect preference was not saved");
        check(!a.settings.weatherEffects,"Weather preference was not saved");
        check(!a.settings.sceneryLights,"Scenery lights preference was not saved");
        check(!a.settings.podReflections,"Pod reflection preference was not saved");
        check(!a.settings.rivalDoppler,"Rival Doppler preference was not saved");
        check(a.settings.rivalHeadphones,"Headphone preference was not saved");
        check(!a.settings.controllerModels,"Controller model preference was not saved");
        a.settings.rivalHeadphones=false;a.settings.enhancements=false;a.saveSettings();a.loadSettings();
        check(a.settings.spatialAudio()&&a.settings.enhancements,"Legacy settings disabled spatial audio");
        const auto dopplerPage=a.menuPage;a.menuPage=1;a.selected=54;a.change(1);
        check(a.settings.rivalDoppler&&a.panelText().find("Rival Doppler: on")!=std::string::npos,"Doppler toggle/label failed");
        a.settings.rivalDoppler=false;a.loadSettings();check(a.settings.rivalDoppler,"Doppler toggle did not persist");a.menuPage=dopplerPage;
        a.selected=50;a.change(1);check(a.settings.sunEffects&&a.panelText().find("Sun and lens flares: on")!=std::string::npos,"Sun settings action/label failed");
        a.settings.sunEffects=false;a.loadSettings();check(a.settings.sunEffects,"Sun toggle did not persist");
        a.selected=51;a.change(1);check(a.settings.weatherEffects&&a.panelText().find("Snow and rain: on")!=std::string::npos,"Weather toggle/label failed");
        a.settings.weatherEffects=false;a.loadSettings();check(a.settings.weatherEffects,"Weather toggle did not persist");
        a.selected=52;a.change(1);check(a.settings.sceneryLights&&a.panelText().find("Scenery light streaks: on")!=std::string::npos,"Scenery lights toggle/label failed");
        a.settings.sceneryLights=false;a.loadSettings();check(a.settings.sceneryLights,"Scenery lights toggle did not persist");
        a.selected=53;a.change(1);check(a.settings.podReflections&&a.panelText().find("Pod reflections: on")!=std::string::npos,"Pod reflection toggle/label failed");
        a.settings.podReflections=false;a.loadSettings();check(a.settings.podReflections,"Pod reflection toggle did not persist");
        {
            const auto page=a.menuPage;a.menuPage=1;a.selected=92;
            check(a.settings.throttleLevers&&a.panelText().find("Cockpit throttle levers: on")!=std::string::npos,"Throttle levers did not start on");
            a.change(1,false);check(!a.settings.throttleLevers&&a.panelText().find("Cockpit throttle levers: off")!=std::string::npos,"Throttle lever toggle/label failed");
            a.settings.throttleLevers=true;a.loadSettings();check(!a.settings.throttleLevers,"Throttle lever choice did not persist");
            {
                const std::string file=root+"/vr-settings.txt";std::ifstream in(file);std::string all((std::istreambuf_iterator<char>(in)),{});in.close();
                const auto at=all.find(" throttle_levers_v1 0");check(at!=std::string::npos,"Throttle lever tag missing");
                {std::ofstream legacy(file);legacy<<all.substr(0,at);}
                const int textures=a.settings.hdTextures;a.loadSettings();
                check(a.settings.throttleLevers&&a.settings.hdTextures==textures,"Build 227 settings lost the lever default or a preference");a.saveSettings();
            }
            a.selected=86;
            check(a.settings.raceAntialiasing&&a.panelText().find("Race antialiasing: on")!=std::string::npos,"Race antialiasing did not start on");
            a.change(1);check(!a.settings.raceAntialiasing&&a.panelText().find("Race antialiasing: off")!=std::string::npos,"Race antialiasing toggle/label failed");
            a.settings.raceAntialiasing=true;a.loadSettings();check(!a.settings.raceAntialiasing,"Race antialiasing did not persist");
            // Files written by earlier builds end before this setting.
            const std::string path=root+"/vr-settings.txt";std::ifstream in(path);std::string text((std::istreambuf_iterator<char>(in)),{});in.close();
            const auto at=text.find(" race_antialiasing_v1");check(at!=std::string::npos,"Race antialiasing tag missing");
            a.settings.leftHanded=true;a.saveSettings();{std::ifstream again(path);text.assign((std::istreambuf_iterator<char>(again)),{});}
            {std::ofstream legacy(path);legacy<<text.substr(0,text.find(" race_antialiasing_v1"));}
            a.settings.leftHanded=false;a.loadSettings();
            check(a.settings.raceAntialiasing&&a.settings.leftHanded,"Earlier settings file lost a preference or the antialiasing default");
            a.settings.leftHanded=false;a.saveSettings();
            check(a.settings.raceDisplay==1&&!a.settings.cockpitDashboard()&&a.settings.originalHud(),"Race display did not start on the original HUD");
            a.selected=87;
            for(const char *name:{"both","dashboard","original HUD"}) {
                a.change(1);check(a.panelText().find(std::string("Race display: ")+name)!=std::string::npos,"Race display cycle/label failed");
            }
            a.change(-1,false);check(a.settings.raceDisplay==0&&!a.settings.originalHud()&&a.settings.cockpitDashboard(),"Race display left adjustment failed");
            a.settings.raceDisplay=1;a.loadSettings();check(a.settings.raceDisplay==0,"Race display did not persist");
            {std::ifstream again(path);text.assign((std::istreambuf_iterator<char>(again)),{});}
            check(text.find(" race_display_v1 0")!=std::string::npos,"Race display tag missing");
            {std::ofstream legacy(path);legacy<<text.substr(0,text.find(" race_display_v1"));}
            const bool smooth=a.settings.raceAntialiasing;a.loadSettings();
            check(a.settings.raceDisplay==1&&a.settings.raceAntialiasing==smooth,"Earlier settings file changed the race display or lost a preference");
            a.saveSettings();a.menuPage=1;a.selected=88;
            check(std::count(a.mainMenuActions().begin(),a.mainMenuActions().end(),88)==1&&a.mainMenuActions().size()<=23,"HD textures switch missing from VR settings");
            check(a.settings.hdTextures==8&&a.panelText().find("HD textures: add a pack in Game files")!=std::string::npos,"HD textures default/label failed");
            a.change(1);check(a.settings.hdTextures==8,"HD textures changed without a pack");
            {
                // An 8x pack without pictures is enough to drive the switch.
                const std::string file=root+"/hd-textures.pack";std::vector<uint8_t> bytes(32+24);
                std::memcpy(bytes.data(),"RQHD",4);bytes[4]=1;bytes[8]=8;bytes[12]=1;bytes[16]=uint8_t(bytes.size());
                {std::ofstream out(file,std::ios::binary);out.write((const char*)bytes.data(),std::streamsize(bytes.size()));}
                const auto revision=a.gameRevision,confirmed=a.confirmedCareerAssets;const bool reload=a.reloadTrack,attempted=a.loadAttempted,title=a.titleSettings;
                a.hdPack=HdTexturePack::open(file);a.hdPackId="stamp|"+file;a.gameRevision="import";a.applyHdTextures();a.gameRevision+=a.hdRevision;a.confirmedCareerAssets=a.gameRevision;
                check(a.gameRevision=="import|hd8|stamp"&&a.importRevision()=="import","HD textures changed the imported game identity");
                a.titleSettings=false;check(a.panelText().find("HD textures: on (8x)\n")!=std::string::npos,"HD textures did not show the pack size");
                a.change(1);check(a.settings.hdTextures==0&&a.panelText().find("HD textures: off after this race\n")!=std::string::npos,"Paused HD textures switch failed");
                check(a.gameRevision=="import|hd8|stamp"&&a.reloadTrack==reload,"HD textures switch disturbed the race");
                a.applyHdTexturesAfterRace();
                check(a.gameRevision=="import"&&a.confirmedCareerAssets=="import"&&a.reloadTrack&&a.panelText().find("HD textures: off\n")!=std::string::npos,"HD textures switch did not apply after the race");
                a.change(-1,false);a.applyHdTexturesAfterRace();check(a.gameRevision=="import|hd8|stamp","HD textures did not switch back on");
                a.hdPack.reset();a.hdPackId.clear();a.applyHdTextures();
                a.gameRevision=revision;a.confirmedCareerAssets=confirmed;a.reloadTrack=reload;a.loadAttempted=attempted;
                a.titleSettings=true;a.menuPage=4;a.showMissingTexturePack();
                check(a.mainMenuActions()==std::vector<int>({90,89,91,30})&&a.selected==90,"Download offer is incomplete");
                const auto offer=a.panelText();
                check(offer.find("ADD HD TEXTURE PACK")==0&&offer.find("> Open the 8x pack's download page")!=std::string::npos&&offer.find("Back to game files")!=std::string::npos,"Download offer text failed");
                a.backMenu();check(a.menuPage==4&&a.selected==89&&a.titleSettings,"Download offer did not return to Game files");
                a.backMenu();check(a.menuPage==0&&a.selected==29&&a.titleSettings,"Game files did not return to options");
                a.titleSettings=title;a.menuPage=1;a.selected=88;
            }
            a.settings.hdTextures=0;a.saveSettings();a.settings.hdTextures=8;a.loadSettings();check(a.settings.hdTextures==0,"HD textures did not persist");
            {std::ifstream again(path);text.assign((std::istreambuf_iterator<char>(again)),{});const auto tag=text.find(" hd_textures_v1 0");check(tag!=std::string::npos,"HD textures tag missing");text.replace(tag,17," hd_textures_v1 4");}
            {std::ofstream older(path);older<<text;}a.loadSettings();check(a.settings.hdTextures==8,"Build 219 4x choice did not become on");
            {std::ifstream again(path);text.assign((std::istreambuf_iterator<char>(again)),{});}
            {std::ofstream legacy(path);legacy<<text.substr(0,text.find(" hd_textures_v1"));}
            a.loadSettings();check(a.settings.hdTextures==8&&a.settings.raceDisplay==1,"Earlier settings file lost the HD textures default");
            a.saveSettings();a.menuPage=page;
        }
        {const std::string path=root+"/vr-settings.txt";std::ifstream old(path);std::string text((std::istreambuf_iterator<char>(old)),{});const auto at=text.find(" rival_doppler_v1");check(at!=std::string::npos,"Doppler tag missing");old.close();std::ofstream legacy(path);legacy<<text.substr(0,at);}
        a.settings.rivalDoppler=false;a.loadSettings();check(a.settings.rivalDoppler,"Pre-Doppler settings lost default");a.saveSettings();
        check(a.settings.spatialAudio(),"Old settings disabled spatial audio");
        {const std::string path=root+"/vr-settings.txt";std::ifstream old(path);std::string text((std::istreambuf_iterator<char>(old)),{});const auto at=text.find(" sun_effects_v1");check(at!=std::string::npos,"Sun settings tag missing");old.close();std::ofstream legacy(path);legacy<<text.substr(0,at);}
        a.settings.sunEffects=false;a.settings.weatherEffects=false;a.settings.sceneryLights=false;a.settings.podReflections=false;a.loadSettings();check(a.settings.sunEffects&&a.settings.weatherEffects&&a.settings.sceneryLights&&a.settings.podReflections&&a.settings.cockpitSeats[0].active,"Legacy settings lost defaults or cockpit fit");a.saveSettings();
        check(a.settings.cockpitSeats[0].active && a.settings.cockpitSeats[1].active &&
              a.settings.cockpitSeats[0].fit.yawDegrees==8,"App lost per-pilot cockpit settings");
        a.selected = 31;
        a.change(1);
        a.change(1);
        check(!a.gripAlignment.active && a.settings.cockpitSeats[0].active && a.settings.cockpitSeats[1].active,
              "Cancelled alignment changed a saved cockpit fit");
        a.leaveSettingsPage();
        a.driving = false;
        a.selected = 27;
        a.change(1);
        a.selected = 13;
        a.change(-1, false);
        check(a.settings.tiltRange == 55, "Settings adjustment failed in submenu");
        a.loadSettings();
        check(a.settings.tiltRange == 55, "Submenu settings were not saved");
        {
            // The wheel sits after tip difference, wraps both ways and is saved.
            const int previous=a.settings.steeringMode;const bool swapped=a.settings.leftHanded;
            a.settings.steeringMode=4;a.selected=12;a.change(1,false);
            const auto shown=a.panelText();
            check(a.settings.steeringMode==5&&shown.find("Steering: wheel (both hands)")!=std::string::npos&&
                  shown.find("Wheel full lock: 55 degrees")!=std::string::npos&&shown.find("Tilt ")==std::string::npos,
                  "Wheel steering is missing from Controls");
            a.settings.steeringMode=0;a.loadSettings();check(a.settings.steeringMode==5,"Wheel steering was not saved");
            a.settings.leftHanded=true;check(a.settings.physicalSteering()==5,"Left-handed play renamed the wheel");
            a.settings.leftHanded=swapped;
            a.change(1,false);
            const auto levers=a.panelText();
            check(a.settings.steeringMode==6&&levers.find("Steering: HOTAS throttles (experimental)")!=std::string::npos&&
                  levers.find("Throttle slide: ")!=std::string::npos&&levers.find(" cm back for full turn")!=std::string::npos&&
                  levers.find("Wheel ")==std::string::npos,"HOTAS throttles are missing from Controls");
            a.settings.steeringMode=0;a.loadSettings();check(a.settings.steeringMode==6,"HOTAS throttles were not saved");
            a.change(1,false);check(a.settings.steeringMode==0,"Steering choices do not wrap forward");
            a.change(-1,false);check(a.settings.steeringMode==6,"Steering choices do not wrap back");
            a.settings.steeringMode=previous;a.saveSettings();
        }
        a.leaveSettingsPage();
        std::cout
            << "PASS grouped menu navigation, action confirmation, settings adjustment and persistence\n";
        // The previous race fixture confirmed a Free Play profile.
        a.careerSelection.tournament=true;
        a.selected = 23;
        a.change(1);
        check(a.careerPage&&!a.originalHubOpen()&&a.selected==0,"First tournament entry did not request profile confirmation");
        // The live intro/profile handoff and GLES staging are exercised by
        // frontend_app_tests; keep these save/transaction checks independent.
        a.enterOriginalHub();
        check(a.originalHubOpen() && a.selected == 0, "Original tournament main-menu entry failed");
        a.backMenu();check(a.menuPage==5&&a.frontCareerSelection&&a.frontDetails,"Main-menu back did not open course details");
        a.backMenu();check(a.menuPage==5&&!a.frontDetails,"Course details Back did not expose planets");
        a.backMenu();check(a.menuPage==6&&a.profileEntrySelection,"Planet Back did not expose racers");
        a.backMenu();check(a.careerPage&&!a.originalHubContext,"Racer cancel did not expose tournament setup");
        // Transaction tests below begin with an already confirmed profile;
        // profile confirmation/intro are exercised by the full GLES suite.
        a.confirmedCareerProfile=a.careerSelection.slot;a.confirmedCareerAssets=a.gameRevision;
        capture(a, root, "tournament");
        a.selected = 3;
        a.change(1, false);
        a.selected = 0;
        a.change(1);
        check(a.originalHubOpen(),"Tournament setup did not return to original main menu");
        a.originalHubPanelReady=true; // GLES layout/readiness is tested by frontend_app_tests.
        a.change(1);
        check(!a.pendingCareerSave && a.careerMessage.find("locked") != std::string::npos,
              "Locked course started");
        a.leaveOriginalHubToSetup();
        a.selected = 3;
        a.change(-1, false);
        a.selected = 0;
        a.change(1, false);
        check(!a.pendingCareerSave, "Stick movement started a tournament");
        a.mirrored = true;
        a.change(1);
        a.originalHubPanelReady=true;a.change(1);
        a.selected = 1;
        a.change(1);
        check(a.careerSelection.slot == 0, "Pending start allowed profile edit");
        awaitSave(a);
        check(a.careerActive && a.careerRun && a.trackIndex == 0 && a.reloadTrack && !a.careerPage &&
                  !a.mirrored,
              "Saved start did not request correct race load");
        check(readCareerSave(root + "/career.dat").profile(0).name == "Quest pilot 1", "Start not persisted");
        // Stop before graphics loading; test subsequent shop flow against the same app state.
        a.careerActive = false;
        a.careerRun.reset();
        a.reloadTrack = false;
        a.careerPage = true;
        a.selected = 8;
        a.change(1);
        check(a.upgradesOpen(),"Vehicle upgrades entry failed");
        a.openUpgradeShop(); // Graphics readiness is exercised by frontend_app_tests.
        a.frontUpgradeSlot.reset(); // Remaining legacy shop cases test hub return independently.
        check(a.shopPage, "Shop entry failed");
        a.frontShopReady=true;a.frontShop=std::make_unique<FrontendShopScene>();
        a.frontShop->inspectionPhase=3; // Controller-only fixture supplies completed rendering; full motion is covered by frontend_app_tests.
        a.frontShop->dealSlide.offset=20;
        capture(a, root, "shop");
        const auto old = a.careerSave->profile(0);
        a.selected = 1;
        a.change(1, false);
        check(!a.pendingCareerSave, "Stick movement bought a part");
        a.change(1);
        check(a.frontShopDetails&&!a.pendingCareerSave,"Inspection bought a part before confirmation");
        a.change(1);
        awaitSave(a);
        const auto bought = a.careerSave->profile(0);
        check(bought.levels[0] == 1 && bought.money < old.money, "Purchase not committed");
        check(readCareerSave(root + "/career.dat").profile(0).levels == bought.levels, "Purchase not saved");
        capture(a, root, "shop-traded");
        // Block only this scratch save's temporary path; the live game save is never accessed.
        const auto prior = Bytes::read(root + "/career.dat").data;
        check(mkdir((root + "/career.dat.tmp").c_str(), 0700) == 0, "Cannot prepare failed-write check");
        a.change(1);
        a.change(1);
        awaitSave(a);
        check(a.pendingCareerSave && a.careerSave->profile(0).money == bought.money &&
                  Bytes::read(root + "/career.dat").data == prior,
              "Failed buy changed committed save");
        a.selected = 3;
        a.change(1);
        a.selected = 1;
        a.change(1);
        check(a.careerSelection.slot == 0, "Failed pending purchase allowed profile change");
        capture(a, root, "save-error");
        check(rmdir((root + "/career.dat.tmp").c_str()) == 0, "Cannot remove test obstacle");
        a.selected = 6;
        a.change(1);
        awaitSave(a);
        check(!a.pendingCareerSave && a.careerSave->profile(0).money == old.money &&
                  a.careerSave->profile(0).levels == old.levels,
              "Retry double-charged or lost buy-back");
        a.selected = 1;
        a.change(1);
        check(a.careerSelection.slot == 1, "Profile selection failed");
        a.selected = 5;
        a.change(-1);
        check(a.careerSelection.purse == 2, "Purse wrap failed");
        a.selected = 7;
        a.change(1);
        check(!a.careerPage && a.selected == 23, "Back to VR menu failed");
        // Feed a finished score through the production record/save path, alongside a career award.
        a.careerSelection = {0, 0, 0, 0};
        a.careerRun.emplace(*a.careerSave, a.careerRules, a.careerSelection);
        OriginalRandom random;
        a.careerRun->finish(1, 0, random);
        a.pendingCareerSave = a.careerRun->result();
        a.careerActive = true;
        a.practiceVehicle =
            std::make_unique<PracticeVehicle>(readPodStats(exe, 0), readPodVisualOffsets(exe, 0));
        a.vehicle = a.practiceVehicle.get();
        auto &race = const_cast<TimedRace &>(a.vehicle->race());
        race.score.flags = 2;
        race.score.completedLaps = 3;
        race.score.totalTime = 90;
        race.score.lapTimes = {31, 29, 30, 0, 0};
        a.finishRecords();
        awaitSave(a);
        const auto saved = readCareerSave(root + "/career.dat");
        check(saved.profile(0).money == 1200 && saved.record(0, false, true).seconds == 90 &&
                  saved.record(0, false, false).seconds == 29,
              "Award and records were not committed together");
        a.careerActive = false;
        a.careerRun.reset();
        race.score.totalTime = 87;
        race.score.lapTimes = {29, 28, 30, 0, 0};
        a.finishRecords();
        awaitSave(a);
        check(a.careerSave->record(0, false, true).seconds == 87 && a.careerSave->profile(0).money == 1200,
              "Non-career record overwrote progression");
        a.finishRecords();
        check(!a.careerWrite.valid(), "Tied finish unnecessarily rewrote save");
        a.selected = 24;
        a.change(1);
        check(a.recordsPage, "Record browser did not open");
        std::ofstream(root + "/records.txt") << a.panelText();
        a.change(-1, false);
        check(a.recordsTrack == 24, "Record browser course wrap failed");
        a.selected = 1;
        a.change(1);
        check(a.recordsPage && a.recordsMirrored, "Mirror record layout did not switch");
        a.selected = 2;
        a.change(1);
        check(!a.recordsPage && a.selected == 24, "Record browser exit failed");
        auto funded = a.careerSave->profile(0);
        funded.money = 100000;
        funded.health[0] = 97;
        a.careerSave->setProfile(funded);
        a.careerSelection.slot = 0;
        a.careerPage = true;
        a.selected = 9;
        a.junkyardRandom.state = 4001;
        a.change(1);
        check(a.shopPage && a.junkyardPage, "Junkyard did not open");
        check(a.shopOffer==a.careerShop->firstLocationOffer(),"Junkyard did not select first occupied location");
        a.shopOffer=0; // Exercise the known worn traction part below.
        capture(a, root, "junkyard");
        const auto offered = a.careerShop->offers()[0];
        const auto stockSeed = a.junkyardRandom.state;
        a.selected = 1;
        a.change(1);check(a.frontShopDetails,"Junkyard purchase skipped inspection");
        a.change(1);
        awaitSave(a);
        check(a.careerSave->profile(0).health[0] == offered.health && offered.health < 255,
              "Junkyard purchase repaired used part");
        a.selected = 3;
        a.change(1);
        a.selected = 9;
        a.change(1);
        check(a.junkyardRandom.state == stockSeed && a.careerShop->offers()[0].health == 97 &&
                  a.careerShop->offers()[0].item == funded.levels[0],
              "Reopening junkyard rerolled or repaired traded part");
        a.shopOffer=0;
        a.selected = 1;
        a.change(1);check(a.frontShopDetails,"Junkyard buy-back skipped inspection");
        a.change(1);
        awaitSave(a);
        check(a.careerSave->profile(0).money == 100000 && a.careerSave->profile(0).health[0] == 97,
              "Used-part buy-back changed balance or wear");
        std::cout << "PASS actual junkyard purchase, worn buy-back and stable stock across reopening\n";
        a.selected = 3;
        a.change(1);
        a.selected = 10;
        a.change(1);
        check(a.namePage, "Name editor did not open");
        const auto priorName = a.nameDraft;
        a.selected = 2;
        a.change(1, false);
        check(a.nameDraft == priorName, "Stick movement cleared name");
        a.change(1);
        a.selected = 3;
        a.change(1);
        check(!a.pendingCareerSave, "Empty name saved");
        a.selected = 0;
        for (unsigned n = 0; n < 33; ++n)
            a.change(1);
        check(a.nameDraft.size() == 32, "Name length cap failed");
        a.selected = 1;
        a.change(1);
        check(a.nameDraft.size() == 31, "Backspace failed");
        a.selected = 2;
        a.change(1);
        a.selected = 0;
        a.change(-1, false);
        a.change(1, false);
        check(a.nameCharacter == 0, "Character selector wrap failed");
        for (char letter : std::string("BEN")) {
            while (a.nameCharacters[a.nameCharacter] != letter)
                a.change(1, false);
            a.change(1);
        }
        check(a.nameDraft == "BEN", "Character entry failed");
        capture(a, root, "profile-name");
        check(mkdir((root + "/career.dat.tmp").c_str(), 0700) == 0, "Cannot block rename save");
        a.selected = 3;
        a.change(1);
        awaitSave(a);
        check(a.pendingCareerSave && a.careerSave->profile(0).name == priorName,
              "Failed rename changed committed name");
        a.selected = 4;
        a.change(1);
        check(!a.namePage && a.selected == 6, "Failed rename cannot reach retry");
        check(rmdir((root + "/career.dat.tmp").c_str()) == 0, "Cannot clear rename obstacle");
        a.change(1);
        awaitSave(a);
        check(readCareerSave(root + "/career.dat").profile(0).name == "BEN" && !a.namePage &&
                  a.selected == 10,
              "Rename retry failed");
        a.change(1);
        a.selected = 2;
        a.change(1);
        a.selected = 4;
        a.change(1);
        check(a.careerSave->profile(0).name == "BEN", "Cancelled edit changed profile");
        check(a.careerSave->record(0, false, true).name == "Quest pilot 1",
              "Renaming rewrote historical record holder");
        race.score.totalTime = 86;
        race.score.lapTimes = {29, 27, 30, 0, 0};
        a.finishRecords();
        awaitSave(a);
        check(a.careerSave->record(0, false, true).name == "BEN",
              "New record did not use saved profile name");
        std::cout << "PASS name entry/cap/cancel, failed-save retry and record-holder history\n";
        a.careerPage = a.namePage = a.shopPage = false;
        a.careerActive = false;
        a.selected = 25;
        a.change(1);
        check(a.mirrored && a.reloadTrack && !a.loadAttempted, "Mirror layout did not request reload");
        a.careerActive = true;
        a.change(1);
        check(a.mirrored, "Layout changed during tournament");
        a.careerActive = false;
        a.activeMirrored = true;
        race.score.totalTime = 85;
        a.finishRecords();
        awaitSave(a);
        check(a.careerSave->record(0, true, true).seconds == 85 &&
                  a.careerSave->record(0, false, true).seconds == 86,
              "Mirrored result was not isolated from normal record");
        std::cout << "PASS mirrored layout reload, career guard and separate records\n";
        std::cout << "PASS actual app merged reward/records save, non-career records and record browser\n";
        std::cout << "PASS actual app tournament/shop actions, async start/purchase, failed-save retry and "
                     "profile guards\n";
    }
};
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("career_menu_tests executable scratch-directory");
        CareerMenuTest::run(argv[1], argv[2]);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
