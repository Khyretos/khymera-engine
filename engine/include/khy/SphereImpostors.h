#pragma once

#include "khy/rhi/Device.h"
#include "khy/Cloth.h"
#include "khy/Mesh.h"
#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/Renderer.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class Application;

// Draws many lit spheres cheaply: one camera-facing quad each, shaded in
// impostor.frag as a real sphere (normal, lighting, shadow, correct
// depth) plus optional incandescent glow. For liquid particles, splashes,
// debris, projectiles — anywhere thousands of little balls beat meshes.
// No per-sphere geometry, no instancing extension needed: one vertex
// buffer per frame in flight, grown to the high-water mark, one draw.
class SphereImpostorRenderer {
public:
    explicit SphereImpostorRenderer(Application& app); // draws through app's renderer; listed in the editor
    ~SphereImpostorRenderer();
    SphereImpostorRenderer(const SphereImpostorRenderer&) = delete; // the editor lists it by address
    SphereImpostorRenderer& operator=(const SphereImpostorRenderer&) = delete;

    // One sphere: where, how big, what colour and how much it glows.
    struct Sphere {
        glm::vec3 center;
        float radius;
        glm::vec3 color;     // sRGB albedo
        float glow = 0.0f;   // 0 = none .. 1 = white-hot
        float roughness = 0.4f;
    };
    // Call from render(); `spheres` is only read during the call.
    void draw(const RenderContext& ctx, const std::vector<Sphere>& spheres);

    // What the editor shows of the last draw (developer builds, task 158,
    // khy/EditorWatch.h): how many, the box round them, the editor's frame tick.
    struct Seen {
        size_t count = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
        float glow = 0.0f; // the hottest
        uint64_t tick = 0;
    };
    // How much was drawn and how much was culled.
    const Seen& seen() const { return m_seen; }

private:
    Application& m_app;
    Seen m_seen;
    std::unique_ptr<Pipeline> m_pipeline;
    std::unique_ptr<rhi::Buffer> m_buffers[Renderer::kMaxFramesInFlight];
    size_t m_capacity[Renderer::kMaxFramesInFlight] = {};
    std::vector<Vertex> m_scratch;
};

