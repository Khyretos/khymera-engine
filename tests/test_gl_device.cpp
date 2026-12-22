// The OpenGL backend (khy/rhi/GlDevice.h, docs/plans/rhi.md R2): the engine's
// own SPIR-V shaders turned into GLSL by SPIRV-Cross, drawn on GL 3.3 core and
// GLES 3.0, read back and checked for where things land.
//
// The GL tests need a GL context: under Xvfb with Mesa (llvmpipe) they run;
// where no context can be made they skip. The cross-compile tests need none.

#include "../engine/src/rhi/GlShaderCross.h"
#include "khy/GlFrame.h"
#include "khy/Mesh.h"
#include "khy/Pipeline.h"
#include "khy/RuntimeFolder.h"
#include "ShaderFile.h"
#include "khy/rhi/GlDevice.h"

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <iterator>
#include <filesystem>
#include <memory>
#include <regex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// The build's compiled shaders; on another machine than the one that built this (the Windows runners), the ones the
// program finds itself, in the package it was unpacked into.
const std::filesystem::path& shaderDir() {
    static const std::filesystem::path dir = [] {
        std::filesystem::path built(KHY_SHADER_DIR);
        if (std::error_code ec; std::filesystem::is_directory(built, ec)) return built;
        const char* base = khy::runtimeBasePath();
        return base ? std::filesystem::path(base) / "shaders" : built;
    }();
    return dir;
}

std::string shader(const char* name) { return (shaderDir() / (std::string(name) + ".spv")).string(); }

bool contains(const std::string& text, const char* what) { return text.find(what) != std::string::npos; }

using khy::rhi::gl::CrossResource;

const CrossResource* find(const std::vector<CrossResource>& all, CrossResource::Kind kind, uint32_t set, uint32_t binding) {
    for (const CrossResource& r : all)
        if (r.kind == kind && r.set == set && r.binding == binding) return &r;
    return nullptr;
}

TEST(GlShaderCross, SetsAndBindingsBecomeNames) {
    // cube.vert (the lighting block at set 0, binding 0, push constants, six varyings) with
    // splash_art.frag (a texture at set 0, binding 0); crossCompile doesn't link the two.
    const auto vs = khy::loadSpirv(shader("cube.vert"));
    const auto fs = khy::loadSpirv(shader("splash_art.frag"));
    for (bool es : { false, true }) {
        const auto p = khy::rhi::gl::crossCompile(vs, fs, {}, { es, false });
        EXPECT_TRUE(contains(p.vertex, es ? "#version 300 es" : "#version 330")) << p.vertex.substr(0, 40);
        ASSERT_NE(find(p.resources, CrossResource::Kind::UniformBuffer, 0, 0), nullptr);
        EXPECT_EQ(find(p.resources, CrossResource::Kind::UniformBuffer, 0, 0)->name, "KhyS0_B0V");
        ASSERT_NE(find(p.resources, CrossResource::Kind::Texture, 0, 0), nullptr);
        EXPECT_TRUE(contains(p.fragment, "khy_s0_b0"));
        // Push constants: one block per stage; the varyings named by location.
        EXPECT_TRUE(contains(p.vertex, "KhyPushV"));
        EXPECT_TRUE(contains(p.fragment, "KhyPushF"));
        EXPECT_TRUE(contains(p.vertex, "khy_v5"));
        EXPECT_TRUE(contains(p.fragment, "khy_v0"));
        // Vulkan's 0..1 depth turned into GL's -1..1.
        EXPECT_TRUE(contains(p.vertex, "gl_Position.z = 2.0 * gl_Position.z - gl_Position.w"));
    }
}

TEST(GlShaderCross, StorageBuffersAreRefusedOnTheGlTier) {
    const auto vs = khy::loadSpirv(shader("sprite2d.vert"));
    const auto fs = khy::loadSpirv(shader("sprite2d.frag"));
    EXPECT_THROW(khy::rhi::gl::crossCompile(vs, fs, {}, { true, false }), std::runtime_error);
    // The lit model shaders read the clustered lights from one too: the GL tier needs its own variants.
    EXPECT_THROW(khy::rhi::gl::crossCompile(khy::loadSpirv(shader("cube.vert")), khy::loadSpirv(shader("cube.frag")), {}, { false, false }),
                 std::runtime_error);
}

