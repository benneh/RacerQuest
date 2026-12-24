// SPDX-License-Identifier: AGPL-3.0-or-later
#include "headphone_audio.hpp"
#include "kemar_data.hpp"
#include <stdexcept>
namespace rq {
HeadphoneBank::HeadphoneBank(unsigned rate):rate_(rate) {
    if(rate<8000 || rate>192000)throw std::invalid_argument("Unsupported headphone sample rate");
    const double ratio=double(rate)/44100,cutoff=std::min(1.,ratio);
    taps_=rate==44100?128:unsigned(std::ceil((128+16/cutoff)*ratio));
    if(taps_>headphoneMaxTaps)throw std::runtime_error("Headphone filter exceeds fixed voice storage");
    responses.resize(std::size(kemar::responses)*2*taps_);
    // Hann-windowed sinc resampling. Shared weights are prepared once per
    // output tap; retain acoustic time and DC gain at the negotiated AAudio rate.
    for(unsigned tap=0;tap<taps_;++tap) {
        std::array<double,128> weights{};
        unsigned first=128,last=0;
        for(unsigned n=0;n<128;++n) {
            const double u=(double(n)-double(tap)/ratio)*cutoff;
            if(std::abs(u)>=16)continue;
            const double sinc=std::abs(u)<1e-12?1:std::sin(3.141592653589793*u)/(3.141592653589793*u);
            weights[n]=sinc*(.5+.5*std::cos(3.141592653589793*u/16))*cutoff/ratio;
            first=std::min(first,n);last=n+1;
        }
        for(unsigned response=0;response<std::size(kemar::responses);++response)
            for(unsigned ear=0;ear<2;++ear) {
                double value=0;
                if(rate==44100)value=kemar::responses[response].ears[ear][tap]/32768.;
                else for(unsigned n=first;n<last;++n)value+=weights[n]*kemar::responses[response].ears[ear][n]/32768.;
                responses[(response*2+ear)*taps_+tap]=float(value);
            }
    }
}
bool HeadphoneBank::filters(Vec3 direction,HeadphoneFilters &out) const {
    const float magnitude=length(direction);
    if(!std::isfinite(magnitude)||magnitude<1e-6f)return false;
    direction=direction*(1.f/magnitude);
    float azimuth=std::atan2(direction.x,direction.z)*57.295779513f;
    const bool mirror=azimuth<0;
    azimuth=std::abs(azimuth);
    const float elevation=std::clamp(std::asin(std::clamp(direction.y,-1.f,1.f))*57.295779513f,-40.f,90.f);
    const float ring=(elevation+40)*.1f;
    const unsigned lower=std::min(unsigned(ring),13u),upper=std::min(lower+1,13u);
    const float vertical=ring-lower;
    struct Pair{unsigned a,b;float mix;};
    auto bracket=[&](unsigned index) {
        const auto &row=kemar::rows[index];
        unsigned b=0;
        while(b+1<row.count&&kemar::responses[row.start+b].azimuth<azimuth)++b;
        const unsigned a=b?b-1:0;
        const float x=kemar::responses[row.start+a].azimuth,y=kemar::responses[row.start+b].azimuth;
        return Pair{row.start+a,row.start+b,y>x?std::clamp((azimuth-x)/(y-x),0.f,1.f):0};
    };
    const auto lo=bracket(lower),hi=bracket(upper);
    for(unsigned ear=0;ear<2;++ear) {
        const unsigned channel=mirror?1-ear:ear;
        const float *a=&responses[(lo.a*2+channel)*taps_],*b=&responses[(lo.b*2+channel)*taps_];
        const float *c=&responses[(hi.a*2+channel)*taps_],*d=&responses[(hi.b*2+channel)*taps_];
        for(unsigned tap=0;tap<taps_;++tap) {
            const float low=a[tap]+(b[tap]-a[tap])*lo.mix,high=c[tap]+(d[tap]-c[tap])*hi.mix;
            out[ear][tap]=low+(high-low)*vertical;
        }
    }
    return true;
}
void HeadphoneVoice::aim(const HeadphoneBank &bank,Vec3 direction,bool enabled) {
    taps=bank.taps();blend=1-std::exp(-1./(.02*bank.rate()));
    if(!enabled){targetWet=0;return;}
    if(ready&&length(direction-targetDirection)<1e-6f){targetWet=1;return;}
    HeadphoneFilters desired{};
    if(!bank.filters(direction,desired)){targetWet=0;return;}
    targetDirection=direction;
    if(!ready){current=desired;remaining=0;ready=true;}
    else {
        remaining=std::max(1u,bank.rate()/50);
        target=desired;
    }
    targetWet=1;
}
std::array<float,2> HeadphoneVoice::process(float left,float right,std::array<float,2> pan) {
    if(targetWet==0&&wet<1e-5f) {
        if(ready){history.fill(0);ready=false;wet=0;remaining=0;}
        return {left*pan[0],right*pan[1]};
    }
    wet+=(targetWet-wet)*blend;
    cursor=(cursor+1023)&1023;
    history[cursor]=history[cursor+1024]=(left+right)*.5f;
    std::array<float,2> result{};
    const float advance=remaining?1.f/remaining:0;
    for(unsigned ear=0;ear<2;++ear) {
        float filtered=0;
        if(remaining)for(unsigned tap=0;tap<taps;++tap){current[ear][tap]+=(target[ear][tap]-current[ear][tap])*advance;filtered+=current[ear][tap]*history[cursor+tap];}
        else for(unsigned tap=0;tap<taps;++tap)filtered+=current[ear][tap]*history[cursor+tap];
        const float dry=(ear?right:left)*pan[ear];
        result[ear]=dry+(filtered-dry)*wet;
    }
    if(remaining)--remaining;
    return result;
}
} // namespace rq
