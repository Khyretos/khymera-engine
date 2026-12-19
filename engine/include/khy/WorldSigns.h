#pragma once
// Credit: original (no outside source): signs that hang at a point, face the camera and fade with distance, drawn with the UI; no
// outside technique.
// Signs in the world (task 220): a title and a line of text that hang at a point in the scene, face the camera and
// fade out with distance, so a player can read what a thing is ("Brick: 1900 kg/m3. Crumbles brick by brick.").
// Drawn with the players' UI (RmlUi, UiModule) in every build, in the style of the world buttons' prompt.
//
//   khy::WorldSigns signs;
//   uint32_t id = signs.add({ glm::vec3(0, 2.6f, -6), "Brick", "1900 kg/m3. Crumbles brick by brick." });
//   signs.setText(id, "Broken!");
//   signs.show(*app.getModule<khy::UiModule>(), app.camera());   // every frame, in update()
//
// In Lua: sign.add{pos, title, text, reach} -> id, sign.text(id, title, text), sign.move(id, pos), sign.remove(id),
// sign.count(). A script's signs go when it is reloaded.
#include "khy/ui/Element.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

struct Camera;
class UiModule;

// The signs of a scene: add them, change them, and draw them every frame.
class WorldSigns {
public:
    // One sign: where it hangs, what it says, and how far away it can be read.
    struct Sign {
        glm::vec3 position{ 0.0f };
        std::string title;   ///< big, on the first line: "Steel"
        std::string text;    ///< smaller, under it, wrapped: "7850 kg/m3. Bends and dents."
        float reach = 18.0f; ///< metres: fully readable to 70% of this, gone past it
        std::string icon{};   ///< a glyph (UTF-8) before the title, in iconFont: "" none (CB G588: a base's sign = icon + name)
        std::string iconFont{}; ///< the glyph's font family ("" = the title's own font)
        /// "" a box; "bare" no box, a big shadowed glyph/title (CB G591: a skull over an enemy); "bubble" a speech
        /// bubble with a pointer down to whoever speaks (CB G558, G571)
        std::string style{}; // (the {} of these three: aggregate inits that stop at reach stay warning-free)
        /// true: stays full over the player's own body on the screen (KD's tool board, read while you stand at it in a
        /// small room where your body fills the screen); false: fades to 0.15 there (bodyAlpha), so it never hides you
        bool overBody{};
    };
    // A sign placed on the screen this frame.
    struct Placed {
        uint32_t id = 0;
        glm::vec2 anchor{ 0.0f }; ///< screen point (window points) the sign's bottom middle sits on
        float distance = 0.0f;    ///< metres from the camera
        float alpha = 1.0f;       ///< 0..1: fades with distance
        float scale = 1.0f;       ///< size: 1 up to 5 m, smaller further away (never below 0.6)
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
    /// The sign with this id to change in place (sign.set), or null.
    Sign* edit(uint32_t id);
    /// How many signs there are.
    size_t count() const { return m_signs.size(); }
    /// A band at the top of the screen (a share of its height, 0..0.5) no sign shows in: a sign reaching into it fades
    /// out, so a game's top HUD (scores, badges) stays readable (CB on the PC 7 Dec: "Red base" over the base badges).
    /// 0 (the default): signs go anywhere.
    void setClearTop(float share) { m_clearTop = share < 0.0f ? 0.0f : (share > 0.5f ? 0.5f : share); }
    // The share of the screen's top kept clear of signs (setClearTop).
    float clearTop() const { return m_clearTop; }
    /// A menu covers the game (the pause menu, settings: GameShellModule::coversGame): no sign is placed, so none
    /// draws over the menu (KD phone n111: the foreman's name tag over the Pause menu). Signs come back when it closes.
    void setCovered(bool covered) { m_covered = covered; }
    /// Whether a menu covers the game (setCovered): no sign is placed then.
    bool covered() const { return m_covered; }
    /// Bands at the left and right edges of the screen (shares of its width, 0..0.4 each) signs keep out of: a sign by
    /// an edge is pushed in past the band, whole, so a HUD column there stays readable (KD on the phone n109: the
    /// foreman's name tag lay over the tool slots down the left edge). 0 (the default): only the edge itself.
    void setClearSides(float left, float right) { m_clearLeft = clampSide(left); m_clearRight = clampSide(right); }
    /// The left side band now (a share of the screen's width).
    float clearLeft() const { return m_clearLeft; }
    /// The right side band now (a share of the screen's width).
    float clearRight() const { return m_clearRight; }
    /// Where a sign's middle may go across `room` window points: `x` kept so its `half` width plus `margin` stays
    /// inside, past the side bands (`left`, `right` shares of `room`); only on the screen when it doesn't fit between
    /// them; `x` as it is when it is wider than the screen.
    static float placeAcross(float x, float half, float margin, float room, float left, float right) {
        if (half <= 0.0f) return x;
        float lo = left * room + half + margin, hi = room - right * room - half - margin;
        if (lo > hi) {
            lo = half + margin;
            hi = room - half - margin;
        }
        if (lo > hi) return x;
        return x < lo ? lo : (x > hi ? hi : x);
    }
    /// How much of a sign shows against that band: 1 when its top (bottom `y` less `height`, window points) is under
    /// the band's edge `band`, 0 once its bottom is in the band, between as it slides in.
    static float bandAlpha(float y, float height, float band) {
        if (band <= 0.0f || height <= 0.0f || y - height >= band) return 1.0f;
        const float a = (y - band) / height;
        return a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
    }

