// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "controller_visuals.hpp"
#include "controller_model.hpp"
#include <string>
#include <string_view>

namespace rq {
using ControllerLabels = std::array<std::string_view, unsigned(ControllerButton::Count)>;

inline ControllerLabels raceControllerLabels(unsigned hand, int mode, bool sebulba) {
    // HOTAS drives with the hands, so the triggers charge and slide. A grip marks
    // where that hand rests.
    if (mode == 6) {
        if (hand)
            return {sebulba ? "SLIDE/PITCH\nCLICK FLAME" : "SLIDE/PITCH\nCLICK TAUNT",
                    "BOOST", "VIEW", "CHARGE", "SET REST", "RECENTER"};
        return {"CLICK\nROLL LEFT", "REPAIR", "ROLL RIGHT", "SLIDE", "SET REST", "PAUSE"};
    }
    if (hand)
        return {sebulba ? "SLIDE/PITCH\nCLICK FLAME" : "SLIDE/PITCH\nCLICK TAUNT",
                "BOOST", "VIEW", "THROTTLE", "CHARGE", "RECENTER"};
    return {mode == 0 ? "STEER\nCLICK ROLL" : "CLICK\nROLL LEFT", "REPAIR", "ROLL RIGHT", "BRAKE", "SLIDE", "PAUSE"};
}

namespace controller_visual_detail {
using Ink = std::array<uint8_t, 3>;
constexpr Ink paper{255, 255, 255}, slate{7, 17, 24};
constexpr Ink guideWhite{255,255,255};

inline unsigned inkVertex(Mesh &m, Vec3 p, Ink ink) {
    Vertex v{p};
    colour(v, ink);
    m.vertices.push_back(v);
    return unsigned(m.vertices.size() - 1);
}

inline void quad(Mesh &m, Vec3 corner, Vec3 across, Vec3 up, Ink ink) {
    unsigned i = inkVertex(m, corner, ink);
    inkVertex(m, corner + across, ink);
    inkVertex(m, corner + across + up, ink);
    inkVertex(m, corner + up, ink);
    m.indices.insert(m.indices.end(), {i,i+1,i+2,i,i+2,i+3});
}

// A double-sided ribbon wrapped around the controller. Its width runs along
// the circle's axis, making the face tangent to the curved surface around the
// body. Tapering that width gives the arrowhead the same wrapped curvature.
inline void curvedRibbon(Mesh &mesh, Vec3 center, Vec3 u, Vec3 v, float radius,
                         float start, float end, float startWidth, float endWidth, unsigned segments) {
    const unsigned first=unsigned(mesh.vertices.size());
    const Vec3 across=normalize(cross(u,v));
    for (unsigned i=0;i<=segments;++i) {
        const float fraction=float(i)/segments;
        const float angle=start+(end-start)*fraction;
        const float width=startWidth+(endWidth-startWidth)*fraction;
        const Vec3 radial=u*std::cos(angle)+v*std::sin(angle);
        const Vec3 point=center+radial*radius;
        inkVertex(mesh,point-across*width,guideWhite);
        inkVertex(mesh,point+across*width,guideWhite);
        if (i) {
            const unsigned a=first+2*(i-1);
            mesh.indices.insert(mesh.indices.end(),{a,a+1,a+2,a+1,a+3,a+2});
        }
    }
}

// Project each legend onto the moving part in its rest pose. These axes are
// in the animated grip mesh, before the OpenXR grip alignment. The UVs
// stay fixed while the renderer reuses the model's animated vertex positions.
struct LegendSurface {
    unsigned morph;
    Vec3 center, normal, right;
    float width;
};

inline LegendSurface legendSurface(unsigned hand, ControllerButton button) {
    const float side=hand ? -1.f : 1.f;
    constexpr Vec3 top{0,1,0}, across{1,0,0};
    const LegendSurface surfaces[]={
        {3,{-.0064f*side,.011f,-.0072f},top,across,.0104f},
        {0,{ .0049f*side,.0049f,.0091f},top,across,.0082f},
        {1,{ .0155f*side,.007f,-.0033f},top,across,.0082f},
        {7,{ .013f*side,-.016f,-.033f},{0,0,-1},{-1,0,0},.021f},
        {8,{ .018f*side,-.0287f,.026f},{side,0,0},{0,0,-side},.017f},
        {2,{-.0114f*side,.0024f,.0108f},top,across,.0072f}
    };
    return surfaces[unsigned(button)];
}

constexpr int legendTile=256;
} // namespace controller_visual_detail

inline Mesh controllerSurfaceMesh(const ControllerModel &model, unsigned hand, bool runtime=false) {
    using namespace controller_visual_detail;
    Mesh result;
    result.translucent=true;
    result.vertices=model.mesh.vertices;
    const auto &indices=model.mesh.indices;
    for (unsigned i=0;i<unsigned(ControllerButton::Count);++i) {
        const auto button=ControllerButton(i);
        auto surface=legendSurface(hand,button);
        if(runtime && button==ControllerButton::Trigger)surface.center.z=-.025f;
        if(runtime && button==ControllerButton::Grip)surface.center.x=hand?-.014f:.014f;
        const auto up=cross(surface.normal,surface.right);
        const auto &moved=model.positions[surface.morph];
        for (size_t t=0;t<indices.size();t+=3) {
            const auto &a=model.mesh.vertices[indices[t]];
            const auto &b=model.mesh.vertices[indices[t+1]];
            const auto &c=model.mesh.vertices[indices[t+2]];
            if (length(moved[indices[t]]-a.p)<.00001f ||
                dot(a.normal+b.normal+c.normal,surface.normal)<1.2f) continue;
            // The stem under the stick cap moves with the same morph.
            if (button==ControllerButton::Stick && (a.p.y+b.p.y+c.p.y)<.027f) continue;
            for (unsigned k=0;k<3;++k) {
                const auto index=indices[t+k];
                auto &vertex=result.vertices[index];
                const Vec3 offset=vertex.p-surface.center;
                vertex.u=.5f+dot(offset,surface.right)/(2*surface.width);
                vertex.v=(i+.5f-dot(offset,up)/(2*surface.width))/unsigned(ControllerButton::Count);
                result.indices.push_back(index);
            }
        }
    }
    return result;
}

// Tabs separate atlas tiles, including unmapped controls. Line breaks stay
// inside a tile so a two-word action can use the height of a round button.
inline std::string controllerLabelText(const ControllerLabels &labels) {
    std::string text;
    for (unsigned i=0;i<labels.size();++i) {
        if (i) text+='\t';
        const auto label=labels[i];
        const auto space=label.find(' ');
        if (i<=unsigned(ControllerButton::Secondary) && label.size()>8 &&
            space!=label.npos && label.find('\n')==label.npos) {
            text+=label.substr(0,space);
            text+='\n';
            text+=label.substr(space+1);
        } else text+=label;
    }
    return text;
}

inline Texture controllerSurfaceText(const std::vector<uint8_t> &alpha, int highlight) {
    using namespace controller_visual_detail;
    Texture image;
    image.width=legendTile;
    image.height=legendTile*int(ControllerButton::Count);
    image.clampS=image.clampT=true;
    if (alpha.size()!=size_t(image.width*image.height))
        throw std::runtime_error("Invalid controller lettering mask");
    image.rgba.resize(alpha.size()*4);
    for (unsigned i=0;i<unsigned(ControllerButton::Count);++i) {
        const bool lightShell=i==unsigned(ControllerButton::Trigger) || i==unsigned(ControllerButton::Grip);
        const Ink ink=int(i)==highlight ? (lightShell ? Ink{156,55,0} : Ink{255,196,75})
                                       : (lightShell ? slate : paper);
        // Keep ink colour even at zero coverage. Filtering the straight-alpha
        // texture then preserves contrast along fine strokes at a distance.
        for (unsigned p=i*legendTile*legendTile;p<(i+1)*legendTile*legendTile;++p) {
            std::copy(ink.begin(),ink.end(),image.rgba.data()+4*p);
            image.rgba[4*p+3]=alpha[p];
        }
    }
    return image;
}

enum class SteeringGuideShape { None, Stick, Roll, Pitch };

inline SteeringGuideShape steeringGuideShape(unsigned hand, int mode) {
    if (mode==4) return SteeringGuideShape::Pitch;
    if (mode==5 || mode==6) return SteeringGuideShape::None; // Hands move; the controllers need not turn.
    if (mode==0) return hand==0 ? SteeringGuideShape::Stick : SteeringGuideShape::None;
    return (mode & (1<<hand)) ? SteeringGuideShape::Roll : SteeringGuideShape::None;
}

inline Mat4 controllerMotionFrame(unsigned hand, SteeringGuideShape shape, const Mat4 &aimInGrip,
                                  const Mat4 &alignment = controllerModelAlignment()) {
    if (shape==SteeringGuideShape::None) return {};
    // The guides are authored against the bundled grips. Carry them onto the drawn model.
    const Mat4 fit=alignment*inverseRigid(controllerModelAlignment());
    if (shape==SteeringGuideShape::Stick) return fit;
    // The neck below the face plate, measured in the packaged model's grip
    // frame. Translate the guides here while retaining the actual aim axes.
    return Mat4::translation(fit.point({hand?-.008f:.008f,.020f,.025f}))*aimInGrip;
}

// Roll and pitch geometry is in the OpenXR aim orientation, centred at the
// neck. Stick geometry remains attached to the physical stick in grip space.
inline Mesh controllerMotionMesh(unsigned hand, SteeringGuideShape shape) {
    using namespace controller_visual_detail;
    Mesh m;
    if (shape==SteeringGuideShape::Roll) {
        // Short ribbons wrap around the neck along the wrist-twist path.
        constexpr float radius=.050f;
        for (int i=0;i<40;++i) {
            const float angle=i*6.2831853f/40;
            curvedRibbon(m,{}, {1,0,0},{0,1,0},radius,angle-.035f,angle+.035f,.0015f,.0015f,2);
        }
        for(float t:{.8f,2.34f}) {
            const float direction=t>1 ? 1.f : -1.f;
            curvedRibbon(m,{}, {1,0,0},{0,1,0},radius,t-direction*.25f,t,.005f,0,6);
        }
    } else if (shape==SteeringGuideShape::Pitch) {
        // An up/down ribbon curves around the neck along the tip-tilt path.
        const Vec3 center{hand?.036f:-.036f,0,0};
        const Vec3 u{0,0,-1},v{0,1,0};
        constexpr float radius=.052f;
        constexpr float end=.83f;
        curvedRibbon(m,center,u,v,radius,-end+.22f,end-.22f,.0015f,.0015f,20);
        for(float sign:{-1.f,1.f})
            curvedRibbon(m,center,u,v,radius,sign*(end-.22f),sign*end,.005f,0,6);
    } else if (shape==SteeringGuideShape::Stick) {
        const Vec3 stick=controllerModelAlignment().point(legendSurface(hand,ControllerButton::Stick).center);
        // Lift the cue clear of the tilted shell so both arrows remain visible
        // from the panel as well as when the player looks down at the hand.
        Vec3 center=stick+Vec3{-.024f,.068f,.037f};
        Vec3 span{.014f,0,0};
        quad(m,center-span+Vec3{0,-.001f,0},span*2,{0,.002f,0},guideWhite);
        for (float sign:{-1.f,1.f}) {
            const Vec3 tip=center+span*sign;
            const unsigned first=inkVertex(m,tip,guideWhite);
            inkVertex(m,tip+Vec3{-sign*.007f,.003f,0},guideWhite);
            inkVertex(m,tip+Vec3{-sign*.007f,-.003f,0},guideWhite);
            m.indices.insert(m.indices.end(),{first,first+1,first+2});
        }
    }
    return m;
}
} // namespace rq
