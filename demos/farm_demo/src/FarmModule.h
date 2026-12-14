#pragma once

#include "khy/AssetCatalog.h"
#include "khy/CameraRig.h"
#include "khy/Module.h"
#include "khy/SceneFile.h"
#include "khy/SceneLoader.h"
#include "khy/SphereImpostors.h"
#include "khy/ai/AiWorld.h"
#include "khy/ai/NavMesh.h"
#include "khy/modules/ModelModule.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class DemoControlsModule;
class InputModule;
}

namespace farm {

// The wildlife farm (README.md): you are a dog on a farm, and every
// animal lives its own life on the AI core (khy::ai, docs/AI.md). Sheep
// graze in their meadow and bolt as a flock when you run at them, cows
// come over to have a look, pigs root in their pen, horses spook, and a
// fox in the woods keeps away from you. Barking (Space) is a noise every
// animal in range hears. Fences, the barn and the trees are obstacles on
// a navmesh built from the scene itself (assets/scenes/farm.scene.json).
class FarmModule : public khy::Module {
public:
    const char* name() const override { return "Farm"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;

private:
    // How one kind of animal looks: which model and how big. Its clips
    // are picked by name (khy::ai::clipForAnim).
    struct Look {
        khy::ModelModule::ModelId model = 0;
        float scale = 1.0f;
        float yawOffset = 0.0f; // model's own facing vs +Z
        // G259: its coat's colour (the base colour most of its vertices wear; x < 0: not known, a textured coat), so mud
        // tints it toward the mud's brown instead of only darker.
        glm::vec3 coat{-1.0f};
    };
    struct Animal {
        khy::ai::AgentId id = 0;
        std::string species;
        khy::ModelModule::InstanceId instance = 0;
        std::string playing;
        float dirt = 0.0f; // 0 clean .. 1 caked in mud (G259)
        bool saidDirty = false;
    };
    // Mud and how fast an animal picks it up (levels/farm.level.json: "mud" entities and one "dirt_rules").
    struct Mud { glm::vec2 centre{0.0f}, half{0.0f}; float radius = 0.0f; }; // radius > 0: a puddle, else a patch of half sizes
    void loadMud();
    void updateDirt(Animal& a, const glm::vec3& at, float dt);
    std::vector<Mud> m_mud;
    float m_dirtyRate = 0.35f, m_cleanRate = 0.015f, m_dirtMost = 0.8f;
    glm::vec3 m_mudColour{0.30f, 0.21f, 0.13f};
    float m_dirtDog = 0.0f;

    bool loadLevel();
    void buildNavMesh();
    void setupAi();
    bool makeLook(const std::string& species, Look& look); // the pack's model, else one made of blocks
    bool packLook(const std::string& species, Look& look);
    khy::ModelModule::ModelId loadDog(const std::string& breed);
    void spawnAnimal(const std::string& species, const glm::vec3& at, float yaw);
    void updatePlayer(float dt);
    void updateCamera(float dt);
    void teachNearest();
    void learnAll();
    void buildPanel();
    void showAnim(khy::ModelModule::InstanceId instance, const Look& look, const std::string& anim, std::string& playing);

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::DemoControlsModule* m_controls = nullptr; // the shared controls (khy/DemoControls.h)
    bool pressed(const char* action) const;
    std::string m_status;

    khy::AssetCatalog m_catalog;
    std::string m_packDir;
    khy::SceneFile m_scene;
    khy::LoadedScene m_loaded;
    std::unique_ptr<khy::DynamicMeshRenderer> m_ground;

    khy::ai::NavMesh m_nav;
    std::string m_navStatus;
    khy::ai::AiWorld m_ai{ 2026 };
    std::map<std::string, Look> m_looks;
    std::vector<Animal> m_animals;
    uint32_t m_nextId = 100;

    // The player's dog.
    static constexpr khy::ai::AgentId kPlayer = 1;
    khy::ModelModule::InstanceId m_dog = 0;
    Look m_dogLook;
    std::string m_dogPlaying;
    glm::vec3 m_pos{0.0f}, m_vel{0.0f};
    float m_yaw = 180.0f;
    float m_barkTimer = 0.0f;
    khy::CameraRig m_rig;
    bool m_captured = false;
    bool m_grabClick = false; // the left button is still down from the click that grabbed the mouse
    float m_mouseSensitivity = 0.15f, m_stickSpeed = 140.0f;

    // Autopilot (KHY_FARM_AUTOPILOT=1): the dog runs a lap through the
    // meadow for headless screenshots and checks.
    bool m_autopilot = false;
    float m_time = 0.0f;
    bool m_lineup = false; // KHY_FARM_LINEUP=1: every kind in a row, facing +X
    bool m_showDebug = false;
    bool m_showNav = false;
    std::unique_ptr<khy::DynamicMeshRenderer> m_navMesh;
    std::vector<std::string> m_log; // recent events, newest last

    // Teaching by example (docs/AI.md): what E shows the nearest animal.
    static constexpr std::array<const char*, 7> kLessons{ "graze", "rest", "investigate", "watch", "regroup", "flee", "wander" };
    size_t m_lesson = 0;
};

} // namespace farm
