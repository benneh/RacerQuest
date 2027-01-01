#pragma once
#include "course_regions.hpp"
#include "course_environment.hpp"
#include "collision_filter.hpp"
#include "course_material.hpp"
#include "hd_textures.hpp"
#include "math.hpp"
#include "light_streak.hpp"
#include "model_animation.hpp"
#include "route.hpp"
#include "terrain_lighting.hpp"
#include "track_triggers.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
namespace rq {
struct Bytes {
    std::vector<uint8_t> data;
    explicit Bytes(std::vector<uint8_t> v = {}) : data(std::move(v)) {}
    static Bytes read(const std::string &path);
    void check(size_t at, size_t n) const;
    uint8_t u8(size_t at) const;
    uint16_t u16(size_t at) const;
    uint32_t u32(size_t at) const;
    int16_t i16(size_t at) const {
        return static_cast<int16_t>(u16(at));
    }
    float f32(size_t at) const;
    Vec3 vec(size_t at) const {
        return {f32(at), f32(at + 4), f32(at + 8)};
    }
    Bytes asset(unsigned index, unsigned items, unsigned item) const;
};
struct Vertex {
    Vec3 p;
    float u = 0, v = 0;
    uint8_t color[4] = {255, 255, 255, 255};
    Vec3 normal;
    float referencePart = 0; // Original shared-vertex prefix uses the referenced mesh's transform.
};
struct Texture {
    int width = 1, height = 1;
    std::vector<uint8_t> rgba = {255, 255, 255, 255};
    bool clampS = false, clampT = false;
    std::array<float, 2> mirror{};
    std::shared_ptr<HdTexture> hd; // Optional replacement for the GPU copy only.
};
struct PodEffectMaterial {
    int part = -1;
    bool animated = false;
    bool plume = false;
    bool smoke = false;
    bool debris = false, debrisLit = false;
    Vec3 colour{1, 1, 1}, initialColour{1, 1, 1};
    float alpha = 1, initialAlpha = 1;
    std::array<int16_t, 2> resolution{}, offset{}, initialOffset{};
};
struct Mesh {
    bool sharedVertices = false;
    int referenceTransformNode = -1;
    Mat4 referenceInverseBind;
    // Visual traversal includes the root; collision traversal deliberately does not.
    std::shared_ptr<const CollisionPath> visualPath;
    bool lit = false;
    std::array<float, 2> textureMirror{};
    bool sky = false;
    CourseMaterial courseMaterial;
    std::array<float, 2> textureOffset{};
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    int texture = -1;
    Vec3 center;
    float radius = 0;
    uint32_t sourceNode = 0, sourceMesh = 0, sourceShader = 0;
    int transformNode = -1;
    Mat4 inverseBind;
    PodEffectMaterial effect;
    bool pilotPart = false; // Descendant of Podd pilot header 59, including nested mesh groups.
    bool translucent = false;
    uint8_t visibleFaces = 3; // Render front/back bits, independent of collision filtering.
};
struct SplinePoint {
    Vec3 p, in, out;
    int next = -1;
};
struct CollisionTriangle {
    Vec3 a, b, c;
    uint32_t surfaceFlags = 0;
    uint8_t acceptedFaces = 3; // bit 0: front, bit 1: back; original material bits 0x8/0x40.
    uint16_t behaviorFlags = 0;
    uint32_t meshId = 0, clearCollisionFlags = 0, setCollisionFlags = 0;
    std::shared_ptr<const CollisionPath> collisionPath;
    // Keep collision-space precision; rendering's .01 scale loses low bits.
    std::array<Vec3, 3> gameVertices{};
    bool hasGameVertices = false;
    int transformNode = -1;
    Mat4 inverseBind;
};
struct ModelTransformNode {
    int parent = -1, header = -1;
    Mat4 local;
    uint32_t source = 0;
    int animationTarget = -1;
    Vec3 pivot;
    bool pivotEnabled = false;
};
inline Mat4 pivotedNodeTransform(Mat4 local, Vec3 pivot) {
    local.m[12] += pivot.x - (local.m[0]*pivot.x + local.m[4]*pivot.y + local.m[8]*pivot.z);
    local.m[13] += pivot.y - (local.m[1]*pivot.x + local.m[5]*pivot.y + local.m[9]*pivot.z);
    local.m[14] += pivot.z - (local.m[2]*pivot.x + local.m[6]*pivot.y + local.m[10]*pivot.z);
    return local;
}
struct CourseAnimationTarget {
    uint32_t source = 0;
    Mat4 local;
};
struct CourseTransformAnimation {
    float completionTime = 0;
    uint32_t source = 0;
    unsigned target = 0;
    ModelAnimationClock clock;
    std::vector<float> times;
    std::vector<Vec3> translations;
    std::vector<std::array<float, 4>> rotations;
};
struct TextureScrollAnimation {
    float completionTime = 0;
    uint32_t source = 0;
    ModelAnimationClock clock;
    std::vector<float> times, values;
    std::vector<unsigned> meshes;
    unsigned axis = 0;
    int resolution = 0;
};
struct Track {
    LightStreakPoints lightStreaks;
    std::unordered_map<uint32_t, SceneNodeFlags> nodeFlags;
    std::unordered_map<uint32_t, std::vector<uint32_t>> nodeChildren;
    std::unordered_map<uint32_t, std::array<Vec3, 2>> nodeFirstMeshBounds;
    std::vector<uint32_t> triggerInitializationHeads;
    std::unordered_map<uint32_t, TrackTrigger> triggers;
    std::unordered_map<uint32_t, uint32_t> meshTriggerHeads;
    std::unordered_map<uint32_t, TerrainLightBinding> terrainLights;
    std::unordered_map<uint32_t, CourseRegionBinding> terrainRegions;
    std::unordered_map<uint32_t, CourseEnvironmentBinding> terrainEnvironment;
    std::vector<CourseTransformAnimation> transformAnimations;
    std::vector<CourseAnimationTarget> animationTargets;
    std::vector<Mat4> animatedWorldTransforms;
    bool animationMirrored = false;
    std::vector<TextureScrollAnimation> textureAnimations;
    std::vector<Mesh> meshes;
    std::vector<Texture> textures;
    std::vector<SplinePoint> spline;
    Route route;
    std::vector<CollisionTriangle> collision;
    size_t triangles = 0;
    std::vector<ModelTransformNode> transformNodes;
};
Track loadTrack(const std::string &dataDirectory, unsigned model = 115, unsigned spline = 74);
Track parseTrack(const Bytes &model, const Bytes &textures, const Bytes &spline);
void updateTrackTextureAnimations(Track &track, double dt);
// Shared world transforms for rendering and collision; original game coordinates.
void updateTrackTransformAnimations(Track &track, double dt);
// Original planet effect models, using their own authored materials and clocks.
Track parseTrackEffect(const Bytes &model, const Bytes &textures);
Track parseReplacementScenery(const Bytes &model, const Bytes &textures, unsigned child);
void restartTrackEffect(Track &effect);
void stopTrackEffect(Track &effect);
bool trackEffectDone(const Track &effect);
// Static geometry of original shared Modl 146; animation/material evaluation is separate.
Track parseEnergyBinderGeometry(const Bytes &model, const Bytes &textures);
struct BinderAnimation {
    ModelAnimationClock clock;
    std::vector<float> times;
    std::vector<unsigned> meshes;
    std::vector<unsigned> textureFrames;
    std::vector<Vec3> scales;
    Vec3 sampledScale{1, 1, 1};
};
struct EnergyBinderAsset {
    Track geometry;
    std::vector<BinderAnimation> animations;
    Vec3 localUp;
    unsigned orientation = 0;
    bool followCamera = false;
};
// Decodes the shared binder's supported texture and scale channels. Billboard
// orientation and material blending are renderer responsibilities.
EnergyBinderAsset parseEnergyBinderAsset(const Bytes &model, const Bytes &textures);
// Texture-only animated scenery uses the same channel container, without binder
// orientation or per-channel scale behavior.
EnergyBinderAsset parseFlameSceneryAsset(const Bytes &model, const Bytes &textures);
EnergyBinderAsset parseScrapeAsset(const Bytes &model, const Bytes &textures);
// Shared Part 147. Its type-5 animation is inert in retail's animation dispatcher;
// smoke motion, colour and texture scroll are driven by the Smok object instead.
Track parseSmokeAsset(const Bytes &model, const Bytes &textures);
struct FireballChannel {
    ModelAnimationClock clock;
    float completionTime = 0;
    Mat4 rest;
    std::vector<float> times;
    std::vector<Vec3> translations;
    std::vector<std::array<float, 4>> rotations;
};
struct FireballAsset {
    Track geometry;
    std::array<FireballChannel, 8> channels;
    struct Material {
        int texture = -1;
        uint8_t visibleFaces = 3;
        PodEffectMaterial effect;
        std::array<float, 2> textureMirror{};
    };
    std::vector<Material> materials;
    std::vector<unsigned> meshGroups;
};
FireballAsset parseFireballAsset(const Bytes &model, const Bytes &textures);
// Retail source-tree traversal, ten entries maximum, deduplicated by texture descriptor.
std::vector<unsigned> appendFireballMaterials(FireballAsset &asset, const Bytes &source,
                                              const Bytes &textures, unsigned rootEntry);
// Updates material texture references and per-channel scales without allocating
// or modifying geometry. Call once per simulation frame, shared by both eyes.
void updateEnergyBinderAnimation(EnergyBinderAsset &asset, double dt);
Route parseRoute(const Bytes &spline);
// Detailed pod components remain separate so the original animation transforms can
// place the right engine, left engine and cockpit independently.
// Where the HOTAS levers pivot, in cockpit game coordinates: left, right.
struct ThrottleMount {
    std::array<Vec3, 2> pivot{};
    bool console = true; // False when they stand on the pod's own handles.
};
struct PodModel {
    float scrapeWidth = 2;
    std::array<bool, 5> partNodes{}; // Original node presence, including empty nodes.
    Track rightEngine, leftEngine, cockpit;
    Track reflectionCockpit; // Original exterior, retained before VR seat changes.
    Track rightSecondaryEngine, leftSecondaryEngine;
    // Headers 10..13, in primary right/left, secondary right/left order.
    // Their root transforms are replaced by originalPodCableTransform at runtime.
    std::array<Track, 4> cables;
    // Original detailed-pod headers62..64, projected by hover pads1..3.
    std::array<Track,3> shadows;
    struct Plume {
        Track geometry;
        Vec3 localUp;
        unsigned orientation = 0;
        bool followCamera = false;
    };
    std::array<Plume, 2> plumes;
    Vec3 seatedEye;
    float seatLift = .4f;
    ThrottleMount throttles;
};
float readPodScrapeWidth(const Bytes &model);
bool readOriginalFirstMeshBounds(const Bytes &model,uint32_t root,std::array<Vec3,2> &bounds,
                                 const Mat4 *rootTransform=nullptr);
struct OpponentModel {
    std::array<Track, 2> lod;
};
OpponentModel parseOpponentModel(const Bytes &model, const Bytes &textures);
OpponentModel loadOpponentModel(const std::string &dataDirectory, unsigned model);
PodModel loadPodModel(const std::string &dataDirectory, unsigned model = 2, bool firstPerson = false);
PodModel parsePodModel(const Bytes &model, const Bytes &textures, bool firstPerson = false);
Bytes mergeAlternateModel(const Bytes &model, const Bytes &alternate, const Bytes &alternateMask);
} // namespace rq
