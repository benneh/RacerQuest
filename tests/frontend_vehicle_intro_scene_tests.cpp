// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include <iostream>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static void finiteScene(const FrontendVehicleIntroScene &scene) {
    const auto camera=frontendCameraPose(scene.viewCamera);for(float v:camera.m)require(std::isfinite(v),"Nonfinite intro view");
    for(const auto &draw:scene.draws) {
        require(draw.part<15,"Invalid intro draw part");
        const auto &part=scene.part(draw.part);
        for(unsigned mesh=0;mesh<part.meshes.size();++mesh)if(scene.meshVisible(draw.part,mesh))
            for(float value:scene.meshTransform(draw.part,mesh,draw.world).m)require(std::isfinite(value),"Nonfinite intro mesh transform");
    }
}
int main(int argc,char **argv) {
    try {
        require(argc==3,"frontend_vehicle_intro_scene_tests models executable");unsigned cases=0,frames=0,cameras=0,walks=0;float longest=0,minDroidClearance=10000,minWalkSpeed=10000,maxWalkSpeed=0;
        for(unsigned hz:{72u,90u,120u})for(bool tournament:{false,true})for(uint32_t mask:{0x22e01u,0x780000u}) {
            auto scene=loadFrontendVehicleIntro(argv[1],argv[2],tournament,mask);++cases;
            require(scene.selectedGuide==unsigned(tournament)&&scene.guides[0].kind==2&&scene.guides[1].kind==(mask==0x22e01?1u:2u),"Wrong live intro guide kind/selection");
            require(scene.timeline.started&&scene.timeline.remaining==3&&scene.time==0&&scene.camera.camera==39&&!scene.cantina.room.meshes.empty(),"Intro initial scene differs");
            require(!scene.takeAudioReset(false)&&scene.takeAudioReset(true)&&!scene.takeAudioReset(true),"Intro audio reset lost staging/single-use gate");
            finiteScene(scene);const auto camera=scene.camera.current;const auto random=scene.random.state,graphicsRandom=scene.cantina.random.state;
            const auto position=scene.guides[scene.selectedGuide].position();scene.advance(.1f,true,true,false);scene.advance(0);
            require(scene.time==0&&scene.timeline.remaining==3&&!scene.timeline.done&&scene.random.state==random&&scene.cantina.random.state==graphicsRandom&&length(scene.camera.current.eye-camera.eye)==0&&length(scene.guides[scene.selectedGuide].position()-position)==0,"Paused/staging intro advanced or skipped");
            {auto skipped=scene;skipped.advance(0,true);require(skipped.timeline.done&&skipped.guides[skipped.selectedGuide].state()==0&&length(skipped.guides[skipped.selectedGuide].position()-skipped.metadata.restorePosition)==0&&!skipped.sounds.count,"Immediate intro skip did not restore/stop silently");}
            unsigned phases=1;bool hologram=false,gone=false,droidClearance=false;const auto initialGuide=scene.guides[scene.selectedGuide].position();
            auto originalGuide=scene.guides[scene.selectedGuide];originalGuide.droidTowerClearance=false;
            std::vector<Vec3> originalPath;
            if(originalGuide.kind==1) {
                auto reference=originalGuide;auto target=scene.metadata.walkTarget;target.y=-320;
                reference.setTarget(target);reference.command(6);
                for(unsigned i=0;i<1200&&reference.state()!=11;++i)reference.advance(1.f/120);
                for(unsigned i=0;i<2400;++i){reference.advance(1.f/120);originalPath.push_back(reference.position());}
            }
            bool detoured=false,rejoined=false;unsigned identicalExitFrames=0;
            for(unsigned tick=0;tick<hz*45&&!scene.timeline.done;++tick) {
                const auto previousPosition=scene.guides[scene.selectedGuide].position();
                scene.advance(1.f/hz);++frames;phases|=1u<<scene.timeline.phase;cameras+=bool(scene.frame.camera);walks+=scene.frame.actorTargetChanged;
                const auto &guide=scene.guides[scene.selectedGuide];
                if(guide.kind==1) {
                    if(scene.frame.actorTargetChanged)originalGuide.setTarget(scene.frame.actorTarget);
                    if(scene.frame.actorAnimation>=0)originalGuide.command(scene.frame.actorAnimation);
                    originalGuide.advance(1.f/hz);
                    require(length(guide.droid.profile.position-originalGuide.position())==0&&guide.droid.profile.heading==originalGuide.droid.profile.heading,
                        "Tower detour changed the underlying original route");
                    const float offset=length(guide.position()-originalGuide.position());detoured|=offset>50;
                    if(length(guide.position()-previousPosition)>=10)std::cerr<<"Detour step="<<length(guide.position()-previousPosition)<<" tick="<<tick<<" hz="<<hz<<" state="<<guide.state()<<" before="<<previousPosition.x<<','<<previousPosition.y<<" after="<<guide.position().x<<','<<guide.position().y<<'\n';
                    require(length(guide.position()-previousPosition)<10,"Tower detour jumped between frames");
                    if(guide.state()==11) {
                        const float speed=length(guide.position()-previousPosition)*hz;
                        minWalkSpeed=std::min(minWalkSpeed,speed);maxWalkSpeed=std::max(maxWalkSpeed,speed);
                        require(std::abs(speed-guide.droidWalkSpeed)<guide.droidWalkSpeed*.02f,"Detour changed walking speed");
                    }
                    if(guide.position().x<initialGuide.x-280) {
                        float distance=10000;
                        for(unsigned i=1;i<originalPath.size();++i) {
                            const auto a=originalPath[i-1],v=originalPath[i]-a;
                            const float fraction=std::clamp(dot(guide.position()-a,v)/std::max(.000001f,dot(v,v)),0.f,1.f);
                            distance=std::min(distance,length(guide.position()-(a+v*fraction)));
                        }
                        require(distance<1,"Droid left the original exit path");rejoined=true;++identicalExitFrames;
                    }
                    for(unsigned mesh=0;mesh<guide.model().meshes.size();++mesh)for(const auto &vertex:guide.model().meshes[mesh].vertices) {
                        const auto p=vrToGame(guide.transforms()[mesh].point(vertex.p));
                        const auto center=scene.metadata.platformTarget;
                        const float radius=std::hypot(p.x-center.x,p.y-center.y);
                        minDroidClearance=std::min(minDroidClearance,radius);
                        require(radius>60,"Droid geometry entered the tower clearance cylinder");
                    }
                }
                if(scene.frame.actorTargetChanged&&scene.guides[scene.selectedGuide].kind==1) {
                    const auto &target=scene.guides[scene.selectedGuide].target;
                    require(target.x==scene.metadata.walkTarget.x&&target.y==-320&&target.z==scene.metadata.walkTarget.z,
                        "Intro droid exit target was diverted toward the wall");
                    droidClearance=true;
                }
                unsigned planets=0,moons=0;for(const auto &draw:scene.draws){planets+=draw.part>=3&&draw.part<=10;moons+=draw.part==2;}
                require(planets<=1,"Intro drew multiple random planets");hologram|=planets!=0;
                if(scene.timeline.transition==0){require(!planets&&!moons,"Faded intro hologram remained visible");gone=true;}
                if(tick%hz==0)finiteScene(scene);
            }
            if(!scene.timeline.done)std::cerr<<"Intro stalled at phase="<<scene.timeline.phase<<" timer="<<scene.timeline.remaining<<" camera="<<scene.camera.moving<<'\n';
            require(scene.timeline.done&&phases==63&&hologram&&gone&&scene.time>8&&scene.time<45,"Intro did not complete full camera/guide/hologram flow");
            if(scene.guides[scene.selectedGuide].kind==1)require(droidClearance,"Intro droid never received the original exit target");
            if(scene.guides[scene.selectedGuide].kind==1)require(detoured&&rejoined&&identicalExitFrames>hz,"Missing detour or original exit coverage");
            require(length(scene.guides[scene.selectedGuide].position()-initialGuide)>10,"Selected intro guide never walked");longest=std::max(longest,float(scene.time));
            const auto stopped=scene.time;scene.advance(.1f);require(scene.time==stopped&&!scene.sounds.count,"Completed intro kept running/sounding");
        }
        require(cases==12&&walks==12&&cameras==48,"Incomplete intro scene phase coverage");
        std::cout<<"PASS12owned cantina intro scenes,tournament/non-career and pilot/droid branches,"<<frames<<" frames at72/90/120Hz,"<<cameras<<" camera requests,"<<walks<<" walking guides,30Hz interpolated rig,finite transforms,planet/moon fade,pause,skip and completion;longest="<<longest<<"s;minimum droid vertex clearance="<<minDroidClearance<<"cm;exit route matches original;walk speed range="<<minWalkSpeed<<".."<<maxWalkSpeed<<"cm/s\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
