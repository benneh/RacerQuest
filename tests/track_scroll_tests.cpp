#include "racer_data.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("track_scroll_tests assets oracle");
        std::ifstream in(argv[2]);
        unsigned model, source, flags, lastModel = 0;
        int step, lastStep = -1, key, offset;
        double dt;
        float time;
        Track track;
        unsigned count = 0, channels = 0, targets = 0;
        while (in >> model >> step >> source >> dt >> time >> key >> flags >> offset) {
            if (model != lastModel) {
                const TrackEntry *entry = nullptr;
                for (const auto &e : trackCatalog)
                    if (e.model == model)
                        entry = &e;
                if (!entry)
                    throw std::runtime_error("Unknown test course");
                track = loadTrack(argv[1], entry->model, entry->spline);
                channels += track.textureAnimations.size();
                for (const auto &a : track.textureAnimations)
                    targets += a.meshes.size();
                lastModel = model;
                lastStep = -1;
            }
            if (step != lastStep) {
                updateTrackTextureAnimations(track, dt);
                lastStep = step;
            }
            auto found = std::find_if(track.textureAnimations.begin(), track.textureAnimations.end(),
                                      [&](const auto &a) { return a.source == source; });
            if (found == track.textureAnimations.end())
                throw std::runtime_error("Missing scroll channel");
            const auto &a = *found;
            const int actual =
                a.resolution
                    ? originalTextureScrollOffset(
                          originalAnimationScalar(a.times, a.values, a.clock.time, a.clock.key), a.resolution)
                    : (a.axis ? 321 : 123);
            if (!a.resolution && !a.meshes.empty())
                throw std::runtime_error("Null texture unexpectedly mapped");
            if (actual != offset || a.clock.key != key || a.clock.flags != flags ||
                std::abs(a.clock.time - time) > 1e-5)
                throw std::runtime_error("Scroll oracle mismatch model=" + std::to_string(model) +
                                         " step=" + std::to_string(step));
            for (auto mesh : a.meshes)
                if (std::abs(track.meshes.at(mesh).textureOffset[a.axis] + float(offset) / a.resolution) >
                    1e-6)
                    throw std::runtime_error("Material target offset mismatch");
            ++count;
        }
        if (!in.eof() || count != 576 || channels != 72 || !targets)
            throw std::runtime_error("Incomplete scroll coverage");
        std::cout << "PASS " << count << " original clock/scroll comparisons, " << channels
                  << " authored channels, " << targets << " mesh targets\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
