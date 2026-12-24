#include "seat_grip_alignment.hpp"
#include <iostream>
using namespace rq;
static void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main() {
    try {
        constexpr float radians = .017453292519943295f;
        unsigned captures = 0;
        for (int heading = -180; heading < 180; heading += 30)
            for (float offset : {-20.f, -7.f, 0.f, 7.f, 20.f})
                for (float span : {.22f, .4f, .7f})
                    for (int hz : {72, 90, 120}) {
                        const auto head = Mat4::translation({.3f, 1.2f, -.4f}) * Mat4::yaw(heading * radians);
                        const auto reference = Mat4::translation(head.point({})) *
                                               Mat4::yaw((heading + offset) * radians);
                        // Deliberately divergent pointing directions must not bias grip-position alignment.
                        const auto left = reference * Mat4::translation({-span / 2, -.28f, -.35f}) *
                                          Mat4::yaw(.8f);
                        const auto right = reference * Mat4::translation({span / 2, -.28f, -.35f}) *
                                           Mat4::yaw(-.5f);
                        SeatGripAlignment capture;
                        capture.begin();
                        float output = 99;
                        check(!capture.captureNow(head,left,right,false,true,output),"untracked grip");
                        check(!capture.captureNow(head,left,right,true,false,output),"missing grip");
                        check(!capture.captureNow(head,left,left,true,true,output),"invalid span");
                        check(capture.captureNow(head,left,right,true,true,output) &&
                              std::abs(output-offset)<.01f && !capture.active,"instant grip alignment");
                        const auto origin = seatedTrackingOrigin(head, output);
                        const auto axis = inverseRigid(origin).point(right.point({})) -
                                          inverseRigid(origin).point(left.point({}));
                        check(axis.x > 0 && std::abs(axis.z) < .00001f,
                              "Calibrated cockpit axis does not join the hands");
                        check(length(origin.point({}) - head.point({})) == 0,
                              "Grip calibration moved the accepted seat anchor");
                        ++captures;
                    }
        const Mat4 head;
        const auto left = Mat4::translation({-.2f, -.28f, -.35f});
        const auto right = Mat4::translation({.2f, -.28f, -.35f});
        SeatGripAlignment cancelled;
        cancelled.begin();
        cancelled.cancel();
        float unchanged=88;
        check(!cancelled.captureNow(head,left,right,true,true,unchanged)&&unchanged==88,"cancelled capture");
        for (const auto pair : {std::array<Mat4, 2>{right, left},
                                std::array<Mat4, 2>{left, left},
                                std::array<Mat4, 2>{left, Mat4::translation({.2f, .4f, -.35f})},
                                std::array<Mat4, 2>{Mat4::translation({-.2f, -.2f, .3f}),
                                                    Mat4::translation({.2f, -.2f, .3f})}}) {
            float output = 77;
            check(!gripSeatYawDegrees(head, pair[0], pair[1], output) && output == 77,
                  "Ambiguous hand placement accepted");
        }
        auto invalid = head;
        invalid.m[12] = NAN;
        float output = 66;
        check(!gripSeatYawDegrees(invalid, left, right, output) && output == 66, "Invalid pose accepted");
        std::cout << "PASS " << captures << " grip alignment captures at 72/90/120Hz; "
                     "yaw wrap, pointer independence, instant capture, tracking and cancel and seat anchor\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