// A mesh rebuilt on the CPU now and then (a melting surface, a procedural
// terrain chunk): upload(...) when it changed, draw(...) every frame. Lit
// by cube.vert + glow.frag (uv.x = glow), or translucent (drawTranslucent). Buffers per frame in flight,
// reused; nothing allocated per frame unless the mesh grows.
class DynamicMeshRenderer {
public:
    explicit DynamicMeshRenderer(Application& app); // draws through app's renderer; nothing until upload()
    ~DynamicMeshRenderer();
    DynamicMeshRenderer(const DynamicMeshRenderer&) = delete;
    DynamicMeshRenderer& operator=(const DynamicMeshRenderer&) = delete;
    // Uploads new vertices and indices.
    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    // G472: pieces in their own spaces. When set, draw(), drawSeeThroughFade() and drawShadow() draw each run of the mesh's indices with its
    // own matrix (as the push constant) instead of the whole mesh once: a mesh of pieces made once, moved by matrices. Null: the whole mesh as
    // before. The list must stay valid while it is set (the caller sets it before each draw). Not for ray tracing (the mesh is not in place).
    struct PieceDraw {
        glm::mat4 model{ 1.0f };
        uint32_t firstIndex = 0, indexCount = 0;
    };
    // G472: draw these pieces (each with its matrix and index range) at the next draw(); null: the whole mesh again.
    void usePieceDraws(const std::vector<PieceDraw>* pieces) { m_pieceDraws = pieces; }
    // G396: draw() culls faces for closed meshes (fracture pieces): 0 none (default), 1 back faces, 2 front faces
    // (for a mesh wound the other way). Culled pipelines are made on first use.
    void setFaceCull(int mode) { m_faceCull = mode; }
    // How many indices the mesh holds now (G472: what the piece ranges count up to).
    uint32_t indexTotal() const { return static_cast<uint32_t>(m_indices.size()); }
    // A picture for draw(): the vertex colours times it at uv (Application::textureSet), uv no longer glow; {} = none.
    void setTexture(rhi::BindGroup texture) { m_texture = texture; }
    // A baked lightmap for draw() (task 87, docs/LIGHTMAPS.md): a still mesh whose uv is its place in the mask file
    // (khy::writeLightmaskPng). The key light's live shadow on it is never lighter than the baked one and its sky light
    // is the baked share; no glow, no picture. Loaded once per file for every mesh, again when the file changed (a new
    // bake). "" = none (as before). False when the file won't load (then none).
    bool setLightmap(const std::string& maskFile);
    // The mask file draw() uses ("" = none).
    const std::string& lightmap() const { return m_lightmapFile; }
    // Hidden by the editor's eye on its Scene tree row (19 Dec: every row can be made invisible): nothing drawn, shadow
    // included, while its owner keeps uploading it; shown again with false.
    void setHidden(bool hidden) { m_hidden = hidden; }
    bool hidden() const { return m_hidden; } // setHidden(true) and not shown again yet
    // Draws the mesh.
    void draw(const RenderContext& ctx, const glm::mat4& model = glm::mat4(1.0f), float metallic = 0.0f, float roughness = 0.6f);
    // Draws the mesh into the shadow map.
    void drawShadow(const ShadowRenderContext& ctx, const glm::mat4& model = glm::mat4(1.0f));
    // Translucent material (jelly, gummy, coloured glass, slime): what's
    // behind shows through, filtered by the colour, more so where the
    // surface is seen face-on (thin) than at the edges (thick), with
    // Fresnel reflections, light scattered inside and light shining
    // through from behind. Two passes over the front faces: one
    // multiplies what's already drawn by the transmittance, one adds the
    // light. Draw it after everything opaque. Per vertex: color = tint,
    // uv.x = density (absorption; 0 = clear, ~2-6 = jelly), uv.y =
    // milkiness (0 = clear, 1 = opaque-ish, like panna cotta). With
    // ctx.refraction the first pass bends what's behind instead, by the
    // index of refraction `ior` (water 1.33, glass 1.5; 1 = straight).
    void drawTranslucent(const RenderContext& ctx, const glm::mat4& model = glm::mat4(1.0f), float roughness = 0.08f, float ior = 1.33f);
    // The camera's see-through, blended (Kees 2026-11-26: "a true smooth alpha blend"): a mesh drawn with
    // Lighting::kSeeThroughMark in its metallic is left out of the opaque pass wherever the see-through leaves less than
    // all of it (camera_cutout.glsl); this draws those parts again over what is behind, at that cover. Call it from
    // renderTranslucent with the same metallic and roughness as draw().
    void drawSeeThroughFade(const RenderContext& ctx, const glm::mat4& model = glm::mat4(1.0f), float metallic = 2.0f, float roughness = 0.6f);
    // Makes drawSeeThroughFade's two pipelines now (shared by every renderer), so its first use is not a hitch (G433c:
    // 291 ms on the cloud's software GPU the first time a house wall faded). Cheap once made.
    void prepareSeeThroughFade();
    // Window glass (task 156k): thin panes, not a body. drawTranslucent's
    // volume takes the path as 1 m / cos(view angle), so a pane seen at a
    // glancing angle up close turned milky and bent like a 8 m thick jelly.
    // Here what passes is the two faces' Fresnel loss and the tint over the
    // pane's real path (khy::thinPaneTransmittance), nothing is scattered,
    // nothing bends, and the light added is the sky reflected (Fresnel) and
    // the sun's highlight: clear from both sides, with a reflection. Per
    // vertex: color = tint, uv.x = density (0 = clear); uv.y is unused.
    void drawGlass(const RenderContext& ctx, const glm::mat4& model = glm::mat4(1.0f), float roughness = 0.05f);
    // Fabric (cloth.frag): two-sided, woven, with sheen and thread gloss
    // from the Fabric (khy/Cloth.h). Per vertex: color = sRGB albedo
    // (usually fabric.color), normal, uv = cloth coordinates in metres.
    void drawCloth(const RenderContext& ctx, const Fabric& fabric, const glm::mat4& model = glm::mat4(1.0f));
    // Another lit material for these vertices (khy::TerrainLook): `pipeline`
    // takes cube.vert's vertices and sets 0 and 1 as draw() binds them,
    // `materialSet` as set 2, and `push` (pushSize bytes) as the push
    // constants of `stages` (rhi::kVertex | rhi::kFragment bits).
    void drawWith(const RenderContext& ctx, Pipeline& pipeline, rhi::BindGroup materialSet, const void* push, uint32_t pushSize, uint32_t stages);

