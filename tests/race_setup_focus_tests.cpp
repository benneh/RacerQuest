// SPDX-License-Identifier: AGPL-3.0-or-later
// Exercise the production race-setup transitions without starting OpenXR.
#include "../native/quest_main.cpp"
#include <iostream>
#include <sys/stat.h>

struct RaceSetupFocusTest {
    static void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
    static void run(const char *executable,const char *scratch) {
        require(mkdir(scratch,0700)==0,"Cannot create race-setup scratch directory");
        ANativeActivity activity{};activity.internalDataPath=scratch;android_app host{};host.activity=&activity;
        App app(&host);app.loaded=app.menu=true;app.careerRules=readCareerRules(executable);
        app.careerSave=CareerSave::fresh(app.careerRules);
        for(bool tournament:{false,true}) {
            app.originalHub=false;app.originalHubPanelReady=false;app.careerPage=false;app.menuPage=5;
            app.careerSelection={};app.careerSelection.tournament=tournament;
            app.careerPilot=app.careerSave->profile(0).pilot;
            app.originalHubContext=app.careerSelection;app.originalHubSelection=2;
            if(tournament)app.frontCareerSelection=app.careerSelection;else app.frontCareerSelection.reset();
            app.frontCourse=0;app.frontDetails=false;app.selected=35;

            // Planet OK opens CourseInfo; its affirmative row must own focus.
            app.change(1,true);
            require(app.frontendOpen()&&app.frontDetails&&app.selected==35,
                    "CourseInfo did not focus Use Course");

            // Even a remembered nonzero Main Menu row cannot steal focus from
            // Start Race after confirming this course.
            app.change(1,true);
            require(app.originalHubOpen()&&app.selected==0&&!app.hubActions().empty()&&
                    app.hubActions().front()==FrontendHubAction::Start,
                    "Main Menu did not focus Start Race");
        }
        for(bool tournament:{false,true})for(bool fromHub:{false,true}) {
            app.careerSelection={};app.careerSelection.tournament=tournament;
            app.originalHubContext=fromHub?decltype(app.originalHubContext)(app.careerSelection):std::nullopt;
            app.frontCareerSelection=app.careerSelection;
            app.originalHub=false;app.careerPage=false;app.menuPage=7;app.selected=40;
            app.hubDirectInspection=fromHub;app.frontDetails=true;
            app.backMenu();
            // Back returns to whichever screen opened the inspection.
            require(fromHub?app.originalHubOpen()&&app.originalHubRoom==2&&!app.hubDirectInspection:
                    app.frontendOpen()&&app.menuPage==6&&app.selected==39&&!app.garageSceneOpen(),
                    "Inspection Back did not return to the previous screen");
        }
        std::cout<<"PASS Free Play and Tournament default to Use Course then Start Race for consecutive A presses\n";
    }
};

int main(int argc,char **argv) {
    try {
        RaceSetupFocusTest::require(argc==3,"race_setup_focus_tests executable scratch-directory");
        RaceSetupFocusTest::run(argv[1],argv[2]);
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
