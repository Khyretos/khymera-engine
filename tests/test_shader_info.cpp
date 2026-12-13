// A shader's parameters read from its source (khy/ShaderInfo.h).
#include "khy/ShaderInfo.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace khy;

namespace {
const ShaderParam* named(const ShaderInfo& info, const std::string& name) {
    for (const ShaderParam& p : info.params)
        if (p.name == name) return &p;
    return nullptr;
}
} // namespace

TEST(ShaderInfo, ReadsBindingsBlocksAndConstantsWithTheirNotes) {
    const std::string src = R"(#version 450
#extension GL_GOOGLE_include_directive : require
#include "pbr_common.glsl"
layout(location = 0) in vec3 fragColor; // the vertex colour
layout(location = 0) out vec4 outColor;
layout(constant_id = 255) const int kSamples = 1; // sample count
layout(set = 2, binding = 1) uniform sampler2D normalTexture;    // tangent space
layout(set = 0, binding = 2, rgba16f) uniform writeonly image2D target;
/* a block */
layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 color, emissive; // two
} pc;
layout(std430, set = 0, binding = 20) buffer TextureFeedback { uint textureFeedback[]; };
struct Light { vec3 dir; };
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
void main() {
    if (true) { outColor = vec4(fragColor, 1.0); }
}
)";
    const ShaderInfo info = readShader(src, "model.frag");
    EXPECT_EQ(info.stage, "fragment");
    EXPECT_EQ(info.version, "450");
    ASSERT_EQ(info.includes.size(), 1u);
    EXPECT_EQ(info.includes[0], "pbr_common.glsl");
    ASSERT_EQ(info.params.size(), 7u);
    const ShaderParam* in = named(info, "fragColor");
    ASSERT_NE(in, nullptr);
    EXPECT_EQ(in->kind, "input");
    EXPECT_EQ(in->location, 0);
    EXPECT_EQ(in->note, "the vertex colour");
    const ShaderParam* k = named(info, "kSamples");
    ASSERT_NE(k, nullptr);
    EXPECT_EQ(k->kind, "constant");
    EXPECT_EQ(k->constantId, 255);
    EXPECT_EQ(k->value, "1");
    const ShaderParam* n = named(info, "normalTexture");
    ASSERT_NE(n, nullptr);
    EXPECT_EQ(n->kind, "sampler");
    EXPECT_EQ(n->set, 2);
    EXPECT_EQ(n->binding, 1);
    EXPECT_EQ(n->note, "tangent space");
    const ShaderParam* img = named(info, "target");
    ASSERT_NE(img, nullptr);
    EXPECT_EQ(img->kind, "image");
    EXPECT_EQ(img->format, "rgba16f");
    const ShaderParam* pc = named(info, "pc");
    ASSERT_NE(pc, nullptr);
    EXPECT_EQ(pc->kind, "push constants");
    EXPECT_EQ(pc->type, "PushConstants");
    ASSERT_EQ(pc->fields.size(), 3u);
    EXPECT_EQ(pc->fields[2].second, "emissive");
    const ShaderParam* fb = named(info, "TextureFeedback");
    ASSERT_NE(fb, nullptr);
    EXPECT_EQ(fb->kind, "storage buffer");
    EXPECT_EQ(fb->format, "std430");
    EXPECT_EQ(fb->binding, 20);
}

TEST(ShaderInfo, StagesFromTheFileName) {
    EXPECT_EQ(shaderStage("bloom_down.comp"), "compute");
    EXPECT_EQ(shaderStage("model.vert"), "vertex");
    EXPECT_EQ(shaderStage("pbr_common.glsl"), "include");
}

// G675: the per-object motion vectors are drawn depth-tested against the scene's depth (LESS_OR_EQUAL). Their position
// must be the scene's own sum, both invariant, or a share of the pixels fails the test, keeps the camera's motion, and
// FSR 2/3 tears a walking, moving character into fragments.
TEST(ShaderInfo, MotionVectorsLandOnTheSceneDepth) {
    auto text = [](const char* name) {
        std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "engine/shaders" / name);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string scene = text("model.vert"), motion = text("motion_objects.vert");
    ASSERT_FALSE(scene.empty());
    ASSERT_FALSE(motion.empty());
    EXPECT_NE(scene.find("invariant gl_Position"), std::string::npos);
    EXPECT_NE(motion.find("invariant gl_Position"), std::string::npos);
    EXPECT_NE(scene.find("vec4 worldPos = pc.model * vec4(inPosition, 1.0);"), std::string::npos);
    EXPECT_NE(scene.find("gl_Position = lighting.viewProj * worldPos;"), std::string::npos);
    EXPECT_NE(motion.find("pc.viewProj * (pc.model * vec4(inPosition, 1.0))"), std::string::npos);
}
