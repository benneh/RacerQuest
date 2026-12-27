// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
namespace rq {
// Saved optional preferences survive switching back to the original port.
// Original artwork/features and essential VR tracking are not optional extras.
struct VrEnhancements {
    // Enhancement mode and newly introduced opt-in feature switches default
    // on. Saved user choices still override these initial values.
    bool enhancements = true;
    bool showRadar = false;
    int raceView = 0, rideSmoothing = 2, radarMode = 1;
    int raceDisplay = 1; // 0 cockpit dashboard, 1 original race HUD, 2 both.
    bool stableCockpit = true, rivalDoppler = true, rivalHeadphones = true;
    bool dynamicVehicleShadows = true, fullSceneryDistance = true;
    bool animatedRivals = true, fullRivalDetail = true, controllerModels = true;
    // VR controls, comfort and HUD preferences apply in both modes.
    // Follow cameras are modes 1..3. Mode 4 is the in-cockpit immersive
    // camera and therefore must not be passed to FollowCamera.
    int raceViewMode() const { return raceView >= 1 && raceView <= 3 ? raceView : 0; }
    bool fullImmersionView() const { return raceView == 4; }
    int rideSmoothingMode() const { return rideSmoothing; }
    bool originalHud() const { return raceDisplay != 0; }
    bool cockpitDashboard() const { return raceDisplay != 1; }
    int raceRadarMode() const { return showRadar ? radarMode : 0; }
    bool stableSeat() const { return stableCockpit; }
    bool spatialAudio() const { return enhancements && rivalHeadphones; }
    bool dopplerEnabled() const { return enhancements && rivalDoppler; }
    bool dynamicShadowsEnabled() const { return enhancements && dynamicVehicleShadows; }
    bool fullSceneryEnabled() const { return enhancements && fullSceneryDistance; }
    bool animatedRivalsEnabled() const { return enhancements && animatedRivals; }
    bool fullRivalDetailEnabled() const { return enhancements && fullRivalDetail; }
    bool controllerModelsEnabled() const { return controllerModels; }
};
} // namespace rq
