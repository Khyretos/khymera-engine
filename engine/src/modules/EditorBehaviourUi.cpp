// The editor's Behaviour panel (task 65, docs/EDITOR.md "The Behaviour panel"): the behaviour trees a game's scripts made
// with bt.create (docs/AI.md "Behaviour trees"), drawn as nodes with their live state: each box is a node (its type,
// name and detail) coloured by what it last answered (green success, red failure, amber running, grey not run yet). The
// tree can be paused and stepped one tick at a time, a node can be renamed, and the blackboard its nodes share can be
// read and changed live. Every change is an undo step. The structure itself is written in the script (a leaf is a Lua
// function and cannot be drawn as data), so the panel shows it and the script changes it.
//
// Test hooks (nobody has to click): KHY_EDITOR_BEHAVIOUR=<id> opens the panel on that tree;
// KHY_EDITOR_BEHAVIOUR_STEPS=step,step,... runs one step every 15 frames: select:1.2 (child numbers from the root),
// rename:1.2:name, set:key:value (a number, true, false or text), erase:key, freeze, thaw, step, copy, fit, undo, redo.
//
// Learned from, written anew: M. Colledanchise and P. Ogren, "Behavior Trees in Robotics and AI: An Introduction" (CRC Press,
// 2018, arXiv:1709.00084), for what a node's success, failure and running mean.
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/ScriptBehavior.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using ai::BtNode;
using ai::BtStatus;
using ai::Blackboard;

namespace {

constexpr float kNodeW = 168.0f, kNodeH = 46.0f, kGapX = 46.0f, kGapY = 14.0f;

struct Placed {
    const BtNode* node = nullptr;
    std::vector<int> path;
    glm::vec2 pos{ 0.0f }; // top-left, canvas units
    int parent = -1;       // index in the list
};

// Lays the tree out left to right: depth is the column, leaves take a row each and a parent sits between its children.
float place(const BtNode& n, int depth, std::vector<int>& path, int parent, float& nextRow, std::vector<Placed>& out) {
    const int me = int(out.size());
    out.push_back({});
    out[size_t(me)].node = &n;
    out[size_t(me)].path = path;
    out[size_t(me)].parent = parent;
    float y;
    if (n.children().empty() || out.size() > 4096) {
        y = nextRow;
        nextRow += kNodeH + kGapY;
    } else {
        float first = 0.0f, last = 0.0f;
        for (size_t i = 0; i < n.children().size(); ++i) {
            path.push_back(int(i));
            const float cy = place(*n.children()[i], depth + 1, path, me, nextRow, out);
            path.pop_back();
            if (i == 0) first = cy;
            last = cy;
        }
        y = (first + last) * 0.5f;
    }
    out[size_t(me)].pos = glm::vec2(float(depth) * (kNodeW + kGapX), y); // not a tree list: a node graph, its links are its lines
    return y;
}

uint32_t statusColour(const BtNode& n) {
    if (!n.visited()) return khy::ui::rgba(90, 92, 105, 255);
    switch (n.lastStatus()) {
    case BtStatus::Success: return khy::ui::rgba(52, 150, 84, 255);
    case BtStatus::Failure: return khy::ui::rgba(176, 62, 62, 255);
    case BtStatus::Running: return khy::ui::rgba(214, 150, 40, 255);
    }
    return khy::ui::rgba(90, 92, 105, 255);
}

BtNode* nodeAtPath(ai::BehaviorTree& t, const std::vector<int>& path) {
    BtNode* n = t.root();
    for (int i : path) {
        if (!n || i < 0 || size_t(i) >= n->children().size()) return nullptr;
        n = n->children()[size_t(i)].get();
    }
    return n;
}

// "1.2": the root's child 1, then its child 2. "root" or nothing: the root.
std::vector<int> parsePath(const std::string& s) {
    std::vector<int> out;
    if (s == "root" || s.empty()) return out;
    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, '.')) out.push_back(khy::toInt(part.c_str()));
    return out;
}

Blackboard::Value parseValue(const std::string& s) {
    if (s == "true") return true;
    if (s == "false") return false;
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if (end && *end == '\0' && !s.empty()) return d;
    return s;
}

} // namespace

bool EditorModule::showBehaviour() {
    m_showBehaviour = true;
    openView(Workspace::Graph, editor_windows::kBehaviour);
    return true;
}

ScriptBehavior* EditorModule::scriptBehaviors() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->behaviors() : nullptr;
}

