// SPDX-License-Identifier: AGPL-3.0-or-later
#include "runtime_grip.hpp"
#include <basisu_transcoder.h>
#include <json/json.h>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace rq {
namespace {
void require(bool condition,const char* reason) {
    if(!condition)throw std::runtime_error(reason);
}
template<class T>T get(const uint8_t* ptr) {
    T value;
    std::memcpy(&value,ptr,sizeof value);
    return value;
}
struct Array {
    const uint8_t *data=nullptr;
    size_t count=0,stride=0;
    const uint8_t *at(size_t i) const {
        require(i<count,"GLB accessor out of bounds");
        return data+i*stride;
    }
    float number(size_t i,int axis)const {
        float v=get<float>(at(i)+axis*4);
        require(std::isfinite(v)&&std::abs(v)<1000,"Invalid GLB coordinate");
        return v;
    }
    Vec3 vec(size_t i)const{return {number(i,0),number(i,1),number(i,2)};}
};
struct Document {
    Json::Value root;
    const uint8_t* binary;
    size_t size;
    explicit Document(const std::vector<uint8_t>& bytes) {
        auto p=bytes.data();
        require(bytes.size()>=28&&get<unsigned>(p)==0x46546c67&&get<unsigned>(p+4)==2&&
            get<unsigned>(p+8)==bytes.size()&&get<unsigned>(p+16)==0x4e4f534a,"Expected GLB 2");
        size_t len=get<unsigned>(p+12);
        require(len<=bytes.size()-28&&len<=1024*1024&&get<unsigned>(p+24+len)==0x004e4942,"Invalid GLB chunks");
        size=get<unsigned>(p+20+len);
        require(size<=bytes.size()-28-len,"Missing GLB binary");
        binary=p+28+len;
        Json::CharReaderBuilder b;b["stackLimit"]=64;
        std::unique_ptr<Json::CharReader> reader(b.newCharReader());
        std::string err;
        auto json=reinterpret_cast<const char*>(p+20);
        require(reader->parse(json,json+len,&root,&err),"Invalid GLB JSON");
    }
    Array view(unsigned id)const {
        auto &v=root["bufferViews"][id];
        size_t start=v.get("byteOffset",0).asUInt(),len=v["byteLength"].asUInt();
        require(!v["buffer"].asUInt()&&len&&start<=size&&len<=size-start,"Invalid GLB buffer");
        return {binary+start,len,v.get("byteStride",0).asUInt()};
    }
    Array array(const Json::Value& id,unsigned type,const char* shape,size_t width)const {
        require(id.isUInt(),"Missing GLB attribute");
        auto &a=root["accessors"][id.asUInt()];
        require(a["componentType"].asUInt()==type&&a["type"].asString()==shape&&!a.isMember("sparse"),"Unsupported GLB attribute");
        Array v=view(a["bufferView"].asUInt());
        size_t off=a.get("byteOffset",0).asUInt(),count=a["count"].asUInt(),step=v.stride?v.stride:width;
        require(count&&step>=width&&off<v.count&&width<=v.count-off&&count-1<=(v.count-off-width)/step,"Truncated GLB attribute");
        return {v.data+off,count,step};
    }
};
Mat4 transform(Vec3 t,float x,float y,float z,float w) {
    Mat4 m=Mat4::translation(t);
    m.m[0]=1-2*(y*y+z*z); m.m[1]=2*(x*y+z*w); m.m[2]=2*(x*z-y*w);
    m.m[4]=2*(x*y-z*w); m.m[5]=1-2*(x*x+z*z); m.m[6]=2*(y*z+x*w);
    m.m[8]=2*(x*z+y*w); m.m[9]=2*(y*z-x*w); m.m[10]=1-2*(x*x+y*y);
    return m;
}
Mat4 local(const Json::Value &node) {
    auto &q=node["rotation"],&t=node["translation"];
    return transform({t[0].asFloat(),t[1].asFloat(),t[2].asFloat()},q[0].asFloat(),q[1].asFloat(),
        q[2].asFloat(),q.size()?q[3].asFloat():1.f);
}
Texture texture(const Document& doc,const Json::Value& primitive) {
    const auto& g=doc.root;
    auto &mat=g["materials"][primitive["material"].asUInt()];
    auto &tex=g["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"].asUInt()];
    auto &image=g["images"][tex["extensions"]["KHR_texture_basisu"]["source"].asUInt()];
    require(image["mimeType"]=="image/ktx2","Unsupported runtime texture");
    auto data=doc.view(image["bufferView"].asUInt());
    static const bool initialized=[](){basist::basisu_transcoder_init();return true;}();
    (void)initialized;
    auto decoder=std::make_unique<basist::ktx2_transcoder>();
    require(decoder->init(data.data,uint32_t(data.count)),"Invalid controller KTX2");
    auto w=decoder->get_width(),h=decoder->get_height();
    require(w&&h&&w<=2048&&h<=2048&&decoder->get_faces()==1&&decoder->get_layers()<=1,"Invalid texture size");
    Texture out;out.width=w;out.height=h;out.rgba.resize(w*h*4);out.clampS=out.clampT=true;
    require(decoder->start_transcoding()&&decoder->transcode_image_level(0,0,0,out.rgba.data(),w*h,
        basist::transcoder_texture_format::cTFRGBA32),"KTX2 controller transcode failed");
    makeOpaque(out);
    return out;
}
}

