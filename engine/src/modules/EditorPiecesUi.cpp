// Credit: see khy/EditorShell.h.
// One piece of a breakable house (G943, Kees 19 Dec: "everything can be selected and manipulated"; the coordinator: a
// wall panel or a post on its own). Pick a breakable, then double-click one of its pieces (or right-click > Select this
// piece): the outline goes round that piece, the move handle moves only it, Del deletes only it and Hide hides only it,
// each one undo step and kept by Save (khy/ScriptBreakables.h pieceKey: "<the breakable's key>/<piece>" in the same
// saved sets as whole ones). A plain click on the house picks all of it again.
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Picking.h"
#include "khy/RigidBreakables.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

// The game's own breakables (the scripts' set), or null.
ScriptBreakables* pieceSet(Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->rigidBreakables() : nullptr;
}

} // namespace

bool EditorModule::piecePicked(uint32_t& object, uint32_t& piece) const {
    RigidBreakables* rb = nullptr;
    object = 0;
    piece = m_piece;
    if (m_piece == ScriptBreakables::kNoPiece || m_pieceRow != m_selected.id || !jointTarget(rb, object)) return false;
    const ScriptBreakables* sb = pieceSet(m_app);
    return sb && m_piece < sb->pieceCount(object);
}

std::string EditorModule::pieceKeyPicked() const {
    uint32_t object = 0, piece = 0;
    const ScriptBreakables* sb = pieceSet(m_app);
    return sb && piecePicked(object, piece) ? sb->pieceKey(object, piece) : std::string();
}

std::string EditorModule::pieceName() const {
    uint32_t object = 0, piece = 0;
    const ScriptBreakables* sb = pieceSet(m_app);
    if (!sb || !piecePicked(object, piece)) return {};
    const std::string material = sb->pieceMaterial(object, piece);
    return (sb->isStructure(object) ? "Part " : "Piece ") + std::to_string(piece + 1) + (material.empty() ? "" : " (" + material + ")");
}

bool EditorModule::pickPieceAt(float x, float y) {
    m_piece = ScriptBreakables::kNoPiece;
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    ScriptBreakables* sb = pieceSet(m_app);
    glm::mat4 view, proj;
    if (!sb || !jointTarget(rb, object) || !viewMatrices(view, proj)) return false;
    const glm::vec2 local((x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    const uint32_t piece = sb->pieceOnRay(object, ray.origin, ray.direction);
    if (piece == ScriptBreakables::kNoPiece) return false;
    m_piece = piece;
    m_pieceRow = m_selected.id;
    if (sb->isStructure(object)) m_jointPart = piece; // its joints show too
    m_status = pieceName() + " of " + m_selected.label +
               " picked: the move handle moves only it, Del deletes only it, right-click > Hide hides it. A click on the house picks all of it again.";
    m_statusUntil = float(gui::time()) + 8.0f;
    return true;
}

bool EditorModule::pieceBox(glm::vec3& lo, glm::vec3& hi) const {
    uint32_t object = 0, piece = 0;
    const ScriptBreakables* sb = pieceSet(m_app);
    return sb && piecePicked(object, piece) && sb->pieceBounds(object, piece, lo, hi);
}

bool EditorModule::pieceGizmo(GizmoTarget& out) {
    const std::string key = pieceKeyPicked();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    glm::vec3 lo, hi;
    if (key.empty() || !scripts || !pieceBox(lo, hi)) return false;
    const glm::vec3 centre = (lo + hi) * 0.5f, home = centre - scripts->breakableShift(key); // its middle where it was made
    out.matrix = glm::translate(glm::mat4(1.0f), centre);
    out.allowed = out.fallback = gui::gizmo::Translate;
    out.label = "Move " + pieceName();
    out.set = [this, key, home](const glm::mat4& m) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->shiftBreakable(key, glm::vec3(m[3]) - home);
        m_frameItemsValid = false;
    };
    return true;
}

bool EditorModule::deletePiece() {
    const std::string key = pieceKeyPicked();
    if (key.empty()) return false;
    const std::string label = pieceName() + " of " + m_selected.label;
    auto set = [this, key](bool on) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setBodyRemoved(key, on);
        m_frameItemsValid = false;
    };
    set(true);
    m_piece = ScriptBreakables::kNoPiece; // the house stays picked
    m_undo.push({ "Delete " + label, [set] { set(false); }, [set] { set(true); } });
    m_builderNote = "Deleted " + label + ". Its bonds went with it: what it held stands or falls on its own when the game runs. "
                    "Ctrl+Z brings it back; Save keeps it deleted.";
    m_status = m_builderNote;
    m_statusUntil = float(gui::time()) + 6.0f;
    return true;
}

bool EditorModule::setPieceHidden(bool hidden) {
    const std::string key = pieceKeyPicked();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (key.empty() || !scripts) return false;
    if (scripts->bodyHidden(key) == hidden) return true;
    auto apply = [this, key](bool h) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setBodyHidden(key, h);
        m_frameItemsValid = false;
    };
    apply(hidden);
    m_undo.push({ (hidden ? "Hide " : "Show ") + pieceName() + " of " + m_selected.label, [apply, hidden] { apply(!hidden); },
                  [apply, hidden] { apply(hidden); } });
    m_builderNote = hidden ? "Hidden: that piece is not drawn (its physics stays, nothing falls). Save keeps it." : "Shown again.";
    return true;
}

