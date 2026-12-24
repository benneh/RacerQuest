// SPDX-License-Identifier: AGPL-3.0-or-later
#include "menu_pointer.hpp"
#include "menu_beam.hpp"
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace rq;
static void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
static void checkProfileReachability() {
    // Try every starting control on empty, short and full lists, including
    // different side-button widths for translated labels.
    for (int count=0;count<=12;++count) for (int width : {160,240,300,360}) {
        MenuRects rects{{90,360,width,404},{90,420,width,464},{0,840,360,890},{1040,760,1200,880}};
        std::vector<int> actions{count,count+1,count+2,count+3};
        for (int i=0;i<count;++i) {
            actions.push_back(i);
            rects.push_back({430,332+24*i,850,356+24*i});
        }
        for (int start : actions) {
            std::vector<bool> reached(actions.size());
            std::vector<int> queue{start};
            reached[start]=true;
            for (size_t i=0;i<queue.size();++i) {
                for (int sign : {1,-1}) for (int axis : {0,1}) {
                    const int id=profileNeighbour(rects,actions,count,queue[i],sign*axis,sign*(1-axis));
                    if (id>=0 && !reached.at(id)) {
                        reached[id]=true;
                        queue.push_back(id);
                    }
                }
            }
            require(queue.size()==actions.size(),"Profile control unreachable with stick");
        }
    }
}
int main() {
    try {
        checkProfileReachability();
        // Representative published profile geometry in 1280x960 coordinates.
        MenuRects profile{{90,360,300,402},{90,420,300,462},{0,840,360,890},{1040,760,1200,880}};
        for (int y=332;y<620;y+=24) profile.push_back({430,y,850,y+24});
        require(menuNeighbour(profile,0,0,1)==1 && menuNeighbour(profile,1,0,1)==2,
                "Down skipped the left column");
        require(menuNeighbour(profile,2,1,0)==3 && menuNeighbour(profile,3,-1,0)==2,
                "Footer buttons are not horizontal neighbours");
        const std::vector<int> actions{12,13,14,15,0,1,2,3,4,5,6,7,8,9,10,11};
        auto navigate=[&](int id,int x,int y){return profileNeighbour(profile,actions,12,id,x,y);};
        require(navigate(15,0,-1)==11 && navigate(11,0,1)==15,"OK and bottom racer are not vertical neighbours");
        require(navigate(0,1,0)==15 && navigate(15,-1,0)==14 && navigate(14,1,0)==15,"Roster and footer actions");
        require(navigate(0,0,-1)<0 && navigate(11,0,-1)==10,"Roster edge or up");
        require(profileNeighbour(profile,{22,23,24,25,4,5,6,7,8,9,10,11,12,13,14,15},22,15,0,1)==16,
                "Did not advance beyond the last visible racer");
        for (int button : {0,1}) {
            int row=menuNeighbour(profile,button,1,0);
            require(row>=4 && menuNeighbour(profile,row,-1,0)==button,"Side button to roster and back");
        }
        require(menuNeighbour(profile,4,0,-1)==-1 && menuNeighbour(profile,0,-1,0)==-1,
                "Stick wrapped into an unrelated column");
        require(menuNeighbour({{0,0,60,24},{0,0,0,0},{80,0,140,24}},0,1,0)==2,
                "Dialog did not skip hidden button");
        require(menuNeighbour({},0,1,0)==-1 && menuNeighbour(profile,-1,0,1)==-1,
                "Stale selection followed a control");
        for (unsigned i=0;i<upgradeRects().size();++i)
            require(upgradePointerOption(menuRectCenter(upgradeRects()[i]))==int(i),"Upgrade beam and hit disagree");

        MenuBeam beams[2];
        const Mat4 controller=Mat4::translation({-.25f,-.2f,1});
        const Vec3 surface{-.25f,-.2f,0};
        beams[0].update(controller,true,surface,2,0,surface,false,false,.12f,0);
        beams[1].update(Mat4{},false,{},-1,0,{},false,false,.01f,0);
        require(beams[0].visible && beams[1].visible && beams[0].row==2 && beams[1].row<0,
                "One hand suppressed the other");
        require(length(beams[0].end-surface)<1e-6f && length(beams[1].end-Vec3{0,0,-2.5f})<1e-6f,
                "Incorrect panel or free-space tip");
        using G=MenuBeamGeometry;
        G geometry;
        const auto topology=G::mesh();
        require(topology.visibleFaces==1 && topology.translucent,"Back walls must not double the glow");
        require(topology.vertices.size()==geometry.vertices.size(),"Beam vertex buffer mismatch");
        for (unsigned i : topology.indices) require(i<geometry.vertices.size(),"Beam index out of range");
        for(unsigned hand=0;hand<2;++hand) {
            const auto grip=Mat4::translation({.1f,-.2f,.05f})*Mat4::yaw(.7f)*controllerPitch(-.6f);
            const auto local=inverseRigid(grip).point(menuBeamEmitter(hand,grip));
            require(length(local-Vec3{hand?-.007f:.007f,-.020f,.004f})<1e-6f,
                    "Emitter left its position inside the mirrored controller shell");
            // Headset models bring their own alignment. The laser must leave the same
            // point on the drawn shell, not where the bundled grip would have been.
            const auto fitted=Mat4::translation({0,-.020f,-.046f})*controllerPitch(-1.04719755f);
            const auto onShell=inverseRigid(grip*fitted).point(menuBeamEmitter(hand,grip,fitted));
            require(length(onShell-Vec3{hand?-.007f:.007f,-.004f,-.020f})<1e-6f,
                    "Emitter ignored the headset model's alignment");
            const Vec3 originalEnd=beams[hand].end;
            beams[hand].start=menuBeamEmitter(hand,grip);
            auto curve=beams[hand].curve();
            require(length(curve.back()-originalEnd)<1e-6f,"Emitter offset changed the selected point");
            geometry.set(hand,beams[hand]);
            const auto axis=normalize(curve.back()-curve[G::samples-2]);
            for(unsigned i=0;i<G::samples;++i)
                curve[i]=curve[i]-axis*(G::radius*float(i)/(G::samples-1));
            const auto *beam=geometry.vertices.data()+hand*G::stride;
            for(unsigned i=0;i<G::stride;++i) {
                const auto &rgb=beam[i].color;
                if(i<2*G::tube)
                    require(rgb[0]==0x2E && rgb[1]==0x67 && rgb[2]==0xF8,"Beam outline or tip lost #2E67F8");
                else
                    require(rgb[0]==255 && rgb[1]>=250 && rgb[2]>=240,"Beam core lost its white highlight");
            }
            for(unsigned layer=0;layer<G::layers;++layer) {
                const auto *shell=beam+layer*G::tube;
                const float radii[]={1,.68f,.36f};
                const float radius=.00525f*radii[layer];
                require(length(shell[G::tube-2].p-curve.front())<1e-6f &&
                        length(shell[G::tube-1].p-curve.back()-axis*radius)<1e-6f,"Cap pole detached");
                for(unsigned j=0;j<G::sides;++j) {
                    float height=0;
                    for(unsigned i=G::samples;i<G::rings;++i) {
                        const auto p=shell[i*G::sides+j].p-curve.back();
                        require(std::abs(length(p)-radius)<1e-6f && dot(p,axis)>height && dot(p,axis)<radius,
                                "Dome bulged or folded");
                        height=dot(p,axis);
                    }
                }
                for(unsigned i=0;i<G::samples;++i) {
                    const auto *ring=shell+i*G::sides;
                    const auto tangent=normalize(curve[std::min(i+1,G::samples-1)]-curve[i?i-1:0]);
                    for(unsigned j=0;j<G::sides;++j) {
                        const Vec3 spoke=ring[j].p-curve[i];
                        require(std::abs(length(spoke)-radius)<1e-6f && std::abs(dot(spoke,tangent))<1e-6f,
                                "Non-circular or slanted laser cross-section");
                        const Vec3 next=ring[(j+1)%G::sides].p-curve[i];
                        require(dot(cross(spoke,next),tangent)>.35f*radius*radius,"Flat or reversed ring");
                    }
                }
            }
            require(length(beam[G::tube-1].p-originalEnd)<1e-6f,"Outer tip missed contact");
            const auto before=geometry.vertices;
            auto changed=beams[hand];
            changed.row=hand?3:-1;
            changed.pressed=hand;
            changed.hover=hand?1:0;
            changed.wobble=hand?1:0;
            geometry.set(hand,changed);
            for(unsigned i=0;i<G::stride;++i) {
                const auto &old=before[hand*G::stride+i];
                require(std::equal(std::begin(old.color),std::end(old.color),std::begin(beam[i].color)),
                        "Interaction changed colour or brightness");
            }
            for(unsigned i=0;i<G::samples;++i) {
                const auto *ring=beam+i*G::sides;
                require(std::abs(length(ring[0].p-ring[G::sides/2].p)-2*G::radius)<1e-6f,
                        "Interaction changed width");
            }
        }
        for(auto &v:geometry.vertices)require(std::isfinite(length(v.p)), "Nonfinite beam vertex");
        require(geometry.vertices[0].color[3]==213&&geometry.vertices[G::stride].color[3]==213,
                "Missing beam opacity");
        // Looking along the nominal right axis used to collapse a ribbon.
        MenuBeam axial;
        axial.update(Mat4{},false,{},-1,0,{},false,false,.01f,0);
        axial.end={1,0,0};
        geometry.set(0,axial);
        for(unsigned i=0;i<G::sides;++i)
            require(std::abs(length(geometry.vertices[i].p)-.00525f)<1e-6f,"Axial tube collapsed");
        geometry.set(0,MenuBeam{});
        for(unsigned i=0;i<G::stride;++i)require(length(geometry.vertices[i].p)==0,"Hidden beam left geometry");
        std::cout<<"PASS mirrored grip emitters, rounded beams, constant appearance and exact contact\n";
        beams[0].update(controller,true,surface,-1,.01,surface,false,false,.01f,0);
        require(beams[0].visible&&beams[0].onPanel&&beams[0].row<0&&length(beams[0].end-surface)<1e-6f,
                "Blank menu should keep the tip without accepting a click");
        Mat4 lost;lost.m[12]=std::numeric_limits<float>::quiet_NaN();
        beams[1].update(lost,false,{},-1,.01,{},false,false,.01f,0);
        require(!beams[1].visible&&!beams[1].swing&&beams[0].visible,"Lost tracking retained a beam");
        std::cout<<"PASS 520 profile traversals, directional menus, dual beams, hover, blanks and tracking loss\n";
        {
            MenuBeam pointer;
            const Vec3 target=surface+Vec3{.11f,0,0};
            auto update=[&](double time,Vec3 center,int option,bool held=false,bool edge=false) {
                pointer.update(controller,true,surface,option,time,center,held,edge,.01f,float(time*19));
                require(pointer.swing==0,"A stationary hand played the swing sound");
            };
            update(0,target,2);
            const auto snapped=pointer.curve();
            require(length(pointer.end-target)<1e-6f && snapped[8].x<-.22f,"Missing curved snap");
            update(.01,surface,2);
            require(pointer.end.x>surface.x && pointer.end.x<target.x,"Same-button smoothing lost");
            update(.02,target,2,true,true);
            require(pointer.pressed && pointer.wobble>.9f && length(pointer.end-target)<1e-6f &&
                    length(pointer.curve()[8]-snapped[8])>.004f,"Selection wobble or immediate click lost");
            for(int i=3;i<40;++i)update(i*.01,target,2,true);
            require(pointer.pressed && pointer.wobble==0,"Press wobble never settled");
            update(.40,target,2);
            require(!pointer.pressed && pointer.wobble>.65f,"Missing release wobble");
            update(.41,surface+Vec3{.6f,0,0},3);
            require(std::abs(length(pointer.end-surface)-.13f)<1e-6f && pointer.wobble==0,
                    "Wrong pull limit or wobble leaked to another button");
            update(.42,target,-1);
            require(length(pointer.end-surface)<1e-6f && pointer.wobble==0,"Snap persisted on blank space");
            std::cout<<"PASS button snap, smoothing, press and release wobble, and silent stationary aim\n";
        }
        for(int hz:{72,90,120}) {
            MenuBeam motion;
            double time=0;
            float yaw=0;
            int count=0;
            auto move=[&](float rate,int frames) {
                for(int i=0;i<frames;++i) {
                    time+=1./hz;
                    yaw+=rate/hz;
                    motion.update(Mat4::yaw(yaw),i%2,surface,i%2?2:-1,time,surface+Vec3{.1f,0,0},false,false,1.f/hz,0);
                    if(motion.swing>0)++count;
                }
            };
            move(1.2f,hz);
            move(4,hz/2); // wide but below the required speed
            move(0,3);
            move(9,hz/20); // fast flick of about 25 degrees
            move(0,3);
            for(int i=0;i<10;++i) {
                move(8,3);
                move(-8,3);
            }
            move(0,3);
            require(!count,"Aiming, flicks or small reversals caused a swing");
            move(7,hz/2);
            require(count==1,"Fast sweep missed or repeated");
            move(0,4);
            move(-7,hz/6);
            require(count==2,"Large return swing missing");
            move(0,1);
            move(7,hz/6);
            require(count==2,"Cooldown failed");
            motion.update(lost,false,{},-1,time,{},false,false,1.f/hz,0);
            move(0,3);
            time+=1;
            yaw+=1;
            move(0,3);
            require(count==2,"Tracking recovery caused a swing");
            // An axial thrust changes depth without sweeping across the view.
            MenuBeam arm;
            auto translate=[&](float x,float z) {
                time+=1./hz;
                arm.update(Mat4::translation({x,0,z}),false,{},-1,time,{},false,false,1.f/hz,0);
                return arm.swing>0;
            };
            for(int i=0;i<=hz/6;++i)
                require(!translate(0,5.f*i/hz),"Forward movement caused a swing");
            const float depth=5.f*(hz/6)/hz;
            int sweeps=0;
            for(int i=1;i<=hz/6;++i) sweeps+=translate(5.f*i/hz,depth);
            require(sweeps==1,"Fast sideways arm sweep missed or repeated");
            arm={};
            translate(0,0);
            translate(.15f,0);
            translate(.30f,0);
            time+=.2;
            require(!translate(.45f,0) && !translate(.60f,0) && !translate(.75f,0),
                    "Tracking gap carried over sweep distance");
        }
        std::cout<<"PASS large fast sweeps, flick rejection, cooldown and recovery at 72, 90 and 120 Hz\n";
        unsigned checked = 0;
        const std::vector<int> regions{150, 188, 188, 264, 340, 378};
        for (float yaw : {-3.f, -1.f, 0.f, .7f, 2.f})
            for (float height : {.4f, 1.2f, 1.8f})
                for (int row = 0; row < 3; ++row)
                    for (float x : {-.7f, 0.f, .7f}) {
                        Mat4 panel = Mat4::translation({.3f, height, -1.7f}) * Mat4::yaw(yaw);
                        const float pixel = (regions[row*2] + regions[row*2+1]) * .5f;
                        Vec3 target{x, (.5f - pixel/1024) * 1.7f, 0}, hit;
                        Mat4 aim = panel * Mat4::translation(target + Vec3{0, 0, 1.4f});
                        require(menuPointerHit(panel, aim, hit), "Missed transformed panel");
                        require(length(hit-target)<.00001f, "Wrong hit position");
                        require(menuPointerRow(hit, regions)==row, "Wrong wrapped option");
                        const Vec3 origin{.25f, -.2f, 1.4f}, direction=normalize(target-origin);
                        const Vec3 right=normalize(cross(direction,{0,1,0})), up=cross(right,direction);
                        Mat4 angled;
                        const Vec3 axes[]{right,up,direction*-1,origin};
                        for (int c=0;c<4;++c) {
                            angled.m[c*4]=axes[c].x; angled.m[c*4+1]=axes[c].y; angled.m[c*4+2]=axes[c].z;
                        }
                        require(menuPointerHit(panel,panel*angled,hit) &&
                                length(hit-target)<.00001f && menuPointerRow(hit,regions)==row,
                                "Angled controller aim selected wrong row");
                        ++checked;
                    }
        for(float scale:{.25f,.35f,1.f})for(float yaw:{-.7f,0.f,1.2f}) {
            const auto rigid=Mat4::translation({.2f,1.3f,-1.2f})*Mat4::yaw(yaw);
            Mat4 size;size.m[0]=size.m[5]=size.m[10]=scale;
            const Vec3 target{.65f,-.55f,0};Vec3 scaledHit;
            const auto aim=rigid*Mat4::translation(target*scale+Vec3{0,0,1.4f});
            require(menuPointerHit(rigid*size,aim,scaledHit)&&length(scaledHit-target)<.00001f,
                "Scaled tower menu pointer missed off-centre control");
        }
        Vec3 hit;
        Mat4 panel, aim=Mat4::translation({0,0,1});
        require(menuPointerHit(panel,aim,hit), "Center hit");
        require(menuPointerRow(hit,regions)==-1, "Blank area activated");
        require(!menuPointerHit(panel,Mat4::translation({.86f,0,1}),hit), "Outside panel");
        require(!menuPointerHit(panel,Mat4::translation({0,0,-1}),hit), "Back of panel");
        require(!menuPointerHit(panel,Mat4::translation({0,0,6}),hit), "Distant panel");
        require(!menuPointerHit(panel,aim*Mat4::yaw(3.14159265f),hit), "Ray pointing away");
        require(!menuPointerHit(panel,aim*Mat4::yaw(1.5707963f),hit), "Parallel ray");
        aim.m[12]=std::numeric_limits<float>::quiet_NaN();
        require(!menuPointerHit(panel,aim,hit), "Invalid tracking accepted");
        require(menuPointerRow({-.84f,.55f,0},regions)==-1, "Edge margin activated");
        require(menuPointerRow({}, {})==-1, "Empty/stale layout activated");
        const std::vector<int> adjacent{674,734,734,794,794,854,854,914};
        auto atY=[](float y){return Vec3{0,(.5f-y/1024)*1.7f,0};};
        require(stableMenuPointerRow(atY(738),adjacent,0)==0,
                "Boundary jitter left the active row");
        require(stableMenuPointerRow(atY(744),adjacent,0)==1,
                "Pointer hysteresis swallowed deliberate movement");
        require(stableMenuPointerRow(atY(804),adjacent,0)==2,
                "Fast pointer movement was forced through an intermediate row");
        require(stableMenuPointerRow(atY(738),adjacent,-1)==1,
                "Fresh pointer did not use exact row geometry");
        std::cout << "PASS " << checked << " transformed pointer/row checks; wrapped rows, blanks, "
                     "margins, range, backface, invalid tracking and stable adjacent boundaries\n";
    } catch (const std::exception &error) { std::cerr << error.what() << "\n"; return 1; }
}
