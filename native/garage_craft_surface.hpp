// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "garage_surface.hpp"
#include "racer_data.hpp"
#include <unordered_map>
namespace rq {
using GarageNodePoses=std::unordered_map<uint32_t,Mat4>;
struct GarageDisplayLod {std::array<float,4> cockpit{},engine{};};
GarageDisplayLod readGarageDisplayLod(const std::string &executable);
struct GarageCraftAttachment {
    bool found=false;
    float distanceSquared=100000000;
    uint32_t mesh=0;
    std::vector<uint32_t> chain;
    Vec3 point,direction;
    std::array<Vec3,3> triangle{};
};
// Raw owned Podd coordinates/display lists: never round-trip through VR meshes.
class GarageCraftSurface {
    Bytes model;
    Mat4 local(uint32_t node,const GarageNodePoses &) const;
  public:
    explicit GarageCraftSurface(Bytes data);
    uint32_t header(unsigned index) const;
    void configureDisplay(const GarageDisplayLod &);
    GarageCraftAttachment closest(unsigned targetHeader,Vec3 query,const GarageNodePoses &poses={}) const;
    Mat4 frame(const GarageCraftAttachment &,const GarageNodePoses &poses={}) const;
    GarageAttachmentPose pose(const GarageCraftAttachment &,const GarageNodePoses &poses={}) const;
};
}
