#pragma once
// Things the player can use in the world, and which one they would use now
// (task 208, docs/INTERACTION.md). One list for every game: a lantern to pick
// up, a brazier to light, a chair to sit on or carry, a car to drive, a
// script's start button. Walking up to one picks it (the focus): the game
// outlines it in white and shows "E Pick up the lantern" low in the middle
// of the screen; a thing with several actions shows them as a short list the
// wheel or the d-pad moves through. Pressing the action's button raises an
// event the thing's owner answers (khy::InteractionModule calls it back).
//
// How the focus is picked, after khy_demo's own pickup (games/showcase
// Items.cpp itemInReach, the first one of these): in reach of the feet,
// sideways to the thing's box (not its middle, so a long car counts from
// its side), not far above or below, and in front rather than behind; of
// those, the nearest, with being faced worth up to `facingWeight` metres.
// The same rule as the "interaction cone" many third-person games use;
// written from that description, no code was copied.
//
// Pure logic, no engine (tests/test_interactables.cpp).

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

// One thing a player can do to an object: its id, label and keys.
struct InteractAction {
    std::string id;                  // what the owner is told ("pickup", "sit", "light")
    std::string label;               // what the prompt says ("Pick up", "Light the brazier")
    std::string input = "interact";  // the input action that does it (E / Y; "pickup" is F / X in khy_demo)
    bool enabled = true;             // greyed out in the list, and nothing happens
};

// Something to use in the world: its place, size, owner and actions.
struct Interactable {
    int id = 0;
    std::string owner;   // who placed it (a script's file, "showcase", "button")
    std::string name;    // what it is ("lantern"): the prompt says "<label> the <name>" when the label is one word
    // The box the outline follows and reach is measured to: `world` places
    // the box's own space (a model's transform, or a translation), the box
    // is `center` +- `half` in that space.
    glm::mat4 world{ 1.0f };
    glm::vec3 center{ 0.0f };
    glm::vec3 half{ 0.25f };
    float reach = 1.8f;  // m sideways from the feet to the box
    float above = 1.6f;  // how far the box may be above the feet (its bottom) ...
    float below = 1.4f;  // ... or below them (its top), in m
    std::vector<InteractAction> actions;
    std::vector<std::string> tags; // from interactions.json (158-6) when it came from a model
    bool enabled = true;
    bool outline = true;           // draw the white outline when it has the focus
    float condition = -1.0f;       // 0..1 how good a shape it is in (the callout shows "26%"); below 0 = not shown
    std::string detail;            // a short extra the callout shows after the name ("x30", "12 kg")
    int priority = 0;              // a higher one wins over any nearer lower one (a script's button over a crate)
    bool inReach = false;          // the owner already found it in reach (a game's own test): no reach or facing rule here
    // The owner's answer to a press: (this thing, the action's id).
    std::function<void(const Interactable&, const InteractAction&)> onAction;
    uint64_t user = 0;             // the owner's own handle (a Lua reference, an index)

    // The middle of it in the world.
    glm::vec3 worldCenter() const { return glm::vec3(world * glm::vec4(center, 1.0f)); }
    // How many of its actions are on.
    int enabledActions() const;
};

// What the actions are for an asset's tags (interactions.json, khy/Interactions.h):
// sittable -> Sit, pickup / inventory -> Pick up, openable -> Open,
// climbable -> Climb, lightable -> Light, usable / interactable -> Use,
// readable -> Read, drivable -> Drive, talkable -> Talk, garbage -> Pick up.
// In that order, each once; a tag with no verb adds nothing.
std::vector<InteractAction> actionsForTags(const std::vector<std::string>& tags);

// "Pick up" + "lantern" -> "Pick up the lantern"; a label of more than the
// verb ("Light the brazier") or no name stays as it is.
std::string actionText(const InteractAction& action, const std::string& name);

// Chooses which thing the player would use now.
class Interactables {
// The player: where they are and which way they face.
public:
    struct Player {
        glm::vec3 feet{ 0.0f };
        glm::vec3 facing{ 0.0f, 0.0f, -1.0f }; // flat; zero = no preference
        glm::vec3 look{ 0.0f };                 // where the camera looks (flat); zero = none (Tuning::lookWeight)
    };
    // How the choice is weighed: distance, facing and more.
    struct Tuning {
        float facingWeight = 0.6f;  // m of distance being faced is worth
        float minFacing = -0.2f;    // dot(facing, to thing) below this is behind you: skipped (when further than `close`)
        float close = 0.45f;        // m: this near, any direction counts
        float keep = 0.25f;         // m: the thing in focus keeps it until another is this much better (no flicker between two)
        // m of distance the camera looking straight at a thing is worth (0: the look doesn't count). Chaos Buddies 3: the item
        // you look at wins over the nearest one (Kees 2026-12-10, G582).
        float lookWeight = 0.0f;
    };

    // Kept things (a script's, a game's fixed ones). Returns the id (never 0).
    int add(Interactable thing);
    bool remove(int id); // false: no kept thing with that id (one in focus loses it)
    std::vector<uint64_t> releaseAll(const std::string& owner); // their `user` handles, to let go
    void clear();                                                      // every kept thing and offer, and the focus
    Interactable* find(int id);                                        // a kept thing or an offer; nullptr for none (or 0)
    const Interactable* find(int id) const;                            // the same, read-only
    const std::vector<Interactable>& all() const { return m_things; } // the kept things
    size_t count(const std::string& owner) const;                      // kept things of that owner

    // Offers: things a game finds itself each frame (khy_demo's items on the
    // ground, which move). An offer with the same owner and key replaces the
    // last one; offers older than one frame go (age()).
    int offer(const std::string& key, Interactable thing);
    void age(); // once a frame, after the focus: offers made before this frame's are dropped
    const std::vector<Interactable>& offers() const { return m_offers; } // this frame's offers

    // The thing in focus for `player` (0 = none), and the action chosen in
    // its list. Call once a frame.
    int updateFocus(const Player& player);
    int focus() const { return m_focus; }         // the id in focus (0: none)
    const Interactable* focused() const;          // the thing in focus, or nullptr
    int selected() const { return m_selected; }   // index of the chosen action in its list
    const InteractAction* chosen() const;         // that action, or nullptr when there is none or it is disabled
    // Move the choice through the enabled actions, wrapping (+1 next, -1 back).
    void scroll(int step);
    void setTuning(const Tuning& t) { m_tuning = t; } // how the focus is chosen from now on
    const Tuning& tuning() const { return m_tuning; }        // the tuning in use

    // How good a thing is for the player: lower is better; < 0 out of reach.
    // The distance is sideways to the box (0 inside it).
    float score(const Interactable& thing, const Player& player) const;

private:
    Interactable* findAny(int id);             // kept things first, then offers; nullptr for none (or 0)
    const Interactable* findAny(int id) const; // the same, read-only
    std::vector<Interactable> m_things;
    std::vector<Interactable> m_offers;
    std::vector<int> m_offerFresh; // 1: offered this frame
    std::vector<std::string> m_offerKeys;
    int m_next = 1;
    int m_focus = 0;
    int m_selected = 0;
    Tuning m_tuning;
};

// The outline: the box's eight corners through `viewProj` (engineProjection
// times the view, Vulkan's flipped Y) onto a `viewport` of pixels, and the
// convex hull round them, in order. Empty when a corner is behind the
// camera (the thing is around the camera: no outline then).
std::vector<glm::vec2> outlineHull(const glm::mat4& viewProj, const glm::vec2& viewport, const glm::mat4& world, const glm::vec3& center,
                                   const glm::vec3& half, float pad = 0.0f);

} // namespace khy
