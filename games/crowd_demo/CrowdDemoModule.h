#pragma once

// Crowds (games/crowd_demo/README.md, docs/BIG_CROWDS.md): thousands of
// POLYGON City people living in a small town, and a plane of up to a
// million that the GPU moves itself, with or without collision. Both run
// on kke::BigCrowdModule; this module builds the scenes, moves the town's
// people (kke::CrowdTown), flies the camera and shows what it all costs.

#include "kke/AssetCatalog.h"
#include "kke/BigCrowd.h"
#include "kke/Module.h"
#include "kke/modules/BigCrowdModule.h"
#include "kke/modules/ModelModule.h"

#include "TownLayout.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kke {
class TaskPool;
class OrbitCameraModule;
struct Camera;
}

namespace kke_crowd {

class CrowdDemoModule : public kke::Module {
public:
    CrowdDemoModule();
    ~CrowdDemoModule() override;
    const char* name() const override { return "CrowdDemo"; }
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void shutdown() override;

    enum class Scene { Town, Plane };
    enum class View { FlyOver, Street, Plaza, Free };

private:
    void findAssets();
    void bakeBodies();
    void clearScene();
    void buildTown();
    void buildPlane();
    void setScene(Scene scene);
    void populateTown();
    void startPlane();
    void makeSignals();
    void updateSignals();
    void makeGround(float side, float y, float squares, glm::vec3 a, glm::vec3 b);
    kke::ModelModule::ModelId modelFor(const std::string& name, bool optional = false); // optional: no warning when missing
    void buildPanel();
    bool directCamera(kke::Camera& camera, float dt);
    void setView(View view);
    void stepTown(float dt);
    void measure(float dt);
    void benchStep(float dt);
    std::string frameLine() const;
    std::string peopleLine() const;

    kke::Application* m_app = nullptr;
    kke::ModelModule* m_models = nullptr;
    kke::BigCrowdModule* m_crowd = nullptr;
    kke::OrbitCameraModule* m_orbit = nullptr;
    std::string m_packDir, m_ualFile;
    kke::AssetCatalog m_catalog;
    bool m_city = false;   // POLYGON City is installed
    std::map<std::string, kke::ModelModule::ModelId> m_modelIds;
    std::vector<kke::ModelModule::InstanceId> m_instances;
    std::vector<uint32_t> m_variants; // per body
    struct Signal {
        kke::ModelModule::InstanceId red = 0, green = 0;
        int group = 0;
    };
    std::vector<Signal> m_signals;
    int m_signalGreen = -1; // group 0's light as last shown

    Scene m_scene = Scene::Town;
    View m_view = View::FlyOver;
    int m_sceneChoice = 0, m_viewChoice = 0; // the panel's
    float m_viewTime = 0.0f;

    // The town.
    TownLayout m_layout;
    kke::CrowdTown m_town;
    std::unique_ptr<kke::TaskPool> m_pool;
    std::vector<kke::CrowdAgentGpu> m_agents;
    int m_townPeople = 3000;
    float m_tickLeft = 0.0f;
    float m_tickMs = 0.0f; // the town's last tick, CPU time (for the panel)
    static constexpr float kTick = 1.0f / 30.0f;

    // The plane.
    int m_planeChoice = 2; // index into kPlaneCounts
    bool m_collide = true;
    int m_scenario = 0;
    float m_personalSpace = 0.5f;

    // Frame times: the last two seconds' worth.
    std::vector<float> m_frameMs, m_gpuMs;
    size_t m_frameAt = 0;

    // KKE_CROWD_BENCH=<file.csv>: every crowd size in turn, a row each.
    struct BenchRun {
        Scene scene;
        uint32_t people;
        bool collide;
        int scenario;
    };
    std::vector<BenchRun> m_bench;
    size_t m_benchAt = 0;
    float m_benchClock = 0.0f;
    std::vector<float> m_benchFrames, m_benchGpu;
    std::string m_benchFile;
    bool m_benchDone = false;
};

} // namespace kke_crowd