void EditorModule::pieceInspector() {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    ScriptBreakables* sb = pieceSet(m_app);
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!sb || !scripts || !jointTarget(rb, object)) return;
    const std::string home = sb->keyOf(object);
    if (home.empty()) return;
    // What of it is edited piece by piece now (saved), for the summary and Put every piece back.
    const EditorOverrides& placed = scripts->placedOverrides();
    std::vector<std::string> hiddenKeys, removedKeys, movedKeys;
    const std::string prefix = home + "/";
    for (const std::string& k : placed.hiddenBodies)
        if (k.rfind(prefix, 0) == 0) hiddenKeys.push_back(k);
    for (const std::string& k : placed.removedBodies)
        if (k.rfind(prefix, 0) == 0) removedKeys.push_back(k);
    for (const auto& [k, v] : placed.movedBodies)
        if (k.rfind(prefix, 0) == 0) movedKeys.push_back(k);
    const bool structure = sb->isStructure(object);
    const uint32_t count = sb->pieceCount(object);
    char summary[64];
    std::snprintf(summary, sizeof summary, "%u %s", count, structure ? (count == 1 ? "part" : "parts") : (count == 1 ? "piece" : "pieces"));
    if (!ui::section(tb::Puzzle, "Pieces", true,
                     "Work on one piece of it alone: a wall panel, a post, a beam. Double-click it in the scene (or right-click it > "
                     "Select this piece): the move handle moves only it, Del deletes only it, Hide hides only it. Save keeps each.",
                     summary))
        return;
    uint32_t pickedObject = 0, piece = 0;
    if (piecePicked(pickedObject, piece)) {
        const std::string key = sb->pieceKey(object, piece);
        gui::textUnformatted(pieceName().c_str());
        glm::vec3 lo, hi;
        if (sb->pieceBounds(object, piece, lo, hi)) {
            const glm::vec3 size = hi - lo;
            gui::textDisabled("Size %.2f x %.2f x %.2f m", double(size.x), double(size.y), double(size.z));
        }
        const glm::vec3 shift = scripts->breakableShift(key);
        if (glm::dot(shift, shift) > 1e-8f)
            gui::textDisabled("Moved %.2f, %.2f, %.2f m from where it was made: loose from the rest", double(shift.x), double(shift.y), double(shift.z));
        const bool hidden = scripts->bodyHidden(key);
        if (ui::button(hidden ? tb::Eye : tb::EyeOff, hidden ? "Show" : "Hide", "Only the picture: its physics stays, nothing wakes or falls. Save keeps it."))
            setPieceHidden(!hidden);
        ui::sameLineIfFits(gui::fontSize() * 6.0f);
        if (ui::button(tb::Trash, "Delete", "Takes this piece out (Del does the same). Its bonds go with it, so what it held stands or falls "
                                           "on its own when the game runs. Ctrl+Z brings it back."))
            deletePiece();
        ui::sameLineIfFits(gui::fontSize() * 7.0f);
        gui::beginDisabled(glm::dot(shift, shift) <= 1e-8f);
        if (ui::button(tb::ArrowBackUp, "Put back", "Back where it was made, bonded to the rest again (one undo step).")) {
            auto put = [this, key](const glm::vec3& to) {
                if (auto* s = m_app->getModule<ScriptModule>()) s->shiftBreakable(key, to);
                m_frameItemsValid = false;
            };
            put(glm::vec3(0.0f));
            m_undo.push({ "Put back " + pieceName(), [put, shift] { put(shift); }, [put] { put(glm::vec3(0.0f)); } });
        }
        gui::endDisabled();
        ui::sameLineIfFits(gui::fontSize() * 8.0f);
        if (ui::button(tb::Home, "Whole house", "Pick all of it again (a click on it in the scene does the same)."))
            m_piece = ScriptBreakables::kNoPiece;
    } else {
        gui::textWrapped("Double-click a piece of it in the scene to pick only that piece.");
    }
    if (!(hiddenKeys.empty() && removedKeys.empty() && movedKeys.empty())) {
        gui::textDisabled("Edited: %zu hidden, %zu deleted, %zu moved", hiddenKeys.size(), removedKeys.size(), movedKeys.size());
        if (ui::button(tb::Restore, "Put every piece back",
                       "Shows its hidden pieces, brings its deleted ones back and puts its moved ones where they were made, bonded again. "
                       "One undo step.")) {
            std::vector<std::pair<std::string, glm::vec3>> moves;
            moves.reserve(movedKeys.size());
            for (const std::string& k : movedKeys) moves.emplace_back(k, scripts->breakableShift(k));
            auto apply = [this, hiddenKeys, removedKeys, moves](bool back) {
                auto* s = m_app->getModule<ScriptModule>();
                if (!s) return;
                for (const std::string& k : hiddenKeys) s->setBodyHidden(k, !back);
                for (const std::string& k : removedKeys) s->setBodyRemoved(k, !back);
                for (const auto& [k, v] : moves) s->shiftBreakable(k, back ? glm::vec3(0.0f) : v);
                m_frameItemsValid = false;
            };
            apply(true);
            m_piece = ScriptBreakables::kNoPiece;
            m_undo.push({ "Put every piece back: " + m_selected.label, [apply] { apply(false); }, [apply] { apply(true); } });
        }
    }
    ui::endSection();
}

} // namespace khy
