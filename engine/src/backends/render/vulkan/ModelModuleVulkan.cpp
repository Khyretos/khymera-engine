// ModelModule's Vulkan half (task 221): the GPU culling (GpuCuller) and the ray
// tracing stand-ins (RayScene), both classes of the Vulkan backend. ModelModule.cpp
// keeps the models, instances, skinning and the draws through khy::rhi.
#include "khy/modules/ModelModule.h"
#include "modules/ModelModuleParts.h"
#include "khy/TextureStreaming.h"
#include "khy/Parse.h"
#include "khy/AnimCompress.h"
#include "khy/AnimEdits.h"
#include "khy/AnimPlayer.h"
#include "khy/Platform.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/Impostor.h"
#include "khy/LiveWatch.h"
#include "khy/LodChain.h"
#include "khy/ModelCache.h"
#include "khy/EngineSettings.h"
#include "khy/Morph.h"
#include "khy/modules/SettingsModule.h"
#include "khy/DrawOrder.h"
#include "ShaderFile.h"
#include "GpuCuller.h"
#include "khy/Application.h"
#include "khy/GpuSkin.h"
#include "khy/InteriorColor.h"
#include "khy/MeshLod.h"
#include "khy/Occlusion.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/Profiler.h"
#include "RayScene.h"
#include "VulkanCommandList.h"
#include "VulkanRenderer.h"
#include "VulkanShadowMap.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <string>
#include <iterator>
#include <utility>
#include "GpuCuller.h"
#include "RayScene.h"
#include "VulkanDevice.h"

