#pragma once

#include "kke/FluidSurface.h"
#include "kke/MeltVolume.h"
#include "kke/Module.h"
#include "kke/ParticleFluid.h"
#include "kke/RigidWorld.h"
#include "kke/SphereImpostors.h"

#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace kke { class Application; }

namespace kke_showcase {

// kke_demo's lava station (docs/ACTION_PLAN.md 1.4, issue #12): a spout pours
// lava (kke::ParticleFluid) into a stone basin onto a block that melts
// (kke::MeltVolume), as in melt_demo. The block cycles through ice, wax
// and aluminium; the next one drops in when the block is gone or the
// liquid budget is full. Crates thrown in and the character wading
// through push the lava aside (Jolt bodies as fluid colliders). It only
// simulates while a camera is near: a station nobody looks at costs
// nothing.
//
// Threads (PF4): the liquid, the block and the block's mesh are worked
// out on the station's own thread, one fixed step behind what is drawn.
// fixedUpdate() takes over the step that thread finished (to draw),
// notes what is in the basin now and sends it off on the next step, so
// the game's frame no longer waits for the lava (it was 3.5 of the 7.3
// ms a frame next to the station). One step later (1/60 s) is not
// visible, and nothing else in the game reads the lava. With one worker
// thread only (a one- or two-core PC, the web) or KKE_LAVA_THREAD=0 it
// steps inside fixedUpdate() as before, with the same result a step
// sooner.
class LavaStation {
public:
    static constexpr float kHalf = 1.4f;  // basin inside, half width (m)
    static constexpr float kWall = 0.45f; // basin wall height: low enough to see the block over

    LavaStation(kke::Application& app, const glm::vec3& center);
    ~LavaStation();

    // `near` = someone is close enough to watch.
    void fixedUpdate(float dt, const kke::RigidWorld& world, bool near);
    void update();
    void prepass(const kke::PrepassContext& ctx);
    void render(const kke::RenderContext& ctx);
    void renderShadow(const kke::ShadowRenderContext& ctx);
    void next(); // the next block, fresh lava

    const glm::vec3& center() const { return m_center; }
    // As drawn (the last step taken over).
    const char* blockName() const;
    float blockLeft() const { return m_shown.blockLeft; }
    size_t particles() const { return m_shown.positions.size(); }
    size_t budget() const;
    double stepMs() const { return m_stepMs; } // the step itself, on whichever thread ran it
    bool threaded() const { return m_thread.joinable(); }

private:
    // One step's outcome, as the drawing reads it. The step fills one
    // (m_next), fixedUpdate() swaps it in (m_shown): the game's thread
    // never reads what the lava's thread is writing.
    struct Frame {
        std::vector<glm::vec3> positions;  // the liquid's particles
        std::vector<float> temperatures;
        std::vector<uint8_t> materials;
        std::vector<kke::Vertex> vertices; // the block's mesh, when meshChanged
        std::vector<uint32_t> indices;
        bool meshChanged = false;
        int preset = 0;
        float blockLeft = 1.0f;
        double stepMs = 0.0;
    };
    void reset();
    void simulate(float dt); // one step and its Frame (m_next); on the lava's thread when there is one
    void fillFrame();        // m_next from the liquid and the block as they are
    void show();             // m_next becomes m_shown
    void waitForStep();      // until the lava's thread has finished its step
    void threadLoop();
    kke::Application& m_app;
    glm::vec3 m_center;
    std::unique_ptr<kke::ParticleFluid> m_fluid;
    std::unique_ptr<kke::MeltVolume> m_block;
    std::unique_ptr<kke::SphereImpostorRenderer> m_spheres;
    std::unique_ptr<kke::FluidSurfaceRenderer> m_surface;
    std::unique_ptr<kke::DynamicMeshRenderer> m_blockMesh;
    std::vector<kke::SphereImpostorRenderer::Sphere> m_sphereScratch;
    std::vector<kke::FluidSurfaceRenderer::Particle> m_surfaceScratch;
    std::vector<kke::RigidWorld::BodyBox> m_bodies; // colliders this step
    struct Capsule { glm::vec3 a, b; float r; };
    std::vector<Capsule> m_characters;
    int m_preset = 0;
    float m_emitAccum = 0.0f, m_doneFor = 0.0f;
    uint32_t m_rng = 12345;
    double m_stepMs = 0.0;
    Frame m_shown, m_next;
    bool m_uploadMesh = false; // m_shown's mesh has not gone to the GPU yet
    // The lava's thread: sleeps until fixedUpdate() sets m_stepDt, runs
    // simulate(), says so. Everything above except m_shown, m_stepMs and
    // the renderers is its own while m_stepping.
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake, m_finished;
    float m_stepDt = 0.0f;
    bool m_stepping = false, m_stop = false;
    bool m_stepWaiting = false; // a finished step not yet taken over (m_next)
};

} // namespace kke_showcase
