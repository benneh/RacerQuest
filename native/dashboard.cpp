// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dashboard.hpp"
#include "block_font.hpp"
#include <cstdio>
namespace rq {
namespace {
using Color = std::array<uint8_t, 4>;
constexpr Color dark{7, 13, 17, 255}, bezel{55, 70, 75, 255}, dim{27, 46, 51, 255}, white{222, 242, 237, 255},
    cyan{66, 222, 239, 255}, green{95, 237, 146, 255}, amber{255, 192, 62, 255}, red{255, 77, 43, 255};
float fraction(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 0;
}
struct Canvas {
    Texture image;
    Canvas() {
        image.width = 1024;
        image.height = 512;
        image.rgba.resize(1024 * 512 * 4);
    }
    void rect(int x, int y, int w, int h, Color color) {
        for (int row = std::max(y, 0); row < std::min(y + h, image.height); ++row)
            for (int col = std::max(x, 0); col < std::min(x + w, image.width); ++col)
                std::copy(color.begin(), color.end(), image.rgba.begin() + (row * image.width + col) * 4);
    }
    void text(const std::string &s, int x, int y, int scale, Color color) {
        for (char ch : s) {
            auto rows = blockGlyph(ch);
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if (rows[row] & (16 >> col))
                        rect(x + col * scale, y + row * scale, scale, scale, color);
            x += 6 * scale;
        }
    }
    void arc(float value, Color color, int thickness) {
        struct Pixel {
            int x, y;
            float fraction, radius;
        };
        static const auto pixels = [] {
            std::vector<Pixel> out;
            constexpr float pi = 3.14159265359f;
            for (int y = 78; y <= 258; ++y)
                for (int x = 58; x < 448; ++x) {
                    float dx = float(x - 252), dy = float(y - 258), r = std::sqrt(dx * dx + dy * dy);
                    if (r >= 152 && r <= 172)
                        out.push_back({x, y, (std::atan2(dy, dx) + pi) / pi, r});
                }
            return out;
        }();
        for (const auto &p : pixels)
            if (p.radius >= 172 - thickness && p.fraction <= value)
                rect(p.x, p.y, 1, 1, color);
    }
    void bar(int x, int y, int w, int h, float value, Color color, int cells = 20) {
        for (int i = 0; i < cells; ++i) {
            int left = x + i * w / cells, right = x + (i + 1) * w / cells;
            rect(left, y, right - left - 3, h, (i + .5f) / cells <= fraction(value) ? color : dim);
        }
    }
};
} // namespace
std::string formatRaceTime(float seconds) {
    int ms = std::isfinite(seconds) ? int(std::clamp(seconds, 0.f, 3599.999f) * 1000) : 0;
    char text[16];
    std::snprintf(text, sizeof(text), "%02d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    return text;
}
Texture renderDashboard(const DashboardState &s) {
    Canvas c;
    c.rect(0, 0, 1024, 512, bezel);
    c.rect(6, 6, 1012, 500, dark);
    c.rect(507, 26, 2, 386, bezel);
    c.rect(24, 430, 976, 2, bezel);
    c.text(s.gridIntroduction ? "STARTING GRID" : s.countdown ? "GET READY" : "SPEED", 36, 28, 4, white);
    float maximum = std::isfinite(s.maximumSpeed) && s.maximumSpeed > 0 ? s.maximumSpeed : 1;
    float speed = std::isfinite(s.speed) ? std::clamp(std::abs(s.speed), 0.f, 9999.f) : 0;
    c.arc(1, dim, 15);
    c.arc(fraction(speed / (maximum * 1.6f)), s.boosting ? amber : cyan, 15);
    auto number = std::to_string(int(speed));
    if (s.gridIntroduction)
        number = "READY";
    else if (s.countdown)
        number = std::to_string(
            int(std::clamp(std::ceil(std::isfinite(s.startTime) ? s.startTime : 3.f), 1.f, 3.f)));
    else if (s.finished)
        number = "FINISH";
    else if (s.timed && s.startTime < 1)
        number = "GO";
    int numberScale = s.finished || s.gridIntroduction ? 8 : 12;
    c.text(number, 252 - int(number.size()) * 3 * numberScale, 154, numberScale,
           s.countdown                  ? amber
           : s.timed && s.startTime < 1 ? green
                                        : white);
    c.text("BOOST", 36, 295, 4, white);
    float charge = s.boostStage == 2 || s.boosting ? 1 : s.boostStage == 1 ? fraction(s.charge) : 0;
    c.bar(36, 341, 432, 24, charge, s.boosting ? amber : s.boostStage == 2 ? green : cyan);
    c.text(s.gridIntroduction  ? "A: SKIP INTRO"
           : s.countdown      ? (s.throttles ? "A NEAR GO" : "RT + A NEAR GO")
           : s.recovering      ? "RECOVERING"
           : s.boosting        ? "ACTIVE"
           : s.boostStage == 2 ? "READY - A"
           : s.boostStage == 1 ? "CHARGING"
           : s.canCharge       ? (s.throttles ? "RT: CHARGE" : "R GRIP: CHARGE")
                               : "BUILD SPEED",
           36, 384, 3, s.boostStage == 2 ? green : white);
    float heat = fraction(s.heat);
    Color heatColor = heat >= .9f ? red : heat >= .7f ? amber : cyan;
    c.text("HEAT", 550, 28, 4, white);
    c.text(std::to_string(int(heat * 100)) + "%", 822, 28, 4, heatColor);
    c.bar(550, 88, 436, 38, heat, heatColor);
    // Race timing occupies the lower strip. Keep engine alerts on the engine
    // face itself so a timed race cannot hide fire/repair status behind clocks.
    const char *engineCaption=s.recovering?"RESETTING":s.repairing?"REPAIRING":s.fire?"FIRE":"ENGINES";
    const Color engineColour=s.recovering?amber:s.repairing?cyan:s.fire?red:white;
    c.text(engineCaption, 550, 170, 5, engineColour);
    for (int i = 0; i < 6; ++i) {
        float health = 1 - fraction(s.damage[i]);
        Color color = health <= .25f ? red : health <= .6f ? amber : green;
        int x = 550 + i * 73;
        for (int level = 0; level < 10; ++level)
            c.rect(x, 333 - level * 11, 53, 8, (level + .5f) / 10 <= health ? color : dim);
        c.text(std::to_string(i + 1), x + 18, 363, 3, white);
    }
    // Keep warnings on one physical face: a sentence across the center ridge
    // bends sharply and becomes difficult to read from the seated view.
    if (s.timed) {
        const int lapCount=std::clamp(s.lapCount,1,5);
        c.text("LAP " + std::to_string(std::clamp(s.lap, 1, lapCount)) + "/" + std::to_string(lapCount), 36, 440, 3, white);
        if (s.racers > 0)
            c.text("POS " + (s.position > 0 ? std::to_string(s.position) : "-") + "/" +
                       std::to_string(s.racers),
                   270, 440, 3, cyan);
        c.text(formatRaceTime(s.lapTime), 36, 470, 4, cyan);
        c.text(s.finished ? "FINAL TIME" : "TOTAL TIME", 550, 440, 3, white);
        c.text(formatRaceTime(s.raceTime), 550, 470, 4, s.finished ? green : cyan);
    } else {
        c.text(s.recovering        ? "WAIT"
               : s.boosting        ? "BOOST ON"
               : s.boostStage == 2 ? "PRESS A"
                                   : s.throttles      ? "RT"
                                   : "R GRIP",
               36, 459, 5,
               s.boostStage == 2 ? green
               : s.boosting      ? amber
                                 : white);
        c.text(s.recovering  ? "AUTO RESET"
               : s.fire      ? "FIRE: X"
               : s.repairing ? "REPAIR"
                             : "HOLD X: FIX",
               550, 459, 5, s.fire ? red : white);
    }
    return std::move(c.image);
}
} // namespace rq