namespace khy {

template <class T>
void BackendDelete<T>::operator()(T* object) const {
    delete object;
}
template struct BackendDelete<GpuCuller>;

void ModelModule::startGpuCuller(Application& app) {
    // Instanced variants and GPU culling write the same per-instance records.
    static_assert(sizeof(InstanceGpu) == GpuCuller::kInstanceStride, "gpu_cull.comp's Instance must match InstanceGpu");
    if (app.device().drawIndirectFirstInstance()) m_gpuCuller = std::make_unique<GpuCuller>(app.device());
}

void ModelModule::stopGpuCuller() { m_gpuCuller.reset(); }

namespace {

float linearChannel(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

// A mesh part's colour as it mostly looks: the material's colour times its
// texture's dominant colour where the part's UVs fall (a Synty atlas holds
// many colours; this is the one this part uses most).
glm::vec4 partColor(const ModelData& data, const ModelMesh& mesh) {
    glm::vec3 c(1.0f);
    if (mesh.material < data.materials.size()) {
        const ModelMaterial& m = data.materials[mesh.material];
        c = m.baseColor;
        if (!m.albedoTexture.empty()) {
            std::vector<glm::vec2> uvs;
            uvs.reserve(mesh.vertices.size());
            for (const ModelVertex& v : mesh.vertices) uvs.push_back(v.uv);
            const InteriorFill fill = interiorFillFromTexture(m.albedoTexture, uvs);
            if (fill.valid) c *= glm::vec3(linearChannel(fill.dominant.r), linearChannel(fill.dominant.g), linearChannel(fill.dominant.b));
        }
    }
    return glm::vec4(c, 1.0f);
}


constexpr uint32_t kNoRayGeometry = ~0u; // a skinned part with nothing to trace (RayScene ignores it)
} // namespace

// GPU skinning, every drawn frame (paused too, so both frame slots hold
// the pose being drawn): the bone matrices of every visible skinned
// instance on the skinning threads, then one dispatch per part. No frustum
// test: the views' frustums aren't known yet and the GPU's share is small.
// The GPU's groups and draws: one draw per group, level and model part, for
// groups with a copy the GPU draws. A group's copies of one pass start at its
// base; room for every member (a copy is in one level at a time).
void ModelModule::rebuildGpuLayout() {
    m_gpuGroupsStale = true; // the groups' boxes are all redone (gatherGpuGroups)
    m_gpuLayoutDirty = false;
    m_gpuDraws.clear();
    if (!m_gpuCuller) return;
    m_gpuLevels = m_autoLod ? static_cast<uint32_t>(m_lodSwitch.size()) + 1 : 1;
    GpuCuller::Layout layout;
    layout.levels = m_gpuLevels;
    const auto& groups = m_drawGroups.groups();
    layout.groups.resize(groups.size());
    std::vector<uint8_t> used(groups.size(), 0);
    for (uint32_t s = 0; s < m_gpuSlots.size(); ++s) {
        const GpuCullSlot& slot = m_gpuSlots.at(s);
        if ((slot.info.y & kGpuCullDrawn) && slot.info.x < used.size()) used[slot.info.x] = 1;
    }
    // Each draw with what decides the state it needs, to sort by: the shadow passes change pipeline only between
    // solid and cut-out parts (and textures between cut-out ones), the camera pass between textures and material
    // values. Sorted that way, a pass is long runs of draws in one state, each run one multi-draw call.
    struct Entry {
        GpuCuller::Draw draw;
        GpuDrawRef ref;
        bool cutout;
        rhi::BindGroup tex;
        const GpuMaterial* mat;
        uint32_t texRank = 0, matRank = 0; // the order tex and mat first came in (handles and addresses differ run to run)
    };
    std::vector<Entry> entries;
    uint32_t base = 0;
    for (uint32_t g = 0; g < groups.size(); ++g) {
        const auto& group = groups[g];
        const LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
        const uint32_t levels = lm.anyLod ? m_gpuLevels : 1;
        layout.groups[g] = glm::uvec2(base, levels);
        base += static_cast<uint32_t>(group.members.size());
        if (!used[g]) continue;
        const rhi::BindGroup texture{ group.key.texture };
        const ModelId model = static_cast<ModelId>(group.key.model);
        for (uint32_t part = 0; part < lm.meshes.size(); ++part) {
            const GpuMesh& gm = lm.meshes[part];
            const Arena::Part* at = m_arenaOn && placeInArena(model, part, gm) ? m_arena->find((static_cast<uint64_t>(model) << 32) | part) : nullptr;
            const GpuMaterial& mat = lm.materials[gm.material];
            rhi::BindGroup tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
            if (texture && mat.albedo) tex = texture;
            for (uint32_t l = 0; l < levels; ++l) {
                const GpuLod* level = lodIndices(gm, static_cast<int>(l));
                Entry e{};
                e.draw.groupLevel = g * m_gpuLevels + l;
                e.draw.indexCount = level ? level->count : gm.mesh->indexCount();
                if (at) {
                    e.draw.vertexOffset = static_cast<int32_t>(at->vertexBase);
                    e.draw.firstIndex = at->fullFirst;
                    if (level) {
                        const size_t which = static_cast<size_t>(level - gm.lods.data());
                        e.draw.firstIndex = at->lodFirst.at(which);
                    }
                }
                e.ref = { model, part, static_cast<int>(l), texture, group.key.overlay, g, at != nullptr };
                e.cutout = mat.cutout;
                e.tex = tex;
                e.mat = &mat;
                entries.push_back(e);
            }
        }
    }
    // Sorted by rank, never by handle or address: those change from run to run (where the driver and the heap
    // put things), and so did the draw order with them, which coplanar and cut-out copies show (two runs of one
    // build differed by a few pixel levels). Equal ranks are still equal state, so runs of one state stay together.
    {
        std::unordered_map<rhi::BindGroup, uint32_t> texRanks;
        std::unordered_map<const GpuMaterial*, uint32_t> matRanks;
        for (Entry& e : entries) {
            e.texRank = texRanks.try_emplace(e.tex, static_cast<uint32_t>(texRanks.size())).first->second;
            e.matRank = matRanks.try_emplace(e.mat, static_cast<uint32_t>(matRanks.size())).first->second;
        }
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& x, const Entry& y) {
        if (x.ref.arena != y.ref.arena) return x.ref.arena > y.ref.arena; // the arena's first, one binding
        if (x.cutout != y.cutout) return x.cutout < y.cutout;
        if (x.texRank != y.texRank) return x.texRank < y.texRank;
        if (x.ref.overlay != y.ref.overlay) return x.ref.overlay < y.ref.overlay;
        if (x.matRank != y.matRank) return x.matRank < y.matRank;
        return false; // then group, level, part, as made
    });
    for (const Entry& e : entries) {
        layout.draws.push_back(e.draw);
        m_gpuDraws.push_back(e.ref);
    }
    layout.capacity = base;
    m_gpuCuller->setLayout(std::move(layout));
}

void ModelModule::recordGpuCulling(rhi::CommandList& list) {
    const Application::FrameViews& fv = m_app->frameViews();
    const bool wanted = m_gpuCullMode == 1 || (m_gpuCullMode < 0 && m_gpuEligible >= kGpuCullingFrom);
    const bool was = m_gpuCulling;
    m_gpuCulling = m_gpuCuller && wanted && m_instancing && m_showMeshes && fv.count > 0 && m_gpuEligible > 0;
    if (m_gpuCulling != was) log::get(name())->info("GPU culling {} ({} rigid copies)", m_gpuCulling ? "on" : "off", m_gpuEligible);
    if (!m_gpuCulling) return;
    if (m_gpuLayoutDirty) {
        KHY_PROFILE_SCOPE("Models: GPU layout rebuilt");
        rebuildGpuLayout();
    }
    {
        KHY_PROFILE_SCOPE("Models: arena copies");
        recordArenaCopies(list);
    }
    if (m_gpuDraws.empty()) {
        m_gpuCulling = false;
        return;
    }
    // Each view, then its cascades: pass = view * (1 + cascades) + 0 or 1 + c.
    std::vector<std::array<glm::vec4, 6>> planes;
    planes.reserve(static_cast<size_t>(fv.count) * (1 + ShadowMap::kCascades));
    auto add = [&](const glm::mat4& viewProj) {
        const Frustum f = Frustum::fromViewProj(viewProj);
        std::array<glm::vec4, 6> p;
        for (int i = 0; i < 6; ++i) p[static_cast<size_t>(i)] = f.planes[i];
        planes.push_back(p);
    };
    std::vector<float> minRadius; // PF6: 0 for the views, the cascade's own for its casters
    minRadius.reserve(planes.capacity() + 1);
    std::vector<uint8_t> lodBias; // PF6: casters of the far cascades one level coarser (KHY_SHADOW_LOD_BIAS=n, 0 = off)
    lodBias.reserve(planes.capacity() + 1);
    for (uint32_t v = 0; v < fv.count; ++v) {
        add(fv.viewProj[v]);
        minRadius.push_back(0.0f);
        lodBias.push_back(0);
        for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
            add(fv.cascades[v][c]);
            minRadius.push_back(shadowMinRadius(fv.cascades[v][c]));
            // The two far cascades take the setting, the one before them one level less (the nearest cascade never).
            const int setting = m_app->shadowLodBias();
            lodBias.push_back(static_cast<uint8_t>(c >= ShadowMap::kCascades / 2 ? setting : c + 1 == ShadowMap::kCascades / 2 ? std::max(setting - 1, 0) : 0));
        }
    }
    // Cross-fades (first view, as updateLods and buildBatches): one more pass with view 0's planes holds the
    // fading copies at the level they leave.
    m_gpuFadePass = ~0u;
    if (m_lodFade > 0.0f) {
        m_gpuFadePass = static_cast<uint32_t>(planes.size());
        add(fv.viewProj[0]);
    }
    // PF7: occlusion for one view. The occluders' pass (view 0's planes, only what pass 0 saw last frame) is drawn
    // into the occluders' depth below, and pass 0 is culled against its pyramid after that.
    m_gpuOccluderPass = ~0u;
    // Not while levels cross-fade: a fading copy is dithered in the camera pass, solid in the occluders.
    const bool occlusion = m_gpuOcclusion && fv.count == 1 && m_gpuFadePass == ~0u;
    if (occlusion) {
        m_gpuOccluderPass = static_cast<uint32_t>(planes.size());
        add(fv.viewProj[0]);
        auto& shadowMap = static_cast<VulkanShadowMap&>(m_app->shadowMap());
        m_gpuCuller->hiz().ensure(static_cast<VulkanRenderer&>(m_app->renderer()).renderExtent(), shadowMap.renderPass(), shadowMap.format());
    }
    // updateLods' choice, made on the GPU from the first view's camera.
    GpuCuller::Lod lod;
    lod.on = m_autoLod && !m_lodSwitch.empty();
    lod.eye = fv.eye[0];
    // updateLods' limits for the first view: the shader decides exactly as it would.
    lod.limits = lodLimits(m_lodSwitch, fv.proj[0][1][1] != 0.0f ? 1.0f / std::fabs(fv.proj[0][1][1]) : 0.0f, m_lodBiasNow);
    lod.fadePass = m_gpuFadePass;
    lod.fadeStep = m_gpuFadeStep;
    lod.occlusion = { occlusion, m_gpuOccluderPass, fv.viewProj[0] };
    lod.minRadius = std::move(minRadius); // the fade pass (after these) gets 0
    m_gpuLodBias = lodBias;
    lod.lodBias = std::move(lodBias);
    m_gpuFadeStep = 0.0f; // the next record without an update in between: no time has passed
    if constexpr (dev::kEnabled) {
        // Every ten seconds or so, in development builds: how many indirect draws the passes recorded.
        if (++m_gpuLogTick % 600 == 1 && m_gpuDrawsRecorded + m_gpuDrawsSkipped > 0)
            log::get(name())->info("GPU culling: {} draws recorded last frame, {} skipped (outside the pass or at no copy's level)",
                                   m_gpuDrawsRecorded, m_gpuDrawsSkipped);
    }
    {
        KHY_PROFILE_SCOPE("Models: GPU groups gathered");
        gatherGpuGroups(lod.limits, lod.eye, lod.on);
    }
    {
        KHY_PROFILE_SCOPE("Models: GPU culler recorded");
        m_gpuCuller->record(list, m_app->frameSlot(), m_gpuSlots, planes, lod);
    }
    m_gpuPlanes = std::move(planes);
    if (occlusion) {
        KHY_PROFILE_SCOPE("Models: GPU occlusion");
        HiZOcclusion& hiz = m_gpuCuller->hiz();
        const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
        hiz.beginDepth(cmd);
        m_drawingOccluders = true; // the casters' depth shaders, culling back faces as the camera pass does
        drawGpuCulled(list, m_gpuOccluderPass, true, &fv.viewProj[0], nullptr, true);
        m_drawingOccluders = false;
        hiz.endDepthAndBuild(cmd);
        m_gpuCuller->recordLate(list, m_app->frameSlot());
    }
}

