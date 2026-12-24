// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <vector>
namespace rq {
using MenuRect = std::array<int, 4>;
using MenuRects = std::vector<MenuRect>;

// Use the published hit boxes, including translated labels and tower offsets.
// The two axes are in panel pixels, with +y down. Allow staggered neighbours
// (e.g. Back and OK) but don't move sideways within a mostly vertical column.
inline int menuNeighbour(const MenuRects &rects, int current, int dx, int dy) {
    if (current < 0 || size_t(current) >= rects.size() || (dx == 0) == (dy == 0)) return -1;
    const auto &from = rects[current];
    const int axis = dx ? 0 : 1, across = 1 - axis;
    auto center = [](const MenuRect &r, int axis) { return (r[axis] + r[axis+2]) * .5f; };
    int best = -1;
    float bestScore = 0;
    for (size_t i = 0; i < rects.size(); ++i) {
        const auto &r = rects[i];
        if (r[2] <= r[0] || r[3] <= r[1]) continue;
        const float forward = (dx + dy) * (center(r, axis) - center(from, axis));
        const float offset = std::abs(center(r, across) - center(from, across));
        if (forward <= 0 || forward < offset * .28f) continue;
        const float gap = float(std::max({0, from[across] - r[across+2], r[across] - from[across+2]}));
        const float score = forward + offset + 3.f * gap;
        if (best < 0 || score < bestScore) {
            bestScore = score;
            best = int(i);
        }
    }
    return best;
}
// The roster is a scrollable column between the side buttons and scrollbar.
// Its last entry leads down to OK, even if Back has a wider hit box.
// Return an action, since the next roster entry may be just outside the view.
inline int profileNeighbour(const MenuRects &rects, const std::vector<int> &actions,
                            int count, int selected, int dx, int dy) {
    const auto current = std::find(actions.begin(), actions.end(), selected);
    if (current == actions.end() || actions.size() != rects.size()) return -1;
    if (count >= 0) {
        const int back = count+2, ok = count+3;
        if (selected == back && dx > 0) return ok;
        if (selected == ok && dx < 0) return back;
        if (selected < count) {
            if (dy) return selected+dy == count ? ok : selected+dy;
            if (dx > 0 && std::find(actions.begin(),actions.end(),count+4)==actions.end()) return ok;
        }
        if (selected == ok && dy < 0) {
            int bottom = -1;
            for (int id : actions) if (id < count) bottom = std::max(bottom,id);
            if (bottom >= 0) return bottom;
        }
    }
    const int next = menuNeighbour(rects, int(current-actions.begin()), dx, dy);
    return next < 0 ? -1 : actions[next];
}
inline Vec3 menuRectCenter(const MenuRect &r) {
    return {((r[0]+r[2])*.5f-640.f)*1.7f/1280.f, (480.f-(r[1]+r[3])*.5f)*1.7f/1280.f, 0};
}
inline int frontendHubPointerOption(Vec3 hit,const MenuRects &rects) {
    const float x=(hit.x/1.7f+.5f)*1280,y=(.5f-hit.y/1.275f)*960;
    for(unsigned i=0;i<rects.size();++i) {
        const auto &r=rects[i];if(x>=r[0]&&x<r[2]&&y>=r[1]&&y<r[3])return int(i);
    }
    return -1;
}
inline const MenuRects &upgradeRects() {
    static const MenuRects rects = [] {
        MenuRects result;
        for (int i = 0; i < 8; ++i) {
            const int x = 210 + 40*(i%2), y = 20 + 35*(i/2);
            result.push_back({4*x, 4*(y-4), 4*(x+39), 4*(y+(i==7 ? 55 : 30))});
        }
        result.push_back({48,852,620,912});
        result.push_back({760,852,1208,912});
        return result;
    }();
    return rects;
}
inline int upgradePointerOption(Vec3 hit) {
    return frontendHubPointerOption(hit, upgradeRects());
}
inline bool menuPointerHit(const Mat4 &panel, const Mat4 &aim, Vec3 &hit,float halfHeight=.85f) {
    for (const auto *m : {&panel, &aim})
        for (float value : m->m)
            if (!std::isfinite(value)) return false;
    // Tower menus use a uniformly scaled pose; invert its scale as well so
    // the existing texture-space hit regions and pointer markers still agree.
    const Mat4 relative = inverseAffine(panel) * aim;
    const Vec3 origin = relative.point({}), direction = relative.point({0, 0, -1}) - origin;
    if (origin.z <= .02f || direction.z >= -.02f) return false;
    const float distance = -origin.z / direction.z;
    if (distance > 5.f) return false;
    hit = origin + direction * distance;
    return std::abs(hit.x) <= .85f && std::abs(hit.y) <= halfHeight;
}
inline int menuPointerRow(Vec3 hit, const std::vector<int> &regions) {
    // Same 32px inset as the Android text layout; whitespace outside rows is inert.
    const float x = (hit.x / 1.7f + .5f) * 1024;
    const float y = (.5f - hit.y / 1.7f) * 1024;
    if (x < 24 || x > 1000) return -1;
    for (size_t i = 0; i + 1 < regions.size(); i += 2)
        if (y >= regions[i] && y < regions[i + 1]) return int(i / 2);
    return -1;
}
inline int stableMenuPointerRow(Vec3 hit,const std::vector<int> &regions,int previous,int margin=8) {
    const int row=menuPointerRow(hit,regions);
    if(std::abs(hit.x) > 1.7f * (488.f / 1024.f) || previous<0||size_t(previous*2+1)>=regions.size()||row==previous)return row;
    // Keep the current row through a narrow boundary band. Touch-controller
    // pose noise can otherwise alternate between adjacent, contiguous rows.
    const float y=(.5f-hit.y/1.7f)*1024;
    if(y>=regions[previous*2]-margin&&y<regions[previous*2+1]+margin)return previous;
    return row;
}
} // namespace rq
