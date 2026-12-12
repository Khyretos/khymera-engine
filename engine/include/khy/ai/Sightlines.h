#pragma once
// Sightlines (G597): what the player's own character can see, for a camera that sees more than it does. A camera behind
// the character, with the walls between them faded (see-through), shows foes the character itself cannot see: free
// information. Sightlines hides a watched thing (a foe) while it is out of the character's sight and fades it in when it
// comes into view, the way top-down and third-person games with line-of-sight reveal do it (fog of war by eye rays).
//
// Seen = inside the cone round where the character faces or where the camera looks, and a ray from the character's eyes
// reaches the thing's head, chest or knees (the first that reaches ends the check). Closer than `near` it is always seen
// (you hear and feel it), past `range` too (too far to matter: no rays spent). The rays are a budget for the whole set,
// rays per second, spent on the things checked longest ago, so ten foes cost what three did, only checked less often.
//
// Pure logic: the caller gives the ray (its physics world) and draws the opacity (ModelModule::setSightOpacity).
// ScriptSight puts it in Lua as sight.*; CB's los.lua (G507) was the first version, in Lua.
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy::ai {

// Line-of-sight reveal of watched things for one viewer (the player's character).
class Sightlines {
public:
    // The tunables (sight.setup in Lua; a game's Inspector > Game settings).
    struct Settings {
        bool on = false;              // off: everything shown, no rays (a game switches it on)
        float raysPerSecond = 70.0f;  // the budget over every watched thing (G507: about 70 a second, under 0.05 ms)
        float every = 0.15f;          // s: one thing is checked at most this often
        float margin = 0.6f;          // m: a ray stopped this near the thing counts as reaching it (its own body, what it holds)
        float eye = 1.6f;             // m over the viewer's feet its eyes are
        float range = 60.0f;          // m: past this nothing is hidden
        float coneDegrees = 100.0f;   // each side of where the viewer faces (or the camera looks)
        float near = 2.5f;            // m: this close always shown
        float fade = 0.2f;            // s from shown to hidden and back (0: at once)
        float hiddenOpacity = 0.0f;   // how much of a hidden thing still shows (0: gone, its shadow too)
        float startOut = 0.45f;       // m: rays start this far out of the viewer's eyes (out of its own body)
        std::array<float, 3> heights{ 1.6f, 1.0f, 0.4f }; // m over a thing's feet the rays aim at: head, chest, knees
    };
    // Who sees: the viewer's feet, where its body faces and where the camera looks (either may be zero: not used).
    struct Viewer {
        glm::vec3 feet{ 0.0f };
        glm::vec3 facing{ 0.0f };
        glm::vec3 look{ 0.0f };
    };
    // The first thing a ray from `from` along the unit `dir` meets within `length`: its distance, or `length` or more when
    // nothing is in the way.
    using Ray = std::function<float(const glm::vec3& from, const glm::vec3& dir, float length)>;
    // One watched thing.
    struct Watched {
        glm::vec3 feet{ 0.0f };
        std::vector<uint32_t> instances; // the model copies to fade: its body and what it carries (none: only hidden())
        double seenAt = 0.0;     // the last watch() (things not watched for `kDropAfter` s are dropped)
        double checkedAt = -1e9; // the last check
        bool hidden = false;     // the last check's answer
        float opacity = 1.0f;    // eased towards 1 (shown) or hiddenOpacity
    };
    // A watched thing not watched again for this long is dropped (its copy shown again).
    static constexpr double kDropAfter = 1.0;

    // The tunables.
    const Settings& settings() const { return m_settings; }
    // Sets the tunables (clamped to sane ranges).
    void setSettings(const Settings& s);
    // The viewer this frame. clearViewer(): nobody (split screen, a menu, dead): everything shown.
    void setViewer(const Viewer& v) { m_viewer = v; m_hasViewer = true; }
    // Nobody sees: everything is shown.
    void clearViewer() { m_hasViewer = false; }
    // Whether a viewer is set.
    bool hasViewer() const { return m_hasViewer; }

    // Watches `key` this frame at `feet` (call each frame it should be hidden when out of sight); `instance`: its copy.
    void watch(const std::string& key, const glm::vec3& feet, uint32_t instance, double now) {
        watch(key, feet, &instance, instance ? 1u : 0u, now);
    }
    // The same with every copy that goes with it (G620): its body and what it carries fade together. A copy left out
    // since the last call (put down, thrown) is shown again.
    void watch(const std::string& key, const glm::vec3& feet, const uint32_t* instances, size_t count, double now);
    // Stops watching `key`; its copy goes in the list of changes, shown.
    void forget(const std::string& key);
    // Stops watching every key that starts with `prefix` (a script's keys when it stops).
    void forgetPrefix(const std::string& prefix);
    // Checks what is due within the ray budget and eases every opacity. Fills changes() with the copies whose opacity
    // moved this step (to draw).
    void update(float dt, double now, const Ray& ray);

    // Whether `key` is out of sight now (false when not watched).
    bool hidden(const std::string& key) const;
    // How much of `key` shows now (1 when not watched).
    float opacity(const std::string& key) const;
    // Copies whose opacity changed in the last update (or were forgotten: opacity 1).
    struct Change {
        uint32_t instance = 0;
        float opacity = 1.0f;
    };
    // The copies whose opacity changed in the last update (or were forgotten: opacity 1).
    const std::vector<Change>& changes() const { return m_changes; }
    // Empties the list of changes (after drawing them).
    void clearChanges() { m_changes.clear(); }
    // How many things are watched.
    size_t watched() const { return m_watched.size(); }
    // Whether `key` is watched.
    bool contains(const std::string& key) const { return m_watched.count(key) != 0; }
    // Rays cast since this was made.
    uint64_t rays() const { return m_rays; }
    // Checks (cone and range tests, rays or not) since this was made.
    uint64_t checks() const { return m_checks; }

    // Whether a thing at `target` (its feet) is seen by `v`, using `ray` for the eye rays; `raysUsed` counts them.
    // The check one watched thing gets; public for tests and tools.
    static bool sees(const Settings& s, const Viewer& v, const glm::vec3& target, const Ray& ray, int& raysUsed);
    // Whether `target` is in the cone or the near/range bands decide it without rays: 1 seen, 0 hidden, -1 rays needed.
    static int withoutRays(const Settings& s, const Viewer& v, const glm::vec3& target);

private:
    Settings m_settings;
    Viewer m_viewer;
    bool m_hasViewer = false;
    std::unordered_map<std::string, Watched> m_watched;
    std::vector<Change> m_changes;
    std::vector<std::pair<double, Watched*>> m_due; // scratch: things due, oldest check first
    float m_credit = 0.0f; // rays the budget allows now
    // Puts every copy of `w` back to solid (it is forgotten or dropped).
    void showAll(const Watched& w);
    uint64_t m_rays = 0, m_checks = 0;
};

} // namespace khy::ai
