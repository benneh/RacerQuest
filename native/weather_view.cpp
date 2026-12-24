// SPDX-License-Identifier: AGPL-3.0-or-later
#include "weather_view.hpp"
namespace rq {
WeatherView weatherView(const Mat4 &camera,float sceneScale) {
    WeatherView v;v.position=vrToGame(Vec3{camera.m[12],camera.m[13],camera.m[14]}*(1/sceneScale));
    v.right=normalize(vrDirectionToGame({camera.m[0],camera.m[1],camera.m[2]}));
    v.up=normalize(vrDirectionToGame({camera.m[4],camera.m[5],camera.m[6]}));
    v.forward=normalize(vrDirectionToGame({-camera.m[8],-camera.m[9],-camera.m[10]}));return v;
}
WeatherProjection projectWeather(Vec3 p,const WeatherView &v,WeatherLens lens) {
    const auto relative=p-v.position;const float distance=dot(relative,v.forward);
    WeatherProjection q{-1000,-1000,0,std::max(0.f,distance),false};
    if(distance<=.06f||lens.horizontal<=0||lens.vertical<=0)return q;
    const float x=dot(relative,v.right)/(distance*lens.horizontal),y=dot(relative,v.up)/(distance*lens.vertical);
    if(x<=-1||x>=1||y<=-1||y>=1)return q;
    q.x=(x+1)*v.width*.5f;q.y=(1-y)*v.height*.5f;return q;
}
Track weatherAsset(const Texture &art) {
    Track t;t.textures.push_back(art);Mesh mesh;mesh.texture=0;mesh.translucent=true;mesh.visibleFaces=3;
    mesh.vertices.resize(80*4);
    for(unsigned i=0;i<80;++i)for(unsigned index:{0u,1u,2u,0u,2u,3u})mesh.indices.push_back(i*4+index);
    t.meshes.push_back(std::move(mesh));return t;
}
std::vector<Vertex> weatherVertices(const WeatherPool &pool,const WeatherView &view,WeatherLens lens) {
    std::vector<std::pair<float,unsigned>> order;
    for(unsigned i=0;i<pool.particles.size();++i){const auto &p=pool.particles[i];if(p.sprite<0||!p.state||!p.visible)continue;
        const auto q=projectWeather(p.position,view,lens);if(q.x>=0&&q.distance>.06f)order.emplace_back(q.distance,i);}
    std::sort(order.begin(),order.end(),[](auto a,auto b){return a.first>b.first;});
    std::vector<Vertex> vertices;vertices.reserve(order.size()*4);
    for(const auto [distance,index]:order){const auto &p=pool.particles[index];
        const float width=2*distance*lens.vertical*p.size*32/240;
        Vec3 right=view.right*(width*.5f),up=view.up*(width*.5f),centre=p.position;
        if(p.streak){const auto tail=view.position+view.forward*distance+view.right*((p.endX/(view.width*.5f)-1)*distance*lens.horizontal)+view.up*((1-p.endY/(view.height*.5f))*distance*lens.vertical);
            const auto motion=p.position-tail;const float span=length(motion);
            if(span>width){centre=(p.position+tail)*.5f;up=motion*.5f;right=normalize(cross(motion,view.forward))*(width*.5f);}
        }
        const Vec3 corners[]{centre-right-up,centre+right-up,centre+right+up,centre-right+up};
        const float uv[][2]{{0,0},{1,0},{1,1},{0,1}};
        for(unsigned c=0;c<4;++c){Vertex vertex;vertex.p=gameToVR(corners[c]);vertex.u=uv[c][0];vertex.v=uv[c][1];std::copy(p.colour.begin(),p.colour.end(),vertex.color);vertices.push_back(vertex);}
    }return vertices;
}
}
