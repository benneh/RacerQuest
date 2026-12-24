// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dashboard.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 2)
            throw std::runtime_error("dashboard_tests <data directory> [image prefix]");
        auto pod = loadPodModel(argv[1], 2, true);
        auto display = anakinDashboardMesh();
        const auto &surface = pod.cockpit.meshes.at(12);
        for (const auto &vertex : display.vertices) {
            if (vertex.v != 0)
                continue; // Top edge attaches to the original cowling; lower insert is new geometry.
            Vec3 p = vrToGame(vertex.p);
            bool fitted = false;
            for (size_t i = 0; i < surface.indices.size(); i += 3) {
                Vec3 a = vrToGame(surface.vertices.at(surface.indices[i]).p);
                Vec3 b = vrToGame(surface.vertices.at(surface.indices[i + 1]).p);
                Vec3 c = vrToGame(surface.vertices.at(surface.indices[i + 2]).p);
                Vec3 n = normalize(cross(b - a, c - a));
                if (n.z < 0)
                    n = n * -1;
                float distance = dot(p - a, n);
                Vec3 q = p - n * distance, v0 = b - a, v1 = c - a, v2 = q - a;
                float d00 = dot(v0, v0), d01 = dot(v0, v1), d11 = dot(v1, v1), d20 = dot(v2, v0),
                      d21 = dot(v2, v1);
                float denominator = d00 * d11 - d01 * d01;
                if (std::abs(denominator) < 1e-10f)
                    continue;
                float u = (d11 * d20 - d01 * d21) / denominator, v = (d00 * d21 - d01 * d20) / denominator;
                fitted |= distance > .0038f && distance < .0042f && u >= -.0001f && v >= -.0001f &&
                          u + v <= 1.0001f;
            }
            if (!fitted)
                throw std::runtime_error("Instrument top anchor is not fitted to original cockpit surface");
        }
        for (int mode = 0; mode < 13; ++mode) {
            DashboardState s;
            s.maximumSpeed = 490;
            s.speed = mode ? 426 : 0;
            s.heat = mode == 4 ? .95f : .62f;
            s.boostStage = mode == 1 ? 1 : mode == 2 ? 2 : 0;
            s.charge = .5f;
            s.boosting = mode == 3;
            s.fire = mode == 4;
            s.repairing = mode == 5;
            s.recovering = mode == 6;
            s.timed = mode >= 7;
            s.gridIntroduction = mode == 12;
            s.countdown = mode == 7;
            s.startTime = mode == 7 ? 2.3f : mode == 8 ? .5f : 1;
            s.finished = mode == 10;
            s.lap = 3;
            s.position = mode == 11 ? 12 : 0;
            s.racers = mode == 11 ? 12 : 0;
            s.raceTime = 183.456f;
            s.lapTime = 59.123f;
            s.damage = {.05f, .2f, .35f, .1f, .6f, .85f};
            if (s.gridIntroduction) {
                s.speed = s.heat = s.raceTime = s.lapTime = 0;
                s.damage = {};
                s.lap = 1;
                s.position = s.racers = 12;
                s.countdown = true;
            }
            auto texture = renderDashboard(s);
            if (texture.rgba.size() != size_t(texture.width * texture.height * 4))
                throw std::runtime_error("Invalid texture");
            if (argc > 2) {
                std::ofstream out(std::string(argv[2]) + std::to_string(mode) + ".ppm", std::ios::binary);
                out << "P6\n" << texture.width << ' ' << texture.height << "\n255\n";
                for (size_t i = 0; i < texture.rgba.size(); i += 4)
                    out.write(reinterpret_cast<const char *>(texture.rgba.data() + i), 3);
                if (!out)
                    throw std::runtime_error("Dashboard image write failed");
            }
        }
        DashboardState malformed;
        malformed.speed = NAN;
        malformed.maximumSpeed = INFINITY;
        malformed.heat = -INFINITY;
        malformed.charge = NAN;
        malformed.damage.fill(NAN);
        malformed.timed = malformed.countdown = true;
        malformed.startTime = malformed.raceTime = malformed.lapTime = NAN;
        renderDashboard(malformed);
        if (formatRaceTime(62.125f) != "01:02.125" || formatRaceTime(-1) != "00:00.000" ||
            formatRaceTime(INFINITY) != "00:00.000")
            throw std::runtime_error("Race time formatting failed");
        auto sameRegion=[](const Texture &a,const Texture &b,int x,int y,int w,int h) {
            for(int row=y;row<y+h;++row)
                for(int col=x;col<x+w;++col)
                    for(int channel=0;channel<4;++channel)
                        if(a.rgba[(row*a.width+col)*4+channel]!=
                           b.rgba[(row*b.width+col)*4+channel])return false;
            return true;
        };
        DashboardState race;
        race.timed=true;race.lap=2;race.position=7;race.racers=12;
        race.raceTime=121.325f;race.lapTime=42.875f;
        race.startTime=5;race.speed=400;race.maximumSpeed=490;race.heat=.94f;
        race.damage={.8f,.2f,.1f,.7f,.2f,.1f};
        const auto normalRace=renderDashboard(race);
        std::array<Texture,3> alerts;
        for(unsigned alert=0;alert<3;++alert) {
            auto timed=race;
            timed.fire=true;
            timed.repairing=alert==1;
            timed.recovering=alert==2;
            auto practice=timed;practice.timed=false;
            alerts[alert]=renderDashboard(timed);
            const auto practiceImage=renderDashboard(practice);
            if(sameRegion(normalRace,alerts[alert],550,170,436,35) ||
               !sameRegion(practiceImage,alerts[alert],550,170,436,35) ||
               !sameRegion(normalRace,alerts[alert],0,435,1024,77))
                throw std::runtime_error("Timed engine alert missing, mode-dependent, or overwrites race timing");
            if(argc>2) {
                std::ofstream out(std::string(argv[2])+"race-alert-"+std::to_string(alert)+".ppm",std::ios::binary);
                out<<"P6\n"<<alerts[alert].width<<' '<<alerts[alert].height<<"\n255\n";
                for(size_t i=0;i<alerts[alert].rgba.size();i+=4)
                    out.write(reinterpret_cast<const char*>(alerts[alert].rgba.data()+i),3);
                if(!out)throw std::runtime_error("Race alert image write failed");
            }
        }
        if(sameRegion(alerts[0],alerts[1],550,170,436,35) ||
           sameRegion(alerts[1],alerts[2],550,170,436,35))
            throw std::runtime_error("Fire, active repair and recovery alerts are indistinguishable");
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 100; ++i) {
            DashboardState s;
            s.speed = float(i);
            s.heat = i * .01f;
            renderDashboard(s);
        }
        double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 100;
        std::cout << "PASS: instrument top anchors fit original cockpit triangles; timed fire/repair/recovery alerts preserve clocks; thirteen display states and "
                     "nonfinite "
                     "input rendered. Mean CPU raster time="
                  << ms << " ms (not VR frame timing)\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
