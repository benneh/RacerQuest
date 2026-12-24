// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
namespace rq {
namespace {
std::string substitute(std::string format,const std::string &value) {
    const auto at=format.find("%s");if(at==std::string::npos||format.find('%',at+2)!=std::string::npos)throw std::runtime_error("Invalid course information format");
    format.replace(at,2,value);return format;
}
bool recordSet(const FrontendCourseInfoLabels &labels,const FrontendCourseRecord &record) {
    return std::isfinite(record.seconds)&&record.seconds>=0&&record.seconds<labels.recordLimit;
}
void validate(const FrontendCourseInfoLabels &labels,const FrontendCourseInfoSnapshot &info) {
    if(info.track>=25||(info.required!=3&&info.required!=4)||labels.favorites.at(info.track)>=23)
        throw std::runtime_error("Invalid course information snapshot");
    for(const auto &record:info.records)if(recordSet(labels,record)&&(record.pilot>=23||record.holder.size()>32))
        throw std::runtime_error("Invalid course record snapshot");
}
}
FrontendCourseInfoArtwork loadFrontendCourseInfoArtwork(const std::string &directory,const std::string &executable) {
    FrontendCourseInfoArtwork art;art.labels=readFrontendCourseInfoLabels(executable);const auto block=Bytes::read(directory+"/out_spriteblock.bin");
    art.axis=loadFrontendHorizontalAxis(directory+"/out_spriteblock.bin");
    for(unsigned i=0;i<23;++i)art.portraits[i]=decodeFrontendPortrait(block.asset(art.labels.portraits[i],1,0));
    // UI sprite slots 69..76 are Tatooine, A..F and J.  Their source image
    // IDs are 137,130..136 rather than the UI slot numbers themselves.
    constexpr unsigned planetPreviewIds[]{137,130,131,132,133,134,135,136};
    for(unsigned i=0;i<8;++i)art.planetPreviews[i]=decodeFrontendPortrait(block.asset(planetPreviewIds[i],1,0));
    for(unsigned i=0;i<3;++i)art.courseMedals[i]=decodeFrontendPortrait(block.asset(92+i,1,0));
    art.courseTile=decodeFrontendIntensitySprite(block.asset(95,1,0),true);
    art.courseSelected=decodeFrontendIntensitySprite(block.asset(96,1,0),true);
    constexpr unsigned leagueIds[]{89,91,88,90};
    for(unsigned i=0;i<4;++i)art.leagueScrollbar[i]=decodeFrontendIntensitySprite(block.asset(leagueIds[i],1,0),true);
    art.courseFrame=decodeFrontendIntensitySprite(block.asset(97,1,0),true);return art;
}
std::vector<FrontendFinishCommand> frontendCourseInfoCommands(const FrontendCourseInfoLabels &labels,const FrontendCourseInfoSnapshot &info) {
    validate(labels,info);std::vector<FrontendFinishCommand> commands;
    const std::array<uint8_t,4> cyan{50,255,255,255},gold{163,190,17,255};
    auto text=[&](int x,int y,std::array<uint8_t,4> colour,std::string value) {
        FrontendFinishCommand command;command.x=x;command.y=y;command.colour=colour;command.text=std::move(value);commands.push_back(std::move(command));
    };
    text(160,37,{0,255,0,255},substitute(labels.title,labels.tracks.at(info.track)));
    for(unsigned i=0;i<2;++i) {
        const int x=i?220:100;const auto &record=info.records[i];text(x,55,cyan,labels.records[i]);
        if(recordSet(labels,record)) {
            text(x+30,62,cyan,labels.precise+frontendResultsTime(record.seconds));
            text(x,70,cyan,substitute(labels.holder,record.holder));
        }else text(x,62,cyan,labels.missing);
    }
    for(unsigned i=0;i<2;++i)if(recordSet(labels,info.records[i]))
        text(i?220:100,78,gold,labels.pilots.at(info.records[i].pilot));
    const auto favorite=labels.favorites.at(info.track);text(240,130,cyan,labels.favorite);
    text(240,137,gold,labels.pilots.at(favorite));
    if(info.tournament&&info.prize)text(160,115,gold,labels.minimum.at(info.required==3?0:1));
    return commands;
}
std::vector<FrontendStatDraw> frontendCourseInfoPortraits(const FrontendCourseInfoLabels &labels,const FrontendCourseInfoSnapshot &info) {
    validate(labels,info);std::vector<FrontendStatDraw> result;
    for(unsigned i=0;i<2;++i)if(recordSet(labels,info.records[i])) {
        const unsigned pilot=info.records[i].pilot;result.push_back({pilot+(i?46u:23u),pilot,i?204:84,85,.5f,.5f,{255,255,255,255}});
    }
    const auto favorite=labels.favorites.at(info.track);result.push_back({favorite,favorite,208,145,1,1,{255,255,255,255}});return result;
}
}
