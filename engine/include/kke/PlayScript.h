#pragma once

#include "kke/LuaApi.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

class ScriptVM;

// The play blocks in Lua (docs/PLAY_TO_MAKE.md, "One set of building
// blocks"): the functions and events the Simple palette, the node graph
// and plain Lua scripts all use. The game provides the world
// (IPlayWorld: the sandbox's placed things, ragdolls, sounds); this file
// binds it as `play.*` and documents every binding, which is where the
// node graph's library comes from (kke/NodeGraph.h).
//
//   play.spawn(block, pos [, yaw]) -> thing   play.remove(thing)
//   play.ragdoll(thing [, push])              play.standUp(thing)
//   play.swing(thing)                         play.sound(name [, pos])
//   play.say(text)                            play.addScore(n) -> score
//   play.score() -> n                         play.position(thing) -> Vec
//   play.setScore(n)                          play.push(thing, push) -> bool
//   play.moveTo(thing, pos) -> bool
//   play.open(door) / play.close(door) -> bool  play.isOpen(door) -> bool
//   play.blockOf(thing) -> block              play.isDown(thing) -> bool
//   play.stagger(thing [, push])              play.lookAt(thing [, at]) / play.lookAway(thing)
//   play.facing(thing) -> Vec                 play.all(block) -> { thing, ... }
//   play.blocks() -> { {id=, label=, kind=}, ... }
//
// Events (hook.Add(name, id, function(e) ... end), one table each):
//   "Hit"      { target, by, point, push, block }  the bat (or play.swing) hit someone
//   "Clicked"  { thing, point, block }             someone tapped a thing
//   "Placed"   { thing, point, block }             a thing was put in the world
//   "FellOver" { thing, block }                    a person fell over (bat, graph, anything)
//   "StoodUp"  { thing, block }
//   "Touched"  { thing, other, with, point, block } something bumped into or
//                                              landed on a thing (`with` is "you" for
//                                              the player walking about)
//
// Things a script spawns belong to it: they go when it is unloaded or
// reloaded (like everything else a script makes), so a graph edited
// while playing doesn't pile up copies.
class IPlayWorld {
public:
    virtual ~IPlayWorld() = default;

