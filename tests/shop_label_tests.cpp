// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_font.hpp"
#include <iostream>

int main(int argc,char **argv) {
    if(argc!=2)return 2;
    const auto fonts=rq::readFrontendFonts(argv[1]);
    for(unsigned selected:{1u,2u}) {
        const auto panel=rq::renderFrontendShopControls(fonts,"",{},true,selected,"");
        for(int i=1;i<=2;++i) {
            const int top=(119+13*(i-1))*4;
            int l=1280,r=0,t=960,b=0;
            for(int y=top;y<top+52;++y)for(int x=0;x<1280;++x) {
                if(!panel.texture.rgba[(y*1280+x)*4+3])continue;
                l=std::min(l,x);r=std::max(r,x+1);t=std::min(t,y);b=std::max(b,y+1);
            }
            std::cout<<i<<" center "<<(l+r)*.125f<<","<<(t+b)*.125f<<" height "<<(b-t)*.25f<<"\n";
            if(b<=t||t<top+7||b>top+37||std::abs(t+b-2*top-44)>2||
               std::abs(l+r-253*8)>2)return 1;
        }
    }
}
