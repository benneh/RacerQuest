// SPDX-License-Identifier: AGPL-3.0-or-later
// Binary layout references: louriccia/blender-swe1r (GPL-3.0-or-later),
// OpenSWE1R/swe1r-tools (GPL-2.0-or-later). See THIRD_PARTY.md.
#include "racer_data.hpp"
#include "texture_address.hpp"
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <set>
namespace rq {
Bytes Bytes::read(const std::string &path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
        throw std::runtime_error("Cannot read " + path);
    auto n = f.tellg();
    if (n < 0 || n > 256 * 1024 * 1024)
        throw std::runtime_error("Asset size exceeds limit");
    Bytes b;
    b.data.resize(size_t(n));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char *>(b.data.data()), n))
        throw std::runtime_error("Truncated asset");
    return b;
}
void Bytes::check(size_t at, size_t n) const {
    if (at > data.size() || n > data.size() - at)
        throw std::runtime_error("Asset offset out of bounds: " + std::to_string(at));
}
uint8_t Bytes::u8(size_t a) const {
    check(a, 1);
    return data[a];
}
uint16_t Bytes::u16(size_t a) const {
    check(a, 2);
    return (uint16_t(data[a]) << 8) | data[a + 1];
}
uint32_t Bytes::u32(size_t a) const {
    check(a, 4);
    return (uint32_t(data[a]) << 24) | (uint32_t(data[a + 1]) << 16) | (uint32_t(data[a + 2]) << 8) |
           data[a + 3];
}
float Bytes::f32(size_t a) const {
    uint32_t u = u32(a);
    float f;
    std::memcpy(&f, &u, 4);
    if (!std::isfinite(f))
        throw std::runtime_error("Non-finite asset coordinate");
    return f;
}
Bytes Bytes::asset(unsigned index, unsigned items, unsigned item) const {
    unsigned count = u32(0);
    if (!items || items > 2 || item >= items || count > 100000 || index >= count)
        throw std::runtime_error("Invalid block index");
    size_t endSlot = size_t(count) * items;
    check(4, (endSlot + 1) * 4);
    size_t slot = size_t(index) * items + item;
    uint32_t begin = u32(4 + slot * 4);
    if (!begin)
        return Bytes{};
    uint32_t end = 0;
    while (++slot <= endSlot) {
        end = u32(4 + slot * 4);
        if (end)
            break;
    }
    if (begin < 4 + (endSlot + 1) * 4 || end < begin)
        throw std::runtime_error("Invalid block span");
    check(begin, end - begin);
    return Bytes({data.begin() + begin, data.begin() + end});
}
static Texture texture(const Bytes &block, int id, int format, int w, int h) {
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048)
        throw std::runtime_error("Invalid texture dimensions");
    Bytes pixels = block.asset(id, 2, 0), palette = block.asset(id, 2, 1);
    Texture t;
    t.width = w;
    t.height = h;
    t.rgba.resize(size_t(w) * h * 4);
    int pad = format == 3 ? 2 : ((format == 512 || format == 1024) ? 16 : 8);
    int stride = (w + pad - 1) & ~(pad - 1);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t s = size_t(y) * stride + x, d = (size_t(y) * w + x) * 4;
            uint8_t r = 255, g = 255, b = 255, a = 255;
            if (format == 512 || format == 513) {
                int idx = format == 512 ? ((pixels.u8(s / 2) >> (s % 2 ? 0 : 4)) & 15) : pixels.u8(s);
                uint16_t c = palette.u16(idx * 2);
                r = ((c >> 11) & 31) * 255 / 31;
                g = ((c >> 6) & 31) * 255 / 31;
                b = ((c >> 1) & 31) * 255 / 31;
                a = (c & 1) ? 255 : 0;
            } else if (format == 3) {
                r = pixels.u8(s * 4);
                g = pixels.u8(s * 4 + 1);
                b = pixels.u8(s * 4 + 2);
                a = pixels.u8(s * 4 + 3);
            } else if (format == 1024) {
                r = g = b = ((pixels.u8(s / 2) >> (s % 2 ? 0 : 4)) & 15) * 17;
            } else if (format == 1025) {
                r = g = b = pixels.u8(s);
            } else
                throw std::runtime_error("Unsupported texture format " + std::to_string(format));
            t.rgba[d] = r;
            t.rgba[d + 1] = g;
            t.rgba[d + 2] = b;
            t.rgba[d + 3] = a;
        }
    return t;
}
static Track parseScene(const Bytes &b, const Bytes &tb, unsigned rootEntry, bool highestLOD,
                        uint32_t selector = 0, unsigned selectedChild = 0, uint32_t ignoreTransform = 0,
                        uint32_t pilotRoot = 0, const std::array<uint32_t, 60> *headers = nullptr,
                        bool captureTransforms = false) {
    Track track;
    std::map<uint32_t, int> texCache;
    std::set<uint32_t> stack;
    size_t nodes = 0, totalVertices = 0;
    std::shared_ptr<const CollisionPath> visualPath;
    std::unordered_map<uint32_t, std::pair<Mat4, int>> meshTransforms;
    std::array<uint32_t, 4> exhaustFirstMaterial{};
    auto readMesh = [&](uint32_t p, const Mat4 &transform, uint32_t owner,
                        std::shared_ptr<const CollisionPath> path, int transformNode) {
        b.check(p, 64);
        meshTransforms[p] = {transform, transformNode};
        if (captureTransforms) {
            TerrainLightBinding binding;
            binding.source = b.u32(p + 4);
            if (binding.source) {
                const auto at = binding.source;
                binding.light.flags = b.u16(at + 10);
                if (binding.light.flags) {
                    binding.light.ambient = {float(b.u8(at + 12)), float(b.u8(at + 13)),
                                             float(b.u8(at + 14))};
                    binding.light.colour = {float(b.u8(at + 15)), float(b.u8(at + 16)), float(b.u8(at + 17))};
                    binding.light.direction = b.vec(at + 20);
                    binding.light.stripeAxis = b.vec(at + 32);
                }
            }
            track.terrainLights[p] = binding;
            track.terrainRegions[p] = {
                binding.source,
                binding.source ? b.u32(binding.source + 52) : 0,
                binding.source ? b.u32(binding.source + 56) : 0};
            CourseEnvironmentBinding environment;
            environment.source = binding.source;
            if (binding.source) {
                const auto at = binding.source;
                environment.flags = b.u16(at);
                environment.fogFlags = b.u8(at + 2);
                environment.colour = {b.u8(at + 3), b.u8(at + 4), b.u8(at + 5)};
                environment.fogStart = b.i16(at + 6);
                environment.farDistance = b.i16(at + 8);
                environment.weatherFlags = b.u32(at + 44);
            }
            track.terrainEnvironment[p] = environment;
            uint32_t trigger = binding.source ? b.u32(binding.source + 60) : 0;
            if (trigger) {
                track.meshTriggerHeads[p] = trigger;
                track.triggerInitializationHeads.push_back(trigger);
            }
            std::set<uint32_t> chain;
            while (trigger) {
                if (!chain.insert(trigger).second)
                    throw std::runtime_error("Cyclic course trigger list");
                if (track.triggers.count(trigger))
                    break; // A validated suffix shared by several surface meshes.
                if (track.triggers.size() >= 100000)
                    throw std::runtime_error("Course trigger limit");
                b.check(trigger, 44);
                TrackTrigger entry;
                entry.source = trigger;
                entry.center = b.vec(trigger);
                entry.direction = b.vec(trigger + 12);
                entry.width = b.f32(trigger + 24);
                entry.height = b.f32(trigger + 28);
                entry.target = b.u32(trigger + 32);
                entry.type = b.u16(trigger + 36);
                entry.flags = b.u16(trigger + 38);
                entry.next = b.u32(trigger + 40);
                for (float value : {entry.center.x, entry.center.y, entry.center.z, entry.direction.x,
                                    entry.direction.y, entry.direction.z, entry.width, entry.height})
                    if (!std::isfinite(value))
                        throw std::runtime_error("Nonfinite course trigger");
                track.triggers.emplace(trigger, entry);
                trigger = entry.next;
            }
        }
        // Collision primitives are distinct from render geometry. Layout and winding
        // follow swrModel_MeshIterateOverCollisionFaces / face callbacks (SW_RACER_RE).
        uint32_t cv = b.u32(p + 44), indices = b.u32(p + 40), sizes = b.u32(p + 36);
        unsigned nc = b.u16(p + 56), primitives = b.u16(p + 32), type = b.u16(p + 34);
        if (cv && nc && primitives) {
            b.check(cv, size_t(nc) * 6);
            uint32_t tags = b.u32(p + 4), flags = tags ? b.u32(tags + 44) : 0;
            uint32_t material = b.u32(p), materialFlags = material ? b.u32(material) : 0;
            uint8_t acceptedFaces =
                uint8_t(((materialFlags & 0x40) ? 0 : 1) | ((materialFlags & 0x8) ? 0 : 2));
            auto vertex = [&](unsigned i) {
                if (indices)
                    i = b.u16(size_t(indices) + i * 2);
                if (i >= nc)
                    throw std::runtime_error("Collision index out of bounds");
                size_t v = size_t(cv) + i * 6;
                return transform.point({float(b.i16(v)), float(b.i16(v + 2)), float(b.i16(v + 4))});
            };
            auto triangle = [&](unsigned a, unsigned c, unsigned d) {
                if (track.collision.size() >= 2000000)
                    throw std::runtime_error("Collision triangle limit");
                std::array<Vec3, 3> points{vertex(a), vertex(c), vertex(d)};
                CollisionTriangle t{gameToVR(points[0]), gameToVR(points[1]), gameToVR(points[2]), flags,
                                    acceptedFaces};
                t.gameVertices = points;
                t.hasGameVertices = true;
                t.transformNode = transformNode;
                if (transformNode >= 0)
                    t.inverseBind = inverseAffine(transform);
                t.meshId = p;
                t.collisionPath = path;
                if (tags) {
                    t.behaviorFlags = b.u16(tags);
                    t.clearCollisionFlags = b.u32(tags + 52);
                    t.setCollisionFlags = b.u32(tags + 56);
                }
                if (length(cross(t.b - t.a, t.c - t.a)) > 1e-8f)
                    track.collision.push_back(t);
            };
            if (type == 3)
                for (unsigned i = 0; i < primitives; i++)
                    triangle(i * 3, i * 3 + 1, i * 3 + 2);
            else if (type == 4)
                for (unsigned i = 0; i < primitives; i++) {
                    triangle(i * 4, i * 4 + 1, i * 4 + 3);
                    triangle(i * 4 + 1, i * 4 + 2, i * 4 + 3);
                }
            else if (type == 5 || type == 7) {
                if (!sizes)
                    throw std::runtime_error("Missing collision strip lengths");
                unsigned base = 0;
                for (unsigned i = 0; i < primitives; i++) {
                    unsigned count = b.u32(size_t(sizes) + i * 4);
                    if (count < 3 || count > 65535 || base > 65535 - count)
                        throw std::runtime_error("Invalid collision strip length");
                    for (unsigned j = 0; j < count - 2; j++) {
                        if (j % 2)
                            triangle(base + j, base + j + 2, base + j + 1);
                        else
                            triangle(base + j, base + j + 1, base + j + 2);
                    }
                    base += count;
                }
            } else
                throw std::runtime_error("Unsupported collision primitive " + std::to_string(type));
        }
        uint32_t dl = b.u32(p + 48), vb = b.u32(p + 52);
        unsigned nv = b.u16(p + 58);
        if (!dl || !vb || !nv)
            return;
        b.check(vb, size_t(nv) * 16);
        if ((totalVertices += nv) > 4000000)
            throw std::runtime_error("Vertex limit");
        Mesh mesh;
        mesh.visualPath = visualPath;
        mesh.sourceNode = owner;
        mesh.sourceMesh = p;
        mesh.transformNode = transformNode;
        if (transformNode >= 0) {
            mesh.inverseBind = inverseAffine(transform);
            for (float value : mesh.inverseBind.m)
                if (!std::isfinite(value))
                    throw std::runtime_error("Singular animated mesh transform");
        }
        mesh.pilotPart = pilotRoot && stack.count(pilotRoot);
        uint32_t mat = b.u32(p);
        if (headers && mat) {
            const unsigned exhaustHeaders[] = {28, 42, 29, 43};
            for (unsigned part = 0; part < 4; ++part) {
                if (!stack.count((*headers)[exhaustHeaders[part]]))
                    continue;
                const auto sh = b.u32(mat + 12), tex = b.u32(mat + 8);
                // Exhaust: PRIMITIVE * TEXEL0 for RGB and alpha, followed by
                // combined passthrough; depth-tested alpha blend, no depth write.
                if (!sh || !tex || b.u32(sh + 6) != 0x031f011f || b.u32(sh + 10) != 0x03070107 ||
                    b.u32(sh + 14) != 0x1f1f1f00 || b.u32(sh + 18) != 0x00070407 ||
                    (b.u32(sh + 24) | b.u32(sh + 28)) != 0x0c184950 || b.u8(sh + 34) != 255 ||
                    b.u8(sh + 35) != 255 || b.u8(sh + 36) != 255)
                    throw std::runtime_error("Unsupported pod exhaust material");
                if (!exhaustFirstMaterial[part])
                    exhaustFirstMaterial[part] = mat;
                mesh.effect.part = int(part);
                mesh.effect.animated = part < 2 || exhaustFirstMaterial[part] == mat;
                mesh.effect.alpha = mesh.effect.initialAlpha = b.u8(sh + 37) / 255.f;
                for (unsigned axis = 0; axis < 2; ++axis) {
                    mesh.effect.resolution[axis] = b.i16(tex + 4 + axis * 2);
                    mesh.effect.offset[axis] = mesh.effect.initialOffset[axis] = b.i16(mat + 4 + axis * 2);
                    if (mesh.effect.resolution[axis] <= 0)
                        throw std::runtime_error("Invalid pod effect texture resolution");
                }
                mesh.translucent = true;
            }
        }
        if (highestLOD && mat) {
            const auto flags = b.u32(mat);
            mesh.visibleFaces = flags & 8 ? 1 : flags & 0x40 ? 2 : 3;
            const Vec3 x{transform.m[0], transform.m[1], transform.m[2]},
                y{transform.m[4], transform.m[5], transform.m[6]},
                z{transform.m[8], transform.m[9], transform.m[10]};
            if (dot(cross(x, y), z) < 0 && mesh.visibleFaces != 3)
                mesh.visibleFaces = 3 - mesh.visibleFaces;
        }
        uint32_t tileFlags = 0;
        if (mat) {
            uint32_t tex = b.u32(mat + 8);
            if (tex) {
                tileFlags = courseTileFlags(b, tex);
                mesh.textureMirror = {float(bool(tileFlags & 0x10000000)),
                                      float(bool(tileFlags & 0x01000000))};
                if (captureTransforms) {
                    for (unsigned axis = 0; axis < 2; ++axis) {
                        const int resolution = b.i16(tex + 4 + axis * 2);
                        if (resolution <= 0)
                            throw std::runtime_error("Invalid course texture resolution");
                        mesh.textureOffset[axis] = -float(b.i16(mat + 4 + axis * 2)) / resolution;
                    }
                }
                auto it = texCache.find(tex);
                if (it == texCache.end()) {
                    int id = b.u16(tex + 58);
                    if (id != 65535) {
                        int index = int(track.textures.size());
                        track.textures.push_back(
                            texture(tb, id, b.u16(tex + 12), b.u16(tex + 16), b.u16(tex + 18)));
                        prepareCourseTexture(track.textures.back(), tileFlags, b.u32(tex + 32) != 0);
                        texCache[tex] = index;
                        mesh.texture = index;
                    }
                } else
                    mesh.texture = it->second;
            }
        }
        mesh.vertices.reserve(nv);
        mesh.lit = mat && (b.u32(mat) & 0x11);
        auto loadVertex = [&](size_t v, const Mat4 &pose) {
            b.check(v, 16);
            Vertex vertex;
            vertex.p = gameToVR(pose.point({float(b.i16(v)), float(b.i16(v + 2)), float(b.i16(v + 4))}));
            vertex.u = b.i16(v + 8) / 4096.0f;
            vertex.v = b.i16(v + 10) / 4096.0f;
            for (int c = 0; c < 4; c++)
                vertex.color[c] = b.u8(v + 12 + c);
            // Retain normals even for unlit materials: shared debris changes its
            // material at runtime, reinterpreting these same source bytes.
            vertex.normal = gameDirectionToVR(
                transformNormal(pose, {float(int8_t(b.u8(v + 12))), float(int8_t(b.u8(v + 13))),
                                            float(int8_t(b.u8(v + 14)))}));
            if (mesh.lit) {
                vertex.color[0] = vertex.color[1] = vertex.color[2] = 255;
                // Untextured lit surfaces use the original primitive colour.
                // The source RGB bytes are normals, not a white paint assignment.
                const uint32_t materialShader = b.u32(mat + 12);
                if (!b.u32(mat + 8) && materialShader)
                    for (int c = 0; c < 4; ++c)
                        vertex.color[c] = b.u8(materialShader + 34 + c);
            }
            return vertex;
        };
        const int vertexBase = b.i16(p + 62);
        if (vertexBase < 0 || vertexBase > 127)
            throw std::runtime_error("Invalid shared vertex base");
        Mat4 referencePose;
        if (vertexBase) {
            const auto reference = b.u32(p + 40);
            if (!reference || b.u32(reference) != 12388 || !b.u32(reference + 20))
                throw std::runtime_error("Invalid shared vertex reference node");
            const auto referenceMesh = b.u32(b.u32(reference + 24));
            const auto found = meshTransforms.find(referenceMesh);
            if (found == meshTransforms.end())
                throw std::runtime_error("Shared vertex reference mesh not yet visited");
            referencePose = found->second.first;
            mesh.sharedVertices = true;
            mesh.referenceTransformNode = found->second.second;
            mesh.referenceInverseBind = inverseAffine(referencePose);
        } else
            for (unsigned i = 0; i < nv; i++)
                mesh.vertices.push_back(loadVertex(vb + i * 16, transform));
        std::array<int, 256> vertexCache;
        vertexCache.fill(-1);
        std::unordered_map<uint64_t, int> sharedCache;
        // The PC converter starts with the mesh's own vertex array even when
        // a reference-only cap has no VTX command (e.g. Teemto's hand caps).
        // Such triangles use the referenced node for their entire prefix.
        if(vertexBase) {
            if(unsigned(vertexBase)>nv)throw std::runtime_error("Shared prefix exceeds vertex array");
            for(unsigned i=0;i<unsigned(vertexBase);++i) {
                const size_t at=vb+i*16;auto vertex=loadVertex(at,referencePose);vertex.referencePart=1;
                vertexCache[i]=int(mesh.vertices.size());sharedCache.emplace((uint64_t(at)<<1)|1,vertexCache[i]);
                mesh.vertices.push_back(vertex);
            }
        }
        int base = 0;
        bool ended = false;
        for (unsigned step = 0; step < 100000; step++, dl += 8) {
            b.check(dl, 8);
            uint8_t op = b.u8(dl);
            if (op == 223) {
                ended = true;
                break;
            }
            if (op == 1) {
                int64_t addr = b.u32(dl + 4);
                if (addr < int64_t(vb) || (addr - vb) % 16)
                    throw std::runtime_error("Invalid vertex cache address");
                base = int((addr - vb) / 16);
                if (vertexBase) {
                    const unsigned n = (b.u16(dl + 1) >> 4) & 255;
                    const int v0 = int(b.u8(dl + 3) >> 1) - int(n);
                    if (v0 != vertexBase || !n || unsigned(v0) + n > vertexCache.size() ||
                        addr < v0 * 16 || base + n > nv)
                        throw std::runtime_error("Invalid shared vertex load");
                    vertexCache.fill(-1);
                    for (unsigned i = 0; i < unsigned(v0) + n; ++i) {
                        const bool reference = i < unsigned(v0);
                        const size_t at = size_t(addr - v0 * 16 + i * 16);
                        const uint64_t key = (uint64_t(at) << 1) | reference;
                        auto found = sharedCache.find(key);
                        if (found == sharedCache.end()) {
                            auto vertex = loadVertex(at, reference ? referencePose : transform);
                            vertex.referencePart = reference ? 1 : 0;
                            found = sharedCache.emplace(key, int(mesh.vertices.size())).first;
                            mesh.vertices.push_back(vertex);
                        }
                        vertexCache[i] = found->second;
                    }
                }
            } else if (op == 5 || op == 6) {
                for (int tri = 0; tri < (op == 6 ? 2 : 1); tri++)
                    for (int c = 0; c < 3; c++) {
                        const auto index = b.u8(dl + 1 + tri * 4 + c) / 2;
                        int i = vertexBase ? vertexCache[index] : base + index;
                        if (i < 0 || i >= int(mesh.vertices.size()))
                            throw std::runtime_error("Triangle index out of bounds: mesh="+std::to_string(p)+" base="+std::to_string(base)+" index="+std::to_string(index)+" shared="+std::to_string(vertexBase)+" vertices="+std::to_string(nv));
                        mesh.indices.push_back(i);
                    }
            } else if (op != 3)
                throw std::runtime_error("Unsupported display list opcode " + std::to_string(op));
        }
        if (!ended)
            throw std::runtime_error("Unterminated display list");
        for (const auto &v : mesh.vertices)
            mesh.center = mesh.center + v.p;
        if (!mesh.vertices.empty())
            mesh.center = mesh.center * (1.f / mesh.vertices.size());
        for (const auto &v : mesh.vertices)
            mesh.radius = std::max(mesh.radius, length(v.p - mesh.center));
        track.triangles += mesh.indices.size() / 3;
        track.meshes.push_back(std::move(mesh));
    };
    std::function<void(uint32_t, Mat4, unsigned, std::shared_ptr<const CollisionPath>, int)> visit =
        [&](uint32_t p, Mat4 transform, unsigned depth, std::shared_ptr<const CollisionPath> path,
            int transformNode) {
            if (!p)
                return;
            if (depth > 128 || ++nodes > 100000 || !stack.insert(p).second)
                throw std::runtime_error("Invalid scene graph");
            b.check(p, 28);
            const auto previousVisualPath = visualPath;
            if (captureTransforms) {
                track.nodeFlags.emplace(p, SceneNodeFlags{b.u32(p + 4), b.u32(p + 8), b.u32(p)});
                visualPath =
                    std::make_shared<CollisionPath>(CollisionPath{b.u32(p + 4), visualPath, p});
            }
            if (depth)
                path = std::make_shared<CollisionPath>(CollisionPath{b.u32(p + 8), path, p});
            uint32_t type = b.u32(p), count = b.u32(p + 20), children = b.u32(p + 24);
            if (type == 53348 || type == 53349) {
                Mat4 local;
                for (int col = 0; col < 4; col++)
                    for (int row = 0; row < 3; row++)
                        local.m[col * 4 + row] = b.f32(p + 28 + (col * 3 + row) * 4);
                const bool pivotEnabled = captureTransforms && type == 53349 && (b.u16(p + 12) & 0x10);
                const Vec3 pivot = pivotEnabled ? b.vec(p + 76) : Vec3{};
                if (p != ignoreTransform) {
                    transform = transform * (pivotEnabled ? pivotedNodeTransform(local, pivot) : local);
                    if (headers || captureTransforms) {
                        int header = -1;
                        if (headers) {
                            const auto found = std::find(headers->begin(), headers->end(), p);
                            if (found != headers->end())
                                header = int(found - headers->begin());
                        }
                        track.transformNodes.push_back({transformNode, header, local, p});
                        track.transformNodes.back().pivot = pivot;
                        track.transformNodes.back().pivotEnabled = pivotEnabled;
                        transformNode = int(track.transformNodes.size()) - 1;
                    }
                }
            } else if (type != 12388 && type != 20580 && type != 20581 && type != 20582 && type != 53350)
                throw std::runtime_error("Unknown node type " + std::to_string(type));
            if (count > 100000)
                throw std::runtime_error("Child count limit");
            b.check(children, size_t(count) * 4);
            if (captureTransforms && type == 12388 && count && b.u32(children)) {
                const auto first = b.u32(children);
                const std::array<Vec3, 2> bounds{b.vec(first + 8), b.vec(first + 20)};
                for (const auto &v : bounds)
                    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
                        throw std::runtime_error("Nonfinite first-mesh bounds");
                track.nodeFirstMeshBounds.emplace(p, bounds);
            }
            if (captureTransforms && (type & 0x4000) && !track.nodeChildren.count(p)) {
                auto &links = track.nodeChildren[p];
                for (unsigned i = 0; i < count; ++i)
                    if (const auto child = b.u32(children + i * 4))
                        links.push_back(child);
            }
            // Pod NodeLODSelector stores alternatives in ascending distance order.
            // The cockpit starts with null/attachment-only children (the original
            // camera hide range). VR needs the nearest branch with renderable geometry.
            for (unsigned i = 0; i < count; i++) {
                if (p == selector && i != selectedChild)
                    continue;
                uint32_t child = b.u32(children + i * 4);
                if (!child)
                    continue;
                size_t beforeMeshes = track.meshes.size();
                if (type == 12388)
                    readMesh(child, transform, p, path, transformNode);
                else
                    visit(child, transform, depth + 1, path, transformNode);
                if (highestLOD && type == 20582 && track.meshes.size() > beforeMeshes)
                    break;
            }
            stack.erase(p);
            visualPath = previousVisualPath;
        };
    // Validate the header table before following a caller-selected entry.
    for (unsigned i = 0; i <= rootEntry; ++i)
        if (b.u32(4 + i * 4) == 0xffffffff)
            throw std::runtime_error("Missing model header entry");
    uint32_t root = b.u32(4 + rootEntry * 4);
    if (!root || root == 0xffffffff)
        throw std::runtime_error("Missing track root");
    visit(root, Mat4{}, 0, {}, -1);
    return track;
}
Track parseEnergyBinderGeometry(const Bytes &model, const Bytes &textures) {
    if (model.u32(0) != 0x4d6f646c)
        throw std::runtime_error("Expected energy binder Modl asset");
    return parseScene(model, textures, 0, true);
}
Route parseRoute(const Bytes &sb) {
    Route route;
    route.type = sb.u16(0);
    route.segments = sb.u32(8);
    unsigned count = sb.u32(4);
    if (count < 1 || count > 32767)
        throw std::runtime_error("Invalid route point count");
    sb.check(16, size_t(count) * 84);
    route.points.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        size_t p = 16 + i * 84;
        RoutePoint point;
        point.nextCount = sb.u16(p);
        point.previousCount = sb.u16(p + 2);
        if (point.nextCount > 2 || point.previousCount > 4)
            throw std::runtime_error("Invalid route link count");
        for (int j = 0; j < 2; ++j)
            point.next[j] = sb.i16(p + 4 + j * 2);
        for (int j = 0; j < 4; ++j)
            point.previous[j] = sb.i16(p + 8 + j * 2);
        for (int j = 0; j < point.nextCount; ++j)
            if (point.next[j] < 0 || point.next[j] >= int(count))
                throw std::runtime_error("Invalid route next link");
        for (int j = 0; j < point.previousCount; ++j)
            if (point.previous[j] < 0 || point.previous[j] >= int(count))
                throw std::runtime_error("Invalid route previous link");
        point.position = sb.vec(p + 16);
        point.up = sb.vec(p + 28);
        point.handleIn = sb.vec(p + 40);
        point.handleOut = sb.vec(p + 52);
        point.progress = sb.i16(p + 64);
        for (int j = 0; j < 8; ++j)
            point.branches[j] = sb.i16(p + 66 + j * 2);
        route.points.push_back(point);
    }
    return route;
}
static void parseTrackTextureAnimations(const Bytes &b, Track &track, bool effect = false);
static void parseTrackTransformAnimations(const Bytes &b, Track &track, bool effect = false, bool sparseWindow = false);
static void parseSceneMaterials(const Bytes &b, Track &track) {
    for (auto &mesh : track.meshes) {
        const auto material = b.u32(mesh.sourceMesh);
        if (!material)
            continue;
        const auto shader = b.u32(material + 12);
        if (!shader)
            continue;
        mesh.sourceShader = shader;
        mesh.courseMaterial = decodeCourseMaterial(
            {b.u32(shader + 6), b.u32(shader + 10), b.u32(shader + 14), b.u32(shader + 18)},
            b.u32(shader + 24) | b.u32(shader + 28),
            {b.u8(shader + 34), b.u8(shader + 35), b.u8(shader + 36), b.u8(shader + 37)});
        mesh.translucent = mesh.courseMaterial.blend;
    }
}
Track parseTrack(const Bytes &b, const Bytes &tb, const Bytes &sb) {
    if (b.u32(0) != 0x5472616b)
        throw std::runtime_error("Expected Trak asset");
    // Track header entry 0 is the playable scene; entry 2 is the sky scene.
    Track track = parseScene(b, tb, 0, false, 0, 0, 0, 0, nullptr, true);
    track.lightStreaks=readLightStreakPoints(b);
    const auto skyRoot = b.u32(12);
    // Authored course backgrounds use a translation-only camera-follow node.
    if (!skyRoot || b.u32(skyRoot) != 53349 || b.u32(skyRoot + 20) != 1)
        throw std::runtime_error("Unsupported course sky root");
    const auto follow = b.u32(b.u32(skyRoot + 24));
    if (!follow || b.u32(follow) != 53350 || b.u16(follow + 28) != 1 || b.u16(follow + 30) != 0)
        throw std::runtime_error("Unsupported course sky follow node");
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned r = 0; r < 3; ++r)
            if (b.f32(skyRoot + 28 + (c * 3 + r) * 4) != float(c == r))
                throw std::runtime_error("Unsupported sky parent transform");
    Track sky = parseScene(b, tb, 2, false, 0, 0, 0, 0, nullptr, true);
    if (!sky.collision.empty())
        throw std::runtime_error("Unexpected sky collision geometry");
    track.nodeFlags.insert(sky.nodeFlags.begin(), sky.nodeFlags.end());
    track.nodeChildren.insert(sky.nodeChildren.begin(), sky.nodeChildren.end());
    track.nodeFirstMeshBounds.insert(sky.nodeFirstMeshBounds.begin(), sky.nodeFirstMeshBounds.end());
    const int textureBase = int(track.textures.size()), nodeBase = int(track.transformNodes.size());
    for (auto &mesh : sky.meshes) {
        mesh.sky = true;
        if (mesh.texture >= 0)
            mesh.texture += textureBase;
        if (mesh.transformNode >= 0)
            mesh.transformNode += nodeBase;
        track.meshes.push_back(std::move(mesh));
    }
    for (auto &texture : sky.textures)
        track.textures.push_back(std::move(texture));
    for (auto &node : sky.transformNodes) {
        if (node.parent >= 0)
            node.parent += nodeBase;
        track.transformNodes.push_back(std::move(node));
    }
    parseSceneMaterials(b, track);
    parseTrackTextureAnimations(b, track);
    parseTrackTransformAnimations(b, track);
    track.route = parseRoute(sb);
    if (track.route.points.size() < 2)
        throw std::runtime_error("Invalid spline count");
    for (const auto &p : track.route.points) {
        track.spline.push_back({gameToVR(p.position), gameToVR(p.handleIn), gameToVR(p.handleOut),
                                p.nextCount ? p.next[0] : -1});
    }
    return track;
}
Track loadTrack(const std::string &dir, unsigned model, unsigned spline) {
    return parseTrack(Bytes::read(dir + "/out_modelblock.bin").asset(model, 2, 1),
                      Bytes::read(dir + "/out_textureblock.bin"),
                      Bytes::read(dir + "/out_splineblock.bin").asset(spline, 1, 0));
}
// Engine instances share materials across reflected scene branches. Material
// 0x40 plus a cumulative determinant does not identify the exterior reliably.
// Resolve each baked lit shell against its original outward lighting normals.
// Keep authored double-sided surfaces, unlit details and effects unchanged.
static void orientPodShells(Track &part) {
    for (auto &mesh : part.meshes) {
        if (!mesh.lit || mesh.translucent || mesh.visibleFaces == 3)
            continue;
        double agreement = 0;
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            const auto &a = mesh.vertices[mesh.indices[i]],
                       &b = mesh.vertices[mesh.indices[i + 1]],
                       &c = mesh.vertices[mesh.indices[i + 2]];
            agreement += dot(cross(b.p - a.p, c.p - a.p), a.normal + b.normal + c.normal);
        }
        if (agreement != 0)
            mesh.visibleFaces = agreement > 0 ? 1 : 2;
    }
}
OpponentModel parseOpponentModel(const Bytes &model, const Bytes &textures) {
    if (model.u32(0) != 0x50617274)
        throw std::runtime_error("Expected opponent Part asset");
    uint32_t root = model.u32(4), selector = model.u32(8);
    if (!root || !selector || root == 0xffffffff || selector == 0xffffffff || model.u32(selector) != 20581 ||
        model.u32(selector + 20) != 2)
        throw std::runtime_error("Unsupported opponent selector layout");
    OpponentModel result;
    for (unsigned i = 0; i < 2; ++i) {
        // Retail replaces the root transform with a .004-scaled pod body transform.
        auto &part = result.lod[i];
        part = parseScene(model, textures, 0, true, selector, i, root);
        orientPodShells(part);
        if (part.meshes.empty())
            throw std::runtime_error("Empty opponent LOD");
        for (auto &mesh : part.meshes) {
            for (auto &vertex : mesh.vertices)
                vertex.p = vertex.p * .004f;
            mesh.center = mesh.center * .004f;
            mesh.radius *= .004f;
        }
        part.collision.clear(); // Opponent contact uses racer bodies, not render triangles.
    }
    return result;
}
OpponentModel loadOpponentModel(const std::string &dir, unsigned model) {
    auto block = Bytes::read(dir + "/out_modelblock.bin");
    return parseOpponentModel(block.asset(model, 2, 1), Bytes::read(dir + "/out_textureblock.bin"));
}
static PodModel::Plume parseEnginePlume(const Bytes &model, const Bytes &textures, unsigned side) {
    const auto root = model.u32(4 + (67 + side) * 4);
    PodModel::Plume plume;
    plume.geometry = parseScene(model, textures, 67 + side, true);
    if (plume.geometry.meshes.size() != 1 || model.u32(root + 20) != 1)
        throw std::runtime_error("Unsupported engine plume layout");
    const auto computed = model.u32(model.u32(root + 24));
    if (model.u32(computed) != 53350 || model.u16(computed + 28) > 1 || model.u16(computed + 30) > 3)
        throw std::runtime_error("Unsupported engine plume billboard");
    plume.followCamera = model.u16(computed + 28) == 1;
    plume.orientation = model.u16(computed + 30);
    plume.localUp = model.vec(computed + 32);
    // The authored chain is anchor -> computed node -> scale -> identity -> mesh.
    // Runtime replaces the anchor and scale on either side of the billboard.
    uint32_t node = root;
    while (model.u32(node) != 12388) {
        const auto type = model.u32(node);
        if (type == 53348 || type == 53349) {
            for (unsigned c = 0; c < 4; ++c)
                for (unsigned r = 0; r < 3; ++r)
                    if (model.f32(node + 28 + (c * 3 + r) * 4) != float(c == r))
                        throw std::runtime_error("Unsupported plume rest transform");
            if (type == 53349 && length(model.vec(node + 76)) != 0)
                throw std::runtime_error("Unsupported plume pivot");
        }
        if (model.u32(node + 20) != 1)
            throw std::runtime_error("Unsupported plume child count");
        node = model.u32(model.u32(node + 24));
    }
    auto &mesh = plume.geometry.meshes.front();
    const auto mat = model.u32(mesh.sourceMesh), sh = model.u32(mat + 12), tex = model.u32(mat + 8);
    if (model.u32(sh + 6) != 0x1f1f1f03 || model.u32(sh + 10) != 0x06010307 ||
        model.u32(sh + 14) != 0x1f1f1f00 || model.u32(sh + 18) != 0x00070407 ||
        (model.u32(sh + 24) | model.u32(sh + 28)) != 0x0c1841d8)
        throw std::runtime_error("Unsupported plume combiner");
    mesh.translucent = true;
    mesh.effect.part = int(side);
    mesh.effect.plume = true;
    mesh.effect.colour = mesh.effect.initialColour = {model.u8(sh + 34) / 255.f, model.u8(sh + 35) / 255.f,
                                                      model.u8(sh + 36) / 255.f};
    mesh.effect.alpha = mesh.effect.initialAlpha = model.u8(sh + 37) / 255.f;
    if (model.u16(tex + 12) != 1024 || mesh.texture < 0)
        throw std::runtime_error("Unsupported plume intensity texture");
    // N64 I4 intensity supplies alpha too. The generic opaque scene path only
    // needs RGB; this inverse-alpha combiner needs the original fourth channel.
    auto &rgba = plume.geometry.textures.at(mesh.texture).rgba;
    for (size_t p = 0; p < rgba.size(); p += 4)
        rgba[p + 3] = rgba[p];
    for (unsigned axis = 0; axis < 2; ++axis) {
        mesh.effect.resolution[axis] = model.i16(tex + 4 + axis * 2);
        mesh.effect.offset[axis] = mesh.effect.initialOffset[axis] = model.i16(mat + 4 + axis * 2);
        if (mesh.effect.resolution[axis] <= 0)
            throw std::runtime_error("Invalid plume texture resolution");
    }
    return plume;
}
bool readOriginalFirstMeshBounds(const Bytes &model,uint32_t root,std::array<Vec3,2> &bounds,const Mat4 *rootTransform) {
    // Retail0x482000's first mesh AABB, using raw
    // accumulating transforms (no pivot correction and no sibling rollback).
    Mat4 transform;
    unsigned visited = 0;
    std::function<bool(uint32_t, unsigned)> visit = [&](uint32_t node, unsigned depth) {
        if (!node) return false;
        if (depth > 128 || ++visited > 100000)
            throw std::runtime_error("Invalid first-mesh bounds hierarchy");
        const auto type = model.u32(node), count = model.u32(node + 20), children = model.u32(node + 24);
        if (count > 100000) throw std::runtime_error("Invalid first-mesh bounds children");
        if (type == 12388) {
            if (!count || !model.u32(children)) return false;
            const auto mesh = model.u32(children);
            const auto lo = transform.point(model.vec(mesh + 8)), hi = transform.point(model.vec(mesh + 20));
            for(const auto v:{lo,hi})if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))
                throw std::runtime_error("Nonfinite first-mesh bounds");
            bounds={lo,hi};
            return true;
        }
        if (!(type & 0x4000)) return false;
        if (type == 53348 || type == 53349) {
            Mat4 local;
            for (unsigned c = 0; c < 4; ++c)
                for (unsigned r = 0; r < 3; ++r)
                    local.m[c * 4 + r] = model.f32(node + 28 + (c * 3 + r) * 4);
            if(node==root&&rootTransform)local=*rootTransform;
            transform = transform * local;
        }
        for (unsigned i = 0; i < count; ++i)
            if (visit(model.u32(children + i * 4), depth + 1)) return true;
        return false;
    };
    return visit(root, 0);
}
float readPodScrapeWidth(const Bytes &model) {
    for(unsigned i=0;i<=62;++i)if(model.u32(4+i*4)==0xffffffff)return 2;
    std::array<Vec3,2> bounds;
    return readOriginalFirstMeshBounds(model,model.u32(4+62*4),bounds)?(bounds[1].x-bounds[0].x)*.0036f:2;
}
PodModel parsePodModel(const Bytes &model, const Bytes &textures, bool firstPerson) {
    if (model.u32(0) != 0x506f6464)
        throw std::runtime_error("Expected Podd asset");
    for (unsigned i = 0; i <= 59; ++i)
        if (model.u32(4 + i * 4) == 0xffffffff)
            throw std::runtime_error("Missing detailed-pod pilot header");
    const uint32_t pilotRoot = model.u32(4 + 59 * 4);
    std::array<uint32_t, 60> headers;
    for (unsigned i = 0; i < headers.size(); ++i)
        headers[i] = model.u32(4 + i * 4);
    PodModel pod;
    pod.scrapeWidth = readPodScrapeWidth(model);
    for(unsigned i=0;i<3;++i) {
        const unsigned header=62+i;const auto root=model.u32(4+header*4);
        if(!root)continue;
        auto &part=pod.shadows[i];part=parseScene(model,textures,header,true,0,0,root);
        parseSceneMaterials(model,part);part.collision.clear();
        std::set<int> converted;
        for(const auto &mesh:part.meshes) {
            const auto material=model.u32(mesh.sourceMesh),descriptor=model.u32(material+8);
            if(mesh.courseMaterial.mode!=12||mesh.courseMaterial.depthWrite||!mesh.translucent||
               !descriptor||model.u16(descriptor+12)!=1024||mesh.texture<0)
                throw std::runtime_error("Unsupported original pod shadow material");
            // Owned I4 loader expands intensity into alpha as well as RGB.
            if(converted.insert(mesh.texture).second) {
                auto &rgba=part.textures.at(mesh.texture).rgba;
                for(size_t p=0;p<rgba.size();p+=4)rgba[p+3]=rgba[p];
            }
        }
    }
    for (unsigned side = 0; side < 2; ++side)
        pod.plumes[side] = parseEnginePlume(model, textures, side);
    const unsigned partHeaders[] = {1, 2, 5, 3, 4};
    for (unsigned i = 0; i < 5; ++i)
        pod.partNodes[i] = model.u32(4 + partHeaders[i] * 4) != 0;
    pod.rightEngine = parseScene(model, textures, 1, true, 0, 0, 0, 0, &headers);
    pod.leftEngine = parseScene(model, textures, 2, true, 0, 0, 0, 0, &headers);
    pod.cockpit = parseScene(model, textures, 5, true, 0, 0, 0, pilotRoot, &headers);
    const bool rightSecondary = model.u32(4 + 3 * 4) != 0;
    const bool leftSecondary = model.u32(4 + 4 * 4) != 0;
    if (rightSecondary != leftSecondary)
        throw std::runtime_error("Incomplete secondary pod engine pair");
    if (rightSecondary) {
        pod.rightSecondaryEngine = parseScene(model, textures, 3, true, 0, 0, 0, 0, &headers);
        pod.leftSecondaryEngine = parseScene(model, textures, 4, true, 0, 0, 0, 0, &headers);
    }
    orientPodShells(pod.rightEngine);
    orientPodShells(pod.leftEngine);
    orientPodShells(pod.rightSecondaryEngine);
    orientPodShells(pod.leftSecondaryEngine);
    for (unsigned cable = 0; cable < pod.cables.size(); ++cable) {
        const auto root = model.u32(4 + (10 + cable) * 4);
        if (root)
            pod.cables[cable] = parseScene(model, textures, 10 + cable, true, 0, 0, root);
    }
    if (firstPerson) {
        // Anakin MAlt header 59 is the pilot mesh group; mesh 1 is his goggles.
        // Use its transformed bounds so the seat follows the actual imported asset.
        // First-person rendering omits the pilot to avoid viewing the inside of his face.
        for (unsigned i = 0; i <= 59; ++i)
            if (model.u32(4 + i * 4) == 0xffffffff)
                throw std::runtime_error("Missing first-person pilot header");
        unsigned index = 0;
        bool found = false;
        for (const auto &mesh : pod.cockpit.meshes) {
            if (!mesh.pilotPart)
                continue;
            if (index++ != 1)
                continue;
            Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
            for (const auto &v : mesh.vertices) {
                lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
                hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
            }
            pod.seatedEye = vrToGame((lo + hi) * .5f);
            found = true;
        }
        if (!found || !std::isfinite(length(pod.seatedEye)))
            throw std::runtime_error("Missing first-person eye anchor");
        auto &meshes = pod.cockpit.meshes;
        meshes.erase(std::remove_if(meshes.begin(), meshes.end(),
                                    [&](const Mesh &m) {
                                        if (!m.pilotPart)
                                            return false;
                                        pod.cockpit.triangles -= m.indices.size() / 3;
                                        return true;
                                    }),
                     meshes.end());
    }
    return pod;
}
PodModel loadPodModel(const std::string &dir, unsigned model, bool firstPerson) {
    if (firstPerson && model != 2)
        throw std::runtime_error("First-person eye anchor is currently verified for Anakin only");
    // Catalog pairs from blender-swe1r. The original merges MAlt into Podd before
    // rendering: the nearest cockpit LOD entries are deliberately empty in Podd.
    constexpr unsigned pairs[][2] = {{2, 0},   {4, 3},   {6, 5},     {8, 7},    {9, 10},  {12, 11}, {14, 13},
                                     {17, 15}, {16, 18}, {20, 19},   {22, 21},  {24, 23}, {26, 25}, {28, 27},
                                     {30, 29}, {32, 31}, {34, 33},   {36, 35},  {38, 37}, {40, 39}, {42, 41},
                                     {44, 43}, {46, 45}, {299, 298}, {301, 300}};
    for (const auto &pair : pairs)
        if (pair[0] == model) {
            Bytes block = Bytes::read(dir + "/out_modelblock.bin");
            Bytes merged = mergeAlternateModel(block.asset(model, 2, 1), block.asset(pair[1], 2, 1),
                                               block.asset(pair[1], 2, 0));
            return parsePodModel(merged, Bytes::read(dir + "/out_textureblock.bin"), firstPerson);
        }
    throw std::runtime_error("Unknown pod model pairing");
}
namespace {
struct ModelHeader {
    std::vector<uint32_t> entries, alternate, animations;
};
ModelHeader modelHeader(const Bytes &b) {
    ModelHeader header;
    size_t cursor = 4;
    while (b.u32(cursor) != 0xffffffff) {
        if (header.entries.size() >= 256)
            throw std::runtime_error("Model header entry limit");
        header.entries.push_back(b.u32(cursor));
        cursor += 4;
    }
    cursor += 4;
    for (int chunk = 0; chunk < 16; ++chunk) {
        uint32_t tag = b.u32(cursor);
        cursor += 4;
        if (tag == 0x48456e64) // HEnd
            return header;
        if (tag == 0x44617461) { // Data: count followed by words
            size_t bytes = size_t(b.u32(cursor)) * 4;
            cursor += 4;
            b.check(cursor, bytes);
            cursor += bytes;
        } else if (tag == 0x416e696d || tag == 0x416c744e) { // Anim or AltN
            unsigned count = 0;
            while (b.u32(cursor)) {
                if (++count > 100000)
                    throw std::runtime_error("Model header pointer limit");
                if (tag == 0x416c744e)
                    header.alternate.push_back(b.u32(cursor));
                else
                    header.animations.push_back(b.u32(cursor));
                cursor += 4;
            }
            cursor += 4;
        } else
            throw std::runtime_error("Unknown model header chunk");
    }
    throw std::runtime_error("Model header chunk limit");
}
void writeBE(Bytes &b, size_t at, uint32_t value) {
    b.check(at, 4);
    for (unsigned i = 0; i < 4; ++i)
        b.data[at + i] = uint8_t(value >> (24 - i * 8));
}
} // namespace
static void parseTrackTextureAnimations(const Bytes &b, Track &track, bool effect) {
    std::set<std::pair<unsigned, unsigned>> assigned;
    for (const auto p : modelHeader(b).animations) {
        b.check(p, 300);
        const auto flags = b.u32(p + 256), type = flags & 15;
        if (type != 11 && type != 12)
            continue;
        if (flags != 0x1100001b && flags != 0x1100001c)
            throw std::runtime_error("Unsupported course scroll animation flags");
        TextureScrollAnimation animation;
        animation.source = p;
        animation.axis = type - 11;
        auto &s = animation.clock;
        s.flags = flags;
        s.start = b.f32(p + 240);
        s.end = b.f32(p + 244);
        s.duration = b.f32(p + 248);
        s.outsideDuration = b.f32(p + 252);
        s.speed = b.f32(p + 272);
        s.time = b.f32(p + 276);
        s.key = int(b.u32(p + 280));
        animation.completionTime = b.f32(p + 264);
        if (effect) {
            s.start = 0;
            s.end = s.duration = s.outsideDuration = b.f32(p + ((flags & 32) ? 268 : 264));
        }
        const unsigned count = b.u32(p + 260), times = b.u32(p + 284), values = b.u32(p + 288);
        const unsigned material = b.u32(p + 292), texture = b.u32(material + 8);
        if (!material || count < 2 || count > 4096)
            throw std::runtime_error("Invalid course texture animation");
        animation.resolution = texture ? b.i16(texture + 4 + animation.axis * 2) : 0;
        if (texture && animation.resolution <= 0)
            throw std::runtime_error("Invalid course scroll resolution");
        for (unsigned i = 0; i < count; ++i) {
            const float time = b.f32(times + i * 4);
            if (i && time <= animation.times.back())
                throw std::runtime_error("Unsorted scroll keys");
            animation.times.push_back(time);
            animation.values.push_back(b.f32(values + i * 4));
        }
        if (s.key < 0 || unsigned(s.key + 1) >= count || s.duration <= 0 || s.end <= s.start)
            throw std::runtime_error("Invalid course animation window");
        for (unsigned i = 0; i < track.meshes.size(); ++i) {
            auto &mesh = track.meshes[i];
            if (!texture || b.u32(mesh.sourceMesh) != material)
                continue;
            if (!assigned.emplace(i, animation.axis).second)
                throw std::runtime_error("Duplicate scroll channel");
            animation.meshes.push_back(i);
            mesh.textureOffset[animation.axis] =
                -float(b.i16(material + 4 + animation.axis * 2)) / animation.resolution;
        }
        track.textureAnimations.push_back(std::move(animation));
    }
}
static void parseTrackTransformAnimations(const Bytes &b, Track &track, bool effect, bool sparseWindow) {
    std::map<uint32_t, unsigned> targets;
    std::set<std::pair<uint32_t, unsigned>> assigned;
    for (const auto p : modelHeader(b).animations) {
        b.check(p, 300);
        const auto flags = b.u32(p + 256), type = flags & 15;
        if (type != 8 && type != 9)
            continue;
        const auto target = b.u32(p + 292), count = b.u32(p + 260);
        const bool acceptedFlags = flags == 0x11000038 || flags == 0x11000039 ||
                                   (effect && (flags == 0x11000018 || flags == 0x11000028 || flags == 0x11000029 ||
                                               flags == 0x11001039));
        if (!acceptedFlags || !target || b.u32(target) != 53349 ||
            (!effect && length(b.vec(target + 76)) != 0) || count < 2 || count > 4096 ||
            !assigned.emplace(target, type).second)
            throw std::runtime_error("Unsupported course transform animation");
        auto found = targets.find(target);
        if (found == targets.end()) {
            CourseAnimationTarget t;
            t.source = target;
            for (unsigned c = 0; c < 4; ++c)
                for (unsigned r = 0; r < 3; ++r)
                    t.local.m[c * 4 + r] = b.f32(target + 28 + (c * 3 + r) * 4);
            found = targets.emplace(target, unsigned(track.animationTargets.size())).first;
            track.animationTargets.push_back(t);
        }
        CourseTransformAnimation a;
        a.source = p;
        a.target = found->second;
        auto &s = a.clock;
        s.flags = flags;
        s.start = b.f32(p + 240);
        s.end = b.f32(p + 244);
        s.duration = b.f32(p + 248);
        s.outsideDuration = b.f32(p + 252);
        s.speed = b.f32(p + 272);
        s.time = b.f32(p + 276);
        s.key = int(b.u32(p + 280));
        a.completionTime = b.f32(p + 264);
        if (effect) {
            s.start = 0;
            s.end = s.duration = s.outsideDuration = b.f32(p + ((flags & 32) ? 268 : 264));
        }
        const auto times = b.u32(p + 284), values = b.u32(p + 288);
        b.check(times, count * 4);
        b.check(values, count * (type == 9 ? 12 : 16));
        for (unsigned i = 0; i < count; ++i) {
            const float time = b.f32(times + i * 4);
            if (!std::isfinite(time) || (i && time <= a.times.back()))
                throw std::runtime_error("Invalid course transform keys");
            a.times.push_back(time);
            if (type == 9)
                a.translations.push_back(b.vec(values + i * 12));
            else
                a.rotations.push_back({b.f32(values + i * 16), b.f32(values + i * 16 + 4),
                                       b.f32(values + i * 16 + 8), b.f32(values + i * 16 + 12)});
        }
        if (s.key < 0 || unsigned(s.key + 1) >= count || !(s.duration > 0) || !(s.end > s.start) ||
            !std::isfinite(s.start)||!std::isfinite(s.end)||!std::isfinite(s.duration)||
            (!sparseWindow&&(s.start < a.times.front() || s.end > a.times.back())))
            throw std::runtime_error("Invalid course transform window");
        track.transformAnimations.push_back(std::move(a));
    }
    track.animatedWorldTransforms.resize(track.transformNodes.size());
    std::vector<bool> animated(track.transformNodes.size());
    for (unsigned i = 0; i < track.transformNodes.size(); ++i) {
        auto &node = track.transformNodes[i];
        const auto target = targets.find(node.source);
        if (target != targets.end())
            node.animationTarget = int(target->second);
        animated[i] = node.animationTarget >= 0 || (node.parent >= 0 && animated[node.parent]);
        const auto local = node.pivotEnabled ? pivotedNodeTransform(node.local, node.pivot) : node.local;
        track.animatedWorldTransforms[i] =
            node.parent < 0 ? local : track.animatedWorldTransforms.at(node.parent) * local;
    }
    for (auto &mesh : track.meshes)
        if (mesh.transformNode >= 0 && !animated[mesh.transformNode])
            mesh.transformNode = -1;
    for (auto &triangle : track.collision)
        if (triangle.transformNode >= 0 && !animated[triangle.transformNode])
            triangle.transformNode = -1;
}
Track parseTrackEffect(const Bytes &b, const Bytes &textures) {
    if (b.u32(0) != 0x50617274 && b.u32(0) != 0x50757070)
        throw std::runtime_error("Expected original track Part/Pupp effect");
    for (auto p : modelHeader(b).animations) {
        const auto type = b.u32(p + 256) & 15;
        if (type != 8 && type != 9 && type != 11 && type != 12)
            throw std::runtime_error("Unsupported track effect animation type");
    }
    auto result = parseScene(b, textures, 0, false, 0, 0, 0, 0, nullptr, true);
    parseSceneMaterials(b, result);
    parseTrackTextureAnimations(b, result, true);
    parseTrackTransformAnimations(b, result, true);
    return result;
}
Track parseReplacementScenery(const Bytes &b, const Bytes &textures, unsigned child) {
    const auto root = b.u32(4);
    if (b.u32(0) != 0x4d6f646c || child > 1 || b.u32(root + 20) != 2)
        throw std::runtime_error("Expected replacement scenery pair");
    auto result = parseScene(b, textures, 0, false, root, child, root, 0, nullptr, true);
    parseSceneMaterials(b, result);
    parseTrackTextureAnimations(b, result, true);
    parseTrackTransformAnimations(b, result, true);
    return result;
}
Track parseFrontendScene(const Bytes &b, const Bytes &textures,bool loadAnimations) {
    if (b.u32(0) != 0x50617274 && b.u32(0) != 0x50757070 && b.u32(0) != 0x4d6f646c)
        throw std::runtime_error("Expected front-end Part/Pupp/Modl scene");
    auto result = parseScene(b, textures, 0, true, 0, 0, 0, 0, nullptr, true);
    parseSceneMaterials(b, result);
    // Retail 0x4461d1 expands each I4 nibble into all four RGBA4444 channels.
    // Hologram combiners use that alpha while supplying their own green RGB.
    // Keep this scoped to the original-material front end: the older generic
    // pod shader still treats intensity textures as opaque RGB.
    std::set<int> converted;
    for (const auto &mesh : result.meshes) {
        const auto material = b.u32(mesh.sourceMesh), descriptor = b.u32(material + 8);
        if (descriptor && mesh.texture >= 0 && b.u16(descriptor + 12) == 1024 &&
            converted.insert(mesh.texture).second) {
            auto &rgba = result.textures.at(mesh.texture).rgba;
            for (size_t p = 0; p < rgba.size(); p += 4)
                rgba[p + 3] = rgba[p];
        }
    }
    // LoadModelIntoScene only registers channels when its fourth argument is set.
    // Shop scenery and upgrade models deliberately retain their authored static pose.
    if(!loadAnimations)return result;
    parseTrackTextureAnimations(b, result, true);
    // Front-end puppets also receive runtime transforms without asset animation
    // channels (holotable platforms/cones). Retain their baked bind mappings.
    std::vector<int> bindings;
    for(const auto &mesh:result.meshes)bindings.push_back(mesh.transformNode);
    // Character joints often stop keying before the shared clip ends. Retail
    // holds their terminal value while the other joints continue animating.
    parseTrackTransformAnimations(b, result, true, true);
    for(unsigned i=0;i<bindings.size();++i)result.meshes[i].transformNode=bindings[i];
    return result;
}
void updateTrackTextureAnimations(Track &track, double dt) {
    for (auto &animation : track.textureAnimations) {
        auto &s = animation.clock;
        if ((s.flags & 0x80000000) || !(s.flags & 0x10000000))
            continue;
        updateOriginalAnimationClock(s, animation.times, dt);
        if (!animation.resolution)
            continue; // Retail's null-texture target guard.
        const float value = originalAnimationScalar(animation.times, animation.values, s.time, s.key);
        const float offset =
            -float(originalTextureScrollOffset(value, animation.resolution)) / animation.resolution;
        for (auto mesh : animation.meshes)
            track.meshes.at(mesh).textureOffset[animation.axis] = offset;
    }
}
static void parseSharedEffectAnimations(const Bytes &b, const Bytes &textures, EnergyBinderAsset &asset) {
    const auto header = modelHeader(b);
    // Scale channels require identity rest transforms. Texture-only channels
    // leave the decoded/baked hierarchy intact (spark49 includes a half turn).
    const bool hasScale = std::any_of(header.animations.begin(), header.animations.end(),
                                     [&](uint32_t p) { return (b.u32(p + 256) & 15) == 10; });
    std::map<uint32_t, std::set<uint32_t>> descendants;
    std::set<uint32_t> stack;
    unsigned nodes = 0;
    std::function<std::set<uint32_t>(uint32_t)> visit = [&](uint32_t node) {
        if (!node || ++nodes > 256 || !stack.insert(node).second)
            throw std::runtime_error("Invalid effect animation graph");
        b.check(node, 28);
        std::set<uint32_t> result{node};
        const auto type = b.u32(node), count = b.u32(node + 20), children = b.u32(node + 24);
        if (type == 53348 || type == 53349) {
            for (unsigned col = 0; col < 4; ++col)
                for (unsigned row = 0; row < 3; ++row)
                    if (hasScale && b.f32(node + 28 + (col * 3 + row) * 4) != float(col == row))
                        throw std::runtime_error("Unsupported effect rest transform");
            if (type == 53349 && length(b.vec(node + 76)) != 0)
                throw std::runtime_error("Unsupported effect pivot");
        }
        if (count > 256)
            throw std::runtime_error("Effect child count limit");
        b.check(children, size_t(count) * 4);
        if (type != 12388)
            for (unsigned i = 0; i < count; ++i) {
                auto child = visit(b.u32(children + i * 4));
                result.insert(child.begin(), child.end());
            }
        stack.erase(node);
        descendants[node] = result;
        return result;
    };
    visit(header.entries.at(0));
    std::map<uint32_t, unsigned> textureCache;
    std::set<unsigned> textureTargets, scaleTargets;
    for (auto pointer : header.animations) {
        const size_t p = pointer;
        b.check(p, 300);
        BinderAnimation animation;
        auto &s = animation.clock;
        s.flags = b.u32(p + 256);
        // The shared asset has ordinary looping channels, without crossfades.
        if (s.flags != 0x11000012 && s.flags != 0x1100001a)
            throw std::runtime_error("Unsupported effect animation flags");
        const bool flipbook = (s.flags & 15) == 2;
        const unsigned count = b.u32(p + 260);
        if (count < 2 || count > 256)
            throw std::runtime_error("Effect key count limit");
        s.start = b.f32(p + 240);
        s.end = b.f32(p + 244);
        s.duration = b.f32(p + 248);
        s.outsideDuration = b.f32(p + 252);
        s.speed = b.f32(p + 272);
        s.time = b.f32(p + 276);
        s.key = int(b.u32(p + 280));
        s.loopTransition = b.f32(p + 220);
        s.transitionDuration = b.f32(p + 224);
        s.transitionFactor = b.f32(p + 228);
        s.transitionKey = int(b.u32(p + 232));
        s.transitionTime = int(b.u32(p + 236));
        const size_t times = b.u32(p + 284), values = b.u32(p + 288), target = b.u32(p + 292);
        if (!times || !values || !target)
            throw std::runtime_error("Missing effect animation data");
        b.check(times, size_t(count) * 4);
        b.check(values, size_t(count) * (flipbook ? 4 : 12));
        for (unsigned i = 0; i < count; ++i) {
            const auto time = b.f32(times + i * 4);
            if (i && time <= animation.times.back())
                throw std::runtime_error("Unsorted effect keys");
            animation.times.push_back(time);
        }
        if (s.start != animation.times.front() || s.end != animation.times.back() ||
            s.duration != s.end - s.start || s.duration <= 0 || s.key < 0 || unsigned(s.key) >= count - 1 ||
            s.time < s.start || s.time > s.end)
            throw std::runtime_error("Invalid effect animation window");
        if (flipbook) {
            std::set<uint32_t> materials;
            for (size_t at = target; b.u32(at); at += 4) {
                if (materials.size() >= 256 || !materials.insert(b.u32(at)).second)
                    throw std::runtime_error("Invalid effect material targets");
            }
            for (auto material : materials) {
                bool found = false;
                for (unsigned i = 0; i < asset.geometry.meshes.size(); ++i)
                    if (b.u32(asset.geometry.meshes[i].sourceMesh) == material) {
                        if (!textureTargets.insert(i).second)
                            throw std::runtime_error("Duplicate effect texture target");
                        animation.meshes.push_back(i);
                        found = true;
                    }
                if (!found)
                    throw std::runtime_error("Unknown effect material target");
            }
            for (unsigned i = 0; i < count; ++i) {
                const auto descriptor = b.u32(values + i * 4);
                if (!descriptor)
                    throw std::runtime_error("Missing effect frame descriptor");
                b.check(descriptor, 64);
                auto found = textureCache.find(descriptor);
                if (found == textureCache.end()) {
                    const auto index = unsigned(asset.geometry.textures.size());
                    asset.geometry.textures.push_back(texture(textures, b.u16(descriptor + 58),
                                                              b.u16(descriptor + 12), b.u16(descriptor + 16),
                                                              b.u16(descriptor + 18)));
                    prepareCourseTexture(asset.geometry.textures.back(), courseTileFlags(b, descriptor),
                                         b.u32(descriptor + 32) != 0);
                    found = textureCache.emplace(descriptor, index).first;
                }
                animation.textureFrames.push_back(found->second);
            }
        } else {
            auto found = descendants.find(uint32_t(target));
            if (found == descendants.end())
                throw std::runtime_error("Unknown effect scale target");
            for (unsigned i = 0; i < asset.geometry.meshes.size(); ++i)
                if (found->second.count(asset.geometry.meshes[i].sourceNode)) {
                    if (!scaleTargets.insert(i).second)
                        throw std::runtime_error("Duplicate effect scale target");
                    animation.meshes.push_back(i);
                }
            for (unsigned i = 0; i < count; ++i)
                animation.scales.push_back(b.vec(values + i * 12));
        }
        if (animation.meshes.empty())
            throw std::runtime_error("Empty effect animation target");
        asset.animations.push_back(std::move(animation));
    }
}
EnergyBinderAsset parseFlameSceneryAsset(const Bytes &b, const Bytes &textures) {
    const auto header = modelHeader(b);
    if (b.u32(0) != 0x50617274 || header.animations.size() != 1 ||
        b.u32(header.animations.front() + 256) != 0x11000012)
        throw std::runtime_error("Expected original looping flame texture asset");
    EnergyBinderAsset asset;
    asset.geometry = parseScene(b, textures, 0, false);
    parseSceneMaterials(b, asset.geometry);
    parseSharedEffectAnimations(b, textures, asset);
    return asset;
}
EnergyBinderAsset parseEnergyBinderAsset(const Bytes &b, const Bytes &textures) {
    const auto header = modelHeader(b);
    if (header.animations.size() != 3)
        throw std::runtime_error("Expected three binder animation channels");
    EnergyBinderAsset asset;
    asset.geometry = parseEnergyBinderGeometry(b, textures);
    if (asset.geometry.meshes.size() != 3)
        throw std::runtime_error("Expected three shared binder meshes");
    const auto root = header.entries.at(0);
    if (b.u32(root) != 53350 || b.u16(root + 28) > 1 || b.u16(root + 30) > 3)
        throw std::runtime_error("Unsupported binder computed node");
    asset.followCamera = b.u16(root + 28) == 1;
    asset.orientation = b.u16(root + 30);
    asset.localUp = b.vec(root + 32);
    for (auto &mesh : asset.geometry.meshes) {
        const auto material = b.u32(mesh.sourceMesh), shader = b.u32(material + 12);
        // Shared binder: (TEXEL0 - 0) * SHADE + 0, texture alpha,
        // then combined passthrough. Standard alpha blend, depth test, no writes.
        if (b.u32(shader + 6) != 0x011f041f || b.u32(shader + 10) != 0x07070701 ||
            b.u32(shader + 14) != 0x1f1f1f00 || b.u32(shader + 18) != 0x07070700 ||
            (b.u32(shader + 24) | b.u32(shader + 28)) != 0xc8104b50)
            throw std::runtime_error("Unsupported binder material combiner");
        // The current shared shader multiplies vertex alpha as well. Binder
        // vertices are opaque, so this is equivalent for this asset only.
        for (const auto &v : mesh.vertices)
            if (v.color[3] != 255)
                throw std::runtime_error("Unsupported binder vertex alpha");
        mesh.translucent = true;
    }
    parseSharedEffectAnimations(b, textures, asset);
    return asset;
}
EnergyBinderAsset parseScrapeAsset(const Bytes &b, const Bytes &textures) {
    auto asset = parseFlameSceneryAsset(b, textures);
    if (asset.geometry.meshes.size() != 1 || asset.animations.size() != 1 ||
        asset.animations[0].textureFrames.size() != 11 ||
        asset.geometry.meshes[0].courseMaterial.mode != 7)
        throw std::runtime_error("Unsupported original spark spray asset");
    const auto channel = modelHeader(b).animations.front();
    const auto values = b.u32(channel + 288);
    std::set<unsigned> converted;
    for (unsigned i = 0; i < asset.animations[0].textureFrames.size(); ++i) {
        const auto descriptor = b.u32(values + i * 4);
        if (b.u16(descriptor + 12) != 1024)
            throw std::runtime_error("Unsupported spark intensity frame");
        const auto texture = asset.animations[0].textureFrames[i];
        if (converted.insert(texture).second) {
            // I4 intensity supplies alpha as well as RGB. The initial static
            // palette texture has a different format and must stay unchanged.
            auto &rgba = asset.geometry.textures.at(texture).rgba;
            for (size_t p = 0; p < rgba.size(); p += 4)
                rgba[p + 3] = rgba[p];
        }
    }
    asset.geometry.meshes[0].lit = false;
    return asset;
}
void updateEnergyBinderAnimation(EnergyBinderAsset &asset, double dt) {
    for (auto &animation : asset.animations) {
        updateOriginalAnimationClock(animation.clock, animation.times, dt);
        if (!animation.textureFrames.empty()) {
            const auto texture =
                animation.textureFrames.at(originalAnimationTextureKey(animation.clock, animation.times));
            for (auto mesh : animation.meshes) {
                asset.geometry.meshes.at(mesh).texture = int(texture);
                asset.geometry.meshes.at(mesh).textureMirror = asset.geometry.textures.at(texture).mirror;
            }
        } else {
            animation.sampledScale = originalAnimationVec3(animation.times, animation.scales,
                                                           animation.clock.time, animation.clock.key);
        }
    }
}
Track parseSmokeAsset(const Bytes &b, const Bytes &textures) {
    const auto header = modelHeader(b);
    if (b.u32(0) != 0x50617274 || header.animations.size() != 1)
        throw std::runtime_error("Expected animated smoke Part asset");
    // 0x426660 dispatches types 2,8,9,10,11,12 only. Type 5 does not
    // dereference its exported (non-relocated) values or target pointers.
    if (b.u32(header.animations[0] + 256) != 0x11000035)
        throw std::runtime_error("Unsupported smoke animation channel");
    auto asset = parseScene(b, textures, 0, true);
    if (asset.meshes.size() != 1)
        throw std::runtime_error("Unsupported smoke mesh count");
    auto &mesh = asset.meshes.front();
    const auto mat = b.u32(mesh.sourceMesh), sh = b.u32(mat + 12), tex = b.u32(mat + 8);
    if (b.u32(sh + 6) != 0x031f011f || b.u32(sh + 10) != 0x03070107 || b.u32(sh + 14) != 0x1f1f1f00 ||
        b.u32(sh + 18) != 0x00070407 || (b.u32(sh + 24) | b.u32(sh + 28)) != 0x0c184950)
        throw std::runtime_error("Unsupported smoke combiner");
    mesh.translucent = true;
    mesh.effect.part = 0;
    mesh.effect.smoke = true;
    mesh.effect.colour =
        mesh.effect.initialColour = {b.u8(sh + 34) / 255.f, b.u8(sh + 35) / 255.f, b.u8(sh + 36) / 255.f};
    mesh.effect.alpha = mesh.effect.initialAlpha = b.u8(sh + 37) / 255.f;
    for (unsigned axis = 0; axis < 2; ++axis) {
        mesh.effect.resolution[axis] = b.i16(tex + 4 + axis * 2);
        mesh.effect.offset[axis] = mesh.effect.initialOffset[axis] = b.i16(mat + 4 + axis * 2);
        if (mesh.effect.resolution[axis] <= 0)
            throw std::runtime_error("Invalid smoke texture resolution");
    }
    return asset;
}
FireballAsset parseFireballAsset(const Bytes &b, const Bytes &textures) {
    const auto header = modelHeader(b);
    if (b.u32(0) != 0x50617274 || header.animations.size() != 8)
        throw std::runtime_error("Expected eight-channel fireball Part asset");
    FireballAsset asset;
    std::array<uint32_t, 60> targets{};
    for (unsigned i = 0; i < 8; ++i) {
        auto &ch = asset.channels[i];
        const size_t p = header.animations[i];
        b.check(p, 300);
        const auto flags = b.u32(p + 256), count = b.u32(p + 260);
        if ((flags != 0x11000029 && flags != 0x11000018) || count < 2 || count > 256)
            throw std::runtime_error("Unsupported fireball channel");
        const size_t target = b.u32(p + 292), times = b.u32(p + 284), values = b.u32(p + 288);
        if (!target || b.u32(target) != 53349 ||
            std::find(targets.begin(), targets.end(), target) != targets.end())
            throw std::runtime_error("Invalid fireball animation target");
        targets[i] = uint32_t(target);
        for (unsigned c = 0; c < 4; ++c)
            for (unsigned r = 0; r < 3; ++r)
                ch.rest.m[c * 4 + r] = b.f32(target + 28 + (c * 3 + r) * 4);
        if (length(b.vec(target + 76)) != 0)
            throw std::runtime_error("Unsupported fireball pivot");
        ch.clock.flags = flags;
        ch.clock.speed = b.f32(p + 272);
        ch.clock.time = b.f32(p + 276);
        ch.clock.key = int(b.u32(p + 280));
        ch.clock.start = 0;
        ch.clock.end = ch.clock.duration = ch.clock.outsideDuration = b.f32(p + ((flags & 32) ? 268 : 264));
        ch.completionTime = b.f32(p + 264);
        if (ch.clock.duration <= 0 || ch.completionTime <= 0 || ch.clock.key != 0 || ch.clock.time != 0)
            throw std::runtime_error("Invalid fireball initial clock");
        for (unsigned k = 0; k < count; ++k) {
            float time = b.f32(times + k * 4);
            if (k && time <= ch.times.back())
                throw std::runtime_error("Unsorted fireball keys");
            ch.times.push_back(time);
            if ((flags & 15) == 9)
                ch.translations.push_back(b.vec(values + k * 12));
            else {
                std::array<float, 4> value;
                for (unsigned axis = 0; axis < 4; ++axis)
                    value[axis] = b.f32(values + k * 16 + axis * 4);
                ch.rotations.push_back(value);
            }
        }
        if (ch.times.front() != 0 || ch.times.back() != ch.clock.duration)
            throw std::runtime_error("Invalid fireball key window");
        if (!ch.rotations.empty())
            for (unsigned c = 0; c < 3; ++c)
                for (unsigned r = 0; r < 3; ++r)
                    if (ch.rest.m[c * 4 + r] != float(c == r))
                        throw std::runtime_error("Unsupported fireball rotation basis");
    }
    asset.geometry = parseScene(b, textures, 0, true, 0, 0, 0, 0, &targets);
    if (asset.geometry.meshes.size() != 40)
        throw std::runtime_error("Incomplete fireball instances");
    std::vector<uint32_t> groups;
    for (auto &mesh : asset.geometry.meshes) {
        auto it = std::find(groups.begin(), groups.end(), mesh.sourceMesh);
        if (it == groups.end()) {
            groups.push_back(mesh.sourceMesh);
            it = groups.end() - 1;
        }
        asset.meshGroups.push_back(unsigned(it - groups.begin()));
        // Preserve authored vertex bytes: the material chosen at spawn decides
        // whether RGB is tint or lighting normals.
        const auto vb = b.u32(mesh.sourceMesh + 52);
        for (size_t i = 0; i < mesh.vertices.size(); ++i)
            for (unsigned c = 0; c < 4; ++c)
                mesh.vertices[i].color[c] = b.u8(vb + i * 16 + 12 + c);
    }
    if (groups.size() != 5)
        throw std::runtime_error("Expected five shared debris meshes");
    return asset;
}
std::vector<unsigned> appendFireballMaterials(FireballAsset &asset, const Bytes &source,
                                              const Bytes &textures, unsigned rootEntry) {
    const auto header = modelHeader(source);
    if (rootEntry >= header.entries.size())
        throw std::runtime_error("Missing debris material source");
    std::vector<uint32_t> descriptors, materials;
    std::set<uint32_t> stack;
    unsigned visits = 0;
    std::function<void(uint32_t)> visit = [&](uint32_t node) {
        if (!node || materials.size() >= 10)
            return;
        if (++visits > 100000 || stack.size() >= 128 || !stack.insert(node).second)
            throw std::runtime_error("Invalid debris material tree");
        source.check(node, 28);
        const auto kind = source.u32(node), count = source.u32(node + 20), children = source.u32(node + 24);
        if (count > 100000)
            throw std::runtime_error("Debris source child limit");
        source.check(children, size_t(count) * 4);
        for (unsigned i = 0; i < count && materials.size() < 10; ++i) {
            const auto child = source.u32(children + i * 4);
            if (!child)
                continue;
            if (kind == 0x3064) {
                const auto mat = source.u32(child), tex = mat ? source.u32(mat + 8) : 0;
                if (tex && std::find(descriptors.begin(), descriptors.end(), tex) == descriptors.end()) {
                    descriptors.push_back(tex);
                    materials.push_back(mat);
                }
            } else if (kind & 0x4000)
                visit(child);
        }
        stack.erase(node);
    };
    visit(header.entries[rootEntry]);
    std::vector<unsigned> result;
    for (auto mat : materials) {
        FireballAsset::Material entry;
        const auto flags = source.u32(mat), tex = source.u32(mat + 8);
        entry.visibleFaces = flags & 8 ? 1 : flags & 0x40 ? 2 : 3;
        entry.effect.debris = true;
        entry.effect.debrisLit = (flags & 0x11) != 0;
        for (unsigned axis = 0; axis < 2; ++axis) {
            entry.effect.resolution[axis] = source.i16(tex + 4 + axis * 2);
            entry.effect.offset[axis] = source.i16(mat + 4 + axis * 2);
            if (entry.effect.resolution[axis] <= 0)
                throw std::runtime_error("Invalid debris texture resolution");
        }
        const auto id = source.u16(tex + 58);
        if (id != 65535) {
            entry.texture = int(asset.geometry.textures.size());
            asset.geometry.textures.push_back(
                texture(textures, id, source.u16(tex + 12), source.u16(tex + 16), source.u16(tex + 18)));
            prepareCourseTexture(asset.geometry.textures.back(), courseTileFlags(source, tex),
                                 source.u32(tex + 32) != 0);
            entry.textureMirror = asset.geometry.textures.back().mirror;
        }
        result.push_back(unsigned(asset.materials.size()));
        asset.materials.push_back(entry);
    }
    return result;
}
Bytes mergeAlternateModel(const Bytes &primary, const Bytes &alternate, const Bytes &mask) {
    if (primary.u32(0) != 0x506f6464 || alternate.u32(0) != 0x4d416c74)
        throw std::runtime_error("Expected Podd/MAlt pair");
    auto mainHeader = modelHeader(primary), altHeader = modelHeader(alternate);
    if (mainHeader.entries.size() != altHeader.entries.size() ||
        mainHeader.alternate.size() != altHeader.alternate.size())
        throw std::runtime_error("Mismatched alternate model tables");
    if (primary.data.size() + alternate.data.size() > 256 * 1024 * 1024)
        throw std::runtime_error("Combined model size limit");
    Bytes combined = primary;
    size_t base = (primary.data.size() + 3) & ~size_t(3);
    combined.data.resize(base);
    combined.data.insert(combined.data.end(), alternate.data.begin(), alternate.data.end());
    size_t words = alternate.data.size() / 4;
    mask.check(0, ((words + 31) / 32) * 4);
    // Relocate only words marked by the original model's pointer bitmap. Texture
    // references tagged 0x0Axxxxxx are IDs, not offsets into the alternate model.
    for (size_t i = 0; i < words; ++i) {
        if (!(mask.u32((i / 32) * 4) & (1u << (31 - i % 32))))
            continue;
        uint32_t value = alternate.u32(i * 4);
        if (!value || (value & 0xff000000) == 0x0a000000)
            continue;
        if (value > alternate.data.size())
            throw std::runtime_error("Alternate pointer out of bounds");
        writeBE(combined, base + i * 4, uint32_t(base) + value);
    }
    // Original FixupAltNodePointers, VA 0x00448c70: non-null alternate header
    // entries override the primary; AltN pairs point to destination slots and nodes.
    for (size_t i = 0; i < altHeader.entries.size(); ++i)
        if (altHeader.entries[i])
            writeBE(combined, 4 + i * 4, uint32_t(base) + altHeader.entries[i]);
    for (size_t i = 0; i < mainHeader.alternate.size(); ++i) {
        primary.check(mainHeader.alternate[i], 4);
        if (altHeader.alternate[i] >= alternate.data.size())
            throw std::runtime_error("Alternate node out of bounds");
        writeBE(combined, mainHeader.alternate[i], uint32_t(base) + altHeader.alternate[i]);
    }
    return combined;
}
} // namespace rq
