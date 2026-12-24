// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_course_options.hpp"
#include "menu_pointer.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_course_option_art_tests executable fixture outputDirectory");
        const auto labels=readFrontendCourseWinningsLabels(argv[1]);const auto fonts=readFrontendFonts(argv[1]);
        std::ifstream fixture(argv[2]);char kind;unsigned cases=0,total=0;bool shiftedPrizes=false;
        while(fixture>>kind) {
            require(kind=='C',"Missing course art case");unsigned count;fixture>>count;
            std::vector<FrontendCourseOption> rows;for(unsigned i=0;i<count;++i){unsigned row;fixture>>row;rows.push_back(FrontendCourseOption(row));}
            FrontendCourseOptionState state;unsigned circuit,places,draws;float phase;
            fixture>>state.selected>>state.players>>state.laps>>state.racers>>state.splitRacers>>state.aiSpeed>>state.winnings>>state.mirror>>circuit>>places>>phase>>draws;
            const auto commands=frontendCourseOptionCommands(labels,rows,state,circuit,places,phase);
            require(commands.size()==draws,"Course option draw count differs");
            for(const auto &command:commands) {
                int x,y,r,g,b,a;std::string text;fixture>>kind>>x>>y>>r>>g>>b>>a>>std::quoted(text);
                require(bool(fixture)&&kind=='T',"Truncated course art fixture");
                if(command.x!=x||command.y!=y||command.text!=text||command.colour!=std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)}) {
                    std::cerr<<"Case"<<cases<<" actual "<<command.x<<','<<command.y<<' '<<command.text<<" expected "<<x<<','<<y<<' '<<text<<'\n';
                    throw std::runtime_error("Original course option text/position/colour differs");
                }
                ++total;
            }
            if(rows.size()==2&&rows[0]==FrontendCourseOption::Mirror&&rows[1]==FrontendCourseOption::Winnings) {
                require(commands[2].y==170&&commands.back().y==170+int(places)*10,"Mirror-before-Winnings offset lost");shiftedPrizes=true;
            }
            ++cases;
        }
        require(cases==900&&total==5568&&shiftedPrizes,"Incomplete original course artwork fixture");
        FrontendCourseOptionState state;state.laps=5;state.racers=8;state.aiSpeed=3;
        const std::vector<std::vector<FrontendCourseOption>> lists{{},{FrontendCourseOption::Mirror},{FrontendCourseOption::Winnings},
            {FrontendCourseOption::Mirror,FrontendCourseOption::Winnings},
            {FrontendCourseOption::Mirror,FrontendCourseOption::Laps,FrontendCourseOption::Racers,FrontendCourseOption::AiSpeed}};
        for(const auto &rows:lists)for(unsigned selected=0;selected<rows.size()+2;++selected) {
            const auto panel=renderFrontendCourseOptions(fonts,labels,rows,state,3,4,selected,"THE BOONTA CLASSIC");
            require(panel.hitRects.size()==rows.size()+2,"Retail row list omitted VR navigation");
            for(unsigned row=0;row<panel.hitRects.size();++row) {
                const auto &r=panel.hitRects[row];require(r[0]>=0&&r[1]>=0&&r[2]<=1280&&r[3]<=960,"Course pointer outside canvas");
                const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                require(frontendHubPointerOption(hit,panel.hitRects)==int(row),"Winnings block overlaps another pointer row");
            }
        }
        for(unsigned selected=0;selected<5;++selected) {
            const auto panel=renderFrontendCourseOptions(fonts,labels,state,selected,"BOONTA TRAINING COURSE");
            require(panel.hitRects.size()==5&&panel.base.width==1280&&panel.base.height==960,"Incomplete free-course panel");
            for(unsigned row=0;row<5;++row) {
                const auto &r=panel.hitRects[row];const Vec3 hit{((r[0]+r[2])*.5f/1280-.5f)*1.7f,(.5f-(r[1]+r[3])*.5f/960)*1.275f,0};
                require(frontendHubPointerOption(hit,panel.hitRects)==int(row),"Authored option pointer row mismatch");
            }
            require(frontendHubPointerOption({.6f,0,0},panel.hitRects)==-1,"Preview activates a course row");
            if(selected==0||selected==4) {
                std::ofstream out(std::string(argv[3])+"/course-options-"+std::to_string(selected)+".ppm",std::ios::binary);out<<"P6\n1280 960\n255\n";
                for(unsigned pixel=0;pixel<1280*960;++pixel) {
                    char colour[3];for(unsigned c=0;c<3;++c) {
                        const auto *base=&panel.base.rgba[pixel*4],*high=&panel.highlight.rgba[pixel*4];
                        const unsigned background=(base[c]*base[3]+24*(255-base[3]))/255;
                        colour[c]=char((high[c]*high[3]+background*(255-high[3]))/255);
                    }out.write(colour,3);
                }
            }
        }
        std::cout<<"PASS"<<cases<<"owned retail course layouts,"<<total<<"exact draw requests,including Mirror-before-Winnings,network/split values,selection/pulse;cached free-menu layers and5pointer rows\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
