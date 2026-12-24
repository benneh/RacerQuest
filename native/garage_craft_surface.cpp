// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_craft_surface.hpp"
#include <functional>
#include <unordered_set>
#include <cstring>
namespace rq {
#pragma clang fp contract(off)
namespace {
Mat4 compose(const Mat4 &a,const Mat4 &b) {
    Mat4 result;
    for(unsigned col=0;col<4;++col)for(unsigned row=0;row<4;++row) {
        double value=0;for(unsigned k=0;k<4;++k)value+=double(a.m[k*4+row])*b.m[col*4+k];
        result.m[col*4+row]=float(value);
    }
    return result;
}
}
GarageCraftSurface::GarageCraftSurface(Bytes data):model(std::move(data)) {
    if(model.u32(0)!=0x506f6464)throw std::runtime_error("Garage surface requires Podd model");
    header(59);
}
uint32_t GarageCraftSurface::header(unsigned index) const {
    if(index>255)throw std::runtime_error("Invalid garage model header");
    for(unsigned i=0;i<=index;++i)if(model.u32(4+i*4)==0xffffffff)throw std::runtime_error("Missing garage model header");
    return model.u32(4+index*4);
}
void GarageCraftSurface::configureDisplay(const GarageDisplayLod &lod) {
    auto word=[&](uint32_t at,uint32_t value){model.check(at,4);for(unsigned i=0;i<4;++i)model.data[at+i]=uint8_t(value>>(24-i*8));};
    auto scalar=[&](uint32_t at,float value){uint32_t bits;std::memcpy(&bits,&value,4);word(at,bits);};
    for(unsigned h:{0u,1u,2u,3u,4u,5u})if(const auto node=header(h))word(node+4,model.u32(node+4)|3u);
    if(const auto root=header(0);root&&model.u32(root)==0x5065)word(root+28,0);
    for(unsigned h:{1u,2u,3u,4u,5u}) {
        const auto &values=h==5?lod.cockpit:lod.engine;std::unordered_set<uint32_t> seen;
        std::function<void(uint32_t,unsigned)> visit=[&](uint32_t node,unsigned depth) {
            if(!node)return;
            if(depth>128||seen.size()>100000||!seen.insert(node).second)return;
            const auto type=model.u32(node);
            if(type==0x5066) {
                unsigned i=0;while(i<values.size()&&values[i]>=0){scalar(node+28+i*4,i?values[i]:0);++i;}
                if(i==values.size())throw std::runtime_error("Unterminated garage display LOD table");
                scalar(node+28+i*4,-1);
            }
            if(type&0x4000) {
                const auto count=model.u32(node+20),children=model.u32(node+24);
                if(count>100000)throw std::runtime_error("Garage display LOD child limit");
                for(unsigned i=0;i<count;++i)visit(model.u32(children+i*4),depth+1);
            }
        };
        visit(header(h),0);
    }
}
Mat4 GarageCraftSurface::local(uint32_t node,const GarageNodePoses &poses) const {
    Mat4 result;
    if(const auto it=poses.find(node);it!=poses.end())result=it->second;
    else for(unsigned c=0;c<4;++c)for(unsigned r=0;r<3;++r)result.m[c*4+r]=model.f32(node+28+(c*3+r)*4);
    if(model.u32(node)==0xd065&&(model.u16(node+12)&0x10))result=pivotedNodeTransform(result,model.vec(node+76));
    return result;
}
GarageCraftAttachment GarageCraftSurface::closest(unsigned targetHeader,Vec3 query,const GarageNodePoses &poses) const {
    const auto target=header(targetHeader);GarageCraftAttachment result;result.point=query;result.direction={0,0,1};
    if(!target)return result;
    std::vector<uint32_t> chain;std::unordered_set<uint32_t> stack;unsigned visited=0,commands=0;
    auto mesh=[&](uint32_t source,const Mat4 &frame) {
        auto dl=model.u32(source+48);uint32_t base=0;
        if(!dl)return;
        auto vertex=[&](unsigned index) {
            if(!base)throw std::runtime_error("Garage triangle before vertex load");
            const auto offset=base+index*8;
            return garageAttachmentPose(frame,{float(model.i16(offset)),float(model.i16(offset+2)),float(model.i16(offset+4))},{}).point;
        };
        auto triangle=[&](unsigned a,unsigned b,unsigned c) {
            const auto hit=originalGarageClosestTriangle(query,vertex(a),vertex(b),vertex(c),result.distanceSquared);
            if(hit.comparisonDistance<0||hit.comparisonDistance>=result.distanceSquared)return;
            if(chain.size()>=20)throw std::runtime_error("Garage attachment path exceeds original limit");
            const auto inverse=inverseAffine(frame);const auto retained=garageAttachmentPose(inverse,hit.point,hit.normal);
            result.found=true;result.distanceSquared=hit.distanceSquared;result.mesh=source;result.chain=chain;
            result.point=retained.point;result.direction=retained.direction;
            const unsigned indices[]={a,b,c};
            for(unsigned i=0;i<3;++i) {
                const auto p=base+indices[i]*8;
                result.triangle[i]={float(model.i16(p)),float(model.i16(p+2)),float(model.i16(p+4))};
            }
        };
        for(;;dl+=8) {
            if(++commands>2000000)throw std::runtime_error("Garage display-list limit");model.check(dl,8);
            const auto op=model.u8(dl);
            if(op==0xdf)break;
            if(op==1)base=model.u32(dl+4);
            else if(op==5||op==6) {
                triangle(model.u8(dl+1),model.u8(dl+2),model.u8(dl+3));
                if(op==6)triangle(model.u8(dl+5),model.u8(dl+6),model.u8(dl+7));
            }
        }
    };
    std::function<void(uint32_t,Mat4,bool,unsigned)> visit=[&](uint32_t node,Mat4 frame,bool active,unsigned depth) {
        if(!node)return;
        if(depth>128||++visited>100000||!stack.insert(node).second)throw std::runtime_error("Invalid garage surface hierarchy");
        model.check(node,28);const auto type=model.u32(node);
        if(model.u32(node+4)!=0) {
            active=active||node==target;
            const auto count=model.u32(node+20),children=model.u32(node+24);
            if(count>100000)throw std::runtime_error("Garage surface child limit");model.check(children,size_t(count)*4);
            const bool transformed=type==0xd064||type==0xd065;
            if(transformed){frame=compose(frame,local(node,poses));chain.push_back(node);}
            if(type==0x3064) {if(active)for(unsigned i=0;i<count;++i)if(const auto p=model.u32(children+i*4))mesh(p,frame);}
            else if(type==0x5065) {
                const auto selected=int32_t(model.u32(node+28));
                if(selected==-1)for(unsigned i=0;i<count;++i)visit(model.u32(children+i*4),frame,active,depth+1);
                else if(selected>=0&&unsigned(selected)<count)visit(model.u32(children+selected*4),frame,active,depth+1);
            }else if(type==0x5066) {
                // Original nearest-surface traversal uses its fixed distance20.
                if(count&&model.f32(node+28)<=20) {
                    unsigned selected=0;
                    while(selected<7&&model.f32(node+32+selected*4)!=-1&&model.f32(node+32+selected*4)<20)++selected;
                    if(selected<count)visit(model.u32(children+selected*4),frame,active,depth+1);
                }
            }else if(type==0x5064||transformed)for(unsigned i=0;i<count;++i)visit(model.u32(children+i*4),frame,active,depth+1);
            if(transformed)chain.pop_back();
        }
        stack.erase(node);
    };
    visit(header(0),Mat4{},false,0);return result;
}
Mat4 GarageCraftSurface::frame(const GarageCraftAttachment &attachment,const GarageNodePoses &poses) const {
    Mat4 result;for(const auto node:attachment.chain)result=compose(result,local(node,poses));return result;
}
GarageAttachmentPose GarageCraftSurface::pose(const GarageCraftAttachment &attachment,const GarageNodePoses &poses) const {
    return garageAttachmentPose(frame(attachment,poses),attachment.point,attachment.direction);
}
}
