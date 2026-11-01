#pragma once
// ScriptWater: lakes, ponds and pools scripts make with water.* (ENG-F30,
// docs/SCRIPTING.md): a patch of Gerstner waves (kke::OceanWaves, the same
// waves as the open sea) at a level, drawn over a square, with height and
// depth queries for floating things and swimmers.
#include "kke/Ocean.h"

#include <glm/glm.hpp>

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
        OceanWaves waves;       // waves.seaLevel = the water level
        std::unique_ptr<OceanRenderer> renderer;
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

private:
    Lake* find(int id);
    void shape(Lake& l); // waves from wind, direction and choppiness

    Application* m_app;
    std::vector<std::unique_ptr<Lake>> m_lakes;
    int m_nextId = 1;
    float m_time = 0.0f;
};

} // namespace kke
