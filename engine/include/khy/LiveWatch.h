#pragma once
// LiveWatch: the animation players and state machines a game lets tools see
// by name (the editor's Animation and State Machine panels, docs/EDITOR.md).
//
// A game that owns an AnimPlayer or a khy::fsm::StateMachine itself (the
// starter game's PlayerBody does) adds it here so the editor can find it;
// the ones ModelModule and fsm.* make are found without this. Adding costs a
// name and a pointer and changes nothing the game does: the editor only
// reads, unless someone uses its controls. Main thread only. Remove before
// the object goes (watch::Scope does it for you).
//
// A player added with its AnimationSet and the skeleton it was made from
// also gets the project's clip edits (khy/AnimEdits.h: trims, bone fixes,
// held joint limits from editor_animation.json), in game as in the editor,
// and the editor's clip viewer can show its clips on the character.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class AnimPlayer;
class Animator;
class AnimationSet;
class RigidWorld;
struct AnimEdits;
struct ClothEdits;
struct HairEdits;
struct ModelData;
struct WarpTrack;
namespace fsm {
class StateMachine;
}
namespace mm {
class Matcher;
}
namespace ai {
class AiWorld;
class Crowd;
} // namespace ai

namespace watch {

// An animation player a game lets tools see.
struct Player {
    std::string name;            // what the editor's picker shows ("Player")
    AnimPlayer* player = nullptr;
    uint64_t instance = 0;       // the ModelModule instance it poses (0 = none)
    AnimationSet* clips = nullptr; // the set it plays (null: not given; no clip edits, no clip viewer)
    const ModelData* rig = nullptr; // the skeleton and clips that set was made from
};
// A khy::Animator a game drives itself (the showcase's character): the
// editor reads its state, time and parameters; it has no clip edits.
struct AnimatorEntry {
    std::string name;
    const Animator* animator = nullptr;
    uint64_t instance = 0;       // the ModelModule instance it poses (0 = none)
};
// A state machine a game lets tools see.
struct Machine {
    std::string name;
    fsm::StateMachine* machine = nullptr;
    uint64_t instance = 0;       // a model instance it drives (0 = none)
};

// A physics world whose cloth the editor's Cloth panel lists (each by
// ClothDesc::name). The game's own world (RigidBodyModule) is added by
// itself; a module that makes its own (the cloth demo) adds it. A world
// takes itself off when it goes.
struct World {
    std::string name;
    RigidWorld* world = nullptr;
};

// An AI world (khy::ai::AiWorld: species, agents with needs and moods, their paths, the places they use)
// and a navmesh crowd (khy::ai::Crowd) a game lets the editor's Crowd panel see. Read only: the panel
// draws them in the scene view and graphs the picked agent's needs and moods. They take themselves
// off with a watch::Scope, or by remove().
struct AiSource {
    std::string name;
    const ai::AiWorld* world = nullptr;
};
// A navmesh crowd the Crowd panel shows, by the name it was added with.
struct CrowdSource {
    std::string name;
    const ai::Crowd* crowd = nullptr;
};
// Shows this AI world in the Crowd panel under `name`.
void add(const std::string& name, const ai::AiWorld& world);
// Takes the AI world off the Crowd panel.
void remove(const ai::AiWorld& world);
// The AI worlds the panel lists.
const std::vector<AiSource>& aiWorlds();
// Shows this crowd in the Crowd panel under `name`.
void add(const std::string& name, const ai::Crowd& crowd);
// Takes the crowd off the Crowd panel.
void remove(const ai::Crowd& crowd);
// The crowds the panel lists.
const std::vector<CrowdSource>& crowds();

// A motion matcher (khy/MotionMatching.h) the clip viewer's Matching tab shows: its database, the path asked for and
// the frames it picked. Script ones (anim.match) are added by themselves.
struct MatcherSource {
    std::string name;
    const mm::Matcher* matcher = nullptr;
    uint64_t instance = 0; // the model instance it poses (0 = none)
};
// Shows this matcher in the Matching tab under `name` (adding it again renames it).
void add(const std::string& name, const mm::Matcher& matcher, uint64_t instance = 0);
// Takes the matcher off the tab.
void remove(const mm::Matcher& matcher);
// The matchers the tab lists.
const std::vector<MatcherSource>& matchers();

// Adding the same object again renames it.
void add(const std::string& name, RigidWorld& world);
void remove(const RigidWorld& world); // takes the physics world off the tools
const std::vector<World>& worlds();   // the physics worlds the tools list (the Cloth panel)
// Shows an animation player to the tools (the clip viewer, the Animation panel) under `name`; with its clip set and rig
// the project's clip edits are laid over it.
void add(const std::string& name, AnimPlayer& player, uint64_t instance = 0, AnimationSet* clips = nullptr, const ModelData* rig = nullptr);
// A body's motion check (khy/MotionVerifier.h) on a watched player: the editor's Animation panel
// shows a "Check motion" switch for it and the report as it grows (body part, frames, how far past
// the limit, what to tune). The starter game's PlayerBody gives one. Taken off with the player.
struct MotionCheck {
    std::function<bool()> on;              // checking now
    std::function<void(bool)> set;         // on: start (a fresh report); off: stop and log the report
    std::function<std::string()> report;   // MotionVerifier::Report::text(), PASS/FAIL first
};
// Gives the player a motion check the editor's Animation panel can switch on and read (Check motion).
void setMotionCheck(const AnimPlayer& player, MotionCheck check);
// The player's check, or null.
const MotionCheck* motionCheck(const AnimPlayer& player);
void add(const std::string& name, fsm::StateMachine& machine, uint64_t instance = 0); // shows a state machine to the tools
void add(const std::string& name, const Animator& animator, uint64_t instance = 0);   // shows an animator to the tools
void remove(const AnimPlayer& player);        // takes the player (and its motion check) off the tools
void remove(const Animator& animator);        // takes the animator off the tools
void remove(const fsm::StateMachine& machine); // takes the state machine off the tools
const std::vector<Player>& players();         // the players the tools list
const std::vector<Machine>& machines();       // the state machines the tools list
const std::vector<AnimatorEntry>& animators(); // the animators the tools list
// Bumped by every add and remove: a tool holding a pointer it got from the
// lists checks this before using it again.
uint64_t generation();

// The project's clip edits: laid over the clips of every player added with
// its set and rig, now and as more are added (AnimPlayer::refreshClipLengths
// too). ScriptModule sets them from the scripts folder when it starts; the
// editor's clip viewer as they change. Null takes them off.
void setAnimEdits(std::shared_ptr<const AnimEdits> edits);
const std::shared_ptr<const AnimEdits>& animEdits(); // the clip edits now (null: none)
// Bumped by setAnimEdits: ModelModule lays them over its own sets when it changes.
uint64_t animEditsGeneration();

// The project's cloth edits (khy/ClothEdits.h, editor_cloth.json):
// RigidWorld::addCloth lays them over every cloth with an edited name as it
// is added. ScriptModule sets them from the scripts folder when it starts
// (loadClothEdits for a game without scripts); the editor's Cloth panel as
// they change. Null takes them off (cloth already added keeps its tune).
void setClothEdits(std::shared_ptr<const ClothEdits> edits);
const std::shared_ptr<const ClothEdits>& clothEdits(); // the cloth edits now (null: none)
// Reads `file` (a missing one is no edits) and sets what it holds. false
// (and `error`) when it can't be read: the edits are left as they were.
[[nodiscard]] bool loadClothEdits(const std::string& file, std::string* error = nullptr);
// The same for hair (khy/HairEdits.h, editor_hair.json): RigidWorld::addHair lays them over every hair with an edited name.
void setHairEdits(std::shared_ptr<const HairEdits> edits);
const std::shared_ptr<const HairEdits>& hairEdits(); // the hair edits now (null: none)
// Reads `file` as loadClothEdits does, for hair: a missing one is no edits; false (and `error`) when it can't be read.
[[nodiscard]] bool loadHairEdits(const std::string& file, std::string* error = nullptr);

// A clip's motion-warp track as the game baked it (the vault, a mantle; khy/MotionWarp.h), so the editor's clip
// viewer can show its path, windows and contacts and move them (task 46b; the moves are AnimEdits warpWindows and
// warpContacts, which the game lays back over with editedWarp()). One per clip: the same clip again replaces it.
void addWarp(std::shared_ptr<const WarpTrack> baked);
// The baked track of `clip` (the set's clip name), or null.
std::shared_ptr<const WarpTrack> warp(const std::string& clip);

// Removes what it added when it goes.
class Scope {
public:
    Scope() = default;
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { clear(); }
    // Lets tools see a player, machine or animator by name.
    void watch(const std::string& name, AnimPlayer& player, uint64_t instance = 0, AnimationSet* clips = nullptr, const ModelData* rig = nullptr);
    // Lets tools see a state machine by name.
    void watch(const std::string& name, fsm::StateMachine& machine, uint64_t instance = 0);
    // Lets tools see an animator by name.
    void watch(const std::string& name, const Animator& animator, uint64_t instance = 0);
    // Lets tools see a physics world (its cloths) by name: the editor's Cloth panel.
    void watch(const std::string& name, RigidWorld& world);
    // Lets tools (the editor's Crowd panel) see an AI world or a crowd by name.
    void watch(const std::string& name, const ai::AiWorld& world);
    void watch(const std::string& name, const ai::Crowd& crowd); // a navmesh crowd, for the Crowd panel
    // Forgets everything watched here.
    void clear();

private:
    std::vector<const RigidWorld*> m_worlds;
    std::vector<const ai::AiWorld*> m_aiWorlds;
    std::vector<const ai::Crowd*> m_crowds;
    std::vector<const AnimPlayer*> m_players;
    std::vector<const fsm::StateMachine*> m_machines;
    std::vector<const Animator*> m_animators;
};

} // namespace watch
} // namespace khy
