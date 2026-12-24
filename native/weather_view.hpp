// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "weather.hpp"
#include "racer_data.hpp"
namespace rq {
struct WeatherLens {float horizontal=4.f/3,vertical=1;};
WeatherView weatherView(const Mat4 &camera,float sceneScale);
WeatherProjection projectWeather(Vec3,const WeatherView &,WeatherLens);
Track weatherAsset(const Texture &);
// Shared head-oriented world quads,drawn through both eye projections. GPU depth
// testing handles occlusion;the live path never reads eye depth back to the CPU.
std::vector<Vertex> weatherVertices(const WeatherPool &,const WeatherView &,WeatherLens);
}
