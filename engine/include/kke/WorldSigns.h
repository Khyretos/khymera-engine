#pragma once
// Signs in the world (task 220): a title and a line of text that hang at a point in the scene, face the camera and
// fade out with distance, so a player can read what a thing is ("Brick: 1900 kg/m3. Crumbles brick by brick.").
// Drawn over the picture with the tool UI's draw list, in the style of the world buttons' prompt.
//
//   kke::WorldSigns signs;
//   uint32_t id = signs.add({ glm::vec3(0, 2.6f, -6), "Brick", "1900 kg/m3. Crumbles brick by brick." });
//   signs.setText(id, "Broken!");
//   signs.draw(app.camera());                    // in renderUi()
//
// In Lua: sign.add{pos, title, text, reach} -> id, sign.text(id, title, text), sign.move(id, pos), sign.remove(id),
// sign.count(). A script's signs go when it is reloaded.
#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

struct Camera;

// The signs of a scene: add them, change them, and draw them every frame.
class WorldSigns {
public:
    // One sign: where it hangs, what it says, and how far away it can be read.
    struct Sign {
        glm::vec3 position{ 0.0f };
        std::string title;   ///< big, on the first line: "Steel"
        std::string text;    ///< smaller, under it, wrapped: "7850 kg/m3. Bends and dents."
        float reach = 18.0f; ///< metres: fully readable to 70% of this, gone past it
    };
    // A sign placed on the screen this frame.
    struct Placed {
        uint32_t id = 0;
        glm::vec2 anchor{ 0.0f }; ///< screen point (window points) the sign's bottom middle sits on
        float distance = 0.0f;    ///< metres from the camera
        float alpha = 1.0f;       ///< 0..1: fades with distance
        float scale = 1.0f;       ///< text size: 1 at 4 m, smaller further away (never below 0.7)
    };

    /// Adds a sign; returns its id (never 0).
    uint32_t add(Sign sign);
    /// Changes what a sign says. False for an unknown id.
    bool setText(uint32_t id, std::string title, std::string text);
    /// Moves a sign. False for an unknown id.
    bool move(uint32_t id, const glm::vec3& position);
    /// Removes a sign. False for an unknown id.
    bool remove(uint32_t id);
    /// Removes every sign.
    void clear() { m_signs.clear(); }
    /// The sign with this id, or null.
    const Sign* find(uint32_t id) const;
    /// How many signs there are.
    size_t count() const { return m_signs.size(); }

    /// Where each readable sign lands on a `viewport` (window points) seen from `camera`, nearest last (so it draws on
    /// top). Signs behind the camera, off the screen or out of reach are left out.
    std::vector<Placed> layout(const Camera& camera, const glm::vec2& viewport) const;
    /// Draws the signs over the picture (the tool UI's background layer, under every panel). Call it in renderUi().
    void draw(const Camera& camera) const;

private:
    struct Entry {
        uint32_t id;
        Sign sign;
    };
    std::vector<Entry> m_signs;
    uint32_t m_next = 1;
};

} // namespace kke
