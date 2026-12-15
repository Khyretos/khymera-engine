#pragma once

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/Equipment.h"
#include "khy/ModelAsset.h"
#include "khy/Moveset.h"
#include "khy/Outfit.h"
#include "khy/ProceduralAnim.h"
#include "khy/PeopleLibrary.h"
#include "khy/modules/ModelModule.h"

#include "Strings.h"
#include "Swing.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <map>

#include <memory>
#include <string>
#include <vector>

namespace khy {
class Application;
class DynamicMeshRenderer;
class PhysicsModule;
struct RenderContext;
struct ShadowRenderContext;
} // namespace khy

namespace tennis {

// The people: Quaternius' Universal Animation Library mannequin (CC0,
// assets/animations/UAL1_Standard.fbx), with UAL 2's side steps and
// cheers when that pack is there. Loaded once (Rig), shared by every
// player and spectator. Without the file everyone is a coloured block.
class Rig {
public:
    explicit Rig(khy::Application& app);
    ~Rig();
    bool load(khy::ModelModule& models);
    // POLYGON Shops' tennis racket (SM_Prop_Sport_Tennis_Racket_01) when the
    // pack is under KHY_ASSETS_DIR or assets/synty; else the racket is drawn
    // from boxes.
    bool loadRacket(khy::ModelModule& models);
    // FEMFX strings (Strings.h): each racket's bed is made on its first hit.
    // Without physics the strings stay straight.
    void setPhysics(khy::PhysicsModule* physics) { m_physics = physics; }
    // A new string bed (null without physics, or past the most there can be).
    std::unique_ptr<StringBed> makeStringBed();
    void freeStringBed(const StringBed& bed) { m_freeBeds.push_back(bed.slot()); }
    const StringLayout& strings() const { return m_strings; }
    khy::DynamicMeshRenderer& stringsMesh() { return *m_stringsMesh; } // straight, racket frame
    khy::ModelModule::ModelId racketModel() const { return m_racketModel; }
    const std::string& racketTexture() const { return m_racketTexture; }
    const glm::mat4& racketAlign() const { return m_racketAlign; } // our racket frame (grip at the hand, shaft +Y, strings +Z) -> the model's
    bool loaded() const { return m_model != 0; }