TEST(GlShaderCross, FragmentConstantsAreSet) {
    // rml_ui.frag's kTargetEncoded (constant_id 0), as the UI pipelines set it for a UNORM target.
    const auto vs = khy::loadSpirv(shader("rml_ui.vert"));
    const auto fs = khy::loadSpirv(shader("rml_ui.frag"));
    const std::array<uint32_t, 1> on{ 1 };
    EXPECT_TRUE(contains(khy::rhi::gl::crossCompile(vs, fs, {}, { true, false }).fragment, "SPIRV_CROSS_CONSTANT_ID_0 false"));
    EXPECT_TRUE(contains(khy::rhi::gl::crossCompile(vs, fs, on, { true, false }).fragment, "SPIRV_CROSS_CONSTANT_ID_0 true"));
}

// G520: Intel's HD 4600 OpenGL driver (Windows, ig75icd64.dll 20.19.15.x) crashed linking every GL-tier program that held
// applyDecals, which the GL tier compiled to a function with nothing left in it ("if (false) { return; }"). Crash or not,
// a function that does nothing is dead weight: no GL-tier shader (every *.gl.frag / *.gl.vert the build makes) may hold
// one now, in GLSL 330 or ES 300.
TEST(GlShaderCross, NoGlTierShaderHoldsAFunctionThatDoesNothing) {
    const std::filesystem::path& dir = shaderDir();
    const std::regex function(R"(\n(?:void|float|int|uint|bool|[iu]?vec[234]|mat[234]) (\w+)\(([^)]*)\)\n\{\n([\s\S]*?)\n\}\n)");
    const std::regex nothing(R"(\s*(if \(\w+\)\s*\{\s*return;\s*\}\s*)?(return;\s*)?)");
    int programs = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        const bool frag = name.size() > 12 && name.ends_with(".gl.frag.spv"), vert = name.ends_with(".gl.vert.spv");
        if (!frag && !vert) continue;
        const std::string base = name.substr(0, name.find(".gl."));
        // the stage's partner only has to exist: each stage's GLSL is made on its own
        std::string vs = frag ? base + ".vert" : base + ".gl.vert", fs = frag ? base + ".gl.frag" : "cube.gl.frag";
        if (!std::filesystem::exists(dir / (vs + ".spv"))) vs = "cube.vert";
        for (const bool es : { false, true }) {
            khy::rhi::gl::CrossProgram p;
            try {
                p = khy::rhi::gl::crossCompile(khy::loadSpirv(shader(vs.c_str())), khy::loadSpirv(shader(fs.c_str())), {}, { es, false });
            } catch (const std::exception& e) {
                ADD_FAILURE() << vs << " + " << fs << ": " << e.what();
                continue;
            }
            const std::string& text = frag ? p.fragment : p.vertex;
            for (std::sregex_iterator m(text.begin(), text.end(), function), end; m != end; ++m)
                EXPECT_FALSE(std::regex_match((*m)[3].str(), nothing)) << name << (es ? " (ES)" : "") << ": " << (*m)[1] << " does nothing";
        }
        ++programs;
    }
    EXPECT_GE(programs, 20) << "the GL-tier shaders were not found in " << dir;
}

// A hidden SDL window with a GL context of the asked kind, or none.
struct GlContext {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    std::unique_ptr<khy::rhi::GlDevice> device;
    std::string why;

    explicit GlContext(bool es) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            why = SDL_GetError();
            return;
        }
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
        window = SDL_CreateWindow("khy gl test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!window) {
            why = SDL_GetError();
            return;
        }
        context = SDL_GL_CreateContext(window);
        if (!context) {
            why = SDL_GetError();
            return;
        }
        try {
            device = std::make_unique<khy::rhi::GlDevice>(
                [](const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }, es);
        } catch (const std::exception& e) {
            why = e.what();
        }
    }
    ~GlContext() {
        device.reset();
        if (context) SDL_GL_DestroyContext(context);
        if (window) SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
};

