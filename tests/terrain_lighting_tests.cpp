#include "terrain_lighting.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("terrain_lighting_tests oracle.txt");
        std::ifstream input(argv[1]);
        if (!input)
            throw std::runtime_error("Missing lighting oracle");
        unsigned cases = 0;
        int scenario = 0, previous = -1, operation;
        TerrainLightingState state;
        float maximum = 0;
        double dt;
        while (input >> scenario >> dt >> operation) {
            TerrainLight light;
            Vec3 position, ambient, colour, direction;
            RenderLight render;
            uint32_t flags;
            float remaining;
            auto vector = [&](Vec3 &v) { input >> v.x >> v.y >> v.z; };
            input >> light.flags;
            vector(light.ambient);
            vector(light.colour);
            vector(light.direction);
            vector(light.stripeAxis);
            vector(position);
            vector(ambient);
            vector(colour);
            vector(direction);
            vector(render.ambient);
            vector(render.colour);
            vector(render.direction);
            input >> flags >> remaining;
            if (!input)
                throw std::runtime_error("Truncated lighting oracle");
            if (scenario != previous) {
                state = {};
                previous = scenario;
            }
            if (operation)
                loadTerrainLight(state, operation == 2 ? &light : nullptr, dt);
            updateTerrainLight(state, position, dt);
            const float error =
                std::max({length(state.current.ambient - ambient), length(state.current.colour - colour),
                          length(state.current.direction - direction)});
            maximum = std::max(maximum, error);
            if (state.flags != flags || std::abs(state.remaining - remaining) > 1e-6f || error > 1e-4f)
                throw std::runtime_error("Retail lighting mismatch row " + std::to_string(cases) +
                                         " error=" + std::to_string(error));
            const auto rendered = renderTerrainLight(state.current);
            if (length(rendered.ambient - render.ambient) > .004f ||
                length(rendered.colour - render.colour) > .004f ||
                length(rendered.direction - render.direction) > .008f)
                throw std::runtime_error("Quantized lighting mismatch row " + std::to_string(cases));
            ++cases;
        }
        if (cases != 48)
            throw std::runtime_error("Incomplete lighting comparisons");
        TerrainLightingState playback;
        TerrainLightBinding outside{10, {16, {64, 64, 64}}};
        TerrainLightBinding inside{20, {1, {10, 20, 30}}};
        advanceTerrainLight(playback, &outside, {}, .1);
        advanceTerrainLight(playback, &inside, {}, .1);
        const float transitionStart = playback.remaining;
        advanceTerrainLight(playback, &inside, {}, .1);
        if (std::abs(playback.remaining - (transitionStart - .2f)) > 1e-5f)
            throw std::runtime_error("Same behavior restarted the transition");
        advanceTerrainLight(playback, nullptr, {}, .1);
        if (playback.behaviorSource != 20 || playback.target.ambient.x != 10)
            throw std::runtime_error("Airborne light changed");
        TerrainLightBinding noBehavior;
        advanceTerrainLight(playback, &noBehavior, {}, .1);
        if (playback.target.ambient.x != 64)
            throw std::runtime_error("Mesh without behavior did not restore default");
        TerrainLight zero;
        zero.direction = {};
        if (renderTerrainLight(zero).direction.y != 1.f / 128)
            throw std::runtime_error("Degenerate original light direction changed");
        std::cout << "PASS " << cases << " retail lighting transitions, max vector error=" << maximum << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
