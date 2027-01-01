#include <set>
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <GLES3/gl3.h>
#include <cstdint>
#include <array>
#include <chrono>
#include <cstdlib>
struct DashboardTransferTrace {
    double whole=0,upload=0,mipmap=0;
    unsigned uploads=0,mipmaps=0;
};
static std::array<DashboardTransferTrace,7200> dashboardTransfers{};
static DashboardTransferTrace *dashboardTransfer=nullptr;
static void tracedTexSubImage2D(GLenum target,GLint level,GLint x,GLint y,GLsizei width,GLsizei height,
                               GLenum format,GLenum type,const void *pixels) {
    if(!dashboardTransfer){glTexSubImage2D(target,level,x,y,width,height,format,type,pixels);return;}
    const auto begin=std::chrono::steady_clock::now();
    glTexSubImage2D(target,level,x,y,width,height,format,type,pixels);
    dashboardTransfer->upload+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    ++dashboardTransfer->uploads;
}
static void tracedGenerateMipmap(GLenum target) {
    if(!dashboardTransfer){glGenerateMipmap(target);return;}
    const auto begin=std::chrono::steady_clock::now();glGenerateMipmap(target);
    dashboardTransfer->mipmap+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    ++dashboardTransfer->mipmaps;
}
static uint64_t drawCalls=0,triangles=0;
static unsigned repeatSolid=1,flushEvery=0;
static void countedDrawElements(GLenum mode,GLsizei count,GLenum type,const void *indices) {
    ++drawCalls;if(mode==GL_TRIANGLES)triangles+=count/3;
    glDrawElements(mode,count,type,indices);
    if(flushEvery&&drawCalls%flushEvery==0)glFlush();
    // Repeat solid geometry to make passes as long as the busiest live scenes,
    // where the driver splits them. The repeats cannot change the picture.
    if(repeatSolid>1&&!glIsEnabled(GL_BLEND)&&glIsEnabled(GL_DEPTH_TEST))
        for(unsigned i=1;i<repeatSolid;++i)glDrawElements(mode,count,type,indices);
}
// Counters affect this diagnostic translation unit only, never the APK.
#define glDrawElements countedDrawElements
#define glTexSubImage2D tracedTexSubImage2D
#define glGenerateMipmap tracedGenerateMipmap
#include "../native/quest_main.cpp"
#undef glDrawElements
#undef glTexSubImage2D
#undef glGenerateMipmap
#include <iostream>
#include <fstream>
#include <thread>
struct RaceRenderProbe {
    static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
    static int radarViews(App &a,const std::string &output,int size) {
        a.radarPublished=false;std::promise<Texture> pending;a.radarJob=pending.get_future();a.radarJobKey=a.radarKey();
        require(!a.pollRadar(),"Pending radar blocked/published");++a.dashboardGeneration;pending.set_value(emptyRadarTexture());
        require(!a.pollRadar()&&!a.radarPublished,"Stale radar published after reset");
        TrackQueries world(*a.collision);
        for(unsigned step=0;step<1200&&a.vehicle->race().countdown();++step)
            require(a.raceField->step(world,{},1./120),"Radar countdown failed");
        require((a.vehicle->race().score.flags&1)!=0,"Radar fixture has no active local racer");
        const auto gameplaySeed=a.raceField->raceRandom().state;
        a.menu=true;a.menuPage=9;a.settings.enhancements=true;a.selected=56;
        require(std::find(a.mainMenuActions().begin(),a.mainMenuActions().end(),56)!=a.mainMenuActions().end(),"Radar option missing from VR version enhancements");
        for(int expected:{2,0,1}){a.dispatchMenuAction(1,true);require(a.settings.radarMode==expected,"Radar setting cycle failed");}
        a.dispatchMenuAction(-1,false);require(a.settings.radarMode==0,"Radar left adjustment failed");
        a.dispatchMenuAction(1,false);require(a.settings.radarMode==1,"Radar right adjustment failed");
        a.settings.radarMode=2;a.saveSettings();a.settings.radarMode=0;a.loadSettings();require(a.settings.radarMode==2,"Radar preference did not restore");
        a.menu=false;std::vector<uint8_t> farImage,nearImage;unsigned comparisons=0,changedEyes=0;
        const XrFovf fov{-.8f,.8f,.8f,-.8f};
        for(int mode:{1,2,0}) {
            a.settings.radarMode=mode;a.radarPublished=false;a.radarClock=.1f;a.radarAlpha=mode?1.f:0.f;
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
            for(unsigned wait=0;wait<5000;++wait){a.prepareRaceVisuals(1.f/120,size_t(a.raceField->localIndex()));if(!mode||a.radarPublished)break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(!mode||a.radarPublished,"Radar worker did not publish");
            auto camera=Mat4::translation(a.position*50)*Mat4::yaw(a.yaw);
            std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
            for(unsigned eye=0;eye<2;++eye) {
                const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});const auto pv=projection(fov,10000)*inverseRigid(eyeCamera)*uniformScale(50);
                auto render=[&]{glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0);std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Radar GLES error");return pixels;};
                const auto enabled=render();const bool published=a.radarPublished;a.radarPublished=false;const auto disabled=render();a.radarPublished=published;
                unsigned changed=0;for(size_t p=0;p<enabled.size();p+=4)if(enabled[p]!=disabled[p]||enabled[p+1]!=disabled[p+1]||enabled[p+2]!=disabled[p+2])++changed;
                require(mode?changed>0:changed==0,"Radar visibility/off pixels incorrect");++comparisons;changedEyes+=changed>0;
                if(!eye){if(mode==1)farImage=enabled;else if(mode==2)nearImage=enabled;}
                std::ofstream image(output+"/radar-mode"+std::to_string(mode)+"-eye"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&enabled[(y*size+x)*4],3);
                std::cout<<"RADAR_VIEW mode="<<mode<<" eye="<<eye<<" changed_pixels="<<changed<<'\n';
            }
        }
        require(farImage!=nearImage,"Radar zoom views did not change");
        a.menu=true;a.radarClock=.1f;const auto visualSeed=a.radarRandom.state;
        a.prepareRaceVisuals(1.f/120,size_t(a.raceField->localIndex()));require(a.radarRandom.state==visualSeed,"Paused radar advanced visual RNG");
        require(a.raceField->raceRandom().state==gameplaySeed,"Radar changed gameplay RNG");
        std::cout<<"PASS RADAR_RENDER eye_comparisons="<<comparisons<<" changed_eyes="<<changedEyes
                 <<";settings cycle/save,nonblocking pending/reset rejection,pause and gameplay RNG isolation;not live Touch/comfort\n";return 0;
    }
    // HOTAS throttles from every racer's seat, through the real App code.
    inline static bool throttleMode=false;
    static int throttleViews(App &a,const std::string &exe,const std::string &assets,const std::string &output,int size) {
        a.settings.enhancements=true;a.settings.raceView=0;a.settings.raceDisplay=0;a.settings.steeringMode=6;a.settings.showRadar=false;a.menu=false;
        a.gridIntroduction.active=false;require(a.throttlesVisible(),"Throttles are not available");
        const XrFovf fov{-.8f,.8f,.6f,-1.f};std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};unsigned checks=0;
        const auto place=[](float z){return std::array<Vec3,2>{Vec3{-.27f,-.45f,z},Vec3{.27f,-.45f,z}};};
        for(unsigned pilot=0;pilot<23;++pilot) {
            auto pod=loadPodModel(assets,readPodModelIds(exe,pilot).detailed);const auto instruments=preparePlayerCockpit(pod,pilot);a.throttlesOnPod=throttleMount(pod,pilot);
            a.activePilot=pilot;a.podMotion=preparePlayerPodMotion(exe,pilot,pod);a.podOffsets=readPodVisualOffsets(exe,pilot);
            a.seatedEye=pod.seatedEye;a.seatLift=pod.seatLift;a.podSteering={};a.podSteeringPose={};
            const Track *parts[]{&pod.rightEngine,&pod.leftEngine,&pod.cockpit,&pod.rightSecondaryEngine,&pod.leftSecondaryEngine};
            for(unsigned i=0;i<5;++i){a.podParts[i].clear();while(a.podParts[i].uploadNext(*parts[i])){}}
            for(auto &cable:a.cableMeshes)destroy(cable);
            destroy(a.dashboardMesh);a.dashboardMesh=upload(instruments);a.podMotion.reset(a.vehicle->animationInput());
            // Right hand at rest and left hand back, as in a left turn.
            a.tiltSteering.reset();a.tiltSteering.forgetThrottleRest();float value=0;unsigned returned=0;auto hands=place(-.25f);const float slide=ThrottleLevers::travel(60);
            for(unsigned i=0;i<120;++i)require(a.tiltSteering.updateThrottles(hands,{true,true},60,.01f,value,returned),"Probe throttles failed");
            if(!std::getenv("RQ_REST"))hands[0].z+=slide;require(a.tiltSteering.updateThrottles(hands,{true,true},60,.01f,value,returned),"Probe throttles did not move");
            a.moveThrottles({},.01f);
            for(unsigned hand=0;hand<2;++hand){const auto &mount=a.throttlesOnPod;const Vec3 eye=pod.seatedEye+Vec3{0,0,pod.seatLift},m=gameToVR(mount.pivot[hand]-eye)*50;std::cout<<"MOUNT pilot="<<pilot<<" hand="<<hand<<" console="<<mount.console<<" pivot_from_eye_m="<<m.x<<','<<m.y<<','<<m.z<<'\n';}
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
            for(unsigned frame=0;frame<120;++frame)a.prepareRaceVisuals(1.f/120,size_t(a.raceField->localIndex()));
            // Looking ahead, then down at the controls: a pod's own handles are close to the seat.
            std::array<unsigned,2> best{};
            for(unsigned down=0;down<2;++down){
            Mat4 tilt;const float pitch=down?-.95f:0;tilt.m[5]=tilt.m[10]=std::cos(pitch);tilt.m[6]=std::sin(pitch);tilt.m[9]=-tilt.m[6];
            const auto camera=Mat4::translation(a.position*50)*Mat4::yaw(a.yaw)*tilt;
            const auto pv=projection(fov,10000)*inverseRigid(camera)*uniformScale(50);
            auto render=[&](bool shown){a.settings.throttleLevers=shown;glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                a.drawRaceWorld(pv,camera,fov,50,{camera.m[12]/50,camera.m[13]/50,camera.m[14]/50},1,beams,plumes,size_t(a.raceField->localIndex()));
                std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Throttle GLES error");return pixels;};
            const auto shown=render(true),hidden=render(false);std::array<unsigned,2> changed{};
            for(int y=0;y<size;++y)for(int x=0;x<size;++x){const size_t p=size_t(y*size+x)*4;changed[x>=size/2]+=shown[p]!=hidden[p]||shown[p+1]!=hidden[p+1]||shown[p+2]!=hidden[p+2];}
            std::ofstream image(output+(down?"/look-down-":"/throttles-")+std::to_string(pilot)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&shown[(y*size+x)*4],3);
            a.settings.throttleLevers=true;for(int mode=0;mode<7;++mode){a.settings.steeringMode=mode;require(a.throttlesVisible(),"Levers depend on the steering mode");}a.settings.raceView=2;require(!a.throttlesVisible(),"Levers in a follow view");a.settings.raceView=4;require(a.throttlesVisible(),"No levers in the immersive cockpit");a.settings.raceView=0;
            std::cout<<"THROTTLE_VIEW pilot="<<pilot<<" down="<<down<<" changed_pixels="<<changed[0]<<','<<changed[1]<<'\n';for(unsigned i=0;i<2;++i)best[i]=std::max(best[i],changed[i]);
            }
            checks+=best[0]>3000&&best[1]>3000;
        }
        std::cout<<(checks==23?"PASS":"FAIL")<<" THROTTLE_RENDER clear_views="<<checks<<"/23\n";return checks==23?0:1;
    }
    // The original race HUD through the real App code, in every race view.
    static int hudViews(App &a,const std::string &output,int size) {
        TrackQueries world(*a.collision);
        a.settings.enhancements=true;a.settings.raceDisplay=1;a.menu=false;a.timedDriving=true;a.resetRaceHud();
        // The 3, 2, 1 symbols at the race start, with each race display and in each view.
        a.updateRaceCountdown();require(!a.raceCountdownMesh.count,"Countdown symbol before three seconds");
        const struct {float time;int display,view;} starts[]{{2.98f,1,0},{2.6f,0,0},{1.95f,2,2},{1.4f,1,4},{.9f,0,0},{.5f,1,0}};
        auto check=[&](const std::string &name,int display,int view,double low,double high) {
            a.settings.raceDisplay=display;a.settings.raceView=view;
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);a.followCamera.reset();
            const auto seed=a.raceField->raceRandom().state;
            for(unsigned frame=0;frame<120;++frame)a.prepareRaceVisuals(1.f/120,size_t(a.raceField->localIndex()));
            require(a.raceCountdownMesh.count&&a.raceField->raceRandom().state==seed,"Countdown symbol missing, or it changed gameplay RNG");
            const XrFovf fov{-.8f,.8f,.8f,-.8f};std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
            for(unsigned eye=0;eye<2;++eye) {
                const auto offset=Mat4::translation({eye?.032f:-.032f,0,0});auto camera=Mat4::translation(a.position*50)*Mat4::yaw(a.yaw)*offset;
                if(view==4){camera=immersivePodView(a.podMotion,a.seatedEye,a.seatLift);for(unsigned i=12;i<15;++i)camera.m[i]*=50;camera=camera*offset;}
                const auto pv=projection(fov,10000)*inverseRigid(camera)*uniformScale(50),localPV=projection(fov)*inverseRigid(offset);
                auto render=[&](bool symbol){glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawRaceWorld(pv,camera,fov,50,{camera.m[12]/50,camera.m[13]/50,camera.m[14]/50},1,beams,plumes,0);a.drawRaceHud(localPV);if(symbol)a.drawRaceCountdown(localPV);require(glIsEnabled(GL_DEPTH_TEST),"Countdown left depth testing off");
                    std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Countdown GLES error");return pixels;};
                const auto shown=render(true),hidden=render(false);unsigned changed=0;double across=0,up=0;
                for(int y=0;y<size;++y)for(int x=0;x<size;++x){const size_t p=size_t(y*size+x)*4;if(shown[p]!=hidden[p]||shown[p+1]!=hidden[p+1]||shown[p+2]!=hidden[p+2]){++changed;across+=x;up+=y;}}
                require(changed>50,"Countdown symbol drew too few pixels");across=across/changed/size;up=up/changed/size;
                require(across>.42&&across<.58&&up>low&&up<high,"Countdown symbol is not in the middle of the view");
                a.menu=true;require(!a.raceCountdownVisible(),"Countdown symbol stayed over a menu");a.menu=false;
                std::ofstream image(output+"/"+name+"-eye"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&shown[(y*size+x)*4],3);
                std::cout<<"COUNTDOWN_VIEW "<<name<<" display="<<display<<" view="<<view<<" eye="<<eye<<" changed_pixels="<<changed<<" centre="<<across<<','<<up<<'\n';
            }
        };
        for(const auto &start:starts) {
            for(unsigned step=0;step<400&&a.vehicle->race().clock.time>start.time;++step)require(a.raceField->step(world,{},1./120),"Countdown step failed");
            check("countdown-"+std::to_string(int(start.time*100)),start.display,start.view,.45,.6);
        }
        a.settings.raceDisplay=1;a.settings.raceView=0;
        require(a.raceHudVisible(),"Original HUD is not available");
        for(unsigned step=0;step<1200&&a.vehicle->race().countdown();++step)require(a.raceField->step(world,{},1./120),"HUD countdown failed");
        a.updateRaceCountdown();require(!a.raceCountdownMesh.count,"Countdown symbol stayed after Go");
        { // The final lap message, two laps in, with each race display and in each view.
            auto &score=const_cast<TimedRace &>(a.vehicle->race()).score;const auto before=score;
            score.completedLaps=a.vehicle->race().lapCount-1;auto &lap=score.lapTimes[score.completedLaps];score.lapTimes[0]=71.25f;score.lapTimes[1]=70;
            lap=.1f;check("final-lap-hud",1,0,.54,.64);lap=.8f;check("final-lap-dashboard",0,0,.54,.64);
            lap=1.2f;check("final-lap-follow",2,2,.54,.64);lap=.5f;check("final-lap-immersion",1,4,.54,.64);
            std::set<int> steps;for(int i=0;i<120;++i){lap=.2f+i/120.f;a.updateRaceCountdown();steps.insert(a.raceCountdownStep);}
            require(steps.size()>=59&&steps.size()<=62,"Final lap colours do not follow the original frame rate");
            lap=2.01f;a.updateRaceCountdown();require(!a.raceCountdownMesh.count,"Final lap message stayed too long");
            score.completedLaps-=1;score.lapTimes[score.completedLaps]=.5f;a.updateRaceCountdown();require(!a.raceCountdownMesh.count,"Final lap message a lap early");
            score=before;a.settings.raceDisplay=1;a.settings.raceView=0;
        }
        DrivingInput controls{};controls.throttle=1;
        for(unsigned step=0;step<360;++step)require(a.raceField->step(world,controls,1./120),"HUD drive failed");
        const auto gameplaySeed=a.raceField->raceRandom().state;const XrFovf fov{-.8f,.8f,.8f,-.8f};
        std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
        auto &heat=const_cast<HeatState &>(a.vehicle->heatState());auto &damage=const_cast<EngineDamageState &>(a.vehicle->damageState());
        auto &speed=const_cast<MotionState &>(a.vehicle->motionState()).speed;auto &score=const_cast<TimedRace &>(a.vehicle->race()).score;
        struct View {const char *name;int raceView,radar;bool trouble;};unsigned checks=0;
        for(const View view:{View{"cockpit",0,0,false},View{"cockpit-trouble",0,1,true},View{"follow",2,1,true},View{"immersion",4,0,true}}) {
            a.settings.raceView=view.raceView;a.settings.showRadar=view.radar!=0;a.settings.radarMode=1;a.radarPublished=false;a.radarClock=.1f;a.radarAlpha=view.radar?1.f:0.f;
            if(view.trouble) {
                heat.temperature=34;heat.engineStatus={0,4,0,8,0,0};damage.damage={.2f,.7f,.4f,.95f,1,.5f};speed.flags0|=0x800000|0x400;
                score.completedLaps=1;score.lapTimes[0]=71.25f;score.lapTimes[1]=1.6f;score.totalTime=72.85f;
            }
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);a.followCamera.reset();
            for(unsigned frame=0;frame<120;++frame)a.prepareRaceVisuals(1.f/120,size_t(a.raceField->localIndex()));
            for(unsigned wait=0;view.radar&&!a.radarPublished&&wait<3000;++wait){a.prepareRaceVisuals(0,size_t(a.raceField->localIndex()));std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            require(a.raceHudCount>20&&a.raceHudCount<raceHudQuads&&(!view.radar||a.radarPublished),"HUD was not prepared");
            for(unsigned eye=0;eye<2;++eye) {
                const auto offset=Mat4::translation({eye?.032f:-.032f,0,0});auto camera=Mat4::translation(a.position*50)*Mat4::yaw(a.yaw)*offset;
                if(view.raceView==4){camera=immersivePodView(a.podMotion,a.seatedEye,a.seatLift);for(unsigned i=12;i<15;++i)camera.m[i]*=50;camera=camera*offset;}
                const auto pv=projection(fov,10000)*inverseRigid(camera)*uniformScale(50),localPV=projection(fov)*inverseRigid(offset);
                auto render=[&]{glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawRaceWorld(pv,camera,fov,50,{camera.m[12]/50,camera.m[13]/50,camera.m[14]/50},1,beams,plumes,0);a.drawRaceHud(localPV);require(glIsEnabled(GL_DEPTH_TEST),"HUD left depth testing off");
                    std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"HUD GLES error");return pixels;};
                const auto shown=render();const auto count=a.raceHudCount;a.raceHudCount=0;const auto hidden=render();a.raceHudCount=count;
                unsigned changed=0;for(size_t p=0;p<shown.size();p+=4)changed+=shown[p]!=hidden[p]||shown[p+1]!=hidden[p+1]||shown[p+2]!=hidden[p+2];
                require(changed>20000,"HUD drew too few pixels");++checks;
                a.menu=true;require(!a.raceHudVisible()&&render()!=shown,"HUD stayed over a menu");a.menu=false;
                std::ofstream image(output+"/hud-"+view.name+"-eye"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&shown[(y*size+x)*4],3);
                std::cout<<"HUD_VIEW "<<view.name<<" eye="<<eye<<" quads="<<count<<" changed_pixels="<<changed<<" flags="<<std::hex<<speed.flags0<<','<<speed.flags1<<std::dec<<" temperature="<<heat.temperature<<" damage="<<damage.damage[0]<<" hits="<<a.vehicle->damageEvents<<'\n';
            }
        }
        const auto begin=std::chrono::steady_clock::now();for(unsigned i=0;i<1000;++i)a.updateRaceHud(1.f/120);
        const double cost=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()/1000;
        a.settings.raceDisplay=0;a.updateRaceHud(1.f/120);require(!a.raceHudCount&&!a.raceHudVisible(),"Dashboard choice still drew the HUD");
        a.settings.raceDisplay=2;a.gridIntroduction.active=true;require(!a.raceHudVisible(),"HUD covered the introduction");a.gridIntroduction.active=false;
        require(a.raceHudVisible()&&a.settings.cockpitDashboard(),"Both displays are not available together");
        require(a.raceField->raceRandom().state==gameplaySeed,"HUD changed gameplay RNG");
        std::cout<<"PASS HUD_RENDER eye_views="<<checks<<" update_ms="<<cost<<" atlas="<<a.raceHudArt->atlas.width<<'x'<<a.raceHudArt->atlas.height<<'\n';return 0;
    }
    static int flameViews(App &a,const std::string &assets,const std::string &output,int size) {
        auto models=Bytes::read(assets+"/out_modelblock.bin"),textures=Bytes::read(assets+"/out_textureblock.bin");
        a.smokeAsset=parseSmokeAsset(models.asset(147,2,1),textures);
        while(a.smokePart.uploadNext(a.smokeAsset)){}
        for(auto &slot:a.smokeMaterials)for(auto &material:slot)material=a.smokeAsset.meshes.at(0).effect;
        a.bindRaceFlames(true);a.raceBlend=1;
        TrackQueries world(*a.collision);constexpr double dt=1./120;
        for(unsigned i=0;i<1200&&a.vehicle->race().countdown();++i)
            require(a.raceField->step(world,{},dt),"Flame countdown failed");
        require(!a.vehicle->race().countdown(),"Flame fixture remained on countdown");
        DrivingInput input;input.taunt=true;
        require(a.raceField->step(world,input,dt),"Player flame step failed");
        int owner=-1;for(unsigned i=0;i<SmokePool::capacity;++i)
            if(a.smokePool.states[i].active&&a.smokePool.states[i].type==8)owner=int(i);
        require(owner>=0,"Actual player taunt did not allocate a rendered flame");
        const XrFovf fov{-.7f,.7f,.7f,-.7f};unsigned comparisons=0,changedEyes=0,anchors=0;
        const std::set<unsigned> snapshots{12,60,240,588,612,936,984};
        for(unsigned frame=1;frame<=984;++frame) {
            a.smokePool.tick(dt);require(a.raceField->step(world,{},dt),"Flame lifetime race step failed");
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
            a.prepareRaceVisuals(float(dt),size_t(a.raceField->localIndex()));
            const auto &state=a.smokePool.states[owner];
            if(state.active&&state.lifetime>3) {
                FlameAttackUpdateInput check;check.hasFlame=true;check.smokeType=8;check.lifetime=state.lifetime;
                check.detailed=true;check.engine=a.podMotion.parts[0];OriginalRandom unused;
                const auto expected=updateOriginalFlameAttack(check,{},unused);
                require(length(Vec3{state.transform.m[12],state.transform.m[13],state.transform.m[14]}-expected.position)<.001f,
                        "Rendered flame detached from displayed engine");++anchors;
            }
            if(!snapshots.count(frame))continue;
            Vec3 target{state.transform.m[12],state.transform.m[13],state.transform.m[14]};target=target+state.velocity*.4f;
            const Vec3 cameraPosition=target+a.vehicle->forward*-35+a.vehicle->up*18;
            auto camera=podBodyPose(cameraPosition,normalize(target-cameraPosition),a.vehicle->up);
            camera.m[12]*=50;camera.m[13]*=50;camera.m[14]*=50;
            std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
            for(unsigned eye=0;eye<2;++eye) {
                const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto pv=projection(fov,10000)*inverseRigid(eyeCamera)*uniformScale(50);
                auto render=[&]{
                    glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);
                    glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);
                    glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0);
                    std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    require(glGetError()==GL_NO_ERROR,"Flame GLES error");return pixels;
                };
                const auto enabled=render();const auto saved=a.smokeParticles[owner];a.smokeParticles[owner]={};
                const auto disabled=render();a.smokeParticles[owner]=saved;++comparisons;
                unsigned changed=0;for(size_t i=0;i<enabled.size();i+=4)
                    if(enabled[i]!=disabled[i]||enabled[i+1]!=disabled[i+1]||enabled[i+2]!=disabled[i+2])++changed;
                changedEyes+=changed>0;
                std::ofstream picture(output+"/flame-"+std::to_string(frame)+"-"+std::to_string(eye)+".ppm",std::ios::binary);
                picture<<"P6\n"<<size<<' '<<size<<"\n255\n";
                for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)picture.write((const char*)&enabled[(y*size+x)*4],3);
                std::cout<<"FLAME_VIEW frame="<<frame<<" eye="<<eye<<" lifetime="<<state.lifetime<<" active="<<state.active<<" changed_pixels="<<changed<<'\n';
            }
        }
        require(anchors>500&&changedEyes>=6,"Insufficient attached/visible flame coverage");
        require(!a.smokePool.states[owner].active,"Flame did not expire");
        std::cout<<"PASS FLAME_RENDER anchors="<<anchors<<" eye_comparisons="<<comparisons<<" changed_eyes="<<changedEyes
                 <<";actual player request/shared App draw path;not Touch,live audio or headset comfort\n";return 0;
    }
    static int startTransitionViews(App &a,const std::string &exe,std::shared_ptr<TrackRoute> route,CourseRaceInfo course,int size) {
        auto ready=std::move(a.raceField);a.vehicle=ready->localVehicle();
        a.raceField=App::makeRaceField(exe,route,course,0,std::nullopt,{});
        require(!a.raceField->ready(),"Constructed field exposed uninitialized poses");
        bool rejected=false;try{a.raceField->pose(0,1);}catch(const std::logic_error &){rejected=true;}
        require(rejected,"Uninitialized field lost its pose contract");
        a.menu=true;a.raceBlend=1;unsigned checked=0;
        auto camera=podBodyPose(a.vehicle->position+Vec3{0,-15,10},a.vehicle->forward,{0,0,1});camera.m[12]*=50;camera.m[13]*=50;camera.m[14]*=50;
        const XrFovf fov{-.7f,.65f,.68f,-.63f};std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
        for(unsigned eye=0;eye<2;++eye){
            const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});const auto pv=projection(fov,10000)*inverseRigid(eyeCamera)*uniformScale(50);
            auto render=[&]{glViewport(0,0,size,size);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0);std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Start transition GLES error");return pixels;};
            a.fieldRacing=false;const auto baseline=render();
            for(unsigned stage=0;stage<3;++stage){a.fieldRacing=true;a.reloadTrack=true;a.stagingTrack=stage==2;require(!a.raceFieldReady(),"Pending field was published");require(render()==baseline,"Uninitialized race altered retained stereo scene");++checked;}
        }
        a.raceField=std::move(ready);a.vehicle=a.raceField->localVehicle();a.fieldRacing=true;a.reloadTrack=a.stagingTrack=false;
        require(a.raceFieldReady(),"Initialized race remained hidden");for(unsigned i=0;i<a.raceField->size();++i)a.raceField->pose(i,1);
        std::cout<<"PASS start-race transition retained stereo views="<<checked<<";uninitialized pose contract and initialized grid restored\n";return 0;
    }
    static int reflectionViews(App &a,const std::string &output,unsigned model,int size) {
        a.fieldRacing=false;a.menu=true;TrackQueries queries(*a.collision);
        unsigned views=0,active=0,changedEyes=0,occludedEyes=0,draws=0,gpuSamples=0;float gpuMaximum=0;std::set<uint32_t> tried;
        require(a.gpuTimer.available(),"Reflection GPU timing unavailable");a.gpuTimer.poll();a.gpuTimer.take();
        for(const auto &triangle:a.track.collision) {
            if(!(triangle.surfaceFlags&0x1000)||tried.count(triangle.meshId))continue;
            tried.insert(triangle.meshId);
            Vec3 point=triangle.hasGameVertices?(triangle.gameVertices[0]+triangle.gameVertices[1]+triangle.gameVertices[2])*(1.f/3):vrToGame((triangle.a+triangle.b+triangle.c)*(1.f/3));
            if(!a.vehicle->reset(queries,point+Vec3{0,0,20},{0,1,0}))continue;
            a.vehicle->step(queries,{},1./120);
            if(!(a.vehicle->motionState().speed.flags1&0x40))continue;
            ++active;a.podMotion.reset(a.vehicle->animationInput());a.podMotion.present(a.vehicle->animationInput().body,true);
            a.podCables.update(0,a.podMotion.parts);
            for(unsigned i=0;i<4;++i)if(a.cableMeshes[i].vbo){const auto &mesh=a.podCables.meshes[i];glBindBuffer(GL_ARRAY_BUFFER,a.cableMeshes[i].vbo);glBufferData(GL_ARRAY_BUFFER,mesh.vertices.size()*sizeof(Vertex),mesh.vertices.data(),GL_DYNAMIC_DRAW);}
            for(unsigned angle=0;angle<2;++angle) {
                const auto target=a.vehicle->position+Vec3{0,0,-4};
                const auto position=target+Vec3{angle?16.f:0.f,-20,angle?14.f:9.f};
                auto camera=podBodyPose(position,target-position,{0,0,1});camera.m[12]*=50;camera.m[13]*=50;camera.m[14]*=50;
                const XrFovf fov{-.7f,.65f,.68f,-.63f};std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
                a.gpuTimer.beginFrame();
                for(unsigned eye=0;eye<2;++eye) {
                    auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(eyeCamera)*uniformScale(50);
                    auto render=[&](bool reflections) {
                        glViewport(0,0,size,size);glClearDepthf(1);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                        if(reflections)a.gpuTimer.beginEye(eye);
                        a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0,1,true,reflections);
                        if(reflections)a.gpuTimer.endEye();
                        draws+=a.lastPodReflectionDraws;std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                    };
                    const auto off=render(false),on=render(true);++views;unsigned changed=0;for(size_t j=0;j<off.size();++j)changed+=off[j]!=on[j];
                    if(changed>60)++changedEyes;
                    if(changed>60||views<=2){std::ofstream image(output+"/pod-reflection-"+std::to_string(views)+".ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&on[(y*size+x)*4],3);}
                    a.settings.podReflections=false;const auto disabled=render(false);a.drawPodReflection(pv,1);require(a.lastPodReflectionDraws==0,"Disabled reflections still submitted geometry");a.settings.podReflections=true;require(disabled==off,"Reflection toggle changed baseline scene");
                    const auto covered=render(false);glClearDepthf(0);glDepthMask(GL_TRUE);glClear(GL_DEPTH_BUFFER_BIT);a.drawPodReflection(pv,1);
                    std::vector<uint8_t> check(covered.size());glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,check.data());require(covered==check,"Reflection darkened near-depth cover");++occludedEyes;glClearDepthf(1);
                    std::cout<<"REFLECTION_VIEW model="<<model<<" terrain="<<triangle.meshId<<" eye="<<eye<<" changed="<<changed<<" draws="<<a.lastPodReflectionDraws<<'\n';
                    require(glGetError()==GL_NO_ERROR,"Reflection GLES error");
                }
                a.gpuTimer.endFrame();glFinish();a.gpuTimer.poll();const auto timing=a.gpuTimer.take();require(!timing.disjoint&&!timing.skipped,"Invalid reflection GPU timing");gpuSamples+=timing.samples;gpuMaximum=std::max(gpuMaximum,timing.maximumMs);
            }
            if(changedEyes>=2||tried.size()>=12)break;
        }
        std::cout<<"POD_REFLECTION_VIEWS model="<<model<<" active_surfaces="<<active<<" views="<<views<<" changed_eyes="<<changedEyes<<" occluded_eyes="<<occludedEyes<<" draws="<<draws<<" gpu_samples="<<gpuSamples<<" gpu_max_ms="<<gpuMaximum<<'\n';
        require(active&&changedEyes>=2&&gpuSamples>=2,"No actual ground reflections visible");return 0;
    }
    static int shadowViews(App &a,const std::string &output,unsigned model,int size) {
        TrackQueries world(*a.collision);
        for(unsigned i=0;i<120;++i){require(a.raceField->step(world,{},1./120,{a.vehicle->position}),"Shadow contact step failed");a.podMotion.update(a.vehicle->animationInput(),1./120);}
        a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
        a.prepareRaceVisuals(0,0);
        const auto poses=a.vehicle->shadowTransforms();const Mat4 *anchor=nullptr;
        for(unsigned i=0;i<3;++i)if(!a.podShadowParts[i].meshes.empty()&&poses[i].m[14]!=-100000){anchor=&poses[i];break;}
        require(anchor,"No projected local pod shadow");
        const Vec3 target{anchor->m[12],anchor->m[13],anchor->m[14]},normal=normalize(Vec3{anchor->m[8],anchor->m[9],anchor->m[10]});
        const Vec3 position=target+normal*16+a.vehicle->forward*8;
        auto camera=podBodyPose(position,target-position,normal);camera.m[12]*=50;camera.m[13]*=50;camera.m[14]*=50;
        const XrFovf fov{-.7f,.65f,.68f,-.63f};std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
        Mesh cover;cover.vertices.resize(4);const Vec3 corners[]{{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}};
        for(unsigned i=0;i<4;++i)cover.vertices[i].p=corners[i];cover.indices={0,1,2,0,2,3};auto coverGpu=upload(cover);
        unsigned changedEyes=0,occludedEyes=0,draws=0;std::array<std::vector<uint8_t>,2> stereo;
        for(unsigned eye=0;eye<2;++eye){
            auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(eyeCamera)*uniformScale(50);
            auto render=[&](bool shadows,bool covered,int onlyPart=-2){
                glDisable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0,0);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glViewport(0,0,size,size);glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);
                glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);a.fog.set(a.courseEnvironment.fog(),.5f);a.lighting.set();glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                std::array<std::vector<GLsizei>,3> counts;
                for(unsigned part=0;part<3;++part)for(auto &mesh:a.podShadowParts[part].meshes) {
                    counts[part].push_back(mesh.count);if(onlyPart!=-2&&int(part)!=onlyPart)mesh.count=0;
                }
                a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0,1,shadows);
                draws+=a.lastPodShadowDraws;
                for(unsigned part=0;part<3;++part)for(size_t mesh=0;mesh<counts[part].size();++mesh)a.podShadowParts[part].meshes[mesh].count=counts[part][mesh];
                if(covered)a.draw(coverGpu,a.white,Mat4{});
                glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(3,7);
                GLfloat factor=0,units=0;GLboolean mask=GL_FALSE;glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
                require(glIsEnabled(GL_POLYGON_OFFSET_FILL)&&factor==3&&units==7&&mask&&glIsEnabled(GL_DEPTH_TEST),"Shadow scope leaked raster/depth state");
                glDisable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0,0);std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
            };
            const auto off=render(false,false),on=render(true,false);unsigned changed=0;for(size_t i=0;i<on.size();i+=4)changed+=!std::equal(on.begin()+i,on.begin()+i+3,off.begin()+i);
            require(changed>50,"Source shadow did not change real-course pixels");++changedEyes;stereo[eye]=on;
            for(int part=0;part<3;++part) {
                const auto isolated=render(true,false,part);unsigned pixels=0;
                for(size_t i=0;i<off.size();i+=4)pixels+=!std::equal(off.begin()+i,off.begin()+i+3,isolated.begin()+i);
                std::cout<<"SHADOW_PART model="<<model<<" eye="<<eye<<" part="<<part<<" pixels="<<pixels<<'\n';
                require(pixels>2,"One original engine/body shadow has no visible pixels");
            }
            // The original material disables depth. Check that the shadow
            // scope restores the caller's state even when depth began disabled.
            glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
            a.drawPodShadows(pv,1);GLboolean depthMask=GL_TRUE;glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
            require(!glIsEnabled(GL_DEPTH_TEST)&&!depthMask,"Original shadow leaked caller depth state");
            // Rival shadows deliberately override that authored no-depth
            // policy. A fully near depth buffer represents terrain between
            // the eye and every rival decal; no colour may change.
            require(!a.rivalShadows.empty(),"No detailed rival shadows were queued");
            glDepthMask(GL_TRUE);glClearDepthf(0);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            std::vector<uint8_t> covered(size*size*4),occluded(size*size*4);
            glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,covered.data());
            glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(3,7);
            a.drawRivalShadows(pv);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,occluded.data());
            GLfloat factor=0,units=0;glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);
            glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
            require(covered==occluded,"Rival shadow darkened terrain depth cover");
            require(!glIsEnabled(GL_DEPTH_TEST)&&!depthMask&&glIsEnabled(GL_POLYGON_OFFSET_FILL)&&factor==3&&units==7,
                    "Rival shadow leaked caller raster/depth state");
            glClearDepthf(1);glDisable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0,0);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);++occludedEyes;
            std::ofstream out(output+"/pod-shadow-"+std::to_string(eye)+".ppm",std::ios::binary);out<<"P6\n"<<size<<' '<<size<<"\n255\n";
            for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&on[(y*size+x)*4],3);
        }
        // Exercise the real App follow-camera retraction, presentation, course
        // regions and draw path at all three distances, not an overhead proxy.
        const auto savedSettings=a.settings;
        for(int mode=1;mode<=3;++mode) {
            a.settings.enhancements=true;a.settings.raceView=mode;a.followCamera.reset();
            a.prepareRaceVisuals(0,0);
            const auto follow=Mat4::translation(a.position*drivingRenderScale)*Mat4::yaw(a.yaw);
            for(unsigned eye=0;eye<2;++eye) {
                const auto eyeCamera=follow*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(eyeCamera)*uniformScale(50);
                auto capture=[&](bool shadows) {
                    glViewport(0,0,size,size);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);
                    glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);
                    glUniform1f(a.brightnessLocation,1);glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    a.drawRaceWorld(pv,eyeCamera,fov,50,{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50},1,beams,plumes,0,1,shadows);
                    std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                };
                const auto off=capture(false),on=capture(true);unsigned pixels=0;
                for(size_t i=0;i<off.size();i+=4)pixels+=!std::equal(off.begin()+i,off.begin()+i+3,on.begin()+i);
                std::cout<<"SHADOW_DRONE mode="<<mode<<" eye="<<eye<<" pixels="<<pixels<<'\n';
                require(pixels>2,"Shadow vanished in actual App drone view");
                if(model==115&&mode==2&&eye==0) {
                    std::ofstream image(output+"/shadow-drone-"+std::to_string(int(a.vehicle->lapProgress*10000))+".ppm",std::ios::binary);
                    image<<"P6\n"<<size<<' '<<size<<"\n255\n";
                    for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((char*)&on[(y*size+x)*4],3);
                }
            }
        }
        a.settings=savedSettings;
        destroy(coverGpu);require(stereo[0]!=stereo[1]&&glGetError()==GL_NO_ERROR,"Shadow stereo/GLES check failed");
        std::cout<<"POD_SHADOW_VIEWS model="<<model<<" changed_eyes="<<changedEyes<<" state_checks="<<occludedEyes<<" draws="<<draws<<" state_restored=1\n";return 0;
    }
    static int lightViews(App &a,const std::string &output,unsigned model,int size) {
        require(a.lightSprites,"Course has no enabled authored light sprites");const XrFovf fov{-.85f,.8f,.82f,-.78f};unsigned views=0,changedViews=0,firstSaved=0;uint64_t changedPixels=0;
        const Vec3 directions[]{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for(unsigned index=0;index<a.track.lightStreaks.size();++index){const auto &point=a.track.lightStreaks[index];if(!point.valid)continue;
            for(unsigned side=0;side<6;++side){auto camera=podBodyPose(point.position+directions[side]*10,directions[side]*-1,std::abs(directions[side].z)>.9f?Vec3{0,1,0}:Vec3{0,0,1});camera.m[12]*=50;camera.m[13]*=50;camera.m[14]*=50;
                std::array<std::array<Mat4,3>,2> beams{};std::array<Mat4,2> plumes{};
                auto render=[&](bool on){a.settings.sceneryLights=on;glViewport(0,0,size,size);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glActiveTexture(GL_TEXTURE0);glUseProgram(a.shaderProgram);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);a.fog.set(a.courseEnvironment.fog(),.5f);a.lighting.set();glClearColor(.1f,.1f,.15f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(camera)*uniformScale(50);a.drawRaceWorld(pv,camera,fov,50,Vec3{camera.m[12]/50,camera.m[13]/50,camera.m[14]/50},1,beams,plumes,0);
                    std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
                };
                const auto on=render(true),off=render(false);uint64_t changed=0;for(size_t i=0;i<on.size();i+=4)changed+=!std::equal(on.begin()+i,on.begin()+i+3,off.begin()+i);++views;changedViews+=changed>0;changedPixels+=changed;
                if(changed&&!firstSaved){firstSaved=1;std::ofstream image(output+"/light-view.ppm",std::ios::binary);image<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)image.write((const char*)&on[(y*size+x)*4],3);}
                require(glGetError()==GL_NO_ERROR,"Authored light view GLES error");
            }
        }a.settings.sceneryLights=true;std::cout<<"LIGHT_VIEWS model="<<model<<" views="<<views<<" changed_views="<<changedViews<<" changed_pixels="<<changedPixels<<'\n';require(changedViews>0,"No actual authored lights visible from nearby views");return 0;
    }
    static int weatherOnly(const std::string &exe,const std::string &assets,const std::string &output) {
        ANativeActivity activity{};activity.internalDataPath=output.c_str();android_app host{};host.activity=&activity;
        App a(&host);a.initGL();a.loaded=a.driving=a.focused=true;a.menu=false;
        a.weatherRules=readWeatherRules(exe);a.weatherConfig=originalCourseWeather(a.weatherRules,1,2);a.weather.setup(a.weatherConfig);
        const auto asset=weatherAsset(loadSunFlareArtwork(assets+"/out_spriteblock.bin").textures[1]);while(a.weatherPart.uploadNext(asset)){}
        constexpr int width=640,height=480;GLuint fbo,colour;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
        const auto depth=createSunDepthTexture(width,height);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Weather FBO incomplete");
        const Mat4 camera;const WeatherLens lens{1,1};const auto view=weatherView(camera,50);
        for(auto &p:a.weather.particles)p.sprite=-1;
        for(unsigned i=0;i<2;++i){auto &p=a.weather.particles[i];p.sprite=81+i;p.state=1;p.position={i?.6f:-.6f,10.f+4*i,.2f};const auto q=projectWeather(p.position,view,lens);p.screen={q.x,q.y};}
        a.updateWeather(0,camera,50,lens);require(a.weatherPart.meshes[0].count==12,"Two weather quads not uploaded");
        const auto seed=a.weatherRandom.state;const auto position=a.weather.particles[0].position;
        auto capture=[&](unsigned eye,bool blocked){
            glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearDepthf(blocked?0:1);glClearColor(.04f,.08f,.12f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glEnable(GL_DEPTH_TEST);glDisable(GL_BLEND);
            glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);glUniform1f(a.brightnessLocation,1);a.fog.set({});a.lighting.set();
            const XrFovf fov{-.8f+.02f*eye,.8f+.02f*eye,.8f,-.8f};const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});
            a.drawWeather(projection(fov,2000)*inverseRigid(eyeCamera)*uniformScale(50));
            GLboolean writes;glGetBooleanv(GL_DEPTH_WRITEMASK,&writes);require(writes&&glIsEnabled(GL_DEPTH_TEST)&&!glIsEnabled(GL_BLEND),"Weather draw leaked depth/blend state");
            std::vector<uint8_t> pixels(width*height*4);glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());require(glGetError()==GL_NO_ERROR,"Weather GLES error");return pixels;
        };
        std::array<std::vector<uint8_t>,2> clear;unsigned changed=0;
        for(unsigned eye=0;eye<2;++eye){clear[eye]=capture(eye,false);const auto hidden=capture(eye,true);
            unsigned pixels=0;for(size_t i=0;i<hidden.size();i+=4){require(std::equal(hidden.begin(),hidden.begin()+4,hidden.begin()+i),"Geometry did not hide weather");pixels+=!std::equal(clear[eye].begin()+i,clear[eye].begin()+i+4,hidden.begin()+i);}require(pixels>30,"Weather artwork invisible");changed+=pixels;
            a.settings.weatherEffects=false;require(capture(eye,false)==hidden,"Weather off switch still drew particles");a.settings.weatherEffects=true;
            std::ofstream image(output+"/weather-eye-"+std::to_string(eye)+".ppm",std::ios::binary);image<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int y=height-1;y>=0;--y)for(int x=0;x<width;++x)image.write((char*)&clear[eye][(y*width+x)*4],3);
        }
        require(clear[0]!=clear[1],"Weather eyes lost tracked/asymmetric projections");
        require(a.weatherRandom.state==seed&&length(a.weather.particles[0].position-position)==0,"Eye rendering advanced the shared weather pool");
        a.menu=true;a.updateWeather(1,camera,50,lens);require(a.weatherRandom.state==seed&&capture(0,false)==clear[0],"Paused weather moved");a.menu=false;
        a.weather.region(0x800);a.updateWeather(1.f/120,camera,50,lens);require(a.weatherPart.meshes[0].count==0,"Sheltered region retained weather geometry");
        a.weather.region(0);a.activeMirrored=true;a.weather.particles[0].state=1;a.weather.particles[0].position={0,10,0};a.weather.particles[0].screen={320,240};a.updateWeather(.01f,camera,50,lens);require(a.weather.particles[0].position.x>0,"Mirrored weather wind did not reflect");
        std::cout<<"PASS shared App weather upload/draw,owned artwork,two asymmetric eyes,solid-depth occlusion,off switch,shared simulation,pause,sheltered region and mirrored wind;changed_pixels="<<changed<<'\n';
        a.weatherPart.clear();glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&colour);glDeleteTextures(1,&depth);return 0;
    }
    static void dashboardAsyncChecks(App &a) {
        auto pixels=[&]{
            GLint saved=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&saved);GLuint fbo;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,a.dashboardTexture,0);
            require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Dashboard texture framebuffer incomplete");
            std::vector<uint8_t> result(1024*512*4);glReadPixels(0,0,1024,512,GL_RGBA,GL_UNSIGNED_BYTE,result.data());
            glBindFramebuffer(GL_FRAMEBUFFER,GLuint(saved));glDeleteFramebuffers(1,&fbo);return result;
        };
        const auto before=pixels();std::promise<Texture> delayed;
        a.dashboardJob=delayed.get_future();a.dashboardJobKey=a.dashboardKey();
        require(!a.pollDashboard()&&a.dashboardJob.valid(),"Pending dashboard blocked or published early");
        a.updateDashboard();require(a.dashboardJob.valid()&&pixels()==before,"Pending dashboard was replaced or modified pixels");
        ++a.dashboardGeneration;delayed.set_value(renderDashboard(DashboardState{}));
        require(!a.pollDashboard()&&!a.dashboardJob.valid()&&pixels()==before,"Stale dashboard replaced current texture");
        const auto expected=renderDashboard(a.dashboardState()).rgba;
        a.updateDashboard();const float speed=a.vehicle->speed;a.vehicle->speed=speed+123;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!a.pollDashboard()){require(a.dashboardJob.valid()&&std::chrono::steady_clock::now()<deadline,"Current dashboard worker did not publish");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        a.vehicle->speed=speed;
        require(pixels()==expected,"Async dashboard snapshot/upload changed pixels");
        require(glGetError()==GL_NO_ERROR,"Dashboard async GLES error");
        std::cout<<"DASHBOARD_ASYNC_CHECKS pending=1 stale=1 exact_pixels=1 immutable_snapshot=1\n";
    }
    static void moving(App &a,const std::string &exe,const std::string &assets,const std::string &output,
                       unsigned model,unsigned seconds,int size,const PodModel &pod,bool stressEffects,bool fullRace,bool sunView) {
        auto uploadPart=[](GpuPart &gpu,const Track &part){while(gpu.uploadNext(part)){};};
        auto models=Bytes::read(assets+"/out_modelblock.bin"),textureBlock=Bytes::read(assets+"/out_textureblock.bin");
        a.activePilot=0;a.seatedEye=pod.seatedEye;a.seatLift=pod.seatLift;
        a.binderAnchor=readEnergyBinderAttachment(exe,0);a.plumeProfile=readEnginePlumeProfile(exe,0);
        a.plumes=pod.plumes;
        for(unsigned side=0;side<2;++side)uploadPart(a.plumeParts[side],pod.plumes[side].geometry);
        a.smokeAsset=parseSmokeAsset(models.asset(147,2,1),textureBlock);uploadPart(a.smokePart,a.smokeAsset);
        if(!a.smokeAsset.meshes.empty())for(auto &side:a.smokeMaterials)for(auto &material:side)material=a.smokeAsset.meshes[0].effect;
        a.scrapeAsset=parseScrapeAsset(models.asset(49,2,1),textureBlock);uploadPart(a.scrapePart,a.scrapeAsset.geometry);
        a.scrapeWidth=pod.scrapeWidth;
        auto debris=parseFireballAsset(models.asset(318,2,1),textureBlock);
        for(unsigned pilot=0;pilot<23;++pilot) {
            const auto ids=readPodModelIds(exe,pilot);
            auto material=pilot==0?mergeAlternateModel(models.asset(ids.detailed,2,1),models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)):models.asset(ids.opponent,2,1);
            a.fireballPalettes[pilot]=appendFireballMaterials(debris,material,textureBlock,pilot==0?1:0);
        }
        uploadPart(a.fireballPart,debris.geometry);a.fireball.load(std::move(debris));
        a.trackEvents.breakEffect=[&](const TrackTrigger &trigger,const TrackTriggerActor &actor){a.obstacleEffects.start(trigger,actor);};
        a.trackEvents.placedEffect=[&](const TrackTrigger &trigger){return a.obstacleEffects.startPlaced(trigger,trackEffectTargetTransform(a.track,trigger.target));};
        a.trackEvents.quakeEffect=[&](const TrackTrigger &trigger,bool begin){a.obstacleEffects.quake(trigger,begin?trackFirstMeshCenter(a.track,trigger.target):Vec3{},begin);};
        a.trackEvents.replacementEffect=[&](const TrackTrigger &trigger,Vec3 movement){a.obstacleEffects.replace(trigger,movement);};
        a.obstacleEffects.consumed=[&](uint32_t source){a.trackEvents.created.erase(source);};
        a.obstacleEffects.rearm=[&](uint32_t source){a.trackEvents.disabled.erase(source);a.trackEvents.created.erase(source);};
        a.collision->globalTriggers=a.trackEvents.specialHead!=0;
        a.collision->trigger=[&](uint32_t mesh,Vec3 current,Vec3 previous,float speed,bool local,unsigned lap,const TrackImpactCallback &impact,const TrackTriggerActor &actor){a.trackEvents.process(a.track,mesh,current,previous,speed,local,lap,impact,actor);};
        a.trackEvents.randomizeLapGates(a.track,a.raceField->raceRandom());
        for(unsigned slot=0;slot<a.raceField->size();++slot) {
            const unsigned pilot=a.raceField->roster()[slot].pilot;
            a.raceField->setFireballHandler(slot,[&,slot,pilot](int engine,Vec3 anchor,float scale,OriginalRandom &random){
                std::array<Vec3,3> anchors{};anchors.at(engine)=anchor;
                if(a.fireball.spawn(int(slot),engine,anchors,{},scale,random,a.fireballPalettes.at(pilot)))
                    for(unsigned i=0;i<a.fireballPart.meshes.size();++i){const auto material=a.fireball.materialForMesh(i);auto &mesh=a.fireballPart.meshes[i];mesh.texture=material.texture;mesh.visibleFaces=material.visibleFaces;mesh.effect=material.effect;mesh.textureMirror=material.textureMirror;}
            });
            a.raceField->setTrackFireHandler(slot,[&](const RouteCursor &cursor,float speed,OriginalRandom &random){a.trackFire.schedule(speed,random,[&](float offset){return routePoseAtOffset(a.track.route,cursor,offset).position;});});
        }
        updateOriginalBinderIgnition(a.binderIgnition,1000,0,a.vehicle->motionState().speed.flags0,0);
        // RQ_RIVALS loads the detailed rival pods that the live race draws nearby.
        if(std::getenv("RQ_RIVALS")) {
            for(auto &visual:a.detailedOpponents)visual.clear();
            a.detailedOpponents.clear();a.detailedOpponents.resize(a.raceField->size());
            for(unsigned slot=1;slot<a.raceField->size();++slot) {
                auto &visual=a.detailedOpponents[slot];const unsigned pilot=a.raceField->roster()[slot].pilot;const auto ids=readPodModelIds(exe,pilot);
                visual.available=true;visual.pilot=pilot;
                visual.pod=parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),models.asset(ids.alternate,2,1),models.asset(ids.alternate,2,0)),textureBlock);
                visual.cables=preparePlayerPodCables(exe,pilot,visual.pod);visual.motion=preparePlayerPodMotion(exe,pilot,visual.pod);
                visual.plumeProfile=readEnginePlumeProfile(exe,pilot);visual.exhaustRandom.state=0x2750250u+slot*0x10001u+pilot;
                // RQ_JOIN joins their pieces like the live loader; RQ_COMPARE_JOIN keeps both.
                static const bool join=std::getenv("RQ_JOIN")!=nullptr;size_t before=0,saved=0,nodes=0;
                for(auto *part:{&visual.pod.rightEngine,&visual.pod.leftEngine,&visual.pod.cockpit,&visual.pod.rightSecondaryEngine,&visual.pod.leftSecondaryEngine}){before+=part->meshes.size();nodes+=part->transformNodes.size();if(join)saved+=joinPodMeshes(*part);}
                std::set<int> anchors;size_t blended=0,textures=0;for(auto *part:{&visual.pod.rightEngine,&visual.pod.leftEngine,&visual.pod.cockpit,&visual.pod.rightSecondaryEngine,&visual.pod.leftSecondaryEngine}){textures+=part->textures.size();for(const auto &mesh:part->meshes){blended+=!joinableMesh(mesh);anchors.insert(int(part-&visual.pod.rightEngine)*1000+meshMotion(*part,mesh).anchor);}}
                std::cout<<"RIVAL_PIECES slot="<<slot<<" pilot="<<pilot<<" pieces="<<before<<" after="<<before-saved<<" separate="<<blended<<" textures="<<textures<<" anchors="<<anchors.size()<<" nodes="<<nodes<<'\n';
                const Track *sources[]{&visual.pod.rightEngine,&visual.pod.leftEngine,&visual.pod.cockpit,&visual.pod.rightSecondaryEngine,&visual.pod.leftSecondaryEngine};
                for(unsigned i=0;i<5;++i)uploadPart(visual.parts[i],*sources[i]);
                for(unsigned i=0;i<3;++i)uploadPart(visual.shadows[i],visual.pod.shadows[i]);
                for(unsigned i=0;i<2;++i)uploadPart(visual.plumeParts[i],visual.pod.plumes[i].geometry);
                visual.motion.reset(a.raceField->vehicle(slot).animationInput());visual.cables.update(0,visual.motion.parts);
                for(unsigned i=0;i<4;++i)if(!visual.cables.meshes[i].vertices.empty())visual.cableMeshes[i]=upload(visual.cables.meshes[i]);
            }
        }
        dashboardAsyncChecks(a);
        require(a.gpuTimer.available(),"GPU timer unsupported");
        const XrFovf fov{-.85f,.8f,.82f,-.78f};constexpr double dt=1./120;
        TrackQueries world(*a.collision);
        std::vector<double> simulation,presentation,submission,total;
        unsigned plumeFrames=0,smokeFrames=0,scrapeFrames=0,fireballFrames=0,comparisons=0,overBudget=0;
        unsigned stressFireballs=0,stressSmokeRequests=0,peakSmokeParticles=0;OriginalRandom stressRandom;stressRandom.state=0x13572468;
        unsigned framesRun=0,sampledPairs=0,previousLaps=0,lapSamples=0;
        unsigned sunFrames=0,skyHiddenFrames=0,weatherFrames=0,weatherBlockedFrames=0,peakWeatherQuads=0;
        unsigned lightFrames=0,peakLightCandidates=0,lightChecks=0,lightChangedEyes=0;
        if(sunView)require(!a.courseSuns.empty(),"Sun-view diagnostic requires a course with a sun");
        uint64_t timerSamples=0,timerSkipped=0,timerDisjoint=0;
        double travelled=0;Vec3 previous=a.vehicle->position;
        auto milliseconds=[](auto since){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-since).count();};
        auto stats=[](const std::vector<double> &values){auto sorted=values;std::sort(sorted.begin(),sorted.end());double sum=0;for(auto value:values)sum+=value;return std::array<double,3>{sum/values.size(),sorted[size_t(.95*(sorted.size()-1))],sorted.back()};};
        auto capture=[&]{std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;};
        auto savePicture=[&](unsigned frame){const auto pixels=capture();std::ofstream out(output+"/race-moving-"+std::to_string(frame/120)+".ppm",std::ios::binary);out<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&pixels[(y*size+x)*4],3);};
        std::cout<<(fullRace?"FULL_RACE_CONFIG ":"MOVING_CONFIG ")<<"model="<<model<<" frames="<<seconds*120<<" hz=120 width="<<size<<" height="<<size<<" msaa=0 racers=12 all_ai=1 presentation_slot=0 stress_effects="<<stressEffects<<" mirror="<<a.activeMirrored<<" sun_view="<<sunView<<'\n';
        if(fullRace)std::cout<<"SCOPE Complete three-lap all-AI simulation with shared visual/effect updates each120Hz step;stereo draw once per simulated second and lap/finish boundaries. Unpaced,sampled rendering is functional coverage,not frame-budget,thermal or120fps evidence. No live local controls/recovery camera,audio/voices or OpenXR/compositor.\n";
        std::cout<<"SCOPE Shared App geometry/placement/UV/pod visuals/draw,real RaceField120Hz AI/physics/triggers/effects. QA raw camera and AI ownership;excludes live controls,local recovery view,audio/voices,OpenXR/compositor,exact whole-App RNG order and sustained thermal acceptance. CPU8.33ms work threshold is not display deadline proof.\n";
        if(stressEffects)std::cout<<"STRESS_SCOPE Diagnostic graphics requests use isolated RNG but share original smoke/effect capacity;not a paired deterministic race/RNG replay or a damage-rule test.\n";
        a.gpuTimer.poll();a.gpuTimer.take();
        const bool traceDashboard=!fullRace&&std::getenv("RQ_TRACE_DASHBOARD")!=nullptr;
        const bool ringDashboard=traceDashboard&&std::getenv("RQ_DASHBOARD_RING")!=nullptr;
        std::array<GLuint,3> dashboardRing{a.dashboardTexture,0,0};unsigned dashboardRingIndex=0;
        if(ringDashboard) {
            const auto initial=renderDashboard(a.dashboardState());
            dashboardRing[1]=uploadTexture(initial);dashboardRing[2]=uploadTexture(initial);
            std::cout<<"DASHBOARD_RING textures=3 diagnostic_only=1\n";
        }
        auto pollDashboard=[&] {
            if(!ringDashboard||!a.dashboardJob.valid()||a.dashboardJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready||a.dashboardJobKey!=a.dashboardKey())return a.pollDashboard();
            const auto previous=a.dashboardTexture;const unsigned next=(dashboardRingIndex+1)%3;
            a.dashboardTexture=dashboardRing[next];
            if(a.pollDashboard()){dashboardRingIndex=next;return true;}
            a.dashboardTexture=previous;return false;
        };
        bool smooth=std::getenv("RQ_SMOOTH")!=nullptr;
        unsigned variant=0;std::array<std::array<double,3>,11> ablation{};
        // Compare the sun, and the depth it reads, with and without antialiasing.
        const bool compareSmooth=std::getenv("RQ_COMPARE_SMOOTH")!=nullptr;
        if(compareSmooth&&std::getenv("RQ_REPEAT_SOLID"))repeatSolid=unsigned(std::stoul(std::getenv("RQ_REPEAT_SOLID")));
        if(compareSmooth&&std::getenv("RQ_FLUSH_EVERY"))flushEvery=unsigned(std::stoul(std::getenv("RQ_FLUSH_EVERY")));
        const int eyeSize=compareSmooth?int(size*Settings{}.scale):size;
        std::function<void(GLuint,GLuint)> inspectDepth;std::vector<uint8_t> inspected;
        unsigned smoothChecks=0,smoothDepthFailures=0,smoothSunFailures=0,hiddenSuns=0;
        GLuint inspectProgram=0,inspectTexture=0;
        if(compareSmooth) {
            auto shader=[](GLenum type,const char *text){const auto s=glCreateShader(type);glShaderSource(s,1,&text,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);require(ok,"Depth inspection shader failed");return s;};
            inspectProgram=glCreateProgram();
            glAttachShader(inspectProgram,shader(GL_VERTEX_SHADER,"#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}"));
            glAttachShader(inspectProgram,shader(GL_FRAGMENT_SHADER,"#version 300 es\nprecision highp float;uniform highp sampler2D depth;out vec4 p;void main(){float d=texelFetch(depth,ivec2(gl_FragCoord.xy),0).r;p=vec4(d<1.?1.:0.,d,0.,1.);}"));
            glLinkProgram(inspectProgram);GLint ok=0;glGetProgramiv(inspectProgram,GL_LINK_STATUS,&ok);require(ok,"Depth inspection link failed");
            GLint old=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glGenTextures(1,&inspectTexture);glBindTexture(GL_TEXTURE_2D,inspectTexture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glBindTexture(GL_TEXTURE_2D,old);
        }
        auto readDepth=[&](GLuint colour,GLuint depth) {
            GLint oldProgram=0,oldTexture=0,oldArray=0;glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTexture);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&oldArray);
            const bool blend=glIsEnabled(GL_BLEND);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,inspectTexture,0);
            glUseProgram(inspectProgram);glBindTexture(GL_TEXTURE_2D,depth);GLuint array=0;glGenVertexArrays(1,&array);glBindVertexArray(array);glDrawArrays(GL_TRIANGLES,0,3);glBindVertexArray(oldArray);glDeleteVertexArrays(1,&array);
            inspected=capture();
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
            glUseProgram(oldProgram);glBindTexture(GL_TEXTURE_2D,oldTexture);if(blend)glEnable(GL_BLEND);glEnable(GL_DEPTH_TEST);
        };
        for(unsigned frame=0;frame<seconds*120;++frame) {
            framesRun=frame+1;
            const auto begin=std::chrono::steady_clock::now();
            glUseProgram(a.shaderProgram);a.advanceRaceGeometry(float(dt));
            const auto simStart=std::chrono::steady_clock::now();
            a.trackEvents.tick(dt);a.obstacleEffects.tick(dt);a.trackEvents.tickQuakes(a.track,dt);a.smokePool.tick(dt);
            a.trackFire.tick(a.courseAudio.planet,dt,a.raceField->raceRandom(),[](const OriginalSoundRequest &){},[&](const OriginalSoundRequest &,Vec3 position){a.smokePool.spawn(2,0,5,position,5);});
            updateOriginalBinderIgnition(a.binderIgnition,-2,dt,a.vehicle->motionState().speed.flags0,0);
            if(!a.raceField->step(world,{},dt,{a.vehicle->position}))throw std::runtime_error(a.raceField->error());
            const unsigned laps=a.vehicle->race().score.completedLaps;
            const bool lapChanged=laps!=previousLaps;previousLaps=laps;
            const bool finished=a.raceField->allFinished();
            const bool renderFrame=!fullRace||(frame+1)%120==0||lapChanged||finished;
            for(unsigned slot=0;slot<a.raceField->size();++slot){auto events=a.raceField->takeExplosionSmokeEvents(slot);for(unsigned i=0;i<events.count;++i)spawnOriginalExplosionSmoke(a.smokePool,events.positions[i]);}
            if(stressEffects&&frame%120==60) {
                // QA graphics load only: this RNG never feeds the RaceField.
                for(unsigned engine=1;engine<=2;++engine){spawnOriginalExplosionSmoke(a.smokePool,a.vehicle->engineEffectPosition(engine));++stressSmokeRequests;}
                std::array<Vec3,3> anchors{};anchors[1]=a.vehicle->engineEffectPosition(1);anchors[2]=a.vehicle->engineEffectPosition(2);
                if(a.fireball.spawn(0,1,anchors,{},1,stressRandom,a.fireballPalettes.at(0))) {
                    ++stressFireballs;
                    for(unsigned i=0;i<a.fireballPart.meshes.size();++i){const auto material=a.fireball.materialForMesh(i);auto &mesh=a.fireballPart.meshes[i];mesh.texture=material.texture;mesh.visibleFaces=material.visibleFaces;mesh.effect=material.effect;mesh.textureMirror=material.textureMirror;}
                }
            }
            simulation.push_back(milliseconds(simStart));
            const auto poseStart=std::chrono::steady_clock::now();
            a.placeRaceScenery();a.advanceRaceTextures(float(dt));
            a.driveBody=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
            a.prepareRaceVisuals(float(dt),0);
            // RQ_PACK sprays sparks from every detailed pod, as in a starting pack
            // full of contacts, so their worst case can be timed on any course.
            static const bool pack=std::getenv("RQ_PACK")!=nullptr;
            if(pack)for(size_t slot=0;slot<a.raceField->size();++slot)for(unsigned kind=0;kind<2;++kind) {
                if(slot!=0&&(slot>=a.detailedOpponents.size()||!a.detailedOpponents[slot].available))continue;
                const auto &car=a.raceField->vehicle(slot);
                const Vec3 side=normalize(cross(car.forward,car.up));
                auto contact=originalPodContactSpray(slot==0?car.engineEffectPosition(1+kind):car.position,car.forward,side);if(!kind)contact.size=.4f;auto spray=originalScrapeSpray(contact,a.scrapeLightRandom);
                for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)spray.m[col*4+row]*=kind?2:3;
                a.scrapeVisible[slot][kind]=true;a.scrapeTransforms[slot][kind]=gameTransformToVR(spray);
            }
            if(traceDashboard)dashboardTransfer=&dashboardTransfers.at(frame);
            const auto dashboardStart=std::chrono::steady_clock::now();pollDashboard();
            // The experiment publishes through the ring-aware poll above; a
            // pending job must not publish through updateDashboard's own poll.
            if(frame%12==0&&(!ringDashboard||!a.dashboardJob.valid()))a.updateDashboard();
            const double dashboardMs=milliseconds(dashboardStart);
            if(dashboardTransfer)dashboardTransfer->whole=dashboardMs;
            dashboardTransfer=nullptr;
            updateEnergyBinderAnimation(a.binder,dt);
            for(unsigned i=0;i<a.binderPart.meshes.size();++i)a.binderPart.meshes[i].textureMirror=a.binder.geometry.meshes[i].textureMirror;
            auto camera=Mat4::translation(a.position*50+Vec3{0,a.settings.height,0})*Mat4::yaw(a.yaw+.8f*std::sin(float(frame)*float(dt)*.6f));
            // RQ_FOLLOW watches the pack from behind one racer, like the live follow views.
            static const char *follow=std::getenv("RQ_FOLLOW");static FollowCamera chase;
            if(follow) {
                const auto &car=a.raceField->vehicle(size_t(std::stoul(follow)));const char *mode=std::getenv("RQ_FOLLOW_VIEW");
                const auto seen=chase.update(Vec3{car.position.x*.01f,car.position.z*.01f,-car.position.y*.01f}*50,std::atan2(-car.forward.x,car.forward.y),mode?std::stoi(mode):2,float(dt));
                camera=Mat4::translation(seen.position+Vec3{0,a.settings.height,0})*Mat4::yaw(seen.yaw);
            }
            if(sunView){Vec3 direction=a.courseSuns.front().position+a.courseSuns.back().position;if(a.activeMirrored)direction.x=-direction.x;const auto facing=podBodyPose({},normalize(direction),{0,0,1});for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)camera.m[col*4+row]=facing.m[col*4+row];}
            a.updateWeather(float(dt),camera,50,{std::max(-std::tan(fov.angleLeft),std::tan(fov.angleRight)),std::max(-std::tan(fov.angleDown),std::tan(fov.angleUp))});
            const unsigned weatherQuads=a.weatherPart.meshes.empty()?0:unsigned(a.weatherPart.meshes[0].count/6);
            weatherFrames+=weatherQuads>0;weatherBlockedFrames+=!a.weather.config.enabled;peakWeatherQuads=std::max(peakWeatherQuads,weatherQuads);
            const Vec3 cameraGame=vrToGame(Vec3{camera.m[12]/50,camera.m[13]/50,camera.m[14]/50});
            std::array<std::array<Mat4,3>,2> beams;std::array<Mat4,2> plumes;
            for(unsigned beam=0;beam<2;++beam)if(a.binderPoses[beam].visible){const auto transforms=energyBinderMeshTransforms(a.binder,a.binderPoses[beam],cameraGame);for(unsigned i=0;i<3;++i)beams[beam][i]=gameTransformToVR(transforms[i]);}
            for(unsigned side=0;side<2;++side)if(a.plumePose.visible&(1u<<side))plumes[side]=gameTransformToVR(enginePlumeMeshTransform(a.plumes[side],a.plumePose,side,cameraGame));
            presentation.push_back(milliseconds(poseStart));
            auto render=[&](unsigned eye){
                GLint colour=0,depth=0;
                a.resolveEye();glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&colour);glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depth);
                // RQ_DEPTH_TEXTURE selects the depth storage used up to build 214.
                static const bool depthTexture=std::getenv("RQ_DEPTH_TEXTURE")!=nullptr;a.smoothWorld=false;
                if(smooth&&variant!=6)require(depthTexture?a.smoothEye(GLuint(colour),GLuint(depth)):a.beginSmoothWorld(GLuint(colour),GLuint(depth),size,size),"Antialiasing unavailable");
                // The live app draws into a scissored part of a larger eye image.
                const int drawn=variant==10?eyeSize/2:eyeSize;glViewport(0,0,drawn,drawn);glScissor(0,0,drawn,drawn);if(compareSmooth||variant==10)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);
                const auto clear=a.courseEnvironment.background;glClearColor(clear.x,clear.y,clear.z,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                glUniform1f(a.brightnessLocation,1);a.fog.set(a.courseEnvironment.fog(),.5f);a.lighting.set();
                const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});const Vec3 cam{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50};
                const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(eyeCamera)*uniformScale(50);
                // RQ_ONEPASS draws like the live app, with the previous frame's sun counts.
                static const bool onePass=std::getenv("RQ_ONEPASS")!=nullptr;
                a.raceEye=(onePass||variant==3)&&variant!=12?int(eye):-1;
                a.drawRaceWorld(pv,eyeCamera,fov,50,cam,1,beams,plumes,0);
                if(inspectDepth)inspectDepth(GLuint(colour),GLuint(depth));
                // Stand in for the live controller pass that follows the world.
                if(smooth&&(variant!=5||std::getenv("RQ_PARTS")))a.smoothEye(GLuint(colour),GLuint(depth));
                a.draw(a.dashboardMesh,a.dashboardTexture,projection(fov)*Mat4::translation({0,-.3f,-.8f}));
                const GLenum unusedDepth=GL_DEPTH_ATTACHMENT;glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&unusedDepth);
            };
            // RQ_ABLATE leaves out one cost per frame in turn, so every variant sees the same race.
            static const bool ablate=std::getenv("RQ_ABLATE")!=nullptr;const auto normal=a.settings;
            // RQ_PARTS leaves out parts of the pack instead.
            static const bool parts=std::getenv("RQ_PARTS")!=nullptr;
            std::vector<unsigned> plumeMask;std::vector<GpuMesh> scenery;std::vector<std::vector<GLuint>> cables;auto field=decltype(a.opponentParts){};
            if(ablate&&parts) {
                variant=frame%11;auto &s=a.settings;
                if(variant==1)for(auto &v:a.detailedOpponents){plumeMask.push_back(v.plumePose.visible);v.plumePose.visible=0;}
                if(variant==2)s.dynamicVehicleShadows=false;
                if(variant==3)s.podReflections=false;
                if(variant==4)for(auto &v:a.detailedOpponents){cables.emplace_back();for(auto &c:v.cableMeshes){cables.back().push_back(c.vao);c.vao=0;}}
                if(variant==5){s.animatedRivals=false;s.dynamicVehicleShadows=false;field.resize(a.opponentParts.size());std::swap(field,a.opponentParts);}
                if(variant==7){s.animatedRivals=false;s.fullRivalDetail=false;}
                if(variant==8){s.sunEffects=false;s.sceneryLights=false;}
                if(variant==9)std::swap(scenery,a.meshes);
            } else if(ablate) {
                variant=frame%11;auto &s=a.settings;if(pack&&variant==8)a.scrapeVisible={};
                if(variant==1||variant==4||variant==5)s.sunEffects=false;
                if(variant==2||variant==4||variant==5)s.sceneryLights=false;
                if(variant==7){s.dynamicVehicleShadows=false;s.podReflections=false;}
                if(variant==8&&!pack)s.fullSceneryDistance=false;
                if(variant==9){s.animatedRivals=false;s.fullRivalDetail=false;}
            }
            const auto submitStart=std::chrono::steady_clock::now();double drawMs=0;
            if(renderFrame) {
                if(!ablate||variant==3||parts)a.overlaySeen.nextFrame();if(parts&&variant==0)drawCalls=triangles=0;
                a.gpuTimer.beginFrame();
                for(unsigned eye=0;eye<2;++eye){a.gpuTimer.beginEye(eye);render(eye);a.gpuTimer.endEye();glFlush();}
                a.gpuTimer.endFrame();++sampledPairs;
                // Timer queries miss work outside them, so optionally time each whole frame.
                static const bool finish=std::getenv("RQ_FINISH")!=nullptr;drawMs=milliseconds(submitStart);if(finish)glFinish();
                sunFrames+=a.lastSunDrawCount>0;skyHiddenFrames+=!a.courseEnvironment.skyVisible();
                lightFrames+=a.lastLightCandidateCount>0;peakLightCandidates=std::max(peakLightCandidates,a.lastLightCandidateCount);
            }
            if(ablate&&parts) {
                if(variant==1)for(size_t i=0;i<plumeMask.size();++i)a.detailedOpponents[i].plumePose.visible=plumeMask[i];
                if(variant==4)for(size_t i=0;i<cables.size();++i){size_t n=0;for(auto &c:a.detailedOpponents[i].cableMeshes)c.vao=cables[i][n++];}
                if(variant==5)std::swap(field,a.opponentParts);
                if(variant==9)std::swap(scenery,a.meshes);
                if(variant==0&&frame%55==0){if(follow){const auto &car=a.raceField->vehicle(size_t(std::stoul(follow)));std::cout<<"FOLLOW car="<<car.position.x<<','<<car.position.y<<','<<car.position.z<<" forward="<<car.forward.x<<','<<car.forward.y<<','<<car.forward.z<<" camera="<<camera.m[12]/50<<','<<camera.m[13]/50<<','<<camera.m[14]/50<<" seat="<<a.position.x<<','<<a.position.y<<','<<a.position.z<<" seat_yaw="<<a.yaw<<" car0_forward="<<a.vehicle->forward.x<<','<<a.vehicle->forward.y<<','<<a.vehicle->forward.z<<" car0="<<a.vehicle->position.x<<','<<a.vehicle->position.y<<','<<a.vehicle->position.z<<" speed="<<car.speed<<'\n';}unsigned flames=0,detailed=0;for(const auto &v:a.detailedOpponents){detailed+=v.available&&v.motion.initialized;flames+=(v.plumePose.visible&1)+(v.plumePose.visible>>1&1);}std::cout<<"PACK frame="<<frame<<" draws="<<drawCalls<<" triangles="<<triangles<<" plumes="<<flames<<" detailed="<<detailed<<'\n';}
            }
            if(ablate) {
                auto &sum=ablation[variant];sum[0]+=milliseconds(submitStart);sum[1]+=drawMs;++sum[2];
                a.settings=normal;variant=0;
                if((frame+1)%(parts?240:600)==0){for(unsigned v=0;v<11;++v)std::cout<<"ABLATE second="<<(frame+1)/120<<" progress="<<a.vehicle->lapProgress<<" speed="<<a.vehicle->speed<<" variant="<<v<<" whole_ms="<<ablation[v][0]/ablation[v][2]<<" draw_ms="<<ablation[v][1]/ablation[v][2]<<" frames="<<ablation[v][2]<<'\n';std::cout<<std::flush;ablation={};}
            }
            submission.push_back(milliseconds(submitStart));total.push_back(milliseconds(begin));overBudget+=total.back()>1000./120;
            if(!fullRace&&total.back()>1000./120)std::cout<<"MOVING_SPIKE model="<<model<<" frame="<<frame+1<<" cpu_ms="<<total.back()<<" simulation_ms="<<simulation.back()<<" presentation_ms="<<presentation.back()<<" submission_ms="<<submission.back()<<" dashboard_ms="<<dashboardMs<<" geometry_and_other_ms="<<total.back()-simulation.back()-presentation.back()-submission.back()<<'\n';
            travelled+=length(a.vehicle->position-previous);previous=a.vehicle->position;
            require(std::isfinite(previous.x)&&std::isfinite(previous.y)&&std::isfinite(previous.z),"Nonfinite moving racer");
            plumeFrames+=a.plumePose.visible!=0;fireballFrames+=a.fireball.state.visible;
            bool smoke=false,scrape=false;for(const auto &side:a.smokeParticles)for(const auto &p:side)smoke|=p.visible;for(const auto &slot:a.scrapeVisible)for(bool p:slot)scrape|=p;
            unsigned visibleSmoke=0;for(const auto &side:a.smokeParticles)for(const auto &particle:side)visibleSmoke+=particle.visible;
            peakSmokeParticles=std::max(peakSmokeParticles,visibleSmoke);
            smokeFrames+=smoke;scrapeFrames+=scrape;
            a.gpuTimer.poll();
            if((frame+1)%120==0) {
                const auto gpu=a.gpuTimer.take();const auto cpu=stats(total),sim=stats(simulation),pose=stats(presentation),submit=stats(submission);
                timerSamples+=gpu.samples;timerSkipped+=gpu.skipped;timerDisjoint+=gpu.disjoint;
                if(!fullRace)std::cout<<"MOVING_WINDOW model="<<model<<" frame="<<frame+1<<" samples="<<gpu.samples<<" disjoint="<<gpu.disjoint<<" skipped="<<gpu.skipped<<" gpu_mean_ms="<<gpu.averageMs()<<" gpu_p95_ms="<<gpu.p95Ms<<" gpu_max_ms="<<gpu.maximumMs<<" cpu_mean_ms="<<cpu[0]<<" cpu_p95_ms="<<cpu[1]<<" cpu_max_ms="<<cpu[2]<<" sim_mean_ms="<<sim[0]<<" pose_mean_ms="<<pose[0]<<" submit_mean_ms="<<submit[0]<<" over_cpu_budget="<<overBudget<<'\n'<<std::flush;
                else if((frame+1)%1200==0)std::cout<<"FULL_RACE_PROGRESS model="<<model<<" frame="<<frame+1<<" laps="<<laps<<" sampled_pairs="<<sampledPairs<<" exact_eye_comparisons="<<comparisons<<'\n'<<std::flush;
                simulation.clear();presentation.clear();submission.clear();total.clear();overBudget=0;
            }
            if(fullRace?((frame+1)%1200==0||lapChanged||finished):frame%240==239) {
                std::vector<std::array<bool,2>> valid(a.opponentParts.size());for(unsigned slot=0;slot<a.opponentParts.size();++slot)for(unsigned lod=0;lod<2;++lod)valid[slot][lod]=a.opponentParts[slot][lod].boundsValid;
                for(unsigned eye=0;eye<2;++eye){for(auto &pair:a.opponentParts)for(auto &part:pair)part.boundsValid=false;render(eye);const auto reference=capture();for(unsigned slot=0;slot<a.opponentParts.size();++slot)for(unsigned lod=0;lod<2;++lod)a.opponentParts[slot][lod].boundsValid=valid[slot][lod];render(eye);const auto bounded=capture();require(bounded==reference,"Moving opponent culling changed pixels");++comparisons;
                    if(a.settings.sceneryLights&&a.lastLightCandidateCount){a.settings.sceneryLights=false;render(eye);++lightChecks;lightChangedEyes+=capture()!=bounded;a.settings.sceneryLights=true;render(eye);}
                }
            }
            // RQ_COMPARE_ONEPASS checks suns and lights drawn inside the pass against the
            // depth-reading version of the same view, and how far a missing sun would be off.
            static const bool compareOnePass=std::getenv("RQ_COMPARE_ONEPASS")!=nullptr;
            if(compareOnePass&&frame%60==59)for(unsigned eye=0;eye<2;++eye) {
                const auto normal=a.settings;std::array<std::vector<uint8_t>,3> images;
                variant=12;render(eye);images[0]=capture();
                variant=3;for(unsigned pass=0;pass<2;++pass){glFlush();a.overlaySeen.nextFrame();render(eye);}images[1]=capture();const unsigned suns=a.lastSunDrawCount,lights=a.lastLightCandidateCount;
                a.settings.sunEffects=a.settings.sceneryLights=false;render(eye);images[2]=capture();a.settings=normal;variant=0;
                std::array<unsigned,2> changed{};int worst=0;
                for(size_t i=0;i<images[0].size();i+=4){int one=0,none=0;for(unsigned c=0;c<3;++c){one=std::max(one,std::abs(int(images[0][i+c])-int(images[1][i+c])));none=std::max(none,std::abs(int(images[0][i+c])-int(images[2][i+c])));}worst=std::max(worst,one);changed[0]+=one>8;changed[1]+=none>8;}
                {
                    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);glBindBuffer(GL_UNIFORM_BUFFER,a.overlaySeen.earlier());
                    if(const auto *seen=static_cast<const GLuint *>(glMapBufferRange(GL_UNIFORM_BUFFER,0,192,GL_MAP_READ_BIT))){std::cout<<"ONEPASS_COUNTS";for(unsigned slot=0;slot<2;++slot)std::cout<<" sun"<<slot<<"="<<seen[slot]<<" area"<<slot<<"="<<a.overlaySeen.earlierArea(slot);std::cout<<" gl_error="<<glGetError()<<std::endl;}
                    glUnmapBuffer(GL_UNIFORM_BUFFER);glBindBuffer(GL_UNIFORM_BUFFER,0);
                }
                std::cout<<"ONEPASS_COMPARE frame="<<frame+1<<" eye="<<eye<<" changed="<<changed[0]<<" effect_pixels="<<changed[1]<<" worst="<<worst<<" suns="<<suns<<" lights="<<lights<<std::endl;
                if(changed[0]>2000&&frame<2400)for(unsigned picture=0;picture<2;++picture){std::ofstream out(output+"/onepass-"+std::to_string(frame+1)+"-"+std::to_string(eye)+(picture?"-new":"-old")+".ppm",std::ios::binary);out<<"P6\n"<<size<<" "<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&images[picture][(y*size+x)*4],3);}
            }
            if(compareSmooth&&(frame%120==119||(frame>=1320&&frame%30==29)))for(unsigned eye=0;eye<2;++eye) {
                std::array<std::vector<uint8_t>,2> images,depths,sunless;std::array<unsigned,2> sunPixels{};
                auto timed=[&]{a.gpuTimer.beginFrame();a.gpuTimer.beginEye(eye);render(eye);a.gpuTimer.endEye();glFlush();a.gpuTimer.endFrame();};
                for(unsigned mode=0;mode<2;++mode) {
                    smooth=mode!=0;
                    timed();images[mode]=capture();
                    inspectDepth=readDepth;timed();inspectDepth=nullptr;depths[mode]=inspected;
                    a.settings.sunEffects=false;timed();sunless[mode]=capture();const auto &without=sunless[mode];a.settings.sunEffects=true;
                    for(size_t i=0;i<without.size();i+=4){int change=0;for(unsigned c=0;c<3;++c)change+=std::abs(int(without[i+c])-int(images[mode][i+c]));sunPixels[mode]+=change>12;}
                }
                unsigned solid=0,wrong=0;for(size_t i=0;i<depths[0].size();i+=4){if(int(i/4)%size>=eyeSize||int(i/4)/size>=eyeSize)continue;solid+=depths[0][i]>127;wrong+=(depths[0][i]>127)!=(depths[1][i]>127);}
                // Smoothed edges alone differ in about one pixel in two hundred.
                unsigned changed=0;for(size_t i=0;i<images[0].size();i+=4){int change=0;for(unsigned c=0;c<3;++c)change+=std::abs(int(images[0][i+c])-int(images[1][i+c]));changed+=change>12;}
                // Splitting a pass between coplanar pod layers can also lighten the hood, so
                // forced splits allow for that much; a wrong sun changes far more.
                const unsigned area=unsigned(eyeSize*eyeSize),limit=flushEvery?area/12:area/50;const bool depthBad=wrong>area/50,sunBad=changed>limit;
                ++smoothChecks;smoothDepthFailures+=depthBad;smoothSunFailures+=sunBad;hiddenSuns+=sunPixels[0]<area/1000;
                drawCalls=triangles=0;render(eye);std::cout<<"SMOOTH_COMPARE frame="<<frame+1<<" draws="<<drawCalls<<" triangles="<<triangles<<" eye="<<eye<<" solid="<<solid<<" depth_mismatch="<<wrong<<" sun_pixels_plain="<<sunPixels[0]<<" sun_pixels_smooth="<<sunPixels[1]<<" picture_mismatch="<<changed<<" limit="<<limit<<" ok="<<!(depthBad||sunBad)<<'\n'<<std::flush;
                if(sunBad&&smoothSunFailures<=4)for(unsigned picture=0;picture<4;++picture){const unsigned mode=picture%2;const auto &pixels=picture<2?images[mode]:sunless[mode];std::ofstream out(output+"/smooth-"+std::to_string(frame+1)+"-"+std::to_string(eye)+(picture<2?"":"-sunless")+(mode?"-on":"-off")+".ppm",std::ios::binary);out<<"P6\n"<<size<<' '<<size<<"\n255\n";for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&pixels[(y*size+x)*4],3);}
                smooth=std::getenv("RQ_SMOOTH")!=nullptr;
            }
            if(fullRace&&lapChanged){++lapSamples;savePicture(frame+1);std::cout<<"FULL_RACE_LAP model="<<model<<" frame="<<frame+1<<" lap="<<laps<<" capture_second="<<(frame+1)/120<<'\n'<<std::flush;}
            else if(!fullRace&&(frame==359||frame==1199))savePicture(frame+1);
            // RQ_PICTURES saves both eyes twice a second, to compare two builds of one race.
            static const bool pictures=std::getenv("RQ_PICTURES")!=nullptr;
            if(pictures&&frame<1200&&frame%60==59)for(unsigned eye=0;eye<2;++eye){render(eye);savePicture((frame+1)*4+eye*120);}
            if(pictures&&frame>=1200)break;
            a.raceAudioEvents={};a.scrapeSounds={};
            if(parts&&frame>=1439)break;
            if(!fullRace)std::this_thread::sleep_until(begin+std::chrono::microseconds(8333));
            if(fullRace){require(glGetError()==GL_NO_ERROR,"Complete-race GLES error");if(finished)break;}
        }
        glFinish();a.gpuTimer.poll();const auto tail=a.gpuTimer.take();
        if(compareSmooth) {
            glDeleteProgram(inspectProgram);glDeleteTextures(1,&inspectTexture);
            std::cout<<"SMOOTH_RESULT checks="<<smoothChecks<<" hidden_suns="<<hiddenSuns<<" depth_failures="<<smoothDepthFailures<<" sun_failures="<<smoothSunFailures<<'\n'<<std::flush;
            require(smoothChecks>0&&!smoothDepthFailures&&!smoothSunFailures,"Antialiasing changed what hides the sun");
        }
        if(ringDashboard){a.dashboardTexture=dashboardRing[0];glDeleteTextures(2,dashboardRing.data()+1);}
        if(traceDashboard)for(unsigned frame=0;frame<seconds*120;++frame) {
            const auto &sample=dashboardTransfers.at(frame);
            if(sample.uploads||sample.mipmaps||sample.whole>.5)
                std::cout<<"DASHBOARD_TRANSFER frame="<<frame+1<<" whole_ms="<<sample.whole<<" upload_ms="<<sample.upload<<" mipmap_ms="<<sample.mipmap<<" other_ms="<<sample.whole-sample.upload-sample.mipmap<<" uploads="<<sample.uploads<<" mipmaps="<<sample.mipmaps<<'\n';
        }
        require(glGetError()==GL_NO_ERROR&&travelled>10,"Moving scene failed or stayed stationary");
        if(fullRace) {
            unsigned finishers=0,minLaps=3,failures=0,recoveries=0;
            for(unsigned slot=0;slot<a.raceField->size();++slot){const auto &car=a.raceField->vehicle(slot);finishers+=car.race().finished();minLaps=std::min(minLaps,unsigned(car.race().score.completedLaps));failures+=car.routeFailures;recoveries+=car.recoveryEvents;}
            timerSamples+=tail.samples;timerSkipped+=tail.skipped;timerDisjoint+=tail.disjoint;
            std::cout<<"FULL_RACE_DONE model="<<model<<" frames="<<framesRun<<" finished="<<finishers<<" min_laps="<<minLaps<<" lap_samples="<<lapSamples<<" route_failures="<<failures<<" recoveries="<<recoveries<<" sampled_pairs="<<sampledPairs<<" exact_eye_comparisons="<<comparisons<<" timer_samples="<<timerSamples<<" timer_skipped="<<timerSkipped<<" timer_disjoint="<<timerDisjoint<<" distance_game_units="<<travelled<<" plume_frames="<<plumeFrames<<" smoke_frames="<<smokeFrames<<" scrape_frames="<<scrapeFrames<<" fireball_frames="<<fireballFrames<<" weather_frames="<<weatherFrames<<" weather_blocked_frames="<<weatherBlockedFrames<<" peak_weather_quads="<<peakWeatherQuads<<" light_candidate_frames="<<lightFrames<<" peak_light_candidates="<<peakLightCandidates<<" light_checks="<<lightChecks<<" light_changed_eyes="<<lightChangedEyes<<'\n'<<std::flush;
            require(finishers==12&&minLaps==3&&lapSamples==3&&failures==0,"Complete race did not finish cleanly");
            require(timerSamples==sampledPairs&&!timerSkipped&&!timerDisjoint,"Incomplete sampled GPU query coverage");return;
        }
        std::cout<<"MOVING_DONE model="<<model<<" frames="<<seconds*120<<" distance_game_units="<<travelled<<" plume_frames="<<plumeFrames<<" smoke_frames="<<smokeFrames<<" scrape_frames="<<scrapeFrames<<" fireball_frames="<<fireballFrames<<" stress_fireballs="<<stressFireballs<<" stress_smoke_requests="<<stressSmokeRequests<<" peak_smoke_particles="<<peakSmokeParticles<<" exact_eye_comparisons="<<comparisons<<" tail_samples="<<tail.samples<<" tail_disjoint="<<tail.disjoint<<" sky_hidden_frames="<<skyHiddenFrames<<" sun_submitted_frames="<<sunFrames<<" weather_frames="<<weatherFrames<<" weather_blocked_frames="<<weatherBlockedFrames<<" peak_weather_quads="<<peakWeatherQuads<<" light_candidate_frames="<<lightFrames<<" peak_light_candidates="<<peakLightCandidates<<" light_checks="<<lightChecks<<" light_changed_eyes="<<lightChangedEyes<<'\n';
    }
    static int run(const std::string &exe,const std::string &assets,const std::string &output,unsigned model,unsigned movingSeconds=0,bool stressEffects=false,bool fullRace=false,bool mirror=false,bool sunView=false,bool lightViewMode=false,bool shadowViewMode=false,bool reflectionViewMode=false,bool startTransitionMode=false,bool flameMode=false,bool radarMode=false,bool hudMode=false) {
        auto entry=std::find_if(std::begin(trackCatalog),std::end(trackCatalog),[&](const auto &e){return e.model==model;});
        require(entry!=std::end(trackCatalog),"Unknown course");
        ANativeActivity activity{};activity.internalDataPath=output.c_str();android_app host{};host.activity=&activity;
        App a(&host);a.initGL();a.menu=false;a.focused=true;a.loaded=a.driving=a.fieldRacing=true;
        if(const char *pack=std::getenv("RQ_HD_PACK")){const char *scale=std::getenv("RQ_HD_SCALE");selectHdTextures(HdTexturePack::open(pack),scale?unsigned(std::stoul(scale)):8);}
        a.track=loadTrack(assets,entry->model,entry->spline);
        if(mirror)mirrorTrack(a.track);
        a.activeMirrored=a.mirrored=mirror;
        const auto course=readCourseRaceInfo(exe,entry->model,entry->spline);
        a.sunRules=readSunFlareRules(exe);a.courseSuns=originalCourseSuns(a.sunRules,course.planet,course.track);a.sunRenderer.stage(loadSunFlareArtwork(assets+"/out_spriteblock.bin"));a.sunRenderer.publish();
        a.lightRules=lightStreakCourseRules(readLightStreakRules(exe),course.planet,course.track);a.lightSprites=originalLightStreakSprites(course.planet,course.track)&&std::any_of(a.track.lightStreaks.begin(),a.track.lightStreaks.end(),[](const auto &p){return p.valid;});
        if(a.lightSprites){a.lightRenderer.stage(loadLightStreakArtwork(assets+"/out_spriteblock.bin"));a.lightRenderer.publish();}
        a.weatherRules=readWeatherRules(exe);a.weatherConfig=originalCourseWeather(a.weatherRules,course.planet,course.track);a.weather.setup(a.weatherConfig);
        if(a.weatherConfig.allocated){const auto asset=weatherAsset(loadSunFlareArtwork(assets+"/out_spriteblock.bin").textures[1]);while(a.weatherPart.uploadNext(asset)){}a.weatherPart.meshes[0].count=0;}
        a.courseAudio=readCourseAudioConfig(exe,course.planet,course.track);
        a.trackEvents.prepare(a.track,course.planet);
        a.collision=std::make_unique<CollisionWorld>(a.track.collision,originalCourseCollisionMask(course.track));
        a.collision->setSceneFlags(a.trackEvents.flags);a.collision->updateTransforms(a.track.animatedWorldTransforms);
        auto route=std::make_shared<TrackRoute>(a.track.route,*a.collision);
        if(movingSeconds||shadowViewMode){RaceFieldConfig config;config.rosterMode=1;a.raceField=std::make_unique<RaceField>(exe,route,course,config);}
        else a.raceField=App::makeRaceField(exe,route,course,flameMode?2:0,std::nullopt,{});
        TrackQueries world(*a.collision);require(a.raceField->reset(world),a.raceField->error().c_str());
        // The field owns mutable vehicles. QA borrows racer0 for the same
        // presentation-only engine-anchor updates normally applied to local.
        a.vehicle=(movingSeconds||shadowViewMode)?const_cast<PracticeVehicle*>(&a.raceField->vehicle(0)):a.raceField->localVehicle();
        require(a.vehicle&&a.raceField->size()==12,"Missing view racer/12-pod grid");
        for(const auto &t:a.track.textures)a.textures.push_back(uploadTexture(t));
        for(const auto &m:a.track.meshes){a.meshes.push_back(upload(m));setAnimatedMeshTransform(a.meshes.back(),m,a.track.animatedWorldTransforms);}
        auto uploadPart=[](GpuPart &gpu,const Track &part){
            while(gpu.uploadNext(part)){};
            for(const auto &mesh:part.meshes)for(const auto &vertex:mesh.vertices)
                require(!gpu.boundsValid||length(vertex.p-gpu.boundsCenter)<=gpu.boundsRadius+.01f,"GPU part bounds exclude a source vertex");
        };
        const unsigned pilot=flameMode?2:0;a.activePilot=pilot;
        auto pod=loadPodModel(assets,readPodModelIds(exe,pilot).detailed);
        a.radarArt=std::make_shared<RadarArtwork>(loadOriginalRadarArtwork(exe,assets+"/out_spriteblock.bin"));
        a.radarRoute=std::make_shared<Route>(a.track.route);
        if(hudMode)a.raceHudArt=std::make_shared<RaceHudArtwork>(loadRaceHudArtwork(exe,assets+"/out_spriteblock.bin"));if(hudMode)a.raceHudTexture=uploadTexture(a.raceHudArt->atlas);
        a.podMotion=preparePlayerPodMotion(exe,pilot,pod);a.podCables=preparePlayerPodCables(exe,pilot,pod);
        a.podOffsets=readPodVisualOffsets(exe,pilot);
        const auto instruments=preparePlayerCockpit(pod,pilot);
        a.seatedEye=pod.seatedEye;a.seatLift=pod.seatLift;
        const Track *parts[]{&pod.rightEngine,&pod.leftEngine,&pod.cockpit,&pod.rightSecondaryEngine,&pod.leftSecondaryEngine};
        for(unsigned i=0;i<5;++i)uploadPart(a.podParts[i],*parts[i]);
        for(unsigned i=0;i<3;++i)uploadPart(a.podShadowParts[i],pod.shadows[i]);
        uploadPart(a.podReflectionCockpit,pod.reflectionCockpit);
        a.podMotion.reset(a.vehicle->animationInput());
        a.radarMesh=upload(radarCockpitMesh(a.seatedEye+a.podMotion.layout.cockpitOffset-a.podMotion.restOffsets[2],a.seatLift));
        a.podCables.update(0,a.podMotion.parts);
        for(unsigned i=0;i<4;++i)if(!a.podCables.meshes[i].vertices.empty())a.cableMeshes[i]=upload(a.podCables.meshes[i]);
        a.dashboardMesh=upload(instruments);glDeleteTextures(1,&a.dashboardTexture);
        DashboardState dashboard;dashboard.maximumSpeed=a.vehicle->maximumSpeed();
        a.dashboardTexture=uploadTexture(renderDashboard(dashboard));
        a.opponentParts.resize(a.raceField->size());unsigned visible=0;
        for(unsigned slot=0;slot<a.raceField->size();++slot) {
            const auto &car=a.raceField->vehicle(slot);
            const auto light=a.track.terrainLights.find(car.groundState().terrain);
            a.podRenderLights[slot]=advanceTerrainLight(a.podLights[slot],light==a.track.terrainLights.end()?nullptr:&light->second,car.position,2);
            if(slot==0)continue;
            visible+=originalOpponentVisible(car.motionState().speed.flags0);
            auto opponent=loadOpponentModel(assets,readPodModelIds(exe,a.raceField->roster()[slot].pilot).opponent);
            for(unsigned lod=0;lod<2;++lod){if(std::getenv("RQ_JOIN"))joinPodMeshes(opponent.lod[lod]);uploadPart(a.opponentParts[slot][lod],opponent.lod[lod]);}
        }
        require(visible==11,"Grid does not expose all11 opponents");
        if(shadowViewMode) {
            a.detailedOpponents.resize(a.raceField->size());
            for(unsigned slot=1;slot<a.raceField->size();++slot) {
                auto &visual=a.detailedOpponents[slot];
                visual.pilot=a.raceField->roster()[slot].pilot;
                visual.pod=loadPodModel(assets,readPodModelIds(exe,visual.pilot).detailed);
                for(unsigned part=0;part<3;++part)uploadPart(visual.shadows[part],visual.pod.shadows[part]);
                visual.available=true;
            }
        }
        const auto terrain=a.vehicle->groundState().terrain;
        const auto region=a.track.terrainRegions.find(terrain);
        if(region!=a.track.terrainRegions.end())a.courseRegions.advance(&region->second);
        const auto atmosphere=a.track.terrainEnvironment.find(terrain);
        if(atmosphere!=a.track.terrainEnvironment.end())a.courseEnvironment.advance(&atmosphere->second);
        a.courseEnvironment.tick(200);
        a.obstacleEffects.assets=loadObstacleEffects(assets,course.planet,a.track,false);
        a.obstacleEffects.prepareAttachments(a.track,course.planet);a.obstacleEffects.reset();
        for(unsigned i=0;i<a.obstacleParts.size();++i)uploadPart(a.obstacleParts[i],a.obstacleEffects.assets[i]);
        a.flames=loadFlameScenery(assets,course.planet,a.track,false);uploadPart(a.flamePart,a.flames.asset.geometry);
        auto models=Bytes::read(assets+"/out_modelblock.bin"),textures=Bytes::read(assets+"/out_textureblock.bin");
        a.binder=parseEnergyBinderAsset(models.asset(146,2,1),textures);updateEnergyBinderAnimation(a.binder,0);
        uploadPart(a.binderPart,a.binder.geometry);
        const auto endpoints=energyBinderEndpoints(readEnergyBinderAttachment(exe,0),a.podMotion.parts,false);
        float clock=1000;updateOriginalEnergyBinder(a.binderPoses[0],clock,0,2,endpoints[0][0],endpoints[0][1]);
        std::array<std::array<Mat4,3>,2> beams;std::array<Mat4,2> plumes;
        const auto body=podBodyPose(a.vehicle->position,a.vehicle->forward,a.vehicle->up);
        const auto seat=seatedViewPosition(body,a.podOffsets,pod.seatedEye,pod.seatLift);
        const auto beamPose=energyBinderMeshTransforms(a.binder,a.binderPoses[0],vrToGame(seat));
        for(unsigned i=0;i<3;++i)beams[0][i]=gameTransformToVR(beamPose[i]);
        constexpr int size=1536;
        GLuint fbo,colour,depth;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
        depth=createSunDepthTexture(size,size);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Incomplete diagnostic framebuffer");
        GLint samples=0;glGetIntegerv(GL_SAMPLES,&samples);
        if(radarMode)return radarViews(a,output,size);
        if(hudMode)return hudViews(a,output,size);
        if(throttleMode)return throttleViews(a,exe,assets,output,size);
        if(flameMode)return flameViews(a,assets,output,size);
        if(startTransitionMode){const int result=startTransitionViews(a,exe,route,course,size);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);return result;}
        if(reflectionViewMode){const int result=reflectionViews(a,output,model,size);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);return result;}
        if(shadowViewMode){
            int result=shadowViews(a,output,model,size);
            unsigned elapsed=1;
            if(model==115)for(unsigned seconds=5;seconds<=90;seconds+=5) {
                for(unsigned frame=0;frame<(seconds-elapsed-1)*120;++frame){
                    require(a.raceField->step(world,{},1./120,{a.vehicle->position}),"Shadow route step failed");
                    a.podMotion.update(a.vehicle->animationInput(),1./120);
                }
                a.podMotion.present(a.vehicle->animationInput().body,true);
                std::cout<<"SHADOW_ROAD_SITE seconds="<<seconds<<" progress="<<a.vehicle->lapProgress<<'\n';
                result=shadowViews(a,output,model,size);elapsed=seconds;
            }
            glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);return result;}
        if(lightViewMode){const int result=lightViews(a,output,model,size);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);return result;}
        if(movingSeconds){moving(a,exe,assets,output,model,movingSeconds,size,pod,stressEffects,fullRace,sunView);glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);return 0;}
        std::cout<<"RACE_CONFIG model="<<model<<" width="<<size<<" height="<<size<<" msaa="<<samples<<" racers=12 visible_opponents="<<visible<<" frames=32 eyes=2 views=4\n";
        std::cout<<"GPU_RENDERER "<<glGetString(GL_RENDERER)<<"\n";
        std::cout<<"SCOPE Static initial grid,shared App race draw path;authored environment/regions and initial scenery,player/cables/dashboard/binder/11opponents. No active smoke/plumes/scrapes/fireball,simulation-step timing,audio,OpenXR/compositor,Touch or sustained thermal acceptance.\n";
        const XrFovf fov{-.85f,.8f,.82f,-.78f};
        for(unsigned view=0;view<4;++view) {
            auto camera=body;camera.m[12]=seat.x*50;camera.m[13]=seat.y*50;camera.m[14]=seat.z*50;
            camera=camera*Mat4::yaw(view==3?3.14159265f:(int(view)-1)*.8f);
            auto render=[&](unsigned eye){
                glUseProgram(a.shaderProgram);glActiveTexture(GL_TEXTURE0);glUniform1i(glGetUniformLocation(a.shaderProgram,"image"),0);
                glViewport(0,0,size,size);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
                const auto clear=a.courseEnvironment.background;glClearColor(clear.x,clear.y,clear.z,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                glUniform1f(a.brightnessLocation,1);a.fog.set(a.courseEnvironment.fog(),.5f);a.lighting.set();
                const auto eyeCamera=camera*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto pv=projection(fov,a.courseEnvironment.farDistance*.5f)*inverseRigid(eyeCamera)*uniformScale(50);
                const Vec3 cam{eyeCamera.m[12]/50,eyeCamera.m[13]/50,eyeCamera.m[14]/50};
                a.drawRaceWorld(pv,eyeCamera,fov,50,cam,1,beams,plumes,0);
            };
            uint64_t referenceDraws=0;
            std::vector<std::array<bool,2>> savedBounds(a.opponentParts.size());
            for(unsigned slot=0;slot<a.opponentParts.size();++slot)for(unsigned lod=0;lod<2;++lod)savedBounds[slot][lod]=a.opponentParts[slot][lod].boundsValid;
            auto capture=[&]{std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;};
            for(unsigned eye=0;eye<2;++eye) {
                for(auto &pair:a.opponentParts)for(auto &part:pair)part.boundsValid=false; // QA reference: submit offscreen opponents as before.
                drawCalls=0;render(eye);referenceDraws+=drawCalls;const auto reference=capture();
                for(unsigned slot=0;slot<a.opponentParts.size();++slot)for(unsigned lod=0;lod<2;++lod)a.opponentParts[slot][lod].boundsValid=savedBounds[slot][lod];
                render(eye);require(capture()==reference,"Opponent bounds changed framebuffer pixels");
            }
            for(unsigned warm=0;warm<4;++warm)for(unsigned eye=0;eye<2;++eye)render(eye);
            glFinish();a.gpuTimer.poll();a.gpuTimer.take();double submit=0;uint64_t calls=0,faces=0;
            for(unsigned frame=0;frame<32;++frame) {
                const auto start=std::chrono::steady_clock::now();a.gpuTimer.beginFrame();
                for(unsigned eye=0;eye<2;++eye){drawCalls=triangles=0;a.gpuTimer.beginEye(eye);render(eye);a.gpuTimer.endEye();glFlush();if(!frame){calls+=drawCalls;faces+=triangles;}}
                a.gpuTimer.endFrame();submit+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));a.gpuTimer.poll();
            }
            glFinish();a.gpuTimer.poll();const auto timing=a.gpuTimer.take();
            require(timing.samples>=16&&!timing.disjoint,"Unusable GPU timing");
            require(glGetError()==GL_NO_ERROR,"Race draw GLES error");
            std::cout<<"RACE_PROFILE model="<<model<<" view="<<view<<" draws="<<calls<<" reference_draws="<<referenceDraws<<" exact_eye_comparisons=2 triangles="<<faces<<" samples="<<timing.samples<<" skipped="<<timing.skipped<<" disjoint="<<timing.disjoint<<" gpu_mean_ms="<<timing.averageMs()<<" gpu_p95_ms="<<timing.p95Ms<<" gpu_max_ms="<<timing.maximumMs<<" submit_mean_ms="<<submit/32<<'\n';
            std::vector<uint8_t> pixels(size*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            std::ofstream out(output+"/race-grid-"+std::to_string(view)+".ppm",std::ios::binary);out<<"P6\n"<<size<<' '<<size<<"\n255\n";
            for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&pixels[(y*size+x)*4],3);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&depth);glDeleteTextures(1,&colour);
        return 0;
    }
};
int main(int argc,char **argv){try{if(argc==6&&std::string(argv[5])=="throttle-views"){RaceRenderProbe::throttleMode=true;argc=5;}if(argc==6&&std::string(argv[5])=="hud-views")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,false,false,false,false,false,false,true);if(argc==6&&(std::string(argv[5])=="radar-views"||std::string(argv[5])=="mirror-radar-views"))return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,std::string(argv[5])=="mirror-radar-views",false,false,false,false,false,false,true);if(argc==6&&std::string(argv[5])=="flame-views")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,false,false,false,false,true);if(argc==6&&std::string(argv[5])=="start-transition")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,false,false,false,true);if(argc==6&&std::string(argv[5])=="reflection-views")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,false,false,true);if(argc==6&&std::string(argv[5])=="shadow-views")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,false,true);if(argc==6&&std::string(argv[5])=="light-views")return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),0,false,false,false,false,true);if(argc==5&&std::string(argv[4])=="weather")return RaceRenderProbe::weatherOnly(argv[1],argv[2],argv[3]);if(argc<5||argc>8)throw std::runtime_error("race_render_probe executable assets outputDirectory model [movingSeconds12..60|fullRaceLimit60..1800] [stress-effects|sun-stress|full-race] [mirror]");const unsigned seconds=argc>=6?unsigned(std::stoul(argv[5])):0;const bool sun=argc>=7&&std::string(argv[6])=="sun-stress",stress=sun||argc>=7&&std::string(argv[6])=="stress-effects",full=argc>=7&&std::string(argv[6])=="full-race",mirror=argc==8&&full&&std::string(argv[7])=="mirror";if(argc>=6&&(seconds<(full?60u:12u)||seconds>(full?1800u:60u))||argc>=7&&!stress&&!full||argc==8&&!mirror)throw std::runtime_error("Invalid moving duration/mode");return RaceRenderProbe::run(argv[1],argv[2],argv[3],unsigned(std::stoul(argv[4])),seconds,stress,full,mirror,sun);}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
