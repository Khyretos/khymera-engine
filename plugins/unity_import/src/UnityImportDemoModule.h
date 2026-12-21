#pragma once

#include "UnityStore.h"

#include "khy/AnimRig.h"
#include "khy/Module.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/Random.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/ModelModule.h"
#include "khy/ui/Page.h"

#include <glm/glm.hpp>

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class OrbitCameraModule;
}

namespace khy_unity {

// The Unity import demo: Kees's Unity Asset Store packs (assets/unity-store/,
// never committed) as the engine sees them, in one world with four places:
//  - Animations: a pack's clip on its own skeleton (its mesh, or the bones
//    as sticks when the file has none) beside our UAL mannequin playing the
//    same clip retargeted, with what matched and what didn't.
//  - Models: every model of a pack, one on a turntable or the whole pack in
//    rows, textured from the pack's own material files; a rigged person also
//    plays our UAL clips retargeted onto it.
//  - Wildlife: the animal packs' animals roaming a meadow among the nature
//    pack's trees and rocks, idle/walk/run (or fly) picked from their clips.
//  - Effects: the particle systems tools/unity_store/unity_particles.py
//    rebuilt as ParticleLibrary effects, with how each one translated.
class UnityImportDemoModule : public khy::Module {
public:
    const char* name() const override { return "UnityImportDemo"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;
    void renderTranslucent(const khy::RenderContext& ctx) override;
    void shutdown() override;
    // The file browser (B): an ImGui window with each place's packs as a
    // tree of folders and files, and the clips of what is shown.
    void renderUi() override;
    bool playerUi() const override { return m_browserOpen; }

    enum class Area { Animations, Models, Wildlife, Effects };
    static constexpr int kAreas = 4;

private:
    using ModelId = khy::ModelModule::ModelId;
    using InstanceId = khy::ModelModule::InstanceId;

    // ---- shared
    void defineInput();
    void readInput();
    void buildGround();
    void buildPanel();
    void showNeedsPacks(bool sent); // the card for a run with no packs
    void goTo(Area area);
    // Loads a pack's model the one way every place here does (clips cut by
    // their clip list, textures from the pack's material files). 0 if it
    // can't be read.
    // How an animal is dressed: a prefab's skin ("" = the file's own) and
    // which part of each set of alternatives shows (alternativeParts).
    struct Dress {
        std::string look;
        std::vector<int> parts; // per PartGroup; empty = the defaults
        bool custom() const { return !look.empty() || !parts.empty(); }
        std::string key() const;
    };
    ModelId loadPackModel(const StorePack& pack, const std::string& relative);
    khy::ModelLoadOptions packOptions(const StorePack& pack, const std::string& relative, const Dress& dress);
    // The sets of alternative parts each animal file has, by file (absolute), as loaded.
    std::map<std::string, std::vector<PartGroup>> m_partGroups;
    const StorePack* packOf(const std::filesystem::path& file) const;
    std::string relativeTo(const StorePack& pack, const std::filesystem::path& file) const;
    // UAL clips retargeted onto `model` (a rigged person), added to it once.
    // The index of the first, -1 if it isn't a person.
    int ourClipsOn(ModelId model);

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    std::filesystem::path m_root;
    std::vector<StorePack> m_packs;
    std::string m_status;
    std::unique_ptr<khy::ui::Page> m_needsPacks; // the card shown when there are no packs to read
    Area m_area = Area::Animations;
    int m_areaChoice = 0;
    std::unique_ptr<khy::DynamicMeshRenderer> m_ground, m_sticks;
    khy::Rng m_rng{ 20261108u };
    float m_clock = 0.0f;

    // Our mannequin (UAL1, CC0) and its clips.
    ModelId m_ual = 0;
    int m_ualClipCount = 0;
    std::map<ModelId, int> m_ourClips; // model -> first UAL clip retargeted onto it (-1: not a person)

    // ---- File browser
    void setBrowserOpen(bool open);
    void drawBrowser();
    bool m_browserOpen = false;
    bool m_browserFocusFilter = false, m_browserAtStart = false;
    std::string m_filter;
    std::vector<std::pair<khy::Module*, bool>> m_hiddenPanels; // developer panels hidden while the browser shows

    // ---- Drone camera (C): fly anywhere, look with a mouse drag or the right stick.
    void setDrone(bool on);
    void flyDrone(float dt);
    bool m_drone = false;
    glm::vec3 m_dronePos{0.0f};
    float m_droneYaw = 0.0f, m_dronePitch = 0.0f, m_droneSpeed = 8.0f;

    // ---- Animations
    void pickAnimPack();
    // The pack's file at m_animFile, or the first after it that has clips (up to 8 tried).
    void openClipFile();
    void loadAnimFile();
    void playAnimClip();
    void standOnPads();
    void drawSticks(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx);
    std::vector<int> m_animPacks; // into m_packs: packs with clip files
    int m_animPack = 0, m_animFile = 0, m_animClip = 0;
    ModelId m_src = 0;
    InstanceId m_srcShown = 0;    // the file's own mesh, when it has one
    InstanceId m_mannequin = 0;
    std::shared_ptr<khy::AnimationSet> m_srcSet;
    std::vector<std::string> m_srcClips;
    float m_srcTime = 0.0f, m_stickScale = 1.0f;
    float m_srcLift = 0.0f; // what stands the file's character (or its sticks) on the pad, in its own scale
    float m_animSpeed = 1.0f;
    bool m_animLoop = true, m_restMatch = true, m_showBones = true;
    int m_humanBones = 0;               // the source's bones recognised as a person's
    khy::BoneMatch m_match;             // source -> mannequin
    std::map<std::string, int> m_retargeted; // "<file>|rest" -> first clip on the mannequin
    int m_retargetedFirst = -1;
    std::string m_animInfo, m_animUnmatched;

    // ---- Models
    void pickModelPack();
    void showModel();
    void clearGrid();
    void growGrid();
    std::vector<int> m_modelPacks;
    int m_modelPack = 0, m_model = 0, m_modelClip = 0;
    ModelId m_shownModel = 0;
    InstanceId m_shown = 0;
    std::vector<std::string> m_shownClips;
    bool m_turntable = true, m_wholePack = false;
    float m_turn = 0.0f;
    float m_shownScale = 1.0f; // a person's file out of a person's size: drawn at 1.7 m (personScaleOf)
    std::string m_modelInfo;
    std::vector<InstanceId> m_grid;
    size_t m_gridNext = 0;
    float m_gridX = 0.0f, m_gridZ = 0.0f, m_gridRowDepth = 0.0f;

    // ---- Wildlife
    struct Beast {
        int spec = -1;
        ModelId model = 0;
        InstanceId instance = 0;
        ClipRoles roles;
        float walkSpeed = 1.0f, runSpeed = 3.0f, flySpeed = 6.0f; // m/s, from the clips' own travel when they have it
        float radius = 0.5f;       // footprint (m)
        float facing = 0.0f;       // radians: the model's forward from +Z
        float lift = 0.0f;         // m: raises the model so its standing pose's lowest point is on the ground
        glm::vec3 position{0.0f};
        float yaw = 0.0f;          // radians, where it heads
        glm::vec3 target{0.0f};
        enum class Doing { Idle, Walk, Run, Fly, Shown } doing = Doing::Idle;
        float timer = 0.0f;
        float flyAngle = 0.0f, flyRadius = 10.0f, flyHeight = 6.0f;
        float height = 0.0f;       // m above the ground (a bird in the air)
        bool landing = false;      // a bird coming down
        Dress dress;
    };
    // The focused animal in another skin or with other parts shown.
    void redress(Beast& b);
    std::vector<std::string> focusedSkins() const;
    // "Name.fbx" of the pack for a Mecanim clip file "Name@Clip.fbx", or "".
    std::string restModelFor(const StorePack& pack, const std::string& relative) const;
    std::string m_restNote;
    const std::vector<PartGroup>* focusedGroups() const;
    static constexpr size_t kPartChoices = 4;
    int m_skinChoice = 0;
    std::array<int, kPartChoices> m_partChoice{};
    void loadNextAnimal();
    void loadNextScenery();
    void roam(Beast& b, float dt);
    void startDoing(Beast& b, Beast::Doing doing);
    void focusAnimal();
    // Where a beast is drawn: its model space to the world.
    static glm::mat4 placeOf(const Beast& b);
    // KHY_UNITY_CLOSE=1: the camera on the head of `b` from outside it (CloseUp.h); false if
    // it has nothing drawn to frame.
    bool closeUpOnHead(const Beast& b, const khy::ModelData& d, khy::OrbitCameraModule& orbit);
    bool m_closeUp = false;        // the camera follows the head, not the middle
    float m_closeMinDistance = 0.5f; // the orbit camera's own closest, given back after a close-up
    void leaveCloseUp();
    int m_closeBone = -1;          // the head bone, -1: the head's place in model space
    glm::vec3 m_closeInBone{0.0f}; // the head's middle in that bone's space
    glm::vec3 m_closeCentre{0.0f}; // ... in model space
    glm::vec3 m_closeTarget{0.0f}; // where the camera looks now (eased)
    float m_closeSize = 0.0f;      // the head's size (m), to keep it beside the side panel
    float m_closePanelLogged = 0.0f; // the panel share last logged (0: none yet)
    float m_closeDistance = 0.0f;    // the close-up's distance before the side panel's room
    float m_closePushed = -1.0f;     // the distance the panel's room last set, -1: none
    void loadMoreClips(Beast& b);
    std::vector<AnimalSpec> m_specs;
    std::vector<Beast> m_herd;
    size_t m_nextSpec = 0;
    int m_maxAnimals = 80;
    int m_focus = -1;              // into m_herd; -1 = the whole meadow
    int m_focusClip = 0;
    int m_animalChoice = 0;        // the panel's: 0 = the meadow, n = animal n-1
    int m_pendingFocus = -1;       // KHY_UNITY_FOCUS: picked once it is in
    bool m_follow = true;
    std::vector<std::filesystem::path> m_scenery; // nature pack models to scatter
    size_t m_nextScenery = 0;
    std::vector<InstanceId> m_props;
    // Rocks and trees as upright cylinders: the orbit camera stays out of them.
    struct Obstacle {
        glm::vec2 centre{ 0.0f };
        float radius = 0.0f, top = 0.0f;
    };
    std::vector<Obstacle> m_obstacles;
    float m_wantedDistance = -1.0f; // the orbit distance asked for, before an obstacle shortened it
    float m_shownDistance = -1.0f;  // what this module last set
    void keepCameraOutOfScenery();
    // How far the camera can back off from `target` along that pitch and yaw before a rock, a
    // tree's crown or a bush is in the way (at most `upTo` m).
    float clearDistance(const glm::vec3& target, float pitch, float yaw, float upTo) const;
    // KHY_UNITY_ANIMAL=wolf,fox,...: pictures of named animals, one after another.
    std::vector<std::string> m_wantedAnimals;
    size_t m_wantedAnimal = 0;
    float m_wantedClock = 0.0f, m_wantedEvery = 6.0f;
    bool m_wantedShown = false;
    void focusWantedAnimal();

    // ---- Effects
    void loadEffects();
    void pickEffectPack();
    void playEffect();
    std::unique_ptr<khy::ParticleEffects> m_fx;
    std::unique_ptr<khy::ParticleLibrary> m_library;
    struct EffectPack {
        std::string pack, prefix;
        std::vector<std::string> names; // prefixed, without the sub-effects
        nlohmann::json report;
    };
    std::vector<EffectPack> m_effectPacks;
    int m_effectPack = 0, m_effect = 0;
    bool m_effectRepeat = true, m_effectRing = false;
    float m_effectEvery = 2.5f, m_effectScale = 1.0f, m_effectClock = 0.0f;
    std::vector<khy::ParticleLibrary::EmitterId> m_streams;
    std::string m_effectsLoaded;
};

} // namespace khy_unity