bool ModelModule::drawGpuCulled(rhi::CommandList& list, uint32_t pass, bool shadow, const glm::mat4* lightViewProj,
                                Pipeline* camera, bool prepass) {
    if (!m_gpuCulling || m_gpuDraws.empty()) return false;
    Pipeline& pipe = shadow ? (m_drawingOccluders ? *m_occluderPipeline : *m_instancedShadowPipeline) : camera ? *camera : *m_instancedPipeline;
    pipe.bind(list);
    list.bindVertexBuffer(1, m_gpuCuller->instancesRef(), 0);
    const rhi::BufferRef commands = m_gpuCuller->commandsRef();
    std::optional<ShadowBinder> caster;
    if (shadow) {
        ShadowPushConstants pc{ *lightViewProj, glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)) };
        list.pushConstants(pipe, rhi::kVertex, 0, sizeof(pc), &pc);
        caster.emplace(ShadowBinder{ list, pipe, m_drawingOccluders ? m_cutoutOccluderPipeline.get() : m_cutoutInstancedShadowPipeline.get(), pc, &pipe });
    }
    // The groups this pass can see (their box in its frustum) and, but in the cross-fade pass (it draws the level
    // each fading copy leaves), the levels their copies can be at: the other draws would draw nothing.
    Frustum frustum;
    const bool cull = m_gpuDrawSkip && pass < m_gpuPlanes.size() && m_gpuGroupCull.size() == m_drawGroups.groups().size();
    if (cull) {
        for (int p = 0; p < 6; ++p) frustum.planes[p] = m_gpuPlanes[pass][static_cast<size_t>(p)];
        m_gpuGroupSeen.assign(m_gpuGroupCull.size(), 0);
    }
    const bool allLevels = pass == m_gpuFadePass;
    // A shadow pass with a level bias draws copies up to that many levels coarser than the camera's.
    const uint32_t bias = shadow && pass < m_gpuLodBias.size() ? m_gpuLodBias[pass] : 0u;
    auto empty = [&](const GpuDrawRef& d) {
        const GpuGroupCull& c = m_gpuGroupCull[d.group];
        uint8_t& seen = m_gpuGroupSeen[d.group];
        if (seen == 0) seen = c.levels != 0 && frustum.intersectsAabb(c.lo, c.hi) ? 1 : 2;
        const uint32_t possible = gpuCullPossibleLevels(c.levels, bias);
        return seen == 2 || (!allLevels && !((possible >> static_cast<uint32_t>(d.lod)) & 1u));
    };
    // Runs: draws in a row that need the same state are one call (several indirect commands when the device
    // draws them so). Draws the culling above knows are empty don't break a run (they draw nothing whatever is
    // bound); a long stretch of them ends it.
    constexpr uint32_t kGap = 32;
    // What a draw needs bound. Shadows: the solid or the cut-out pipeline (and a cut-out's texture). Camera:
    // the texture and the material's push constants.
    struct State {
        const Pipeline* pipeline = nullptr;
        rhi::BindGroup set{};
        PushConstants pc{};
        bool skip = false; // an occluder that can't be drawn exactly (PF7)
    };
    auto stateOf = [&](const GpuDrawRef& d, const GpuMaterial& mat) {
        State st;
        if (caster && m_drawingOccluders) {
            // PF7: exactly the texels the camera pass keeps (model_main.glsl cuts alpha < 0.5 out of every material
            // but an opaque one, from the texture it binds), so no hole in a wall or window hides what shows through.
            rhi::BindGroup set = mat.textureSet ? mat.textureSet : m_defaultSurface;
            if (d.textureOverride && mat.albedo) set = d.textureOverride;
            const bool cut = !mat.opaque && set;
            st.skip = cut && !caster->cutout; // no cut-out shaders: such a part hides nothing
            st.pipeline = cut ? caster->cutout : &caster->plain;
            st.set = cut ? set : rhi::BindGroup{};
            return st;
        }
        if (caster) {
            const bool cut = mat.cutout && caster->cutout && mat.textureSet;
            st.pipeline = cut ? caster->cutout : &caster->plain;
            st.set = cut ? mat.textureSet : rhi::BindGroup{};
            return st;
        }
        st.set = mat.textureSet ? mat.textureSet : m_defaultSurface;
        if (d.textureOverride && mat.albedo) st.set = d.textureOverride;
        st.pc = PushConstants{ glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)),
                               glm::vec4(mat.metallic, mat.roughness, d.overlay ? m_overlayTile : 0.0f, m_overlayStrength),
                               glm::vec4(mat.color, 0.0f),
                               glm::vec4(0.0f, 2.0f, 0.0f, static_cast<float>(st.set == mat.textureSet ? mat.feedback : 0u)),
                               glowPush(mat) };
        return st;
    };
    State bound;
    bool stateSet = false;
    auto sameAsBound = [&](const State& st) {
        if (!stateSet) return false;
        if (caster) return st.pipeline == bound.pipeline && st.set == bound.set;
        return st.set == bound.set && std::memcmp(&st.pc, &bound.pc, sizeof(PushConstants)) == 0;
    };
    auto apply = [&](const State& st) {
        if (caster) {
            caster->use(st.pipeline == caster->cutout, st.set);
        } else {
            if (!stateSet || st.set != bound.set) list.bindGroups(pipe, 2, std::span<const rhi::BindGroup>(&st.set, 1));
            if (!stateSet || std::memcmp(&st.pc, &bound.pc, sizeof(PushConstants)) != 0)
                list.pushConstants(pipe, rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants), &st.pc);
        }
        bound = st;
        stateSet = true;
    };
    bool arenaBound = false;
    bool open = false;
    uint32_t runStart = 0, runEnd = 0;
    auto flush = [&] {
        if (!open) return;
        const uint32_t count = runEnd - runStart;
        if (m_multiDraw) {
            list.drawIndexedIndirect(commands, m_gpuCuller->commandOffset(pass, runStart), count, GpuCuller::kCommandStride);
            if (!caster && !prepass) ++m_drawCalls;
        } else {
            for (uint32_t k = runStart; k < runEnd; ++k)
                list.drawIndexedIndirect(commands, m_gpuCuller->commandOffset(pass, k), 1, GpuCuller::kCommandStride);
            if (!caster && !prepass) m_drawCalls += count;
        }
        open = false;
    };
    for (uint32_t i = 0; i < m_gpuDraws.size(); ++i) {
        const GpuDrawRef& d = m_gpuDraws[i];
        if (cull && empty(d)) {
            if (!prepass) ++m_gpuDrawsSkipped;
            if (open && i - runEnd >= kGap) flush();
            continue;
        }
        if (!prepass) ++m_gpuDrawsRecorded;
        const LoadedModel& lm = *m_models.at(d.model);
        const GpuMesh& gm = lm.meshes[d.part];
        const State st = stateOf(d, lm.materials[gm.material]);
        if (st.skip) {
            flush();
            continue;
        }
        if (!d.arena) {
            // Not in the shared buffers: its own buffers, one draw.
            flush();
            if (!sameAsBound(st)) apply(st);
            if (const GpuLod* level = lodIndices(gm, d.lod)) {
                list.bindVertexBuffer(0, gm.mesh->vertexBuffer().ref(), 0);
                list.bindIndexBuffer(level->indices->ref(), 0, rhi::IndexType::U32);
            } else {
                gm.mesh->bind(list);
            }
            arenaBound = false;
            list.drawIndexedIndirect(commands, m_gpuCuller->commandOffset(pass, i), 1, GpuCuller::kCommandStride);
            if (!caster && !prepass) ++m_drawCalls;
            continue;
        }
        if (open && sameAsBound(st)) {
            runEnd = i + 1; // joins the run, the empty draws before it too
            continue;
        }
        flush();
        if (!sameAsBound(st)) apply(st);
        if (!arenaBound) {
            list.bindVertexBuffer(0, m_arena->vertices()->ref(), 0);
            list.bindIndexBuffer(m_arena->indices()->ref(), 0, rhi::IndexType::U32);
            arenaBound = true;
        }
        open = true;
        runStart = i;
        runEnd = i + 1;
    }
    flush();
    return true;
}