struct Rgba {
    int r, g, b, a;
};
Rgba at(const std::vector<uint8_t>& pixels, uint32_t width, uint32_t x, uint32_t y) {
    const uint8_t* p = &pixels[(size_t(y) * width + x) * 4];
    return { p[0], p[1], p[2], p[3] };
}

// The logo pipeline (logo.vert / logo.frag): khy::Vertex input, one push block for both stages.
struct LogoPush {
    glm::mat4 mvp{ 1.0f };
    glm::vec4 normalRows[3] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
    glm::vec4 params{ 0.0f, -100.0f, 1.0f, 0.0f }; // no sheen, brightness 1
};

// A quad (indices 0..5 of its own 4 vertices; two triangles, clockwise as Vulkan's framebuffer sees them: +Y down) from (x0, y0) to (x1, y1) at depth z.
void quad(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, float x0, float y0, float x1, float y1, float z, glm::vec3 color) {
    for (glm::vec2 c : { glm::vec2(x0, y0), glm::vec2(x1, y0), glm::vec2(x1, y1), glm::vec2(x0, y1) }) {
        khy::Vertex vert{};
        vert.position = { c.x, c.y, z };
        vert.color = color;
        vert.normal = { 0, 0, 1 };
        v.push_back(vert);
    }
    for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) idx.push_back(i);
}

class GlDraw : public ::testing::TestWithParam<bool> {};

TEST_P(GlDraw, LogoQuadsLandWhereVulkanPutsThem) {
    const bool es = GetParam();
    GlContext gl(es);
    if (!gl.device) GTEST_SKIP() << "no " << (es ? "GLES 3.0" : "GL 3.3") << " context: " << gl.why;
    khy::rhi::GlDevice& device = *gl.device;

    khy::PipelineConfig config;
    config.cullMode = khy::rhi::CullMode::Back;
    config.frontFace = khy::rhi::FrontFace::Clockwise;
    config.pushConstantRange = { khy::rhi::kVertex | khy::rhi::kFragment, 0, sizeof(LogoPush) };
    khy::Pipeline pipeline(device, {}, shader("logo.vert"), shader("logo.frag"), config);

    // Red over the top half (Vulkan clip y -1..0) near, green over everything further away
    // (hidden behind the red, shown below it), blue in front of the near plane (clipped by
    // Vulkan's 0..1 depth: must not show).
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    quad(v, idx, -1, -1, 1, 0, 0.2f, { 1, 0, 0 });
    quad(v, idx, -1, -1, 1, 1, 0.6f, { 0, 1, 0 });
    quad(v, idx, -1, -1, 1, 1, -0.5f, { 0, 0, 1 });
    // The second winding way round: counter-clockwise, culled.
    quad(v, idx, -1, 0, 0, 1, 0.1f, { 1, 1, 1 });
    std::swap(v[13], v[15]);
    auto vb = device.createBuffer({ sizeof(khy::Vertex) * v.size(), khy::rhi::kVertexBuffer, khy::rhi::Memory::Device }, v.data());
    auto ib = device.createBuffer({ sizeof(uint32_t) * 6, khy::rhi::kIndexBuffer, khy::rhi::Memory::Device }, idx.data());

    auto target = device.createTarget(32, 32, khy::rhi::TextureFormat::RGBA8, true);
    const float clear[4] = { 0, 0, 0, 1 };
    device.beginTarget(target, clear);
    khy::rhi::CommandList& list = device.commandList();
    pipeline.bind(list);
    list.setViewport(0, 0, 32, 32);
    list.setScissor(0, 0, 32, 32);
    LogoPush push;
    list.pushConstants(pipeline, khy::rhi::kVertex | khy::rhi::kFragment, 0, sizeof push, &push);
    list.bindVertexBuffer(0, vb->ref(), 0);
    list.bindIndexBuffer(ib->ref(), 0, khy::rhi::IndexType::U32);
    // The same 6 indices each time, the quads picked by vertexOffset (GL 3.3 / ES 3.0 have no base vertex).
    for (int32_t q = 0; q < 4; ++q) list.drawIndexed(6, 1, 0, q * 4, 0);
    const auto pixels = device.readPixels(target);
    device.destroyTarget(target);

    const Rgba top = at(pixels, 32, 16, 4), bottom = at(pixels, 32, 16, 28), bottomLeft = at(pixels, 32, 4, 28);
    EXPECT_GT(top.r, 100) << "row 0 is the top, as in Vulkan";
    EXPECT_LT(top.g, 40);
    EXPECT_LT(top.b, 40) << "the blue quad before the near plane must be clipped";
    EXPECT_GT(bottom.g, 100) << "the green quad shows where the red one isn't";
    EXPECT_LT(bottom.r, 40);
    EXPECT_LT(bottomLeft.r, 200) << "the counter-clockwise quad is culled (it would be white)";
    EXPECT_GT(bottomLeft.g, 100);
}

