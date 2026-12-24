// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>
namespace rq {
// Preserve widget size while separating the controls around the projection.
// Hit rectangles retain the original 1280x960 coordinate system, extended
// above/below its canvas, so rendering and controller rays share one mapping.
constexpr int towerMenuHeight=1792;
constexpr int towerMenuHeaderShift=-145;
constexpr int towerMenuFooterShift=393;
constexpr float towerMenuAspect=float(towerMenuHeight)/1280.f;
constexpr float towerMenuHalfHeight=.85f*towerMenuAspect;
struct TowerMenuCalibration {
    float x=0,y=.07f,z=.03f,scale=1.f;
    int header=towerMenuHeaderShift,footer=towerMenuFooterShift;
    void adjust(unsigned row,int direction,bool fine) {
        const float step=(fine?.002f:.01f)*direction;
        if(row==0)x=std::clamp(x+step,-.75f,.75f);
        if(row==1)y=std::clamp(y+step,-.75f,.75f);
        if(row==2)z=std::clamp(z+step,-.6f,.6f);
        if(row==3)scale=std::clamp(scale+(fine?.01f:.05f)*direction,.5f,2.f);
        if(row==4)header=std::clamp(header-direction*(fine?2:14),-400,200);
        if(row==5)footer=std::clamp(footer-direction*(fine?2:14),-300,415);
    }
    bool read(std::istream &in) {
        std::string tag;TowerMenuCalibration c;
        if(!(in>>tag>>c.x>>c.y>>c.z>>c.scale>>c.header>>c.footer)||tag!="tower_menu_v1"||
           !std::isfinite(c.x)||!std::isfinite(c.y)||!std::isfinite(c.z)||!std::isfinite(c.scale)||
           std::abs(c.x)>.75f||std::abs(c.y)>.75f||std::abs(c.z)>.6f||c.scale<.5f||c.scale>2||
           c.header< -400||c.header>200||c.footer< -300||c.footer>415)return false;
        *this=c;return true;
    }
    void write(std::ostream &out) const {
        out<<"tower_menu_v1 "<<x<<' '<<y<<' '<<z<<' '<<scale<<' '<<header<<' '<<footer<<'\n';
    }
};
}
