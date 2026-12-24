#include "scrape_effect.hpp"
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "scrape_placement_tests oracle assets");
        std::ifstream input(argv[1]);
        auto block = Bytes::read(std::string(argv[2]) + "/out_modelblock.bin");
        unsigned projections = 0, widths = 0;
        float error = 0;
        char kind;
        while (input >> kind) {
            if (kind == 'E') {
                unsigned pilot;
                float width;
                Mat4 right, left;
                Vec3 point, expected;
                input >> pilot >> width;
                for (auto &v : right.m) input >> v;
                for (auto &v : left.m) input >> v;
                input >> point.x >> point.y >> point.z >> expected.x >> expected.y >> expected.z;
                const auto actual = originalScrapeProximity(point, right, left, width, pilot == 14);
                error = std::max(error, length(actual - expected));
                require(error < 1e-5, "Original engine proximity mismatch");
                ++projections;
            } else {
                require(kind == 'W', "Unknown fixture row");
                unsigned model, alternate;
                float expected;
                input >> model >> alternate >> expected;
                const auto raw = block.asset(model, 2, 1);
                const auto merged = mergeAlternateModel(raw, block.asset(alternate, 2, 1),
                                                       block.asset(alternate, 2, 0));
                require(std::abs(readPodScrapeWidth(raw) - expected) < 1e-5 &&
                            std::abs(readPodScrapeWidth(merged) - expected) < 1e-5,
                        "Original first-mesh scrape width differs");
                ++widths;
            }
            require(bool(input), "Truncated fixture");
        }
        require(projections == 64 && widths == 23, "Incomplete placement coverage");
        for (Vec3 direction : {Vec3{1, 0, 0}, Vec3{0, -1, 0}, Vec3{}}) {
            auto contact = originalPodContactSpray({10, 20, 30}, direction, {0, 1, 0});
            require(contact.active && contact.size == .2f &&
                        length(contact.point - (Vec3{10, 20, 30} + direction * 6)) < 1e-6 &&
                        length(contact.normal + direction) == 0,
                    "Pod contact spray does not preserve original anchor/normal");
        }
        std::cout << "PASS " << projections << " original engine projections, " << widths
                  << " original model widths (raw/merged), pod-contact anchor; max error=" << error << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