// splash_art: a texture through a bind group, gl_VertexIndex, premultiplied blending.
TEST_P(GlDraw, TexturedTextQuadSamplesItsTexture) {
    const bool es = GetParam();
    GlContext gl(es);
    if (!gl.device) GTEST_SKIP() << "no " << (es ? "GLES 3.0" : "GL 3.3") << " context: " << gl.why;
    khy::rhi::GlDevice& device = *gl.device;

    const khy::rhi::BindingLayout binding{ 0, khy::rhi::BindingType::Texture, khy::rhi::kFragment };
    auto layout = device.createBindGroupLayout(std::span(&binding, 1));
    const khy::rhi::BindGroupLayout* layouts[] = { layout.get() };
    khy::PipelineConfig config;
    config.useVertexInput = false;
    config.cullMode = khy::rhi::CullMode::None;
    config.depthTestEnable = false;
    config.depthWriteEnable = false;
    config.blendEnable = true;
    config.premultipliedAlpha = true;
    config.pushConstantRange = { khy::rhi::kVertex | khy::rhi::kFragment, 0, 32 };
    config.bindGroupLayouts.assign(std::begin(layouts), std::end(layouts));
    khy::Pipeline pipeline(device, {}, shader("splash_art.vert"), shader("splash_art.frag"), config);

    // 8x1: covered on the left half, empty on the right (wide enough that filtering stays inside each half).
    uint8_t texels[32] = {};
    std::memset(texels, 255, 16);
    auto texture = device.createTexture({ 8, 1, 1, khy::rhi::TextureFormat::RGBA8, khy::rhi::Wrap::Repeat, false, false }, texels);
    const khy::rhi::BindGroup group = device.createBindGroup(*layout);
    khy::rhi::BindingWrite write;
    write.binding = 0;
    write.texture = texture->ref();
    device.writeBindGroup(group, *layout, std::span(&write, 1));

    auto target = device.createTarget(32, 32, khy::rhi::TextureFormat::RGBA8, false);
    const float clear[4] = { 0, 0, 0, 1 };
    device.beginTarget(target, clear);
    khy::rhi::CommandList& list = device.commandList();
    pipeline.bind(list);
    list.setViewport(0, 0, 32, 32);
    list.setScissor(0, 0, 32, 32);
    const float push[8] = { -1, -1, 1, 1, /*tint: white*/ 1, 1, 1, 1 };
    list.pushConstants(pipeline, khy::rhi::kVertex | khy::rhi::kFragment, 0, sizeof push, push);
    list.bindGroups(pipeline, 0, std::span(&group, 1));
    list.draw(6, 1, 0, 0);
    const auto pixels = device.readPixels(target);
    device.destroyTarget(target);
    device.releaseBindGroup(group);

    const Rgba left = at(pixels, 32, 6, 16), right = at(pixels, 32, 25, 16);
    EXPECT_GT(left.r, 200) << "the covered texel draws white times the tint";
    EXPECT_LT(right.r, 40) << "the empty texel leaves the clear colour";
}

