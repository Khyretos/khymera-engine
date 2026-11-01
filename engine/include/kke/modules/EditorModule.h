#pragma once

#include "kke/EditorEdits.h"
#include "kke/EditorUi.h"
#include "kke/Module.h"
#include "kke/Mood.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// The live editor (ED2 to ED4, docs/EDITOR.md): opening a project is
// playing it, and the editor opens on top of the running game. F2 (or
// KKE_EDITOR=1) shows a menu bar (undo, redo, save; play, pause and step;
// panels; saved layouts) and two dockable panels: an outliner of what the
// game is made of right now (the camera and the look, lights, models,
// physics bodies, light probes and portals, the modules) and an inspector
// of the one picked there. Every control has an icon and a tooltip
// (kke/EditorUi.h). The inspector edits live, with undo: models scripts
// placed (kept by Save in the scripts folder's editor_placed.json and used
// again on the next run), lights, the camera's field of view and the
// exposure (those three live only for now). Lua's editor.* does the same
// from the console. Every game has it in developer builds (Application adds
// it); shipping builds drop it with the other developer panels
// (kke/DevTools.h).
class EditorModule : public Module {
public:
    const char* name() const override { return "Editor"; }
    std::vector<ModuleDependency> dependencies() const override;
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
    // The inspector's rows for an item, each with what it means.
    struct Field {
        std::string name, value;
        const char* tip = "";
    };
    std::vector<Field> inspect(const Item& item) const;

    // Named panel layouts, kept in the user's settings folder
    // (KreativeKompas/editor-layouts/NAME.ini). Save takes the layout now
    // on screen; load applies at the start of the next frame.
    // Undo and redo of the inspector's edits; save writes what can be saved
    // (the placements of models scripts put down: editor_placed.json).
    UndoStack& undoStack() { return m_undo; }
    bool undo() { return m_undo.undo(); }
    bool redo() { return m_undo.redo(); }
    bool save(std::string* message = nullptr);
    // Moves (tints, hides) a model a script placed, as the inspector does: live,
    // one undo step, kept by save(). Returns its key ("" when no script placed it).
    std::string placeModel(uint32_t instance, const PlacedOverride& after);

    static std::vector<std::string> layouts();
    bool saveLayout(const std::string& name) const;
    bool loadLayout(const std::string& name);

private:
    static ui::Icon iconOf(const Item& item);
    void menuBar();
    void outlinerPanel(const std::vector<Item>& items);
    void inspectorPanel();
    void defaultLayout(unsigned dockId);
    bool editFields(const Item& item); // the editable inspector: false when the item has no editors (yet)
    bool editModel(uint32_t instance);
    bool editLight(uint32_t slot);
    void shortcuts();
    void bindLua();
    void applyPlacement(const std::string& key, const PlacedOverride& p);
    void applyLight(const std::string& key, const LightOverride& o);

    Application* m_app = nullptr;
    bool m_open = false;
    bool m_showOutliner = true, m_showInspector = true;
    bool m_layoutChecked = false, m_resetLayout = false, m_menuHooked = false, m_luaBound = false;
    char m_layoutName[48] = {};
    int m_openFrames = 0;
    UndoStack m_undo;
    PlacedOverride m_placedBefore;   // a model's placement when the field being dragged was grabbed
    glm::vec4 m_valueBefore{0.0f};   // the same for a light's or the camera's value
    Mood m_moodBefore;               // and for the mood
    LightOverride m_lightBefore;     // and for a light a script placed
    bool m_moodEdited = false;       // the mood changed since the last save
    std::string m_status;            // the last save's result, shown in the menu bar
    float m_statusUntil = 0.0f;
    Item m_selected;
    bool m_hasSelection = false;
    char m_filter[64] = {};
};

} // namespace kke