    khy::ModelModule::ModelId model() const { return m_model; }
    // The mannequin in these clothes: one copy per outfit, shared.
    khy::ModelModule::ModelId outfitModel(khy::ModelModule& models, const khy::Outfit& outfit);
    // Synty people to pick as a body (the menu's Body row), posed from the mannequin.
    khy::PeopleLibrary& people() { return m_people; }
    const khy::PeopleLibrary::Body* person(khy::ModelModule& models, int person) { return m_people.body(person, models, m_base); }
    const khy::ModelData& data() const { return m_rig; }
    const khy::AnimationSet& set() const { return *m_set; }
    float modelYaw() const { return m_modelYaw; }
    // khy::modelForward of the mannequin, found once at load (it searches the
    // bones by name: a sixth of the players' frame when it ran every frame).
    const glm::vec3& forward() const { return m_forward; }
    const khy::TwoBoneChain& arm(int side) const { return m_arm[side]; } // 0 left, 1 right
    const khy::HumanArm& humanArm(int side) const { return m_human[side]; } // the same arm with a person's ranges
    // The body as capsules fitted to the mannequin's mesh (the arms and the
    // racket keep out of it), and the hands' palms and the body's sockets.
    const khy::BodyShape& bodyShape() const { return m_body; }
    const khy::Equipment& equipment() const { return m_equip; }
    // The racket as equipment, in our racket frame: held in the right palm
    // by its handle ("main"); the left hand above it for a two-handed
    // backhand ("support") or cradling the throat while waiting ("throat").
    const khy::Equippable& racketItem() const { return m_racketItem; }
    // What of the racket hits (task 199, the strike surface of task 196): a
    // face, the strings from the throat to the tip, both sides.
    const khy::StrikeSurface& racketStrike() const { return m_racketStrike; }
    int supportGrip() const { return m_supportGrip; }
    int throatGrip() const { return m_throatGrip; }
    const khy::TwoBoneChain& leg(int side) const { return m_leg[side]; }
    int pelvis() const { return m_pelvis; }
    int spine(int i) const { return m_spine[i]; } // 0..2, hips up
    int bone(const char* name) const { return m_rig.findBone(name); }
    khy::DynamicMeshRenderer& block() { return *m_block; }
    khy::DynamicMeshRenderer& racketMesh() { return *m_racket; }
    bool sideSteps() const { return m_sideSteps; }
    khy::Application& app() { return m_app; }

private:
    khy::Application& m_app;
    khy::ModelModule::ModelId m_model = 0;
    khy::ModelData m_base;                                      // the mannequin, to dress
    std::map<std::string, khy::ModelModule::ModelId> m_outfits; // dressed copies, by outfitKey
    khy::PeopleLibrary m_people;
    khy::ModelData m_rig;
    std::unique_ptr<khy::AnimationSet> m_set;
    float m_modelYaw = 0.0f;
    glm::vec3 m_forward{ 0.0f, 0.0f, 1.0f };
    khy::TwoBoneChain m_arm[2], m_leg[2];
    khy::HumanArm m_human[2];
    khy::BodyShape m_body;
    khy::Equipment m_equip;
    khy::Equippable m_racketItem;
    int m_supportGrip = -1, m_throatGrip = -1;
    khy::StrikeSurface m_racketStrike;
    void makeRacketItem();
    int m_pelvis = -1, m_spine[3] = { -1, -1, -1 };
    bool m_sideSteps = false;
    khy::ModelModule::ModelId m_racketModel = 0;
    std::string m_racketTexture;
    glm::mat4 m_racketAlign{1.0f};
    std::unique_ptr<khy::DynamicMeshRenderer> m_block, m_racket;
    khy::PhysicsModule* m_physics = nullptr;
    StringLayout m_strings;
    std::unique_ptr<khy::DynamicMeshRenderer> m_stringsMesh;
    int m_stringBeds = 0;          // parking places handed out so far
    std::vector<int> m_freeBeds;   // ... and given back
};

// What the body does this frame for a stroke (Swing.h). A swing is
// procedural: the shoulders turn, the knees bend and two-bone IK takes the
// racket arm along the stroke's path through the contact point, so the
// racket meets the ball wherever it really is.
struct SwingPose {
    Stroke stroke = Stroke::Ready;
    bool backhand = false;
    float t = kSwingIdle;        // Swing.h's clock
    glm::vec3 contact{0.0f};     // the ball at contact, in the body's frame (x right, y up, z forward)
    bool tossing = false;        // serving: the other hand throws the ball up
    // Task 199: the ball at contact and the way the shot goes, in the world
    // (worldAim: these win over `contact`; the body works out its own frame).
    bool worldAim = false;
    glm::vec3 contactWorld{0.0f};
    glm::vec3 faceWorld{0.0f, 0.0f, 1.0f};
    bool seeBall = false;        // the eyes follow the ball...
    glm::vec3 ballWorld{0.0f};   // ... here
    bool measure = false;        // this frame is contact: note how close the racket came (Body::takeReport)
    bool lieSearch = true;       // task 199b: near contact, turn the shaft in the strings' plane to a lie the arm can hold (KHY_TENNIS_LIE=0: off)
};

// One person on screen. Tennis players hold a racket; spectators sit,
// stand and cheer.
class Body {
public:
    Body(Rig& rig, khy::ModelModule& models, const glm::vec3& tint, bool racket);
    ~Body();
    Body(const Body&) = delete;
    Body& operator=(const Body&) = delete;

