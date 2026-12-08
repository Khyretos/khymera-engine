#pragma once

#include "khy/Mesh.h"
#include "khy/Pipeline.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace khy {

class Application;
struct RenderContext;

// A field of grass drawn blade by blade (shaders/grass.vert, grass.frag), the way Ghost of Tsushima's grass is
// made (Eric Wohllaib, "Procedural Grass in Ghost of Tsushima", GDC 2021; learned from, written anew): every
// blade is a short curve (a cubic Bezier from its root, bent and tilted), the blades stand in clumps (Voronoi
// cells: one clump's blades share a height, a colour and lean toward its middle), the wind bends them as it
// passes, and far away fewer, wider blades stand in for many. Here the blades are built on the CPU per square
// chunk round the camera (once, kept while near) and shaped in the vertex shader, so it runs on every backend
// (no compute). Optional: nothing is drawn until a game asks (Lua terrain.blades).
//
// Where blades grow comes from `ground`: given a world (x, z) it answers the ground's height and normal there and
// how much grass grows (0 none .. 1 full: the grass layer's paint, no holes, no water, not too steep).
struct GrassGround {
    float height = 0.0f;
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    float cover = 0.0f; // 0..1: the share of blades kept here; it also shortens them toward 0
};

// What a field looks like and how far it reaches. Lengths in metres, colours linear 0..1.
struct GrassSettings {
    float density = 40.0f;       // blades per square metre near the camera
    float height = 0.45f;        // a blade's height on full ground
    float heightSpread = 0.35f;  // +- share of the height, per blade
    float width = 0.035f;        // a blade's width at its root
    float bend = 0.35f;          // how much a blade curves over (0 straight)
    float tilt = 0.25f;          // how far its tip leans away from upright (share of its height)
    float clumpSize = 1.6f;      // m: one Voronoi clump's size
    float clumpPull = 0.5f;      // 0..1: how much a clump's blades face toward its middle
    float clumpHeight = 0.35f;   // +- share of the height a clump adds
    glm::vec3 rootColor{ 0.10f, 0.20f, 0.05f };
    glm::vec3 tipColor{ 0.45f, 0.62f, 0.22f };
    glm::vec3 dryColor{ 0.62f, 0.55f, 0.28f };
    float dry = 0.15f;           // share of clumps that lean toward the dry colour
    float roughness = 0.75f;
    float translucency = 0.35f;  // light through the blade from behind
    float wind = 1.0f;           // how much the wind moves it (0 = still)
    float radius = 45.0f;        // drawn this far from the camera
    float fullDensityTo = 14.0f; // all blades out to here; fewer (and wider) from there to `radius`
    float chunk = 8.0f;          // m: the squares it is built in
    uint32_t seed = 1;
};

// One field. Build chunks round the camera with update(), draw with render() inside the scene pass.
class GrassField {
public:
    using Ground = std::function<GrassGround(float x, float z)>;
    GrassField(Application& app, const GrassSettings& settings, Ground ground);
    ~GrassField();
    GrassField(const GrassField&) = delete;
    GrassField& operator=(const GrassField&) = delete;

    // The look and reach (chunks are built again when what they hold changed).
    void setSettings(const GrassSettings& s);
    // The field's settings (setSettings).
    const GrassSettings& settings() const { return m_s; }
    // The ground changed under these world rectangles (a brush, paint, water): their chunks are built again.
    void groundChanged(const glm::vec2& lo, const glm::vec2& hi);
    // The wind (world direction x z and speed m/s) and the time in seconds, from the game's foliage wind.
    void setWind(const glm::vec3& velocity) { m_wind = velocity; }
    // Something pressing the blades down (the player's feet): up to kPushers spheres, world centre and radius.
    static constexpr int kPushers = 2;
    // Replaces the pushing spheres; an empty list lets the blades stand.
    void setPushers(const std::vector<glm::vec4>& centreRadius);
    // Builds the chunks the camera needs now (at most `perFrame` new ones), drops far ones.
    void update(const glm::vec3& camera, float dt, int perFrame = 4);
    // Draws the built chunks; call inside the scene pass.
    void render(const RenderContext& ctx);

    // How many chunks are built now.
    size_t chunks() const { return m_chunks.size(); }
    size_t blades() const;  // in all built chunks
    size_t drawnBlades() const { return m_drawn; } // in the chunks drawn last frame

    // The blades a chunk would hold at level-of-detail `lod` (every one kept with share 1 / 2^lod): world roots, used
    // by tests and by the shader's CPU mirror. Each blade: root, its hash 0..1 (kept while hash < keep share).
    struct Blade {
        glm::vec3 root;
        float hash = 0.0f;
        float facing = 0.0f;  // radians round up
        float clump = 0.0f;   // the clump's hash 0..1
        float scale = 1.0f;   // height scale (clump, ground cover)
    };
    // The blades of chunk (cx, cz) of this field at that level of detail.
    std::vector<Blade> bladesIn(int cx, int cz, int lod) const;
    // The same for given settings and ground, without a built field.
    static std::vector<Blade> bladesIn(const GrassSettings& s, const Ground& ground, int cx, int cz, int lod);
    // The share of blades kept at `distance` from the camera (1 near, falling to 1/16 at the radius).
    static float keepAt(const GrassSettings& s, float distance);

private:
    // A square of blades, built at one detail level.
    struct Chunk {
        int lod = 0;
        size_t blades = 0;
        std::unique_ptr<Mesh> mesh;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
    };
    // Makes the blade pipeline (once, on first use).
    void makePipeline(Application& app);
    // The detail level for a chunk at that distance from the camera.
    int lodFor(int cx, int cz, const glm::vec3& camera) const;
    // Builds a chunk's blades at a detail level.
    void build(Chunk& c, int cx, int cz, int lod);
    Application* m_app = nullptr;
    GrassSettings m_s;
    Ground m_ground;
    std::map<std::pair<int, int>, Chunk> m_chunks;
    std::unique_ptr<Pipeline> m_pipeline;
    glm::vec3 m_wind{ 1.2f, 0.0f, 0.6f };
    std::vector<glm::vec4> m_pushers;
    float m_time = 0.0f;
    size_t m_drawn = 0;
};

} // namespace khy
