// Release builds define NDEBUG, which would otherwise remove every check below.
#undef NDEBUG
#include "runtime_grip.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace rq;

// Headset textures carry roughness in alpha. Every texel must survive the scene
// shader's low-alpha discard, and printed symbols must not sit under our labels.
void runtimeTexture() {
    Texture texture;
    texture.width = texture.height = 40;
    texture.rgba.assign(40 * 40 * 4, 30);
    for (size_t i = 3; i < texture.rgba.size(); i += 4) texture.rgba[i] = 3;
    const auto texel = [&](int x, int y) { return &texture.rgba[4 * (y * 40 + x)]; };
    texel(20, 20)[0] = texel(24, 20)[0] = texel(2, 2)[0] = 200;
    makeOpaque(texture);
    clearCapSymbol(texture, 0, 0, 1, 1);
    for (size_t i = 3; i < texture.rgba.size(); i += 4) assert(texture.rgba[i] == 255);
    assert(texel(20, 20)[0] == 30 && texel(24, 20)[0] == 30);
    assert(texel(2, 2)[0] == 200);
    raiseCap(texture, 0, 0, 1, 1);
    assert(texel(20, 20)[0] == 64 && texel(20, 1)[0] == 30 && texel(20, 20)[3] == 255);
    std::cout << "PASS runtime texture is opaque with cap symbols cleared and caps raised\n";
}

int main() {
    runtimeTexture();
    for (const char *side : {"left", "right"}) {
        const auto model = readControllerModel(Bytes::read(
            std::string("assets/grips/grip-") + side + ".rqcm"));
        const auto texture = readControllerTexture(Bytes::read(
            std::string("assets/grips/grip-") + side + ".rqct"));
        assert(model.mesh.vertices.size() > 1000);
        assert(model.mesh.indices.size() > 3000);
        assert(texture.width == 6 && texture.height == 1);
        for (size_t pixel = 3; pixel < texture.rgba.size(); pixel += 4)
            assert(texture.rgba[pixel] == 255);
        assert(!model.mesh.translucent && model.mesh.courseMaterial.depthTest &&
               model.mesh.courseMaterial.depthWrite);
        ControllerModelInput input;
        input.button1 = input.trigger = input.grip = 1;
        input.joyX = .75f; input.joyY = -.5f;
        const auto animated = animateControllerModel(model, input);
        float movement = 0;
        for (size_t i = 0; i < animated.size(); ++i)
            movement = std::max(movement, length(animated[i].p - model.mesh.vertices[i].p));
        assert(movement > .0001f);
        std::cout << side << " controller movement " << movement << '\n';
    }
}
