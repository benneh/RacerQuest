#include "racer_data.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 3 || argc > 5)
            throw std::runtime_error("track_effect_tests assets oracle [single-model] [rows]");
        const auto block = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        std::ifstream input(argv[2]);
        if (!input)
            throw std::runtime_error("Missing track FX oracle");
        Track effect;
        unsigned model, step, source, flags, lastModel = ~0u, lastStep = ~0u, count = 0, models = 0;
        float time, maxError = 0;
        int key;
        double dt;
        while (input >> model >> step >> dt >> source >> flags >> time >> key) {
            Mat4 expected;
            for (auto &v : expected.m)
                input >> v;
            Mat4 expectedPivot;
            for (auto &v : expectedPivot.m)
                input >> v;
            if (!input)
                throw std::runtime_error("Truncated track FX reference");
            if (model != lastModel) {
                try {
                    effect = parseTrackEffect(block.asset(model, 2, 1), textures);
                } catch (const std::exception &e) {
                    throw std::runtime_error("Effect " + std::to_string(model) + ": " + e.what());
                }
                if (effect.meshes.empty())
                    throw std::runtime_error("Empty track effect geometry");
                stopTrackEffect(effect);
                if (!trackEffectDone(effect))
                    throw std::runtime_error("Stopped effect remains active");
                restartTrackEffect(effect);
                if (trackEffectDone(effect))
                    throw std::runtime_error("Restarted effect already done");
                lastModel = model;
                lastStep = ~0u;
                ++models;
                std::cout << "FX " << model << " meshes=" << effect.meshes.size()
                          << " channels=" << effect.transformAnimations.size()
                          << " scroll=" << effect.textureAnimations.size() << '\n';
            }
            if (lastStep != step) {
                updateTrackTransformAnimations(effect, dt);
                updateTrackTextureAnimations(effect, dt);
                lastStep = step;
            }
            const auto found =
                std::find_if(effect.transformAnimations.begin(), effect.transformAnimations.end(),
                             [&](const auto &c) { return c.source == source; });
            if (found == effect.transformAnimations.end())
                throw std::runtime_error("Missing effect channel");
            if (found->clock.flags != flags || found->clock.key != key ||
                std::abs(found->clock.time - time) > 1e-5f)
                throw std::runtime_error("Effect clock differs from retail");
            const auto &actual = effect.animationTargets[found->target].local;
            auto pivoted = actual;
            for (const auto &node : effect.transformNodes)
                if (node.source == effect.animationTargets[found->target].source) {
                    if (node.pivotEnabled)
                        pivoted = pivotedNodeTransform(actual, node.pivot);
                    break;
                }
            for (unsigned i = 0; i < 16; ++i) {
                const auto error = std::abs(actual.m[i] - expected.m[i]);
                maxError = std::max(maxError, error);
                if (!std::isfinite(error) || error > .001f)
                    throw std::runtime_error("Effect transform differs from retail, model=" +
                                             std::to_string(model));
                if (std::abs(pivoted.m[i] - expectedPivot.m[i]) > .001f)
                    throw std::runtime_error("Effect pivot differs from retail, model=" + std::to_string(model));
            }
            ++count;
        }
        if (argc >= 4 ? (models != 1 || lastModel != unsigned(std::stoul(argv[3])) ||
                        count != (argc == 5 ? unsigned(std::stoul(argv[4])) : 60u))
                      : (models != 10 || count < 400))
            throw std::runtime_error("Incomplete track FX comparisons");
        std::cout << "PASS " << count
                  << " retail FX transforms/clocks, " << models << " decoded models, stop/restart; maxError=" << maxError
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
