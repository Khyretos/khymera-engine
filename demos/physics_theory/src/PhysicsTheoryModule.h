#pragma once

// The physics theory demo (README.md): the same things dropped three times side by side, each pane its own physics
// world with its own way of giving a moving thing a collision shape.
//   left    one wrap: the convex hull every engine makes by default. A ring's hole is closed.
//   middle  automatic pieces: the model cut into convex pieces (khy::convexPieces), what the engine does today.
//   right   automatic (RigidWorld::Shape::Automatic): the engine picks per model. Real faces (a distance map) with the
//           rules of research/contact-theory.md for a thing with dents or holes, its own wrap for one without.
// The numbers on the panel are measured the same way in every pane: the step time of that pane's world, how many
// bodies are still awake, and how deep neighbours sit in each other on their real faces.

#include "TheoryShapes.h"

#include "khy/DistanceMap.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/SphereImpostors.h" // DynamicMeshRenderer
#include "khy/WorldSigns.h"
#include "khy/modules/ModelModule.h"

namespace khy {
class DebugDrawModule;
}

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

namespace khy {
class OrbitCameraModule;
}

namespace khy_theory {

class PhysicsTheoryModule : public khy::Module {
public:
    const char* name() const override { return "PhysicsTheory"; }
    // 205: everything it draws goes through ModelModule and DynamicMeshRenderer, which draw on the GL tier too;
    // without this the GL tier left the whole demo out and showed a black window.
    bool drawsOnGlTier() const override { return true; }
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void fixedUpdate(const khy::FixedUpdateContext& ctx) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override; // the touch view's tinted faces
    void shutdown() override;
    // The touch points of the real-faces pane, drawn on the things (RigidWorld::touchView).
    void showTouchPoints(bool on) { m_showTouch = on; }
    void showPushLines(bool on) { m_showPush = on; }

private:
    enum class Way : uint8_t { Wrap, Pieces, Faces };
    enum class Scene : uint8_t { Holes, Pile };
    struct Thing {
        khy::RigidWorld::BodyId body = khy::RigidWorld::kNoBody;
        khy::ModelModule::InstanceId drawn = 0, seen = 0; // seen: what the physics sees, drawn see-through over it
        int shape = 0;
    };
    struct Pane {
        Way way = Way::Wrap;
        const char* title = "";
        const char* shortTitle = "";           // on the sign over it
        uint32_t sign = 0;
        float x = 0.0f; // where its floor's middle is drawn; every pane simulates round its own zero
        std::unique_ptr<khy::RigidWorld> world;
        std::vector<Thing> things;
        std::vector<khy::ModelModule::InstanceId> scenery; // floor, walls, pole
        khy::RigidWorld::BodyId cup = khy::RigidWorld::kNoBody, tube = khy::RigidWorld::kNoBody;
        // The numbers
        double msAverage = 0.0, msWorst = 0.0;
        size_t awake = 0;
        double restedAt = -1.0;                // simulated seconds when nothing was awake any more
        float deepest = 0.0f;                  // m, on the real faces
        int deepestA = 0, deepestB = 0;        // which two shapes that was
        size_t touching = 0, deeper2 = 0, deeper5 = 0;
        int ringsOnPole = 0, rings = 0, ballsInside = 0, balls = 0;
    };
    struct ShapeData {
        TheoryShape shape;
        khy::ModelModule::ModelId model = 0, wrapModel = 0, piecesModel = 0;
        khy::DistanceMap map;                  // for the overlap numbers, the same in every pane
        std::vector<glm::vec3> feel;           // the points those numbers are read with
        std::vector<std::vector<glm::vec3>> pieces;
        float reach = 0.0f;                    // its farthest corner from its middle
    };

    int addShape(TheoryShape shape);
    khy::ModelModule::ModelId modelOf(const std::string& key, const std::vector<glm::vec3>& triangles, const glm::vec3& colour);
    void restart();
    void clearPane(Pane& pane);
    void buildPane(Pane& pane);
    void addThing(Pane& pane, int shape, const glm::vec3& at, const glm::quat& turn, float density = 1000.0f);
    khy::ModelModule::InstanceId addBox(Pane& pane, const glm::vec3& middle, const glm::vec3& half, const glm::vec3& colour, bool drawn);
    void dropNext();
    void count(Pane& pane);
    void measureOverlap(Pane& pane);
    void showSeen();
    void defineInput();
    void buildPanel();
    std::string numbers(const Pane& pane, int row) const;
    float random01();

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::OrbitCameraModule* m_camera = nullptr;
    std::unique_ptr<khy::RigidWorld> m_setup; // exists while the shapes are made (the hull maker needs a world)
    std::vector<ShapeData> m_shapes;
    int m_ring = 0, m_tube = 0, m_cup = 0, m_dumbbell = 0, m_ball = 0, m_crate = 0, m_bucket = 0, m_pipe = 0;
    khy::ModelModule::ModelId m_boxModel = 0;
    std::array<Pane, 3> m_panes;
    int m_sceneIndex = 0;
    khy::WorldSigns m_signs;   // over each pane: what it is and what it costs now
    float m_signTimer = 0.0f;

    // The rules, the same for every pane (the last three only mean something for real faces).
    int m_count = 150;
    int m_stepsPerFrame = 2;
    int m_tolerance = 1; // index into kTolerances
    bool m_gapRule = true, m_onePlane = false, m_rememberLoosely = true;
    bool m_oneCore = true;
    bool m_showSeen = false;
    bool m_showTouch = false;
    khy::DebugDrawModule* m_lines = nullptr;
    std::vector<khy::RigidWorld::TouchViewPoint> m_touchView;
    // The touch view tints the faces that touch (handoff kontact-view/TINTED-FACES-SPEC.md): the triangles near a
    // touching point drawn again a hair off the face, their corners mixed from the thing's colour toward the tint.
    std::unique_ptr<khy::DynamicMeshRenderer> m_tint;
    bool m_tintShown = false;
    bool m_showPush = false; // one thin line per touching patch, the way it pushes
    size_t m_touchCount[4] = {0, 0, 0, 0}; // points skipped, read, near, touching in the last frame drawn
    void drawTouchPoints();
    void lookCloser();
    bool m_closeUp = false;
    bool m_paused = false;

    float m_dropTimer = 0.0f;
    int m_dropped = 0;
    uint32_t m_rng = 0x1234abcdu;
    float m_measureTimer = 0.0f;
    int m_measurePane = 0;
    double m_simSeconds = 0.0;

    // The benchmark (TheoryBench.h), run from the panel on its own thread while the panes are paused.
    void runBench();
    std::thread m_bench;
    std::mutex m_benchLock;
    std::vector<std::string> m_benchLines;
    std::atomic<bool> m_benchRunning{false};
};

} // namespace khy_theory
