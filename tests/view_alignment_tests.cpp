// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_view.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
namespace {
constexpr float radians = .017453292519943295f;
Mat4 pitch(float a) {
    Mat4 m;
    m.m[5] = m.m[10] = std::cos(a);
    m.m[6] = std::sin(a);
    m.m[9] = -std::sin(a);
    return m;
}
Mat4 roll(float a) {
    Mat4 m;
    m.m[0] = m.m[5] = std::cos(a);
    m.m[1] = std::sin(a);
    m.m[4] = -std::sin(a);
    return m;
}
void near(float actual, float expected, const char *message) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > .00003f)
        throw std::runtime_error(message);
}
void same(const Mat4 &actual, const Mat4 &expected, const char *message) {
    for (int i = 0; i < 16; ++i)
        near(actual.m[i], expected.m[i], message);
}
} // namespace
int main() {
    try {
        unsigned cases = 0;
        // Drive through repeated complete turns, including the +/-pi yaw wrap,
        // on pitched and banked surfaces. Neutral gaze must follow pod heading
        // without inheriting its bank or accumulating a lap-dependent offset.
        for (int heading = -1080; heading <= 1080; heading += 3)
            for (int slope : {-45, 0, 45})
                for (int bank : {-60, 0, 60}) {
                    Mat4 orientation =
                        Mat4::yaw(heading * radians) * pitch(slope * radians) * roll(bank * radians);
                    Vec3 forward =
                        vrDirectionToGame({-orientation.m[8], -orientation.m[9], -orientation.m[10]});
                    Vec3 up = vrDirectionToGame({orientation.m[4], orientation.m[5], orientation.m[6]});
                    Mat4 body = podBodyPose({}, forward, up);
                    same(body, orientation, "Body axes differ from intended orientation");
                    float yaw = std::atan2(-forward.x, forward.y);
                    Mat4 relative = Mat4::yaw(-yaw) * body;
                    near(std::atan2(relative.m[8], relative.m[10]), 0,
                         "Cockpit and horizon camera headings diverge");
                    ++cases;
                }
        for (int heading = -180; heading <= 180; heading += 15)
            for (int lookPitch : {-60, -15, 0, 30, 60})
                for (int lookRoll : {-30, 0, 30}) {
                    Mat4 tilt = pitch(lookPitch * radians) * roll(lookRoll * radians);
                    Mat4 head = Mat4::translation({.8f, 1.2f, -.4f}) * Mat4::yaw(heading * radians) * tilt;
                    Mat4 origin = seatedTrackingOrigin(head);
                    same(inverseRigid(origin) * head, tilt,
                         "Recenter must remove heading/position but preserve live pitch/roll");
                    // A later look and lean must remain live. Stereo separation is
                    // carried through the same transform, never flattened to head center.
                    Mat4 moved = Mat4::translation({.1f, .04f, -.05f}) * Mat4::yaw(20 * radians) * tilt;
                    for (float eye : {-.032f, .032f}) {
                        Mat4 expected = moved * Mat4::translation({eye, 0, 0});
                        same(inverseRigid(origin) * (origin * expected), expected,
                             "Live look, lean or stereo separation lost");
                    }
                    // Equivalent poses before/after a LOCAL yaw/translation change
                    // must give the same freshly centered view.
                    Mat4 reference = Mat4::translation({-2, .3f, 1}) * Mat4::yaw(-70 * radians);
                    Mat4 rebased = inverseRigid(reference) * head;
                    same(inverseRigid(seatedTrackingOrigin(rebased)) * rebased, tilt,
                         "Reference-space recenter introduces view heading error");
                    ++cases;
                }
        // The controller overlay's eye-local transform must match the same hand
        // placed through the seated world transform, at either eye and after
        // arbitrary recenter, pod heading and live head movement.
        for (int heading = -180; heading <= 180; heading += 15)
            for (int neutral = -150; neutral <= 150; neutral += 30)
                for (float eyeOffset : {-.032f, .032f}) {
                    Mat4 origin = Mat4::translation({.4f, 1.1f, -.6f}) * Mat4::yaw(neutral * radians);
                    Mat4 eye = origin * Mat4::translation({.06f, -.04f, .02f}) * Mat4::yaw(13 * radians) *
                               pitch(-25 * radians) * roll(7 * radians) *
                               Mat4::translation({eyeOffset, 0, 0});
                    Mat4 hand = origin * Mat4::translation({.2f, -.3f, -.45f}) * Mat4::yaw(-10 * radians) *
                                pitch(30 * radians);
                    Mat4 seat = Mat4::translation({2, 1, -3}) * Mat4::yaw(heading * radians);
                    Mat4 eyeWorld = seat * inverseRigid(origin) * eye;
                    Mat4 handWorld = seat * inverseRigid(origin) * hand;
                    same(inverseRigid(eyeWorld) * handWorld, inverseRigid(eye) * hand,
                         "Controller overlay diverges from seated world rendering");
                    ++cases;
                }
        for (int heading = -180; heading <= 180; heading += 15)
            for (float requested : {-20.f, -7.f, 0.f, 7.f, 20.f})
                for (int headPitch : {-20, 0, 20}) {
                    const Mat4 head = Mat4::translation({.3f, 1.1f, -.2f}) * Mat4::yaw(heading * radians) *
                                      pitch(headPitch * radians);
                    const Mat4 left = Mat4::yaw((heading + requested - 4) * radians) * pitch(5 * radians);
                    const Mat4 right = Mat4::yaw((heading + requested + 4) * radians) * pitch(30 * radians);
                    float captured = 99;
                    if (!controllerSeatYawDegrees(head, left, right, captured))
                        throw std::runtime_error("Valid hand alignment rejected");
                    near(captured, requested, "Calibration must equally weight horizontal tip directions");
                    const Mat4 origin = seatedTrackingOrigin(head, captured);
                    Mat4 centerTip = Mat4::yaw((heading + requested) * radians);
                    const Mat4 centered = inverseRigid(origin) * centerTip;
                    near(std::atan2(centered.m[8], centered.m[10]), 0,
                         "Average pointer direction must align with cockpit forward");
                    const Mat4 relativeHead = inverseRigid(origin) * head;
                    near(relativeHead.m[12], 0, "Hand alignment must not shift the head sideways");
                    near(relativeHead.m[13], 0, "Hand alignment must not shift head height");
                    near(relativeHead.m[14], 0, "Hand alignment must not shift the head forward");
                    // Keep the offset on a later Meta recenter without sampling hands again.
                    const Mat4 movedHead = Mat4::translation({-1, .8f, .7f}) * Mat4::yaw(-65 * radians);
                    const Mat4 laterOrigin = seatedTrackingOrigin(movedHead, captured);
                    same(inverseRigid(laterOrigin) * movedHead, Mat4::yaw(-requested * radians),
                         "Saved seated-forward offset must survive later headset recenter");
                    ++cases;
                }
        float rejected = 123;
        Mat4 invalid;
        invalid.m[0] = NAN;
        if (controllerSeatYawDegrees({}, pitch(85 * radians), {}, rejected) ||
            controllerSeatYawDegrees(pitch(85 * radians), {}, {}, rejected) ||
            controllerSeatYawDegrees({}, Mat4::yaw(80 * radians), {}, rejected) ||
            controllerSeatYawDegrees({}, Mat4::yaw(45 * radians), Mat4::yaw(45 * radians), rejected) ||
            controllerSeatYawDegrees({}, invalid, {}, rejected))
            throw std::runtime_error("Ambiguous/out-of-range calibration accepted");
        near(rejected, 123, "Rejected calibration must preserve previous offset");
        same(seatedTrackingOrigin({}, NAN), Mat4{}, "Malformed stored offset must fall back to zero");
        same(seatedTrackingOrigin({}, 500), Mat4::yaw(30 * radians), "Stored offset must be bounded");
        std::cout << "PASS view alignment: " << cases
                  << " heading/bank/recenter cases; live gaze and stereo preserved\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