// One undo step for a blackboard value (nullopt: the key is not there) or a node's name.
void EditorModule::behaviourBlackboardStep(const std::string& key, const std::optional<Blackboard::Value>& before, const std::optional<Blackboard::Value>& after) {
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    const int id = m_btId;
    auto put = [scripts, id, key](const std::optional<Blackboard::Value>& v) {
        ScriptBehavior* b = scripts ? scripts->behaviors() : nullptr;
        if (ai::BehaviorTree* t = b ? b->tree(id) : nullptr) {
            if (v) t->blackboard().put(key, *v);
            else t->blackboard().erase(key);
        }
    };
    m_undo.push({ "Blackboard: " + key, [put, before] { put(before); }, [put, after] { put(after); } });
}

// Hooks and test steps: they run every frame whatever view is up (the view only draws the panel).
void EditorModule::behaviourTick() {
    ScriptBehavior* sb = scriptBehaviors();
    // The hooks.
    if (!m_btHooksRead) {
        m_btHooksRead = true;
        if (const char* h = dev::env("KHY_EDITOR_BEHAVIOUR"); h && *h) {
            m_btHookId = khy::toInt(h);
            m_showBehaviour = true;
            m_btHookPending = true;
        }
        if (const char* h = dev::env("KHY_EDITOR_BEHAVIOUR_STEPS"); h && *h) {
            const std::string all = h;
            size_t from = 0;
            while (from <= all.size()) {
                const size_t comma = all.find(',', from);
                const std::string one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) m_btSteps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showBehaviour = true;
            m_btStepWait = 40;
        }
    }
    if (sb && !sb->ids().empty() && !sb->tree(m_btId)) {
        m_btId = m_btHookPending && sb->tree(m_btHookId) ? m_btHookId : sb->ids().front();
        m_btSel.clear();
        m_btFitted = false;
    }
    if (m_btHookPending && sb && sb->tree(m_btHookId) && m_open && ++m_btHookFrames > 20) { // (the window must exist before it can be brought forward)
        m_btHookPending = false;
        m_btId = m_btHookId;
        m_btFitted = false;
        openView(Workspace::Graph, editor_windows::kBehaviour);
    }
    // The steps.
    if (!m_btSteps.empty() && sb && m_open && sb->tree(m_btId) && m_btStepWait-- <= 0) {
        m_btStepWait = 15;
        std::vector<std::string> f;
        {
            std::stringstream ss(m_btSteps.front());
            std::string part;
            while (std::getline(ss, part, ':')) f.push_back(part);
        }
        m_btSteps.erase(m_btSteps.begin());
        openView(Workspace::Graph, editor_windows::kBehaviour);
        ai::BehaviorTree& tree = *sb->tree(m_btId);
        const std::string cmd = f.empty() ? std::string() : f[0];
        if (cmd == "select") {
            m_btSel = parsePath(f.size() > 1 ? f[1] : "root");
        } else if (cmd == "rename" && f.size() > 2) {
            const std::vector<int> path = parsePath(f[1]);
            if (nodeAtPath(tree, path)) behaviourRename(path, f[2]);
        } else if (cmd == "set" && f.size() > 2) {
            const std::optional<Blackboard::Value> before = tree.blackboard().has(f[1]) ? std::optional<Blackboard::Value>(*tree.blackboard().find(f[1])) : std::nullopt;
            const Blackboard::Value v = parseValue(f[2]);
            tree.blackboard().put(f[1], v);
            behaviourBlackboardStep(f[1], before, v);
        } else if (cmd == "erase" && f.size() > 1) {
            if (tree.blackboard().has(f[1])) {
                const Blackboard::Value before = *tree.blackboard().find(f[1]);
                tree.blackboard().erase(f[1]);
                behaviourBlackboardStep(f[1], before, std::nullopt);
            }
        } else if (cmd == "freeze") {
            sb->setFrozen(m_btId, true);
        } else if (cmd == "thaw") {
            sb->setFrozen(m_btId, false);
        } else if (cmd == "step") {
            sb->setFrozen(m_btId, true);
            sb->step(m_btId);
        } else if (cmd == "copy") {
            gui::setClipboardText(tree.describe().c_str());
            m_btMsg = "Copied the tree as text.";
        } else if (cmd == "fit") {
            m_btFitted = false;
        } else if (cmd == "undo") {
            undo();
        } else if (cmd == "redo") {
            redo();
        } else {
            log::get(name())->warn("KHY_EDITOR_BEHAVIOUR_STEPS: unknown step '{}'", cmd);
        }
    }
}

