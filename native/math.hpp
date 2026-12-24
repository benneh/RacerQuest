#pragma once
#include <algorithm>
#include <cmath>
namespace rq {
struct Vec3 {
    float x = 0, y = 0, z = 0;
};
inline Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) {
    return std::sqrt(dot(a, a));
}
inline Vec3 normalize(Vec3 a) {
    float n = length(a);
    return n > 1e-6f ? a * (1 / n) : Vec3{};
}
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static Mat4 translation(Vec3 v) {
        Mat4 r;
        r.m[12] = v.x;
        r.m[13] = v.y;
        r.m[14] = v.z;
        return r;
    }
    static Mat4 yaw(float a) {
        Mat4 r;
        r.m[0] = r.m[10] = std::cos(a);
        r.m[2] = -std::sin(a);
        r.m[8] = std::sin(a);
        return r;
    }
    Vec3 point(Vec3 v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12], m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13],
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]};
    }
};
inline Mat4 operator*(const Mat4 &a, const Mat4 &b) {
    Mat4 r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            r.m[c * 4 + row] = 0;
            for (int k = 0; k < 4; k++)
                r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
        }
    return r;
}
inline Mat4 inverseRigid(const Mat4 &a) {
    Mat4 r;
    for (int c = 0; c < 3; c++)
        for (int row = 0; row < 3; row++)
            r.m[c * 4 + row] = a.m[row * 4 + c];
    Vec3 t = r.point({-a.m[12], -a.m[13], -a.m[14]});
    r.m[12] = t.x;
    r.m[13] = t.y;
    r.m[14] = t.z;
    return r;
}
// Inverse for authored scene nodes, which may include nonuniform scale.
inline Mat4 inverseAffine(const Mat4 &a) {
    const Vec3 x{a.m[0], a.m[1], a.m[2]}, y{a.m[4], a.m[5], a.m[6]}, z{a.m[8], a.m[9], a.m[10]};
    const Vec3 rows[] = {cross(y, z), cross(z, x), cross(x, y)};
    const float det = dot(x, rows[0]);
    Mat4 r;
    for (int row = 0; row < 3; ++row) {
        r.m[row] = rows[row].x / det;
        r.m[4 + row] = rows[row].y / det;
        r.m[8 + row] = rows[row].z / det;
    }
    const Vec3 t = r.point({-a.m[12], -a.m[13], -a.m[14]});
    r.m[12] = t.x;
    r.m[13] = t.y;
    r.m[14] = t.z;
    return r;
}
// Normals use the inverse transpose; translation never affects lighting.
inline Vec3 transformNormal(const Mat4 &a, Vec3 normal) {
    const auto inverse = inverseAffine(a);
    return normalize({dot({inverse.m[0], inverse.m[1], inverse.m[2]}, normal),
                      dot({inverse.m[4], inverse.m[5], inverse.m[6]}, normal),
                      dot({inverse.m[8], inverse.m[9], inverse.m[10]}, normal)});
}
inline Vec3 gameToVR(Vec3 p) {
    return {p.x * 0.01f, p.z * 0.01f, -p.y * 0.01f};
}
inline Vec3 vrToGame(Vec3 p) {
    return {p.x * 100.f, -p.z * 100.f, p.y * 100.f};
}
inline Vec3 gameDirectionToVR(Vec3 p) {
    return {p.x, p.z, -p.y};
}
inline Vec3 vrDirectionToGame(Vec3 p) {
    return {p.x, -p.z, p.y};
}
inline Mat4 gameTransformToVR(const Mat4 &game) {
    const Vec3 columns[] = {gameDirectionToVR({game.m[0], game.m[1], game.m[2]}),
                            gameDirectionToVR({game.m[8], game.m[9], game.m[10]}),
                            gameDirectionToVR({-game.m[4], -game.m[5], -game.m[6]}),
                            gameToVR({game.m[12], game.m[13], game.m[14]})};
    Mat4 result;
    for (unsigned c = 0; c < 4; ++c) {
        result.m[c * 4] = columns[c].x;
        result.m[c * 4 + 1] = columns[c].y;
        result.m[c * 4 + 2] = columns[c].z;
    }
    return result;
}
inline Mat4 vrTransformToGame(const Mat4 &vr) {
    const Vec3 columns[] = {
        vrDirectionToGame({vr.m[0], vr.m[1], vr.m[2]}), vrDirectionToGame({-vr.m[8], -vr.m[9], -vr.m[10]}),
        vrDirectionToGame({vr.m[4], vr.m[5], vr.m[6]}), vrToGame({vr.m[12], vr.m[13], vr.m[14]})};
    Mat4 result;
    for (unsigned c = 0; c < 4; ++c) {
        result.m[c * 4] = columns[c].x;
        result.m[c * 4 + 1] = columns[c].y;
        result.m[c * 4 + 2] = columns[c].z;
    }
    return result;
}
} // namespace rq