    enum class Mood : uint8_t { Play, Stand, Sit, Cheer, Groan };
    // feet: world; yaw: the way the body faces (sin, 0, cos); velocity:
    // world, for the legs; facingNet: while playing, the feet shuffle
    // sideways instead of turning.
    void update(const glm::vec3& feet, float yawDegrees, const glm::vec3& velocity, const SwingPose& swing, Mood mood, float dt);
    // update() in two halves, for many bodies at once (TennisModule::
    // updateBodies): pose() works the body out (the clip, the swing, the
    // arms' IK) and touches only this Body, so different bodies may pose on
    // different threads; apply() then hands the result to the models and
    // the strings, on the main thread.
    void pose(const glm::vec3& feet, float yawDegrees, const glm::vec3& velocity, const SwingPose& swing, Mood mood, float dt);
    void apply(float dt);
    void setTint(const glm::vec3& tint);
    void setOutfit(const khy::Outfit& outfit); // dressed (docs/OUTFITS.md), not tinted
    void setPerson(int person);                // a Synty person over the mannequin (0: none)
    void setVisible(bool visible);
    bool visible() const { return m_visible; }
    // The racket's grip-to-head transform in the world (for drawing it and
    // for the hit's sound); identity without a racket.
    const glm::mat4& racket() const { return m_racketWorld; }
    // The hand holding the ball on a serve (world).
    glm::vec3 tossHand() const { return m_tossHand; }
    // The ball met the strings at `ball` (world) moving at `velocity`
    // (world, m/s): the FEMFX strings take the blow.
    void hitStrings(const glm::vec3& ball, const glm::vec3& velocity);
    // KHY_TENNIS_HASH: folds this frame's pose (every bone, the racket, the
    // toss hand) into `h` (FNV-1a over the float bits), to check that a
    // change keeps every body exactly as it was.
    void hashPose(uint64_t& h) const;
    // KHY_TENNIS_POSEDUMP: the same numbers as floats, to compare two builds.
    void dumpPose(std::vector<float>& out) const;
    float stringDepth() const { return m_bed ? m_bed->depth() : 0.0f; } // m (KHY_TENNIS_STRINGTEST)
    // At contact (SwingPose::measure, task 199): how far the ball's centre
    // was from where the hitting face puts it (m), how far the face turned
    // from the shot's way (degrees), which side of the strings the ball was
    // (m, + in front) and how deep each arm was in the body (m, 0 left, 1 right).
    // Task 199b: how far the shaft was turned round the face's normal for a
    // lie the arm can hold (degrees), and the stroke's own lie's score
    // before (face degrees off + 2 per cm off the ball; -1: not searched).
    struct ContactReport {
        bool fresh = false;
        float gap = 0.0f, faceDegrees = 0.0f, ballInFront = 0.0f;
        float penetration[2] = { 0.0f, 0.0f };
        float lieTurn = 0.0f, scoreBeforeLie = -1.0f;
    };
    ContactReport takeReport() {
        ContactReport r = m_report;
        m_report.fresh = false;
        return r;
    }

    void render(const khy::RenderContext& ctx);
    void renderShadow(const khy::ShadowRenderContext& ctx);

private:
    Rig& m_rig;
    khy::ModelModule& m_models;
    khy::ModelModule::InstanceId m_instance = 0;
    khy::ModelModule::InstanceId m_racketInstance = 0;
    std::unique_ptr<khy::Animator> m_anim;
    khy::Equipment m_equip;                   // this person's: the racket in the right hand
    khy::BodyAvoidState m_avoid[2];           // each arm's way round the body, frame to frame
    float m_lieTurn = 0.0f;                   // task 199b: the shaft's turn round the face's normal near contact (degrees)
    struct States { int idle = -1, run = -1, sprint = -1, left = -1, right = -1, back = -1, sit = -1, cheer = -1, groan = -1, clap = -1; } m_st;
    bool m_hasRacket = false;
    bool m_visible = true;
    glm::vec3 m_tint{1.0f};
    std::string m_dressedAs;                  // the outfit m_instance wears ("": the tinted mannequin)
    int m_person = 0;                         // the Synty person drawn (0: the mannequin is)
    khy::ModelModule::InstanceId m_personInstance = 0;
    glm::mat4 m_xf{1.0f};
    glm::mat4 m_racketWorld{1.0f};
    glm::vec3 m_tossHand{0.0f};
    glm::vec3 m_racketVel{0.0f};              // world, m/s: the head's middle
    glm::vec3 m_racketHead{0.0f};             // world, last frame
    std::unique_ptr<StringBed> m_bed;         // made on the first hit
    std::unique_ptr<khy::DynamicMeshRenderer> m_bentStrings;
    std::vector<glm::vec3> m_bentPoints;
    std::vector<glm::mat4> m_locals;          // pose()'s bone transforms, for apply()
    std::vector<glm::mat4> m_world;           // update()'s bones in model space (kept, so no allocation a frame)
    bool m_bent = false;                      // draw m_bentStrings, not the rig's straight ones
    void updateStrings(float dt);
    khy::Gaze m_gaze;                         // the eyes on the ball (players)
    ContactReport m_report;
};

} // namespace tennis