    struct BlockInfo { std::string id, label, kind; }; // kind: "character", "prop", "tool"
    // Every block a script may spawn (play.blocks()).
    virtual std::vector<BlockInfo> blocks() const = 0;
    // 0 when the block is unknown or its assets aren't on disk.
    virtual uint32_t spawn(const std::string& block, const glm::vec3& position, float yawDegrees, const std::string& owner) = 0;
    // Takes a thing out of the world; false when there is no such thing.
    virtual bool remove(uint32_t thing) = 0;
    // Whether the thing is still in the world.
    virtual bool exists(uint32_t thing) const = 0;
    virtual bool ragdoll(uint32_t thing, const glm::vec3& push) = 0; // people only
    // Gets a fallen person back on their feet; false when it can't.
    virtual bool standUp(uint32_t thing) = 0;
    // Whether a person is down (fallen over).
    virtual bool isDown(uint32_t thing) const = 0;
    virtual bool swingAt(uint32_t thing) = 0;                        // the bat swings through them
    // A shove a person tries to stay up through (kke::ActiveRagdoll,
    // docs/PROCEDURAL_ANIMATION.md); a big one still knocks them over.
    // Worlds without joint motors just knock them over.
    virtual bool stagger(uint32_t thing, const glm::vec3& push) { return ragdoll(thing, push); }
    // A person keeps turning their head (and a little of the spine) toward
    // `atThing` if not 0, else the place `at` if finite, else you (the
    // camera); lookAway ends it.
    virtual bool lookAt(uint32_t /*thing*/, uint32_t /*atThing*/, const glm::vec3& /*at*/) { return false; }
    // Ends lookAt(); false when the thing wasn't looking.
    virtual bool lookAway(uint32_t /*thing*/) { return false; }
    // Plays a sound from playSoundNames() at a place.
    virtual void sound(const std::string& name, const glm::vec3& position) = 0;
    // Gives the player `text` (the game decides how it shows).
    virtual void say(const std::string& text) = 0;
    virtual double addScore(double points) = 0; // returns the new score
    // The score now.
    virtual double score() const = 0;
    // Sets the score (by default through addScore).
    virtual void setScore(double points) { addScore(points - score()); }
    // A shove for anything (metres per second): props that move slide and
    // tumble, people stagger. False when it can't be moved.
    virtual bool push(uint32_t thing, const glm::vec3& push) { return stagger(thing, push); }
    // Straight to a place (its bottom middle). False when it can't be moved.
    virtual bool moveTo(uint32_t /*thing*/, const glm::vec3& /*position*/) { return false; }
    // Doors (the "door" block): swing open or shut. False for anything else.
    virtual bool setOpen(uint32_t /*thing*/, bool /*open*/) { return false; }
    // Whether a door is open; false for anything else.
    virtual bool isOpen(uint32_t /*thing*/) const { return false; }
    // Where the thing is in the world.
    virtual glm::vec3 position(uint32_t thing) const = 0;
    // The way it faces, flat, one metre long (+z turned by its yaw).
    virtual glm::vec3 facing(uint32_t /*thing*/) const { return glm::vec3(0.0f, 0.0f, 1.0f); }
    // Every thing of `block` in the world now, oldest first.
    virtual std::vector<uint32_t> all(const std::string& /*block*/) const { return {}; }
    // The block a thing was spawned from ("" when unknown).
    virtual std::string blockOf(uint32_t thing) const = 0;
    // Everything spawned by `owner` (a script's source) goes.
    virtual void removeOwnedBy(const std::string& owner) = 0;
};

// Sound names play.sound knows (the audio module's impact materials plus
// "bonk"), in the order the node editor lists them.
const std::vector<std::string>& playSoundNames();

// The play.* functions and events, documented (kke/LuaApi.h). Available
// without a VM so tools and tests can list them.
std::vector<ApiFunction> playApiFunctions();
// The play events ("Hit", "Clicked", ...) with their fields, documented.
std::vector<ApiEvent> playApiEvents();

#if KKE_ENABLE_LUA
// Binds play.* on `vm` over `world` and documents the play events.
// `world` must outlive vm.
// Unloading a script removes what it spawned (IPlayWorld::removeOwnedBy).
void bindPlayBlocks(ScriptVM& vm, IPlayWorld& world);

// The engine side of the events: the game calls these when they happen.
struct PlayHit { uint32_t target = 0; std::string by = "bat"; glm::vec3 point{0.0f}, push{0.0f}; std::string block; };
// Fires "Hit" on the scripts' hooks.
void firePlayHit(ScriptVM& vm, const PlayHit& hit);
// Fires "Clicked": someone tapped `thing` at `point`.
void firePlayClicked(ScriptVM& vm, uint32_t thing, const glm::vec3& point, const std::string& block);
// Fires "Placed": `thing` was put in the world at `point`.
void firePlayPlaced(ScriptVM& vm, uint32_t thing, const glm::vec3& point, const std::string& block);
// Fires "FellOver": a person fell over.
void firePlayFellOver(ScriptVM& vm, uint32_t thing, const std::string& block);
// Fires "StoodUp": a person got back up.
void firePlayStoodUp(ScriptVM& vm, uint32_t thing, const std::string& block);
// `with` is the block of `other`, or "you" when it is the player walking about.
struct PlayTouch { uint32_t thing = 0, other = 0; std::string with; glm::vec3 point{0.0f}; std::string block; };
// Fires "Touched" on the scripts' hooks.
void firePlayTouched(ScriptVM& vm, const PlayTouch& touch);
#endif

} // namespace kke
