#include "pod_view.hpp"
#include "racer_data.hpp"
#include <iostream>
template <class F> void rejects(F f) {
    try {
        f();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Malformed input accepted");
}
int main() {
    try {
        // Recenter must remove arbitrary room translation/yaw without collapsing
        // stereo separation or suppressing later tracked head movement.
        for (float yaw : {-2.f, -.5f, 0.f, 1.7f}) {
            auto head = rq::Mat4::translation({.7f, 1.4f, -.3f}) * rq::Mat4::yaw(yaw);
            auto origin = rq::seatedTrackingOrigin(head);
            auto neutral = rq::inverseRigid(origin) * head;
            if (rq::length(neutral.point({})) > 1e-5f || std::abs(neutral.m[0] - 1) > 1e-5f)
                throw std::runtime_error("Seated recenter left an offset");
            auto left = rq::inverseRigid(origin) * head * rq::Mat4::translation({-.032f, 0, 0});
            auto right = rq::inverseRigid(origin) * head * rq::Mat4::translation({.032f, 0, 0});
            if (std::abs(rq::length(right.point({}) - left.point({})) - .064f) > 1e-5f)
                throw std::runtime_error("Seated recenter changed stereo separation");
            auto moved = rq::inverseRigid(origin) * head * rq::Mat4::translation({.1f, .05f, -.2f});
            if (rq::length(moved.point({}) - rq::Vec3{.1f, .05f, -.2f}) > 1e-5f)
                throw std::runtime_error("Seated recenter lost head translation");
        }
        // Identity and banked game bases must map renderer coordinates without
        // changing handedness, lengths or the tracked metre-to-scene conversion.
        for (rq::Vec3 forward : {rq::Vec3{0, 1, 0}, rq::Vec3{1, 0, 0}, rq::normalize({1, 2, 3})}) {
            auto body = rq::podBodyPose({5, 6, 7}, forward, {0, 0, 1});
            auto center = rq::gameToVR({5, 6, 7});
            auto front = body.point(rq::gameToVR({0, 1, 0})) - center;
            if (rq::length(front - rq::gameToVR(forward)) > 1e-6f ||
                rq::length(rq::inverseRigid(body).point(center)) > 1e-6f)
                throw std::runtime_error("Invalid pod basis conversion");
            auto scaled = rq::uniformScale(rq::drivingRenderScale).point(front);
            if (std::abs(rq::length(scaled) - .5f) > 1e-5f)
                throw std::runtime_error("Invalid seated VR scale");
        }
        rejects([] { rq::Bytes{}.u32(0); });
        rejects([] { rq::Bytes({0, 0, 0, 1, 0, 0, 0, 4, 0, 0, 0, 12}).asset(0, 1, 0); });
        rejects([] { rq::Bytes({0x7f, 0x80, 0, 0}).f32(0); });
        rejects([] { rq::Bytes({0, 0, 0, 1}).asset(0, 2, 1); });
        rejects([] { rq::parseTrack(rq::Bytes({0, 0, 0, 0}), rq::Bytes{}, rq::Bytes{}); });
        rejects([] { rq::parseOpponentModel(rq::Bytes{}, rq::Bytes{}); });
        rejects([] { rq::parseOpponentModel(rq::Bytes({0x50, 0x61, 0x72, 0x74}), rq::Bytes{}); });
        // Alternate-model references use their own base; tagged texture IDs must
        // not be relocated, and malformed masks/destination slots must be rejected.
        rq::Bytes primary(std::vector<uint8_t>(80)), alternate(std::vector<uint8_t>(96)),
            mask(std::vector<uint8_t>(4));
        auto put = [](rq::Bytes &b, size_t at, uint32_t value) {
            for (unsigned i = 0; i < 4; ++i)
                b.data.at(at + i) = uint8_t(value >> (24 - i * 8));
        };
        for (auto *b : {&primary, &alternate}) {
            put(*b, 8, 0xffffffff);
            put(*b, 12, 0x416c744e);
            put(*b, 24, 0x48456e64);
        }
        put(primary, 0, 0x506f6464);
        put(primary, 16, 64);
        put(alternate, 0, 0x4d416c74);
        put(alternate, 4, 64);
        put(alternate, 16, 80);
        put(alternate, 32, 0x0a00002d);
        put(mask, 0, (1u << 30) | (1u << 27) | (1u << 23));
        auto merged = rq::mergeAlternateModel(primary, alternate, mask);
        if (merged.u32(4) != 144 || merged.u32(64) != 160 || merged.u32(112) != 0x0a00002d ||
            primary.u32(64) != 0 || alternate.u32(4) != 64)
            throw std::runtime_error("Alternate-model relocation corrupted source or texture reference");
        rejects([&] { rq::mergeAlternateModel(primary, alternate, rq::Bytes{}); });
        put(primary, 16, 1000);
        rejects([&] { rq::mergeAlternateModel(primary, alternate, mask); });
        put(primary, 16, 64);
        put(alternate, 4, 1000);
        rejects([&] { rq::mergeAlternateModel(primary, alternate, mask); });
        auto m = rq::Mat4::translation({1, 2, 3}) * rq::Mat4::yaw(0.7f);
        auto p = rq::inverseRigid(m).point(m.point({4, 5, 6}));
        if (rq::length(p - rq::Vec3{4, 5, 6}) > 0.0001f)
            throw std::runtime_error("Pose inversion failed");
        std::cout << "Malformed asset and pose tests passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
