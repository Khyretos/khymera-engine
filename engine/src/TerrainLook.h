#pragma once
// TerrainLook: textured terrain layers on the GPU (ENG-F76, docs/TERRAIN.md).
#include "khy/Terrain.h"
#include "khy/rhi/Device.h"
#include "khy/VirtualTexturePages.h"


#include <array>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace khy {

class Application;
class VirtualTexture;
class DynamicMeshRenderer;
class Pipeline;
class Texture;
struct RenderContext;
namespace rhi {
class BindGroupLayout;
class Buffer;
}

// How a khy::Terrain looks up close, after Terrain3D (MIT): a control map
// texture with every sample's four layer weights (Terrain::controlMap),
// and one colour texture per layer, blended per pixel by terrain.frag
// with height blending, triplanar sides on steep ground and detiling.
// A layer with an image (TerrainLayer::texture: a CC0 ground photo, say)
// shows it; one without shows a ground pattern made from its colour
// (terrainGroundPattern). Chunk meshes stay what Terrain::buildMesh makes;
// this only changes how they are shaded.
class TerrainLook {
public:
    explicit TerrainLook(Application& app);
    ~TerrainLook();
    TerrainLook(const TerrainLook&) = delete;
    TerrainLook& operator=(const TerrainLook&) = delete;

    // Finds a layer image by its name (relative, in the game's folders):
    // the path to load, or "" when there is none.
    std::function<std::string(const std::string&)> resolve;

    float heightBlend = 0.5f; // 0: blend by painted weight only; higher: stones and tufts stand out more
    bool triplanar = true;    // textures cliffs from the side too
    float detiling = 0.6f;    // 0..1: how much a second, turned lookup hides the repeat

    // Virtual texturing (ENG-F09, khy/VirtualTexture.h), a second mode beside the
    // live blend: the layers are blended once into 128 px pages of one huge
    // texture over the whole terrain, made as the screen wants them, and each pixel
    // reads its page instead of every layer from up to three sides. Painting,
    // sculpting and layer changes make the touched pages again.
    // Only where the GPU can (fragment shaders write buffers) and the player lets it
    // (Application::virtualTextureQuality); otherwise the live blend, as before.
    bool virtualTexture = false;
    float texelsPerMetre = 64.0f; // the virtual texture's sharpness (capped at 131072 texels across)
    float liveSteepness = 1.0f;   // 1 - normal.y from where the layers blend live; 1: never (the bake is triplanar already)
    uint32_t bakesPerFrame = 24;  // pages made a frame at most
    // How the pages are kept (VirtualTextureOptions): atlas mips (hardware trilinear),
    // BC3-compressed pages, one feedback pixel in 4x4 or 8x8.
    VirtualTextureOptions virtualOptions;
    // The virtual texture in use now, or null (off, not supported, the player turned it off).
    bool hasVirtualTex() const { return m_vt != nullptr; }
    // Its page cache's numbers (all zero when there is none).
    VirtualTextureStats virtualStats() const;
    // The options in use (compressed falls back to off where the GPU lacks BC3).
    VirtualTextureOptions virtualOptionsInUse() const;
    // Drawing from it this frame (made, its first page in).
    bool drawsVirtual() const;

    // These samples' weights changed (painting, or sculpting under autoRock).
    void markControl(const Terrain::Rect& r);
    void markAll();
    // Catches the GPU copies up with `t`: the layer textures when their
    // settings changed, the control map at most every `controlInterval`
    // seconds while it keeps changing.
    void sync(const Terrain& t, float dt);
    float controlInterval = 0.1f;
    // True when it is ready to draw.
    bool ready() const { return static_cast<bool>(m_set); }
    // Draws one chunk mesh (world space, from Terrain::buildMesh) with this look.
    void draw(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t);
    // Draws one voxel chunk (khy::ScriptVoxels, world space) with `t`'s layers: the layer of each vertex comes in its
    // uv (ScriptVoxels::layerUv), triplanar always (voxel_ground.frag). False when it can't draw (not ready, or
    // the shader isn't there): the caller draws the chunk's own colours.
    bool drawVoxels(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t);

    size_t controlUploads() const { return m_controlUploads; } // control maps sent so far
    // What each layer shows now: the image's path, or "pattern:<kind>".
    const std::array<std::string, Terrain::kLayers>& layerSources() const { return m_sources; }

private:
    void rebuildSet();
    void syncVirtual(const Terrain& t, bool layersChanged, const Terrain::Rect& controlTouched, bool controlAll);
    void rebuildVirtualSets();
    void bakePages(rhi::CommandList& list, std::span<const vt::BakeJob> jobs);
    void retireGroup(uint64_t& group);
    Application& m_app;
    std::unique_ptr<rhi::BindGroupLayout> m_layout;
    std::unique_ptr<Pipeline> m_pipeline;
    std::unique_ptr<Pipeline> m_voxelPipeline; // voxel_ground.frag, null when it couldn't be made
    rhi::BindGroup m_set{};
    uint64_t m_group = 0; // rhi::BindGroup handle of m_set
    std::vector<uint8_t> m_control;
    int m_controlSamples = 0;
    Terrain::Rect m_controlDirty;
    bool m_controlAll = true;
    float m_sinceControl = 1e9f;
    // A texture made here (khy::Texture on Vulkan, rhi::Texture on GL) and how a bind group names it.
    struct Made {
        std::shared_ptr<void> keep;
        rhi::TextureRef ref{};
    };
    Made make(const uint8_t* rgba, uint32_t width, uint32_t height, bool linearData);
    Made m_controlTexture;
    std::array<Made, Terrain::kLayers> m_patterns;                 // made here (no image)
    std::array<rhi::TextureRef, Terrain::kLayers> m_layerTextures{}; // what is bound per layer
    std::array<bool, Terrain::kLayers> m_layerReady{};
    std::array<std::string, Terrain::kLayers> m_keys, m_sources;
    size_t m_controlUploads = 0;

    // Virtual texturing: the texture, the draw pipeline and set (the live set's
    // bindings plus page table, atlas and feedback), the bake pipeline and set
    // (the layers plus heights and this frame's pages), the heights on the GPU.
    std::unique_ptr<VirtualTexture> m_vt;
    std::unique_ptr<rhi::BindGroupLayout> m_vtLayout, m_bakeLayout;
    std::unique_ptr<Pipeline> m_vtPipeline, m_bakePipeline;
    rhi::BindGroup m_vtSet{}, m_bakeSet{};
    uint64_t m_vtGroup = 0, m_bakeGroup = 0;
    std::shared_ptr<rhi::Buffer> m_heights, m_jobs;
    uint64_t m_heightsVersion = ~0ull;
    size_t m_vtCacheBytes = 0;
    VirtualTextureOptions m_vtOptions;
    std::string m_vtKey; // the look the pages were made with
    struct BakePushData {
        glm::vec4 area, scale, tint[Terrain::kLayers], options, bake;
    } m_bakePush{};
    static constexpr uint32_t kMaxJobs = 64;
};

} // namespace khy
