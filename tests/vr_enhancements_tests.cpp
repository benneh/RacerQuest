// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vr_enhancements.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
int main(){try{
    VrEnhancements settings;
    require(!settings.raceRadarMode(),"Map should start hidden");
    settings.radarMode=2;
    require(!settings.raceRadarMode(),"Saved range enabled the map");
    settings.showRadar=true;
    require(settings.raceRadarMode()==2,"Map lost its range");
    settings.showRadar=false;
    require(settings.enhancements&&settings.dynamicShadowsEnabled()&&settings.fullSceneryEnabled()&&
            settings.animatedRivalsEnabled()&&settings.fullRivalDetailEnabled()&&settings.controllerModelsEnabled(),
            "Fresh enhancement profile did not default on");
    settings.enhancements=false;settings.raceView=4;
    settings.showRadar=true;
    require(settings.controllerModelsEnabled() && settings.raceRadarMode()==2 &&
            settings.stableSeat() && settings.rideSmoothingMode()==2,"Original mode lost VR preferences");
    for(int view=0;view<=4;++view){
        settings.raceView=view;
        require(settings.raceViewMode()==(view==4?0:view) && settings.fullImmersionView()==(view==4),
                "Original mode lost a camera");
    }
    require(!settings.dynamicShadowsEnabled()&&!settings.fullSceneryEnabled()&&
            !settings.animatedRivalsEnabled()&&!settings.fullRivalDetailEnabled(),
            "Original mode exposed optional rendering");
    settings.enhancements=true;
    require(settings.raceViewMode()==0&&settings.fullImmersionView(),"Immersion was routed through follow camera");
    require(settings.dynamicShadowsEnabled()&&settings.fullSceneryEnabled()&&
            settings.animatedRivalsEnabled()&&settings.fullRivalDetailEnabled(),
            "Enhancement defaults were not active");
    for(int view=1;view<=3;++view){settings.raceView=view;require(settings.raceViewMode()==view&&!settings.fullImmersionView(),"Follow camera mode changed");}
    settings.dynamicVehicleShadows=settings.fullSceneryDistance=settings.animatedRivals=settings.fullRivalDetail=false;
    settings.controllerModels=false;
    require(!settings.dynamicShadowsEnabled()&&!settings.fullSceneryEnabled()&&
            !settings.animatedRivalsEnabled()&&!settings.fullRivalDetailEnabled()&&!settings.controllerModelsEnabled(),
            "Individual rendering preference did not disable");
    std::cout<<"PASS enhancement mode gating, five rendering controls and five camera choices\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
