#pragma once
// ScriptWater: lakes, ponds and pools scripts make with water.* (ENG-F30,
// docs/SCRIPTING.md): a patch of Gerstner waves (khy::OceanWaves, the same
// waves as the open sea) at a level, drawn over a square, with height and
// depth queries for floating things and swimmers. And rivers (ENG-F87): a
// ribbon of the same water along a path (terrain.river's), its surface
// following the bed downhill, ripples instead of waves.
#include "khy/Ocean.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class Application;
class OceanRenderer;
class ScriptVM;
struct RenderContext;

// Lakes, ponds and pools that scripts make with water.*.
class ScriptWater {
public:
    // water.river's defaults: the current down the middle on flat ground (m/s; a calm
    // lowland stream runs about 0.3 to 1) and how fast its waves travel (see Lake::waveSpeed).
    static constexpr float kRiverFlow = 0.6f;
    static constexpr float kRiverWaveSpeed = 0.3f;
    // One lake: its id, owner script, centre and size.
    struct Lake {
        int id = 0;
        std::string owner;      // the script that made it
        glm::vec2 centre{0.0f}; // x, z
        float size = 20.0f;     // the square's side (m)
        float wind = 2.0f, direction = 0.0f, choppiness = 0.4f;
        OceanWaves waves;       // waves.seaLevel = the water level (0 for a river: its path says)
        std::unique_ptr<OceanRenderer> renderer;
        // A river: its path (smoothed, surface heights never climbing) and
        // half its width. Empty for a lake.
        std::vector<glm::vec3> path;
        float halfWidth = 0.0f;
        float ripples = 1.0f; // the small per-pixel ripples on a flowing river (0 = none, 2 = twice as rough)
        float flow = 0.0f; // m/s down the middle on flat ground (faster down slopes, slower at the banks)
        // How fast a river's waves travel on their own, times the open sea's. The mesh's
        // waves stand in for ripples shorter than it can draw (a metre or two long at the
        // sea's speed would run at about 2 m/s, across the current), which go slower.
        float waveSpeed = kRiverWaveSpeed;
        float builtFlow = -1.0f; // the flow its drawn surface was made with (flow times the player's setting)
        // The water's edge (water.river / water.lake foam, shallows, bank): foam along the
        // shore and in bends and rapids (0 none .. 4), the bed showing through near the bank
        // (0 .. 2), and how high up the bank the ground is wet (m).
        float foam = 1.0f, shallows = 1.0f, bank = 1.0f;
        // The open sea (water.sea): everywhere at its level, drawn by a grid round the camera out to the horizon.
        bool sea = false;
        // True when the lake is a river.
        bool river() const { return !path.empty(); }
        Lake();
        ~Lake();
    };

    // Without an app (tests) nothing is drawn.
    explicit ScriptWater(Application* app);
    ~ScriptWater();
    ScriptWater(const ScriptWater&) = delete;
    ScriptWater& operator=(const ScriptWater&) = delete;

    // Adds the water.* functions to a script.
    void bind(ScriptVM& vm);
    // The ground's height at (x, z), when there is ground there (the scripts' terrain):
    // rivers and lakes then know how deep they are at each point (foam, shallows).
    using Level = std::function<bool(const glm::vec2&, float&)>;
    // Sets the function that gives the ground height.
    void setGround(Level ground) { m_ground = std::move(ground); }
    // Told of each new river or lake (its box in x, z, how high its bank gets wet, and its
    // level near a point): ScriptModule marks the terrain wet there and clears what grew in it.
    using WaterAdded = std::function<void(const glm::vec2& lo, const glm::vec2& hi, float bank, const Level& level)>;
    // Sets what is called when water is added.
    void setOnWater(WaterAdded added) { m_onWater = std::move(added); }
    // Time moves on; rivers follow the player's flow setting (Lighting::water.flow).
    void update(float dt);
    // The player's river flow setting (graphics.waterFlow, 0 still .. 2 twice): read from
    // the app's lighting each update; set here without one (tests).
    void setFlowSetting(float scale) { m_flowSetting = std::clamp(scale, 0.0f, 2.0f); }
    float flowSetting() const { return m_flowSetting; } // (see setFlowSetting)
    void render(const RenderContext& ctx);               // draws every lake and river
    void release(const std::string& source);             // takes away the water that script made
    // A river from C++ as water.river makes one (G781 step 4: the editor's stream paths): `path` at the water's height
    // (smoothed here), `width` of the water in metres, `flow` m/s; `owner` is what release() takes it away by. Returns
    // its id, 0 when there are already kMaxLakes or the path has fewer than two points.
    int addRiver(const std::vector<glm::vec3>& path, float width, float flow, const std::string& owner);
    void clear();                                        // takes away all of it

