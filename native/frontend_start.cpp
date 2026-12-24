// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_start.hpp"
namespace rq {
unsigned frontendDialogInitialFocus(unsigned buttons) {
    if(buttons<1||buttons>3)throw std::invalid_argument("Invalid original dialog button count");
    return 0;
}
FrontendDialogEvent frontendDialogEvent(unsigned event,unsigned argument,bool blocked) {
    FrontendDialogEvent out;
    if(event==19){out.completed=out.handled=true;out.result=65535;}
    else if(event==1000&&argument<3){out.completed=true;out.result=argument;}
    else if(event==7&&!blocked&&(argument==9||argument>=37&&argument<=40))out.navigate=true;
    return out;
}
FrontendDialogLayout frontendDialogLayout(const FrontendFonts &fonts,const std::string &title,
        const std::string &message,const std::vector<std::string> &labels) {
    if(labels.empty()||labels.size()>3||title.size()>1024||message.size()>4096)throw std::runtime_error("Invalid original dialog");
    const int titleWidth=fonts[6].width(title)+20,titleHeight=frontendWidgetTextHeight(fonts[6],title)+29;
    const int messageWidth=fonts[0].width(message),messageHeight=frontendWidgetTextHeight(fonts[0],message);
    // Original x87 FSQRT/_ftol after unsigned integer division by8.
    const int root=int(std::sqrt(double((uint64_t(messageHeight+5)*messageWidth)>>3)));
    const int bodyWidth=root*8+60,bodyHeight=root+80;
    int buttonWidth=150,buttonHeight=0;
    for(const auto &label:labels) {
        if(label.empty()||label.size()>1024)throw std::runtime_error("Invalid original dialog button");
        buttonWidth=std::max(buttonWidth,fonts[0].width(label)*3);
        buttonHeight=std::max(buttonHeight,frontendWidgetTextHeight(fonts[0],label));
    }
    const int count=int(labels.size()),rowWidth=buttonWidth*std::min(count,2)+count*20;
    const int rowHeight=(buttonHeight+20)*(count==3?2:1);
    const int width=std::max({titleWidth,bodyWidth,rowWidth});
    const int height=titleHeight+(bodyHeight-1)+4+(rowHeight-1)*2;
    const int left=(640-width)/2,top=(480-height)/2;
    FrontendDialogLayout out;out.rect={left,top,left+width-1,top+height-1};
    const int titleX=left+(width-titleWidth)/2,titleY=top;
    out.titlePoint={titleX+10,titleY+10};
    const int bodyX=left+(width-bodyWidth)/2,bodyY=titleY+titleHeight;
    out.messageRect={bodyX,bodyY,bodyX+bodyWidth-1,bodyY+bodyHeight-1};
    out.contentRect={out.messageRect[0]+20,out.messageRect[1]+26,out.messageRect[2]-20,out.messageRect[3]-26};
    const int rowX=left+(width-rowWidth)/2,rowY=bodyY+bodyHeight-1;
    int x=rowX+10,y=rowY+10;
    for(unsigned i=0;i<labels.size();++i) {
        const int h=frontendWidgetTextHeight(fonts[0],labels[i])*3;
        out.buttons.push_back({FrontendProfileWidget::Kind::Button,i,0,{x,y,x+buttonWidth-1,y+h-1},0x100000,labels[i]});
        if(i==0&&count==3)y=rowY+20+h;else x+=20+buttonWidth;
    }
    // Retail wraps by average character advance, retaining markup in its byte
    // count. This deliberately differs from greedy pixel-width word wrapping.
    if(!message.empty()) {
        const size_t limit=size_t(bodyWidth-40)/(unsigned(messageWidth)/message.size()+1);
        size_t start=0;
        for(;;) {
            size_t at=start,last=std::string::npos;
            for(size_t n=0;at<message.size()&&n<limit;++n,++at)if(message[at]==' ')last=at;
            if(at<message.size()&&last!=std::string::npos)out.lines.push_back(message.substr(start,last-start));
            else out.lines.push_back(message.substr(start));
            if(at==message.size()||last==std::string::npos)break;
            start=last+1;
        }
    }
    int lineY=out.contentRect[1];
    for(const auto &line:out.lines) {
        out.linePoints.push_back({out.contentRect[0]+((out.contentRect[2]-out.contentRect[0]+1-fonts[0].width(line))>>1),lineY});
        lineY+=frontendWidgetTextHeight(fonts[0],line)+5;
    }
    return out;
}
FrontendStartRequest FrontendStartState::advance(unsigned event,unsigned argument,bool available) {
    FrontendStartRequest result;
    if(event==19){result.handled=true;return result;}
    if(event==14&&argument) {result.clearInput=result.clearMultiplayer=true;return result;}
    if(event==100) {
        if(pendingDialog==16||pendingDialog==13){result.quit=pendingDialog==16&&argument==0;pendingDialog=0;}
        return result;
    }
    if(event!=1000)return result;
    switch(argument) {
    case 12:case 14:
        tournament=argument==14;result.page=0x2736;result.refreshProfiles=result.profileHeading=true;break;
    case 13:
        tournament=false;
        if(available)result.page=0x186a5;else {pendingDialog=13;result.dialog=13;}break;
    case 15:result.page=21;break;
    case 16:pendingDialog=16;result.dialog=16;break;
    default:break;
    }return result;
}
std::array<bool,32> frontendStartVisibility(bool alternate) {
    std::array<bool,32> result{};for(unsigned i=0;i<32;++i)result[i]=i<6?!alternate:alternate;return result;
}
}
