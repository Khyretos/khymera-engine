// Credit: see khy/EditorShell.h.
// Joints in the scene (Kees 2026-12-06, coordinator: "show and select joints (nails, plaster) on a selected piece in the
// scene view"). Pick a breakable structure (a house, a shed) and every joint still holding it shows where it sits: a dot
// for a point joint (nail, screw, bracket, rebar), a square on the face for a surface joint (plaster, glue, mortar), in
// its type's colour. A click on a piece shows only that piece's joints; a click on a marker picks the joint, and the
// Inspector shows what it is, what holds it and the motion that undoes it. The joint types themselves are edited in
// Level > Joint types (EditorJointsUi.cpp); the joints come from khy::RigidBreakables (joints, jointAnchor).
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/EditorWatch.h"
#include "khy/Gui.h"
#include "khy/Picking.h"
#include "khy/RigidBreakables.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

// The breakable rows' ids (EditorWatchUi.cpp breakableRowId): a tag, the set's slot, the object.
constexpr uint32_t kBreakableTag = 0x40000000u;
bool breakableRow(uint32_t id) { return (id & 0xC0000000u) == kBreakableTag; }

// A type's colour: the same one in the scene and the Inspector, so a nail is always the same dot.
ui::Colour jointHue(const std::string& type) {
    if (type == "nail") return ui::Colour::Mist;
    if (type == "screw") return ui::Colour::Cyan;
    if (type == "bracket") return ui::Colour::Periwinkle;
    if (type == "rebar") return ui::Colour::Warn;
    if (type == "plaster") return ui::Colour::Lilac;
    if (type == "glue") return ui::Colour::Lime;
    if (type == "mortar") return ui::Colour::Orange;
    return ui::Colour::Neon; // a game's own type
}

std::string newtons(float n) {
    char b[32];
    if (n >= 10000.0f) std::snprintf(b, sizeof b, "%.1f kN", double(n / 1000.0f));
    else std::snprintf(b, sizeof b, "%.0f N", double(n));
    return b;
}

// Adding or removing a joint is one undo step (R53): `take` removes the joint, `give` makes it again, a new one with the
// same type, parts and place. When its parts have come apart since, `say` tells why it can't be.
struct JointSteps {
    std::function<void()> take, give;
};
JointSteps jointSteps(Application* app, uint32_t object, const RigidBreakables::JointDesc& d, RigidBreakables::JointId made,
                      const std::function<void(const std::string&)>& say) {
    auto id = std::make_shared<RigidBreakables::JointId>(made);
    const auto rigid = [app]() -> RigidBreakables* {
        auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
        ScriptBreakables* own = scripts ? scripts->rigidBreakables() : nullptr;
        return own ? &own->rigid() : nullptr;
    };
    JointSteps s;
    s.take = [rigid, id] {
        if (RigidBreakables* rb = rigid(); rb && *id) rb->removeJoint(*id);
        *id = 0;
    };
    s.give = [rigid, id, object, d, say] {
        RigidBreakables* rb = rigid();
        const bool there = rb && rb->has(object);
        *id = there ? rb->addJoint(object, d) : 0;
        if (!*id) say("The joint can't be put back: " + (there ? rb->whyNoJoint(object, d) : std::string("the structure is gone")) + ".");
    };
    return s;
}

} // namespace

// The structure the selection is, and the set it lives in (a script's breakables: the ScriptModule's own, writable).
bool EditorModule::jointTarget(RigidBreakables*& rb, uint32_t& object) const {
    rb = nullptr;
    object = 0;
    if (!m_app || !m_hasSelection || m_selected.kind != Kind::Soft || !breakableRow(m_selected.id)) return false;
    auto* scripts = m_app->getModule<ScriptModule>();
    ScriptBreakables* own = scripts ? scripts->rigidBreakables() : nullptr;
    const uint32_t slot = (m_selected.id >> 24) & 0x3Fu;
    for (const editor::watch::Breakables& set : editor::watch::breakables())
        if (set.set && set.slot == slot && set.set == own) {
            rb = &own->rigid();
            object = m_selected.id & 0xFFFFFFu;
            return rb->has(object);
        }
    return false;
}

