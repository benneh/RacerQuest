#include "scrape_lighting.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 2, "scrape_lighting_tests oracle");
        std::ifstream input(argv[1]);
        unsigned seed, active, expectedRng, enabled, count = 0;
        OriginalRandom random;
        Vec3 delta, colour, direction;
        float maxError = 0;
        while (input >> seed >> delta.x >> delta.y >> delta.z >> active >> expectedRng >> enabled >>
               colour.x >> colour.y >> colour.z >> direction.x >> direction.y >> direction.z) {
            if (count % 5 == 0)
                random.state = seed;
            RenderLight light;
            applyScrapeLight(light, {bool(active), {}}, delta, random);
            require(random.state == expectedRng, "Scrape-light RNG mismatch");
            if (enabled == 2) {
                maxError = std::max({maxError, length(light.secondaryColour - colour),
                                     length(light.secondaryDirection - direction)});
                require(maxError < 1e-6f, "Original second light mismatch");
            } else {
                require(length(light.secondaryColour) == 0 && length(light.secondaryDirection) == 0,
                        "Inactive scrape light leaked");
            }
            require(light.ambient.x == 64.f / 255 && light.colour.x == 1,
                    "Scrape changed terrain light");
            ++count;
        }
        require(count == 150 && input.eof(), "Incomplete scrape fixture");
        ScrapeLightContact contact;
        for (float speed : {0.f, 50.f, 50.01f, 500.f})
            for (float z : {-.51f, -.5f, -.499f, 0.f, .499f, .5f, .51f})
                for (bool hit : {false, true}) {
                    contact = {};
                    contact.record(hit, speed, {0, 0, 1}, {1, 0, z}, {2, 3, 4});
                    require(contact.active == (hit && speed > 50 && std::abs(z) < .5f),
                            "Scrape threshold mismatch");
                    if (contact.active)
                        require(length(contact.point - Vec3{2.3f, 3, 4 + z * .3f}) < 1e-6,
                                "Spray anchor mismatch");
                }
        contact.record(true, 100, {0, 0, 1}, {1, 0, 0}, {2, 3, 4});
        contact.record(false, 0, {}, {}, {});
        require(contact.take().active && !contact.take().active,
                "Fixed-step scrape was lost or presented twice");
        std::cout << "PASS " << count << " original scrape-light frames, max error=" << maxError
                  << "; contact thresholds, anchor and consume-once checks\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
