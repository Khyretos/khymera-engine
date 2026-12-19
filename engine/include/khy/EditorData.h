#pragma once

// The editor's Game data panel (khy/GameData.h, docs/api/lua/data.yaml): any of a game's data/<name>.json files as
// Inspector rows (khy/EditorProps.h), edited in place. Plain logic, no ImGui: the Inspector draws the rows with its
// property grid (undo one step per drag, reset arrows), tests and text dumps read them.
//
// Every value in the file is a row, grouped by where it sits ("tools > claw"; a list item by its "id" or "name"):
// true/false a tick box, a whole number or a number a drag, words a text box, {"x","y","z"} three numbers. A change is
// written to the file at once; the running game's data.load table takes it in (ScriptModule's file watch).
//
// <name>.schema.json beside the file, optional, says more per value, by JSON pointer with * for any list item (or any
// part: "/vehicles/*/model" for every vehicle by name):
//   { "/tools/*/price": { "label": "Price", "tip": "What the shop asks", "min": 0, "max": 500, "unit": "$" },
//     "/tools/*/model": { "kind": "model" },                     -- a text box that takes a model from the asset browser
//     "/look/sky":      { "kind": "colour" },                    -- {"x","y","z"} as a colour swatch
//     "/tools/*/hand":  { "choices": ["left", "right", "both"] } } -- words from a list
// plus "kind": "angle" (degrees) and "default" (the reset arrow puts it back).
//
// An entry {"like": "claw", ...} (GameData::fillLikes) shows the claw's fields too, their tip saying so; a change to
// one writes it into the entry itself.

#include "khy/EditorProps.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class GameData;

namespace editor {

// One data file open in the panel.
class DataEditor {
public:
    // Opens `name` from `store` (which must outlive this); false with `error` when it can't be read (it stays open,
    // with no rows, and refresh() reads it once it can).
    bool open(GameData& store, const std::string& name, std::string* error = nullptr);
    // The file changed on disk since it was read (a text editor, the game's own data.save): read it again. True when it did.
    bool refresh();
    // The name open now ("" none).
    const std::string& name() const { return m_state ? m_state->name : m_empty; }
    // The rows for the Inspector, in the file's order (objects A to Z, lists in order). `under`, a JSON pointer
    // ("/town1"): only the values at it or inside it (the Terrain row's from = "data/land.json#/town1").
    std::vector<Prop> props(const std::string& under = std::string()) const;
    // Called once before the first change to a file is written (the editor keeps the file's version for History).
    std::function<void(const std::filesystem::path& file)> beforeFirstWrite;
    // The last write that failed, and why ("" none); cleared by the next good one.
    std::string lastError() const { return m_state ? m_state->error : std::string(); }

    // A JSON pointer with each list index as * ("/tools/2/price" -> "/tools/*/price"), as schema keys are written.
    static std::string schemaKey(const std::string& pointer);
    // A value's entry in a schema: the key schemaKey gives, else the most exact key whose * stand for any part, so
    // "/vehicles/*/model" covers every named vehicle too; null for none.
    static const nlohmann::json* schemaFor(const nlohmann::json& schema, const std::string& pointer);

private:
    // One data file open in the panel: its text, schema and the rows' view of it.
    struct State {
        GameData* store = nullptr;
        std::string name;
        nlohmann::json doc, schema;
        nlohmann::json full; // doc with every {"like": ...} entry filled (GameData::fillLikes): what the rows show
        void fill(); // full made again from doc
        std::filesystem::file_time_type time{};
        bool wrote = false;
        std::string error;
        std::function<void(const std::filesystem::path&)> beforeFirstWrite;
    };
    std::shared_ptr<State> m_state; // shared with the rows' get/set, so a row outliving a reopen never reaches freed data
    std::string m_empty;
};

} // namespace editor
} // namespace khy
