// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
#include "career.hpp"
namespace rq {
bool frontendCoursePreviewVisible(bool courseInfo) {return !courseInfo;}
bool frontendCourseMirrorUnlocked(bool tournament,uint8_t flags,const std::array<uint16_t,4> &places) {
    return tournament?places==std::array<uint16_t,4>{0x3fff,0x3fff,0x3fff,0xff}:bool(flags&0x20);
}
std::vector<FrontendCourseOption> frontendCourseOptions(bool tournament,bool network,bool mirrorUnlocked,bool prizeAvailable) {
    std::vector<FrontendCourseOption> result;
    if(mirrorUnlocked)result.push_back(FrontendCourseOption::Mirror);
    if(tournament){if(prizeAvailable)result.push_back(FrontendCourseOption::Winnings);}
    else {
        result.push_back(FrontendCourseOption::Laps);
        if(!network){result.push_back(FrontendCourseOption::Racers);result.push_back(FrontendCourseOption::AiSpeed);}
    }
    return result;
}
SoundEvents FrontendCourseOptionState::advance(const std::vector<FrontendCourseOption> &rows,uint32_t pressed) {
    if(players<1||players>4||rows.size()>4||(!rows.empty()&&(selected<0||size_t(selected)>=rows.size())))throw std::runtime_error("Invalid course option selection");
    if(racers==0)racers=12;if(splitRacers==0)splitRacers=2;
    SoundEvents sounds;auto click=[&]{sounds.emit({88,6,.25f,.75f,false});};
    if(rows.size()>1) {
        if(pressed&0x4000){--selected;click();}if(pressed&0x8000){++selected;click();}
        if(selected<0)selected=int(rows.size())-1;if(size_t(selected)>=rows.size())selected=0;
    }
    auto byte=[](int value){value&=255;return value>=128?value-256:value;};
    auto adjust=[&](int direction) {
        switch(rows.at(selected)) {
        case FrontendCourseOption::Mirror:mirror=!mirror;break;
        case FrontendCourseOption::Winnings:winnings=byte(winnings+direction);break;
        case FrontendCourseOption::Laps:laps=byte(laps+direction);break;
        case FrontendCourseOption::AiSpeed:aiSpeed=byte(aiSpeed+direction);break;
        case FrontendCourseOption::Racers:
            if(players<2)racers=direction>0?(racers==8?12:racers==12?1:(racers<<1)&255):(racers==12?8:racers==1?12:racers>>1);
            else {splitRacers=(splitRacers+direction*2)&255;if(splitRacers==(direction>0?8:0))splitRacers=direction>0?2:6;}
            break;
        case FrontendCourseOption::Demo:demo=demo==0;break;
        case FrontendCourseOption::Cutscene:cutscene+=direction;break;
        default:throw std::runtime_error("Unknown course option");
        }
        click();
    };
    if(!rows.empty()){if(pressed&0x20000)adjust(1);if(pressed&0x10000)adjust(-1);}
    auto wrap=[](int &value,int max){if(value<1)value=max;if(value>max)value=1;};
    wrap(laps,5);wrap(aiSpeed,3);wrap(winnings,3);
    if(cutscene<-1)cutscene=20;if(cutscene>20)cutscene=-1;
    return sounds;
}
std::vector<FrontendFinishCommand> frontendCourseOptionCommands(const FrontendCourseWinningsLabels &labels,
        const std::vector<FrontendCourseOption> &rows,const FrontendCourseOptionState &state,unsigned circuit,unsigned places,float phase) {
    if(rows.size()>4||state.players<1||state.players>4||state.laps<1||state.laps>5||state.aiSpeed<1||state.aiSpeed>3)
        throw std::runtime_error("Invalid course option artwork state");
    std::vector<FrontendFinishCommand> commands;
    auto number=[&](int value) {
        auto text=labels.number;const auto at=text.find("%d");
        if(at==std::string::npos||text.find('%',at+2)!=std::string::npos)throw std::runtime_error("Invalid course number format");
        text.replace(at,2,std::to_string(value));return text;
    };
    for(unsigned row=0;row<rows.size();++row) {
        if(rows[row]==FrontendCourseOption::Winnings) {
            if(state.winnings<1||state.winnings>3)throw std::runtime_error("Invalid winnings artwork state");
            auto winnings=frontendCourseWinnings(labels,unsigned(state.winnings-1),circuit,places,int(row)==state.selected,phase);
            for(auto &command:winnings){command.y+=int(row)*10;commands.push_back(std::move(command));}continue;
        }
        std::string label,value;
        switch(rows[row]) {
        case FrontendCourseOption::Mirror:label=labels.mirror;value=state.mirror?labels.on:labels.off;break;
        case FrontendCourseOption::Laps:label=labels.laps;value=number(state.laps);break;
        case FrontendCourseOption::Racers:label=labels.racers;value=number(state.players<2?state.racers:state.splitRacers);break;
        case FrontendCourseOption::AiSpeed:label=labels.aiSpeed;value=labels.speeds.at(state.aiSpeed-1);break;
        default:throw std::runtime_error("Non-retail course option artwork");
        }
        for(unsigned column=0;column<2;++column) {
            FrontendFinishCommand command;command.x=column?85:30;command.y=160+int(row)*10;
            command.colour=frontendHubRowColour(int(row)==state.selected,phase);command.text=column?value:label;
            commands.push_back(std::move(command));
        }
    }
    return commands;
}
std::vector<FrontendFinishCommand> frontendCourseWinnings(const FrontendCourseWinningsLabels &labels,
        unsigned purse,unsigned circuit,unsigned places,bool selected,float phase) {
    if(purse>=3||circuit>=4||(places!=3&&places!=4))throw std::runtime_error("Invalid course winnings options");
    const auto colour=frontendHubRowColour(selected,phase);std::vector<FrontendFinishCommand> commands;
    auto text=[&](int x,int y,const std::string &value){FrontendFinishCommand command;command.x=x;command.y=y;command.colour=colour;command.text=value;commands.push_back(std::move(command));};
    text(30,160,labels.winnings);text(85,160,labels.purses[purse]);
    for(unsigned place=0;place<places;++place)text(45,170+place*10,labels.places[place]);
    const auto prizes=careerPrizes(purse);
    for(unsigned place=0;place<places;++place) {
        auto amount=labels.amount;const auto at=amount.find("%d");
        if(at==std::string::npos||amount.find('%',at+2)!=std::string::npos)throw std::runtime_error("Invalid course prize format");
        amount.replace(at,2,std::to_string(int(double(prizes[place])*(1.+circuit*.5))));text(105,170+place*10,amount);
    }
    return commands;
}
FrontendHubPanel renderFrontendCourseOptions(const FrontendFonts &fonts,const FrontendCourseWinningsLabels &labels,
        const FrontendCourseOptionState &state,unsigned selected,const std::string &course) {
    const std::vector<FrontendCourseOption> rows{FrontendCourseOption::Laps,FrontendCourseOption::Racers,FrontendCourseOption::AiSpeed};
    return renderFrontendCourseOptions(fonts,labels,rows,state,0,3,selected,course);
}
FrontendHubPanel renderFrontendCourseOptions(const FrontendFonts &fonts,const FrontendCourseWinningsLabels &labels,
        const std::vector<FrontendCourseOption> &rows,const FrontendCourseOptionState &state,unsigned circuit,unsigned places,
        unsigned selected,const std::string &course,bool locked,const FrontendCourseInfoArtwork *art,const FrontendCourseInfoSnapshot *info) {
    if(selected>=rows.size()+2)throw std::runtime_error("Invalid course artwork selection");
    auto commands=frontendCourseOptionCommands(labels,rows,state,circuit,places,0);
    // Keep retail authored row coordinates/styles; the two VR navigation
    // actions are separate additions below them. Selection is tinted on GPU.
    std::vector<FrontendFinishCommand> base,highlight;FrontendHubPanel panel;
    unsigned first=0;int ascent=0;for(const auto &glyph:fonts[4].glyphs)ascent=std::max(ascent,glyph.offsetY);
    for(unsigned row=0;row<rows.size()+2;++row) {
        const bool option=row<rows.size(),winnings=option&&rows[row]==FrontendCourseOption::Winnings;
        // Original records/favourite/prize art occupies the area through y210.
        // Keep the added VR actions together beneath it, in separate columns.
        const int x=option||row==rows.size()?30:180,y=option?160+int(row)*10:222;
        if(!option) {
            FrontendFinishCommand command;command.x=x;command.y=y;
            command.text=row==rows.size()?(locked?"~f4~sCourse locked":"~f4~sUse course"):"~f4~sBack to planets";
            commands.push_back(std::move(command));
        }
        const unsigned count=option?(winnings?2+places*2:2):1;
        for(unsigned i=first;i<first+count;++i) {
            auto command=commands.at(i);command.colour=row==selected?std::array<uint8_t,4>{255,255,255,255}:frontendHubRowColour(false,0);
            (row==selected?highlight:base).push_back(std::move(command));
        }
        first+=count;
        panel.hitRects.push_back({x*4,(y-ascent)*4,(x+115)*4,(y-ascent+10+(winnings?int(places)*10:0))*4});
    }
    if(bool(art)!=bool(info))throw std::runtime_error("Incomplete course information artwork");
    if(art) {
        auto commands=frontendCourseInfoCommands(art->labels,*info);base.insert(base.end(),commands.begin(),commands.end());
    }else {
        FrontendFinishCommand title;title.x=30;title.y=25;title.text="~f4~s"+course;title.colour={255,255,255,255};base.push_back(std::move(title));
    }
    panel.base=renderFrontendCourseWinnings(fonts,base,art?&art->axis:nullptr);panel.highlight=renderFrontendCourseWinnings(fonts,highlight);
    if(art)blitFrontendCourseInfoPortraits(panel.base,*art,*info);return panel;
}
}
