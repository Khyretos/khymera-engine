#pragma once

#include "khy/HudLayout.h"

#include <RmlUi/Core/ObserverPtr.h>

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Rml {
class Context;
class Element;
class ElementDocument;
} // namespace Rml

namespace khy {

// The player's HUD layout on the game's pages (khy/HudLayout.h, docs/HUD_LAYOUT.md): every element a page marks with
// data-hud="name" is moved, scaled (a transform, so the page's own layout is untouched) and hidden as the layout says.
// While editing, a page of its own over the frozen game outlines each one: drag to move, the wheel or Smaller and Bigger
// to size, Hide, Reset and Done; on an upright phone the game's own view is shaded and the HUD is kept off it.
// Owned by UiModule.
class HudOverlay {
public:
    HudOverlay(Rml::Context* context, HudLayout& layout);
    ~HudOverlay();
    HudOverlay(const HudOverlay&) = delete;
    HudOverlay& operator=(const HudOverlay&) = delete;

    // Before the context's Update(): `screen` is the context's size in pixels, `viewBand` the game's own view on an
    // upright screen (fractions of the height). Applies the layout; draws the editor while `editing`.
    void update(const glm::vec2& screen, bool editing, const glm::vec2& viewBand);
    // The marked elements on the open pages: (data-hud, its label), as last found.
    const std::vector<std::pair<std::string, std::string>>& elements() const { return m_list; }
    // True once after Done was pressed.
    bool takeDone();
    // A bar button or key: "smaller", "bigger", "hide", "reset", "done", "next".
    void command(const std::string& what);

private:
    class Listener;
    struct Marked {
        Rml::ObserverPtr<Rml::Element> element;
        std::string id, label;
        glm::vec2 offsetPx{ 0.0f };
        float scale = 1.0f;
        bool hidden = false, ghost = false, styled = false;
    };
    void scan();
    void apply(Marked& m, const HudPlacement& p, float shortSide, bool editing);
    void drawEditor(const glm::vec2& screen, const glm::vec2& viewBand);
    void pointer(const std::string& type, const glm::vec2& at, float wheel, Rml::Element* target);
    bool boxOf(const Marked& m, glm::vec2& lo, glm::vec2& hi) const; // as the page lays it out
    std::vector<HudLayout::Box> placedBoxes(int except) const;    // every shown part's box as placed, but `except`
    void settle(int index);                                         // after a drag: on screen, off the view when upright

    Rml::Context* m_context = nullptr;
    HudLayout& m_layout;
    Rml::ElementDocument* m_doc = nullptr;
    Rml::Element *m_boxes = nullptr, *m_view = nullptr, *m_bar = nullptr, *m_info = nullptr, *m_hide = nullptr;
    std::unique_ptr<Listener> m_listener;
    std::vector<Marked> m_marked;
    std::vector<std::pair<std::string, std::string>> m_list;
    std::vector<Rml::Element*> m_boxElements; // one per m_marked while editing
    int m_docCount = -1, m_scanIn = 0;
    bool m_editing = false, m_done = false, m_dragging = false, m_boxesBuilt = false;
    int m_selected = -1;
    glm::vec2 m_dragAt{ 0.0f }, m_screen{ 0.0f }, m_band{ 0.25f, 0.75f };
    HudShape m_shape = HudShape::Landscape;
    std::string m_infoShown, m_hideShown;
};

} // namespace khy