    /// A body the signs keep off (CB n109: "Build pad" drawn over the player in the low view): standing at `feet`,
    /// `height` tall and `radius` round, seen from the camera; a sign over it fades by how much of it covers the body,
    /// down to 15%. height <= 0: none. Set it every frame the body moves.
    void setClearBody(const glm::vec3& feet, float height, float radius) {
        m_bodyFeet = feet;
        m_bodyHeight = height;
        m_bodyRadius = radius;
    }
    /// True while a body is set (setClearBody with a height above 0).
    bool hasClearBody() const { return m_bodyHeight > 0.0f; }
    /// How much of a sign shows over that body: a sign's screen box (min, max) against the body's, 1 apart, 0.15
    /// when the body's box covers all of the sign, between by the covered share of the sign.
    static float bodyAlpha(const glm::vec2& signMin, const glm::vec2& signMax, const glm::vec2& bodyMin, const glm::vec2& bodyMax) {
        const glm::vec2 lo = glm::max(signMin, bodyMin), hi = glm::min(signMax, bodyMax);
        const glm::vec2 size = signMax - signMin;
        if (hi.x <= lo.x || hi.y <= lo.y || size.x <= 0.0f || size.y <= 0.0f) return 1.0f;
        const float covered = (hi.x - lo.x) * (hi.y - lo.y) / (size.x * size.y);
        return 1.0f - 0.85f * (covered > 1.0f ? 1.0f : covered);
    }

    /// Where each readable sign lands on a `viewport` (window points) seen from `camera`, nearest last (so it draws on
    /// top). Signs behind the camera, off the screen or out of reach are left out.
    std::vector<Placed> layout(const Camera& camera, const glm::vec2& viewport) const;
    /// A placed sign and the set it belongs to.
    struct Owned {
        const WorldSigns* owner = nullptr;
        Placed placed;
    };
    /// G904: the signs of several sets (a demo's, its scripts', ...) laid out together, each seen from its own camera,
    /// in one depth order: farthest first, nearest last, at most kMaxShown (the nearest). Sets drawn on pages of their
    /// own could not mix: a far row's signs from one set lay over the near big signs of another.
    static std::vector<Owned> layoutTogether(const std::vector<std::pair<const WorldSigns*, const Camera*>>& sets, const glm::vec2& viewport);
    /// Places the signs on the players' UI for this frame. Every set shown shares one page (under the menus), so all
    /// signs in the scene are in one depth order, nearest on top (G904). Call it every frame after the camera moved;
    /// with no signs this set leaves the page (hidden when no set is left). At most kMaxShown signs show at once, the
    /// nearest of all sets.
    void show(UiModule& ui, const Camera& camera);
    /// Takes this set's signs off the page (a scene without signs, a cutscene). show() brings them back.
    void hide();
    /// Leaves the page for good: call it in the owning module's shutdown(), while the UI still runs (list UiModule
    /// in its dependencies so it shuts down first); the last set to leave closes the shared page. The signs stay;
    /// show() makes a new page.
    void closePage();
    static constexpr int kMaxShown = 24;
    WorldSigns();
    ~WorldSigns();
    WorldSigns(const WorldSigns&) = delete; // it is listed on the shared page
    WorldSigns& operator=(const WorldSigns&) = delete;

private:
    float m_clearTop = 0.0f;
    bool m_covered = false;
    float m_clearLeft = 0.0f, m_clearRight = 0.0f;
    /// A side band's share kept to 0..0.4.
    /// A side band's share kept to 0..0.4.
    static float clampSide(float share) { return share < 0.0f ? 0.0f : (share > 0.4f ? 0.4f : share); }
    glm::vec3 m_bodyFeet{ 0.0f };
    float m_bodyHeight = 0.0f, m_bodyRadius = 0.0f;
    struct Entry {
        uint32_t id;
        Sign sign;
    };
    std::vector<Entry> m_signs;
    uint32_t m_next = 1;
    bool m_onPage = false;         // shown on the shared page (show() called, no hide() since)
    std::unique_ptr<Camera> m_seen; // the camera of the last show(): the shared page lays every set out from its own
    // Draws every set on the shared page (G904), from each one's last camera.
    static void drawPage(UiModule& ui);
};

} // namespace khy