// Developer check, KHY_LOD_DUMP=<frame>:<file>: every rigid copy's first-view level at that frame (slot, level,
// fade-from, fade, sphere), from the GPU's state with GPU culling on and from the CPU's with it off. Two runs, one
// with KHY_GPU_CULLING=0 and one with 1, should write the same file (docs/OPTIMIZATION.md #58).
void ModelModule::lodDumpCheck() {
    if (m_lodDumpAt == 0) {
        m_lodDumpAt = -1;
        const char* v = dev::env("KHY_LOD_DUMP");
        const char* colon = v ? std::strchr(v, ':') : nullptr;
        if (colon && colon[1]) {
            m_lodDumpAt = khy::toInt(v);
            m_lodDumpPath = colon + 1;
        }
    }
    if (m_lodDumpAt < 0) return;
    auto write = [&](const std::vector<std::array<uint32_t, 3>>& rows) {
        std::FILE* f = std::fopen(m_lodDumpPath.c_str(), "w");
        if (!f) return;
        for (uint32_t s = 0; s < rows.size() && s < m_gpuSlots.size(); ++s) {
            const GpuCullSlot& slot = m_gpuSlots.at(s);
            if (!(slot.info.y & kGpuCullDrawn)) continue;
            float fade;
            std::memcpy(&fade, &rows[s][2], sizeof(float));
            std::fprintf(f, "%u %u %d %.9g %.9g %.9g %.9g %.9g\n", s, rows[s][0], static_cast<int>(rows[s][1]), static_cast<double>(fade), static_cast<double>(slot.sphere.x), static_cast<double>(slot.sphere.y),
                         static_cast<double>(slot.sphere.z), static_cast<double>(slot.sphere.w));
        }
        // After the rows, one "model" line per model drawn: its name, how many copies, and its triangles at the full mesh
        // and at each level (the same for the GPU and the CPU path, so a bare far tree shows as a level with few triangles).
        std::map<ModelId, uint32_t> copies;
        for (const auto& [id, inst] : m_instances)
            if (inst.gpuSlot >= 0 && static_cast<size_t>(inst.gpuSlot) < rows.size() && (m_gpuSlots.at(static_cast<uint32_t>(inst.gpuSlot)).info.y & kGpuCullDrawn)) ++copies[inst.model];
        for (const auto& [model, count] : copies) {
            const ModelLods lods = modelLods(model);
            const auto found = m_models.find(model);
            std::fprintf(f, "model %s copies %u triangles %zu levels", found == m_models.end() ? "?" : found->second->data.sourcePath.c_str(), count, lods.full);
            for (const size_t tris : lods.levels) std::fprintf(f, " %zu", tris);
            std::fprintf(f, "%s\n", lods.card ? " card" : "");
        }
        std::fclose(f);
        log::get(name())->info("KHY_LOD_DUMP: frame {} levels ({}) written to {}", m_lodDumpAt, m_gpuCulling ? "GPU" : "CPU", m_lodDumpPath);
        m_lodDumpAt = -1;
    };
    const uint32_t frameSlot = m_app->frameSlot();
    std::vector<uint32_t> raw;
    if (m_gpuCuller && m_gpuCuller->takeLodDump(frameSlot, raw)) {
        std::vector<std::array<uint32_t, 3>> rows(raw.size() / 4);
        for (size_t s = 0; s < rows.size(); ++s) {
            const bool mine = s < m_gpuSlots.size() && (raw[s * 4] >> 4) == m_gpuSlots.at(static_cast<uint32_t>(s)).info.z;
            uint32_t one;
            const float full = 1.0f;
            std::memcpy(&one, &full, sizeof(float));
            rows[s] = mine ? std::array<uint32_t, 3>{ raw[s * 4] & 15u, raw[s * 4 + 1] == 15u ? ~0u : raw[s * 4 + 1], raw[s * 4 + 2] }
                           : std::array<uint32_t, 3>{ 99u, ~0u, one }; // 99: the GPU's state is another copy's
        }
        write(rows);
        return;
    }
    if (++m_lodDumpCount != m_lodDumpAt) return;
    if (m_gpuCulling) {
        m_gpuCuller->requestLodDump(); // this frame's record(); written once it is back
        return;
    }
    std::vector<std::array<uint32_t, 3>> rows(m_gpuSlots.size(), { 0u, ~0u, 0u });
    for (auto& [id, inst] : m_instances) {
        if (inst.gpuSlot < 0) continue;
        uint32_t fade;
        std::memcpy(&fade, &inst.fade, sizeof(float));
        rows[static_cast<size_t>(inst.gpuSlot)] = { static_cast<uint32_t>(inst.mainLod), inst.fadeFrom < 0 ? ~0u : static_cast<uint32_t>(inst.fadeFrom), fade };
    }
    write(rows);
}

