// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_start.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
 try {
  if(argc!=4)throw std::runtime_error("frontend_dialog_tests executable layout-oracle event-oracle");
  const auto fonts=readFrontendFonts(argv[1]);std::ifstream in(argv[2]);std::string marker,title,message,label;unsigned id,count,cases=0,buttons=0,lines=0;
  auto require=[](bool ok,const std::string &s){if(!ok)throw std::runtime_error(s);};
  while(in>>marker>>id>>std::quoted(title)>>std::quoted(message)>>count) {
   require(marker=="C","Missing dialog case");std::vector<std::string> labels(count);for(auto &s:labels)in>>std::quoted(s);
   std::array<int,4> rect,body,content;std::array<int,2> point;for(auto &v:rect)in>>v;for(auto &v:point)in>>v;for(auto &v:body)in>>v;for(auto &v:content)in>>v;
   unsigned n;in>>n;std::vector<std::string> expected(n);std::vector<std::array<int,2>> points(n);for(unsigned i=0;i<n;++i)in>>std::quoted(expected[i])>>points[i][0]>>points[i][1];
   const auto result=frontendDialogLayout(fonts,title,message,labels);
   if(result.rect!=rect){std::cerr<<"Native rect";for(auto v:result.rect)std::cerr<<' '<<v;std::cerr<<" expected";for(auto v:rect)std::cerr<<' '<<v;std::cerr<<" width="<<fonts[0].width(message)<<" height="<<frontendWidgetTextHeight(fonts[0],message)<<'\n';}
   require(result.rect==rect,"Dialog window differs case"+std::to_string(id));
   require(result.titlePoint==point,"Dialog title differs case"+std::to_string(id));
   require(result.messageRect==body,"Dialog message differs case"+std::to_string(id));
   require(result.contentRect==content&&result.linePoints==points,"Dialog content/text positions differ case"+std::to_string(id));
   require(result.lines==expected,"Dialog wrapping differs case"+std::to_string(id));
   for(unsigned i=0;i<count;++i) {
    unsigned bid,font,flags;int x,y,w,h;in>>marker>>bid>>font>>x>>y>>w>>h>>flags>>std::quoted(label);
    const auto &b=result.buttons[i];require(marker=="B"&&b.id==bid&&b.font==int(font)&&b.flags==flags&&b.text==label&&b.rect==std::array<int,4>{x,y,x+w-1,y+h-1},"Dialog button differs case"+std::to_string(id));++buttons;
   }
   require(bool(in),"Truncated oracle");++cases;lines+=n;
  }
  require(cases==42,"Missing original dialogs");
  std::ifstream events(argv[3]);char kind;unsigned focusCases=0,eventCases=0;
  while(events>>kind) {
   if(kind=='F') {
    unsigned count,selected;events>>count>>selected;
    require(frontendDialogInitialFocus(count)==selected,"Original modal initial focus differs");++focusCases;
   }else {
    unsigned event,arg,blocked,done,result,handled,navigate;events>>event>>arg>>blocked>>done>>result>>handled>>navigate;
    const auto actual=frontendDialogEvent(event,arg,blocked);
    require(kind=='E'&&actual.completed==bool(done)&&actual.result==result&&actual.handled==bool(handled)&&actual.navigate==bool(navigate),"Original modal cancel/result/navigation differs");++eventCases;
   }
   require(bool(events),"Truncated modal events");
  }
  require(focusCases==3&&eventCases==182,"Missing original modal focus/events");
  std::cout<<"PASS "<<cases<<" original dialog windows/title/message regions,"<<buttons<<" button rectangles/styles,"<<lines<<" wrapped lines,"<<focusCases<<" initial focus and "<<eventCases<<" cancel/result/navigation cases\n";
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
