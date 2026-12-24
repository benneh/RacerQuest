// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_profile.hpp"
#include "frontend_start.hpp"
#include "frontend.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
static void writeImage(const Texture &image,const std::string &path) {
    std::ofstream out(path,std::ios::binary);out<<"P6\n"<<image.width<<' '<<image.height<<"\n255\n";
    for(size_t i=0;i<image.rgba.size();i+=4)for(unsigned c=0;c<3;++c){const uint8_t v=uint8_t((image.rgba[i+c]*image.rgba[i+3]+12*(255-image.rgba[i+3]))/255);out.write(reinterpret_cast<const char *>(&v),1);}
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_profile_art_tests executable imagesDirectory fixtureDirectory");const std::string root=argv[3];
        const auto theme=loadFrontendMenuTheme(argv[2]);std::ifstream pixels(root+"/profile-theme-pixels-oracle.txt");unsigned id,w,h,count=0;uint64_t hash,totalPixels=0;std::string name;
        while(pixels>>id>>name>>w>>h>>hash) {
            const auto &image=theme.image(id);uint64_t actual=14695981039346656037ull;for(auto b:image.rgba)actual=(actual^b)*1099511628211ull;
            require(image.width==int(w)&&image.height==int(h)&&actual==hash,"Original widget theme pixels differ");++count;totalPixels+=uint64_t(w)*h;
        }require(count==32,"Incomplete widget image reference");
        const auto fonts=readFrontendFonts(argv[1]);const auto labels=readFrontendProfileLabels(argv[1]);const auto layout=frontendProfileLayout(fonts,theme,labels);
        std::ifstream widgets(root+"/profile-layout-oracle.txt");std::string line;count=0;
        while(std::getline(widgets,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            const auto divider=line.find('|');require(divider!=std::string::npos&&count<layout.size(),"Invalid profile widget fixture");std::istringstream in(line.substr(0,divider));
            unsigned kind,id,flags;int font;std::array<int,4> rect;in>>kind>>id>>font>>rect[0]>>rect[1]>>rect[2]>>rect[3]>>flags;const auto &widget=layout[count++];
            if(!(bool(in)&&unsigned(widget.kind)==kind&&widget.id==id&&widget.font==font&&widget.rect==rect&&widget.flags==flags&&widget.text==line.substr(divider+1))) {
                std::cerr<<"Widget"<<count<<" native="<<unsigned(widget.kind)<<' '<<widget.id<<' '<<widget.font;for(auto n:widget.rect)std::cerr<<' '<<n;
                std::cerr<<' '<<widget.flags<<'|'<<widget.text<<" reference="<<line<<'\n';throw std::runtime_error("Original profile widget layout/text differs");
            }
        }require(count==7,"Incomplete original profile controls");
        std::ifstream field(root+"/profile-name-origin-oracle.txt");unsigned fieldCases=0,rawCaretDifferences=0;
        while(std::getline(field,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();const auto divider=line.find('|');require(divider!=std::string::npos,"Invalid name geometry fixture");
            std::istringstream in(line.substr(0,divider));std::array<int,4> rect,caret;int x,y,rendered;
            in>>rect[0]>>rect[1]>>rect[2]>>rect[3]>>x>>y>>caret[0]>>caret[1]>>caret[2]>>caret[3]>>rendered;
            const auto value=line.substr(divider+1);const auto geometry=frontendProfileNameGeometry(fonts,value,rect);
            require(bool(in)&&geometry.textX==x&&geometry.textY==y&&geometry.caret[1]==caret[1]&&geometry.caret[2]==caret[2]&&geometry.caret[3]==caret[3],"Original name field origin/caret shape differs");
            require(geometry.caret[0]==x+rendered,"VR caret does not follow original rendered glyph advances");rawCaretDifferences+=geometry.caret[0]!=caret[0];++fieldCases;
        }require(fieldCases==21&&rawCaretDifferences>0,"Incomplete name origin/raw-substring/rendered-width reference");
        std::ifstream fixture(root+"/profile-theme-geometry-oracle.txt");char marker;unsigned cases=0,draws=0;
        while(fixture>>marker) {
            require(marker=='C',"Missing widget geometry case");unsigned width,kind,selected,flags,length;std::array<int,4> r;
            fixture>>width>>r[0]>>r[1]>>r[2]>>r[3]>>kind>>selected>>flags>>length;
            const auto commands=kind<2?frontendPanelFrame(theme,r,kind==1,selected,width):frontendButtonFrame(theme,r,flags,selected);
            require(commands.size()==length,"Original frame command count differs");
            for(const auto &d:commands) {
                unsigned slot,image,mode,bits,red,green,blue,alpha;std::array<int,4> rect;int dx,dy;
                fixture>>marker>>slot>>image>>rect[0]>>rect[1]>>rect[2]>>rect[3]>>mode>>bits>>red>>green>>blue>>alpha>>dx>>dy;
                require(bool(fixture)&&marker=='D'&&d.slot==slot&&d.image==image&&d.rect==rect&&d.mode==mode&&d.flags==bits&&d.dx==dx&&d.dy==dy&&d.colour==std::array<uint8_t,4>{uint8_t(red),uint8_t(green),uint8_t(blue),uint8_t(alpha)},"Original widget rectangle/flip/offset/colour differs");++draws;
            }++cases;
        }require(cases==100&&draws==620,"Incomplete original theme geometry reference");
        std::ifstream scroll(root+"/profile-scroll-oracle.txt");unsigned scrollCases=0,scrollDraws=0,scrollSteps=0;
        while(scroll>>marker) {
            if(marker=='S') {
                unsigned count,first,expected;int direction;scroll>>count>>first>>direction>>expected;
                require(frontendProfileScrollStep(count,first,direction)==expected,"Original roster scroll callback differs");++scrollSteps;continue;
            }
            int x,y,length,w,h;unsigned focus,n;scroll>>x>>y>>length>>focus>>w>>h>>n;
            const auto actual=frontendProfileScroll(theme,x,y,length,focus!=0);
            require(marker=='C'&&actual.size()==n&&w==46&&h==length,"Original roster control size differs");
            for(const auto &d:actual) {
                unsigned slot,image,mode,bits,r,g,b,a;std::array<int,4> rect;
                scroll>>marker>>slot>>image>>rect[0]>>rect[1]>>rect[2]>>rect[3]>>mode>>bits>>r>>g>>b>>a;
                require(bool(scroll)&&marker=='D'&&d.slot==slot&&d.image==image&&d.rect==rect&&d.mode==mode&&d.flags==bits&&d.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Original roster scroll sprite differs");++scrollDraws;
            }++scrollCases;
        }
        require(scrollCases==8&&scrollDraws==48&&scrollSteps==36,"Missing roster scroll references");
        std::vector<FrontendWidgetSprite> assembled;
        for(const auto &widget:layout) {
            auto commands=widget.kind==FrontendProfileWidget::Kind::List?frontendPanelFrame(theme,widget.rect,false,false):
                widget.kind==FrontendProfileWidget::Kind::Entry?frontendPanelFrame(theme,widget.rect,true,false):
                widget.kind==FrontendProfileWidget::Kind::Button?frontendButtonFrame(theme,widget.rect,widget.flags,false):std::vector<FrontendWidgetSprite>{};
            assembled.insert(assembled.end(),commands.begin(),commands.end());
        }
        writeImage(renderFrontendWidgetArtwork(theme,assembled),root+"/profile-widget-artwork.ppm");
        const auto assets=loadFrontendProfileAssets(argv[2],argv[1]);FrontendProfileView view;
        const auto startLabels=readFrontendStartLabels(argv[1]);
        const auto start0=renderFrontendStartPanel(assets,startLabels,{},0,false,1),start1=renderFrontendStartPanel(assets,startLabels,{},1,false,1);
        require(start0.highlight.rgba!=start1.highlight.rgba&&
                std::any_of(start0.highlight.rgba.begin(),start0.highlight.rgba.end(),[](uint8_t value){return value!=0;})&&
                std::any_of(start1.highlight.rgba.begin(),start1.highlight.rgba.end(),[](uint8_t value){return value!=0;}),
                "Original title focus was baked into the static controls instead of a live shimmer layer");
        require(frontendHubRowColour(true,0)!=frontendHubRowColour(true,.25f)&&
                frontendHubRowColour(false,0)==frontendHubRowColour(false,.25f),
                "Original selected colour cycle is not live and focus-only");
        require(frontendWidgetShimmerAlpha(0)==100&&frontendWidgetShimmerAlpha(0x40000000)==178&&
                frontendWidgetShimmerAlpha(0x7fffffff)==255&&
                frontendWidgetShimmerAlpha(0x12345678)!=frontendWidgetShimmerAlpha(0x6543210),
                "Original white sprite-control flicker does not match swrUI_RandomizeSpriteAlpha");
        FrontendHorizontalAxisArtwork syntheticAxis;
        for(auto &sprite:syntheticAxis.sprites){sprite.width=sprite.height=1;sprite.rgba={255,255,255,255};}
        const auto racerOk=renderFrontendRacerSelection(fonts,syntheticAxis,&theme,"ANAKIN SKYWALKER",39,0);
        const auto racerLeft=renderFrontendRacerSelection(fonts,syntheticAxis,&theme,"ANAKIN SKYWALKER",70,.25f);
        require(racerOk.highlight.rgba!=racerLeft.highlight.rgba&&
                std::any_of(racerOk.highlight.rgba.begin(),racerOk.highlight.rgba.end(),[](uint8_t value){return value!=0;})&&
                std::any_of(racerLeft.highlight.rgba.begin(),racerLeft.highlight.rgba.end(),[](uint8_t value){return value!=0;}),
                "Vehicle arrows and OK control were not separated into the live shimmer layer");
        for(unsigned i=0;i<18;++i)view.entries.push_back({i+1,i==2?std::string(32,'W'):"Racer "+std::to_string(i+1)});
        {auto shortList=view;shortList.entries.resize(12);require(!frontendProfileScrollVisible(fonts,shortList),"Fitting roster acquired scroll control");shortList.entries.push_back({99,"Extra"});require(frontendProfileScrollVisible(fonts,shortList),"Partial last row did not show scroll control");}
        view.active=4;view.selected=13;view.first=8;view.entries[8].name.clear();const auto roster=renderFrontendProfilePanel(assets,view);
        auto adjacentFocus=view;adjacentFocus.selected=12;const auto adjacentRoster=renderFrontendProfilePanel(assets,adjacentFocus);
        require(roster.highlight.rgba!=adjacentRoster.highlight.rgba&&
                std::any_of(adjacentRoster.highlight.rgba.begin(),adjacentRoster.highlight.rgba.end(),[](uint8_t value){return value!=0;}),
                "Original roster focus was baked into the static profile page");
        auto explicitName=view;explicitName.entries[8].name="(unnamed racer 9)";
        require(renderFrontendProfilePanel(assets,explicitName).texture.rgba==roster.texture.rgba,"Unnamed legacy row was clipped or sized differently from its display text");
        require(roster.actions.size()>4&&roster.actions.front()==18&&roster.actions.back()==17,"Profile pointer actions lost roster/button mapping");
        require(roster.highlight.width==1280&&roster.highlight.height==960&&
            std::any_of(roster.highlight.rgba.begin(),roster.highlight.rgba.end(),[](uint8_t value){return value!=0;}),
            "Focused roster lost the original selected-border layer");
        require(roster.texture.width==1280&&roster.texture.height==960,"Profile page aspect differs");writeImage(roster.texture,root+"/profile-roster.ppm");
        view.removeName="Racer 4";view.selected=0;const auto confirm=renderFrontendProfilePanel(assets,view);
        require(confirm.actions==std::vector<int>{0,1}&&confirm.hitRects.size()==2,"Removal dialog exposed underlying roster actions");writeImage(confirm.texture,root+"/profile-remove.ppm");
        auto hiddenParent=view;hiddenParent.first=0;hiddenParent.active=999;
        for(auto &entry:hiddenParent.entries)entry.name="HIDDEN PARENT TEXT";
        require(renderFrontendProfilePanel(assets,hiddenParent).texture.rgba==confirm.texture.rgba,"Hidden profile controls bled into modal pixels");
        auto restored=view;restored.removeName.reset();restored.selected=13;
        require(renderFrontendProfilePanel(assets,restored).texture.rgba==roster.texture.rgba,"Closing modal failed to restore original profile controls");
        view.removeName.reset();view.nameEntry=FrontendProfileNameEntry{"Quest Fresh","upper A"};view.selected=0;
        const auto entry=renderFrontendProfilePanel(assets,view);auto actions=entry.actions;std::sort(actions.begin(),actions.end());
        require(actions==std::vector<int>{0,1,2,3,4}&&entry.caret,"Name entry exposed roster or removal pointers");writeImage(entry.texture,root+"/profile-name.ppm");
        view.nameEntry->character.clear();const auto typed=renderFrontendProfilePanel(assets,view);auto typedActions=typed.actions;std::sort(typedActions.begin(),typedActions.end());
        require(typedActions==std::vector<int>{0,3,4}&&typed.caret,"Keyboard name entry still offered the character picker");writeImage(typed.texture,root+"/profile-name-typed.ppm");
        view.nameEntry->character="upper A";
        view.nameEntry->draft=std::string(24,'W');const auto longName=renderFrontendProfilePanel(assets,view);
        require(longName.caret&&(*longName.caret)[0]<=420&&(*longName.caret)[0]>=219&&view.nameEntry->draft.size()==24,"Long name display lost text or cursor escaped field");writeImage(longName.texture,root+"/profile-name-long.ppm");
        const auto pause=renderFrontendPausePanel(fonts,
            "> Continue\n  Restart Race\n  VR Options\n  Quit Race\n");
        require(pause.texture.width==1280&&pause.texture.height==960&&pause.hitRects.size()==4&&
                pause.hitRects[0]==std::array<int,4>{256,244,1024,292}&&
                pause.hitRects[3]==std::array<int,4>{256,388,1024,436}&&
                std::any_of(pause.texture.rgba.begin(),pause.texture.rgba.end(),[](uint8_t v){return v!=0;}),
                "Retail-coordinate pause overlay layout failed");
        std::ostringstream settingsText;settingsText<<"VR VERSION ENHANCEMENTS\nSTATUS\n\n";
        for(unsigned i=0;i<11;++i)settingsText<<(i==5?"> ":"  ")<<"OPTION "<<i<<'\n';
        settingsText<<"\nLeft stick: select";
        const auto utility=renderFrontendPausePanel(fonts,settingsText.str());
        require(utility.texture.width==1280&&utility.texture.height==960&&utility.hitRects.size()==11&&
                utility.hitRects.front()[1]<utility.hitRects.back()[1]&&
                std::any_of(utility.texture.rgba.begin(),utility.texture.rgba.end(),[](uint8_t v){return v!=0;}),
                "Pause-format VR settings panel failed");
        std::ostringstream denseText;denseText<<"VR SETTINGS\nSTATUS\n\n";for(unsigned i=0;i<22;++i)denseText<<"  ROW "<<i<<'\n';
        const auto dense=renderFrontendPausePanel(fonts,denseText.str());
        require(dense.hitRects.size()==22&&dense.hitRects.back()[3]<=960,"Dense pause-format settings page exceeded the panel");
        writeImage(pause.texture,root+"/pause-menu-vr.ppm");writeImage(utility.texture,root+"/vr-settings-simple.ppm");
        // Independently specified2x2 pixels exercise both original flip bits,
        // inclusive bounds, tint/alpha and clipping without comparing a renderer to itself.
        FrontendMenuTheme synthetic;Texture texture;texture.width=texture.height=2;texture.rgba={255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255};synthetic.images.push_back({1,texture});
        for(unsigned bits:{0u,0x200000u,0x400000u,0x600000u}) {
            const auto image=renderFrontendWidgetArtwork(synthetic,{{0,1,{0,0,1,1},1,bits}},1);
            for(unsigned y=0;y<2;++y)for(unsigned x=0;x<2;++x) {
                const auto source=((bits&0x200000?1-y:y)*2+(bits&0x400000?1-x:x))*4;
                for(unsigned c=0;c<4;++c)require(image.rgba[(y*640+x)*4+c]==texture.rgba[source+c],"Widget artwork flip differs");
            }
        }
        const auto clipped=renderFrontendWidgetArtwork(synthetic,{{0,1,{-1,-1,0,0},1,0,{128,64,255,128}}},1);
        require(clipped.rgba[0]==128&&clipped.rgba[1]==64&&clipped.rgba[2]==255&&clipped.rgba[3]==128&&clipped.rgba[7]==0,"Widget tint/alpha/clipping differs");
        std::cout<<"PASS7owned profile controls/labels/metrics,"<<cases<<"panel/button cases,"<<draws<<"inclusive rectangles/flips/offsets/colours;32owned TGA images/"<<totalPixels<<"RGBA pixels;synthetic artwork flip/tint/alpha/clipping;21original name origins/caret shapes and rendered advances,inline name pointers and long-name preservation;8original scroll controls/48sprites/36offset callbacks and fit/overflow visibility;shared pause-format overlay for dense VR settings\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
