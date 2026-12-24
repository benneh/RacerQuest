#include "mirror_track.hpp"
#include "race_field.hpp"
#include <iostream>
using namespace rq;
static void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
static bool near(Vec3 a, Vec3 b, float tolerance = .002f) {
    return length(a - b) < tolerance;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("mirror_track_tests assets executable");
        unsigned hits = 0, rays = 0, poses = 0;
        for (const auto pair : {std::pair<unsigned, unsigned>{115, 74}, {128, 6}, {133, 24}}) {
            auto normal = loadTrack(argv[1], pair.first, pair.second);
            auto mirror = normal;
            mirrorTrack(mirror);
            for (size_t i = 0; i < normal.meshes.size(); ++i) {
                const auto &a = normal.meshes[i], &b = mirror.meshes[i];
                check(a.texture == b.texture && a.visibleFaces == b.visibleFaces, "Material changed");
                for (size_t v = 0; v < a.vertices.size(); ++v) {
                    check(near(reflectTrack(a.vertices[v].p), b.vertices[v].p), "Vertex not reflected");
                    check(a.vertices[v].u == b.vertices[v].u && a.vertices[v].v == b.vertices[v].v,
                          "UV changed");
                }
                for (size_t n = 0; n + 2 < a.indices.size(); n += 3)
                    check(a.indices[n] == b.indices[n] && a.indices[n + 1] == b.indices[n + 2] &&
                              a.indices[n + 2] == b.indices[n + 1],
                          "Winding not reversed");
            }
            const auto course = readCourseRaceInfo(argv[2], pair.first, pair.second);
            const unsigned mask = originalCourseCollisionMask(course.track);
            CollisionWorld originalWorld(normal.collision, mask), mirroredWorld(mirror.collision, mask);
            for (const auto &point : normal.route.points) {
                Vec3 origin = point.position + Vec3{0, 0, 20};
                const auto a = originalWorld.raycastGame(origin, {0, 0, -1}, 1000);
                const auto b = mirroredWorld.raycastGame(reflectTrack(origin), {0, 0, -1}, 1000);
                ++rays;
                hits += a.hit;
                check(a.hit == b.hit, "Mirrored ray hit changed");
                if (a.hit)
                    check(near(reflectTrack(a.point), b.point) && near(reflectTrack(a.normal), b.normal) &&
                              a.surfaceFlags == b.surfaceFlags,
                          "Mirrored collision position/normal/flags changed");
            }
            auto cursor = initRoute(normal.route);
            for (int n = 0; n < 32; ++n) {
                auto other = cursor;
                auto a = evaluateRoutePose(normal.route, cursor, 0),
                     b = evaluateRoutePose(mirror.route, other, 0);
                check(near(reflectTrack(a.position), b.position) &&
                          near(reflectTrack(a.forward), b.forward) && near(reflectTrack(a.up), b.up) &&
                          near(reflectTrack(a.right) * -1, b.right),
                      "Mirrored racing line frame incorrect");
                ++poses;
                stepRoute(normal.route, cursor, true);
            }
            auto route = std::make_shared<TrackRoute>(mirror.route, mirroredWorld);
            RaceField field(argv[2], route, course);
            check(field.reset(TrackQueries(mirroredWorld)), "Mirrored grid placement failed");
            for (int tick = 0; tick < 600; ++tick)
                check(field.step(TrackQueries(mirroredWorld), {}, 1. / 120), "Mirrored field startup failed");
            mirrorTrack(mirror);
            for (size_t i = 0; i < normal.collision.size(); ++i) {
                const auto &a = normal.collision[i], &b = mirror.collision[i];
                check(near(a.a, b.a) && near(a.b, b.b) && near(a.c, b.c),
                      "Double reflection changed collision");
                for (int v = 0; v < 3; ++v)
                    check(near(a.gameVertices[v], b.gameVertices[v]),
                          "Double reflection lost physics precision");
            }
        }
        check(hits > 20, "Insufficient ground coverage");
        std::cout << "PASS three mirrored courses: render winding/UVs, " << rays << " rays (" << hits
                  << " hits), " << poses << " route frames, 12-pod grids/startup, round trip\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
