// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_start.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void image(const Texture &texture,const std::string &path) {
    std::ofstream out(path,std::ios::binary);out<<"P6\n"<<texture.width<<' '<<texture.height<<"\n255\n";
    for(size_t i=0;i<texture.rgba.size();i+=4)for(unsigned c=0;c<3;++c){const uint8_t value=uint8_t(unsigned(texture.rgba[i+c])*texture.rgba[i+3]/255);out.write(reinterpret_cast<const char *>(&value),1);}
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_start_tests executable imagesDirectory fixturesDirectory");const std::string root=argv[3];const auto labels=readFrontendStartLabels(argv[1]);
        std::ifstream widgets(root+"/start-menu-all-widgets-oracle.txt");std::string line;unsigned count=0;
        while(std::getline(widgets,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();const auto bar=line.find('|');require(bar!=std::string::npos&&count<labels.widgets.size(),"Invalid start factory reference");
            std::istringstream in(line.substr(0,bar));unsigned kind,id,font,flags;int x,y,w,h;in>>kind>>id>>font>>x>>y>>w>>h>>flags;const auto &actual=labels.widgets[count++];
            require(bool(in)&&unsigned(actual.kind)==kind&&actual.id==id&&actual.font==int(font)&&actual.rect==std::array<int,4>{x,y,w?x+w-1:x,h?y+h-1:y}&&actual.flags==flags&&actual.text==line.substr(bar+1),"Original start factory label/rect/font/style differs");
        }require(count==34,"Incomplete start controls/team/logo marks");
        std::ifstream routes(root+"/start-menu-routes-oracle.txt");unsigned cases=0,pending,mode,alternate,network,event,arg,finalPending,finalMode,dialog,refresh,mp,quit,clear,handled,headings;int page;
        while(routes>>pending>>mode>>alternate>>network>>event>>arg>>finalPending>>finalMode>>page>>dialog>>refresh>>mp>>quit>>clear>>handled>>headings) {
            FrontendStartState state{pending,bool(mode)};const auto result=state.advance(event,arg,network);
            require(state.pendingDialog==finalPending&&state.tournament==bool(finalMode)&&result.page==page&&bool(result.dialog)==bool(dialog)&&result.refreshProfiles==bool(refresh)&&result.clearMultiplayer==bool(mp)&&result.quit==bool(quit)&&result.clearInput==bool(clear)&&result.handled==bool(handled)&&result.profileHeading==bool(headings),"Original start mode/page/dialog/ack route differs");
            const auto visibility=frontendStartVisibility(alternate);for(unsigned i=0;i<visibility.size();++i)require(visibility[i]==(i<6?!alternate:bool(alternate)),"Start/team visibility differs");++cases;
        }require(cases==312,"Incomplete original start decisions");
        const auto assets=loadFrontendProfileAssets(argv[2],argv[1]);std::ifstream frames(root+"/start-menu-settings-frame-oracle.txt");char marker;unsigned styles=0,draws=0;
        while(frames>>marker) {
            require(marker=='C',"Missing Settings frame case");std::array<int,4> r;unsigned selected,length;frames>>r[0]>>r[1]>>r[2]>>r[3]>>selected>>length;
            const auto result=frontendButtonFrame(assets.theme,r,0x10000,selected);require(result.size()==length,"Original Settings frame count differs");
            for(const auto &d:result) {
                unsigned slot,id,mode,flags;std::array<int,4> rect;int dx,dy;frames>>marker>>slot>>id>>rect[0]>>rect[1]>>rect[2]>>rect[3]>>mode>>flags>>dx>>dy;
                require(bool(frames)&&marker=='D'&&d.slot==slot&&d.image==id&&d.rect==rect&&d.mode==mode&&d.flags==flags&&d.dx==dx&&d.dy==dy,"Original Settings frame dimensions/flip/offset differ");++draws;
            }++styles;
        }require(styles==10&&draws==30,"Incomplete Settings style reference");
        FrontendTitleTimeline timeline;const float stops[]{0,1.7f,2.2f,3.2f};float elapsed=0;
        for(unsigned i=0;i<4;++i) {
            while(elapsed<stops[i]){const float dt=std::min(1.f/120,stops[i]-elapsed);timeline.advance(dt);elapsed+=dt;}
            const auto panel=renderFrontendStartPanel(assets,labels,timeline.frame(),i%5);
            require(panel.actions==std::vector<int>{14,12,13,15,16}&&panel.hitRects.size()==5,"Start pointers differ from original IDs/order");
            image(panel.texture,root+"/start-menu-"+std::to_string(i)+".ppm");
        }
        const auto team=renderFrontendStartPanel(assets,labels,timeline.frame(11,true),0,true);require(team.actions.empty()&&team.hitRects.empty(),"Hidden main controls remained clickable in team view");image(team.texture,root+"/start-menu-team.ppm");
        std::cout<<"PASS34owned start widgets/labels/fonts/styles,312mode/page/dialog/init/ack decisions,9984visibility updates,10Settings frames/30rectangles,5composed title/team previews and original pointer IDs\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
