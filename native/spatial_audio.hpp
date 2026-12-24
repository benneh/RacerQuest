// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "engine_audio.hpp"
namespace rq {
struct EngineSoundDispatch {
    bool fullEngine = false, resetTimer = false;
    SoundEvents events;
};
// Original 0x470a40: local/forced/demo-favorite dispatch and the near-opponent loop.
EngineSoundDispatch originalEngineSoundDispatch(uint32_t flags0, uint32_t flags1, int distance,
                                                unsigned pilot, int localPlayers = 1, int sampleOffset = 0);
struct AudioListener {
    Vec3 position, forward{0, 1, 0}, up{0, 0, 1};
};
struct StereoPlacement {
    bool audible = false;
    float volume = 0;
    int pan = 64;
};
// Original stereo fallback in 0x426d80, supplied with the live VR head pose.
// This function reproduces stereo positioning. Native headphone filtering and
// rival Doppler are separate presentation paths, not proprietary A3D emulation.
StereoPlacement originalStereoPlacement(Vec3 source, const AudioListener &listener, float volume,
                                        float minimumDistance, float maximumDistance, bool stereo = true);
std::array<float, 2> originalPanGains(float pan);
bool originalMusicSound(int sound);
void applyPositionedHeadphones(OriginalSoundRequest &,Vec3 source,const AudioListener &,bool enabled);
void applyRivalHeadphones(OriginalSoundRequest &,Vec3 source,const AudioListener &,bool enabled);
void appendVehicleSounds(SoundEvents &output, const VehicleSoundEvents &events,
                         const AudioListener &listener,bool headphones=false,
                         int followingSource=-1,uint64_t sourceGeneration=0);
} // namespace rq