void EditorModule::behaviourPanel() {
    ScriptBehavior* sb = scriptBehaviors();
    if (!m_showBehaviour) return;
    const std::string title = std::string(ui::utf8(tb::Hierarchy2).s) + "  Behaviour" + editor_windows::kBehaviour;
    if (!gui::begin(title.c_str(), &m_showBehaviour)) {
        gui::end();
        return;
    }
    const std::vector<int> ids = sb ? sb->ids() : std::vector<int>{};
    if (ids.empty()) {
        ui::emptyState(tb::Hierarchy2, "No behaviour trees yet",
                       "A behaviour tree decides what a character does next: patrol, chase, run away. A script makes one with bt.create; "
                       "the sentry recipe has a guard that uses one, ready to copy. Once the game runs a tree, it shows here live.");
        showMeHow("bt.create");
        gui::end();
        return;
    }
    // Which tree, and the controls.
    {
        const std::string now = "#" + std::to_string(m_btId) + "  " + std::filesystem::path(sb->sourceOf(m_btId)).filename().string();
        gui::setNextItemWidth(gui::fontSize() * 16.0f);
        if (gui::beginCombo("##btpick", now.c_str())) {
            for (int id : ids)
                if (gui::selectable(("#" + std::to_string(id) + "  " + std::filesystem::path(sb->sourceOf(id)).filename().string()).c_str(), id == m_btId)) {
                    m_btId = id;
                    m_btSel.clear();
                    m_btFitted = false;
                }
            gui::endCombo();
        }
        ui::tip("The behaviour trees the game's scripts made with bt.create.");
        ai::BehaviorTree* shown = sb->tree(m_btId);
        gui::sameLine();
        const bool frozen = sb->frozen(m_btId);
        if (gui::button(frozen ? "Resume" : "Pause")) sb->setFrozen(m_btId, !frozen);
        ui::itemTip("Pause stops the tree: the script's bt.tick answers with the last answer and runs nothing, so you can read the nodes.");
        gui::sameLine();
        if (gui::button("Step")) {
            sb->setFrozen(m_btId, true);
            sb->step(m_btId);
        }
        ui::itemTip("Lets the next bt.tick through once, then pauses again.");
        gui::sameLine();
        if (gui::button("Fit")) m_btFitted = false;
        ui::itemTip("Shows the whole tree. Wheel zooms, drag pans.");
        gui::sameLine();
        if (gui::button("Copy text") && shown) {
            gui::setClipboardText(shown->describe().c_str());
            m_btMsg = "Copied the tree as text.";
        }
        ui::itemTip("The tree as indented text with each node's last answer (what bt.describe prints).");
        gui::sameLine();
        if (shown) gui::textDisabled("%s, %llu ticks%s", ai::btStatusName(shown->lastStatus()), static_cast<unsigned long long>(shown->ticks()), frozen ? ", paused" : "");
    }
    ai::BehaviorTree* tree = sb->tree(m_btId);
    if (!tree || !tree->root()) {
        gui::textDisabled("This tree is empty.");
        gui::end();
        return;
    }
    // The nodes.
    std::vector<Placed> placed;
    {
        std::vector<int> path;
        float row = 0.0f;
        place(*tree->root(), 0, path, -1, row, placed);
    }
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const Placed& p : placed) {
        lo = glm::min(lo, p.pos);
        hi = glm::max(hi, p.pos + glm::vec2(kNodeW, kNodeH));
    }
    const float boardH = std::max(80.0f, gui::contentRegionAvail().y - 150.0f);
    gui::beginChild("##btcanvas", glm::vec2(0, boardH), true, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    {
        gui::DrawList dl = gui::windowDrawList();
        const glm::vec2 p0 = gui::cursorScreenPos();
        const glm::vec2 size = gui::contentRegionAvail();
        if (!m_btFitted || m_btFitFrames < 10) {
            const float z = std::min(size.x / std::max(hi.x - lo.x + 40.0f, 1.0f), size.y / std::max(hi.y - lo.y + 40.0f, 1.0f));
            m_btZoom = std::clamp(z, 0.25f, 1.5f);
            m_btPan = glm::vec2(20.0f - lo.x, 20.0f - lo.y);
            m_btFitted = true;
            ++m_btFitFrames;
        }
        gui::invisibleButton("##btbg", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonMiddle);
        const bool hovered = gui::isItemHovered();
        const glm::vec2 mouse = gui::mousePos();
        auto toScreen = [&](const glm::vec2& c) { return glm::vec2(p0.x + (c.x + m_btPan.x) * m_btZoom, p0.y + (c.y + m_btPan.y) * m_btZoom); };
        if (hovered && gui::mouseWheel() != 0.0f) {
            const glm::vec2 before((mouse.x - p0.x) / m_btZoom - m_btPan.x, (mouse.y - p0.y) / m_btZoom - m_btPan.y);
            m_btZoom = std::clamp(m_btZoom * (gui::mouseWheel() > 0 ? 1.12f : 1.0f / 1.12f), 0.15f, 3.0f);
            m_btPan = glm::vec2((mouse.x - p0.x) / m_btZoom - before.x, (mouse.y - p0.y) / m_btZoom - before.y);
        }
        if (gui::isItemActive() && gui::isMouseDragging(khy::MouseButton::Left, 3.0f)) {
            m_btPan += glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y) / m_btZoom;
        } else if (hovered && gui::isMouseDragging(khy::MouseButton::Middle)) {
            m_btPan += glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y) / m_btZoom;
        }
        dl.pushClipRect(p0, glm::vec2(p0.x + size.x, p0.y + size.y), true);
        // Lines first.
        for (const Placed& p : placed) {
            if (p.parent < 0) continue;
            const Placed& par = placed[size_t(p.parent)];
            const glm::vec2 a = toScreen(par.pos + glm::vec2(kNodeW, kNodeH * 0.5f)), b = toScreen(p.pos + glm::vec2(0.0f, kNodeH * 0.5f));
            const float dx = (b.x - a.x) * 0.5f;
            const uint32_t col = p.node->visited() ? statusColour(*p.node) : khy::ui::rgba(120, 122, 135, 160);
            dl.addBezierCubic(a, glm::vec2(a.x + dx, a.y), glm::vec2(b.x - dx, b.y), b, col, p.node->lastStatus() == BtStatus::Running && p.node->visited() ? 3.0f : 1.5f);
        }
        bool clickedNode = false;
        const bool click = gui::isMouseReleased(khy::MouseButton::Left) && hovered && !gui::isMouseDragging(khy::MouseButton::Left, 3.0f);
        for (const Placed& p : placed) {
            const glm::vec2 a = toScreen(p.pos), b = toScreen(p.pos + glm::vec2(kNodeW, kNodeH));
            if (b.x < p0.x || a.x > p0.x + size.x || b.y < p0.y || a.y > p0.y + size.y) continue;
            const bool sel = p.path == m_btSel;
            dl.addRectFilled(a, b, khy::ui::rgba(32, 30, 44, 255), 6.0f * m_btZoom);
            dl.addRectFilled(a, glm::vec2(a.x + 7.0f * m_btZoom, b.y), statusColour(*p.node), 4.0f * m_btZoom);
            dl.addRect(a, b, sel ? khy::ui::rgba(255, 255, 255, 255) : statusColour(*p.node), 6.0f * m_btZoom, sel ? 3.0f : 1.5f);
            if (m_btZoom > 0.3f) {
                const float fs = gui::fontSize() * std::min(m_btZoom, 1.2f);
                gui::Font* font = gui::font();
                std::string head = p.node->type();
                const std::string det = p.node->detail();
                if (!det.empty()) head += "  " + det;
                dl.addText(font, fs, glm::vec2(a.x + 12.0f * m_btZoom, a.y + 5.0f * m_btZoom), khy::ui::rgba(255, 255, 255, 235), head.c_str());
                const std::string sub = p.node->name().empty() ? std::string(p.node->visited() ? ai::btStatusName(p.node->lastStatus()) : "not run") : p.node->name();
                dl.addText(font, fs * 0.9f, glm::vec2(a.x + 12.0f * m_btZoom, a.y + 25.0f * m_btZoom), khy::ui::rgba(200, 200, 215, 200), sub.c_str());
            }
            if (click && mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y) {
                m_btSel = p.path;
                clickedNode = true;
            }
        }
        if (click && !clickedNode) m_btSel.clear();
        dl.popClipRect();
    }
    gui::endChild();

    // The selected node.
    BtNode* sel = nodeAtPath(*tree, m_btSel);
    if (!sel) {
        m_btSel.clear();
        sel = tree->root();
    }
    gui::textDisabled("%s", m_btSel.empty() ? "root" : "node");
    gui::sameLine();
    gui::text("%s%s%s", sel->type().c_str(), sel->detail().empty() ? "" : "  ", sel->detail().c_str());
    gui::sameLine();
    ui::hintf("last answer: %s, ticks: %llu, children: %zu", sel->visited() ? ai::btStatusName(sel->lastStatus()) : "not run",
                        static_cast<unsigned long long>(sel->ticks()), sel->children().size());
    {
        char name[96];
        std::snprintf(name, sizeof(name), "%s", sel->name().c_str());
        gui::setNextItemWidth(gui::fontSize() * 14.5f);
        const std::string before = sel->name();
        ui::fieldLabel("Name");
        if (gui::inputText("##name", name, sizeof(name))) sel->setName(name);
        if (gui::isItemDeactivatedAfterEdit() && before != sel->name()) {
            // The undo step is made when the field is let go.
            const std::vector<int> path = m_btSel;
            ScriptModule* scripts = m_app->getModule<ScriptModule>();
            const int id = m_btId;
            const std::string after = sel->name();
            auto put = [scripts, id, path](const std::string& v) {
                ScriptBehavior* b = scripts ? scripts->behaviors() : nullptr;
                ai::BehaviorTree* t = b ? b->tree(id) : nullptr;
                if (BtNode* n = t ? nodeAtPath(*t, path) : nullptr) n->setName(v);
            };
            m_undo.push({ "Rename node", [put, before] { put(before); }, [put, after] { put(after); } });
        }
        ui::itemTip("A name for the node, for this panel and the logs.");
    }
    // The blackboard.
    gui::separator();
    gui::textDisabled("Blackboard (what the nodes share)");
    Blackboard& bb = tree->blackboard();
    for (const std::string& key : bb.keys()) {
        const Blackboard::Value* cur = bb.find(key);
        if (!cur) continue;
        gui::pushId(key.c_str());
        gui::setNextItemWidth(gui::fontSize() * 4.5f);
        gui::textUnformatted(key.c_str());
        gui::sameLine(110.0f);
        Blackboard::Value value = *cur;
        bool changed = false;
        gui::setNextItemWidth(gui::fontSize() * 14.5f);
        if (auto* b = std::get_if<bool>(&value)) changed = gui::checkbox("##v", b);
        else if (auto* d = std::get_if<double>(&value)) changed = gui::inputDouble("##v", d, 0.0, 0.0, "%.3f", gui::InputTextFlags::EnterReturnsTrue);
        else if (auto* s = std::get_if<std::string>(&value)) {
            char buf[128];
            std::snprintf(buf, sizeof(buf), "%s", s->c_str());
            if (gui::inputText("##v", buf, sizeof(buf), gui::InputTextFlags::EnterReturnsTrue)) {
                *s = buf;
                changed = true;
            }
        } else if (auto* v = std::get_if<glm::vec3>(&value)) changed = gui::dragFloat3("##v", &v->x, 0.05f);
        if (changed) {
            const Blackboard::Value old = *cur; // before put changes it
            bb.put(key, value);
            behaviourBlackboardStep(key, old, value);
        }
        gui::sameLine();
        if (gui::smallButton("x")) {
            const Blackboard::Value before = *cur;
            bb.erase(key);
            behaviourBlackboardStep(key, before, std::nullopt);
        }
        ui::itemTip("Forget this key.");
        gui::popId();
    }
    if (bb.size() == 0) gui::textDisabled("(empty)");
    gui::setNextItemWidth(gui::fontSize() * 7.5f);
    gui::inputText("##newkey", m_btNewKey, sizeof(m_btNewKey));
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 7.5f);
    gui::inputText("##newval", m_btNewVal, sizeof(m_btNewVal));
    gui::sameLine();
    if (gui::button("Set") && m_btNewKey[0]) {
        const std::string key = m_btNewKey;
        const std::optional<Blackboard::Value> before = bb.has(key) ? std::optional<Blackboard::Value>(*bb.find(key)) : std::nullopt;
        const Blackboard::Value v = parseValue(m_btNewVal);
        bb.put(key, v);
        behaviourBlackboardStep(key, before, v);
    }
    ui::itemTip("Sets (or adds) a blackboard key: a number, true, false or text.");
    if (!m_btMsg.empty()) gui::textDisabled("%s", m_btMsg.c_str());
    gui::end();
}

void EditorModule::behaviourRename(const std::vector<int>& path, const std::string& name) {
    ScriptBehavior* sb = scriptBehaviors();
    ai::BehaviorTree* t = sb ? sb->tree(m_btId) : nullptr;
    BtNode* n = t ? nodeAtPath(*t, path) : nullptr;
    if (!n) return;
    const std::string before = n->name();
    n->setName(name);
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    const int id = m_btId;
    auto put = [scripts, id, path](const std::string& v) {
        ScriptBehavior* b = scripts ? scripts->behaviors() : nullptr;
        ai::BehaviorTree* tt = b ? b->tree(id) : nullptr;
        if (BtNode* nn = tt ? nodeAtPath(*tt, path) : nullptr) nn->setName(v);
    };
    m_undo.push({ "Rename node", [put, before] { put(before); }, [put, name] { put(name); } });
}

} // namespace khy
