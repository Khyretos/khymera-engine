#pragma once

#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/Renderer.h"
#include "khy/rhi/Device.h"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace khy {

class Application;

// Water spray: the drops a splash throws into the air, drawn as soft,
// see-through streaks instead of balls (task 140: lit spheres read as
// beads lying on the water). Each drop is one camera-facing quad stretched
// back along its velocity, as a camera with a 1/40 s shutter sees a flying
// drop (the motion blur that makes spray read as spray), and faded at its
// edges and towards its tail. A drop shows the sky it reflects (Fresnel),
// the sun it scatters forward (bright when the spray is between the camera
// and the sun) and, where the water is torn up into mist, a white haze lit
// by the sun and the sky. Premultiplied alpha: a clear drop hides little
// of what is behind it, mist more.
//
// The diffuse ("spray, foam and bubble") particles of Ihmsen, Akinci,
// Akinci & Teschner, "Unified spray, foam and bubbles for particle-based
// fluids" (2012) are drawn the same way: small, faint, motion-blurred,
// many of them together making the look. The caller decides which of its
// particles are spray (khy::MpmWater has no such flag; water_demo uses the
// particles with little water around them that move fast).
//
//   m_spray = std::make_unique<khy::FluidSprayRenderer>(app);    // in init()
//   m_drops.push_back({ position, velocity, radius, 1.0f });    // each frame
//   m_spray->draw(ctx, m_drops);                                // in renderTranslucent(), after the water
//
// Cost: one instanced draw, 64 bytes a drop uploaded a frame; a few
// thousand drops are a fraction of a millisecond on any GPU with blending.
class FluidSprayRenderer {
public:
    explicit FluidSprayRenderer(Application& app); // draws through app's renderer
    ~FluidSprayRenderer();                          // frees its pipeline and buffers
    FluidSprayRenderer(const FluidSprayRenderer&) = delete;
    FluidSprayRenderer& operator=(const FluidSprayRenderer&) = delete;

    // One drop of spray: where it is, how fast it moves and its size.
    struct Drop {
        glm::vec3 center;
        glm::vec3 velocity;  // m/s: the streak points back along it
        float radius;        // metres, before Settings::size
        float opacity = 1.0f; // 0..1, times Settings::opacity (a drop that is fading out, a thinner one)
    };
    // Every number a game or a player can turn (docs/RENDERING_PRINCIPLES.md: every effect tunable).
    struct Settings {
        float size = 1.0f;         // times each drop's radius
        float opacity = 0.75f;     // 0 = no spray drawn .. 1 = full (times the player's graphics.waterSpray); 0.75 from the 140b sweep: 0.55 was thin, 0.95 blotchy
        float stretch = 0.025f;    // seconds of flight a streak shows (motion blur; 0 = round drops)
        float maxStretch = 0.12f;  // metres: the longest streak (a very fast drop stays a streak, not a line)
        float mist = 0.6f;         // 0 = clear drops (glints and the sky) .. 1 = white mist; 0.6 from the 140b sweep: 0.35 dark sticks on dark walls, 0.85 snowy
        glm::vec3 tint{ 0.82f, 0.9f, 0.95f }; // sRGB: the mist's colour
        float refract = 0.5f;      // 0..1: how much a clear drop shows what it bends light from (body) and darkens at its rim; 0 = the look before 140b (vanishes against a light wall)
    };
    // The settings, to change.
    Settings& settings() { return m_settings; }
    // The settings.
    const Settings& settings() const { return m_settings; }

    // From Module::renderTranslucent(), after the water's surface (once per view in split screen).
    void draw(const RenderContext& ctx, const std::vector<Drop>& drops);

    // What draw() made of the last drops (tests and the panel): drops drawn.
    size_t drawn() const { return m_drawn; }

private:
    // effect.vert's instance layout (khy::ParticleEffects): the spray reuses its quad.
    struct GpuInstance {
        glm::vec3 center;
        glm::vec3 color;
        glm::vec4 params;   // radius, opacity, spin (0), seed
        glm::vec3 streak;   // velocity x stretch (m)
        glm::vec2 extra;    // (0, mist)
    };
    Pipeline& pipeline(); // made on first use: blended, no depth writes, both sides

    Application& m_app;
    Settings m_settings;
    std::unique_ptr<Pipeline> m_pipeline;
    struct Slot { std::unique_ptr<rhi::Buffer> buffer; size_t capacity = 0; }; // a drop buffer and how many drops it holds
    std::vector<Slot> m_slots[Renderer::kMaxFramesInFlight]; // one per view
    std::vector<GpuInstance> m_scratch;
    size_t m_drawn = 0;
};

} // namespace khy
