// kke_gl_view: one model under a mood on the OpenGL / GLES backend
// (docs/plans/rhi.md R2): the GL tier's frame end to end, before games run
// on it. A shadow pass, the scene pass (sky, then the model on a ground
// square, the engine's own shaders in their .gl variants) and the tone map,
// shown in a window or written to a PNG.
//
//   kke_gl_view <model.gltf|.glb> [--mood clear_day] [--es] [--shot out.png]
//               [--eye x,y,z] [--at x,y,z] [--size 1280x720] [--fov 45] [--no-ground]
//
// The lighting block is LightingBuffer::compose's, the sun and sky the
// mood's (Mood::applyTo, SkyResolver), the shadow matrix ShadowMap's and the
// tone map makePostParams': the same CPU side the Vulkan frame uses. One
// shadow cascade (the Vulkan frame has four).

#include "kke/Application.h"
#include "kke/Parse.h"
#include "kke/CookedFile.h"
#include "kke/LightingBuffer.h"
#include "kke/Mesh.h"
#include "kke/ModelAsset.h"
#include "kke/Mood.h"
#include "kke/Picking.h"
#include "kke/Pipeline.h"
#include "kke/ShadowMap.h"
#include "kke/Sky.h"
#include "kke/EnvMap.h"
#include "kke/TextureMips.h"
#include "kke/ToneMap.h"
#include "kke/rhi/GlDevice.h"

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace kke;

struct Options {
    std::string model, mood = "clear_day", shot;
    bool es = false, ground = true;
    float fov = 45.0f;
    bool eyeSet = false, atSet = false;
    glm::vec3 eye{ 0.0f }, at{ 0.0f };
    uint32_t width = 1280, height = 720;
};

bool parseVec(const char* s, glm::vec3& v) {
    float xyz[3] = {};
    if (kke::parseFloats(s, xyz, 3) != 3) return false;
    v = { xyz[0], xyz[1], xyz[2] };
    return true;
}

// model.vert / model.frag's push constants (ModelModule's PushConstants).
struct ModelPush {
    glm::mat4 model{ 1.0f };
    glm::vec4 material{ 0.0f, 0.8f, 0.0f, 0.0f }; // metallic, roughness, no overlay
    glm::vec4 tint{ 1.0f };
    glm::vec4 keep{ 0.0f, 2.0f, 0.0f, 0.0f }; // every pixel, snow as the scene's
};
struct ShadowPush {
    glm::mat4 lightViewProj, model;
};
struct PostPush {
    PostParams post;
    glm::vec4 colorRow0, colorRow1, colorRow2;
    glm::vec4 upscale;
};
static_assert(sizeof(PostPush) == 128);

struct GpuMesh {
    std::unique_ptr<rhi::Buffer> vertices, indices;
    uint32_t count = 0;
    uint32_t material = 0;
};