// The GL tier's lit shaders (KHY_GL_TIER variants): they link, and their textures fit in the
// 16 units GLES 3.0 and WebGL2 promise.
TEST_P(GlDraw, GlTierLitShadersLinkWithinSixteenTextureUnits) {
    const bool es = GetParam();
    GlContext gl(es);
    if (!gl.device) GTEST_SKIP() << "no " << (es ? "GLES 3.0" : "GL 3.3") << " context: " << gl.why;
    const std::pair<const char*, const char*> programs[] = {
        { "model.vert", "model.gl.frag" }, { "model_instanced.vert", "model.gl.frag" }, { "model.vert", "model_toon.gl.frag" },
        { "cube.vert", "cube.gl.frag" },   { "terrain.vert", "terrain.gl.frag" },         { "sky.vert", "sky.gl.frag" },
        { "ocean.vert", "ocean.gl.frag" }, { "shadow.vert", "shadow.frag" },
        { "cube.vert", "glow.gl.frag" },   { "cube.vert", "cloth.gl.frag" }, // with the camera cutout (camera_cutout.glsl)
    };
    for (const auto& [vs, fs] : programs) {
        khy::PipelineConfig config;
        config.pushConstantRange = { khy::rhi::kVertex | khy::rhi::kFragment, 0, 128 };
        EXPECT_NO_THROW(khy::Pipeline(*gl.device, {}, shader(vs), shader(fs), config)) << vs << " + " << fs;
        const auto p = khy::rhi::gl::crossCompile(khy::loadSpirv(shader(vs)), khy::loadSpirv(shader(fs)), {}, { es, false });
        size_t textures = 0;
        for (const CrossResource& r : p.resources) textures += r.kind == CrossResource::Kind::Texture;
        EXPECT_LE(textures, 16u) << vs << " + " << fs;
    }
}

INSTANTIATE_TEST_SUITE_P(Contexts, GlDraw, ::testing::Values(false, true), [](const auto& param) { return param.param ? "Gles30" : "Gl33"; });

} // namespace


// R4 (docs/plans/rhi.md): what the game starts with, and what it falls back to.
TEST(GpuChoice, PlayersChoiceFallsBackSoTheGameAlwaysStarts) {
    using khy::GpuBackend;
    using khy::GpuChoice;
    EXPECT_EQ(khy::gpuChoiceFromName("vulkan"), GpuChoice::Vulkan);
    EXPECT_EQ(khy::gpuChoiceFromName("gles"), GpuChoice::Gles);
    EXPECT_EQ(khy::gpuChoiceFromName("metal"), GpuChoice::Auto);
    for (GpuChoice c : { GpuChoice::Auto, GpuChoice::Vulkan, GpuChoice::Gl, GpuChoice::Gles })
        EXPECT_EQ(khy::gpuChoiceFromName(khy::gpuChoiceName(c)), c);
    khy::GpuStart start;
    EXPECT_EQ(khy::gpuBackendsToTry(start), (std::vector<GpuBackend>{ GpuBackend::Vulkan, GpuBackend::Gl, GpuBackend::Gles }));
    start.choice = GpuChoice::Gl;
    EXPECT_EQ(khy::gpuBackendsToTry(start), (std::vector<GpuBackend>{ GpuBackend::Gl, GpuBackend::Gles, GpuBackend::Vulkan }));
    start.choice = GpuChoice::Gles;
    EXPECT_EQ(khy::gpuBackendsToTry(start).front(), GpuBackend::Gles);
    start.forced = true; // KHY_RENDERER: that API or nothing
    EXPECT_EQ(khy::gpuBackendsToTry(start), (std::vector<GpuBackend>{ GpuBackend::Gles }));
}

TEST(GpuChoice, CpuGlDriversAreRecognised) {
    EXPECT_TRUE(khy::isSoftwareGlRenderer("llvmpipe (LLVM 19.1.7, 256 bits)"));
    EXPECT_TRUE(khy::isSoftwareGlRenderer("GDI Generic"));
    EXPECT_FALSE(khy::isSoftwareGlRenderer("AMD Radeon RX 9070 XT (radeonsi, gfx1201, LLVM 19.1.7, DRM 3.61)"));
    EXPECT_FALSE(khy::isSoftwareGlRenderer("Apple M1"));
}
