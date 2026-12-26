// The Assets view's Asset panel (docs/manual/editor.md "Views"): the picked model as an asset. Its file, size and
// definition (its entry in the game's interactions.json, every copy shares it), which way it points (forward)
// and where its top is (up), its grips: one click adds a grip, picks it for the gizmo, turns or flips it. The scene
// view draws the model's own axes as labelled arrows while this view is up, so "which way is forward" is never a
// guess (Kees, 2026-11-22: weapons held reversed; "what is up, down, left or right"). Saves with no code.
//
// Double-clicking a model in the scene (or right-click > View asset) opens this view on it.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Interactions.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/AssetCatalog.h"
#include "khy/SceneLoader.h"

#include "khy/Gui.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cctype>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {

// The six directions a forward or an up can be, with their names.
struct Axis {
    glm::vec3 dir;
    const char* name;
};
constexpr Axis kAxes[] = {
    { { 1, 0, 0 }, "+X" }, { { -1, 0, 0 }, "-X" }, { { 0, 1, 0 }, "+Y" }, { { 0, -1, 0 }, "-Y" }, { { 0, 0, 1 }, "+Z" }, { { 0, 0, -1 }, "-Z" },
};

const char* axisName(const glm::vec3& v) {
    for (const Axis& a : kAxes)
        if (glm::length(v - a.dir) < 1e-3f) return a.name;
    return v == glm::vec3(0.0f) ? "not set" : "turned";
}

// The model's box in its own space (the instance's box, taken back through its matrix).
bool ownBounds(ModelModule& models, uint32_t inst, glm::vec3& lo, glm::vec3& hi) {
    glm::vec3 wlo, whi;
    if (!models.instanceBounds(inst, wlo, whi)) return false;
    const glm::mat4 inv = glm::inverse(models.transform(inst));
    lo = glm::vec3(1e9f);
    hi = glm::vec3(-1e9f);
    for (int c = 0; c < 8; ++c) {
        const glm::vec3 p((c & 1) ? whi.x : wlo.x, (c & 2) ? whi.y : wlo.y, (c & 4) ? whi.z : wlo.z);
        const glm::vec3 q(inv * glm::vec4(p, 1.0f));
        lo = glm::min(lo, q);
        hi = glm::max(hi, q);
    }
    return true;
}

// A grab shape's turn (pitch, yaw, roll in degrees, as interact::Shape keeps it) from its frame's axes.
glm::vec3 degreesOf(glm::mat4 m) {
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(glm::vec3(m[c]));
        if (len > 1e-6f) m[c] = glm::vec4(glm::vec3(m[c]) / len, 0.0f);
    }
    const glm::vec3 fwd(m[2]);
    return glm::degrees(glm::vec3(std::asin(std::clamp(-fwd.y, -1.0f, 1.0f)), std::atan2(fwd.x, fwd.z), std::atan2(m[0].y, m[1].y)));
}

// A new grip for an entry: a power grip along the forward axis (else the longest one), a fifth of the way in from the
// back, the palm from the top.
interact::Shape newGrip(const interact::Entry& e, const glm::vec3& lo, const glm::vec3& hi) {
    const glm::vec3 size = hi - lo;
    interact::Shape g;
    g.name = e.uniqueName("grip");
    g.kind = interact::ShapeKind::Grab;
    glm::vec3 along = e.forward;
    if (along == glm::vec3(0.0f)) along = size.x >= size.y && size.x >= size.z ? glm::vec3(1, 0, 0) : size.y >= size.z ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    const glm::vec3 mid = (lo + hi) * 0.5f;
    const float half = glm::dot(glm::abs(along), size) * 0.5f;
    g.position = mid - along * half * 0.6f;
    const glm::vec3 y = glm::normalize(along);
    const glm::vec3 z = std::abs(y.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::vec3 x = glm::normalize(glm::cross(y, z));
    glm::mat4 frame(1.0f);
    frame[0] = glm::vec4(x, 0.0f);
    frame[1] = glm::vec4(y, 0.0f);
    frame[2] = glm::vec4(glm::cross(x, y), 0.0f);
    g.rotationDegrees = degreesOf(frame);
    return g;
}

} // namespace