// An 8-bit image with its mips (kke::Texture's way: built on the CPU, sRGB-correct for colour).
std::unique_ptr<rhi::Texture> loadTexture(rhi::Device& device, const std::string& path, bool srgb) {
    // Through the asset reader: glTF-embedded images are in-memory files (kke/CookedFile.h).
    std::vector<uint8_t> file;
    if (!cooked::readAssetFile(path, file)) return nullptr;
    int w = 0, h = 0, n = 0;
    stbi_uc* pixels = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &n, 4);
    if (!pixels) return nullptr;
    std::vector<uint8_t> all(pixels, pixels + size_t(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    uint32_t levels = 1, lw = uint32_t(w), lh = uint32_t(h);
    size_t at = 0;
    while (lw > 1 || lh > 1) {
        const uint32_t nw = std::max(1u, lw / 2), nh = std::max(1u, lh / 2);
        const size_t next = all.size();
        all.resize(next + size_t(nw) * nh * 4);
        if (srgb) downsampleRgba8Srgb(all.data() + at, lw, lh, all.data() + next, nw, nh);
        else downsampleRgba8Linear(all.data() + at, lw, lh, all.data() + next, nw, nh);
        at = next;
        lw = nw;
        lh = nh;
        ++levels;
    }
    rhi::TextureDesc desc{ uint32_t(w), uint32_t(h), levels, srgb ? rhi::TextureFormat::RGBA8Srgb : rhi::TextureFormat::RGBA8, rhi::Wrap::Repeat,
                           true, true };
    return device.createTexture(desc, all.data());
}

std::unique_ptr<rhi::Texture> solid(rhi::Device& device, uint8_t r, uint8_t g, uint8_t b, bool srgb) {
    const uint8_t texel[4] = { r, g, b, 255 };
    return device.createTexture({ 1, 1, 1, srgb ? rhi::TextureFormat::RGBA8Srgb : rhi::TextureFormat::RGBA8, rhi::Wrap::Repeat, false, false }, texel);
}

int run(const Options& o) {
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, o.es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, o.es ? 0 : 3);
    SDL_Window* window = SDL_CreateWindow("kke_gl_view", int(o.width), int(o.height), SDL_WINDOW_OPENGL | (o.shot.empty() ? 0 : SDL_WINDOW_HIDDEN));
    if (!window) throw std::runtime_error(std::string("window: ") + SDL_GetError());
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) throw std::runtime_error(std::string("GL context: ") + SDL_GetError());
    int result = 0;
    {
        rhi::GlDevice device([](const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }, o.es);
        std::printf("gl_view: %s / %s\n", device.caps().version.c_str(), device.caps().renderer.c_str());

        // The model, skinned ones in their rest pose (ModelModule draws them so when nothing animates).
        ModelData data = loadModel(o.model);
        std::vector<glm::mat4> skin;
        if (!data.bones.empty()) { // each bone's own rest transform, as ModelModule::drawStandalone
            std::vector<glm::mat4> locals(data.bones.size());
            for (size_t b = 0; b < locals.size(); ++b) locals[b] = data.bones[b].localRest;
            skin = computeSkinMatrices(data, locals);
        }
        glm::vec3 lo(1e30f), hi(-1e30f);
        std::vector<GpuMesh> meshes;
        for (const ModelMesh& mm : data.meshes) {
            std::vector<Vertex> v(mm.vertices.size());
            for (size_t i = 0; i < v.size(); ++i) {
                glm::vec3 p = mm.vertices[i].position, n = mm.vertices[i].normal;
                if (!skin.empty() && mm.vertices[i].weights != glm::vec4(0.0f)) skinVertex(mm.vertices[i], skin, p, n);
                v[i].position = p;
                v[i].color = p; // the overlay position (model.vert): the rest shape
                v[i].normal = n;
                v[i].uv = mm.vertices[i].uv;
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            GpuMesh g;
            g.vertices = device.createBuffer({ sizeof(Vertex) * v.size(), rhi::kVertexBuffer, rhi::Memory::Device }, v.data());
            g.indices = device.createBuffer({ sizeof(uint32_t) * mm.indices.size(), rhi::kIndexBuffer, rhi::Memory::Device }, mm.indices.data());
            g.count = uint32_t(mm.indices.size());
            g.material = mm.material;
            meshes.push_back(std::move(g));
        }
        // Stand it on the ground at the origin.
        const glm::vec3 center = (lo + hi) * 0.5f;
        const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.1f);
        const glm::mat4 modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(-center.x, -lo.y, -center.z));
        // A ground square, 6 radii across.
        const float g = radius * 3.0f;
        std::vector<Vertex> ground(4);
        const glm::vec3 corners[4] = { { -g, 0, -g }, { g, 0, -g }, { g, 0, g }, { -g, 0, g } };
        for (int i = 0; i < 4; ++i) {
            ground[static_cast<size_t>(i)].position = corners[i];
            ground[static_cast<size_t>(i)].color = corners[i];
            ground[static_cast<size_t>(i)].normal = { 0, 1, 0 };
            ground[static_cast<size_t>(i)].uv = glm::vec2(corners[i].x, corners[i].z) / g;
        }
        const uint32_t groundIdx[6] = { 0, 2, 1, 0, 3, 2 };
        GpuMesh groundMesh;
        groundMesh.vertices = device.createBuffer({ sizeof(Vertex) * 4, rhi::kVertexBuffer, rhi::Memory::Device }, ground.data());
        groundMesh.indices = device.createBuffer({ sizeof(groundIdx), rhi::kIndexBuffer, rhi::Memory::Device }, groundIdx);
        groundMesh.count = 6;

        // Materials: set 2 (albedo, normal, roughness, metallic).
        const rhi::BindingLayout surfaceBindings[4] = { { 0, rhi::BindingType::Texture, rhi::kFragment },
                                                        { 1, rhi::BindingType::Texture, rhi::kFragment },
                                                        { 2, rhi::BindingType::Texture, rhi::kFragment },
                                                        { 3, rhi::BindingType::Texture, rhi::kFragment } };
        auto surfaceLayout = device.createBindGroupLayout(surfaceBindings);
        auto white = solid(device, 255, 255, 255, true), flatNormal = solid(device, 128, 128, 255, false), one = solid(device, 255, 255, 255, false);
        std::map<std::string, std::unique_ptr<rhi::Texture>> textures;
        auto texture = [&](const std::string& path, bool srgb, const rhi::Texture& fallback) -> rhi::TextureRef {
            if (path.empty()) return fallback.ref();
            auto it = textures.find(path);
            if (it == textures.end()) it = textures.emplace(path, loadTexture(device, path, srgb)).first;
            return it->second ? it->second->ref() : fallback.ref();
        };
        std::vector<rhi::BindGroup> surfaces;
        for (const ModelMaterial& mat : data.materials) {
            rhi::BindingWrite w[4];
            const rhi::TextureRef refs[4] = { texture(mat.albedoTexture, true, *white), texture(mat.normalTexture, false, *flatNormal),
                                              texture(mat.roughnessTexture, false, *one), texture(mat.metallicTexture, false, *one) };
            for (uint32_t i = 0; i < 4; ++i) {
                w[i].binding = i;
                w[i].texture = refs[i];
            }
            surfaces.push_back(device.createBindGroup(*surfaceLayout));
            device.writeBindGroup(surfaces.back(), *surfaceLayout, w);
        }
        rhi::BindGroup defaultSurface = device.createBindGroup(*surfaceLayout);
        {
            rhi::BindingWrite w[4];
            const rhi::TextureRef refs[4] = { white->ref(), flatNormal->ref(), one->ref(), one->ref() };
            for (uint32_t i = 0; i < 4; ++i) {
                w[i].binding = i;
                w[i].texture = refs[i];
            }
            device.writeBindGroup(defaultSurface, *surfaceLayout, w);
        }

        // The mood: lights, sky, fog, look (Mood::applyTo, as Application::setMood).
        Lighting lighting;
        std::string why;
        const std::optional<Mood> mood = loadMood(o.mood, &why);
        if (!mood) throw std::runtime_error("mood " + o.mood + ": " + why);
        mood->applyTo(lighting);
        lighting.shadowsEnabled = true;
        SkyResolver resolver;
        resolver.resolve(lighting.sky, lighting.fog, lighting.ambientColor);
        resolver.finish();
        const SkyEnvironment& env = resolver.resolve(lighting.sky, lighting.fog, lighting.ambientColor);
        std::unique_ptr<rhi::Texture> skyImage, skyReflections;
        if (env.image) {
            const std::vector<uint16_t> half = env.image->toHalfRgba(1.0f);
            skyImage = device.createTexture({ env.image->width(), env.image->fullHeight(), 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::RepeatAroundOnly, true,
                                              false },
                                            half.data());
        }
        uint32_t envLevels = 0;
        if (env.reflections) {
            const std::vector<uint16_t> half = env.reflections->toHalfRgba();
            const uint32_t w = uint32_t(env.reflections->levelWidth(0));
            envLevels = uint32_t(env.reflections->levelCount());
            skyReflections = device.createTexture({ w, w / 2, envLevels, rhi::TextureFormat::RGBA16F, rhi::Wrap::RepeatAroundOnly, true, false },
                                                  half.data());
        }
        const uint16_t blackHalf[4] = { 0, 0, 0, 0x3C00 };
        auto blackSky = device.createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::Repeat, false, false }, blackHalf);

        // The camera: three radii out, a little above, looking at the middle.
        const glm::vec3 target = o.atSet ? o.at : glm::vec3(0.0f, (hi.y - lo.y) * 0.5f, 0.0f);
        const glm::vec3 eye = o.eyeSet ? o.eye : target + glm::vec3(0.0f, radius * 0.4f, radius * 3.2f);
        const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
        const glm::mat4 proj = engineProjection(o.fov, float(o.width) / float(o.height), 0.1f, radius * 40.0f);
        const glm::mat4 viewProj = proj * view;
        std::printf("gl_view: model bounds (%.3f %.3f %.3f)..(%.3f %.3f %.3f), eye %.3f,%.3f,%.3f at %.3f,%.3f,%.3f\n", static_cast<double>(lo.x), static_cast<double>(lo.y), static_cast<double>(lo.z), static_cast<double>(hi.x), static_cast<double>(hi.y),
                    static_cast<double>(hi.z), static_cast<double>(eye.x), static_cast<double>(eye.y), static_cast<double>(eye.z), static_cast<double>(target.x), static_cast<double>(target.y), static_cast<double>(target.z));

        // The sun (lights[0]) and its shadow over the ground square.
        const uint32_t shadowSize = 2048;
        const glm::vec3 sunDir = lighting.lights[0].direction;
        const glm::mat4 lightViewProj = ShadowMap::computeLightViewProj(sunDir, glm::vec3(0.0f), g * 1.5f, shadowSize);

        // Set 0: the lighting block and the sky's reflections; set 1: the shadow maps.
        const std::vector<uint8_t> block = LightingBuffer::compose(lighting, eye, lightViewProj, viewProj, &env, envLevels);
        auto lightingBuffer = device.createBuffer({ block.size(), rhi::kUniformBuffer, rhi::Memory::Upload }, block.data());
        const rhi::BindingLayout lightingBindings[2] = { { 0, rhi::BindingType::UniformBuffer, rhi::kVertex | rhi::kFragment },
                                                         { 1, rhi::BindingType::Texture, rhi::kFragment } };
        auto lightingLayout = device.createBindGroupLayout(lightingBindings);
        rhi::BindGroup lightingGroup = device.createBindGroup(*lightingLayout);
        {
            rhi::BindingWrite w[2];
            w[0].binding = 0;
            w[0].buffer = lightingBuffer->ref();
            w[1].binding = 1;
            w[1].texture = skyReflections ? skyReflections->ref() : blackSky->ref();
            device.writeBindGroup(lightingGroup, *lightingLayout, w);
        }
        rhi::GlDevice::Target shadow = device.createShadowTarget(shadowSize, shadowSize);
        const rhi::BindingLayout shadowBindings[2] = { { 0, rhi::BindingType::Texture, rhi::kFragment }, { 1, rhi::BindingType::Texture, rhi::kFragment } };
        auto shadowLayout = device.createBindGroupLayout(shadowBindings);
        rhi::BindGroup shadowGroup = device.createBindGroup(*shadowLayout);
        {
            rhi::BindingWrite w[2];
            w[0].binding = 0;
            w[0].texture = device.sampled(shadow);
            w[1].binding = 1;
            w[1].texture = device.sampled(shadow); // no point shadows: never read (params.y = -1)
            device.writeBindGroup(shadowGroup, *shadowLayout, w);
        }
        const rhi::BindingLayout oneTexture{ 0, rhi::BindingType::Texture, rhi::kFragment };
        auto oneLayout = device.createBindGroupLayout({ &oneTexture, 1 });
        rhi::BindGroup overlayGroup = device.createBindGroup(*oneLayout), skyGroup = device.createBindGroup(*oneLayout);
        {
            rhi::BindingWrite w;
            w.texture = white->ref();
            device.writeBindGroup(overlayGroup, *oneLayout, { &w, 1 });
            w.texture = skyImage ? skyImage->ref() : blackSky->ref();
            device.writeBindGroup(skyGroup, *oneLayout, { &w, 1 });
        }

        // Pipelines: the engine's shaders, the lit ones in their GL-tier variants.
        PipelineConfig casterConfig = ShadowMap::casterConfig();
        casterConfig.colorAttachmentCount = 0;
        casterConfig.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPush) };
        Pipeline casters(device, {}, "shaders/shadow.vert.spv", "shaders/shadow.frag.spv", casterConfig);
        PipelineConfig litConfig;
        litConfig.cullMode = rhi::CullMode::None; // the ground and double-sided parts
        litConfig.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(ModelPush) };
        Pipeline lit(device, {}, "shaders/model.vert.spv", "shaders/model.gl.frag.spv", litConfig);
        PipelineConfig skyConfig;
        skyConfig.useVertexInput = false;
        skyConfig.cullMode = rhi::CullMode::None;
        skyConfig.depthWriteEnable = false;
        skyConfig.pushConstantRange = { rhi::kFragment, 0, sizeof(glm::mat4) };
        Pipeline sky(device, {}, "shaders/sky.vert.spv", "shaders/sky.gl.frag.spv", skyConfig);
        const rhi::BindingLayout postBindings[3] = { { 0, rhi::BindingType::Texture, rhi::kFragment },
                                                     { 1, rhi::BindingType::Texture, rhi::kFragment },
                                                     { 2, rhi::BindingType::Texture, rhi::kFragment } };
        auto postLayout = device.createBindGroupLayout(postBindings);
        PipelineConfig postConfig;
        postConfig.useVertexInput = false;
        postConfig.cullMode = rhi::CullMode::None;
        postConfig.depthTestEnable = false;
        postConfig.depthWriteEnable = false;
        postConfig.pushConstantRange = { rhi::kFragment, 0, sizeof(PostPush) };
        Pipeline tonemap(device, {}, "shaders/rml_fullscreen.vert.spv", "shaders/tonemap_post.frag.spv", postConfig);

        rhi::GlDevice::Target scene = device.createTarget(o.width, o.height, rhi::TextureFormat::RGBA16F, true);
        rhi::GlDevice::Target display = device.createTarget(o.width, o.height, rhi::TextureFormat::RGBA8, false);
        rhi::BindGroup postGroup = device.createBindGroup(*postLayout);
        {
            rhi::BindingWrite w[3];
            for (uint32_t i = 0; i < 3; ++i) {
                w[i].binding = i;
                w[i].texture = device.sampled(scene); // no bloom (its share 0), no LUT (size 0)
            }
            device.writeBindGroup(postGroup, *postLayout, w);
        }
        rhi::CommandList& list = device.commandList();
        const float black[4] = { 0, 0, 0, 1 };

        auto drawModel = [&](const Pipeline& p, bool shadowPass) {
            auto drawOne = [&](const GpuMesh& m, const glm::mat4& matrix, const ModelMaterial* mat, rhi::BindGroup surface) {
                if (shadowPass) {
                    const ShadowPush push{ lightViewProj, matrix };
                    list.pushConstants(p, rhi::kVertex, 0, sizeof push, &push);
                } else {
                    ModelPush push;
                    push.model = matrix;
                    if (mat) {
                        push.material = glm::vec4(mat->metallic, mat->roughness, 0.0f, 0.0f);
                        push.tint = glm::vec4(mat->baseColor, 0.0f);
                    } else {
                        push.material = glm::vec4(0.0f, 0.9f, 0.0f, 0.0f);
                        push.tint = glm::vec4(0.42f, 0.40f, 0.36f, 0.0f); // a stone-grey ground (sRGB)
                    }
                    list.pushConstants(p, rhi::kVertex | rhi::kFragment, 0, sizeof push, &push);
                    list.bindGroups(p, 2, { &surface, 1 });
                }
                list.bindVertexBuffer(0, m.vertices->ref(), 0);
                list.bindIndexBuffer(m.indices->ref(), 0, rhi::IndexType::U32);
                list.drawIndexed(m.count, 1, 0, 0, 0);
            };
            if (o.ground) drawOne(groundMesh, glm::mat4(1.0f), nullptr, defaultSurface);
            for (const GpuMesh& m : meshes) {
                const bool has = m.material < data.materials.size();
                drawOne(m, modelMatrix, has ? &data.materials[m.material] : nullptr, has ? surfaces[m.material] : defaultSurface);
            }
        };

        const int frames = o.shot.empty() ? 1 << 30 : 1;
        for (int frame = 0; frame < frames; ++frame) {
            SDL_Event e;
            bool quit = false;
            while (SDL_PollEvent(&e))
                if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)) quit = true;
            if (quit) break;
            const uint64_t start = SDL_GetTicksNS();

            // The shadow pass.
            device.beginTarget(shadow, black);
            casters.bind(list);
            list.setViewport(0, 0, float(shadowSize), float(shadowSize));
            list.setScissor(0, 0, shadowSize, shadowSize);
            drawModel(casters, true);

            // The scene: the sky first (at the far plane), then the model.
            device.beginTarget(scene, black);
            list.setViewport(0, 0, float(o.width), float(o.height));
            list.setScissor(0, 0, o.width, o.height);
            if (env.kind != Sky::Kind::None) {
                sky.bind(list);
                const rhi::BindGroup groups[2] = { lightingGroup, skyGroup };
                list.bindGroups(sky, 0, groups);
                const glm::mat4 inv = glm::inverse(viewProj);
                list.pushConstants(sky, rhi::kFragment, 0, sizeof inv, &inv);
                list.draw(3, 1, 0, 0);
            }
            lit.bind(list);
            const rhi::BindGroup litGroups[4] = { lightingGroup, shadowGroup, defaultSurface, overlayGroup };
            list.bindGroups(lit, 0, litGroups);
            drawModel(lit, false);

            // The tone map, into 8-bit display colour.
            device.beginTarget(display, black);
            list.setViewport(0, 0, float(o.width), float(o.height));
            list.setScissor(0, 0, o.width, o.height);
            tonemap.bind(list);
            list.bindGroups(tonemap, 0, { &postGroup, 1 });
            PostPush push{ makePostParams(lighting.toneMapper, lighting.exposure, lighting.grade), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f),
                           glm::vec4(0.0f) };
            push.post.tone.z = 1.0f; // an RGBA8 target: the shader encodes sRGB
            list.pushConstants(tonemap, rhi::kFragment, 0, sizeof push, &push);
            list.draw(3, 1, 0, 0);

            if (!o.shot.empty()) {
                const std::vector<uint8_t> pixels = device.readPixels(display);
                const double ms = double(SDL_GetTicksNS() - start) / 1e6;
                if (!stbi_write_png(o.shot.c_str(), int(o.width), int(o.height), 4, pixels.data(), int(o.width) * 4))
                    throw std::runtime_error("can't write " + o.shot);
                std::printf("gl_view: wrote %s (%.1f ms, the frame and the read-back)\n", o.shot.c_str(), ms);
            } else {
                int w = 0, h = 0;
                SDL_GetWindowSizeInPixels(window, &w, &h);
                device.presentToWindow(display, uint32_t(w), uint32_t(h));
                SDL_GL_SwapWindow(window);
            }
        }
        device.destroyTarget(display);
        device.destroyTarget(scene);
        device.destroyTarget(shadow);
    }
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

} // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--es") o.es = true;
        else if (a == "--no-ground") o.ground = false;
        else if (a == "--fov" && more) o.fov = std::stof(argv[++i]);
        else if (a == "--mood" && more) o.mood = argv[++i];
        else if (a == "--shot" && more) o.shot = argv[++i];
        else if (a == "--eye" && more) o.eyeSet = parseVec(argv[++i], o.eye);
        else if (a == "--at" && more) o.atSet = parseVec(argv[++i], o.at);
        else if (a == "--size" && more) {
            std::string_view size = argv[++i];
            o.width = kke::takeNumber<unsigned>(size).value_or(o.width);
            if (kke::takeChar(size, 'x')) o.height = kke::takeNumber<unsigned>(size).value_or(o.height);
        }
        else if (o.model.empty() && a[0] != '-') o.model = a;
        else {
            std::fprintf(stderr, "usage: kke_gl_view <model> [--mood name] [--es] [--shot out.png] [--eye x,y,z] [--at x,y,z] [--size WxH] [--fov deg] [--no-ground]\n");
            return 2;
        }
    }
    if (o.model.empty()) {
        std::fprintf(stderr, "usage: kke_gl_view <model> [--mood name] [--es] [--shot out.png] [--eye x,y,z] [--at x,y,z] [--size WxH] [--fov deg] [--no-ground]\n");
        return 2;
    }
    try {
        return run(o);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kke_gl_view: %s\n", e.what());
        return 1;
    }
}
