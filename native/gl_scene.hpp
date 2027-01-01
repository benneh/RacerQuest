// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <cstring>
#include <GLES3/gl3.h>
#include <openxr/openxr.h>
namespace rq {
static Mat4 projection(XrFovf f, float far = 1500) {
    float l = std::tan(f.angleLeft), r = std::tan(f.angleRight), b = std::tan(f.angleDown),
          t = std::tan(f.angleUp), n = .03f;
    Mat4 m;
    std::fill(m.m, m.m + 16, 0.f);
    m.m[0] = 2 / (r - l);
    m.m[5] = 2 / (t - b);
    m.m[8] = (r + l) / (r - l);
    m.m[9] = (t + b) / (t - b);
    m.m[10] = -(far + n) / (far - n);
    m.m[11] = -1;
    m.m[14] = -2 * far * n / (far - n);
    return m;
}
// Sky follows eye translation at infinity; preserve orientation, including roll.
static Mat4 courseSkyView(Mat4 camera, XrFovf fov, float sceneScale) {
    camera.m[12] = camera.m[13] = camera.m[14] = 0;
    Mat4 scale;
    scale.m[0] = scale.m[5] = scale.m[10] = sceneScale;
    return projection(fov, 75000 * sceneScale) * inverseRigid(camera) * scale;
}
static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        throw std::runtime_error(log);
    }
    return s;
}
static GLuint program() {
    const char *vs = R"(#version 300 es
precision highp float;
layout(location=0) in vec3 position;layout(location=1) in vec2 uv;layout(location=2) in vec4 color;layout(location=3) in vec3 normal;layout(location=4) in float referencePart;
uniform mat4 mvp;uniform mat4 referenceTransform;uniform mat3 normalMatrix;uniform mat3 referenceNormal;uniform bool frontendCrop;uniform vec4 frontendRect;out vec2 texUV;out vec4 tint;out vec3 surfaceNormal;out highp float fogDepth;
void main(){gl_Position=mvp*(referencePart>0.5?referenceTransform*vec4(position,1.0):vec4(position,1.0));fogDepth=gl_Position.w;texUV=frontendCrop?mix(frontendRect.xy,frontendRect.zw,uv):uv;tint=color;surfaceNormal=normalMatrix*(referencePart>0.5?referenceNormal*normal:normal);})";
    const char *fs = R"(#version 300 es