bool EditorModule::assetStep(const std::string& step, const std::string& arg) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models || !m_hasSelection || m_selected.kind != Kind::Model) return false;
    std::string key;
    const interact::Entry* found = scripts->interactionsOf(m_selected.id, &key);
    if (key.empty()) return false;
    interact::Entry next = found ? *found : interact::Entry{};
    if (step == "forward" || step == "up") {
        glm::vec3 dir(0.0f);
        for (const Axis& a : kAxes)
            if (arg.size() == 2 && std::toupper(static_cast<unsigned char>(arg[1])) == a.name[1] && arg[0] == a.name[0]) dir = a.dir;
        (step == "forward" ? next.forward : next.up) = dir;
    } else if (step == "addGrip") {
        glm::vec3 lo, hi;
        if (!ownBounds(*models, m_selected.id, lo, hi)) return false;
        next.shapes.push_back(newGrip(next, lo, hi));
        m_interShape = next.shapes.back().name;
        m_interShapeOf = m_selected.id;
    } else if (step == "addCollider") {
        glm::vec3 lo, hi;
        if (!ownBounds(*models, m_selected.id, lo, hi)) return false;
        interact::Shape body;
        body.kind = interact::ShapeKind::Body;
        body.name = next.uniqueName(interact::defaultName(body.kind));
        interact::placeDefault(body, lo, hi, !models->boneWorld(m_selected.id).empty());
        next.shapes.push_back(body);
        m_interShape = body.name;
        m_interShapeOf = m_selected.id;
    } else {
        return false;
    }
    const interact::Entry before = found ? *found : interact::Entry{};
    scripts->interactions().put(key, next);
    m_interactDirty = true;
    auto apply = [this, key](const interact::Entry& e) {
        if (auto* s = m_app->getModule<ScriptModule>()) {
            s->interactions().put(key, e);
            m_interactDirty = true;
        }
    };
    m_undo.push({ key + ": " + step, [apply, before] { apply(before); }, [apply, next] { apply(next); } });
    if (step == "addGrip") frameSmallGrip(m_interShape); // a small item fills the view, so the ghost hand can be seen
    return true;
}

