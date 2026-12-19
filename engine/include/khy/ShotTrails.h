#pragma once
// Bullets you can see: a short glowing streak along the stretch each
// bullet flew this step, fading out over a few frames, the way a tracer
// round looks on film. A rifle bullet crosses 14 m between two frames and
// is a few millimetres wide, so drawn where it is it is never seen; the
// streak over the whole stretch is (khy_demo's guns, the destruction demo).
//
//   khy::ShotTrails trails;
//   shots.onHit = [&](const khy::Projectiles::Hit& h) { trails.hit(h); ... };
//   // each step, after shots.step(dt):
//   trails.flown(shots);
//   trails.update(dt);
//   trails.build(camera.position, verts, idx); mesh.upload(verts, idx); // glow: uv.x
#include "khy/Mesh.h"
#include "khy/Projectiles.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// Draws a short glowing streak for each bullet.
class ShotTrails {
// How the trails look: life, width and colour.
public:
    struct Settings {
        float life = 0.09f;                       // s a stretch takes to fade out
        float width = 0.014f;                     // m at its head (the bullet's end)
        float tailWidth = 0.004f;                 // m at its tail
        float maxLength = 18.0f;                  // m: longer stretches keep their front part
        glm::vec3 color{ 1.0f, 0.78f, 0.42f };    // a tracer's orange-white (sRGB)
        float glow = 1.0f;                        // uv.x: how much it shines by itself
        size_t maxStretches = 1024;               // the oldest go past this
    };
    Settings settings;

    // Each live shot's stretch this step (Projectiles::Shot::previous to position).
    void flown(const Projectiles& shots);
    // The stretch that ended in a hit (Projectiles::Hit::from to point).
    void hit(const Projectiles::Hit& h);
    void add(const glm::vec3& from, const glm::vec3& to); // a stretch ending at `to`, cut to maxLength (the oldest drops out past maxStretches)
    void update(float dt);
    void clear() { m_stretches.clear(); } // drops them all
    size_t count() const { return m_stretches.size(); } // stretches still showing

    // Ribbons turned toward `eye`, widest and brightest at the head, fading
    // with age (alpha in the colour's brightness: they are drawn lit by
    // themselves, glow in uv.x). Appends to v and idx.
    void build(const glm::vec3& eye, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const;

private:
    // One trail: from, to and how long it has shown.
    struct Stretch {
        glm::vec3 from{ 0.0f }, to{ 0.0f };
        float age = 0.0f;
    };
    std::vector<Stretch> m_stretches;
};

} // namespace khy