const ModelModule::StandIn& ModelModule::rigidFor(ModelId id, RayScene& scene, bool classic) {
    auto& cache = classic ? m_full : m_standIns;
    if (auto it = cache.find(id); it != cache.end()) return it->second;
    StandIn& out = cache[id];
    const auto model = m_models.find(id);
    if (model == m_models.end()) return out;
    const ModelData& data = model->second->data;
    for (const ModelMesh& m : data.meshes) {
        if (m.skinned || m.indices.size() < 3) continue;
        // Classic: every triangle. KHY: about a tenth of them, over the same vertices.
        const std::vector<uint32_t> indices = classic ? m.indices : simplifyIndices(m, kKhyTriangleShare);
        if (indices.size() < 3) continue;
        std::vector<glm::vec3> positions, normals;
        positions.reserve(m.vertices.size());
        normals.reserve(m.vertices.size());
        for (const ModelVertex& v : m.vertices) {
            positions.push_back(v.position);
            normals.push_back(v.normal);
        }
        const uint32_t geometry = scene.addTriangles(positions, indices, &normals);
        out.parts.push_back({ geometry, partColor(data, m), scene.material(geometry, glm::vec4(1.0f)) });
    }
    return out;
}

void ModelModule::addToRayScene(RayScene& scene, std::vector<RayMaterial>& materials, const RaySceneContext& context) {
    if (scene.id() != m_standInScene || context.classic != m_rayClassic) {
        // A new scene (its geometry was the old one's), or the other kind of ray tracing.
        if (scene.id() == m_standInScene)
            for (const auto& [iid, parts] : m_skinnedRays)
                for (const StandIn::Part& p : parts) scene.remove(p.geometry);
        m_standIns.clear();
        m_full.clear();
        m_skinnedRays.clear();
        m_standInScene = scene.id();
        m_rayClassic = context.classic;
    }
    // Instances gone since last frame: their skinned geometry goes too.
    for (auto it = m_skinnedRays.begin(); it != m_skinnedRays.end();) {
        if (m_instances.count(it->first)) {
            ++it;
            continue;
        }
        for (const StandIn::Part& p : it->second) scene.remove(p.geometry); // (a part never made: no such geometry, nothing done)
        it = m_skinnedRays.erase(it);
    }
    std::unordered_set<InstanceId> refitted;
    uint32_t shown = 0, rigidParts = 0, skinnedParts = 0;
    for (auto& [iid, inst] : m_instances) {
        if (!inst.visible) continue;
        // A carried lamp's own body (setPointShadowCaster false) is left out of the rays too, or the
        // torch would shade its own flame in the ray-traced lamp shadows (Light::rayShadows).
        if (!m_noPointShadow.empty() && std::find(m_noPointShadow.begin(), m_noPointShadow.end(), iid) != m_noPointShadow.end()) continue;
        ++shown;
        for (const StandIn::Part& part : rigidFor(inst.model, scene, context.classic).parts) {
            RayMaterial m = part.material;
            m.color = part.color * glm::vec4(inst.tint, 1.0f);
            materials.push_back(m);
            scene.add(part.geometry, inst.transform, static_cast<uint32_t>(materials.size() - 1));
            ++rigidParts;
        }
        // Skinned parts: their skinned vertices this frame (model space), refitted; KHY over a simplified index list.
        // A shared-pose follower is its leader's geometry, refitted once however many follow it.
        if (inst.skinned.empty()) continue;
        const InstanceId source = inst.leader ? inst.leader : iid;
        Instance& posed = inst.leader ? m_instances.at(inst.leader) : inst;
        const bool refit = refitted.insert(source).second;
        std::vector<StandIn::Part>& parts = m_skinnedRays[source];
        const LoadedModel& lm = *m_models.at(inst.model);
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (!gm.skinned) continue;
            if (si >= posed.skinned.size()) break;
            SkinnedBuffers& sb = posed.skinned[si];
            rhi::Buffer& vb = *sb.vertices[context.frame % Renderer::kMaxFramesInFlight];
            const uint32_t vertexCount = static_cast<uint32_t>(lm.data.meshes[gm.meshIndex].vertices.size());
            uint32_t indexCount = sb.indexCount;
            uint64_t indices = 0;
            const ModelMesh& mesh = lm.data.meshes[gm.meshIndex];
            const std::vector<uint32_t>* cpuIndices = &mesh.indices;
            if (context.classic) {
                if (sb.indices) indices = sb.indices->gpuAddress();
            } else if (const rhi::Buffer* simple = simplifiedIndices(inst.model, gm.meshIndex, indexCount, &cpuIndices)) {
                indices = simple->gpuAddress();
            }
            // One entry per skinned part, in order; a part with nothing to trace keeps an empty one (made once,
            // not again every frame).
            if (parts.size() <= si) parts.resize(si + 1, StandIn::Part{ kNoRayGeometry, glm::vec4(1.0f) });
            if (!indices || indexCount < 3) {
                ++si;
                continue;
            }
            const uint64_t vbAddress = vb.gpuAddress();
            if (parts[si].geometry == kNoRayGeometry) {
                // Software rays build the part's tree from the bind pose on the CPU (nothing waits for the GPU);
                // the refits follow the pose.
                std::vector<glm::vec3> bind;
                const bool cpu = scene.software() && cpuIndices && cpuIndices->size() == indexCount;
                if (cpu) {
                    bind.reserve(mesh.vertices.size());
                    for (const ModelVertex& mv : mesh.vertices) bind.push_back(mv.position);
                }
                parts[si] = { scene.addDynamic(vbAddress, sizeof(Vertex), vertexCount, indices, indexCount, cpu ? &bind : nullptr,
                                               cpu ? cpuIndices : nullptr),
                              partColor(lm.data, mesh) };
            }
            if (refit) scene.refit(*context.list, parts[si].geometry, vbAddress);
            // The hit reads the skinned vertex (khy::Vertex: normal at byte 24; its colour slot isn't a colour here).
            RayMaterial m;
            m.color = parts[si].color * glm::vec4(inst.tint, 1.0f);
            m.vertices = vbAddress;
            m.indices = indices;
            m.stride = sizeof(Vertex);
            m.normalOffset = offsetof(Vertex, normal);
            materials.push_back(m);
            scene.add(parts[si].geometry, inst.transform, static_cast<uint32_t>(materials.size() - 1));
            ++skinnedParts;
            ++si;
        }
    }
    // What the walk did, for a capture (KHY_PROFILE): the instances shown and the parts each kind added.
    Profiler& profiler = Profiler::get();
    static const uint32_t shownId = profiler.intern("rays: model instances"), rigidId = profiler.intern("rays: rigid parts"),
                          skinnedId = profiler.intern("rays: skinned parts");
    profiler.counter(shownId, shown);
    profiler.counter(rigidId, rigidParts);
    profiler.counter(skinnedId, skinnedParts);
}

} // namespace khy