void EditorModule::assetPanel() {
    if (!m_showAsset) return;
    const std::string title = std::string(ui::utf8(tb::Package).s) + "  Asset" + editor_windows::kAsset;
    if (!gui::begin(title.c_str(), &m_showAsset)) {
        gui::end();
        return;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (scripts && models && (!m_hasSelection || m_selected.kind != Kind::Model) && (!m_assetPicked.empty() || !m_assetPickedPath.empty())) {
        // An asset picked in the list that is not in the scene (E10): its picture, and one click puts a copy down and picks
        // it, so its axes, grips and use are set here on the model itself. A model file picked in Project is shown too,
        // turning with the mouse (G547).
        ui::heading(tb::Package, m_assetPicked.empty() ? std::filesystem::path(m_assetPickedPath).filename().string().c_str() : m_assetPicked.c_str());
        if (auto* thumbs = m_app->getModule<ThumbnailModule>()) {
            const AssetCatalog* cat = scripts->catalogIfReady();
            const CatalogAsset* a = nullptr;
            if (cat)
                for (const CatalogAsset& c : cat->assets)
                    if (c.pack == m_assetPickedPack && std::filesystem::path(c.path).lexically_normal().generic_string() == m_assetPickedPath) a = &c;
            if (a) {
                const ThumbnailModule::View v = thumbs->get(a->path, a->pack, [cat, a] { return packLoadOptions(*cat, *a); });
                const float side = std::min(gui::contentRegionAvail().x, gui::fontSize() * 16.0f);
                if (v.state == ThumbnailModule::State::Ready && v.texture)
                    gui::image(gui::TextureId(v.texture), glm::vec2(side, side), glm::vec2(v.uv0.x, v.uv0.y), glm::vec2(v.uv1.x, v.uv1.y));
            } else if (!m_assetPickedPath.empty()) {
                turnPreview(m_assetPickedPath, [] { return ModelLoadOptions{}; }, 16.0f);
            }
        }
        if (m_assetPicked.empty()) {
            ui::hint("An animation file: give its clips to a character in the Animation view. Its body is shown here, it is not placed as a prop.");
            gui::end();
            return;
        }
        if (ui::button(tb::Plus, "Put one in the scene to set it up",
                       "Places a copy in the middle of the view and picks it: then its forward and up, the grips where a hand holds it "
                       "and what it is for are set here, on the model. Ctrl+Z takes it away again; the settings stay with the model."))
            placeAtViewCentre(m_assetPicked);
        gui::end();
        return;
    }
    if (!scripts || !models || !m_hasSelection || m_selected.kind != Kind::Model) {
        ui::emptyState(tb::Package, "No model picked.",
                       "Click one in the scene or the scene tree, or drag one in from the assets on the left (double-clicking a model in the "
                       "Scene view brings you here). Its axes then show as arrows, and this panel sets which way it points, where a hand "
                       "holds it and what it is for.");
        gui::end();
        return;
    }
    const uint32_t id = m_selected.id;
    const float fs = gui::fontSize();
    std::string key;
    const interact::Entry* found = scripts->interactionsOf(id, &key);
    const interact::Entry cur = found ? *found : interact::Entry{};
    glm::vec3 lo(0.0f), hi(0.0f);
    ownBounds(*models, id, lo, hi);
    const glm::vec3 size = hi - lo;

    // What it is: the file, the size, the definition it reads (docs/editor-ui-guidelines.md: label and value
    // columns, the whole width, two columns when wide).
    ui::beginSplit("##assetSplit", 20.0f, 0.45f);
    if (ui::section(tb::Package, m_selected.label.c_str(), true, "The picked model: its file, its size and the definition it reads.")) {
        const std::string file = models->modelPath(models->instanceModel(id));
        if (ui::beginProps("##assetWhat")) {
            ui::prop("File", "The model file this copy is drawn from.");
            gui::textWrapped("%s", file.empty() ? "(made in code)" : file.c_str());
            ui::prop("Size", "Its box in its own axes: x, y, z.");
            gui::textWrapped("%.2f x %.2f x %.2f m", double(size.x), double(size.y), double(size.z));
            ui::prop("Definition", "Where what it is for is kept: a key in the interactions file.");
            if (key.empty()) gui::textWrapped("none: its file is in neither a pack nor the game's folder, so nothing can be kept for it");
            else gui::textWrapped("\"%s\" in %s%s", key.c_str(), scripts->interactions().file().filename().string().c_str(), m_interactDirty ? " (not saved)" : "");
            if (!cur.tags.empty()) {
                std::string tags;
                for (const std::string& t : cur.tags) tags += (tags.empty() ? "" : ", ") + t;
                ui::prop("Tags", "What the game's rules know it as.");
                gui::textWrapped("%s", tags.c_str());
            }
            ui::endProps();
        }
        hintsBar(m_selected); // "This weapon has no grip" and the like, each with its one-click fix
        if (ui::button(tb::Palette, "Edit materials", "Opens the Material Editor on this model's materials: colour, metal, roughness, glow, maps "
                                                      "and what it is made of, live on every copy; Save keeps it beside the model file."))
            editMaterialsOf(models->instanceModel(id), 0);
        ui::endSection();
    }
    if (key.empty()) {
        ui::endSplit();
        gui::end();
        return;
    }
    ui::splitNext();
    auto change = [this, scripts, key, cur](const interact::Entry& after, const char* what) {
        scripts->interactions().put(key, after);
        m_interactDirty = true;
        m_undo.push({ key + ": " + what,
                      [this, cur, key] {
                          if (auto* s = m_app->getModule<ScriptModule>()) s->interactions().put(key, cur);
                          m_interactDirty = true;
                      },
                      [this, after, key] {
                          if (auto* s = m_app->getModule<ScriptModule>()) s->interactions().put(key, after);
                          m_interactDirty = true;
                      } });
    };

    // Which way it points, and its top: one click each. The scene draws the arrows with these names.
    const bool pointsOpen = ui::section(tb::ArrowRight, "Which way it points", true, "Its forward and its top in its own axes; the scene draws them as arrows.");
    const bool pointsProps = pointsOpen && ui::beginProps("##assetAxes");
    auto axisRow = [&](const char* label, const glm::vec3& now, bool forward, const char* why) {
        if (!pointsProps) return;
        ui::prop(label, why);
        gui::pushId(label); // the row too: Up's +X and Forward's +X are two buttons (b41: the Up row clicked Forward's ids)
        for (const Axis& a : kAxes) {
            gui::pushId(a.name);
            bool on = glm::length(now - a.dir) < 1e-3f;
            const uint32_t hue = ui::colour(std::abs(a.dir.x) > 0.5f ? ui::Colour::Bad : std::abs(a.dir.y) > 0.5f ? ui::Colour::Good : ui::Colour::Info);
            gui::pushStyleColor(gui::StyleColor::Text, on ? gui::colorU32(gui::StyleColor::Text) : hue);
            if (gui::selectable(a.name, on, 0, glm::vec2(fs * 1.8f, 0.0f))) {
                interact::Entry next = cur;
                (forward ? next.forward : next.up) = on ? glm::vec3(0.0f) : a.dir; // again: not set
                change(next, forward ? "forward" : "up");
            }
            gui::popStyleColor(); // (before the tip: its text keeps its own colour)
            ui::tip(on ? "The axis set now: click to clear it." : forward ? "It points along this axis." : "Its top is along this axis.");
            gui::popId();
            gui::sameLine();
        }
        gui::textDisabled("%s", axisName(now));
        gui::popId();
    };
    axisRow("Forward", cur.forward, true,
            "The way it points in its own axes: a sword's blade tip, a gun's muzzle, a car's nose. The scene shows the model's X (red), Y (green) "
            "and Z (blue) arrows; pick the one along the blade or barrel. Click it again to clear (code then guesses).");
    axisRow("Up", cur.up, false, "Its top in its own axes: the gun's sights, the sword's edge that faces up when held. Usually +Y.");
    if (pointsProps) ui::endProps();
    if (pointsOpen) ui::endSection();

    // Grips: where a hand holds it. The first grab point is what a held weapon uses (combat, the player's hold).
    const bool gripsOpen = ui::section(tb::Target, "Where a hand holds it", true, "Grab points: where a hand holds it. The first is the one a held weapon uses.");
    int grips = 0;
    if (gripsOpen) {
    for (const interact::Shape& s : cur.shapes) {
        if (s.kind != interact::ShapeKind::Grab) continue;
        ++grips;
        gui::pushId(s.name.c_str());
        bool flip = false, quarter = false;
        const bool picked = m_interShape == s.name && m_interShapeOf == id;
        if (ui::selectable(tb::Target, s.name.c_str(), picked,
                           "Pick it: the gizmo in the scene moves and turns it (the ghost hand shows the hold). The first grip is the one a held weapon uses."))
            pickInteractShape(picked ? std::string() : s.name);
        // The buttons and where it is go on their own line under the name: the picked row spans the whole width, so on its
        // line it lay over Flip and Turn (b41 mouse test: they could not be clicked, and the numbers drew over the name).
        gui::indent();
        if (ui::iconButton(tb::ArrowsExchange, "##flip", "Flip the hold", "Turns the hand round 180 degrees along the palm: a weapon held back to front points the right way."))
            flip = true;
        gui::sameLine();
        if (ui::iconButton(tb::RotateClockwise, "##turn", "Turn 90 degrees", "Turns the hold a quarter round the handle."))
            quarter = true;
        gui::sameLine();
        gui::textDisabled("at %.2f %.2f %.2f m, turned %.0f %.0f %.0f", double(s.position.x), double(s.position.y), double(s.position.z),
                            double(s.rotationDegrees.x), double(s.rotationDegrees.y), double(s.rotationDegrees.z));
        auto turn = [&](const glm::vec3& axis, float degrees, const char* what) {
            interact::Entry next = cur;
            const int i = next.find(s.name);
            if (i < 0) return;
            interact::Shape& sh = next.shapes[size_t(i)];
            const glm::mat4 turned = sh.local() * glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis);
            sh.rotationDegrees = degreesOf(turned);
            change(next, what);
        };
        gui::unindent();
        if (flip) turn(glm::vec3(0, 0, 1), 180.0f, "flip grip");
        if (quarter) turn(glm::vec3(0, 1, 0), 90.0f, "turn grip");
        gui::popId();
    }
    if (grips == 0) ui::hint("No grip added: a hand would hold it by its middle.");
    if (ui::button(tb::Plus, "Add grip", "A grab point with a power grip, along the forward axis (or the model's longest one) near its back end; the gizmo picks it to move.")) {
        interact::Entry next = cur;
        const interact::Shape g = newGrip(next, lo, hi);
        next.shapes.push_back(g);
        change(next, "add grip");
        pickInteractShape(g.name);
    }
    gui::sameLine();
    gui::beginDisabled(!m_interactDirty);
    if (ui::button(tb::DeviceFloppy, "Save", "Write interactions.json (Ctrl+S in the Scene view saves it too)."))
        saveInteractions();
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::Target, "Frame", "Fly the camera to it so it fills the view (F).")) frameSelection();
    ui::hint("Tags, sit areas and use zones: the Interactions section of the Inspector on the right.");
    ui::endSection();
    }
    // E10 (Kees 2026-12-04: "how do you make a character grab an interactable item?"): see it in a hand, here.
    if (ui::section(tb::HandGrab, "See it held", true, "A body holding it: the Animation Studio's copy, or the game's own player.")) {
        gui::beginDisabled(key.empty());
        if (ui::button(tb::HandGrab, "Hold it in Animation Studio",
                       "Opens the Animation Studio's Holding tab with this in the copy's hand (stage a character there first): pose the arm, "
                       "how it is carried at rest and where it hangs when stowed."))
            studioHoldAsset(key, false);
        gui::sameLine();
        if (ui::button(tb::Walk, "Try on the player", "The game's player takes it now (player.hold, on its first grip), as the game would."))
            studioHoldAsset(key, true);
        gui::endDisabled();
        if (key.empty()) ui::hint("Make it a prefab or a pack asset first: a hold is kept with its asset.");
        // G293: any character in the scene, not only the player (the inspector holding a clipboard).
        ui::hint("A character in the scene holds it: drag a copy onto the character in the Scene tree, then pick a hand under Inspector > "
                 "Model > Held in (models.hold from a script). The grip above sets how the hand holds it.");
        ui::endSection();
    }
    ui::endSplit();
    gui::end();
}

