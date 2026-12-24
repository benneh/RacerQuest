// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_audio.hpp"
#pragma clang fp contract(off)
namespace rq {
EngineSoundDispatch originalEngineSoundDispatch(uint32_t f0, uint32_t f1, int distance, unsigned pilot,
                                                int localPlayers, int sampleOffset) {
    EngineSoundDispatch out;
    if ((f0 & 0x20) || (f1 & 0x4000000) || ((f0 & 0x100) && localPlayers == 0)) {
        out.fullEngine = true;
    } else if (distance < 500) {
        out.resetTimer = true;
        out.events.sounds[out.events.count++] = {
            int16_t(int(pilot & 1) + 166 + int16_t(sampleOffset)), 4, .25f, 1, true, false, 10, 5000};
    }
    return out;
}
namespace {
double preciseDot(Vec3 a, Vec3 b) {
    return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
}
float originalLength(Vec3 v) {
    return float(std::sqrt(double(float(preciseDot(v, v)))));
}
Vec3 originalNormalize(Vec3 v) {
    float n = originalLength(v);
    if (n >= .0001)
        return {float(double(v.x) / n), float(double(v.y) / n), float(double(v.z) / n)};
    return v;
}
} // namespace
StereoPlacement originalStereoPlacement(Vec3 source, const AudioListener &listener, float volume, float low,
                                        float high, bool stereo) {
    StereoPlacement out;
    if (!std::isfinite(volume) || !std::isfinite(low) || !std::isfinite(high) || low < 0 || high <= low)
        return out;
    Vec3 delta = source - listener.position;
    float squared =
        float(double(delta.x) * delta.x + double(delta.y) * delta.y +
              (double(source.z) - listener.position.z) * (double(source.z) - listener.position.z));
    if (!std::isfinite(squared) || double(high) * high <= squared)
        return out;
    float attenuation = 1;
    if (double(low) * low < squared) {
        float distance = float(std::sqrt(double(squared)));
        // The original compares its unspilled x87 result with a double .01.
        // Wider arithmetic preserves the strict cutoff at exactly 1% gain.
        long double gain =
            1.L - (static_cast<long double>(distance) - low) / (static_cast<long double>(high) - low);
        if (gain < static_cast<long double>(.01))
            return out;
        attenuation = float(std::min(gain, 1.L));
    }
    if (stereo) {
        Vec3 up = originalNormalize(listener.up);
        float plane = float(preciseDot(listener.position, up));
        float offset = float(double(plane) - preciseDot(source, up));
        Vec3 projected = source + up * offset;
        Vec3 direction = projected - listener.position;
        if (direction.x >= .01f || -double(direction.x) >= .01f || direction.y >= .01 ||
            -double(direction.y) >= .01) {
            direction = originalNormalize(direction);
            Vec3 product{
                float(double(direction.y) * listener.forward.z - double(direction.z) * listener.forward.y),
                float(double(direction.z) * listener.forward.x - double(direction.x) * listener.forward.z),
                float(double(direction.x) * listener.forward.y - double(direction.y) * listener.forward.x)};
            double side = originalLength(product);
            if (preciseDot(product, listener.up) < 0)
                side = -side;
            out.pan = int(side * 45 + 64);
        }
    }
    out.volume = attenuation * volume;
    out.audible = out.volume > 0;
    return out;
}
std::array<float, 2> originalPanGains(float pan) {
    float left = 1 - pan, right = pan + 1;
    if (left > 1) {
        right /= left;
        left = 1;
    } else if (right > 1) {
        left /= right;
        right = 1;
    }
    return {std::clamp(left, -1.f, 1.f), std::clamp(right, -1.f, 1.f)};
}
bool originalMusicSound(int sound) {
    return (sound > 141 && sound < 166) || sound == 34;
}
void applyPositionedHeadphones(OriginalSoundRequest &request,Vec3 source,const AudioListener &listener,bool enabled) {
    request.headphones=false;
    request.worldPositioned=std::isfinite(length(source))&&!originalMusicSound(request.sound)&&request.sound>=0;
    if(!request.worldPositioned)return;
    request.sourcePosition=source;
    if(!enabled)return;
    const Vec3 delta=source-listener.position;
    const float distance=length(delta),forwardLength=length(listener.forward),upLength=length(listener.up);
    if(!std::isfinite(distance)||distance<1e-5f||!std::isfinite(forwardLength)||forwardLength<1e-5f||
       !std::isfinite(upLength)||upLength<1e-5f)return;
    const auto forward=normalize(listener.forward),right=normalize(cross(forward,listener.up));
    if(length(right)<.9f)return;
    const auto up=cross(right,forward),direction=delta*(1.f/distance);
    request.headDirection={dot(direction,right),dot(direction,up),dot(direction,forward)};
    request.headphones=true;
}
void applyRivalHeadphones(OriginalSoundRequest &request,Vec3 source,const AudioListener &listener,bool enabled) {
    request.headphones=false;request.worldPositioned=false;
    if(!request.loop || (request.sound!=166&&request.sound!=167))return;
    applyPositionedHeadphones(request,source,listener,enabled);
}
void appendVehicleSounds(SoundEvents &output, const VehicleSoundEvents &events,
                         const AudioListener &listener,bool headphones,int followingSource,uint64_t sourceGeneration) {
    for (unsigned i = 0; i < std::min<unsigned>(events.count, events.sounds.size()); ++i) {
        auto request = events.sounds[i].request;
        const float sourceVolume=request.volume;
        auto placement = originalStereoPlacement(events.sounds[i].source, listener, request.volume,
                                                 request.minDistance, request.maxDistance);
        if (!placement.audible)
            continue;
        request.volume = placement.volume;
        request.pan = std::clamp(float(placement.pan - 64) / 64, -1.f, 1.f);
        applyPositionedHeadphones(request,events.sounds[i].source,listener,headphones);
        request.sourceVolume=sourceVolume;
        if(request.followsSource&&followingSource>=0){request.followingSource=followingSource;request.sourceGeneration=sourceGeneration;}
        output.emit(request);
    }
}
} // namespace rq