    // The water's surface at (x, z) now, if a lake or river covers it, or the sea (everywhere else).
    bool height(const glm::vec2& xz, float& out) const;
    const std::vector<std::unique_ptr<Lake>>& lakes() const { return m_lakes; } // every lake and river
    float time() const { return m_time; }                                       // seconds update() has moved on

    static constexpr size_t kMaxLakes = 16;
    // The sea's grid round the camera (water.sea): cells, the fine part's half-size and how far it reaches (m).
    static constexpr int kSeaCells = 256;
    static constexpr float kSeaNear = 200.0f, kSeaFar = 12000.0f;

    // A river's path as drawn: corners rounded off the grid's cell steps
    // (ends kept), heights never climbing downstream.
    static std::vector<glm::vec3> smoothRiver(const std::vector<glm::vec3>& path);
    // Its surface: five vertices across at each path point, `halfWidth` to
    // each side, y the path's height (the shader adds the ripples). With
    // `velocity`, also how fast the water moves at each vertex (riverFlow).
    // `across` vertices across (2 or more; the drawn river uses kRiverAcross).
    static void riverSurface(const std::vector<glm::vec3>& path, float halfWidth, std::vector<glm::vec3>& positions,
                             std::vector<uint32_t>& indices, std::vector<glm::vec2>* velocity = nullptr, float flow = 0.0f, int across = 5);
    static constexpr int kRiverAcross = 11; // enough for the shore's foam and shallows to follow the bank
    // How much extra foam a river point gets (0..1): on the outside of a bend, by how
    // sharply it turns, and where the water runs fast (rapids). `across` -1..1 as riverFlow's.
    static float riverFoam(const glm::vec3& before, const glm::vec3& here, const glm::vec3& after, float across, float flow);
    // The river's surface height at (x, z) without ripples, if (x, z) is
    // within halfWidth of its path; with `velocity`, the water's speed there.
    static bool riverLevel(const std::vector<glm::vec3>& path, float halfWidth, const glm::vec2& xz, float& out,
                           glm::vec2* velocity = nullptr, float flow = 0.0f);
    // The water's velocity (x, z in m/s) on segment a->b, `across` from the
    // middle (-1 one bank, 1 the other): `flow` along it, up to 2.5 times
    // that down a steep stretch, 40% slower at the banks.
    static glm::vec2 riverFlow(const glm::vec3& a, const glm::vec3& b, float across, float flow);

    // Flowing ripples: the waves are read upstream by how far the water
    // came, in two cycles half a period apart, each faded out as it
    // restarts (ocean.vert does the same). Offsets in seconds of flow.
    static constexpr float kFlowPeriod = 3.0f; // engine/shaders/ocean.vert's too
    // The two flow layers to blend and the weight of the first.
    struct FlowBlend {
        float a, b, weightA;
    };
    // The flow blend at a time.
    static FlowBlend flowBlend(float time);

private:
    Lake* find(int id); // the lake or river with this id, or null
    // Takes away the lakes `gone` picks, their drawing retired (khy::Application::retire), not destroyed under frames in flight.
    void eraseIf(const std::function<bool(const Lake&)>& gone);
    // A river's drawn surface, made again (its velocities baked in) with flow x the setting.
    void buildRiver(Lake& l);
    void shape(Lake& l); // waves from wind, direction and choppiness
    int finishRiver(std::unique_ptr<Lake> l); // a river's box, waves, wet banks and drawn surface, then kept: its id

    Application* m_app;
    Level m_ground;
    WaterAdded m_onWater;
    std::vector<std::unique_ptr<Lake>> m_lakes;
    int m_nextId = 1;
    float m_time = 0.0f;
    float m_flowSetting = 1.0f;
};

} // namespace khy