// The structure's part under a screen point and where the ray met it (false: the click missed the structure).
bool EditorModule::jointPieceAt(float x, float y, uint32_t& part, glm::vec3& point) const {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    glm::mat4 view, proj;
    if (!jointTarget(rb, object) || !viewMatrices(view, proj)) return false;
    auto* bodies = m_app->getModule<RigidBodyModule>();
    if (!bodies) return false;
    const glm::vec2 local((x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
    const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
    const RigidWorld::RayHit hit = bodies->world().raycast(ray.origin, ray.direction, 500.0f);
    if (!hit.hit || rb->ownerOf(hit.body) != object) return false;
    part = rb->partOfBody(object, hit.body, hit.point);
    point = hit.point;
    return part != UINT32_MAX;
}

// After a click picked a structure: the piece under the click, so only its joints show (none: all of them).
void EditorModule::jointPartAt(float x, float y) {
    m_jointPart = UINT32_MAX;
    glm::vec3 point;
    uint32_t part = UINT32_MAX;
    if (jointPieceAt(x, y, part, point)) m_jointPart = part;
}

// Add a joint (Kees 2026-12-06, editor-first: a joint made in the editor, not only in a script): the first click picks a
// part and the spot (where a nail goes in), the second the part it ties to. A miss says so and waits again.
bool EditorModule::jointAddClick(float x, float y) {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    if (!jointTarget(rb, object)) {
        m_jointAdding = 0;
        return false;
    }
    uint32_t part = UINT32_MAX;
    glm::vec3 point;
    if (!jointPieceAt(x, y, part, point)) {
        m_jointAddNote = "That click missed the structure: click one of its parts.";
        return true;
    }
    if (m_jointAdding == 1) {
        m_jointAddA = part;
        m_jointAddPoint = point;
        m_jointPart = part; // its joints show, so a second one is not added on top unseen
        m_jointAdding = 2;
        m_jointAddNote = "Part " + std::to_string(part + 1) + ": now click the part to tie it to.";
        return true;
    }
    RigidBreakables::JointDesc d;
    d.type = m_jointAddType;
    d.partA = m_jointAddA;
    d.partB = part;
    d.point = m_jointAddPoint;
    d.count = float(std::max(1, m_jointAddCount));
    if (const std::string why = rb->whyNoJoint(object, d); !why.empty()) {
        m_jointAddNote = "No joint: " + why + ".";
    } else if (const RigidBreakables::JointId made = rb->addJoint(object, d)) {
        m_pickedJoint = made;
        const JointSteps step = jointSteps(m_app, object, d, made, [this](const std::string& w) { sayStatus(w); });
        m_undo.push({ "Add joint", step.take, step.give });
        m_jointAddNote = d.type + " added between parts " + std::to_string(d.partA + 1) + " and " + std::to_string(d.partB + 1) +
                         ". Bake wreck keeps it with the structure.";
    } else {
        m_jointAddNote = "No joint was made.";
    }
    m_jointAdding = 1; // ready for the next one
    m_jointAddA = UINT32_MAX;
    return true;
}

void EditorModule::jointOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    if (!jointTarget(rb, object)) {
        m_pickedJoint = 0;
        return;
    }
    const std::vector<RigidBreakables::JointInfo> joints = rb->joints(object, m_jointPart);
    // Pictures and tests: KHY_EDITOR_JOINT=<n> picks the structure's n-th joint (from 1) once.
    static bool autoPicked = false;
    if (!autoPicked && !joints.empty())
        if (const char* want = dev::env("KHY_EDITOR_JOINT"); want && *want) {
            autoPicked = true;
            const size_t n = size_t(std::max(1, khy::toInt(want)));
            if (n <= joints.size()) m_pickedJoint = joints[n - 1].id;
        }
    if (m_pickedJoint && std::none_of(joints.begin(), joints.end(), [&](const auto& j) { return j.id == m_pickedJoint; })) m_pickedJoint = 0;
    const float r = std::max(3.0f, gui::fontSize() * 0.28f);
    const glm::vec2 mouse = gui::mousePos();
    // Pictures and tests: KHY_EDITOR_JOINT_ADD=<type>:<x,y,z>:<x,y,z> adds a joint the way a person does, by two clicks
    // (the world points projected onto the view, 20 frames apart, from frame 240 so a KHY_EDITOR_RUN camera move is done),
    // and leaves Add on so the picture shows it.
    static int addStep = 0;
    static std::vector<glm::vec3> addAt;
    if (addStep == 0)
        if (const char* want = dev::env("KHY_EDITOR_JOINT_ADD"); want && *want) {
            std::string spec(want);
            const size_t c1 = spec.find(':');
            if (c1 != std::string::npos) {
                m_jointAddType = spec.substr(0, c1);
                for (size_t at = c1 + 1; at < spec.size();) {
                    const size_t next = std::min(spec.find(':', at), spec.size());
                    glm::vec3 p(0.0f);
                    if (readNumbers(std::string_view(spec).substr(at, next - at), ',', p.x, p.y, p.z) == 3) addAt.push_back(p);
                    at = next + 1;
                }
            }
            addStep = addAt.size() == 2 ? 1 : -1;
            if (addStep == 1) m_jointAdding = 1;
        }
    if (addStep >= 1 && addStep <= 2) {
        static int last = 220;
        glm::vec2 at;
        if (gui::frameCount() - last >= 20 && editor::projectPoint(viewProj, rect, addAt[size_t(addStep - 1)], at)) {
            last = gui::frameCount();
            m_click = at;
            ++addStep;
        }
    }
    if (m_jointAdding) {
        // Adding: every click in the view is for the joint (it picks nothing else), and the cursor says which click is next.
        m_overHandle = true;
        if (m_jointAdding == 2) {
            glm::vec2 at;
            if (editor::projectPoint(viewProj, rect, m_jointAddPoint, at)) {
                dl.addCircleFilled(at, r, ui::colour(jointHue(m_jointAddType)));
                dl.addCircle(at, r * 2.0f, ui::colour(ui::Colour::Orange), 0, 2.0f);
                dl.addLine(at, mouse, ui::colour(ui::Colour::Orange, 0.7f), 1.5f);
            }
        }
        const char* next = m_jointAdding == 1 ? "Click where it goes in (the first part)" : "Click the part to tie it to";
        dl.addText(mouse + glm::vec2(r * 3.0f, -r), ui::colour(ui::Colour::Neon), (m_jointAddType + ": " + next).c_str());
        if (m_click) {
            jointAddClick(m_click->x, m_click->y);
            m_click.reset();
        }
    }
    const RigidBreakables::JointInfo* under = nullptr;
    glm::vec2 underAt(0.0f);
    float best = r * 2.2f;
    for (const RigidBreakables::JointInfo& j : joints) {
        RigidBreakables::JointAnchor a;
        if (!rb->jointAnchor(j.id, a)) continue;
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, a.position, at)) continue;
        const bool picked = j.id == m_pickedJoint;
        const uint32_t hue = ui::colour(jointHue(j.type), picked ? 1.0f : 0.85f);
        if (j.surface) {
            // The face it covers, as a square on the face (its side from the area), its outline in the type's colour.
            const glm::vec3 n = glm::length(a.normal) > 0.5f ? glm::normalize(a.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 u = glm::normalize(std::abs(n.y) < 0.9f ? glm::cross(n, glm::vec3(0.0f, 1.0f, 0.0f)) : glm::cross(n, glm::vec3(1.0f, 0.0f, 0.0f)));
            const glm::vec3 v = glm::cross(n, u);
            const float half = 0.5f * std::clamp(std::sqrt(std::max(a.area, 0.0f)), 0.05f, 1.2f);
            glm::vec2 c[4];
            bool shown = true;
            const glm::vec3 corners[4] = { a.position + (u + v) * half, a.position + (u - v) * half, a.position - (u + v) * half, a.position - (u - v) * half };
            for (int i = 0; i < 4 && shown; ++i) shown = editor::projectPoint(viewProj, rect, corners[i], c[i]);
            if (shown) {
                dl.addQuadFilled(c[0], c[1], c[2], c[3], ui::colour(jointHue(j.type), picked ? 0.35f : 0.18f));
                dl.addQuad(c[0], c[1], c[2], c[3], hue, picked ? 2.5f : 1.5f);
            }
            dl.addRectFilled(at - glm::vec2(r * 0.8f), at + glm::vec2(r * 0.8f), hue);
        } else {
            dl.addCircleFilled(at, r, hue);
            dl.addCircle(at, r + 1.0f, ui::colour(ui::Colour::Night, 0.9f), 0, 1.5f);
        }
        if (picked) dl.addCircle(at, r * 2.0f, ui::colour(ui::Colour::Orange), 0, 2.0f);
        const float d = glm::length(at - mouse);
        if (d < best) {
            best = d;
            under = &j;
            underAt = at;
        }
    }
    if (!under || m_jointAdding) return;
    // Over a marker: it is a handle (the click picks the joint, not what lies behind it), with a tip that says what it is.
    m_overHandle = true;
    dl.addCircle(underAt, r * 1.8f, ui::colour(ui::Colour::Neon), 0, 1.5f);
    const JointType* type = rb->jointTypes().find(under->type);
    std::string tip = under->type + (under->count != 1.0f ? " x" + std::to_string(int(std::lround(under->count))) : std::string()) +
                      ": holds " + (under->surface ? "a face" : "parts " + std::to_string(under->partA + 1) + " and " + std::to_string(under->partB + 1));
    if (type) tip += "\nUndo: " + type->undo + (type->tool.empty() ? std::string() : " (" + type->tool + ")");
    tip += "\nClick to pick it.";
    gui::setTooltip("%s", tip.c_str());
    if (m_click && glm::length(*m_click - underAt) < r * 2.2f) {
        m_pickedJoint = under->id;
        m_click.reset(); // the structure stays picked
    }
}

