// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller_annotations.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
int main(){try{
    const auto alignment=controllerModelAlignment();
    const auto origin=alignment.point({}),handle=alignment.point({0,-1,0})-origin,face=alignment.point({0,0,1})-origin;
    require(handle.z>.999f&&std::abs(handle.y)<.001f&&face.y>.999f&&std::abs(face.z)<.001f,
            "Grip model alignment is not the required -90-degree X rotation");
    for(unsigned hand=0;hand<2;++hand){
        const auto model=touchControllerMesh(hand);
        require(model.vertices.size()>500&&model.indices.size()>1500,"Touch model is missing authored geometry");
        for(unsigned button=0;button<unsigned(ControllerButton::Count);++button){
            const auto highlight=touchControllerHighlightMesh(hand,ControllerButton(button));
            require(!highlight.vertices.empty()&&!highlight.indices.empty(),"Button highlight is empty");
        }
    }
    const auto neutral=controllerGuide(3,0,0),turned=controllerGuide(3,.25f,0);
    require(std::abs(neutral.poses[0].m[1])<.001f&&std::abs(turned.poses[0].m[1])>.3f&&
            std::abs(turned.poses[1].m[1])>.3f,"Two-hand steering guide did not animate both controllers");
    const auto left=controllerGuide(1,.25f,0),right=controllerGuide(2,.25f,0),tips=controllerGuide(4,.25f,0);
    require(std::abs(left.poses[0].m[1])>.3f&&std::abs(left.poses[1].m[1])<.2f,
            "Left-hand guide animated the wrong controller");
    require(std::abs(right.poses[0].m[1])<.2f&&std::abs(right.poses[1].m[1])>.3f,
            "Right-hand guide animated the wrong controller");
    require(tips.poses[0].m[6]*tips.poses[1].m[6]<0,"Tip-difference guide did not oppose the controller tips");
    for(unsigned step=0;step<10;++step)require(controllerGuide(0,0,step).hint&&*controllerGuide(0,0,step).hint,
                                                "Button guide omitted a control hint");
    require(controllerGuide(0,0,0).highlightedButton==ControllerButton::Stick,
            "Thumbstick steering guide did not highlight steering input");
    require(std::abs(controllerGuide(0,.25f,0).stickX)>.99f,
            "Thumbstick steering guide did not animate the stick");
    for (int mode=0; mode<7; ++mode) for (unsigned step=0; step<13; ++step) {
        const auto normal=controllerGuide(mode,.25f,step);
        const auto swapped=controllerGuide(mode,.25f,step,true);
        const bool system=normal.highlightedButton==ControllerButton::Menu;
        require(swapped.highlightedHand==(system?normal.highlightedHand:1-normal.highlightedHand),
                "Incorrect hand for left-handed controller hint");
        require((std::string_view(normal.hint)==swapped.hint)==system,"Incorrect swapped hint");
    }
    require(std::string_view(controllerGuide(0,0,0,true).hint)=="Right thumbstick - steer",
            "Swapped steering hint must follow right stick");
    using Shape=SteeringGuideShape;
    const Shape expected[][2]={{Shape::Stick,Shape::None},{Shape::Roll,Shape::None},
        {Shape::None,Shape::Roll},{Shape::Roll,Shape::Roll},{Shape::Pitch,Shape::Pitch},{Shape::None,Shape::None},{Shape::None,Shape::None}};
    for (int mode=0; mode<7; ++mode) for (unsigned hand=0; hand<2; ++hand) {
        auto shape=steeringGuideShape(hand,mode);
        require(shape==expected[mode][hand],"Wrong steering hand or motion plane");
        auto motion=controllerMotionMesh(hand,shape);
        require(motion.indices.empty()==(shape==Shape::None),"Unexpected movement geometry");
        Vec3 low{1,1,1},high{-1,-1,-1};
        for (auto i:motion.indices) {
            auto p=motion.vertices.at(i).p;
            low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        }
        if (shape==Shape::Roll)
            require(high.x-low.x>.095f && high.y-low.y>.095f && high.z-low.z>.009f &&
                    high.z-low.z<.012f,"Grip ribbon must wrap around the controller with width along its axis");
        if (shape==Shape::Pitch)
            require(high.y>.035f && low.y<-.035f && high.z<-.03f && high.z-low.z>.015f &&
                    high.x-low.x>.009f && high.x-low.x<.012f,"Tilt ribbon must wrap around the neck with width across the controller");
        const auto fitted=Mat4::translation({0,-.020f,-.046f})*controllerPitch(-1.04719755f);
        const auto bundled=controllerMotionFrame(hand,shape,{}),runtime=controllerMotionFrame(hand,shape,{},fitted);
        if(shape!=Shape::None)
            require(length(inverseRigid(controllerModelAlignment()).point(bundled.point({}))-
                           inverseRigid(fitted).point(runtime.point({})))<1e-6f,"Steering guide left the drawn controller");
        auto labels=raceControllerLabels(hand,mode,false);
        require(labels[unsigned(ControllerButton::Trigger)]==(mode==6?(hand?"CHARGE":"SLIDE"):(hand?"THROTTLE":"BRAKE")),"Wrong trigger label");
        require((labels[unsigned(ControllerButton::Grip)]=="SET REST")==(mode==6),"Wrong grip label");
        require(hand || mode==6 || labels[unsigned(ControllerButton::Grip)]=="SLIDE","Slide button is not labelled");
        require(hand || labels[0]==(mode==0?"STEER\nCLICK ROLL":"CLICK\nROLL LEFT"),"Stick labelled for the wrong scheme");
        require(hand ? labels[unsigned(ControllerButton::Secondary)]=="VIEW" :
                       labels[unsigned(ControllerButton::Menu)]=="PAUSE","Wrong view or pause label");
    }
    for(unsigned hand=0;hand<2;++hand) {
        const std::string side=hand?"right":"left";
        const auto model=readControllerModel(Bytes::read("assets/grips/grip-"+side+".rqcm"));
        const auto surfaces=controllerSurfaceMesh(model,hand);
        const auto labels=raceControllerLabels(hand,0,false);
        const auto layout=controllerLabelText(labels);
        require(std::count(layout.begin(),layout.end(),'\t')==labels.size()-1,"Lost a control tile");
        require(layout.find(hand?"SLIDE/PITCH\nCLICK TAUNT":"ROLL\nRIGHT")!=std::string::npos,
                "Two-line control mapping was lost");
        constexpr int tile=controller_visual_detail::legendTile;
        // Exercise the full print area, including the outer antialiased
        // edge, independently of the Android device's installed font.
        std::vector<uint8_t> mask(tile*tile*labels.size());
        for(unsigned i=0;i<labels.size();++i) {
            const bool face=i==unsigned(ControllerButton::Primary)||i==unsigned(ControllerButton::Secondary);
            const int halfHeight=i==unsigned(ControllerButton::Grip)?26:face?31:40;
            for(int y=0;y<tile;++y) for(int x=0;x<tile;++x) {
                const float dx=std::abs(x+.5f-tile*.5f),dy=std::abs(y+.5f-tile*.5f);
                if ((dx<64 && dy<halfHeight) || (face && dx<59 && dy<40))
                    mask[(i*tile+y)*tile+x]=dx>63?128:255;
            }
        }
        const auto text=controllerSurfaceText(mask,-1);
        // Every lit texel must land on a triangle of the corresponding moving
        // control. This catches clipped second lines and swapped/mirrored parts.
        std::vector<bool> covered(text.width*text.height);
        for(size_t t=0;t<surfaces.indices.size();t+=3) {
            Vec3 points[3];
            for(unsigned k=0;k<3;++k) {
                const auto index=surfaces.indices[t+k];
                const auto &v=surfaces.vertices.at(index);
                require(length(v.p-model.mesh.vertices.at(index).p)<1e-7f,"Detached controller lettering");
                points[k]={v.u*text.width,v.v*text.height,0};
            }
            const auto a=points[0],b=points[1],c=points[2];
            for(int y=int(std::min({a.y,b.y,c.y}));y<=int(std::max({a.y,b.y,c.y}));++y)
                for(int x=int(std::min({a.x,b.x,c.x}));x<=int(std::max({a.x,b.x,c.x}));++x) {
                    const Vec3 p{x+.5f,y+.5f,0};
                    const float ab=cross(b-a,p-a).z,bc=cross(c-b,p-b).z,ca=cross(a-c,p-c).z;
                    if((ab>=0&&bc>=0&&ca>=0)||(ab<=0&&bc<=0&&ca<=0))
                        covered.at(y*text.width+x)=true;
                }
        }
        std::array<int,unsigned(ControllerButton::Count)> ink{};
        for(size_t pixel=0;pixel<covered.size();++pixel) if(text.rgba[pixel*4+3]) {
            require(text.rgba[pixel*4+3]==mask[pixel],"Antialias coverage was lost");
            require(covered[pixel],"Action lettering extends beyond a control surface");
            ++ink[pixel/(text.width*text.width)];
        }
        for(int count:ink) require(count>0,"A mapped control has no surface lettering");
    }
    std::cout<<"PASS controller models, action labels, grip rings, tip arcs and thumbstick steering across seven modes\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
