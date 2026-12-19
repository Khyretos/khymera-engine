// The editor's Joint types section (EditorJointsUi.h).
#include "EditorJointsUi.h"

#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

const char* kUndo[] = { "pull", "twist", "pry", "cut" };
const char* kKind[] = { "point", "surface" };

int indexOf(const char* const* list, int n, const std::string& v) {
    for (int i = 0; i < n; ++i)
        if (v == list[i]) return i;
    return 0;
}

} // namespace

bool drawJointTypes(JointLibrary& library, const std::string& file, std::string& note) {
    bool changed = false;
    ui::hint("One joint ties two pieces with a strength: a point joint (nail, screw, bracket, rebar) in newtons each, a surface joint (plaster, glue, mortar) in pascals over the face. "
             "It adds to the bond between the pieces and lets go when that bond is overloaded or when its undo motion is used with its tool. Tie motion and tool are for a later construction mode.");
    std::vector<JointType> rows = library.types();
    std::string erase;
    for (size_t i = 0; i < rows.size(); ++i) {
        JointType t = rows[i];
        gui::pushId(int(i));
        if (gui::treeNode(t.name.c_str())) { // a section, not a tree list
            bool edited = false;
            char buf[96];
            std::snprintf(buf, sizeof buf, "%s", t.model.c_str());
            if (gui::inputText("Model", buf, sizeof buf)) {
                t.model = buf;
                edited = true;
            }
            ui::tip("The picture for it: a model path or id the game shows (a nail head, a screw, a plaster smear).");
            int kind = indexOf(kKind, 2, t.kind == JointKind::Point ? "point" : "surface");
            if (gui::combo("Kind", &kind, kKind, 2)) {
                t.kind = kind == 0 ? JointKind::Point : JointKind::Surface;
                edited = true;
            }
            ui::tip("Point: strength in N per joint, at one spot. Surface: strength in Pa over the whole face the two pieces share.");
            edited |= gui::dragFloat("Pull", &t.pull, t.kind == JointKind::Point ? 10.0f : 1000.0f, 0.0f, 1.0e9f, t.kind == JointKind::Point ? "%.0f N" : "%.0f Pa");
            ui::tip("What it holds against being pulled apart.");
            edited |= gui::dragFloat("Shear", &t.shear, t.kind == JointKind::Point ? 10.0f : 1000.0f, 0.0f, 1.0e9f, t.kind == JointKind::Point ? "%.0f N" : "%.0f Pa");
            ui::tip("What it holds against the pieces sliding along each other (a board's weight on its nails).");
            int undo = indexOf(kUndo, 4, t.undo);
            if (gui::combo("Undo motion", &undo, kUndo, 4)) {
                t.undo = kUndo[undo];
                edited = true;
            }
            ui::tip("The motion that lets it go: pull a nail, twist a screw out, pry a bracket or plaster off, cut a rebar. Any other motion does nothing.");
            std::snprintf(buf, sizeof buf, "%s", t.tool.c_str());
            if (gui::inputText("Undo tool", buf, sizeof buf)) {
                t.tool = buf;
                edited = true;
            }
            ui::tip("The tool that does the undo best (the game maps this name to its tools).");
            std::snprintf(buf, sizeof buf, "%s", t.tie.c_str());
            if (gui::inputText("Tie motion", buf, sizeof buf)) {
                t.tie = buf;
                edited = true;
            }
            ui::tip("How it is made, for the construction mode: hammer, drive, spread, pour, bolt.");
            std::snprintf(buf, sizeof buf, "%s", t.tieTool.c_str());
            if (gui::inputText("Tie tool", buf, sizeof buf)) {
                t.tieTool = buf;
                edited = true;
            }
            if (ui::button(tb::Trash, "Delete##jt", "Removes this type (joints already made keep their strength until the game restarts).")) erase = t.name;
            if (edited) {
                std::string why;
                if (library.set(t, &why)) changed = true;
                else note = why;
            }
            gui::treePop();
        }
        gui::popId();
    }
    if (!erase.empty()) {
        library.remove(erase);
        changed = true;
    }
    static char fresh[48] = "";
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    gui::inputTextWithHint("##newJoint", "new type name", fresh, sizeof fresh);
    gui::sameLine();
    if (ui::button(tb::FilePlus, "Add##jt", "Adds a type with a nail's numbers to change.") && fresh[0]) {
        JointType t = *library.find("nail");
        t.name = fresh;
        std::string why;
        if (library.set(t, &why)) {
            changed = true;
            fresh[0] = 0;
        } else {
            note = why;
        }
    }
    gui::sameLine();
    if (ui::button(tb::DeviceFloppy, "Save##jt", "Writes the list to the game's joints.json; the game loads it when it starts.")) {
        std::string why;
        note = library.saveJson(file, &why) ? "Saved " + file : "Not saved: " + why;
    }
    if (!note.empty()) gui::textDisabled("%s", note.c_str());
    return changed;
}

} // namespace khy
