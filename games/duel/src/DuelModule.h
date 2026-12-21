// DuelModule: the fighters, the rounds and the HUD of the one-on-one fist fight
#pragma once

#include "khy/AnimRig.h"
#include "khy/BonePieces.h"
#include "khy/Decals.h"
#include "khy/Animator.h"
#include "khy/Capabilities.h"
#include "khy/CharacterIk.h"
#include "khy/Combat.h"
#include "khy/HitboxView.h"
#include "khy/Locomotion.h"
#include "khy/Hitboxes.h"
#include "khy/Application.h"
#include "khy/Module.h"
#include "khy/Ragdoll.h"
#include "khy/RigidWorld.h"
#include "khy/ai/AiWorld.h"
#include "khy/modules/ModelModule.h"

#include "PlayerBody.h"


#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class DebugDrawModule;
class DynamicMeshRenderer;
class InputModule;
class RigidBodyModule;
} // namespace khy
namespace khy::ui { class Page; }

namespace duel {

class SparringBot;

// One corner of the HUD: what its panel shows.
struct Corner {
    std::string name, health = "100%", stamina = "100%", wins, note;
    bool low = false;
};

// Duel: a one-on-one fist fight in a ring, best of three rounds. The rules
// are khy::Combatant's (khy/Combat.h): jabs are quick and cheap, the
// uppercut is slow and knocks people down, the knee breaks a guard, a
// block raised just in time parries, stamina runs every one of them. A
// knockdown is a Jolt ragdoll that gets back up; a knockout stays down.
//
// The opponent is a sparring bot (SparringBot.h), or a second player: F2
// (Back on a controller) hands the red corner to the second controller,
// or to the arrow keys and the number pad when there's only one.
//
// Bodies: Quaternius' Universal Animation Library mannequin (CC0), with
// UAL 2's melee clips when it's there (assets/animations/UAL2.fbx, or the
// pack under KHY_ASSETS_DIR); UAL 1's punches otherwise.
//
// Headless / demo switches: KHY_DUEL_BOTS=1 (both corners are bots),
// KHY_DUEL_QUIT=<s> (quit after that long, logging the score), KHY_DUEL_SEED
// (the bots' dice), KHY_DUEL_LEVEL=easy|normal|hard (the bot).
class DuelModule : public khy::Module {
public:
    DuelModule();
    ~DuelModule() override;
    void shutdown() override;
    const char* name() const override { return "Duel"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    // The Inspector's rows for the duel (Modules > Duel): its skin hits and wound marks (G1013), live only.
    void editorProps(std::vector<khy::editor::Prop>& out) override;

    // What a fighter wants this frame: from a player's controls or a bot.
    struct Intent {
        glm::vec2 move{0.0f};   // x = right (the fighter's own), y = toward the opponent
        bool light = false, heavy = false, kick = false, dodge = false;
        bool block = false;
    };

    struct Fighter {
        int corner = 0;                 // 0 blue, 1 red
        std::string name;
        glm::vec3 tint{1.0f};
        bool bot = true;
        int player = 0;                 // input map
        std::unique_ptr<SparringBot> brain;
        khy::CombatantId id = 0;
        khy::RigidWorld::CharacterId body = 0;
        glm::vec3 facing{0.0f, 0.0f, -1.0f};
        glm::vec3 push{0.0f};           // knockback still being applied (m/s)
        int wins = 0;
        // Drawing: the shared player's body (games/template/animation, khy_player): its footwork faces the other
        // fighter and steps any way (setStrafe), its stance is the guard (setStance), the strikes, flinches and dodges
        // play on it (strike()), and its feet stand on the canvas the way every game's do.
        khy::ModelModule::InstanceId model = 0;
        std::unique_ptr<starter::PlayerBody> shared;
        std::unique_ptr<khy::Locomotion> loco; // only what the body is doing (Locomotion::show): the duel moves the capsule
        int lastState = -1;
        bool leftHand = false;          // hit reactions alternate
        float guard = 0.0f;             // IK hands up: 0 relaxed .. 1 blocking
        bool gotUp = false;             // the get-up clip is playing
        bool won = false;               // the win clip played
        glm::vec3 lastFeet{0.0f};
        // Strikes: light chains jab, cross, hook; a press during a strike
        // is kept for a moment and thrown when the fighter can act.
        int combo = -1;
        float sinceLight = 9.0f;
        float lightLength = 0.0f; // how long the last punch of the chain took
        std::string buffered;
        float bufferAge = 0.0f;
        std::string lastHit;            // the attack that last landed on this fighter
        float dodgeSide = 0.0f;         // -1 left, 1 right, 0 back
        float flinch = 0.0f;            // hit reaction weight (fades)
        glm::vec3 flinchDir{0.0f};
        // Ragdoll (knockdown / knockout).
        khy::IRagdollPhysics::RagdollHandle ragdoll = 0;
        khy::RagdollDesc ragdollDesc;
        khy::RagdollSkinBinding binding;
        float downTime = 0.0f;
        std::vector<glm::mat4> getUpFrom; // the lying pose, blended out of
        float getUpAge = -1.0f;
        Intent intent;
        // Hitboxes: which strike volumes the current attack swings ("fists", "knees", "feet").
        std::string volumes;
        // This frame's skin matrices (bone world times its inverse bind; G1013: the hits land on the skin through them).
        std::vector<glm::mat4> skin;
    };

private:
    void loadCharacter();
    void buildArena();
    void buildAmbience(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx); // levels/gym.level.json (G250)
    void updateAmbience();
    void spawnFighters();
    void startRound(bool newMatch);
    void setTwoPlayers(bool on);

    Intent readPlayer(Fighter& f);
    void updateFighter(Fighter& f, Fighter& other, float dt);
    void onHit(const khy::HitEvent& e);
    // The strikes by name: jab, cross, hook, uppercut, knee, kick.
    khy::AttackDesc attackNamed(const std::string& name) const;
    void throwStrike(Fighter& f, khy::Combatant& c, float distance, float dt);
    void knockDown(Fighter& f, const glm::vec3& push);
    void getUp(Fighter& f);
    void updateCamera(float dt);

    // Bodies (Body.cpp).
    void setupBody(Fighter& f);
    void animateBody(Fighter& f, const Fighter& other, float dt);
    // Hurt boxes on the bones and the strike volumes of the current attack,
    // from this frame's pose (Body.cpp, docs/HITBOXES.md).
    void updateHitboxes(Fighter& f);

    // HUD (Hud.cpp, ui/duel_hud.rml).
    void buildHud();
    void updateHud();

    Fighter& fighter(khy::CombatantId id) { return m_fighters[0].id == id ? m_fighters[0] : m_fighters[1]; }

    khy::Application* m_app = nullptr;
    khy::RigidBodyModule* m_rigid = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::IRagdollPhysics* m_ragdolls = nullptr;
    std::vector<khy::RigidWorld::BodyId> m_ropes; // what a kick or a hook can bounce off

    khy::CombatWorld m_combat;
    // Tactics for the bots (SparringBot, data/boxer.yml); a player is an actor.
    khy::ai::AiWorld m_ai;
    void syncAi();
    void thinkAi(float dt);
    Fighter m_fighters[2];
    std::unique_ptr<khy::DynamicMeshRenderer> m_arena, m_block;
    std::unique_ptr<khy::DynamicMeshRenderer> m_crowd[4]; // the spectators, in four groups that bob out of step
    std::vector<khy::Light> m_lamps;                       // the ring lamps (point lights)

    enum class Phase : uint8_t { Intro, Fight, RoundOver, MatchOver };
    Phase m_phase = Phase::Intro;
    float m_phaseTime = 0.0f;
    int m_round = 1;
    std::string m_roundWinner;
    bool m_roundOnTime = false; // the last round ended on the clock, not by a knockout
    bool m_twoPlayers = false, m_allBots = false;
    float m_quitAfter = -1.0f, m_clock = 0.0f, m_reportAt = 5.0f;
    uint32_t m_seed = 1;
    std::string m_level = "normal";
    struct Tally { int hits = 0, blocks = 0, parries = 0, guardBreaks = 0, knockdowns = 0, recoils = 0; std::map<std::string, int> thrown, zones; } m_tally[2];

    // Camera.
    glm::vec3 m_camMid{0.0f};
    float m_camSide = 1.0f, m_camDist = 5.0f;
    bool m_camInit = false;
    float m_shake = 0.0f, m_shakeTime = 0.0f; // camera jolt on a hit (m), from the hit stop

    // Hitboxes: one set for the mannequin (BodyShape's 16 capsules), fists,
    // knees and feet as strike volumes, and the hitbox view (F3).
    khy::HitboxSet m_hitboxes;
    struct Volumes { khy::StrikeVolume fist[2], knee[2], foot[2]; } m_volumes;
    bool m_hitboxesReady = false;
    khy::HitboxView m_hitboxView;
    khy::DebugDrawModule* m_debugDraw = nullptr;
    std::vector<khy::HurtBox> m_hurtScratch;
    std::vector<khy::Capsule> m_strikeScratch;
    // G1013 (Kontact limbs, docs/KONTACT.md "Fight hits on the skin"): the mannequin cut into one closed piece per bone,
    // given to each fighter with its pose (Combatant::setSkin), so a punch lands where it meets the skin, not the capsule's
    // air round it. KHY_SKIN_HITS=0 (or the Inspector) goes back to the capsules alone.
    std::vector<khy::BonePiece> m_skinPieces;
    // A bruise where a blow met the skin: the piece and the point in its rest space, so it stays on that spot of the arm
    // or head whatever the pose (the same thing an online hit sends, khy/LimbHits.h). Its decal is placed again each frame.
    struct WoundMark {
        int corner = 0;                // whose skin
        int piece = -1;
        glm::vec3 rest{0.0f};          // the point, in the piece's rest space
        glm::vec3 restNormal{0.0f, 0.0f, 1.0f}; // out of the skin there, in the piece's rest space
        khy::DecalId decal = 0;
    };
    std::vector<WoundMark> m_marks;
    int m_maxMarks = 12;         // per fighter; the oldest goes first (KHY_DUEL_MARKS, 0 = none)
    float m_markSize = 0.06f;    // m across
    size_t m_skinLanded = 0, m_skinMissed = 0; // this match: blows on the skin, and box touches that missed it
    void addWoundMark(const khy::HitEvent& e);
    void placeWoundMarks();
    void clearWoundMarks();
    // Each strike's active window found in its clip (khy::strikeTiming), by attack name.
    std::map<std::string, khy::StrikeTiming> m_strikeTiming;

    // The mannequin and its clips.
    khy::ModelModule::ModelId m_charModel = 0;
    khy::ModelData m_rigData;
    std::unique_ptr<khy::AnimationSet> m_animSet;
    float m_modelYaw = 0.0f;
    bool m_meleeClips = false; // UAL 2 is there
    bool m_fullUal1 = false;   // the whole UAL 1 (a kick, dodges, more hits) is there
    // A move on the body: the first of `clips` the rig has, stretched to last `seconds` (the rules' timing), on the upper
    // body (the legs keep their footwork) or the whole body. False when none is there.
    bool play(Fighter& f, std::initializer_list<const char*> clips, float seconds, bool wholeBody, float fade = 0.06f);
    bool m_hasKick = false; // the whole UAL 1 (its kick) is there

    // HUD.
    struct Hud { Corner c[2]; std::string banner, sub, hint, round; };
    Hud m_hud;
    std::unique_ptr<khy::ui::Page> m_hudPage;
};

} // namespace duel
