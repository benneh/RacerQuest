// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller_model.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace rq {
namespace {
uint32_t u32(const Bytes &bytes, size_t &at) {
    bytes.check(at, 4);
    uint32_t value;
    std::memcpy(&value, bytes.data.data() + at, 4);
    at += 4;
    return value;
}
float f32(const Bytes &bytes, size_t &at) {
    bytes.check(at, 4);
    float value;
    std::memcpy(&value, bytes.data.data() + at, 4);
    at += 4;
    return value;
}
void magic(const Bytes &bytes, const char expected[4], size_t &at) {
    bytes.check(0, 4);
    if (std::memcmp(bytes.data.data(), expected, 4))
        throw std::runtime_error("Invalid controller asset signature");
    at = 4;
}
Vec3 vec(const Bytes &bytes, size_t &at) { return {f32(bytes, at), f32(bytes, at), f32(bytes, at)}; }
float bounded(float value) { return std::clamp(value, 0.f, 1.f); }
} // namespace

ControllerModel readControllerModel(const Bytes &bytes) {
    size_t at = 0;
    magic(bytes, "RQCM", at);
    if (u32(bytes, at) != 2) throw std::runtime_error("Unsupported controller model version");
    const uint32_t vertexCount = u32(bytes, at), indexCount = u32(bytes, at), morphCount = u32(bytes, at);
    if (!vertexCount || vertexCount > 100000 || !indexCount || indexCount > 1000000 || morphCount != 9)
        throw std::runtime_error("Invalid controller model dimensions");
    const uint64_t required = uint64_t(at) + uint64_t(vertexCount) * 32 + uint64_t(indexCount) * 4 +
                              uint64_t(morphCount) * vertexCount * 24;
    if (required != bytes.data.size()) throw std::runtime_error("Truncated controller model");

    ControllerModel result;
    result.mesh.vertices.resize(vertexCount);
    result.mesh.indices.resize(indexCount);
    for (auto &vertex : result.mesh.vertices) {
        vertex.p = vec(bytes, at);
        vertex.u = f32(bytes, at); vertex.v = f32(bytes, at);
        vertex.normal = vec(bytes, at);
        result.mesh.center = result.mesh.center + vertex.p;
    }
    result.mesh.center = result.mesh.center * (1.f / vertexCount);
    for (const auto &vertex : result.mesh.vertices)
        result.mesh.radius = std::max(result.mesh.radius, length(vertex.p - result.mesh.center));
    for (auto &index : result.mesh.indices) {
        index = u32(bytes, at);
        if (index >= vertexCount) throw std::runtime_error("Controller model index out of range");
    }
    for (unsigned morph = 0; morph < morphCount; ++morph) {
        result.positions[morph].resize(vertexCount);
        result.normals[morph].resize(vertexCount);
        for (uint32_t vertex = 0; vertex < vertexCount; ++vertex) {
            result.positions[morph][vertex] = vec(bytes, at);
            result.normals[morph][vertex] = vec(bytes, at);
        }
    }
    return result;
}

Texture readControllerTexture(const Bytes &bytes) {
    size_t at = 0;
    magic(bytes, "RQCT", at);
    if (u32(bytes, at) != 1) throw std::runtime_error("Unsupported controller texture version");
    const uint32_t width = u32(bytes, at), height = u32(bytes, at);
    if (!width || !height || width > 4096 || height > 4096 ||
        uint64_t(at) + uint64_t(width) * height * 4 != bytes.data.size())
        throw std::runtime_error("Invalid controller texture dimensions");
    Texture result;
    result.width = int(width); result.height = int(height);
    result.clampS = result.clampT = true;
    result.rgba.assign(bytes.data.begin() + at, bytes.data.end());
    return result;
}

void animateControllerModel(const ControllerModel &model, const ControllerModelInput &input,
                            std::vector<Vertex> &result) {
    result = model.mesh.vertices;
    const std::array<float, 9> weights = {
        bounded(input.button1), bounded(input.button2), bounded(input.button3),
        bounded(input.joyX), bounded(-input.joyX), bounded(input.joyY), bounded(-input.joyY),
        bounded(input.trigger), bounded(input.grip)};
    for (size_t vertex = 0; vertex < result.size(); ++vertex) {
        const Vec3 basePosition = model.mesh.vertices[vertex].p;
        const Vec3 baseNormal = model.mesh.vertices[vertex].normal;
        for (unsigned morph = 0; morph < weights.size(); ++morph) if (weights[morph] > 0) {
            result[vertex].p = result[vertex].p +
                (model.positions[morph][vertex] - basePosition) * weights[morph];
            result[vertex].normal = result[vertex].normal +
                (model.normals[morph][vertex] - baseNormal) * weights[morph];
        }
        const float magnitude = length(result[vertex].normal);
        if (magnitude > .00001f) result[vertex].normal = result[vertex].normal * (1.f / magnitude);
    }
}

std::vector<Vertex> animateControllerModel(const ControllerModel &model, const ControllerModelInput &input) {
    std::vector<Vertex> result;
    animateControllerModel(model, input, result);
    return result;
}

} // namespace rq
