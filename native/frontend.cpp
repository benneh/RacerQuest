// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include "pod_animation.hpp"
#include "physics.hpp"
namespace rq {
std::vector<FrontendFinishCommand> frontendFinishStatistics(const FrontendFinishLabels &labels,
        const std::array<float,5> &laps,unsigned lapCount,float total,float bestLap,float &bestTotal,
        unsigned place,unsigned racers,float elapsed,bool paused,OriginalRandom &random) {
    if(lapCount<1||lapCount>5||place<1||place>20||racers<1||racers>20||!std::isfinite(total)||total<0||total>60000||
       !std::isfinite(bestLap)||bestLap<0||!std::isfinite(bestTotal)||bestTotal<0||!std::isfinite(elapsed)||elapsed<0)
        throw std::runtime_error("Invalid original finish statistics");
    std::vector<FrontendFinishCommand> out;using Kind=FrontendFinishCommand::Kind;
    auto visible=[&](int slot,bool on){FrontendFinishCommand c;c.kind=Kind::Visible;c.x=slot;c.y=on;out.push_back(c);};
    auto position=[&](int slot,int x,int y){FrontendFinishCommand c;c.kind=Kind::Position;c.x=slot;c.y=x;c.z=y;out.push_back(c);};
    auto text=[&](int x,int y,std::array<uint8_t,4> colour,std::string value){FrontendFinishCommand c;c.x=x;c.y=y;c.colour=colour;c.text=std::move(value);out.push_back(std::move(c));};
    auto time=[&](int x,int y,float seconds,std::array<uint8_t,4> colour){FrontendFinishCommand c;c.kind=Kind::Time;c.x=x;c.y=y;c.seconds=seconds;c.colour=colour;c.text="~f1~r~s";out.push_back(std::move(c));};
    auto varying=[&]{return uint8_t(paused?223:int(double(random.next())*0x1p-31*127.+128.));};
    for(unsigned i=0;i<19;++i)visible(i,false);
    int y=215-int(lapCount)*14;
    const int timeX=total<60?91:total<600?105:total<6000?115:total<60000?125:135;
    for(unsigned i=0;i<lapCount;++i,y+=14) {
        if(!std::isfinite(laps[i])||laps[i]<0||laps[i]>60000)throw std::runtime_error("Invalid finished lap");
        text(25,y+1,{255,255,0,255},"~f4"+labels.lap);text(45,y,{255,255,0,255},"~s"+std::to_string(i+1));
        std::array<uint8_t,4> colour{255,128,0,255};
        if(bestLap>=laps[i]){const auto red=varying();colour={red,uint8_t(red-20),0,255};}
        time(timeX,y-3,laps[i],colour);
    }
    std::array<uint8_t,4> totalColour{50,255,5,255};
    if(bestTotal>=total) {
        bestTotal=total;
        const uint8_t red=paused?43:uint8_t(int(double(random.next())*0x1p-31*26.+24.));
        totalColour={red,varying(),0,255};
    }
    text(25,y+1,{240,255,0,255},"~f4"+labels.total);time(timeX,y-3,total,totalColour);
    if(racers==1)return out;
    if(elapsed>8){for(unsigned i=164;i<=166;++i)visible(i,false);return out;}
    int rankX=elapsed<.5f?int(160.-(.5-double(elapsed))*380.):160;
    if(elapsed>7.5f)rankX=int(double(rankX)+(double(elapsed)-7.5)*380.);
    int rankY=55;
    if(place<=3){rankX-=20;rankY+=20;visible(163+place,true);position(163+place,320-rankX,55);}
    const std::array<uint8_t,4> rankColour{varying(),varying(),varying(),254};
    text(rankX,rankY,rankColour,"~f2~r~s"+std::to_string(place));
    text(rankX+1,rankY,rankColour,labels.suffix[std::min(place,4u)-1]);return out;
}
void FrontendUnlockState::reset(Vec3 engine) {
    if(!std::isfinite(engine.x)||!std::isfinite(engine.y)||!std::isfinite(engine.z))throw std::runtime_error("Invalid unlock engine position");
    *this={};initial.target={engine.x,engine.y,-97};initial.eye=initial.target;initial.eye.y+=500;
}
void FrontendUnlockState::advance(float dt,const FrontendCamera &current,bool accept,bool cancel,bool visible) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid unlock frame time");
    cameraChanged=false;if(!visible||done)return;
    if(remaining<=10&&!retargeted) {
        retargeted=cameraChanged=true;start=current;destination={current.eye,{0,0,0}};destination.eye.x+=500;
    }
    position.y-=dt*100;
    if(remaining>=0)remaining-=dt;
    if(remaining<=0||accept||cancel){if(accept||cancel)remaining=0;done=true;}
}
void FrontendCeremonyState::reset(const FrontendCeremonyMetadata &metadata,const std::array<unsigned,3> &roster,
        const std::array<uint32_t,3> &random) {
    *this={};
    for(unsigned i=0;i<3;++i) {
        if(roster[i]>=23||random[i]>0x7fffffffu)throw std::runtime_error("Invalid ceremony roster/random state");
        rate[i]=metadata.phaseRates.at(roster[i]);
        if(!std::isfinite(rate[i])||rate[i]<=0||rate[i]>1000)throw std::runtime_error("Invalid ceremony phase rate");
        phase[i]=float(double(random[i])*4.656612873077393e-10*360.);
    }
}
void FrontendCeremonyState::advance(float dt) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid ceremony frame time");
    cameraChanged=false;if(done)return;
    constexpr float thresholds[]{32,30,23,20,14,9};
    if(stage<6&&remaining<thresholds[stage]) {
        switch(stage) {
        case 0:destination.eye.z+=150;destination.target.z+=125;break;
        case 1:destination={{-500,250,150},{0,0,25}};break;
        case 2:destination.eye={-500,-200,50};break;
        case 3:destination={{800,-400,0},{0,-150,-25}};break;
        case 4:destination={{100,300,-25},{0,150,-50}};break;
        case 5:destination={{-5000,-2000,1000},{0,0,25}};break;
        }
        ++stage;cameraChanged=true;
    }
    if(remaining>=0){remaining=float(double(remaining)-dt);if(remaining<=0)done=true;}
    for(unsigned i=0;i<3;++i) {
        phase[i]=float(double(phase[i])-double(rate[i])*dt*-.5);
        if(phase[i]>360)phase[i]-=360;
        const float sine=float(std::sin(double(phase[i])*3.14159265358979323846/180.));
        height[i]=float(double(i)*-50.-double(sine)*-15.);
    }
}
namespace {
void validateResults(unsigned count,int local,int second) {
    if(count<1||count>20||local<1||unsigned(local)>count||
       (second!=-1&&(second<1||unsigned(second)>count||second==local)))
        throw std::runtime_error("Invalid results roster");
}
}
std::vector<FrontendResultsRow> frontendResultsRows(const std::vector<unsigned> &pilots,
        int localPlace,float scroll,int secondLocalPlace) {
    validateResults(unsigned(pilots.size()),localPlace,secondLocalPlace);
    if(!std::isfinite(scroll)||scroll< -10000||scroll>10000)throw std::runtime_error("Invalid results scroll");
    std::array<unsigned,23> duplicates{};std::vector<FrontendResultsRow> result;
    for(unsigned row=0;row<pilots.size();++row) {
        const unsigned pilot=pilots[row];if(pilot>=23)throw std::runtime_error("Invalid results pilot");
        FrontendResultsRow entry;entry.pilot=pilot;entry.spriteSlot=pilot+23*duplicates[pilot]++;
        const float y=(float(30+row*30)+scroll)+15.f;
        float alpha=255;
        if(y<45)alpha=float(255.-(45.-double(y))*8.);
        if(y>160)alpha=float(255.-(double(y)-160.)*8.);
        const auto a=uint8_t(std::clamp(alpha,0.f,255.f));
        entry.iconY=int(y);entry.positionY=entry.timeY=int(y+10);
        entry.nameY=int(y+11);entry.profileY=int(y+19);
        entry.local=int(row)==localPlace-1?0:int(row)==secondLocalPlace-1?1:-1;
        entry.colour=entry.local>=0?std::array<uint8_t,4>{163,190,17,a}:std::array<uint8_t,4>{50,255,255,a};
        entry.iconColour={255,255,255,a};result.push_back(entry);
    }
    return result;
}
void FrontendResultsScroll::reset(unsigned count,int localPlace,int secondLocalPlace) {
    validateResults(count,localPlace,secondLocalPlace);
    const int place=secondLocalPlace<0?localPlace:std::min(localPlace,secondLocalPlace);
    y=place>3?std::max(float((place-3)*-30),150.f-float(count)*30):0;
    moreAbove=count>4&&y<0;moreBelow=count>4&&y>150.f-float(count)*30;
}
void FrontendResultsScroll::advance(unsigned count,float axis,float dt) {
    if(count<1||count>20||!std::isfinite(y)||!std::isfinite(axis)||std::abs(axis)>1||
       !std::isfinite(dt)||dt<0||dt>10)throw std::runtime_error("Invalid results scroll input");
    moreAbove=moreBelow=false;if(count<=4)return;
    const float floor=150.f-float(count)*30;
    // The executable compares the float axis to DOUBLE +/-0.1, and computes
    // the change in x87 precision before storing it as a float.
    if(double(axis)<-.1||double(axis)>.1)
        y=std::clamp(float(double(y)-double(axis)*double(dt)*-300.),floor,0.f);
    moreAbove=y<0;moreBelow=y>floor;
}
FrontendResultsDestination frontendResultsDestination(bool tournament,unsigned completedTrack,
        unsigned localPlace,bool accept,bool cancel) {
    if(completedTrack>6||localPlace<1||localPlace>20)throw std::runtime_error("Invalid results return context");
    if(!accept&&!cancel)return FrontendResultsDestination::Stay;
    return tournament&&completedTrack==6&&localPlace<=3?FrontendResultsDestination::CircuitCeremony:FrontendResultsDestination::PlanetSelect;
}
std::vector<FrontendHubAction> frontendHubActions(bool tournament,unsigned players,unsigned droids) {
    if(players<1||players>4||droids>4)throw std::runtime_error("Invalid main-menu profile");
    std::vector<FrontendHubAction> result{FrontendHubAction::Start};
    if(players==1)result.push_back(FrontendHubAction::Inspect);
    if(tournament) {
        for(auto action:{FrontendHubAction::Upgrades,FrontendHubAction::Parts,FrontendHubAction::Junkyard})result.push_back(action);
        if(droids<4)result.push_back(FrontendHubAction::Droids);
    }
    result.push_back(FrontendHubAction::Racer);return result;
}
FrontendHubDestination frontendHubDestination(FrontendHubAction action) {
    switch(action) {
    case FrontendHubAction::Start:return {-1,-1,0,true};
    case FrontendHubAction::Inspect:return {8,2,0,false};
    case FrontendHubAction::Upgrades:return {8,2,1,false};
    case FrontendHubAction::Parts:return {7,0,0,false};
    case FrontendHubAction::Junkyard:return {4,1,0,false};
    case FrontendHubAction::Droids:return {7,0,1,false};
    case FrontendHubAction::Racer:return {9,3,0,false};
    case FrontendHubAction::Options:return {-1,-1,1,false};
    }
    throw std::runtime_error("Invalid main-menu action");
}
std::array<uint8_t,4> frontendHubRowColour(bool selected,float phase) {
    if(!std::isfinite(phase))throw std::runtime_error("Invalid menu pulse phase");
    if(!selected)return {50,255,255,255};
    const float degrees=phase*360.f;
    const float sine=float(std::sin(double(degrees)*3.14159265358979323846/180.));
    const float amount=(sine+1)*.5f;
    return {uint8_t(163*amount),uint8_t(190*amount+255*(1-amount)),uint8_t(17*amount),255};
}
uint8_t frontendWidgetShimmerAlpha(uint32_t random) {
    if(random>0x7fffffffu)throw std::runtime_error("Invalid original UI random value");
    // swrUI_RandomizeSpriteAlpha computes 100-trunc(rand/2^31*-156).
    // Integer arithmetic retains its intended [100,255] range at RAND_MAX.
    return uint8_t(100u+uint32_t((uint64_t(random)*156u)>>31));
}
bool FrontendFadeRamp::step(bool reveal,float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid scene fade time");
    bool done=false;
    if(reveal&&(alpha==255||initialFrames>0)) {
        drawnAlpha=255;
        if(--initialFrames>0)return false;
    }
    const float speed=849.9999389648438f;
    if(reveal?alpha>0:alpha<255)alpha=float(double(alpha)+(reveal?-1:1)*double(dt)*speed);
    else {done=--endFrames<1;alpha=reveal?0:255;}
    if(reveal?alpha<0:alpha>255){endFrames=3;alpha=reveal?0:255;}
    drawnAlpha=unsigned(alpha);
    return done;
}
void FrontendSceneFade::begin() {
    if(busy())return;
    phase=Phase::Out;ramp={};waiting=0;timedOut=false;
}
bool FrontendSceneFade::advance(float dt,bool ready) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid scene fade time");
    if(phase==Phase::Out&&ramp.step(false,dt)) {phase=Phase::Loading;ramp.drawnAlpha=255;return true;}
    if(phase==Phase::Loading) {
        waiting+=dt;
        // Expose the loading/error menu rather than trapping the player behind black.
        if(ready||waiting>=5) {timedOut=!ready;phase=Phase::In;ramp={255,3,3,255};}
    }else if(phase==Phase::In&&ramp.step(true,dt)) {phase=Phase::Idle;ramp.drawnAlpha=0;}
    return false;
}
void FrontendCardSlide::advance(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid card transition time");
    if(!direction)return;
    // UpdateScreenTransition (0x43da90), shop callers pass an upper endpoint of 20.
    offset=float(double(offset)-double(direction)*dt*-300*4);
    if(offset<=-300){offset=-300;direction=0;}
    if(offset>=20){offset=20;direction=0;}
}
FrontendCamera originalShopInspectionCamera(const FrontendShopProfile &p,const FrontendCamera &authored,
    FrontendCamera destination,unsigned camera,bool inspect,bool leavingScreen,OriginalRandom &random) {
    // BeginCameraMove, 0x45c9d0. Draws use the retail extended intermediates.
    if(!inspect)return authored;
    if(leavingScreen)destination.target=destination.target+(destination.target-destination.eye)*10;
    auto blend=[](float a,float b){return float(double(a)*.3333f+double(b)*.6667f);};
    const auto eye=destination.eye,target=destination.target;
    destination.eye={blend(eye.x,target.x),blend(eye.y,target.y),blend(eye.z,target.z)};
    if(camera==1) {
        const int sign=int(double(random.next())*4.656612873077393e-10*2)*2-1;
        auto unit=[&](){return double(random.next())*4.656612873077393e-10;};
        destination.eye.x=float((unit()*10+180)*sign+p.counter.x);
        destination.eye.y=float(unit()*125-375+p.counter.y);
        destination.eye.z=float(unit()*30+40);
        destination.target=p.counter+(p.counter-destination.eye);
    }
    return destination;
}
Vec3 originalJunkyardWalkingCorrection(Vec3 position,Vec3 target,const FrontendCamera &camera,float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid junkyard walking interval");
    const auto forward=normalize(camera.target-camera.eye),direction=normalize(target-position);
    const float step=dt*130;
    for(unsigned i=0;i<40&&dot(forward,normalize(position-camera.eye))<.5f;++i) {
        position={float(double(position.x)+double(direction.x)*step),float(double(position.y)+double(direction.y)*step),float(double(position.z)+double(direction.z)*step)};
    }
    return position;
}
bool frontendShopPilotEntry(ShopPilotState &s,int state,OriginalRandom &random,Vec3 restricted) {
    s.target.z=s.position.z;
    const int previous=s.state,oldClip=s.clip;s.state=state;s.speed=std::abs(s.speed);s.loop=true;s.loopTransition=.2f;
    switch(state) {
    case 0x11:s.clip=5;break;
    case 0x18:s.clip=9;break;
    case 0x12: {
        const bool limited=s.target.x==restricted.x&&s.target.y==restricted.y;const int count=limited?2:5;
        int choice=int(double(random.next())*4.656612873077393e-10*count);
        if(choice==s.lastIdle)++choice;if(choice>=count)choice=0;s.lastIdle=choice;
        const int clips[]{3,6,7,4,8};s.clip=limited?(choice==0?4:8):clips[choice];s.loop=false;break;
    }
    case 0x13:s.clip=1;s.loopTransition=0;return oldClip!=1;
    case 0x14: {
        const auto delta=s.target-s.position;
        const float aim=length(delta)<=10?s.targetHeading:frontendDroidHeading(-delta.x,delta.y);
        double difference=double(aim)-s.heading;if(difference<-180)difference+=360;if(difference>180)difference-=360;
        s.clip=1;s.loopTransition=0;
        if(difference>5||difference<-5) {
            if(difference>85&&difference<175){s.clip=11;s.loop=false;}
            if(difference<-85&&difference>-175){s.clip=11;s.loop=false;s.speed=-1;}
            if(difference>175||difference<-175){s.clip=12;s.loop=false;}
        }
        return !(previous==0x13&&s.clip==1);
    }
    case 0x19:s.clip=9;s.loop=false;break;
    case 0x1a:s.clip=10;s.loop=false;break;
    default:throw std::runtime_error("Unsupported shop pilot state");
    }
    return true;
}
Mat4 frontendActorPose(const FrontendActorProfile &p,float pivotY) {
    auto root=originalPodPartRotation({},p.heading,{0,0,1});
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)root.m[c*4+r]*=p.scale;
    root.m[12]=p.position.x-pivotY*root.m[4];root.m[13]=p.position.y-pivotY*root.m[5];root.m[14]=p.position.z-pivotY*root.m[6];
    return root;
}
Vec3 frontendActorRootMotion(const FrontendActorProfile &p,float previous,float current,uint32_t flags) {
    // 0x44b060 cancels clip discontinuities before GetEngineNodeOffsetPos.
    const float delta=current-previous;
    if((flags&0x40000000)||delta < -30.f||delta > 30.f)return p.position;
    const auto basis=frontendActorPose(p,0);
    return p.position+Vec3{basis.m[4],basis.m[5],basis.m[6]}*delta;
}
float frontendDroidHeading(float x,float y) {
    // Retail stdMath_ArcTan2 (0x42f560), including its near-axis gates and polynomial.
    const auto nonzero=[](float v){return v>=.0001f||v<-.0001f;};
    double angle=90;
    if(nonzero(y)) {
        angle=0;
        if(nonzero(x)) {
            const float ax=std::abs(x),ay=std::abs(y),ratio=std::min(ax,ay)/std::max(ax,ay);
            if(nonzero(ratio)) {
                const float square=ratio*ratio;
                const double cube=double(ratio)*ratio*ratio,fifth=cube*square,seventh=fifth*square;
                angle=(double(ratio)-cube*double(1.f/3)-fifth*double(-.2f)-double(float(seventh))*double(1.f/7)-seventh*square*double(-.063235f))*180*.3183098861837907;
            }
            if(ay<ax)angle=90-angle;
        }
    }
    if(y<-.0001f)angle=180-angle;
    if(x<-.0001f)angle=-angle;
    return float(angle);
}
FrontendActorTurn frontendDroidTurn(Vec3 position,Vec3 target,float heading,float dt) {
    const Vec3 delta=target-position;
    const float aim=frontendDroidHeading(-delta.x,delta.y);
    float difference=aim-heading;if(difference < -180)difference+=360;if(difference>180)difference-=360;
    if(difference<=5&&difference>=-5)heading=aim;
    else heading=float(double(heading)+(difference<0?-90.:90.)*dt);
    return {heading,aim,length(delta)<=10.f};
}
float frontendDroidSpeed(unsigned index,uint32_t random) {
    if(index>=4)throw std::runtime_error("Invalid sale-droid speed index");
    return index==3?1.f:float(double(float(random))*4.656612873077393e-10*.4000000476837158+.8);
}
int frontendDroidNextWaypoint(int index) {return index==0||index==1?index+1:index==2?-1:index;}
Mat4 frontendShopPartPose(const FrontendShopProfile &profile,unsigned item,unsigned selected) {
    if(item>=42||selected>=42)throw std::runtime_error("Invalid shop placement index");
    const double angle=double((int(selected)-int(item)+9)*10)*3.14159265358979323846/180;
    Vec3 position{profile.centerX-float(std::cos(angle))*profile.radius,
                  profile.centerY-float(std::sin(angle))*profile.radius,106};
    if(item==selected)position=profile.counter;
    const float heading=float(std::atan2(double(position.x-profile.centerX),double(profile.centerY-position.y))*180/3.14159265358979323846)-profile.headingOffset;
    auto result=originalPodPartRotation({},heading,{0,0,1});
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)result.m[c*4+r]*=.05f;
    result.m[12]=position.x;result.m[13]=position.y;result.m[14]=position.z;return result;
}
void FrontendShopLayout::reset(const FrontendShopProfile &profile,unsigned size,unsigned choice) {
    if(size>42||(size&&choice>=size))throw std::runtime_error("Invalid shop layout size");
    *this={};count=size;selected=choice;
    for(unsigned i=0;i<count;++i) {
        const auto matrix=frontendShopPartPose(profile,i,choice);auto &p=parts[i];
        p.position=p.start=p.target={matrix.m[12],matrix.m[13],matrix.m[14]};
        p.heading=float(std::atan2(double(p.position.x-profile.centerX),double(profile.centerY-p.position.y))*180/3.14159265358979323846)-profile.headingOffset;
    }
}
void FrontendShopLayout::advance(const FrontendShopProfile &profile,unsigned choice,float dt,bool cameraMoving) {
    if(!std::isfinite(dt)||dt<0||(count&&choice>=count))throw std::runtime_error("Invalid shop motion input");
    angle=float(double(angle)+double(dt)*40);if(angle>360)angle-=360;
    if(junkyard) {
        const bool changed=selected!=choice||dirty;selected=choice;dirty=false;
        auto &p=parts[selected];
        if(changed) {
            p.target=junkyardPositions.at(selected);
            if(details||returning) {
                const Vec3 eye{detailFrame.m[12],detailFrame.m[13],detailFrame.m[14]};
                if(details){p.target=detailFrame.point(profile.detailOffset);p.position=p.position*.2f+eye*.8f;}
                else p.target=p.target*.2f+eye*.8f;
            }
            p.start=p.position;elapsed=0;moving=true;
        }
        const float duration=cameraMoving?.5f:.2f;
        if(moving&&elapsed<duration) {
            elapsed+=dt;if(elapsed>=duration){elapsed=duration;moving=false;}
            p.position=p.start+(p.target-p.start)*(elapsed/duration);
            if(!moving&&returning){returning=false;p.position=junkyardPositions[selected];p.swing=0;}
        }
        return;
    }
    if(swingAmount<0)swingAmount=std::min(0.f,swingAmount+dt);
    if(swingAmount>0)swingAmount=std::max(0.f,swingAmount-dt);
    swingTime=std::max(0.f,swingTime-dt);
    const float phase=float((1.5-double(swingTime))*360.);
    const float cosine=float(std::cos(double(phase)*3.14159265358979323846/180));
    const float sway=float(double(cosine)*swingAmount*45.);
    auto heading=[&](Vec3 p){return float(std::atan2(double(p.x-profile.centerX),double(profile.centerY-p.y))*180/3.14159265358979323846)-profile.headingOffset;};
    const bool changed=selected!=choice||dirty;selected=choice;dirty=false;
    for(unsigned i=0;i<count;++i) {
        auto &p=parts[i];if(i!=selected)p.heading=heading(p.position);
        if(p.position.z==106)p.swing=sway;
        if(changed) {
            const auto target=frontendShopPartPose(profile,i,selected);
            p.target={target.m[12],target.m[13],target.m[14]};p.start=p.position;
            p.swing=i==selected?0:sway;
            if(i==selected)p.heading=heading(profile.counter);
            if(i==selected&&(details||returning)) {
                const Vec3 eye{detailFrame.m[12],detailFrame.m[13],detailFrame.m[14]};
                if(details){p.target=detailFrame.point(profile.detailOffset);p.position=p.position*.2f+eye*.8f;}
                else p.target=p.target*.2f+eye*.8f;
                p.start=p.position;
            }
        }
    }
    if(changed){elapsed=0;moving=true;}
    const float duration=cameraMoving?.5f:.2f;
    if(moving&&elapsed<duration) {
        elapsed+=dt;if(elapsed>=duration){elapsed=duration;moving=false;}
        const float t=elapsed/duration;
        for(unsigned i=0;i<count;++i){auto &p=parts[i];p.position=p.start+(p.target-p.start)*t;}
        if(!moving&&returning&&count){returning=false;parts[selected].position=profile.counter;parts[selected].swing=0;}
    }
}
void FrontendShopLayout::resetJunkyard(const std::array<FrontendCamera,40> &cameras,const std::array<int8_t,16> &slots,unsigned choice) {
    if(choice>=7)throw std::runtime_error("Invalid junkyard selection");
    *this={};count=7;selected=choice;junkyard=true;std::array<bool,7> seen{};
    for(unsigned i=0;i<slots.size();++i)if(slots[i]>=0) {
        const unsigned category=slots[i];
        if(category>=7||seen[category])throw std::runtime_error("Invalid junkyard locations");
        seen[category]=true;const auto target=cameras.at(i+4).target;
        auto &p=parts[category];p.position=p.start=p.target={target.x,target.y,-130};junkyardPositions[category]=target;
    }
    if(std::find(seen.begin(),seen.end(),false)!=seen.end())throw std::runtime_error("Incomplete junkyard locations");
}
Vec3 frontendJunkyardPilotTarget(const FrontendCamera &camera) {
    const auto forward=normalize(camera.target-camera.eye);
    const auto side=normalize(cross(Vec3{0,0,1},camera.target-camera.eye));
    auto target=camera.eye+(forward*3+side)*60;target.z=-145;return target;
}
void FrontendShopLayout::navigate(int direction,float dt) {
    if(details||returning)return;
    if((direction>0&&selected+1<count)||(direction<0&&selected>0)) {
        swingTime=std::min(1.5f,float(double(dt)*50.+swingTime));
        swingAmount=std::clamp(float(double(swingAmount)-double(dt)*5.5*(direction>0?1:-1)),-1.f,1.f);
    }
}
void FrontendShopLayout::inspect(const FrontendCamera &camera,bool enabled) {
    if(details==enabled)return;
    details=enabled;returning=!enabled;dirty=true;
    const auto direction=normalize(camera.target-camera.eye);
    const float yaw=frontendDroidHeading(-direction.x,direction.y);
    const float pitch=float(originalArcSinDegrees(std::clamp(direction.z,-1.f,1.f)));
    detailFrame=originalPodPartRotation({},yaw,{0,0,1});detailFrame=originalPodPartRotation(detailFrame,pitch,{1,0,0});
    detailFrame.m[12]=camera.eye.x;detailFrame.m[13]=camera.eye.y;detailFrame.m[14]=camera.eye.z;
}
static Mat4 shopInspectionRotation(const Mat4 &frame,float angle,bool fitted=false) {
    auto m=fitted?Mat4{}:frame;m.m[12]=m.m[13]=m.m[14]=0;
    const Vec3 up{frame.m[8],frame.m[9],frame.m[10]},forward{frame.m[4],frame.m[5],frame.m[6]};
    m=originalPodPartRotation({},angle*4,up)*m;
    m=originalPodPartRotation({},45,forward)*m;
    return originalPodPartRotation({},-angle,up)*m;
}
Vec3 frontendUpgradeGridPosition(unsigned index) {
    if(index>=8)throw std::runtime_error("Invalid upgrade grid item");
    // LayoutVehicleSelectIcons, room2: seven fitted parts and the pit-droid slot.
    return {7.7f-float(index%2)*-4.3f,40,float(9.-double(index/2)*3.8f)-(index==7?4.1f:0)};
}
Mat4 frontendUpgradeGridPose(const FrontendCamera &camera,unsigned index,unsigned selected,float phase,float angle) {
    if(selected>=8||!std::isfinite(phase)||phase<0||phase>.4f||!std::isfinite(angle))
        throw std::runtime_error("Invalid upgrade grid presentation");
    FrontendShopLayout frame;frame.inspect(camera,true);
    auto m=index==selected&&index<7?shopInspectionRotation(frame.detailFrame,angle):frame.detailFrame;
    // Original three Scale3Add3 calls round after each component contribution.
    auto p=camera.eye;const auto grid=frontendUpgradeGridPosition(index);
    const float components[]{grid.x,grid.y,grid.z};
    for(unsigned col=0;col<3;++col) {
        p.x=float(double(p.x)+double(components[col])*frame.detailFrame.m[col*4]);
        p.y=float(double(p.y)+double(components[col])*frame.detailFrame.m[col*4+1]);
        p.z=float(double(p.z)+double(components[col])*frame.detailFrame.m[col*4+2]);
    }
    float scale=float(double(phase)*2.5*.003);if(index==7)scale=float(double(scale)*5.5);
    for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)m.m[col*4+row]*=scale;
    m.m[12]=p.x;m.m[13]=p.y;m.m[14]=p.z;return m;
}
unsigned frontendUpgradeNavigate(unsigned selected,int horizontal,int vertical) {
    if(selected>=8)throw std::runtime_error("Invalid upgrade grid selection");
    // Original inputs are applied in order, without wraparound at either end.
    if(horizontal<0&&selected>0)--selected;
    if(horizontal>0&&selected<7)++selected;
    if(vertical<0&&selected>1)selected-=2;
    if(vertical>0&&selected<6)selected+=2;
    return selected;
}
Mat4 FrontendShopLayout::pose(unsigned item) const {
    if(item>=count)throw std::runtime_error("Invalid shop motion part");
    const auto &p=parts[item];auto m=originalPodPartRotation({},p.heading,{0,0,1});
    m=originalPodPartRotation(m,p.swing,{1,0,0});
    float scale=.05f;
    if(item==selected&&(details||returning)) {
        m=details?shopInspectionRotation(detailFrame,angle):originalPodPartRotation({},p.heading,{0,0,1});scale=.010000000707805157f;
    }
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)m.m[c*4+r]*=scale;
    m.m[12]=p.position.x;m.m[13]=p.position.y;m.m[14]=p.position.z;return m;
}
Mat4 FrontendShopLayout::fittedPose() const {
    auto m=shopInspectionRotation(detailFrame,angle,true);const auto position=detailFrame.point({6,30,3.5f});
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)m.m[c*4+r]*=.004f;
    m.m[12]=position.x;m.m[13]=position.y;m.m[14]=position.z;return m;
}
Mat4 frontendPilotPose(Vec3 platform,Vec3 finalPosition,float transition,float angle,float pivotY) {
    if(!std::isfinite(transition)||transition<0||transition>1||!std::isfinite(angle)||!std::isfinite(pivotY))
        throw std::runtime_error("Invalid standing pilot pose");
    platform.z+=10;
    float scale=transition;
    if(transition==1){platform=finalPosition*.75f+platform*.25f;scale*=.25f;}
    scale*=.1f; // Elmo type2, menu animation state0x1b.
    auto pose=originalPodPartRotation({},angle*4,{0,0,1});
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)pose.m[c*4+r]*=scale;
    pose.m[12]=platform.x-pivotY*pose.m[4];pose.m[13]=platform.y-pivotY*pose.m[5];pose.m[14]=platform.z-pivotY*pose.m[6];
    return pose;
}
Mat4 frontendPilotProjectionPose(Vec3 platform,float presentationHeight,float transition,float angle,float pivotY) {
    auto projected=platform;projected.z+=10;
    auto pose=frontendPilotPose(platform,projected,transition,angle,pivotY);
    // Preserve the original reveal, turn and scale, but lift the puppet pivot
    // smoothly from the emitter to the same vertical plane as the pod.
    const auto pivot=pose.point({0,pivotY,0});
    const float desired=platform.z+10+(presentationHeight-(platform.z+10))*transition;
    pose.m[14]+=desired-pivot.z;return pose;
}
std::array<Mat4,5> frontendRacerPose(const FrontendRacerProfile &profile,const FrontendCamera &camera,
                                   float &angle,float transition,float dt) {
    if(!std::isfinite(angle)||!std::isfinite(dt)||dt<0||!std::isfinite(transition)||transition<0||transition>1)
        throw std::runtime_error("Invalid racer preview time");
    angle=float(double(angle)+double(dt)*90);if(angle>1800)angle-=1800;
    auto ease=[](float t,float period) {
        const float phase=float(double(t)/period)*180;
        const float cosine=float(std::cos(double(phase)*3.14159265358979323846/180));
        return float((1.-cosine)*.5*period);
    };
    float heading=100.08f,pitch=0,bank=0;
    if(angle<540)heading=100.08f-ease(angle,540);
    else if(angle<900){bank=180-ease(angle-540,360);pitch=180;}
    else if(angle<1440)heading=280.08001708984375f-ease(angle-900,540);
    else bank=-ease(angle-1440,360);
    auto sine=[](float v){return float(std::sin(double(v)*3.14159265358979323846/180));};
    auto cosine=[](float v){return float(std::cos(double(v)*3.14159265358979323846/180));};
    const double sg=sine(heading),cg=cosine(heading),sa=sine(pitch),ca=cosine(pitch),sb=sine(bank),cb=cosine(bank);
    Mat4 root;
    root.m[0]=float(cb*cg-sb*sg*sa);root.m[1]=float(sb*cg*sa+cb*sg);root.m[2]=float(-sb*ca);
    root.m[4]=float(-ca*sg);root.m[5]=float(ca*cg);root.m[6]=float(sa);
    root.m[8]=float(cb*sg*sa+sb*cg);root.m[9]=float(sb*sg-cb*cg*sa);root.m[10]=float(cb*ca);
    const float scale=std::max(.001f,transition*4)*.5f*profile.scale;
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)root.m[c*4+r]*=scale;
    const auto center=(camera.eye+camera.target)*.5f;
    root.m[12]=center.x;root.m[13]=center.y;root.m[14]=center.z;
    std::array<Mat4,5> result;
    for(unsigned i=0;i<5;++i) {
        result[i]=root;const auto p=root.point(profile.offsets[i]);
        result[i].m[12]=p.x;result[i].m[13]=p.y;result[i].m[14]=p.z;
    }
    if(profile.sharedCockpit)result[0]=result[1]=result[2];
    return result;
}
void FrontendInspectionOrbit::reset(const FrontendCamera &camera) {
    const auto offset=camera.eye-camera.target;radius=length(offset);
    const auto direction=radius>.0001f?offset*(1/radius):Vec3{0,1,0};
    heading=frontendDroidHeading(-direction.x,direction.y);pitch=float(originalArcSinDegrees(std::clamp(direction.z,-1.f,1.f)));
}
FrontendCamera FrontendInspectionOrbit::step(Vec3 target,float horizontal,float vertical,float zoom,float dt) {
    if(!std::isfinite(dt)||dt<0||!std::isfinite(horizontal)||!std::isfinite(vertical)||!std::isfinite(zoom))
        throw std::runtime_error("Invalid inspection orbit input");
    heading=float(double(heading)+std::clamp(horizontal,-1.f,1.f)*double(dt)*105.);
    pitch=std::clamp(float(double(pitch)+std::clamp(vertical,-1.f,1.f)*double(dt)*67.5),-89.f,89.f);
    const float previousRadius=radius;
    if(zoom!=0)radius=std::clamp(float(double(radius)-std::clamp(zoom,-1.f,1.f)*double(dt)*800.),100.f,1336.f);
    auto rotation=originalPodPartRotation({},heading,{0,0,1});rotation=originalPodPartRotation(rotation,pitch,{1,0,0});
    const Vec3 direction{rotation.m[4],rotation.m[5],rotation.m[6]};
    auto eye=target+direction*radius;
    // Original floor/ceiling protection shortens the orbit ray, retaining its direction.
    if(eye.z<-147||eye.z>1066) {
        const float limit=eye.z<-147?-147.f:1066.f;
        const float factor=(target.z-limit)/(target.z-eye.z);
        eye=target+direction*(factor*radius);
    }
    if(radius!=previousRadius)radius=length(eye-target);
    return {eye,target};
}
Mat4 frontendGaragePropPose(unsigned index) {
    if(index>=4)throw std::runtime_error("Invalid garage equipment index");
    auto pose=originalPodPartRotation({},index==3?45:0,{1,0,0});
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)pose.m[c*4+r]*=.5f;
    pose.m[12]=781;pose.m[13]=index==3?-389:float(int(index)*100-522);pose.m[14]=index==3?-103:-157;
    return pose;
}
Mat4 frontendGarageRoot(const FrontendRacerProfile &profile) {
    return Mat4::translation({0,0,profile.garageHeight+50});
}
std::array<Mat4,5> frontendGaragePodPose(const FrontendRacerProfile &profile,double time) {
    const auto root=frontendGarageRoot(profile);
    return frontendDisplayPodPose(profile,time,{root.m[12],root.m[13],root.m[14]});
}
std::array<Mat4,5> frontendDisplayPodPose(const FrontendRacerProfile &profile,double time,Vec3 position) {
    if(!std::isfinite(time)||time<0)throw std::runtime_error("Invalid garage animation time");
    if(!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z))throw std::runtime_error("Invalid display position");
    float sine[8];
    for(unsigned i=0;i<8;++i) {
        const float degrees=float((i*.01+.1)*time*360.);
        sine[i]=float(std::sin(double(degrees)*3.14159265358979323846*.005555555555555556));
    }
    auto root=Mat4::translation(position);
    root.m[0]=root.m[5]=root.m[10]=70;
    auto offset=[](Mat4 &m,Vec3 v) {
        m.m[12]+=v.x;m.m[13]+=v.y;m.m[14]+=v.z;
    };
    auto wobble=[&](Mat4 &m,unsigned bob,unsigned tilt,float lift,float turn) {
        const float distance=sine[bob]*lift;
        for(unsigned r=0;r<3;++r)m.m[12+r]=float(double(m.m[8+r])*distance+m.m[12+r]);
        const auto axis=normalize(Vec3{m.m[4],m.m[5],m.m[6]});
        m=originalPodPartRotation(m,sine[tilt]*turn,axis);
    };
    std::array<Mat4,5> result;
    for(unsigned i=0;i<3;++i) {result[i]=root;offset(result[i],profile.offsets[i]*70);}
    wobble(result[0],3,1,.2f,5);wobble(result[1],4,2,.2f,5);
    result[3]=result[0];offset(result[3],(profile.offsets[3]-profile.offsets[0])*70);wobble(result[3],3,1,.2f,5);
    result[4]=result[1];offset(result[4],(profile.offsets[4]-profile.offsets[1])*70);wobble(result[4],2,0,.2f,5);
    result[2].m[14]=profile.garageHeight-52;wobble(result[2],5,1,.1f,10);
    if(profile.sharedCockpit)result[0]=result[1]=result[2];
    return result;
}
std::array<Mat4,3> frontendGarageShadowPose(const FrontendRacerProfile &profile,double time) {
    const auto parts=frontendGaragePodPose(profile,time);std::array<Mat4,3> shadows;
    for(unsigned i=0;i<3;++i) {
        auto &m=shadows[i];m.m[0]=m.m[5]=m.m[10]=70.f*.004f;
        // The retail loop leaves the outer engine's translation in its working
        // matrix when it places a four-engine pod's shared ground shadow.
        const auto &part=parts[profile.secondaryEngines&&i<2?i+3:i];
        m.m[12]=part.m[12];m.m[13]=part.m[13];m.m[14]=-157;
    }
    return shadows;
}
FrontendGarageBounds frontendGarageViewBounds(const FrontendGarageBounds &local,const std::array<bool,3> &present,
                                              const std::array<Mat4,3> &shadows) {
    FrontendGarageBounds result{};
    for(unsigned i=0;i<3;++i)if(present[i])for(unsigned edge=0;edge<2;++edge)result[i][edge]=shadows[i].point(local[i][edge]);
    if(!present[2])result[2]={Vec3{},Vec3{-10,-10,-10}};
    if(!present[0])result[0]=result[2];
    if(!present[1]) {
        result[1]=result[2];result[1][1].y=(result[2][0].y+result[2][1].y)*.5f;
        result[2][0].y=float((double(result[2][0].y)-double(result[2][1].y)*-5)*double(1.f/6));
        result[0][1].y=result[1][1].y;
    }
    return result;
}
std::array<FrontendCamera,4> frontendGarageUpgradeCameras(const std::array<Mat4,5> &parts,const FrontendGarageBounds &bounds) {
    const Vec3 right{parts[0].m[12],parts[0].m[13],parts[0].m[14]},
        left{parts[1].m[12],parts[1].m[13],parts[1].m[14]},
        cockpit{parts[2].m[12],parts[2].m[13],parts[2].m[14]};
    return {{{{bounds[0][1].x+200,bounds[0][1].y+300,right.z+200},{0,right.y,right.z}},
             {{cockpit.x+50,cockpit.y-300,-152},cockpit},
             {{cockpit.x-100,cockpit.y-500,cockpit.z+100},cockpit},
             {{bounds[1][0].x-300,bounds[1][1].y+300,-152},left}}};
}
FrontendCamera frontendGarageCamera(const std::array<Mat4,5> &parts,unsigned view,
    const FrontendCamera &current,bool preserveOffset,OriginalRandom &random) {
    if(view<20||view>25)throw std::runtime_error("Invalid garage pod viewpoint");
    FrontendCamera result;
    if(view!=20) {
        const unsigned part=view==21?2:view<24?view-22:view-21;
        const auto &m=parts[part];result.target={m.m[12],m.m[13],m.m[14]};
    }
    if(preserveOffset)result.eye=result.target+(current.eye-current.target);
    else {
        result.eye.z=result.target.z+400;
        result.eye.y=float(double(float(random.next()))*0x1p-31*500.-250.+result.target.y);
        result.eye.x=float(double(float(random.next()))*0x1p-31*500.-250.+result.target.x);
    }
    return result;
}
FrontendProjectorFrame updateFrontendProjector(float &angle,const FrontendProjectorInput &in,
    float dt,const std::function<uint32_t()> &random) {
    if(!std::isfinite(dt)||dt<0||!std::isfinite(in.transition)||in.transition<0||in.transition>1||
       !std::isfinite(in.extra)||in.extra<0||in.extra>1)
        throw std::runtime_error("Invalid projector transition");
    FrontendProjectorFrame out;
    const float t=in.primary?in.transition:0;
    out.light.ambient=Vec3{80,75,50}*(1-t)+Vec3{20,65,40}*t;
    out.light.colour=Vec3{235,100,0}*(1-t)+Vec3{255,255,200}*t;
    Vec3 direction=in.target-in.eye;direction.z=400;
    out.light.direction=Vec3{0,-100,400}*(1-t)+direction*t;
    angle=float(double(angle)+double(dt)*9.);
    if(angle>360)angle-=360;
    if(in.transition==0)angle=0;
    auto colour=[&](unsigned node) {
        const auto value=random();if(value>0x7fffffff)throw std::runtime_error("Invalid original RNG");
        out.alpha[node]=int(double(value)*0x1p-31*24.+8.);out.scroll[node]=true;
    };
    auto visibility=[&](unsigned node,float transition) {
        out.visibilityChanged[node]=true;out.visible[node]=transition>0;
    };
    float coneTransition=in.transition;
    for(unsigned index=0;index<2;++index) {
        const unsigned node=index?8:2;
        if(!in.present[node])continue;
        if(!(index?in.secondary:in.primary))coneTransition=0;
        const float xy=coneTransition>=.5f?(coneTransition-.5f)*2:.1f;
        const float z=coneTransition>=.5f?1:coneTransition*2;
        auto m=originalPodPartRotation({},angle,{0,0,1});
        for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)
            m.m[col*4+row]=(m.m[col*4+row]*1.5f)*(col==2?z:xy);
        m.m[12]=in.rest[index].x;m.m[13]=in.rest[index].y;m.m[14]=in.rest[index].z;
        out.transforms[node]=m;out.transformed[node]=true;colour(node);visibility(node,coneTransition);
    }
    for(unsigned side=0;side<2;++side) {
        const unsigned node=side?4:5,glow=side?7:6;
        const float amount=side?in.extra:(in.secondary?in.transition:0);
        if(!in.present[node])continue;
        auto pos=in.rest[side?2:3];pos.z=float(double(pos.z)-(1.-amount)*117.);
        out.transforms[node]=Mat4::translation(pos);out.transformed[node]=true;
        if(in.present[glow]) {visibility(glow,amount);if(amount>0)colour(glow);}
    }
    return out;
}
FrontendProjector loadFrontendProjector(const Bytes &model,const Bytes &textures,const FrontendCamera &camera) {
    FrontendProjector out;out.geometry=parseFrontendScene(model,textures);out.presentationHeight=camera.target.z;
    if(model.u32(0)!=0x50757070||model.u32(40)!=0xffffffff)
        throw std::runtime_error("Expected nine-header holotable puppet");
    for(unsigned i=0;i<9;++i) {out.headers[i]=model.u32(4+i*4);out.input.present[i]=out.headers[i]!=0;}
    for(unsigned i=0;i<4;++i) {
        const unsigned header=std::array<unsigned,4>{2,8,4,5}[i];
        if(!out.headers[header])throw std::runtime_error("Missing projector platform");
        out.input.rest[i]=model.vec(out.headers[header]+64);
    }
    // Original 0x45bb80 and Elmo type 6: cantina target XY, floor Z=-60,
    // facing the authored entry eye, at 0.2 model scale.
    const float yaw=float(std::atan2(double(camera.target.x-camera.eye.x),double(camera.eye.y-camera.target.y))*180./3.14159265358979323846+180.);
    auto root=originalPodPartRotation({},yaw,{0,0,1});
    for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)root.m[col*4+row]*=.2f;
    root.m[12]=camera.target.x;root.m[13]=camera.target.y;root.m[14]=-60;
    for(auto &node:out.geometry.transformNodes)if(node.source==out.headers[0])node.local=root;
    for(const auto &mesh:out.geometry.meshes) {
        const auto material=model.u32(mesh.sourceMesh);out.meshMaterials.push_back(material);
        if(!material)continue;
        const auto texture=model.u32(material+8);auto &surface=out.surfaces[material];
        for(unsigned axis=0;axis<2;++axis) {
            surface.offset[axis]=model.i16(material+4+axis*2);
            surface.resolution[axis]=texture?model.i16(texture+4+axis*2):0;
        }
    }
    return out;
}
Vec3 frontendProjectorPosition(const FrontendProjector &projector,unsigned header) {
    if(header>=projector.headers.size()||!projector.headers[header])throw std::runtime_error("Missing projector position");
    for(unsigned i=0;i<projector.geometry.transformNodes.size();++i)
        if(projector.geometry.transformNodes[i].source==projector.headers[header]) {
            const auto &m=projector.geometry.animatedWorldTransforms.at(i);return {m.m[12],m.m[13],m.m[14]};
        }
    throw std::runtime_error("Missing projector transform");
}
FrontendProjectorFrame FrontendProjector::update(float dt,const std::function<uint32_t()> &random) {
    auto frame=updateFrontendProjector(angle,input,dt,random);
    auto &g=geometry;
    updateTrackTextureAnimations(g,dt);
    for(const auto &animation:g.textureAnimations)for(unsigned mesh:animation.meshes) {
        auto &surface=surfaces.at(meshMaterials.at(mesh));const auto axis=animation.axis;
        surface.offset[axis]=int(std::lround(-g.meshes.at(mesh).textureOffset[axis]*surface.resolution[axis]));
    }
    for(unsigned i=0;i<g.transformNodes.size();++i) {
        auto &node=g.transformNodes[i];
        for(unsigned h=0;h<9;++h)if(headers[h]==node.source&&frame.transformed[h])node.local=frame.transforms[h];
        const auto local=node.pivotEnabled?pivotedNodeTransform(node.local,node.pivot):node.local;
        g.animatedWorldTransforms[i]=node.parent<0?local:g.animatedWorldTransforms.at(node.parent)*local;
    }
    meshTransforms.resize(g.meshes.size());meshVisible.assign(g.meshes.size(),true);
    std::array<bool,9> scrolled{};
    for(unsigned i=0;i<g.meshes.size();++i) {
        auto &mesh=g.meshes[i];
        meshTransforms[i]=mesh.transformNode<0?Mat4{}:gameTransformToVR(g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
        for(auto path=mesh.visualPath;path;path=path->parent)for(unsigned h=0;h<9;++h)if(headers[h]&&headers[h]==path->source) {
            if(frame.visibilityChanged[h]&&!frame.visible[h])meshVisible[i]=false;
            if(frame.alpha[h]>=0) {mesh.courseMaterial.primitive={0,1,0};mesh.courseMaterial.primitiveAlpha=frame.alpha[h]/255.f;}
            // Retail scrolls only the first material under each controlled node.
            // Preserve texture animation updates separately from this command.
            if(frame.scroll[h]&&!scrolled[h]&&meshMaterials[i]) {
                auto &surface=surfaces.at(meshMaterials[i]);
                for(unsigned axis=0;axis<2;++axis)if(surface.resolution[axis]>0) {
                    const int resolution=surface.resolution[axis];
                    int offset=int(double(surface.offset[axis])+double(.11f)*resolution);
                    if(offset>resolution)offset-=resolution;if(offset<0)offset+=resolution;
                    surface.offset[axis]=offset;
                }
                scrolled[h]=true;
            }
        }
    }
    // A material may be referenced by several meshes or projector nodes.
    for(unsigned i=0;i<g.meshes.size();++i)if(meshMaterials[i]) {
        const auto &surface=surfaces.at(meshMaterials[i]);
        for(unsigned axis=0;axis<2;++axis)if(surface.resolution[axis]>0)
            g.meshes[i].textureOffset[axis]=-float(surface.offset[axis])/surface.resolution[axis];
    }
    return frame;
}
bool stepFrontendCamera(const FrontendCameraContext &c,float dt,float speed,
                        Vec3 target,Vec3 start,Vec3 &position,float &carriedSpeed) {
    if(!std::isfinite(dt)||dt<0||!std::isfinite(speed)||speed<=0)
        throw std::runtime_error("Invalid front-end camera step");
    float decelSpan=1600,rate=1;
    if(c.screen==17||c.screen==18||(c.screen==8&&c.inspectTime>=5)||
       (c.screen==3&&c.fadeState==0)) {decelSpan=320;rate=.2f;}
    else if(c.screen==16) {decelSpan=80;rate=.05f;}
    const float step=dt*60000.f*rate*speed;
    Vec3 remaining=target-position;
    const float distance=length(remaining);
    const float radius=std::min(length(target-start)*.5f,step*6.f);
    float carried=carriedSpeed;
    if(distance<radius||step<=carried) {
        if((distance<radius||carried<step)&&distance<radius&&distance>1) {
            if(c.pendingScreen!=-1&&c.screen!=18)return true;
            carried=std::sqrt(distance/(decelSpan*speed))*decelSpan*speed;
        }
    } else {
        carried=std::min(step,carried+speed*dt*2000.f);
    }
    if(distance>1) {
        remaining=normalize(remaining);
        position=position+remaining*(carried*dt);
        if(dot(remaining,target-position)>=0) {carriedSpeed=carried;return false;}
    }
    position=target;carriedSpeed=0;return true;
}
void FrontendCameraMove::focus(const std::array<FrontendCamera,40> &cameras,
                               unsigned item,int nextScreen,bool preserveStart) {
    const auto destination=cameras.at(item);
    if(!preserveStart)start=current;
    target=destination;camera=item;moving=true;
    if(nextScreen!=-1)pendingScreen=nextScreen;
}
bool FrontendCameraMove::advance(FrontendCameraContext context,float dt) {
    if(!moving)return true;
    context.pendingScreen=pendingScreen;
    if(cachedTarget.x!=target.target.x||cachedTarget.y!=target.target.y||cachedTarget.z!=target.target.z) {
        cachedTarget=target.target;
        const auto offset=current.target-current.eye;
        if(length(offset)>500)current.target=current.eye+normalize(offset)*500.f;
    }
    const bool look=stepFrontendCamera(context,dt,1.5f,target.target,start.target,current.target,targetSpeed);
    const bool eye=stepFrontendCamera(context,dt,1.f,target.eye,start.eye,current.eye,eyeSpeed);
    if(look&&eye) {moving=false;start=current;return true;}
    return false;
}
FrontendScreenSetup setupFrontendScreen(FrontendScreen screen,FrontendScreen previous) {
    FrontendScreenSetup result;
    switch(screen) {
    case FrontendScreen::Main:break;
    case FrontendScreen::Inspect:result.room=2;result.camera=20;break;
    case FrontendScreen::Racer:
        result.previewFlags={1,1,0};
        if(previous==FrontendScreen::Planet)result.camera=37;
        break;
    case FrontendScreen::Planet:
    case FrontendScreen::Track:
        result.previewFlags={1,0,0};
        if((screen==FrontendScreen::Planet&&previous==FrontendScreen::Track)||
           (screen==FrontendScreen::Track&&previous==FrontendScreen::Planet)) {
            result.camera=37;result.transition=1;
        }
        break;
    default:throw std::runtime_error("Unsupported front-end screen setup");
    }
    return result;
}
namespace {
float advanceHoloAngle(float angle,float speed,float dt) {
    const double value=double(speed)*dt+angle;
    angle=float(value>360.?value-360.:value);
    if(angle<0)angle+=360;
    return angle;
}
Mat4 holoRotation(float spin,float tilt,const Mat4 &camera,const Mat4 &holo) {
    const Vec3 up{camera.m[8],camera.m[9],camera.m[10]};
    const Vec3 forward{camera.m[4],camera.m[5],camera.m[6]};
    return originalPodPartRotation({},tilt,forward)*originalPodPartRotation({},spin,up)*holo;
}
void scaleAndPlace(Mat4 &matrix,float scale,Vec3 position) {
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<4;++r)matrix.m[c*4+r]*=scale;
    matrix.m[12]=position.x;matrix.m[13]=position.y;matrix.m[14]=position.z;
}
}
unsigned frontendPlanetModel(unsigned planet) {
    static const std::array<unsigned,8> models{79,117,118,253,119,116,82,121};
    return models.at(planet);
}
FrontendPlanetSystem initializeFrontendPlanets(const std::function<uint32_t()> &random) {
    // Original Init 0x45adcb..0x45b11d. Preserve random-call order, float stores,
    // and the unusual unwrapped tilt and twice-updated moon angle fields.
    FrontendPlanetSystem result{};
    auto unit=[&]() {
        const auto value=random();
        if(value>0x7fffffffu)throw std::runtime_error("Invalid original random value");
        return double(value)*0x1p-31;
    };
    auto sign=[&]() { return unit()<.5?-1.:1.; };
    constexpr unsigned counts[]{2,1,1,2,3,3,0,3};
    unsigned first=0;
    for(unsigned p=0;p<8;++p) {
        const unsigned count=counts[p];
        result.moonRanges[p]=p==6?std::array<int,2>{-1,-2}:
            std::array<int,2>{int(first),int(first+count)-1};
        auto &s=result.planets[p];
        s.tilt=float(unit()*360.);
        if(p!=6 && ((s.tilt>45&&s.tilt<135)||(s.tilt>225&&s.tilt<315)))s.tilt+=90;
        s.spin=float(unit()*360.);s.unusedAngle=float(unit()*360.);
        const double spinSign=sign();const double speed=(unit()*10.+5.)*spinSign;
        s.speed=float(p==6?speed*5.:speed);
        const double unusedSign=sign();s.unusedSpeed=float((unit()*5.+10.)*unusedSign+s.speed);
        for(unsigned i=0;i<count;++i) {
            auto &m=result.moons[first+i];
            m.angle=float((unit()*360.)/count+(double(i)*360.)/count);
            const double magnitude=unit()*15.+45.-double(i)*20.;m.speed=float(magnitude*sign());
            const double x=unit()*10.+65.+double(i)*40.;m.radius.x=float(x*sign());
            const double y=unit()*10.+65.+double(i)*40.;m.radius.y=float(y*sign());
            const double zSign=sign();m.radius.z=float((unit()*40.+5.)*zSign);
            m.scale=float((unit()*0.009999999999999998+.005+double(i)*.01)*15.f);
        }
        first+=count;
    }
    return result;
}
void updateFrontendPlanet(FrontendPlanetState &s,float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid hologram time");
    s.spin=advanceHoloAngle(s.spin,s.speed,dt);
    s.unusedAngle=advanceHoloAngle(s.unusedAngle,s.unusedSpeed,dt);
}
void updateFrontendMoon(FrontendMoonState &s,float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid hologram time");
    // DrawHoloPlanet advances this same field twice (0x4568e3 and 0x456928).
    s.angle=advanceHoloAngle(s.angle,s.speed,dt);
    s.angle=advanceHoloAngle(s.angle,s.speed,dt);
}
Mat4 frontendPlanetTransform(unsigned planet,const FrontendPlanetState &s,
    const Mat4 &camera,const Mat4 &holo,Vec3 center,float transition,float planetScale) {
    frontendPlanetModel(planet); // Validate the original index, including Oovo IV's special scale.
    auto matrix=holoRotation(s.spin,s.tilt,camera,holo);
    const float base=transition*.1f;
    scaleAndPlace(matrix,planet==6?float(double(base)*1.5):planetScale*base,center);
    return matrix;
}
Mat4 frontendMoonTransform(const FrontendPlanetState &planet,const FrontendMoonState &moon,
    const Mat4 &camera,const Mat4 &holo,Vec3 center,float transition) {
    const double radians=double(moon.angle)*3.14159265358979323846/180.;
    const float sn=float(std::sin(radians)),co=float(std::cos(radians));
    const Vec3 right{camera.m[0],camera.m[1],camera.m[2]},
        forward{camera.m[4],camera.m[5],camera.m[6]},up{camera.m[8],camera.m[9],camera.m[10]};
    center=center+right*float(double(moon.radius.x)*sn*transition);
    center=center+forward*float(double(co)*transition*moon.radius.y);
    center=center+up*float(double(moon.radius.z)*co*transition);
    auto matrix=holoRotation(moon.angle,planet.tilt,camera,holo);
    scaleAndPlace(matrix,moon.scale*transition,center);
    return matrix;
}
unsigned frontendTrackPreviewAlpha(uint32_t random) {
    if(random>0x7fffffffu)throw std::runtime_error("Invalid original random value");
    // Retail 0x456dcf: 31-bit RNG, x87 intermediates, truncation to integer.
    return unsigned(double(random) * 0x1p-31 * 60. + 170.);
}
const FrontendTrackPreview &frontendTrackPreview(unsigned track) {
    // Retail LoadMapPartModels 0x457cf0; DrawTrackPreview 0x456c70's
    // two switch tables provide the individual scale and world-space offset.
    static const std::array<FrontendTrackPreview,25> layouts{{
        {279,1.5f,{}}, {280,1.5f,{}}, {177,1.2f,{}}, {178,1.f,{}},
        {179,.8f,{0,0,2}}, {122,1.2f,{}}, {180,1.5f,{-4,0,-2}},
        {181,1.5f,{-4,0,0}}, {185,1.3f,{0,0,-1}}, {186,1.5f,{-4,0,0}},
        {187,1.5f,{-2,0,2}}, {188,1.7f,{-2,0,4}}, {236,1.5f,{}},
        {249,2.2f,{}}, {250,1.8f,{-1,0,1}}, {191,2.3f,{0,0,-12}},
        {189,5.f,{-4,0,1}}, {190,1.2f,{0,0,2}}, {192,1.2f,{0,0,2}},
        {193,1.3f,{-4,0,-2}}, {194,1.f,{0,0,-5}}, {195,1.f,{0,0,-6}},
        {182,2.3f,{-4,0,-6}}, {183,2.5f,{16,0,2}}, {184,2.5f,{-6,0,12}}
    }};
    return layouts.at(track);
}
Mat4 frontendTrackPreviewTransform(unsigned track, const Mat4 &camera, Vec3 target,
                                   float transition) {
    if (!std::isfinite(transition) || transition < 0 || transition > 1)
        throw std::runtime_error("Invalid front-end transition");
    const auto &layout = frontendTrackPreview(track);
    const Vec3 right{camera.m[0],camera.m[1],camera.m[2]};
    const Vec3 forward{camera.m[4],camera.m[5],camera.m[6]};
    // Original AddRotation...After uses row-vector multiplication. Our matrices
    // use columns, so apply each resulting rotation on the left.
    Mat4 transform = originalPodPartRotation({},160,forward) *
                     originalPodPartRotation({},90,right);
    const float scale = (transition * .0018f) * layout.scaleMultiplier;
    for (unsigned c=0;c<3;++c)
        for (unsigned r=0;r<4;++r)transform.m[c*4+r] *= scale;
    const Vec3 eye{camera.m[12],camera.m[13],camera.m[14]};
    const auto position = eye * .6667f + target * .3333f + layout.offset;
    transform.m[12]=position.x;transform.m[13]=position.y;transform.m[14]=position.z;
    return transform;
}
}
