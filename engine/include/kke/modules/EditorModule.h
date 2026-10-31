#pragma once

#include "kke/Module.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// The live editor (ED2, docs/plans/backends-and-editor.md "The editor"):
// opening a project is playing it, and the editor opens on top of the
// running game. F2 (or KKE_EDITOR=1) shows two panels: an outliner of what
// the game is made of right now (the camera and the look, lights, models,
// physics bodies, light probes and portals, the modules and their frame
// cost) and an inspector of the one picked there. Read-only in this step:
// writing edits back to the scene and data files is ED3. Every game has it
// in developer builds (Application adds it); shipping builds drop it with
// the other developer panels (kke/DevTools.h).
class EditorModule : public Module {
public:
    const char* name() const override { return "Editor"; }
    void init(Application& app) override;
    void onEvent(const SDL_Event& event) override;
    void renderUi() override;

    bool open() const { return m_open; }
    void setOpen(bool open);

    // The outliner's rows (also what tests and a text dump read).
    struct Item {
        enum class Kind : uint8_t { Camera, Look, Light, Model, Body, Probes, Portal, Module } kind = Kind::Camera;
        uint32_t id = 0;   // a light's slot, an instance's or body's id, a portal's index, a module's index
        std::string label; // what the row says
    };
    std::vector<Item> outline() const;
    // The inspector's lines for an item: "name: value".
    std::vector<std::string> inspect(const Item& item) const;

private:
    Application* m_app = nullptr;
    bool m_open = false;
    Item m_selected;
    bool m_hasSelection = false;
    char m_filter[64] = {};
};

} // namespace kke