void EditorModule::jointInspector() {
    RigidBreakables* rb = nullptr;
    uint32_t object = 0;
    if (!jointTarget(rb, object)) return;
    const std::vector<RigidBreakables::JointInfo> all = rb->joints(object);
    char summary[48];
    std::snprintf(summary, sizeof summary, "%zu holding", all.size());
    if (!ui::section(tb::Link, "Joints", true,
                     "What ties its parts together (nails, screws, plaster...), each shown where it sits in the scene: a dot for a "
                     "nail or screw, a square on the face for plaster or glue. Click a piece in the scene to see only its joints, "
                     "click a marker or a row to pick one. The types are edited in Level > Joint types.",
                     summary))
        return;
    // Add a joint: pick the type and how many, then two clicks in the scene (jointAddClick).
    if (m_jointAdding && gui::isKeyPressed(Key::Escape, false)) m_jointAdding = 0;
    gui::setNextItemWidth(std::max(gui::fontSize() * 6.0f, gui::contentRegionAvail().x - gui::fontSize() * 6.0f));
    if (gui::beginCombo("##jointAddType", m_jointAddType.c_str())) {
        for (const JointType& t : rb->jointTypes().types()) {
            gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(jointHue(t.name))));
            if (gui::selectable(t.name.c_str(), t.name == m_jointAddType)) m_jointAddType = t.name;
            gui::popStyleColor();
        }
        gui::endCombo();
    }
    if (gui::isItemHovered()) gui::setTooltip("The joint type to add (the types and their strengths are in Level > Joint types).");
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 5.0f);
    if (gui::inputInt("##jointAddCount", &m_jointAddCount)) m_jointAddCount = std::clamp(m_jointAddCount, 1, 1000);
    if (gui::isItemHovered()) gui::setTooltip("How many of it at that spot (a row of 6 nails holds 6 times one).");
    if (!m_jointAdding) {
        if (ui::button(tb::Plus, "Add a joint",
                       "Then click in the scene where it goes in (the first part) and then the part it ties to. The two parts must "
                       "touch face to face. Keep clicking pairs to add more; Escape or Done stops. Bake wreck keeps them with the "
                       "structure.")) {
            m_jointAdding = 1;
            m_jointAddA = UINT32_MAX;
            m_jointAddNote = "Click where it goes in: the first part.";
        }
    } else if (ui::button(tb::Check, "Done", "Stop adding joints (Escape does the same).")) {
        m_jointAdding = 0;
    }
    if (!m_jointAddNote.empty()) gui::textWrapped("%s", m_jointAddNote.c_str());
    if (!m_jointAdding && m_jointAddNote.find("Click") == 0) m_jointAddNote.clear();
    if (all.empty()) {
        ui::emptyState(tb::Link, "No joints",
                       "Add one above, or a script ties parts with breakable.joint{type = \"nail\", a = 1, b = 2, pos = Vec(...)}; "
                       "they show here and in the scene.");
        ui::endSection();
        return;
    }
    if (m_jointPart != UINT32_MAX) {
        gui::textDisabled("Showing part %u's joints in the scene.", m_jointPart + 1);
        gui::sameLine();
        if (ui::button(tb::Eye, "Show all", "Show every joint of the structure in the scene again, not only this part's.")) m_jointPart = UINT32_MAX;
    }
    // One row per joint: its type in its colour, what it ties, how much it holds. A click picks it (and its marker).
    const size_t shown = std::min<size_t>(all.size(), 200);
    if (gui::beginTable("##joints", 3, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
        gui::tableSetupColumn("##type", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("##ties", gui::TableColumnFlags::WidthStretch, 1.0f);
        gui::tableSetupColumn("##holds", gui::TableColumnFlags::WidthStretch, 1.2f);
        for (size_t i = 0; i < shown; ++i) {
            const RigidBreakables::JointInfo& j = all[i];
            if (m_jointPart != UINT32_MAX && j.partA != m_jointPart && j.partB != m_jointPart) continue;
            gui::pushId(int(i));
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(jointHue(j.type))));
            std::string name = j.type + (j.count != 1.0f ? " x" + std::to_string(int(std::lround(j.count))) : std::string());
            if (gui::selectable(name.c_str(), j.id == m_pickedJoint, gui::SelectableFlags::SpanAllColumns)) m_pickedJoint = j.id;
            gui::popStyleColor();
            gui::tableNextColumn();
            gui::text("parts %u + %u", j.partA + 1, j.partB + 1);
            gui::tableNextColumn();
            gui::textUnformatted((newtons(j.pull) + " pull").c_str());
            gui::popId();
        }
        gui::endTable();
    }
    if (shown < all.size()) gui::textDisabled("and %zu more (the first 200 are listed)", all.size() - shown);
    // The picked one: everything about it, and the two ways to let it go.
    RigidBreakables::JointInfo j;
    if (m_pickedJoint && rb->joint(m_pickedJoint, j)) {
        const JointType* type = rb->jointTypes().find(j.type);
        gui::separator();
        gui::text("%s, %s joint", j.type.c_str(), j.surface ? "surface" : "point");
        gui::textDisabled("Ties parts %u and %u%s.", j.partA + 1, j.partB + 1,
                          j.count != 1.0f ? (", " + std::to_string(int(std::lround(j.count))) + " of them").c_str() : "");
        gui::textDisabled("Holds %s against a pull, %s against sliding.", newtons(j.pull).c_str(), newtons(j.shear).c_str());
        RigidBreakables::JointAnchor a;
        if (rb->jointAnchor(j.id, a)) gui::textDisabled("At %.2f, %.2f, %.2f m.", double(a.position.x), double(a.position.y), double(a.position.z));
        const std::string motion = type ? type->undo : std::string("pull");
        const std::string how = "Lets it go the way the game does: the " + motion + " motion" +
                                (type && !type->tool.empty() ? " (" + type->tool + ")" : std::string()) + ". The parts fall if nothing else holds them.";
        if (ui::button(tb::Hammer, ("Undo (" + motion + ")").c_str(), how.c_str())) {
            rb->unjoint(j.id, motion);
            m_pickedJoint = 0;
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Remove", "Takes the joint away at once, whatever the motion (it says \"removed\" to the game). Bake wreck keeps "
                                            "the structure as it is now; otherwise the game's script makes its joints again the next run.")) {
            RigidBreakables::JointDesc d;
            d.type = j.type;
            d.partA = j.partA;
            d.partB = j.partB;
            d.point = rb->jointAnchor(j.id, a) && !j.surface ? a.position : j.point;
            d.count = j.count;
            rb->removeJoint(j.id);
            m_pickedJoint = 0;
            const JointSteps step = jointSteps(m_app, object, d, j.id, [this](const std::string& w) { sayStatus(w); });
            m_undo.push({ "Remove joint", step.give, step.take });
        }
    }
    ui::endSection();
}

} // namespace khy
