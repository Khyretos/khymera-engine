#pragma once
// ScriptWater: lakes, ponds and pools scripts make with water.* (ENG-F30,
// docs/SCRIPTING.md): a patch of Gerstner waves (kke::OceanWaves, the same
// waves as the open sea) at a level, drawn over a square, with height and
// depth queries for floating things and swimmers. And rivers (ENG-F87): a
// ribbon of the same water along a path (terrain.river's), its surface
// following the bed downhill, ripples instead of waves.
#include "kke/Ocean.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke {

class Application;
class OceanRenderer;
class ScriptVM;
struct RenderContext;

class ScriptWater {
public:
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
        bool river() const { return !path.empty(); }
        Lake();
        ~Lake();
    };

    // Without an app (tests) nothing is drawn.
    explicit ScriptWater(Application* app);
    ~ScriptWater();
    ScriptWater(const ScriptWater&) = delete;
    ScriptWater& operator=(const ScriptWater&) = delete;

    void bind(ScriptVM& vm);
    void update(float dt) { m_time += dt; }
    void render(const RenderContext& ctx);
    void release(const std::string& source);
    void clear() { m_lakes.clear(); }

    // The water's surface at (x, z) now, if a lake covers it.
    bool height(const glm::vec2& xz, float& out) const;
    const std::vector<std::unique_ptr<Lake>>& lakes() const { return m_lakes; }
    float time() const { return m_time; }

    static constexpr size_t kMaxLakes = 16;

    // A river's path as drawn: corners rounded off the grid's cell steps
    // (ends kept), heights never climbing downstream.
    static std::vector<glm::vec3> smoothRiver(const std::vector<glm::vec3>& path);
    // Its surface: five vertices across at each path point, `halfWidth` to
    // each side, y the path's height (the shader adds the ripples).
    static void riverSurface(const std::vector<glm::vec3>& path, float halfWidth, std::vector<glm::vec3>& positions,
                             std::vector<uint32_t>& indices);
    // The river's surface height at (x, z) without ripples, if (x, z) is
    // within halfWidth of its path.
    static bool riverLevel(const std::vector<glm::vec3>& path, float halfWidth, const glm::vec2& xz, float& out);

private:
    Lake* find(int id);
    void shape(Lake& l); // waves from wind, direction and choppiness

    Application* m_app;
    std::vector<std::unique_ptr<Lake>> m_lakes;
    int m_nextId = 1;
    float m_time = 0.0f;
};

} // namespace kke