void EditorModule::assetOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (m_view != Workspace::Assets || !m_hasSelection || m_selected.kind != Kind::Model || !m_app) return;
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models) return;
    glm::vec3 lo, hi;
    if (!ownBounds(*models, m_selected.id, lo, hi)) return;
    const interact::Entry* e = scripts ? scripts->interactionsOf(m_selected.id) : nullptr;
    const glm::mat4 at = models->transform(m_selected.id);
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float reach = std::max(glm::length(hi - lo) * 0.6f, 0.15f);
    const float fs = gui::fontSize();
    // The model's own X, Y and Z from its middle, coloured red, green, blue, each named; the forward and the up
    // it is set to say so.
    struct A {
        glm::vec3 dir;
        ui::Colour hue;
        const char* name;
    };
    const A axes[] = { { { 1, 0, 0 }, ui::Colour::Bad, "X" }, { { 0, 1, 0 }, ui::Colour::Good, "Y" }, { { 0, 0, 1 }, ui::Colour::Info, "Z" } };
    glm::vec2 c;
    if (!editor::projectPoint(viewProj, rect, glm::vec3(at * glm::vec4(centre, 1.0f)), c)) return;
    for (const A& a : axes)
        for (int sign = 1; sign >= -1; sign -= 2) {
            const glm::vec3 dir = a.dir * float(sign);
            glm::vec2 tip;
            if (!editor::projectPoint(viewProj, rect, glm::vec3(at * glm::vec4(centre + dir * reach * (sign > 0 ? 1.0f : 0.45f), 1.0f)), tip)) continue;
            const uint32_t col = ui::colour(a.hue, sign > 0 ? 1.0f : 0.45f);
            dl.addLine(glm::vec2(c.x, c.y), glm::vec2(tip.x, tip.y), col, sign > 0 ? 3.0f : 1.5f);
            std::string label = std::string(sign > 0 ? "+" : "-") + a.name;
            if (e && glm::length(e->forward - dir) < 1e-3f) label += "  FORWARD";
            if (e && glm::length(e->up - dir) < 1e-3f) label += "  UP";
            if (sign > 0) {
                const glm::vec2 d = glm::length(tip - c) > 1.0f ? glm::normalize(tip - c) : glm::vec2(1, 0);
                const glm::vec2 side(-d.y, d.x);
                const float h = fs * 0.55f;
                dl.addTriangleFilled(glm::vec2(tip.x + d.x * h, tip.y + d.y * h), glm::vec2(tip.x + side.x * h * 0.5f, tip.y + side.y * h * 0.5f),
                                      glm::vec2(tip.x - side.x * h * 0.5f, tip.y - side.y * h * 0.5f), col);
            }
            if (sign > 0 || label.size() > 2) {
                const glm::vec2 size = gui::calcTextSize(label.c_str());
                const glm::vec2 p(tip.x + 6.0f, tip.y - size.y * 0.5f);
                dl.addRectFilled(glm::vec2(p.x - 3.0f, p.y - 1.0f), glm::vec2(p.x + size.x + 3.0f, p.y + size.y + 1.0f), ui::colour(ui::Colour::Night, 0.8f), 3.0f);
                dl.addText(p, col, label.c_str());
            }
        }
    dl.addCircleFilled(glm::vec2(c.x, c.y), fs * 0.2f, ui::colour(ui::Colour::Mist));
}

} // namespace khy