precision mediump float;in highp vec2 texUV;in vec4 tint;in vec3 surfaceNormal;in highp float fogDepth;uniform bool fogEnabled;uniform highp vec2 fogRange;uniform vec3 fogColour;uniform bool meshLighting;uniform vec3 lightAmbient;uniform vec3 lightColour;uniform vec3 lightDirection;uniform vec3 secondaryLightColour;uniform vec3 secondaryLightDirection;uniform sampler2D image;uniform float sceneBrightness;uniform bool translucent;uniform int podEffect;uniform float effectAlpha;uniform vec3 effectColour;uniform vec2 effectUV;uniform vec2 sceneUV;uniform float panelSlide;uniform vec2 textureMirror;uniform int courseMode;uniform bool courseCutout;uniform vec3 coursePrimitive;uniform float courseAlpha;uniform float gloss;uniform vec3 glossHalf;out vec4 frag;
void main(){vec3 illumination=vec3(1);if(meshLighting){float n=length(surfaceNormal);vec3 normal=surfaceNormal/max(n,0.0001);illumination=lightAmbient+lightColour*max(dot(lightDirection,normal),0.0)+secondaryLightColour*max(dot(secondaryLightDirection,normal),0.0);}vec4 shade=vec4(tint.rgb*illumination,tint.a);if(panelSlide>0.0 && texUV.y+panelSlide>1.0)discard;vec4 texel=texture(image,texUV/(vec2(1)+textureMirror)+sceneUV+vec2(0,panelSlide)+(podEffect>0?effectUV:vec2(0)));if(courseMode>0){frag=courseMode==1?shade:vec4(texel.rgb*shade.rgb,courseMode==3||courseMode==6?texel.a:courseMode==5?texel.a*courseAlpha:shade.a);if(courseMode==4||courseMode==6)frag.rgb*=coursePrimitive;if(courseMode==7)frag=vec4(coursePrimitive,texel.a*courseAlpha);if(courseMode==8||courseMode==9)frag=vec4(coursePrimitive*(courseMode==9?shade.rgb:vec3(1)),texel.a*shade.a*courseAlpha);if(courseMode==10)frag=vec4(coursePrimitive,shade.a*courseAlpha);if(courseMode==11)frag=texel*vec4(coursePrimitive,courseAlpha);if(courseMode==12)frag=vec4(coursePrimitive,(1.0-texel.a)*courseAlpha);if(courseCutout){if(frag.a<0.5)discard;frag.a=1.0;}}else{frag=podEffect==2?vec4(effectColour,(1.0-texel.a)*effectAlpha*tint.a):podEffect==3?texel*vec4(effectColour,effectAlpha*tint.a):texel*(podEffect==4?vec4(illumination,tint.a):podEffect==1?vec4(1,1,1,effectAlpha):shade);if(!translucent && frag.a<0.3)discard;}if(gloss>0.0)frag.rgb+=vec3(gloss*pow(max(dot(normalize(surfaceNormal),glossHalf),0.0),24.0));if(fogEnabled)frag.rgb=mix(frag.rgb,fogColour,clamp((fogDepth-fogRange.x)/(fogRange.y-fogRange.x),0.0,1.0));frag.rgb*=sceneBrightness;})";
    GLuint v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs), p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok)
        throw std::runtime_error("Shader link failed");
    return p;
}
struct SceneFog {
    GLint enabled = -1, range = -1, colour = -1;
    bool active = false;
    int lastEnabled = -1;
    void init(GLuint shader) {
        enabled = glGetUniformLocation(shader, "fogEnabled");
        range = glGetUniformLocation(shader, "fogRange");
        colour = glGetUniformLocation(shader, "fogColour");
        lastEnabled = -1;
        set({});
    }
    void set(const CourseFog &fog, float unitsToMeters = 1) {
        active = fog.enabled && fog.end > fog.start;
        if (active) {
            glUniform2f(range, fog.start * unitsToMeters, fog.end * unitsToMeters);
            glUniform3f(colour, fog.colour.x, fog.colour.y, fog.colour.z);
        }
        apply(true);
    }
    void apply(bool allowed) {
        const int next = active && allowed;
        if (next != lastEnabled) {
            glUniform1i(enabled, next);
            lastEnabled = next;
        }
    }
};
struct GpuMesh {
    bool sharedVertices = false;
    Mat4 referenceTransform;
    std::shared_ptr<const CollisionPath> visualPath;
    bool lit = false;
    std::array<float, 2> textureMirror{};
    bool sky = false;
    CourseMaterial courseMaterial;
    std::array<float, 2> textureOffset{};
    GLuint vao = 0, vbo = 0, ibo = 0;
    GLsizei count = 0;
    int texture = -1;
    Vec3 center;
    float radius = 0;
    bool translucent = false;
    int transformNode = -1;
    Mat4 inverseBind, animationTransform;
    PodEffectMaterial effect;
    uint8_t visibleFaces = 3;
};
static void setCourseMeshTransform(GpuMesh &gpu, const Mesh &source, const Mat4 &world) {
    gpu.animationTransform = gameTransformToVR(world * source.inverseBind);
    gpu.center = gpu.animationTransform.point(source.center);
    // Conservative stretch bound for nonuniformly scaled ancestors.
    float columns = 0, rows = 0;
    for (unsigned c = 0; c < 3; ++c) {
        float column = 0, row = 0;
        for (unsigned r = 0; r < 3; ++r) {
            column += std::abs(gpu.animationTransform.m[c * 4 + r]);
            row += std::abs(gpu.animationTransform.m[r * 4 + c]);
        }
        columns = std::max(columns, column);
        rows = std::max(rows, row);
    }
    gpu.radius = source.radius * std::sqrt(columns * rows);
}
static void setAnimatedMeshTransform(GpuMesh &gpu, const Mesh &source, const std::vector<Mat4> &world) {
    if (source.transformNode >= 0)
        setCourseMeshTransform(gpu, source, world.at(source.transformNode));
    else {
        gpu.animationTransform = {};
        gpu.center = source.center;
        gpu.radius = source.radius;
    }
    if (!source.sharedVertices)
        return;
    const auto reference = source.referenceTransformNode < 0 ? Mat4{} :
        gameTransformToVR(world.at(source.referenceTransformNode) * source.referenceInverseBind);
    gpu.referenceTransform = inverseAffine(gpu.animationTransform) * reference;
    gpu.center = {};
    for (const auto &vertex : source.vertices)
        gpu.center = gpu.center + (vertex.referencePart > .5f ? reference : gpu.animationTransform).point(vertex.p);
    if (!source.vertices.empty())
        gpu.center = gpu.center * (1.f / source.vertices.size());
    gpu.radius = 0;
    for (const auto &vertex : source.vertices)
        gpu.radius = std::max(gpu.radius, length(
            (vertex.referencePart > .5f ? reference : gpu.animationTransform).point(vertex.p) - gpu.center));
}
static GpuMesh upload(const Mesh &m) {
    GpuMesh g;
    g.sharedVertices = m.sharedVertices;
    g.visualPath = m.visualPath;
    g.lit = m.lit;
    g.textureMirror = m.textureMirror;
    g.sky = m.sky;
    g.courseMaterial = m.courseMaterial;
    g.textureOffset = m.textureOffset;
    g.count = GLsizei(m.indices.size());
    g.texture = m.texture;
    g.center = m.center;
    g.radius = m.radius;
    g.translucent = m.translucent;
    g.transformNode = m.transformNode;
    g.inverseBind = m.inverseBind;
    g.effect = m.effect;
    g.visibleFaces = m.visibleFaces;
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, m.vertices.size() * sizeof(Vertex), m.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.indices.size() * 4, m.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, p));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, u));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void *)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, normal));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, referencePart));
    return g;
}
// Shared lighting state for the live renderer and offscreen previews.
struct SceneLighting {
    GLint enabled = -1, normal = -1, ambient = -1, colour = -1, direction = -1;
    GLint secondaryColour = -1, secondaryDirection = -1;
    int lastEnabled = -1;
    RenderLight lastLight;
    bool hasLight = false;
    GLint reference = -1, referenceNormal = -1;
    bool hadReference = true, hasNormal = false;
    Mat4 lastWorld;
    void set(const RenderLight &light = {}) {
        const auto same = [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
        if (!hasLight || !same(lastLight.ambient, light.ambient))
            glUniform3f(ambient, light.ambient.x, light.ambient.y, light.ambient.z);
        if (!hasLight || !same(lastLight.colour, light.colour))
            glUniform3f(colour, light.colour.x, light.colour.y, light.colour.z);
        if (!hasLight || !same(lastLight.direction, light.direction))
            glUniform3f(direction, light.direction.x, light.direction.y, light.direction.z);
        if (!hasLight || !same(lastLight.secondaryColour, light.secondaryColour))
            glUniform3f(secondaryColour, light.secondaryColour.x, light.secondaryColour.y,
                        light.secondaryColour.z);
        if (!hasLight || !same(lastLight.secondaryDirection, light.secondaryDirection))
            glUniform3f(secondaryDirection, light.secondaryDirection.x, light.secondaryDirection.y,
                        light.secondaryDirection.z);
        lastLight = light;
        hasLight = true;
    }
    void init(GLuint shader) {
        enabled = glGetUniformLocation(shader, "meshLighting");
        normal = glGetUniformLocation(shader, "normalMatrix");
        ambient = glGetUniformLocation(shader, "lightAmbient");
        colour = glGetUniformLocation(shader, "lightColour");
        direction = glGetUniformLocation(shader, "lightDirection");
        secondaryColour = glGetUniformLocation(shader, "secondaryLightColour");
        secondaryDirection = glGetUniformLocation(shader, "secondaryLightDirection");
        reference = glGetUniformLocation(shader, "referenceTransform");
        referenceNormal = glGetUniformLocation(shader, "referenceNormal");
        hadReference = true;
        hasNormal = false;
        hasLight = false;
        set();
        lastEnabled = -1;
    }
    void apply(const GpuMesh &mesh, const Mat4 &world = {}) {
        if (mesh.sharedVertices || hadReference) {
            const Mat4 transform = mesh.sharedVertices ? mesh.referenceTransform : Mat4{};
            glUniformMatrix4fv(reference, 1, GL_FALSE, transform.m);
            const auto inverse = inverseAffine(transform);
            const float matrix[] = {inverse.m[0], inverse.m[4], inverse.m[8], inverse.m[1], inverse.m[5],
                                    inverse.m[9], inverse.m[2], inverse.m[6], inverse.m[10]};
            glUniformMatrix3fv(referenceNormal, 1, GL_FALSE, matrix);
            hadReference = mesh.sharedVertices;
        }
        const bool lit = mesh.effect.debris ? mesh.effect.debrisLit
                         : mesh.effect.part >= 0 || mesh.effect.smoke || mesh.effect.plume ? false
                                                                                           : mesh.lit;
        if (int(lit) != lastEnabled) {
            glUniform1i(enabled, lit);
            lastEnabled = lit;
        }
        // Pieces of one pod part share their placement, so skip repeated uploads.
        if (lit && (!hasNormal || std::memcmp(lastWorld.m, world.m, sizeof(world.m)))) {
            lastWorld = world;
            hasNormal = true;
            const auto inverse = inverseAffine(world);
            const float matrix[] = {inverse.m[0], inverse.m[4], inverse.m[8], inverse.m[1], inverse.m[5],
                                    inverse.m[9], inverse.m[2], inverse.m[6], inverse.m[10]};
            glUniformMatrix3fv(normal, 1, GL_FALSE, matrix);
        }
    }
};
static void destroy(GpuMesh &g) {
    glDeleteVertexArrays(1, &g.vao);
    glDeleteBuffers(1, &g.vbo);
    glDeleteBuffers(1, &g.ibo);
    g = {};
}
inline bool hasGlExtension(const char *name) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto *found = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
        if (found && std::string(found) == name)
            return true;
    }
    return false;
}
inline void uploadHdLevels(const HdTexture &hd) {
    constexpr GLenum astc4x4 = 0x93B0, decodePrecision = 0x8F69;
    static const bool eightBitDecode = hasGlExtension("GL_EXT_texture_compression_astc_decode_mode");
    if (eightBitDecode)
        glTexParameteri(GL_TEXTURE_2D, decodePrecision, GL_RGBA8);
    for (unsigned i = 0; i < hd.levelCount(); ++i) {
        const auto level = hd.level(i);
        glCompressedTexImage2D(GL_TEXTURE_2D, GLint(i), astc4x4, level.width, level.height, 0,
                               GLsizei(level.blocks.size()), level.blocks.data());
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(hd.levelCount() - 1));
    if (hd.alphaFromIntensity)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_RED);
}
static GLuint uploadTexture(const Texture &t, bool mipmap = true) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    static const bool astc = hasGlExtension("GL_KHR_texture_compression_astc_ldr");
    const bool hd = t.hd && astc;
    if (hd)
        uploadHdLevels(*t.hd);
    else
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t.width, t.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, t.clampS ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, t.clampT ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    if (mipmap && !hd)
        glGenerateMipmap(GL_TEXTURE_2D);
    return tex;
}
} // namespace rq
