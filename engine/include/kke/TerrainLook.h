#pragma once
// TerrainLook: textured terrain layers on the GPU (ENG-F76, docs/TERRAIN.md).
#include "kke/Terrain.h"
#include "kke/rhi/Device.h"

#include <volk.h>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kke {

class Application;
class DynamicMeshRenderer;
class Pipeline;
class Texture;
struct RenderContext;
namespace rhi {
class BindGroupLayout;
}

// How a kke::Terrain looks up close, after Terrain3D (MIT): a control map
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

    // These samples' weights changed (painting, or sculpting under autoRock).
    void markControl(const Terrain::Rect& r);
    void markAll();
    // Catches the GPU copies up with `t`: the layer textures when their
    // settings changed, the control map at most every `controlInterval`
    // seconds while it keeps changing.
    void sync(const Terrain& t, float dt);
    float controlInterval = 0.1f;
    bool ready() const { return m_set != VK_NULL_HANDLE; }
    // Draws one chunk mesh (world space, from Terrain::buildMesh) with this look.
    void draw(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t);

    size_t controlUploads() const { return m_controlUploads; } // control maps sent so far
    // What each layer shows now: the image's path, or "pattern:<kind>".
    const std::array<std::string, Terrain::kLayers>& layerSources() const { return m_sources; }

private:
    void rebuildSet();
    Application& m_app;
    std::unique_ptr<rhi::BindGroupLayout> m_layout;
    std::unique_ptr<Pipeline> m_pipeline;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    uint64_t m_group = 0; // rhi::BindGroup handle of m_set
    std::vector<uint8_t> m_control;
    int m_controlSamples = 0;
    Terrain::Rect m_controlDirty;
    bool m_controlAll = true;
    float m_sinceControl = 1e9f;
    // A texture made here (kke::Texture on Vulkan, rhi::Texture on GL) and how a bind group names it.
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
};

} // namespace kke
