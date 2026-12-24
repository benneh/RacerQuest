// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_cables.hpp"
#include "physics.hpp"
namespace rq {
namespace {
Vec3 originalNormalize(Vec3 v) {
    const float n = length(v);
    return n >= .0001f ? Vec3{v.x / n, v.y / n, v.z / n} : v;
}
const std::array<float, 64> &sines() {
    static const auto table = [] {
        std::array<float, 64> values{};
        for (unsigned i = 0; i < values.size(); ++i)
            values[i] = float(std::sin(double(i * 5.625f) * 3.14159265358979323846 * .005555555555555556));
        return values;
    }();
    return table;
}
} // namespace
void deformOriginalPodCable(PodCableGeometry &mesh, const PodCableTemplate &data, float bend, float distance,
                            float maximumDistance) {
    // x87 keeps the falloff and amplitude at extended width until integer conversion.
    const double ratio = double(distance) / maximumDistance;
    const double falloff = distance < maximumDistance ? 1.0 - ratio * ratio : 0;
    if (falloff < double(.1f)) {
        std::copy(data.positions.begin(), data.positions.end(), mesh.positions.begin());
        return;
    }
    mesh.vertexCount = 27;
    mesh.faceCount = 48;
    for (unsigned ring = 0; ring < 9; ++ring) {
        for (unsigned c = 0; c < 3; ++c) {
            const unsigned source = (ring == 8 ? 3 : 0) + c;
            mesh.positions[ring * 3 + c] = data.positions[source];
            mesh.colors[ring * 3 + c] = data.colors[source];
        }
        if (ring == 0 || ring == 8)
            continue;
        double u = ring * .125;
        if (u > .1 && u < .4)
            u = (u - .25) * .75 + .25;
        else if (u > .6 && u < .99)
            u = (u - .75) * .75 + .75;
        const int y = int(u * -100.0), index = int(u * 64.0 + .5);
        const int z = int(falloff * bend * sines()[index] * -100.0);
        for (unsigned c = 0; c < 3; ++c) {
            mesh.positions[ring * 3 + c].y = float(y);
            mesh.positions[ring * 3 + c].z += float(z);
        }
    }
    for (unsigned segment = 0; segment < 8; ++segment) {
        const unsigned i = segment * 3 + 1;
        const std::array<uint32_t, 3> faces[] = {{i - 1, i + 1, i + 4}, {i + 4, i + 2, i - 1},
                                                 {i + 2, i + 3, i},     {i, i - 1, i + 2},
                                                 {i + 1, i, i + 3},     {i + 3, i + 4, i + 1}};
        for (unsigned f = 0; f < 6; ++f) {
            const auto face = faces[f];
            mesh.faces[segment * 6 + f] = face;
            const Vec3 a = originalNormalize(mesh.positions[face[1]] - mesh.positions[face[0]]);
            const Vec3 b = originalNormalize(mesh.positions[face[2]] - mesh.positions[face[0]]);
            Vec3 n = originalNormalize(cross(a, b));
            if (std::abs(n.x) < .000001f)
                n.x = 0;
            if (std::abs(n.y) < .000001f)
                n.y = 0;
            if (std::abs(n.z) < .000001f)
                n.z = 0;
            mesh.normals[segment * 6 + f] = n;
        }
    }
}
Mesh podCableRenderMesh(const PodCableGeometry &geometry) {
    if (geometry.vertexCount > geometry.positions.size() || geometry.faceCount > geometry.faces.size())
        throw std::runtime_error("Invalid cable geometry count");
    Mesh mesh;
    for (unsigned i = 0; i < geometry.vertexCount; ++i) {
        Vertex v;
        v.p = gameToVR(geometry.positions[i]);
        if (!std::isfinite(length(v.p)))
            throw std::runtime_error("Invalid cable vertex");
        for (unsigned c = 0; c < 4; ++c) {
            const auto value = geometry.colors[i][c];
            if (!std::isfinite(value))
                throw std::runtime_error("Invalid cable color");
            v.color[c] = uint8_t(std::clamp(value, 0.f, 255.f));
        }
        mesh.vertices.push_back(v);
        mesh.center = mesh.center + v.p;
    }
    if (!mesh.vertices.empty())
        mesh.center = mesh.center * (1.f / mesh.vertices.size());
    for (const auto &v : mesh.vertices)
        mesh.radius = std::max(mesh.radius, length(v.p - mesh.center));
    for (unsigned i = 0; i < geometry.faceCount; ++i)
        for (auto index : geometry.faces[i]) {
            if (index >= geometry.vertexCount)
                throw std::runtime_error("Invalid cable face");
            mesh.indices.push_back(index);
        }
    return mesh;
}
std::array<bool, 2> PlayerPodCables::update(float turnRate) {
    std::array<bool, 2> changed{};
    if (!enabled || !std::isfinite(turnRate))
        return changed;
    for (unsigned cable = 0; cable < 2; ++cable) {
        const float t = turnRate * (cable ? .03f : -.03f);
        const float bend = t > 1 ? std::min(t * .3f, 1.f) : .3f;
        if (bend == lastBend[cable])
            continue;
        deformOriginalPodCable(geometry[cable], data, bend, 0, 50);
        auto &mesh = meshes[cable];
        if (mesh.vertices.empty())
            mesh = podCableRenderMesh(geometry[cable]);
        for (unsigned i = 0; i < geometry[cable].vertexCount; ++i)
            mesh.vertices[i].p = gameToVR(transforms[cable].point(geometry[cable].positions[i]));
        // Player cables bypass scene-distance culling, so bounds are not used by
        // the live draw. Retain correct bounds for previews and asset inspection.
        mesh.center = {};
        for (const auto &v : mesh.vertices)
            mesh.center = mesh.center + v.p;
        mesh.center = mesh.center * (1.f / mesh.vertices.size());
        mesh.radius = 0;
        for (const auto &v : mesh.vertices)
            mesh.radius = std::max(mesh.radius, length(v.p - mesh.center));
        lastBend[cable] = bend;
        changed[cable] = true;
    }
    return changed;
}
std::array<bool, 4> PlayerPodCables::update(float turnRate, const std::array<Mat4, 5> &parts) {
    std::array<bool, 4> changed{};
    if (!enabled || !std::isfinite(turnRate))
        return changed;
    for (unsigned cable = 0; cable < 4; ++cable) {
        if (meshes[cable].vertices.empty())
            continue;
        const auto transform =
            originalPodCableTransform(anchors, parts[2], parts[cable < 2 ? cable : cable + 1],
                                      cable % 2 ? -1.f : 1.f, cable < 2 ? 1.f : -1.f);
        if (std::equal(std::begin(transform.m), std::end(transform.m), std::begin(transforms[cable].m)))
            continue;
        transforms[cable] = transform;
        if (cable < 2) {
            lastBend[cable] = -1;
        } else {
            auto &mesh = meshes[cable];
            mesh.center = {};
            for (unsigned v = 0; v < mesh.vertices.size(); ++v) {
                mesh.vertices[v].p = gameToVR(transform.point(secondaryVertices[cable - 2][v]));
                mesh.center = mesh.center + mesh.vertices[v].p;
            }
            mesh.center = mesh.center * (1.f / mesh.vertices.size());
            mesh.radius = 0;
            for (const auto &v : mesh.vertices)
                mesh.radius = std::max(mesh.radius, length(v.p - mesh.center));
            changed[cable] = true;
        }
    }
    const auto primary = update(turnRate);
    changed[0] = primary[0];
    changed[1] = primary[1];
    return changed;
}
PlayerPodCables preparePlayerPodCables(const std::string &executable, unsigned pilot, const PodModel &pod) {
    const auto anchors = readPodCableAttachments(executable, pilot);
    const auto offsets = readPodAssemblyOffsets(executable, pilot);
    PlayerPodCables result;
    if (pilot == 14)
        return result; // Neva Kee's engines are attached to the body.
    result.data = readPodCableTemplate(executable);
    result.anchors = anchors;
    for (unsigned cable = 0; cable < 4; ++cable) {
        const auto &part = pod.cables[cable];
        if (part.meshes.empty()) {
            if (cable < 2 || pilot == 19)
                throw std::runtime_error("Missing player cable");
            continue;
        }
        result.transforms[cable] = originalPodCableTransform(
            anchors, Mat4::translation(offsets[2]), Mat4::translation(offsets[cable < 2 ? cable : cable + 1]),
            cable % 2 ? -1.f : 1.f, cable < 2 ? 1.f : -1.f);
        if (cable >= 2) {
            if (part.meshes.size() != 1 || part.meshes[0].texture != -1)
                throw std::runtime_error("Unsupported secondary cable material");
            auto &mesh = result.meshes[cable];
            mesh = part.meshes[0];
            for (auto &v : mesh.vertices) {
                const auto original = vrToGame(v.p);
                result.secondaryVertices[cable - 2].push_back(original);
                v.p = gameToVR(result.transforms[cable].point(original));
            }
        }
    }
    result.enabled = true;
    result.update(0);
    return result;
}
} // namespace rq