// Read only the skinned Touch layout. Other GLB layouts keep the bundled grips.
// The model node defines mesh coordinates. Its parent defines the OpenXR grip pose.
RuntimeGrip decodeRuntimeGrip(const std::vector<uint8_t>& bytes) {
    Document doc(bytes);
    const auto &g=doc.root,&nodes=g["nodes"];
    require(nodes.size()<256,"Too many controller nodes");
    unsigned model=nodes.size(),grip=model,shell=model;
    for(unsigned i=0;i<nodes.size();i++) {
        auto name=nodes[i]["name"].asString();
        if(name=="model")model=i;
        if(name=="grip")grip=i;
        if(name.find("controller_mesh")!=std::string::npos)shell=i;
    }
    require(model<nodes.size()&&grip<nodes.size()&&shell<nodes.size(),"Unknown controller layout");
    const auto &primitive=g["meshes"][nodes[shell]["mesh"].asUInt()]["primitives"][0];
    const auto &attr=primitive["attributes"];
    Array pos=doc.array(attr["POSITION"],5126,"VEC3",12),normal=doc.array(attr["NORMAL"],5126,"VEC3",12);
    Array uv=doc.array(attr["TEXCOORD_0"],5126,"VEC2",8),bones=doc.array(attr["JOINTS_0"],5121,"VEC4",4);
    Array weights=doc.array(attr["WEIGHTS_0"],5126,"VEC4",16),idx=doc.array(primitive["indices"],5123,"SCALAR",2);
    require(pos.count<=65535&&idx.count<=500000&&idx.count%3==0,"Invalid controller mesh");
    RuntimeGrip result;
    result.alignment=local(nodes[grip]);
    auto &out=result.model;
    auto &joints=g["skins"][nodes[shell]["skin"].asUInt()]["joints"];
    require(joints.size()==7,"Unexpected grip skeleton");
    Mat4 basis=local(nodes[model]);
    Mat4 parent=basis*local(nodes[joints[0].asUInt()]);
    const auto &animation=g["animations"][0];
    std::array<std::array<Mat4,9>,7> changes{};
    unsigned found=0;
    for(unsigned j=1;j<7;j++){
        unsigned node=joints[j].asUInt();
        auto name=nodes[node]["name"].asString();
        int action=name=="b_button_a"||name=="b_button_x"?0:
                   name=="b_button_b"||name=="b_button_y"?1:
                   name=="b_button_oculus"||name=="b_button_menu"?2:
                   name=="b_thumbstick"?3:name=="b_trigger_front"?7:name=="b_trigger_grip"?8:-1;
        require(action>=0,"Unknown controller joint");
        Array tr,rot;
        for(auto &c:animation["channels"])if(c["target"]["node"].asUInt()==node) {
            auto &sampler=animation["samplers"][c["sampler"].asUInt()];
            if(c["target"]["path"]=="translation")tr=doc.array(sampler["output"],5126,"VEC3",12);
            if(c["target"]["path"]=="rotation")rot=doc.array(sampler["output"],5126,"VEC4",16);
        }
        require(tr.count&&rot.count==tr.count&&tr.count<=512,"Unsupported controller animation");
        auto sample=[&](size_t i){return parent*transform(tr.vec(i),rot.number(i,0),rot.number(i,1),rot.number(i,2),rot.number(i,3));};
        auto inv=inverseRigid(sample(0));
        // Recover travel limits from the supplied animation instead of relying on fixed frame numbers.
        Vec3 anchor=sample(0).point({})+Vec3{0,.016f,0};
        float best[9]{};
        for(size_t i=1;i<tr.count;i++) {
            Mat4 delta=sample(i)*inv;
            Vec3 d=delta.point(anchor)-anchor;
            for(int k=action;k<(action==3?7:action+1);k++) {
                float score=k==3?d.x:k==4?-d.x:k==5?-d.z:k==6?d.z:length(d);
                if(score>best[k]&&score>.00001f){best[k]=score;changes[j][k]=delta;found|=1u<<k;}
            }
        }
    }
    require(found==511,"Incomplete controller animation");
    for(size_t i=0;i<pos.count;i++) {
        Vertex v;v.p=basis.point(pos.vec(i));v.normal=normalize(basis.point(normal.vec(i))-basis.point({}));
        v.u=uv.number(i,0);v.v=uv.number(i,1);
        require(length(v.p)<.5f,"Controller out of scale");
        out.mesh.vertices.push_back(v);
        out.mesh.radius=std::max(out.mesh.radius,length(v.p));
        const auto joint=bones.at(i);
        for(unsigned k=0;k<9;k++) {
            Vec3 p{},n{};
            for(int l=0;l<4;l++){
                float w=weights.number(i,l);
                if(!w)continue;
                require(joint[l]<7&&w>0&&w<=1,"Invalid skin weight");
                auto &delta=changes[joint[l]][k];
                p=p+delta.point(v.p)*w;n=n+(delta.point(v.normal)-delta.point({}))*w;
            }
            out.positions[k].push_back(p);out.normals[k].push_back(normalize(n));
        }
    }
    for(size_t i=0;i<idx.count;i++) {
        unsigned v=get<uint16_t>(idx.at(i));
        require(v<pos.count,"Invalid triangle");
        out.mesh.indices.push_back(v);
    }
    out.mesh.lit=true;
    result.texture=texture(doc,primitive);
    for(unsigned j=1;j<7;j++) {
        if(nodes[joints[j].asUInt()]["name"].asString().rfind("b_button_",0))continue;
        float u0=1,v0=1,u1=0,v1=0;
        for(size_t i=0;i<pos.count;i++)for(int l=0;l<4;l++)if(bones.at(i)[l]==j&&weights.number(i,l)>.5f) {
            const auto& v=out.mesh.vertices[i];
            u0=std::min(u0,v.u);v0=std::min(v0,v.v);u1=std::max(u1,v.u);v1=std::max(v1,v.v);
        }
        clearCapSymbol(result.texture,u0,v0,u1,v1);
        raiseCap(result.texture,u0,v0,u1,v1);
    }
    return result;
}
}
