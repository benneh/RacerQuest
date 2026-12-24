// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_cockpit.hpp"
#include "dashboard.hpp"
namespace rq {
bool cockpitHandholds(const PodModel &pod, unsigned pilot, std::array<Vec3, 2> &out) {
    struct Layout { unsigned left, right; size_t leftVertices, rightVertices, indices; };
    Layout layout;
    switch (pilot) {
    case 0: layout={13,13,14,14,24}; break;
    case 2: layout={16,17,6,8,12}; break;
    case 3: layout={30,30,50,50,114}; break;
    case 5: layout={0,6,42,42,60}; break;
    case 8: layout={0,1,31,31,63}; break;
    case 11: layout={13,13,32,32,72}; break;
    case 13: layout={10,11,20,20,30}; break;
    case 16: layout={11,11,72,72,132}; break;
    default: return false;
    }
    // Paired grip faces, visually isolated from the body and instrument insert.
    // The adjoining material group is mesh 15. Headers 46/47 are rear pieces.
    // Mars: terminal horizontal handles in meshes 0/1 (vertices 23..30).
    // Gasgano: upper bends of the paired black sticks in mesh 13.
    // These subsets exclude the long supports running down to the pod body.
    // Sebulba: inner elevated ends of meshes 16/17.
    // Ratts: terminal horizontal grip faces in mesh 30, excluding the long stays.
    // Boles: inward control bars in mesh 11, excluding the forward engine supports.
    // Mawhonic: raised ends beside his hands in meshes 0/6; the striped
    // cylinders farther forward are bodywork, not controls.
    // Elan: paired broad control levers, above the thin supports in meshes 8/9.
    std::array<Vec3,2> found{};
    for (unsigned side = 0; side < 2; ++side) {
        const unsigned index=side?layout.right:layout.left;
        if(index>=pod.cockpit.meshes.size())return false;
        const auto &mesh = pod.cockpit.meshes[index];
        const size_t expectedVertices = side?layout.rightVertices:layout.leftVertices;
        if (mesh.pilotPart || mesh.vertices.size() != expectedVertices ||
            mesh.indices.size() != layout.indices) return false;
        if (pilot == 5) {
            // This grip tapers diagonally. Its bounding-box centre sits outside
            // the metal; use the centre of the terminal face's upper triangle.
            if (mesh.indices[57]!=41 || mesh.indices[58]!=40 || mesh.indices[59]!=39)
                return false;
            found[side]=vrToGame((mesh.vertices[41].p+mesh.vertices[40].p+
                                  mesh.vertices[39].p)*(1.f/3.f));
            continue;
        }
        Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
        unsigned count = 0;
        for (size_t i = pilot == 8 ? 23 : 0; i < mesh.vertices.size(); ++i) {
            const auto &vertex = mesh.vertices[i];
            const auto p = vrToGame(vertex.p);
            if ((p.x > 0) != bool(side)) continue;
            if (pilot == 11 && p.z < .55f) continue;
            if (pilot == 2 && p.z < .2f) continue;
            if (pilot == 3 && (p.y < .4f || p.z < .4f)) continue;
            if (pilot == 16 && p.y > -1.5f) continue;
            lo = {std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi = {std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            ++count;
        }
        if (count < (pilot==2?3u:6u) || !std::isfinite(length(hi-lo))) return false;
        found[side] = (lo+hi)*.5f;
    }
    out = found;
    return true;
}
namespace {
struct SeatProfile {
    unsigned mesh;
    float forward, height;
};
// Face/goggle mesh bounds inspected in the original merged MAlt pilot groups.
// Fractions locate the eyes within each face, rather than using the tallest vertex
// (which is often a horn, ear or antenna). New seats remain subject to headset tuning.
constexpr SeatProfile seats[] = {
    {1, .5f, .5f},   {2, .85f, .75f}, {12, .5f, .5f},   {9, .55f, .6f}, {10, .65f, .6f},  {11, .8f, .7f},
    {6, .48f, .65f}, {5, .7f, .65f},  {10, .65f, .65f}, {10, .7f, .7f}, {10, .65f, .55f}, {3, .75f, .6f},
    {18, .7f, .65f}, {2, .65f, .65f}, {8, .6f, .6f},    {9, .6f, .65f}, {14, .6f, .65f},  {9, .6f, .65f},
    {0, .65f, .76f}, {0, .6f, .7f},   {4, .6f, .7f},    {2, .6f, .7f},  {7, .7f, .65f}};
Vec3 anchor(const Mesh &mesh, SeatProfile profile) {
    Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
    for (const auto &v : mesh.vertices) {
        const Vec3 p = vrToGame(v.p);
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    if (!std::isfinite(length(hi - lo)))
        throw std::runtime_error("Missing VR seat anchor vertices");
    return {(lo.x + hi.x) * .5f, lo.y + (hi.y - lo.y) * profile.forward,
            lo.z + (hi.z - lo.z) * profile.height};
}
} // namespace
Mesh preparePlayerCockpit(PodModel &pod, unsigned pilot) {
    pod.reflectionCockpit=pod.cockpit;
    if (pilot >= std::size(seats))
        throw std::runtime_error("Unknown player cockpit profile");
    const auto profile = seats[pilot];
    unsigned index = 0;
    bool found = false;
    for (auto &mesh : pod.cockpit.meshes) {
        if (pilot != 6 && !mesh.pilotPart)
            continue;
        if (index++ != profile.mesh)
            continue;
        pod.seatedEye = anchor(mesh, profile);
        if (pilot == 6) {
            // Ark has an opaque reflective canopy, no separate pilot. Preserve its
            // geometry and use a light transparent VR windshield from the inside.
            if (mesh.indices.size() / 3 != 69)
                throw std::runtime_error("Unknown Ark canopy layout");
            mesh.translucent = true;
            mesh.visibleFaces = 3;
            for (auto &v : mesh.vertices)
                v.color[3] = 38;
        }
        found = true;
        break;
    }
    if (!found)
        throw std::runtime_error("Missing pilot-specific VR seat anchor");
    // Keep Teemto behind his instrument face and above the protective rim.
    // Bullseye's hood ends just ahead of the modeled eyes; move the VR seat
    // beyond its leading edge rather than looking through it from the inside.
    if (pilot == 1)
        pod.seatedEye.y += .5f;
    if (pilot == 22)
        pod.seatedEye.y += .4f;
    pod.seatLift = pilot == 6 ? 0.f : pilot == 1 ? 1.f : pilot == 12 ? .6f : .4f;
    auto &meshes = pod.cockpit.meshes;
    meshes.erase(std::remove_if(meshes.begin(), meshes.end(),
                                [&](const Mesh &m) {
                                    if (!m.pilotPart)
                                        return false;
                                    pod.cockpit.triangles -= m.indices.size() / 3;
                                    return true;
                                }),
                 meshes.end());
    if (pilot == 0)
        return anakinDashboardMesh();
    struct SurfaceLayout {
        unsigned pilot,mesh,vertices,indices,leftTriangle,rightTriangle;
        float centreX,y,width;
        bool rises;
    };
    static constexpr SurfaceLayout surfaces[]={
        {1,2,4,6,0,1,0,.532f,.5f,false},
        {6,6,117,207,56,28,.0106144f,.7493958f,.5f,false},
        {9,4,25,33,3,4,.016f,.056f,.3f,true},
        {12,11,74,120,38,39,0,.04f,.4f,true},
        {13,5,16,24,0,2,.016f,1.3432f,.4f,true},
        {22,3,20,30,0,1,0,.8352f,.3f,false}
    };
    const auto selectedSurface=std::find_if(std::begin(surfaces),std::end(surfaces),
        [&](const SurfaceLayout &surface){return surface.pilot==pilot;});
    if(selectedSurface!=std::end(surfaces)) {
        // Interior points on the original cowling/floor's forward surface.
        // The mesh triangulation has no suitable spanning horizontal rim.
        const auto &layout=*selectedSurface;
        const auto &surface=meshes.at(layout.mesh);
        if(surface.vertices.size()!=layout.vertices || surface.indices.size()!=layout.indices)
            throw std::runtime_error("Unknown instrument mounting surface");
        const float centreX=layout.centreX,y=layout.y,width=layout.width;
        const auto anchorAt=[&](unsigned triangle,float x) {
            const Vec3 a=vrToGame(surface.vertices[surface.indices[triangle*3]].p),
                       b=vrToGame(surface.vertices[surface.indices[triangle*3+1]].p),
                       c=vrToGame(surface.vertices[surface.indices[triangle*3+2]].p);
            const Vec3 e=b-a,f=c-a;
            const float determinant=e.x*f.y-e.y*f.x;
            if(std::abs(determinant)<1e-6f)
                throw std::runtime_error("Vertical instrument mounting triangle");
            const float u=((x-a.x)*f.y-(y-a.y)*f.x)/determinant,
                        v=(e.x*(y-a.y)-e.y*(x-a.x))/determinant;
            if(u<0 || v<0 || u+v>1)
                throw std::runtime_error("Instrument anchor outside original surface");
            Vec3 normal=normalize(cross(e,f));
            if(normal.z<0)normal=normal*-1.f;
            return a+e*u+f*v+normal*.004f;
        };
        const Vec3 left=anchorAt(layout.leftTriangle,centreX-width*.5f),
                   right=anchorAt(layout.rightTriangle,centreX+width*.5f);
        const Vec3 rise=Vec3{0,.8f,.6f}*(width*.5f);
        Mesh panel;
        panel.vertices={{gameToVR(left),0,1},{gameToVR(right),1,1},
                        {gameToVR(right+rise),1,0},{gameToVR(left+rise),0,0}};
        if(!layout.rises)
            panel.vertices={{gameToVR(left-rise),0,1},{gameToVR(right-rise),1,1},
                            {gameToVR(right),1,0},{gameToVR(left),0,0}};
        panel.indices={0,1,2,0,2,3};
        return panel;
    }
    struct Rim {
        unsigned pilot, mesh, vertices, indices, left, right;
        bool rises, midpoint=false;
        float maxSkew=.03f;
    };
    static constexpr Rim rims[]={
        {2,23,4,6,0,3,false}, {4,29,12,18,8,10,true},
        {5,1,64,102,49,48,true},
        {7,18,16,24,6,7,true}, {8,6,51,81,34,33,true},
        {11,4,13,21,10,9,true}, {14,7,10,24,4,2,true,true,.15f},
        {15,8,36,54,3,0,true},
        {16,13,8,12,3,2,true}, {17,11,12,18,2,1,false},
        {18,24,6,6,5,4,true}, {19,20,16,24,3,2,true},
        {20,1,83,123,59,60,false}, {21,6,4,6,3,2,true}
    };
    const auto selectedRim=std::find_if(std::begin(rims),std::end(rims),
        [&](const Rim &rim){return rim.pilot==pilot;});
    if (selectedRim!=std::end(rims)) {
        // Authored front instrument rims, selected from the original meshes.
        // Keep the insert attached to the rim while facing the raised VR seat.
        const auto &rim=*selectedRim;
        const auto &surface=meshes.at(rim.mesh);
        if(surface.vertices.size()!=rim.vertices || surface.indices.size()!=rim.indices)
            throw std::runtime_error("Unknown cockpit instrument rim");
        const Vec3 a=vrToGame(surface.vertices[rim.left].p),
                   b=vrToGame(surface.vertices[rim.right].p);
        const Vec3 eye=pod.seatedEye+Vec3{0,0,pod.seatLift};
        Vec3 normal{};
        for(size_t t=0;t<surface.indices.size();t+=3) {
            bool hasLeft=false,hasRight=false;
            for(unsigned k=0;k<3;++k) {
                hasLeft |= surface.indices[t+k]==rim.left;
                hasRight |= surface.indices[t+k]==rim.right;
            }
            if(hasLeft && hasRight) {
                normal=normalize(cross(vrToGame(surface.vertices[surface.indices[t+1]].p)-
                    vrToGame(surface.vertices[surface.indices[t]].p),
                    vrToGame(surface.vertices[surface.indices[t+2]].p)-
                    vrToGame(surface.vertices[surface.indices[t]].p)));
                break;
            }
        }
        if(dot(normal,eye-(a+b)*.5f)<0)normal=normal*-1.f;
        const float centreX=rim.midpoint?(a.x+b.x)*.5f:eye.x;
        const float width=std::min(.5f,2.f*std::min(centreX-a.x,b.x-centreX)*.92f);
        if(!std::isfinite(width) || width<.12f || length(normal)<.99f ||
            b.x<=a.x || std::abs(b.y-a.y)>rim.maxSkew || std::abs(b.z-a.z)>rim.maxSkew)
            throw std::runtime_error("Invalid cockpit instrument rim");
        const auto at=[&](float x){return a+(b-a)*((x-a.x)/(b.x-a.x))+normal*.004f;};
        const Vec3 left=at(centreX-width*.5f),right=at(centreX+width*.5f);
        const Vec3 down=Vec3{0,-.8f,-.6f}*(width*.5f);
        Mesh panel;
        panel.vertices={{gameToVR(left+down),0,1},{gameToVR(right+down),1,1},
                        {gameToVR(right),1,0},{gameToVR(left),0,0}};
        if(rim.rises) {
            // Lower edge on the rim, clear of the handles/body below it.
            panel.vertices={{gameToVR(left),0,1},{gameToVR(right),1,1},
                            {gameToVR(right-down),1,0},{gameToVR(left-down),0,0}};
        }
        panel.indices={0,1,2,0,2,3};
        return panel;
    }
    if (pilot == 3 || pilot == 10) {
        // Ratts: raised original instrument face. Dud: cowling above the
        // hooded gauges, which are hidden from the raised VR viewpoint.
        const auto &face=meshes.at(pilot==3?34:2);
        const std::array<unsigned,4> corners=pilot==3?
            std::array<unsigned,4>{15,16,14,13}:std::array<unsigned,4>{3,2,4,5};
        if (face.vertices.size()!=(pilot==3?26u:32u) || face.indices.size()!=(pilot==3?48u:72u))
            throw std::runtime_error("Unknown fitted instrument surface");
        const auto a=vrToGame(face.vertices[corners[0]].p),b=vrToGame(face.vertices[corners[1]].p),
                   c=vrToGame(face.vertices[corners[2]].p),d=vrToGame(face.vertices[corners[3]].p);
        const Vec3 normal=normalize(cross(d-a,b-a));
        if (!std::isfinite(normal.z) || normal.z<.7f || std::abs(dot(normal,c-a))>.0001f ||
            b.y<=a.y || d.x<=a.x)
            throw std::runtime_error("Invalid fitted instrument surface");
        // A flat overlay becomes edge-on at a low seat. Attach a small
        // seat-facing insert to the original instrument crest, as on Anakin.
        const Vec3 left=a+(d-a)*.04f+normal*.004f;
        const Vec3 right=a+(d-a)*.96f+normal*.004f;
        const Vec3 down=Vec3{0,-.8f,-.6f}*(length(right-left)*.5f);
        Mesh panel;
        panel.vertices={{gameToVR(left+down),0,1},{gameToVR(right+down),1,1},
                        {gameToVR(right),1,0},{gameToVR(left),0,0}};
        panel.indices={0,1,2,0,2,3};
        return panel;
    }
    // Provisional instrument insert fixed to the pod, facing its own seat.
    // Individual original dashboard surfaces can replace this without changing tracking.
    const Vec3 top = pod.seatedEye + Vec3{0, .7f, pod.seatLift - .35f};
    Mesh panel;
    for (const auto &v : std::array<Vertex, 4>{Vertex{gameToVR(top + Vec3{-.25f, -.15f, -.26f}), 0, 1},
                                               Vertex{gameToVR(top + Vec3{.25f, -.15f, -.26f}), 1, 1},
                                               Vertex{gameToVR(top + Vec3{.25f, 0, 0}), 1, 0},
                                               Vertex{gameToVR(top + Vec3{-.25f, 0, 0}), 0, 0}})
        panel.vertices.push_back(v);
    panel.indices = {0, 1, 2, 0, 2, 3};
    return panel;
}
} // namespace rq