    // What ray tracing sees of the mesh (ENG-F02): draw() and drawCloth()
    // add it to the frame's ray scene while ray-traced reflections are on
    // (Application::recordRayDraw): this frame slot's buffers (their
    // addresses; khy::Vertex, 44 bytes), or for KHY and a mesh of more than
    // 20000 triangles a box round the vertices, in their average colour.
    struct RayView {
        uint64_t vertices = 0, indices = 0; // the buffers' addresses
        uint32_t vertexCount = 0, indexCount = 0;
        // What the buffers hold: the indices past indexCount are 0 (empty triangles), the vertices past
        // vertexCount zero. A ray geometry over all of it stays while the mesh grows and shrinks within
        // them (making a new one waits for the GPU).
        uint32_t vertexCapacity = 0, indexCapacity = 0;
        // The CPU copy of the first vertexCount vertices and indexCount indices (software rays build from it).
        const std::vector<Vertex>* cpuVertices = nullptr;
        const std::vector<uint32_t>* cpuIndices = nullptr;
        uint64_t version = 0;     // changes with every upload()
        uint64_t indexVersion = 0; // changes when an upload() brings other indices
        glm::vec3 lo{0.0f}, hi{0.0f}; // the vertices' bounds (model space)
        glm::vec3 color{1.0f};    // their average colour, linear
    };
    // The mesh as the ray tracer sees it for a frame.
    RayView rayView(uint32_t frame) const;

    // What the editor shows of it (developer builds, task 158,
    // khy/EditorWatch.h): how it was last drawn ("lit", "see-through",
    // "cloth", "own material"), where (the model matrix), at which editor
    // frame tick; and the mesh's size.
    struct Seen {
        const char* how = "";
        glm::mat4 model{ 1.0f };
        uint64_t tick = 0;
    };
    // How much was drawn and how much was culled.
    const Seen& seen() const { return m_seen; }
    // How many vertices there are.
    size_t vertexCount() const { return m_vertices.size(); }
    // How many triangles there are.
    size_t triangleCount() const { return m_indices.size() / 3; }
    glm::vec3 boundsLo() const { return m_lo; } // model space
    glm::vec3 boundsHi() const { return m_hi; } // (as boundsLo)

private:
    void noteDraw(const char* how, const glm::mat4& model); // tells the editor how and where it drew this frame (developer builds)
    Seen m_seen;
    // One frame in flight's copy of the mesh on the GPU.
    struct FrameBuffers { std::unique_ptr<rhi::Buffer> vertices, indices; size_t vCap = 0, iCap = 0, iUsed = 0; uint64_t version = 0, indexVersion = 0; };
    void ensureUploaded(uint32_t frame); // that frame's buffers hold the newest mesh (grown when needed)
    Application& m_app;
    // Shared by every DynamicMeshRenderer of the application (made once).
    std::shared_ptr<Pipeline> m_pipeline, m_shadowPipeline;
    std::shared_ptr<Pipeline> m_absorbPipeline, m_lightPipeline, m_refractPipeline; // drawTranslucent(), made on first use
    std::shared_ptr<Pipeline> m_fadePipeline; // drawSeeThroughFade(), made on first use
    std::shared_ptr<Pipeline> m_fadeDepthPipeline; // its depth first: only the nearest faded surface is blended
    std::shared_ptr<Pipeline> m_refractRaysPipeline; // drawTranslucent() tracing refracted rays, made on first use
    std::shared_ptr<Pipeline> m_clothPipeline;                   // drawCloth(), made on first use
    // raySet: bound as set 3 (the refracting pass with rays, RenderContext::refractionRays).
    const std::vector<PieceDraw>* m_pieceDraws = nullptr;
    void bindAndDraw(const RenderContext& ctx, Pipeline& pipeline, const glm::mat4& model, float metallic, float roughness,
                     rhi::BindGroup raySet = {});
    FrameBuffers m_frames[Renderer::kMaxFramesInFlight];
    std::vector<Vertex> m_vertices;
    std::shared_ptr<Pipeline> m_texturedPipeline; // draw() with setTexture
    std::shared_ptr<Pipeline> m_lightmapPipeline; // draw() with setLightmap (lightmapped.frag), made on first use
    struct Lightmask;                             // a mask file's texture and set, shared by the meshes on it
    std::shared_ptr<Lightmask> m_lightmask;
    std::string m_lightmapFile;
    std::shared_ptr<Pipeline> m_culledPipelines[2][2]; // [textured][back=0, front=1], setFaceCull
    int m_faceCull = 0;
    // The culled lit pipeline for setFaceCull, made on first use.
    Pipeline& culledPipeline(bool textured, int mode);
    rhi::BindGroup m_texture{}; // setTexture
    bool m_hidden = false;      // setHidden
    std::vector<uint32_t> m_indices;
    uint64_t m_version = 0;
    uint64_t m_indexVersion = 0; // m_version when the indices last changed
    glm::vec3 m_lo{0.0f}, m_hi{0.0f}, m_color{1.0f}; // upload(): for rayView()
};

} // namespace khy
