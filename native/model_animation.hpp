// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
#include <vector>
namespace rq {
struct ModelAnimationClock {
    uint32_t flags = 0;
    float start = 0, end = 0, duration = 0, outsideDuration = 0;
    float speed = 1, time = 0;
    int key = 0;
    float loopTransition = 0, transitionDuration = 0, transitionFactor = 0;
    int transitionKey = 0, transitionTime = 0; // Retail truncates the source time to an integer.
};
int originalAnimationKey(const std::vector<float> &times, float time);
void updateOriginalAnimationClock(ModelAnimationClock &clock, const std::vector<float> &times, double dt,
                                  float globalSpeed = 1);
unsigned originalAnimationTextureKey(const ModelAnimationClock &clock, const std::vector<float> &times);
float originalAnimationScalar(const std::vector<float> &times, const std::vector<float> &values, float time,
                              int key);
int16_t originalTextureScrollOffset(float value, int resolution);
Vec3 originalAnimationVec3(const std::vector<float> &times, const std::vector<Vec3> &values, float time,
                           int key);
// Absolute transform produced by retail 0x44d310 before scene traversal.
Mat4 originalComputedNodeTransform(const Mat4 &parent, Vec3 cameraPosition, Vec3 cameraUp, Vec3 localUp,
                                   unsigned orientation, bool followCamera, bool enabled = true);
} // namespace rq
