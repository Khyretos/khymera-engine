#pragma once
// ScriptSight: sight.* in Lua (G597), the engine's line-of-sight reveal (khy/ai/Sightlines.h). A game says who sees (its
// player's character: sight.viewer) and what to hide while that character can't see it (sight.watch, each frame, with
// the model copy to fade); the engine spends a ray budget on the checks and fades each copy out and in
// (ModelModule::setSightOpacity: its own opacity, under what the game sets). Off until a game turns it on (sight.setup).
#include "khy/ai/Sightlines.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace khy {

class ScriptVM;

// The sight.* functions and the Sightlines they drive.
class ScriptSight {
public:
    // Draws a copy at an opacity (1 solid .. 0 gone).
    using Opacity = std::function<void(uint32_t instance, float opacity)>;

    // The ray the checks cast (the scripts' physics world). None: nothing is ever in the way.
    void setRay(ai::Sightlines::Ray ray) { m_ray = std::move(ray); }
    // Where the fades go (ModelModule::setSightOpacity). None: only sight.hidden tells.
    void setOpacity(Opacity opacity) { m_opacity = std::move(opacity); }
    // Adds sight.* to the scripts.
    void bind(ScriptVM& vm);
    // Each frame after the scripts' Think: the checks due, the fades, the copies drawn at their opacity.
    void update(float dt);
    // A script stopped: its watched things are shown again; if it set sight up, sight goes off.
    void release(const std::string& source);

    // The reveal itself.
    ai::Sightlines& lines() { return m_lines; }
    // The same, read only.
    const ai::Sightlines& lines() const { return m_lines; }
    // Rays cast in the last whole second.
    uint64_t raysLastSecond() const { return m_raysLast; }
    // Milliseconds update() took over the last whole second (the checks, the rays and the fades).
    double msLastSecond() const { return m_msLast; }

private:
    ai::Sightlines m_lines;
    ai::Sightlines::Ray m_ray;
    Opacity m_opacity;
    ScriptVM* m_vm = nullptr;
    std::string m_owner; // the script that called sight.setup or sight.viewer last
    // the last whole second's cost, and the one being counted
    double m_windowStart = -1.0, m_msNow = 0.0, m_msLast = 0.0;
    uint64_t m_raysAtWindow = 0, m_raysLast = 0;
    // Draws the copies whose opacity changed (setOpacity) and empties the list.
    void applyChanges();
};

} // namespace khy
