// Credit: see khy/Wfc.h.
// The editor's shell, phase 1 (docs/EDITOR.md "The shell"): the VS Code
// layout around the running game. The menu bar, the activity bar on the
// left, the side bar (the scene tree in the Godot look, the game's files,
// search, the systems), the tabs and toolbar over the scene view, the
// inspector (EditorModule.cpp), Problems and Output in the bottom panel, the
// status bar, and the command palette.

#include "khy/Isolation.h"
#include "khy/BuildCommit.h"
#include "khy/EditorEdits.h"
#include "khy/modules/EditorModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/RuleBook.h"
#include "khy/ListStep.h"
#include "khy/Parse.h"
#include "khy/Platform.h"
#include "khy/modules/UiModule.h"

#include "EditorCode.h"
#include "EditorWindows.h"
#include "../ProjectList.h"

#include "khy/Application.h"
#include "DebugUi.h"
#include "khy/DevTools.h"
#include "khy/EditorGraph.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorIconNames.h"
#include "khy/EditorShell.h"
#include "khy/Branding.h"
#include "khy/EditorUi.h"
#include "khy/UiProbe.h"
#include "khy/GameManifest.h"
#include "khy/RuntimeFolder.h"
#include "khy/Log.h"
#include "khy/ProjectHealth.h"
#include "khy/ProjectRegistry.h"
#include "khy/ProjectHistory.h"
#include "khy/Window.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#ifndef KHY_VERSION_NAME // engine/CMakeLists.txt sets both
#define KHY_VERSION_NAME "dev"
#endif

#include <algorithm>
#include <chrono>
#include <deque>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <unordered_map>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace nf = ui::icons::nf;
using namespace editor_windows;
using Kind = EditorModule::Item::Kind;

namespace {

// The guide lines of every tree (Scene, Project, bones, states): ui::treeLineColour, white as the text, not violet on
// the violet panels (Kees 2026-11-29: "purple on purple doesn't work... make those lines white").
using ui::treeLineColour;

// A tree row's fold arrow with its point on the guide line's pixel column `lineX` (the line drawn by ui::line at a
// whole x fills the pixel from lineX to lineX + 1): ImGui's arrow shape, centred on lineX + 0.5 so the point and the
// line meet (Kees 2026-11-29: "the point of the arrow is not aligned with the line").
void treeArrow(gui::DrawList dl, float lineX, float midY, float fs, bool open, uint32_t colour) {
    const float r = fs * 0.4f;
    const glm::vec2 c(lineX + 0.5f, midY);
    if (open)
        dl.addTriangleFilled(c + glm::vec2(0.0f, 0.75f * r), c + glm::vec2(-0.866f * r, -0.75f * r), c + glm::vec2(0.866f * r, -0.75f * r), colour);
    else
        dl.addTriangleFilled(c + glm::vec2(0.75f * r, 0.0f), c + glm::vec2(-0.75f * r, 0.866f * r), c + glm::vec2(-0.75f * r, -0.866f * r), colour);
}

std::string lowerCase(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }


// One hue per kind (docs/EDITOR.md "Colours"), none of them a status colour.
ui::Colour kindHue(Kind k) {
    switch (k) {
    case Kind::Camera: return ui::Colour::Magenta;
    case Kind::Look: return ui::Colour::Cyan;
    case Kind::Light: return ui::Colour::Orange;
    case Kind::Model: return ui::Colour::Periwinkle;
    case Kind::Body: return ui::Colour::Teal;
    case Kind::Probes: return ui::Colour::Lime;
    case Kind::Portal: return ui::Colour::Lime;
    case Kind::Effect: return ui::Colour::Magenta;
    case Kind::Particles: return ui::Colour::Lilac;
    case Kind::Sound: return ui::Colour::Cyan;
    case Kind::Script: return ui::Colour::Orange;
    case Kind::Event: return ui::Colour::Periwinkle;
    case Kind::Mesh: return ui::Colour::Teal;
    case Kind::Soft: return ui::Colour::Lime;
    case Kind::Module: return ui::Colour::Slate;
    }
    return ui::Colour::Slate;
}
uint32_t kindColour(Kind k) { return ui::colour(kindHue(k)); }

// Draws the widgets inside in one icon colour (ui::pushIconTint), popped at the end of the scope.
struct Tint {
    explicit Tint(ui::Colour c) { ui::pushIconTint(ui::colour(c)); }
    ~Tint() { ui::popIconTint(); }
    Tint(const Tint&) = delete;
    Tint& operator=(const Tint&) = delete;
};

// A group's icon by the name saved in editor_placed.json: any Tabler icon name (khy/EditorIconNames.h).
std::optional<ui::Icon> groupIconByName(const std::string& name) { return name.empty() ? std::nullopt : ui::iconByName(name); }

const char* kindGroup(Kind k) {
    switch (k) {
    case Kind::Camera: return "Camera";
    case Kind::Look: return "Environment";
    case Kind::Light: return "Lights";
    case Kind::Model: return "Models";
    case Kind::Body: return "Physics bodies";
    case Kind::Probes: return "Light probes";
    case Kind::Portal: return "Light portals";
    case Kind::Effect: return "Effects";
    case Kind::Particles: return "Particle pools";
    case Kind::Sound: return "Sounds";
    case Kind::Script: return "Scripts";
    case Kind::Event: return "Events";
    case Kind::Mesh: return "Meshes";
    case Kind::Soft: return "Soft and breakable";
    case Kind::Module: return "Modules";
    }
    return "";
}

const char* kindExplain(Kind k) {
    switch (k) {
    case Kind::Camera: return "The view the game draws from. Its values show in the inspector.";
    case Kind::Look: return "The mood: sky, sun, fill light, fog and exposure. Edits save into the game's own moods/ folder.";
    case Kind::Light: return "A light in the scene: the sun, lights a script placed, or lights the game's code made. Script lights save their edits.";
    case Kind::Model: return "A model instance in the world. Models a script placed keep their edits when saved (editor_placed.json).";
    case Kind::Body: return "A physics body (Jolt): static, kinematic or dynamic. Its friction, bounce, material and layer change live in the Inspector; View source opens the line that made it.";
    case Kind::Probes: return "The light probe grid that carries bounced light (GI) through the scene.";
    case Kind::Portal: return "An opening (window, door) that lets sky light into a room for the probes.";
    case Kind::Effect:
        return "A particle effect playing now: green emits until the game stops it, amber plays once, grey has stopped and its last particles are still in the air. "
               "Pick one to see where it is and when it is done, move it, change its layers live, or play it again.";
    case Kind::Particles: return "A pool of particles a module made: how many are in the air and where (the box). Effects play into it.";
    case Kind::Sound: return "A sound playing now: its file, where it plays from, how loud it reaches you, how far through it is. Move it or stop it to listen.";
    case Kind::Script: return "A Lua script of the game: what it made, the events it listens to and its timers, with their lines. Open it to change it; it reloads by itself.";
    case Kind::Event: return "A hook event: what it means, how many times it ran, and which scripts listen to it (file and line).";
    case Kind::Soft:
        return "A soft or breakable object (FEMFX): what it is made of, how many pieces it broke into, whether it is asleep; kick it or put it "
               "back.";
    case Kind::Mesh:
        return "A mesh or a batch of balls a module builds and draws itself (cloth, water, a melting block, terrain): who draws it, how, where "
               "and how big.";
    case Kind::Module: return "An engine or game module: a system with its own update and, often, its own developer panel.";
    }
    return "";
}

// A kind's heading in the scene tree (b43 crawl: "Models" only said what one model is): what is in it and how to add one.
std::string kindGroupExplain(Kind k) {
    switch (k) {
    case Kind::Model:
        return "Every model in the world. To add one: + Add at the top of this list (a cube, a sphere, a light...), or drag a model file from "
               "the Project panel or the Assets view into the scene view. Click one to pick it and change it in the Inspector; F2 renames it.";
    case Kind::Light: return "Every light in the scene. To add one: + Add > Light at the top of this list. Click one to change its colour and strength.";
    case Kind::Body:
        return "Everything physics moves or bumps into. To give a model a body: pick it, then + Add component > Rigid body in the Inspector "
               "(a collider alone makes a wall that never moves).";
    case Kind::Sound: return "The sounds playing now. A script plays one with audio.play; + Add component > Sound in the Inspector plays one from a model.";
    case Kind::Script: return "The game's Lua scripts. Double-click one in the Project panel to open it in the Code view; it reloads when you save.";
    default: break;
    }
    return std::string("All of them, grouped. ") + kindExplain(k);
}

// Whether a status-bar or toolbar item was clicked, as a borderless button. `readOut` (U3 G94): it only shows
// something (the frame rate, the renderer): drawn the same but as plain space, so it never lights up under the
// mouse or looks clickable; its tooltip still explains it.
// `onPress`: it acts on the press, not the release. A release can land off the button when the bar moves under the
// mouse (a count badge growing a digit) or the press and release fall frames apart (f6cf67b52: Pause took 2-4 presses
// after a KD start).
bool flatButton(ui::Icon icon, const char* label, const char* what, const char* explanation, uint32_t iconTint = 0, bool readOut = false,
                bool onPress = false) {
    gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
    gui::pushStyleColor(gui::StyleColor::ButtonHovered, gui::colorU32(gui::StyleColor::Text, 0.12f));
    gui::pushStyleColor(gui::StyleColor::ButtonActive, gui::colorU32(gui::StyleColor::Text, 0.2f));
    ui::pushFont(ui::fontFor(icon.set));
    const gui::Style& st = gui::style();
    const ui::Utf8 g = ui::utf8(icon);
    const float fs = gui::fontSize();
    const float iconW = icon.code ? gui::fontTextSize(gui::font(), fs, g.s).x : 0.0f;
    const char* end = gui::renderedTextEnd(label);
    const float textW = gui::calcTextSize(label, end).x;
    const float gap = (icon.code && end != label) ? st.itemInnerSpacing.x : 0.0f;
    // Its id from what it is, not from its text: a readout's text ("15.4 / 16.7 ms") changes every frame, and a press
    // that starts on one id and ends on another never counts (b37 crawl: the frame time did not open Settings).
    gui::pushId(what && *what ? what : label);
    gui::pushId(int(icon.code));
    const glm::vec2 size(iconW + gap + textW + st.framePadding.x * 2.0f, gui::frameHeight());
    bool pressed = false;
    if (readOut) gui::dummy(size);
    else {
        pressed = gui::button("##flat", size);
        if (onPress) pressed = gui::isItemActivated();
    }
    gui::popId();
    gui::popId();
    const glm::vec2 mn = gui::itemRectMin(), mx = gui::itemRectMax();
    const float y = std::round((mn.y + mx.y - fs) * 0.5f);
    gui::DrawList dl = gui::windowDrawList();
    float at = mn.x + st.framePadding.x;
    if (icon.code) {
        dl.addText(gui::font(), fs, glm::vec2(at, y), iconTint ? ui::iconColour(iconTint) : gui::colorU32(gui::StyleColor::Text), g.s);
        at += iconW + gap;
    }
    if (end != label) dl.addText(gui::font(), fs, glm::vec2(at, y), gui::colorU32(gui::StyleColor::Text), label, end);
    gui::popFont();
    gui::popStyleColor(3);
    ui::explain(what, explanation);
    return pressed;
}

// A big icon button of the activity bar, with VS Code's bar on the left of
// the active one. The active icon takes its own colour; `badge` (when not
// empty) is a count in a small pill at the corner, in `badgeColour`.
bool activityButton(ui::Icon icon, const char* id, bool active, ui::Colour hue, const char* what, const char* explanation, const char* shortcut, float side,
                    const char* badge = nullptr, ui::Colour badgeColour = ui::Colour::Bad) {
    gui::pushId(id);
    const glm::vec2 at = gui::cursorScreenPos();
    // Its name is the button's label (hidden: the icon is drawn below), so screen readers and the mouse tests
    // find "Scene", "Code", ... instead of an unnamed button (lessons gap G47).
    const std::string label = std::string(what) + "##activity";
    const bool pressed = gui::invisibleButton(label.c_str(), glm::vec2(side, side));
    const bool hovered = gui::isItemHovered();
    gui::DrawList dl = gui::windowDrawList();
    // Square, from one edge of the bar to the other, just inside its line (Kees 2026-11-27: "make it squared and align
    // with the right border"): the picked view in a soft orange, no side bar.
    const glm::vec2 lo(at.x + 1.0f, at.y), hi(at.x + side - 1.0f, at.y + side);
    if (active) {
        dl.addRectFilled(lo, hi, ui::colour(ui::Colour::Orange, 0.28f));
    } else if (hovered) {
        // Under the mouse: a faint square behind the icon and a hand pointer, so it reads as a button (b43 crawl: only the
        // icon's grey got a little lighter).
        dl.addRectFilled(lo, hi, ui::colour(ui::Colour::Orange, 0.10f));
        gui::setMouseCursor(gui::Cursor::Hand);
    }
    // Tabler icons from the bar's own font, drawn at the size they were baked
    // at: scaling a baked glyph up blurs it.
    const bool own = icon.set == ui::IconSet::Tabler && ui::font(ui::Font::Bar) != gui::font();
    gui::Font* f = own ? ui::font(ui::Font::Bar) : ui::fontFor(icon.set);
    const float fs = own ? ui::barIconSize() : gui::fontSize();
    const ui::Utf8 g = ui::utf8(icon);
    const glm::vec2 sz = gui::fontTextSize(f, fs, g.s);
    const uint32_t tint = active ? ui::iconColour(ui::colour(hue)) : hovered ? ui::colour(ui::Colour::Mist) : ui::colour(ui::Colour::Muted);
    dl.addText(f, fs, glm::vec2(std::round(at.x + (side - sz.x) * 0.5f), std::round(at.y + (side - sz.y) * 0.5f)), tint, g.s);
    if (badge && *badge) {
        const float bfs = std::round(gui::fontSize() * 0.75f);
        const glm::vec2 tsz = gui::fontTextSize(gui::font(), bfs, badge);
        const float h = bfs + 2.0f, w = std::max(h, tsz.x + bfs * 0.6f);
        const glm::vec2 bmin(at.x + side - w - side * 0.1f, at.y + side - h - side * 0.12f);
        dl.addRectFilled(bmin, glm::vec2(bmin.x + w, bmin.y + h), ui::colour(badgeColour), h * 0.5f);
        dl.addText(gui::font(), bfs, glm::vec2(std::round(bmin.x + (w - tsz.x) * 0.5f), std::round(bmin.y + 1.0f)), ui::colour(ui::Colour::Night), badge);
    }
    ui::tipIcon(icon);
    ui::explain(what, explanation, shortcut);
    gui::popId();
    return pressed;
}

// The files of the game's folder (khy/EditorShell.h FolderList): read once per folder, again when the editor wrote
// files or a folder changed on disk.
using FileRow = editor::FolderList::Row;
editor::FolderList& fileList() {
    static editor::FolderList list;
    return list;
}
const std::vector<FileRow>& listFolder(const std::string& dir) { return fileList().rows(dir); }

ui::Icon fileIcon(const FileRow& f, bool open) {
    if (f.folder) return open ? tb::FolderOpen : tb::Folder;
    const std::string ext = lowerCase(std::filesystem::path(f.name).extension().string());
    if (ext == ".lua") return nf::SetiLua;
    if (ext == ".json" || ext == ".kkb") return tb::Json;
    if (ext == ".yaml" || ext == ".yml") return nf::SetiYml;
    if (ext == ".md") return nf::SetiMarkdown;
    if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".cc") return nf::SetiCpp;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".ktx2" || ext == ".hdr" || ext == ".exr" || ext == ".tga") return nf::SetiImage;
    if (ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac") return nf::SetiAudio;
    if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj" || ext == ".vrm") return tb::Package;
    if (ext == ".webm" || ext == ".mp4" || ext == ".mkv" || ext == ".mov" || ext == ".avi" || ext == ".ogv" || ext == ".m4v") return nf::SetiVideo;
    if (ext == ".rml" || ext == ".html") return nf::SetiHtml;
    if (ext == ".rcss" || ext == ".css") return nf::SetiCss;
    if (ext == ".ttf" || ext == ".otf") return nf::SetiFont;
    if (ext == ".txt" || ext == ".log") return nf::SetiText;
    if (ext == ".ini" || ext == ".cfg" || ext == ".toml") return nf::SetiConfig;
    return tb::File;
}

ui::Colour fileHue(const FileRow& f) {
    if (f.folder) return ui::Colour::Orange;
    const std::string ext = lowerCase(std::filesystem::path(f.name).extension().string());
    if (ext == ".lua" || ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".cc") return ui::Colour::Info;
    if (ext == ".json" || ext == ".kkb" || ext == ".yaml" || ext == ".yml") return ui::Colour::Lime;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".ktx2" || ext == ".hdr" || ext == ".exr" || ext == ".tga") return ui::Colour::Magenta;
    if (ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac") return ui::Colour::Teal;
    if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj" || ext == ".vrm") return ui::Colour::Periwinkle;
    if (ext == ".rml" || ext == ".html" || ext == ".rcss" || ext == ".css") return ui::Colour::Cyan;
    return ui::Colour::Slate;
}

std::string sizeText(uintmax_t bytes) {
    char buf[32];
    if (bytes >= 1024u * 1024u) std::snprintf(buf, sizeof buf, "%.1f MB", double(bytes) / (1024.0 * 1024.0));
    else if (bytes >= 1024u) std::snprintf(buf, sizeof buf, "%.1f KB", double(bytes) / 1024.0);
    else std::snprintf(buf, sizeof buf, "%u bytes", unsigned(bytes));
    return buf;
}

// The game's name: its window title ("Starter Game"), else its folder's name.
std::string gameName(Application& app) {
    // A project run by another game's program (a Lua game opened from the launcher): its own title, not the program's.
    if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project)
        if (const GameManifest m = currentProjectManifest(project); !m.title.empty()) return m.title;
    // A project opened from the launcher in the same program: its game.json's title (R9: a Blank project's root read
    // "Khymera Engine", the launcher's window title).
    if (auto* scripts = app.getModule<ScriptModule>(); scripts && !scripts->projectFolder().empty()) {
        // Read once per folder (this runs every frame), again when game.json changes (a rename in Project settings).
        static std::string folder, title;
        static std::filesystem::file_time_type stamp;
        std::error_code ec;
        const std::string now = scripts->projectFolder();
        const auto changed = std::filesystem::last_write_time(std::filesystem::path(now) / "game.json", ec);
        if (now != folder || (!ec && changed != stamp)) {
            folder = now;
            stamp = ec ? std::filesystem::file_time_type{} : changed;
            title = currentProjectManifest(now).title;
        }
        if (!title.empty()) return title;
    }
    if (const std::string& t = app.window().title(); !t.empty() && t != branding::kEngineName) {
        // "Khymera Engine - Crowds": the game's part only.
        std::string title = t;
        const std::string engine = std::string(branding::kEngineName) + " - ";
        if (title.size() > engine.size() && title.compare(0, engine.size(), engine) == 0) title.erase(0, engine.size());
        return title;
    }
    if (auto* scripts = app.getModule<ScriptModule>()) {
        const std::string n = std::filesystem::path(scripts->projectFolder()).filename().string();
        if (!n.empty() && n != "." && n != "..") return n;
    }
    return "game";
}

const char* levelName(spdlog::level::level_enum l) {
    switch (l) {
    case spdlog::level::trace: return "trace";
    case spdlog::level::debug: return "debug";
    case spdlog::level::info: return "info";
    case spdlog::level::warn: return "warning";
    case spdlog::level::err: return "error";
    case spdlog::level::critical: return "critical";
    default: return "";
    }
}

// Where an undocked side bar opens the first time.
void placeNextDebugWindowHint() {
    gui::setNextWindowPos(glm::vec2(gui::fontSize() * 4.0f, gui::fontSize() * 4.0f), gui::Cond::FirstUseEver);
    gui::setNextWindowSize(glm::vec2(gui::fontSize() * 20.0f, gui::fontSize() * 30.0f), gui::Cond::FirstUseEver);
}


} // namespace

// The Godot look: each kind of node has its icon in its own colour.
ui::Icon EditorModule::nodeKindIcon(Kind k) {
    switch (k) {
    case Kind::Camera: return tb::Camera;
    case Kind::Look: return nf::WeatherDaySunny;
    case Kind::Light: return tb::Bulb;
    case Kind::Model: return tb::Package;
    case Kind::Body: return tb::Circle;
    case Kind::Probes: return tb::Braces;
    case Kind::Portal: return tb::AppWindow;
    case Kind::Effect: return tb::Sparkles;
    case Kind::Particles: return tb::Flame;
    case Kind::Sound: return tb::Volume;
    case Kind::Script: return tb::FileCode;
    case Kind::Event: return tb::Bolt;
    case Kind::Mesh: return tb::BoxModel2;
    case Kind::Soft: return tb::Stack2;
    case Kind::Module: return tb::Puzzle;
    }
    return tb::CircleDot;
}

ui::Icon EditorModule::shownIcon(const Item& item, uint32_t* tint, bool* ownColour) const {
    ui::Icon icon = iconOf(item);
    uint32_t colour = kindColour(item.kind);
    if (ownColour) *ownColour = false;
    auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (item.kind == Kind::Model && s) {
        // What its prefab is: + Add's camera, light, shapes and empty show as in the + Add menu, a camera as the
        // game's own camera does.
        if (const std::string* name = s->prefabOf(item.id))
            if (const prefab::Prefab* p = s->prefabs().get(*name)) {
                bool view = false, light = false;
                for (const prefab::Part& part : p->parts) {
                    view = view || (part.kind == prefab::PartKind::Socket && part.name == "view");
                    light = light || part.kind == prefab::PartKind::Light;
                }
                const std::string& k = p->shape.kind;
                if (view) { icon = nodeKindIcon(Kind::Camera); colour = kindColour(Kind::Camera); }
                else if (light) { icon = nodeKindIcon(Kind::Light); colour = kindColour(Kind::Light); }
                else if (k == "cube") icon = tb::Cube;
                else if (k == "sphere") icon = tb::Sphere;
                else if (k == "capsule") icon = tb::Capsule;
                else if (k == "plane") icon = tb::Square;
                else if (k == "cylinder") icon = tb::Cylinder;
                else if (k == "triangle") icon = tb::Triangle;
                else if (k == "marker") icon = tb::Point;
            }
        if (const auto* own = s->placedIcon(s->placedKey(item.id))) {
            if (auto ic = ui::iconByName(own->icon)) icon = *ic;
            if (glm::vec3 c; parseHexColour(own->colour, c)) {
                colour = gui::toU32(glm::vec4(c, 1.0f));
                if (ownColour) *ownColour = true;
            }
        }
    }
    if (tint) *tint = colour;
    return icon;
}

// ---------------------------------------------------------------- commands

bool EditorModule::runCommand(const std::string& id) {
    if (!m_commandsMade) registerCommands();
    // "code.type=phys": a Code tab step with an argument (tests and screenshots, EditorCode.h).
    if (const size_t eq = id.find('='); id.rfind("code.", 0) == 0 && eq != std::string::npos)
        return codeRun(code(), id.substr(5, eq - 5), id.substr(eq + 1), [this](const std::string& path) { return openCode(path); });
    // "process.watch", "process.sampleGood", ...: the Game process window's actions (EditorProcessUi.cpp), at a frame of
    // the run list ("120:process.watch" once the game's script has loaded its process).
    if (id.rfind("process.", 0) == 0) return processAction(id.substr(8).c_str());
    // "asset.forward=+y", "asset.up=+z", "asset.addGrip": the Assets view's buttons on the picked model (EditorAssetUi.cpp).
    if (id.rfind("asset.", 0) == 0) {
        const size_t eq = id.find('=');
        return assetStep(id.substr(6, eq == std::string::npos ? std::string::npos : eq - 6), eq == std::string::npos ? std::string() : id.substr(eq + 1));
    }
    // "camera.view=300": the free camera's view distance, as Camera settings sets it (pictures and tests of G1018).
    if (id.rfind("camera.view=", 0) == 0) {
        m_prefs.viewDistance = std::clamp(khy::toFloat(id.substr(12).c_str()), editor::kMinViewDistance, editor::kMaxViewDistance);
        return true;
    }
    // "import=/path/to/rock.glb": import a file into the game's assets/ as the Import window does, replacing one of that name
    // (tests and pictures, EditorImportUi.cpp); "import.ask=/path" puts it in the Import window instead.
    if (id.rfind("import=", 0) == 0) {
        std::string msg;
        const bool ok = importNow(id.substr(7), "", true, &msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 6.0f;
        return ok;
    }
    if (id.rfind("import.ask=", 0) == 0) {
        queueImport(id.substr(11));
        return true;
    }
    if (id.rfind("ui.profile=", 0) == 0) return uiProfileStep(id.substr(11));
    // "console=print(camera.position())": the Lua console opened and that line run in the game, as typed there and
    // Enter (tests and pictures; the console is compiled out of shipping builds).
    if (id.rfind("console=", 0) == 0) {
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!scripts || !dev::kEnabled) return false;
        m_commands.run("view.console");
        std::string line = id.substr(8); // the steps are split at commas: \c is a comma (as in code.type)
        for (size_t at; (at = line.find("\\c")) != std::string::npos;) line.replace(at, 2, ",");
        scripts->consoleRun(line);
        return true;
    }
    // "inspect=scripts/00_balance.lua": that file of the project shown in the Inspector, as a click in the Project panel
    // shows it; "inspect=models/magnet.obj@60" also turns a model's preview 60 degrees, as a drag does (tests and pictures).
    if (id.rfind("inspect=", 0) == 0) {
        std::string rel = id.substr(8);
        float turn = 0.0f;
        if (const size_t at = rel.rfind('@'); at != std::string::npos) {
            turn = std::strtof(rel.c_str() + at + 1, nullptr);
            rel.resize(at);
        }
        const std::filesystem::path file = std::filesystem::path(fileProjectRoot()) / rel;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec)) return false;
        m_hasSelection = false;
        inspectFile(file.string());
        m_showInspector = true;
        m_previewPath = file.string();
        m_previewYaw = turn;
        m_previewPitch = 0.0f;
        return true;
    }
    // "dock.lose=###Scripts (Lua)": that panel moved into a dock that is not part of the layout, as when the layout lost
    // its dock while Play hid it (tests and pictures of the redock after Play, EditorModule.cpp).
    if (id.rfind("dock.lose=", 0) == 0) {
        gui::dock::put(id.substr(10).c_str(), gui::hash("khy.test.lostDock"));
        return true;
    }
    // "project.new=my_game": the Projects page's New game, Make (tests and pictures, EditorProjectsUi.cpp).
    if (id.rfind("project.new=", 0) == 0) {
        m_tab = Tab::Projects;
        m_newProjectAsk = id.substr(12);
        return true;
    }
    // "project.makekit=my_game:2d_base": the Start screen's New project with that starter kit ("blank", "3d_base", "2d_base" ...): the same
    // projects::makeIn the dialog calls, into the same folder the dialog offers first (the launcher's first project folder, else My projects;
    // never the program's own files), (tests and pictures; an empty kit is "blank").
    if (id.rfind("project.makekit=", 0) == 0) {
        const std::string arg = id.substr(16);
        const size_t colon = arg.find(':');
        const std::string slug = arg.substr(0, colon), kit = colon == std::string::npos ? std::string() : arg.substr(colon + 1);
        const std::filesystem::path repo = projects::findRepo(programsRoot());
        const projects::LauncherPrefs prefs = projects::readLauncher(editor::prefsPath().parent_path() / "launcher.json", repo);
        const std::filesystem::path where = prefs.folders.empty() ? projects::myProjectsFolder() : prefs.folders.front();
        std::string why;
        std::error_code ec;
        khy::isolation::allowWritesIn(std::filesystem::path(where) / slug); // a new project, made where the person chose
        std::filesystem::create_directories(where, ec); // R7 allowed: the folder the person picked for new projects
        if (!projects::makeIn(repo, where, slug, std::string(), kit, &why))
            log::get("Editor")->error("project.makekit={}: {}", arg, why);
        else log::get("Editor")->info("project.makekit: made {} from the {} kit", (where / slug).string(), kit.empty() ? "blank" : kit);
        return true;
    }
    // "project.importkit=3d_base": File > Import Starter Kit with that kit, into the open project (tests and the mouse sweeps).
    if (id.rfind("project.importkit=", 0) == 0) {
        importKit(id.substr(18));
        log::get("Editor")->info("project.importkit: {}", m_status);
        return true;
    }
    // "export.open": File > Export Game, left open to look at (tests and pictures, EditorExportUi.cpp).
    if (id == "export.open") {
        m_exportOpen = true;
        return true;
    }
    // "export.go": File > Export Game, then Export with what it shows (tests and pictures, EditorExportUi.cpp).
    if (id == "export.go") {
        m_exportOpen = m_exportGo = true;
        return true;
    }
    // "clip.turn=z:25": the clip viewer's picked bone turned about its own axis, as a drag of its rings (task 54).
    // "vehicle.try=boom:1": the Object tab's Vehicle Try slider of that input set, the rig worked on the thing open there
    // (pictures and tests, EditorObjectUi.cpp vehicleSection).
    if (id.rfind("vehicle.try=", 0) == 0) {
        const std::string arg = id.substr(12);
        const size_t colon = arg.find(':');
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (colon == std::string::npos || !scripts || !m_objAnimOf) return false;
        m_vehicleTry[arg.substr(0, colon)] = std::clamp(khy::toFloat(arg.substr(colon + 1).c_str()), -1.0f, 1.0f);
        return scripts->stepObjectRig(m_objAnimOf, m_vehicleTry, 0.0f) != nullptr;
    }
    if (id.rfind("clip.turn=", 0) == 0) return clipTurnStep(id.substr(10));
    // "clip.warp=find": the clip viewer's Find vault windows on the shown clip (task 46b, pictures).
    if (id == "clip.warp=find") return clipFindWarp();
    // "clip.warp=frontLedge:4-20": that warp window of the shown clip moved to frames 4 to 20, as a drag of its ends.
    if (id.rfind("clip.warp=", 0) == 0) return clipWarpStep(id.substr(10));
    // "lua=tools/editor/build_level.lua": runs a Lua file in the game's scripts (editor.* builds a level, task 79).
    if (id.rfind("lua=", 0) == 0) {
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        return scripts && scripts->hasVm() && scripts->vm().runFile(id.substr(4));
    }
    // "hint=collider": a guided hint's button on the picked model (EditorHintsUi.cpp).
    if (id.rfind("hint=", 0) == 0) return runHint(id.substr(5));
    // "ui.point=Play|Press this to try your game": the assistant's pointer on a control (ui::point; pictures and tests).
    if (id.rfind("ui.point=", 0) == 0) {
        const std::string arg = id.substr(9);
        const size_t bar = arg.find('|');
        ui::point(arg.substr(0, bar).c_str(), bar == std::string::npos ? "" : arg.substr(bar + 1).c_str());
        return true;
    }
    if (id.rfind("house.", 0) == 0) return houseStep(id); // the House kit's changes by hand (G484 proof)
    if (id.rfind("health.open=", 0) == 0 || id == "health.fixids" || id.rfind("history.", 0) == 0) return projectStep(id);
    if (id.rfind("graph.addvar=", 0) == 0 || id.rfind("graph.newblock=", 0) == 0 || id.rfind("graph.addpin=", 0) == 0) return graphStep(id);
    if (id.rfind("terrain.", 0) == 0) return terrainStep(id); // the Terrain row and brush without the mouse (EditorTerrainUi.cpp)
    // "select=crate": picks the first scene thing with those words in its name (as the live link's select).
    if (id.rfind("select=", 0) == 0) return select(id.substr(7));
    // "group=Town/Lamp 3": picks that group as a click on its folder row does (the Inspector shows it, the gizmo moves it all,
    // Del deletes it all); scene.hide/show/lock/unlock then act on everything in it.
    // "group.put=Car/Headlamp": the picked model or script lamp filed in that group, as Put in group does ("group.put=" takes
    // it out); one undo step, kept by Save.
    if (id.rfind("group.put=", 0) == 0) {
        if (!m_hasSelection) return false;
        const std::string g = id.substr(10);
        if (m_selected.kind == Kind::Model) setModelGroup(m_selected.id, g);
        else if (auto* sm = m_app ? m_app->getModule<ScriptModule>() : nullptr; m_selected.kind == Kind::Light && sm && !sm->lightKey(int(m_selected.id)).empty())
            setLightGroup(m_selected.id, g);
        else return false; // (the sun, a mood's or the game's C++ light has no key to keep a group under)
        return true;
    }
    if (id.rfind("group=", 0) == 0) {
        const std::string g = id.substr(6);
        if (groupMembers(g).empty()) return false;
        m_hasSelection = false;
        m_alsoPicked.clear();
        m_inspectGroup = g;
        m_showInspector = true;
        return true;
    }
    if (!m_hasSelection && !m_inspectGroup.empty() && (id == "scene.hide" || id == "scene.show" || id == "scene.lock" || id == "scene.unlock")) {
        const std::vector<Item> all = groupMembers(m_inspectGroup);
        const bool on = id == "scene.hide" || id == "scene.lock";
        const bool hide = id == "scene.hide" || id == "scene.show";
        const size_t from = m_undo.mark();
        for (const Item& it : all) {
            if (hide && itemHidden(it) != on) setItemHidden(it, on);
            if (!hide && itemLocked(it) != on) setItemLocked(it, on);
        }
        m_undo.mergeFrom(from, std::string(on ? (hide ? "Hide" : "Lock") : (hide ? "Show" : "Unlock")) + " group " + m_inspectGroup);
        return !all.empty();
    }
    // "scene.lock" / "scene.unlock": the Scene tree's padlock on the picked thing.
    if (id == "scene.lock" || id == "scene.unlock") {
        if (!m_hasSelection || (lockKey(m_selected).empty() && !kindHasLock(m_selected.kind))) return false; // as the tree's padlock
        setItemLocked(m_selected, id == "scene.lock");
        return true;
    }
    // "scene.hide" / "scene.show": the Scene tree's eye on the picked thing.
    if (id == "scene.hide" || id == "scene.show") return m_hasSelection && hidePicked(Item(m_selected), id == "scene.hide");
    // "scene.click=0.42:0.6": a left click in the scene view at that share of its width and height (tests and pictures).
    if (id.rfind("scene.click=", 0) == 0) {
        const std::string arg = id.substr(12);
        const size_t colon = arg.find(':');
        if (colon == std::string::npos || m_sceneUi.z < 1.0f) return false;
        const float fx = std::strtof(arg.c_str(), nullptr), fy = std::strtof(arg.c_str() + colon + 1, nullptr);
        const bool hit = pickAt(m_sceneUi.x + fx * m_sceneUi.z, m_sceneUi.y + fy * m_sceneUi.w);
        log::get(name())->info("scene.click {}: {}", arg, hit ? selectedTitle() : std::string("nothing there"));
        return true;
    }
    if (id == "code.waitServer") { // pictures: the timed steps after this wait until the language server has loaded
        m_stepWaitSince = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        return true;
    }
    if (id.rfind("shot=", 0) == 0 && m_app) { // a picture of the next frame, for steps that wait (code.waitServer)
        std::error_code ec;
        const std::string path = std::filesystem::absolute(id.substr(5), ec).string();
        return m_app->saveScreenshot(path, [path](bool ok, const std::string& error) {
            log::get("Editor")->info("shot={}: {}", path, ok ? "saved" : error);
        });
    }
    if (id == "app.quit" && m_app) {
        if (!askBeforeClose()) m_app->window().requestClose();
        return true;
    }
    if (id == "code.save") return saveCode(); // as Ctrl+S: a page the game shows changes at once (task 222)
    if (id == "code.complete") return codeRun(code(), id.substr(5), "", [this](const std::string& path) { return openCode(path); });
    return m_commands.run(id);
}

// File > Import Starter Kit (kits/README.md): the kit's files and modules added to the open project. A kit that needs
// modules this game does not run yet (the 3D base's Player, RigidBodies and Models in a 2D game) has scripts that call
// them, so its scripts are not run now: they would only fail (U3 sweep b54: "game.lua:14: attempt to call a nil value
// (field 'box')"). The game is opened again instead, which starts it with every module its game.json now lists.
void EditorModule::importKit(const std::string& kit) {
    const std::filesystem::path repo = projects::findRepo(programsRoot());
    const std::filesystem::path project = currentProjectFolder();
    if (project.empty()) {
        m_status = "No project is open: open a game first, then import a kit into it.";
        return;
    }
    const GameManifest before = loadGameManifest(project.string());
    std::string why;
    if (!projects::applyKit(repo, kit, project, &why)) {
        m_status = why;
        m_statusUntil = float(gui::time()) + 10.0f;
        return;
    }
    const GameManifest after = loadGameManifest(project.string());
    std::vector<std::string> added;
    for (const std::string& m : after.modules)
        if (before.modulesListed && std::find(before.modules.begin(), before.modules.end(), m) == before.modules.end()) added.push_back(m);
    std::string title = kit;
    for (const projects::Kit& k : projects::kits(repo))
        if (k.name == kit) title = k.title;
    if (added.empty()) {
        m_status = "Added the " + title + " kit.";
        m_statusUntil = float(gui::time()) + 6.0f;
        if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) scripts->reloadAll();
        return;
    }
    std::string list;
    for (const std::string& m : added) list += (list.empty() ? "" : ", ") + m;
    m_status = "Added the " + title + " kit. It needs parts this game did not run (" + list +
               "): its scripts start when the game opens again. Close this window, then open the game with File > Projects.";
    m_statusUntil = float(gui::time()) + 30.0f; // a step to take, not a passing note
}

void EditorModule::keepPrefs() {
    m_prefs.showInspector = m_showInspector;
    editor::savePrefs(m_prefs);
}

void EditorModule::focusWindow(const char* id) {
    // A docked window's full name is its title; find it by its "###id".
    gui::dock::Window w;
    for (int i = 0; gui::dock::windowAt(i, w); ++i)
        if (std::strstr(w.name, id)) {
            m_focusWindow = w.name;
            m_focusLater.clear();
            return;
        }
    // Not made yet (its view was opened this frame, so its windows show from the next one): asked again for a while.
    if (m_focusLater != id) {
        m_focusLater = id;
        m_focusLaterFrames = 30;
    }
}

void EditorModule::togglePanelArea() {
    m_prefs.showPanel = !m_prefs.showPanel;
    m_showProblems = m_showOutput = m_prefs.showPanel;
    if (!m_prefs.showPanel) {
        m_hiddenPanels.clear();
        // Developer panels only: the game's own UI (UiModule's menus and HUD, playerUi) is not a panel. G760 (PC 179adf965):
        // Ctrl+J hid it too, so it was no longer laid out; its origin stayed where the open panel had left the frame
        // (284,174 against 284,276) and the UI view's guide card and picked outline were missing.
        for (Module* m : m_app->modules())
            if (m != this && !m->playerUi() && m->uiVisible()) {
                m->setUiVisible(false);
                m_hiddenPanels.push_back(m);
            }
    } else {
        for (Module* m : m_hiddenPanels) m->setUiVisible(true);
        m_hiddenPanels.clear();
    }
    keepPrefs();
}

bool EditorModule::select(const std::string& text) {
    // "a|b|c": the first choice that finds a row wins (one picture job for every
    // asset set: the cloud's placeholder town and the PC's Synty town differ).
    // Each choice: the row whose name has it in it, else the first whose name has
    // all of its words, in any order ("door shop" finds "SM_Bld_Shop_Door_01").
    const std::vector<Item>& items = frameItems();
    auto pick = [this](const Item& it) {
        m_selected = it;
        m_hasSelection = true;
        return true;
    };
    std::stringstream choices(lowerCase(text));
    for (std::string want; std::getline(choices, want, '|');) {
        while (!want.empty() && want.front() == ' ') want.erase(want.begin());
        while (!want.empty() && want.back() == ' ') want.pop_back();
        if (want.empty()) continue;
        // "@character": a model with bones that no character controller carries (an NPC, a mannequin standing about);
        // "@player": the one a controller carries. Row names hold instance ids, which differ with the packs installed,
        // so pictures pick characters this way (158-24 PC note).
        if (want == "@character" || want == "@player") {
            if (const std::optional<uint32_t> id = findCharacter(want == "@player")) {
                for (const Item& it : items)
                    if (it.kind == Item::Kind::Model && it.id == *id) return pick(it);
                std::vector<Item> all;
                appendModelRows(all);
                for (const Item& it : all)
                    if (it.id == *id) return pick(it);
            }
            continue;
        }
        for (const Item& it : items)
            if (lowerCase(it.label).find(want) != std::string::npos) return pick(it);
        std::vector<std::string> words;
        std::stringstream ws(want);
        for (std::string w; ws >> w;) words.push_back(w);
        for (const Item& it : items) {
            const std::string name = lowerCase(it.label);
            if (std::all_of(words.begin(), words.end(), [&](const std::string& w) { return name.find(w) != std::string::npos; })) return pick(it);
        }
    }
    return false;
}

void EditorModule::registerCommands() {
    m_commandsMade = true;
    using editor::Command;
    auto add = [&](const char* id, const char* category, const char* title, const char* shortcut, ui::Icon icon, const char* tip,
                   std::function<void()> run, std::function<bool()> enabled = {}) {
        m_commands.add(Command{ id, category, title, shortcut ? shortcut : "", icon, tip, std::move(run), std::move(enabled) });
    };
    auto view = [this](Activity a) {
        return [this, a] {
            // The scene tree, the systems and the assets live in the scene views: go to one that lists it.
            const bool scene = m_view == Workspace::Scene;
            if ((a == Activity::Scene && !scene) || (a == Activity::Systems && m_view != Workspace::Scene)) openView(Workspace::Scene);
            if (a == Activity::Assets && !scene && m_view != Workspace::Assets) openView(Workspace::Assets);
            m_prefs.activity = int(a);
            m_prefs.showSideBar = true;
            keepPrefs();
            m_sideFocus = a;
        };
    };
    auto tab = [this](Tab t) { return [this, t] { m_tab = t; }; };
    add("palette.open", "View", "Command Palette", "Ctrl+Shift+P", tb::Key, "Find and run any editor command by typing part of its name.",
        [this] { m_paletteOpen = m_paletteJustOpened = true; m_quickOpen = false; m_paletteText[0] = '>'; m_paletteText[1] = 0; m_paletteRow = 0; });
    add("palette.goto", "Go", "Search Everything", "Ctrl+P", tb::Search,
        "One search for everything: commands, settings and every panel's controls, the scene, the game's files, the Lua API, the cookbook "
        "and the manual. Picking one goes there. Shift twice opens it too.",
        [this] {
            m_paletteOpen = m_paletteJustOpened = true;
            m_quickOpen = true;
            m_paletteText[0] = 0;
            m_paletteRow = 0;
            m_searchFiles.clear(); // listed again, with the files made since
        });
    add("view.scene", "View", "Show Scene Tree", "Ctrl+Shift+E", tb::ListTree, "The side bar shows the scene tree: what the game is made of right now.", view(Activity::Scene));
    add("view.files", "View", "Show Project Files", "", tb::Files,
        "The Project panel: the game's folder (scripts, scenes, models, moods, sounds). In the Code view the side bar lists it.", [this] {
            if (m_view == Workspace::Code) {
                m_prefs.activity = int(Activity::Files);
                m_prefs.showSideBar = true;
                m_sideFocus = Activity::Files;
            } else {
                m_prefs.showProject = true;
                focusWindow(kProject);
            }
            keepPrefs();
        });
    add("view.sourceControl", "View", "Source Control", "Ctrl+Shift+G", tb::GitBranch,
        "The project's history: Git's changes, commits and branches, or (Git off) what changed since the last restore point.",
        [this] {
            m_showSourceControl = true;
            sourceControlRefresh();
        });
    add("view.animationStudio", "View", "Animation Studio", "", tb::Movie,
        "Look at animations safely: a copy of a character on a stage, every animation file in a library, play, scrub, loop and retarget any clip "
        "onto it, with the frames where a limb goes through the body marked.",
        [this] {
            m_showStudio = true;
            openView(Workspace::Animation, editor_windows::kStudio);
            focusWindow(editor_windows::kStudio);
        });
    add("view.proceduralAnimation", "View", "Procedural Animation", "", tb::Walk,
        "The layers that move a body over its clip (feet on the ground, balance, stairs, held items), in their order, with every live body's "
        "settings as sliders and each layer's code.",
        [this] {
            m_showProceduralAnim = true;
            openView(Workspace::Animation, editor_windows::kProceduralAnim);
        });
    add("scene.objectAnimations", "Scene", "Animations of the Picked Thing", "", tb::Movie,
        "The picked model's own screen: its moving parts (wheels, a kickstand, a door), its slots (seat, hands, feet), who can use it "
        "(player, NPCs) and its animations (get on, idle), for every copy of it.",
        [this] {
            if (m_hasSelection && m_selected.kind == Item::Kind::Model) openAnimationEditorOn(m_selected.id);
            else {
                m_status = "Pick a model first (a bike, a door, a chair), then open its Animations";
                m_statusUntil = float(gui::time()) + 5.0f;
            }
        });
    add("view.motionRecorder", "View", "Motion Recorder", "", tb::History,
        "The animation viewer for what code does to a pose (procedural legs, IK): record the picked character while you play, then scrub it "
        "frame by frame, see its skeleton and the feet's paths, and find the frame where the legs stretch most.",
        [this] { m_rewindOpen = true; });
    add("view.assistantRight", "View", "Dock Assistant: Own Column on the Right", "", tb::LayoutSidebarRight, "The assistant in a column of its own, right of the game.",
        [this] { showAssistant(); dockAssistantBeside(gui::Dir::Right); });
    add("view.assistantLeft", "View", "Dock Assistant: Own Column on the Left", "", tb::LayoutSidebar, "The assistant in a column of its own, left of the game.",
        [this] { showAssistant(); dockAssistantBeside(gui::Dir::Left); });
    add("anim.record", "View", "Motion Recorder: Record", "", tb::PlayerRecord, "Start recording the picked character's pose (opens the Motion Recorder).",
        [this] { rewindRecord(); });
    add("anim.stopRecording", "View", "Motion Recorder: Stop", "", tb::PlayerStop, "Stop recording and show what was recorded.",
        [this] { rewindStopRecording(); });
    add("view.search", "View", "Show Search", "Ctrl+Shift+F", tb::Search, "The side bar searches scene nodes, files and commands at once.", view(Activity::Search));
    add("view.systems", "View", "Show Systems", "", tb::Puzzle, "The side bar lists the engine's systems (modules), their panels and their problems.", view(Activity::Systems));
    add("view.sideBar", "View", "Toggle Side Bar", "Ctrl+B", tb::LayoutSidebar, "Show or hide the side bar on the left.",
        [this] { m_prefs.showSideBar = !m_prefs.showSideBar; keepPrefs(); });
    add("view.inspector", "View", "Toggle Inspector", "Ctrl+Alt+B", tb::LayoutSidebarRight, "Show or hide the inspector on the right.",
        [this] { m_showInspector = !m_showInspector; keepPrefs(); });
    add("view.panel", "View", "Toggle Bottom Panel", "Ctrl+J", tb::LayoutBottombar, "Show or hide Problems, Output and the modules' panels at the bottom. (While you type in the Code view, Ctrl+J asks the AI about the lines instead.)",
        [this] { togglePanelArea(); });
    add("view.problems", "View", "Show Problems", "Ctrl+Shift+M", tb::AlertTriangle, "Every warning and error the engine and the game logged, counted.",
        [this] { m_showProblems = true; m_prefs.showPanel = true; uncoverProblems(); focusWindow(kProblems); });
    add("view.output", "View", "Show Output", "Ctrl+Shift+U", tb::FileText, "Every message the engine and the game logged, by module.",
        [this] { m_showOutput = true; m_prefs.showPanel = true; focusWindow(kOutput); });
    add("view.console", "View", "Show Lua Console", "Ctrl+`", tb::Terminal2, "The Lua console of the Scripts panel: run a line in the running game.", [this] {
        if (auto* s = m_app->getModule<ScriptModule>()) {
            s->setUiVisible(true);
            focusWindow("###Scripts (Lua)");
        }
    });
    add("view.cameraSettings", "View", "Camera Settings", "", tb::CameraCog,
        "The scene view's navigation (G1018): how far it draws, how fast the free camera flies and turns, how far a wheel notch zooms, snappy or smooth.",
        [this] {
            m_tab = Tab::Scene; // the scene view, where its button is
            m_openCameraSettings = true; // the scene toolbar opens it as it draws
        });
    add("view.modulePanels", "View", "Toggle Module Panels", "", tb::Tool, "Show or hide every module's own developer panel (stats and switches).", [this] {
        bool any = false;
        for (Module* m : m_app->modules()) any = any || (m != this && !m->playerUi() && m->uiVisible());
        for (Module* m : m_app->modules())
            if (m != this && !m->playerUi()) m->setUiVisible(!any); // the game's own UI is not a module panel (G760)
    });
    // Bigger or smaller text and spacing, VS Code's Ctrl+= / Ctrl+- / Ctrl+0 (Settings > Text size).
    auto zoomBy = [this](float step) {
        if (m_tab == Tab::Code) { // the Code view zooms its code only (G546): the editor's own size stays
            codeZoomBy(step);
            return;
        }
        const float next = step == 0.0f ? 1.0f : ui::clampTextZoom(std::round((ui::textZoom() + step) * 10.0f) / 10.0f);
        if (next == ui::textZoom()) return;
        m_prefs.textZoom = next;
        ui::setTextZoom(next);
        keepPrefs();
    };
    add("view.zoomIn", "View", "Zoom In", "Ctrl+=", tb::ZoomIn, "Bigger text, buttons and gaps everywhere (up to 200%). In the Code view, the code only.", [zoomBy] { zoomBy(0.1f); });
    add("view.zoomOut", "View", "Zoom Out", "Ctrl+-", tb::ZoomOut, "Smaller text, buttons and gaps everywhere (down to 80%). In the Code view, the code only.", [zoomBy] { zoomBy(-0.1f); });
    add("view.zoomReset", "View", "Reset Zoom", "Ctrl+0", tb::Minimize, "Text and spacing back to 100%.", [zoomBy] { zoomBy(0.0f); });
    add("view.manualTab", "Help", "Manual in the Editor", "", tb::Book, "The manual as a tab in the editor: every page, with a search.", tab(Tab::Manual));
    add("help.about", "Help", "About Khymera Engine", "", tb::InfoCircle, "The engine's logo, name and version: Khymera Engine, a product of Kreative Kompas.",
        [this] { m_aboutAsked = true; });
    add("view.welcome", "Help", "Welcome", "", tb::Home, "The welcome page: the layout explained, shortcuts and what comes next.", tab(Tab::Welcome));
    add("view.settings", "Preferences", "Editor Settings", "Ctrl+,", tb::Settings, "The editor's own settings: font, strict mode, pause on error, frame budget.",
        tab(Tab::Settings));
    add("view.code", "View", "Code Editor", "", tb::Code, "The text editor: Lua, C++, JSON, RML and Markdown files of the game, open in tabs. Markdown shows a preview beside the text.", tab(Tab::Code));
    add("file.launcher", "File", "Open Another Project...", "", tb::Apps,
        "The launcher in a new window: your project folders and every game in them, Open folder and New project. This one stays open.",
        [this] {
            std::string why;
            m_status = projects::openLauncher(&why) ? std::string("The launcher opens in a new window.") : why;
        });
    add("view.projects", "File", "Projects", "Ctrl+Shift+O", tb::LayoutKanban, "Every demo and game as a project: pick one to see its files and notes, double-click to open it in the editor.", tab(Tab::Projects));
    {
        using W = Workspace;
        struct Ws {
            const char* id;
            W w;
            ui::Icon icon;
            const char* title;
            const char* tip;
        };
        static constexpr Ws kWorkspaces[] = {
            { "workspace.scene", W::Scene, tb::DeviceGamepad2, "Go to the Scene View", "The running game in 3D, the scene tree and the inspector." },
            { "workspace.code", W::Code, tb::Code, "Go to the Code View", "The game's text files in tabs." },
            { "workspace.graph", W::Graph, tb::GitFork, "Go to the Graph View", "The node graph, events, dependencies and World Blueprint." },
            { "workspace.procedural", W::Procedural, tb::Brackets, "Go to the Procedural View", "Wave Function Collapse, voxels and kits." },
            { "workspace.animation", W::Animation, tb::User, "Go to the Animation View", "The Animation Studio, State Machine, Clip Viewer, Weapon Styles and Procedural animation, the stage beside them." },
            { "workspace.assets", W::Assets, tb::Package, "Go to the Asset Studio", "Every model to place, the picked one big and turnable, its materials; the stage beside." },
            { "workspace.ui", W::Ui, tb::Browser, "Go to the UI View", "The game's menus and HUD on a real screen shape." },
        };
        for (const Ws& w : kWorkspaces) add(w.id, "View", w.title, "", w.icon, w.tip, [this, v = w.w] { openView(v); });
    }
    add("view.sceneTab", "View", "Scene View", "", tb::DeviceGamepad2, "Back to the running game in the middle.", tab(Tab::Scene));
    add("view.graph", "View", "Node Graph", "", tb::GitFork, "The node graph view: scripts as blocks and wires, checked as you edit.", tab(Tab::Graph));
    add("view.ui", "View", "UI", "Ctrl+Shift+U", tb::Browser,
        "The UI tab: the game's RmlUi pages on a real screen shape (phone, monitor), their elements, styles and files; move, size, add and Save.", tab(Tab::Ui));
    add("ui.toggle", "View", "Show or Hide Game UI", "", tb::Eye, "Draw the game's RmlUi pages over the game, or hide them to see the game alone.",
        [this] {
            setGameUiShown(!gameUiShown());
            // Say what happened: a game with no UI pages changes nothing on screen (U3 b47).
            auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
            const size_t pages = ui ? ui->documents().size() : 0;
            m_status = pages == 0 ? std::string("Game UI ") + (gameUiShown() ? "shown" : "hidden") + ": this game has no UI pages yet (View > UI makes one)."
                                  : std::string("Game UI ") + (gameUiShown() ? "shown: " : "hidden: ") + std::to_string(pages) + " page" + (pages == 1 ? "" : "s") + ".";
            m_statusUntil = float(gui::time()) + 5.0f;
        });
    add("view.animation", "View", "Animation", "", tb::User,
        "The Animation panel: a character's layers, clips, blends, mixers and events, live, with freeze, scrub and slow motion.", [this] { showAnimation(); });
    add("view.machine", "View", "State Machine", "", tb::Hierarchy,
        "The State Machine panel: a machine's states as boxes, its transitions as arrows, the live state lit; send events, go to states.",
        [this] { showStateMachine(); });
    add("view.clips", "View", "Clip Viewer", "", tb::Photo,
        "The clip viewer: a character's clips (the game's first) played on it frame by frame; notes, trims, bone fixes, joint limits and a checker.",
        [this] { showClips(); });
    add("view.lighting", "View", "Lighting", "", nf::WeatherDaySunny,
        "The Lighting panel: the moods, the sky dome with the sun, the clock's day, the sky, fog and colour look, as the screen shows them.",
        [this] { showLook(); });
    add("view.wfc", "View", "Wave Function Collapse", "", tb::Brackets,
        "The Wave Function Collapse view: the grids the game's scripts filled (wfc.solve), run again choice by choice; pieces and seeds to try.",
        [this] { showWfc(); });
    add("view.worldBlueprint", "View", "World Blueprint", "", tb::Map,
        "One generated world three ways side by side: its room graph, its grid plan and its 3D world with colliders and navmesh. A pick or a wall "
        "taken out in one shows in the others; a stage slider builds it step by step; Rebuild, Playtest, Copy as command or Lua.",
        [this] { showWorldBlueprint(); });
    add("view.cityPlans", "View", "Building Floor Plans", "", tb::BoxModel2,
        "The rooms inside the town's buildings (not its streets: that is City Streets). The inside walls of the town's buildings from above in the town's frame: click a wall to take it out (again to bring it back), Shift+click for a doorway; Rebuild makes the town again with the edits laid over its plans.",
        [this] { showCityPlans(); });
    add("worldBlueprint.playStages", "View", "World Blueprint: Play the Stages", "", tb::PlayerPlay,
        "Opens the World Blueprint and runs its stage slider from the first stage to the last, one step at a time: the world is built before your eyes.",
        [this] { worldBlueprintPlayStages(); });
    add("worldBlueprint.pickWall", "View", "World Blueprint: Pick the Wall", "", tb::Target,
        "Picks the scene's picked generated wall in the World Blueprint (else a wall of the middle room): all three panes ring it.",
        [this] { worldBlueprintPickWall(); });
    add("worldBlueprint.removePicked", "View", "World Blueprint: Take Out the Picked Wall", "", tb::Trash,
        "Takes the World Blueprint's picked wall out of the blueprint: it goes from the grid, the 3D pane and the scene; its room in the graph shows the hand edit.",
        [this] { worldBlueprintRemovePicked(); });
    add("worldBlueprint.playtest", "View", "World Blueprint: Playtest", "", tb::PlayerPlay,
        "Puts the World Blueprint's world in the scene (unless it is there already), the player at its spawn, and plays the game. F2 brings the editor back.",
        [this] { worldBlueprintPlaytest(); });
    add("view.events", "View", "Events Graph", "", tb::Bolt,
        "The events graph: what runs each hook event (the engine or a script), which scripts listen, how often; click to pick, double-click a listener to open it.",
        [this] { showEvents(); });
    add("view.lod", "View", "Levels of Detail", "", tb::Stack2,
        "The levels of detail panel: the switches (on, bias, cross-fade, impostors) live, what they saved last frame, how many models sit at each level, each one's level in the scene.",
        [this] { showLod(); });
    add("view.materials", "View", "Materials", "", tb::Palette,
        "The Material Editor: every material (a model's own, what things are made of) with every value, a preview ball, Save and Revert; and "
        "its Shaders tab, every shader with what it takes and its source.",
        [this] {
            m_showMaterials = true;
            focusWindow(editor_windows::kMaterials);
        });
    add("materials.save", "View", "Materials: Save", "", tb::DeviceFloppy,
        "Writes the Material Editor's changes: models' to model_materials.json, the library's to materials.json, in the game's folder.",
        [this] {
            std::string why;
            m_status = !materialsUnsaved() ? "Materials: nothing changed to save." : saveMaterials(&why) ? "Materials saved." : "Materials not saved: " + why;
            m_statusUntil = float(gui::time()) + 6.0f;
        });
    add("view.pathTrace", "View", "Path Traced", "", tb::Sparkles,
        "The Path traced panel: the path-traced reference view (ground truth for look checks) on and off, how many samples the picture has, bounces and samples.",
        [this] { showPathTrace(); });
    add("pathTrace.toggle", "View", "Path Traced: Reference View On/Off", "", tb::Sparkles,
        "Turns the path-traced reference view on or off: the scene view shows the same scene path-traced, built up while the camera holds still. Off again compares it with the real-time picture.",
        [this] { togglePathTrace(); });
    add("lod.dropSooner", "View", "Levels of Detail: Drop Detail Sooner", "", tb::Stack2,
        "Sets the bias to 0.25 (simpler levels four times closer) and writes each model's level in the scene, to see what the levels look like. Defaults in the panel puts it back.",
        [this] { lodDropSooner(); });
    add("lod.flyAway", "View", "Levels of Detail: Fly Away", "", tb::Rocket,
        "Opens the levels of detail panel and flies the scene camera back for five seconds, faster and faster: the bars and the history line show copies dropping to simpler levels.",
        [this] { lodFlyAway(); });
    add("lod.build", "View", "Levels of Detail: Build the Picked Model's Levels", "", tb::Stack2,
        "Makes the picked model's levels now (they are made the first time a copy is small enough), so the panel shows their triangles and distances.",
        [this] { lodBuildPicked(); });
    add("lod.bakeCard", "View", "Levels of Detail: Bake the Picked Model's Card", "", tb::Photo,
        "Bakes an impostor card for the picked model (no bones) into the game's impostors/ folder, as khy_impostor does, and uses it at once.",
        [this] { lodBakePickedCard(); });
    add("view.kit", "View", "Kit", "", tb::Tag,
        "The Kit panel: a pack's pieces as the generators see them (role, tags, grid cells, sockets, weapon grips), the guess's hit rate "
        "and what a dungeon or a city still lacks. Read-only: fix pieces in assets/kits.",
        [this] { showKit(); });
    add("view.process", "View", "Game process", "", tb::Bolt,
        "The Game process window: a game as a diagram of what happens (events as circles, steps as boxes, gateways as diamonds, an act as a frame), "
        "checked live (green: it can be finished), edited by adding and joining nodes, and showing the path while a game plays. Has a kids mode.",
        [this] { showProcess(); });
    add("process.sampleGood", "View", "Game process: Open the Good Sample", "", tb::Bolt, "A game that can be finished: coins, an exit and a timer.", [this] { processAction("sampleGood"); });
    add("process.sampleBroken", "View", "Game process: Open the Broken Sample", "", tb::Bolt, "A join that waits for a way that is never taken, so the check is red.", [this] { processAction("sampleBroken"); });
    add("process.new", "View", "Game process: New", "", tb::FilePlus, "Starts over with a small game: start, then win.", [this] { processAction("new"); });
    add("process.open", "View", "Game process: Open", "", tb::FolderOpen, "Opens the file in the Game process window's path box.", [this] { processAction("open"); });
    add("process.save", "View", "Game process: Save", "", tb::DeviceFloppy, "Saves the diagram to the file in the path box.", [this] { processAction("save"); });
    add("process.undo", "View", "Game process: Undo", "", tb::ArrowBackUp, "Takes the last change in the Game process window back.", [this] { processAction("undo"); });
    add("process.tidy", "View", "Game process: Tidy", "", tb::LayoutDashboard, "Puts the nodes where the automatic layout wants them and keeps them there.", [this] { processAction("tidy"); });
    add("process.kids", "View", "Game process: Kids Mode", "", tb::MoodSmile, "Big shapes, few words; a way that makes no sense is refused with the reason.", [this] { processAction("kids"); });
    add("view.dependencies", "View", "Dependencies", "", tb::Hierarchy2,
        "The Dependencies window: a game's dependency graph (what must be done, got and reached before the end) laid out by itself, with "
        "swimlanes, a matrix and a time view, checked live (green: it can be finished) with one-click fixes, and a kids mode.",
        [this] { showDependencies(); });
    add("dependencies.openBroken", "View", "Dependencies: Open the Broken Sample", "", tb::Hierarchy2,
        "Opens samples/dungeon-broken.json: a crypt with one small key and two doors that use it up, so the check is red.",
        [this] { dependenciesAction("openBroken"); });
    add("dependencies.openGood", "View", "Dependencies: Open the Good Sample", "", tb::Hierarchy2,
        "Opens samples/dungeon-good.json: the same crypt done right, so the check is green.",
        [this] { dependenciesAction("openGood"); });
    add("dependencies.openDungeon", "View", "Dependencies: Open a Generated Dungeon", "", tb::Brackets,
        "Makes a dungeon (rule book zelda, the seed in the window) and opens its rooms, locked doors and keys as a dependency graph.",
        [this] { dependenciesAction("openDungeon"); });
    add("dependencies.fromScene", "View", "Dependencies: Read the Open Scene", "", tb::ChartBar,
        "Reads the dependency graph out of the open scene's wires, zones and tagged things (key, lock, goal, needs:name), checks it, and while the game plays "
        "colours the steps: green done, amber can be done now.",
        [this] { dependenciesAction("fromScene"); });
    add("dependencies.fixFirst", "View", "Dependencies: Apply the First Fix", "", tb::Bulb,
        "Applies the first fix the check suggests (for the broken sample: a spare small key), and checks again.",
        [this] { dependenciesAction("fixFirst"); });
    add("dependencies.graph", "View", "Dependencies: Graph View", "", tb::Hierarchy2, "Shows the laid-out graph.",
        [this] { dependenciesAction("graph"); });
    add("dependencies.matrix", "View", "Dependencies: Matrix View", "", tb::Table, "Shows the dependency matrix (who needs whom, in play order).",
        [this] { dependenciesAction("matrix"); });
    add("dependencies.time", "View", "Dependencies: Time View", "", tb::ChartBar, "Shows the time view: earliest starts and the critical path.",
        [this] { dependenciesAction("time"); });
    add("dependencies.lanes", "View", "Dependencies: Next Swimlanes", "", tb::Hierarchy2, "Swimlanes by room, then by player, then by act, then none.",
        [this] { dependenciesAction("lanes"); });
    add("dependencies.kids", "View", "Dependencies: Kids Mode", "", tb::MoodSmile,
        "Kids mode on or off: big nodes, few words, and a need that would make a loop is refused with the reason.",
        [this] { dependenciesAction("kids"); });
    add("dependencies.tryLoop", "View", "Dependencies: Try a Loop", "", tb::MoodSmile,
        "Tries to make the start need the goal: kids mode refuses it and says why (outside kids mode the check turns red instead).",
        [this] { dependenciesAction("tryLoop"); });
    add("dependencies.undo", "View", "Dependencies: Undo", "", tb::ArrowBackUp, "Takes the last change in the Dependencies window back.",
        [this] { dependenciesAction("undo"); });
    add("view.voxels", "View", "Voxels", "", tb::Package,
        "The Voxels view: the voxel worlds the game's scripts made (voxel.create), what they cost, and every setting: mesher, cell size, caves, ledges, layers.",
        [this] { showVoxels(); });
    add("view.effects", "View", "Effects", "", tb::Sparkles,
        "The Effects panel: edit a particle effect's layers as data, play it, add layers, copy it, save it next to the game's scripts.",
        [this] { showEffects(); });
    add("view.sound", "View", "Sound Graph", "", nf::SetiAudio,
        "The Sound Graph tool: build a sound from nodes (tones, envelopes, filters, echoes), press Play, save it in the game's sounds folder.",
        [this] { showSoundGraph(); });
    add("view.terrain", "View", "Terrain", "", tb::World,
        "The Terrain panel: a brush for the land the scripts made with terrain.create. Raise, lower, smooth, flatten, paint a ground layer, cut and fill holes; every stroke undoes; Save keeps the work.",
        [this] { showTerrain(); });
    add("view.twod", "View", "2D", "", tb::LayoutGrid,
        "The 2D panel: the tilemaps the scripts made (twod.tilemap, twod.tiled). Paint, erase, flood fill, rectangle, pick a tile, mark it solid; lights, sprites and occluders show on the map; every edit undoes; Save keeps the tiles in tilemap_edits.json.",
        [this] { showTwoD(); });
    add("view.world", "View", "World", "", tb::Map,
        "The World panel: the streamed world (world.stream) as a cell map coloured by state, with the load and unload rings of every focus. Pick cells, load a region, pin or force cells, put cells in data layers and switch layers off; every change undoes; Save keeps the layers and regions.",
        [this] { showWorld(); });
    add("view.timeline", "View", "Timeline", "", tb::Bolt,
        "The Timeline panel: the timelines the scripts made (timeline.create / load) on a track view. Scrub, move keys, events, markers, spans and clips, record the camera, save the JSON, render to video.",
        [this] { showTimeline(); });
    add("view.behaviour", "View", "Behaviour", "", tb::Hierarchy2,
        "The Behaviour panel: the behaviour trees the scripts made (bt.create) as nodes coloured by their last answer; pause and step the tree, rename nodes, read and change the blackboard.",
        [this] { showBehaviour(); });
    add("view.city", "View", "City Streets", "", tb::Forms,
        "A city's streets and blocks, before any building stands (the rooms inside are Building Floor Plans): paint a city's population and street directions, drop centres, Grow roads, drag a road node and watch blocks and lots follow, style each block, see the walking score as colour; save and load city/<name>.json.",
        [this] { showCity(); });
    add("view.ragdolls", "View", "Ragdolls", "", tb::User,
        "The Ragdolls view: the powered ragdolls the game's scripts made (ragdoll.add), their hit rules, muscle tone and every joint's rest, tone, stiffness and limits; saved as the game's tuning.",
        [this] { showRagdolls(); });
    add("view.weaponstyles", "View", "Weapon Styles", "", tb::HandGrab,
        "The Weapon Styles view: a fighter the game's scripts gave a weapon style (combat.wield) held still in its guard or in an attack's chamber, strike or end; that key's hand, tip and edge, where the other hand holds and the fingers' pose set live on the fighter; saved as the style's file.",
        [this] { showWeaponStyles(); }, [this] { return optInPanelWanted("weaponStyles"); });
    add("view.weaponstyles.hands", "View", "Weapon Styles: Look at the Hands", "", tb::Focus2,
        "Opens the Weapon Styles view and flies the scene camera close to the hands of the fighter it shows, to judge and set the fingers on the weapon.",
        [this] { weaponStyleHands(); }, [this] { return optInPanelWanted("weaponStyles"); });
    add("weaponstyles.check", "View", "Weapon Styles: Check the Hand Pose", "", tb::Checks,
        "Proves the Weapon Styles view moves the bones: with the game paused, a finger is given a turn and its joint measured on the drawn fighter, then a joint is moved 1 cm; the log says PASS or FAIL for each, and all is put back.",
        [this] { weaponStyleCheck(); });
    add("view.cloth", "View", "Cloth", "", tb::Stack2,
        "The Cloth panel: every cloth live, how it is doing (asleep, contacts pushed apart, clipping), its fabric tuned while it moves; saved "
        "per cloth to editor_cloth.json.",
        [this] { showCloth(); });
    add("view.things", "View", "Things", "", tb::Box,
        "The Things panel: every thing and its parts, edited from the parts' own descriptions; add and remove parts while the game runs; saved in things.json.",
        [this] { showThings(); });
    add("view.level", "View", "Level", "", tb::LayoutDashboard,
        "The Level panel: build a blockout level in a top, front, side and 3D view with grid snapping, check it for leaks, import a TrenchBroom .map.",
        [this] { showLevel(); });
    add("view.health", "View", "Project Health", "", tb::HeartRateMonitor,
        "The Project Health panel: what the Project Analyzer found, as rows; click one to open the file on its line.",
        [this] { showHealth(); });
    add("view.history", "View", "History", "", tb::History,
        "The History panel: the versions of the open file kept when you saved, with Restore (one undo step). Git stays the real backup.",
        [this] { showHistory(); });
    add("view.wires", "View", "Wires", "", tb::Hierarchy2,
        "The Wires panel: join one thing's output to another's input (a button to a door), drawn as lines in the scene view; saved in wires.json.",
        [this] { showWires(); });
    add("view.surf", "View", "Surf spot", "", tb::Ripple,
        "The Surf spot panel: the swell and the breaking waves of a surf spot (sets, how they stand up and peel), live in the running game; saved in surf/<name>.surf.json.",
        [this] { showSurf(); });
    add("view.house", "View", "House kit", "", tb::Home,
        "The House kit panel: the engine's house generator (row of rijtjeshuizen, twee-onder-een-kap, villa): parameters, the plan per storey, the livable check; saved in houses/<name>.house.json for house.plan{file}.",
        [this] { showHouse(); });
    add("view.zones", "View", "Zones", "", tb::RulerMeasure,
        "The Zones panel: every trigger area live, drawn in the scene view, with its place and size edited while the game runs; saved in zones.json.",
        [this] { showZones(); });
    add("docs.help", "Help", "Docs on This", "F1", tb::Book,
        "Opens the Docs panel on the name at the Code view's cursor, or on the function of the picked node in the Node Graph view.",
        [this] { docsHelp(); });
    add("view.assistant", "View", "AI Assistant", "Ctrl+Alt+I", tb::Robot,
        "A chat with your own AI model (Ollama, or any OpenAI-compatible server) that makes the game with you: it reads the manual, "
        "changes the game's scripts and data, runs the game and opens the editor's panels. Set up in one config file (docs/ASSISTANT.md).",
        [this] { showAssistant(); });
    add("help.manual", "Help", "Manual", "Shift+F1", tb::Book,
        "The whole manual in the web browser, from the program's own folder (runtime/manual/): no internet needed. A book with "
        "chapters, how-tos with pictures, the Lua and C++ reference, and a search box.",
        [this] { openManual(); });
    add("view.docs", "View", "Docs", "", tb::Book, "The Docs panel: the engine's Lua API with its sources, and the cookbook recipes.",
        [this] { showDocs(); });
    add("view.crowd", "View", "Crowd", "", tb::Sitemap,
        "The Crowd panel: every AI world and navmesh crowd a game shows the editor, with its agents, paths and places in the scene view and the "
        "picked agent's needs and moods as graphs.",
        [this] { showCrowd(); });
    add("view.hair", "View", "Hair", "", tb::Feather,
        "The Hair panel: every hair live, its stiffness, damping, wind and volume tuned while it moves, with a wind test; saved per hair to "
        "editor_hair.json.",
        [this] { showHair(); });
    add("view.tallPanel", "View", "Toggle Taller Bottom Panel", "", tb::Maximize,
        "Makes the bottom panel about half the window (for the Animation, State Machine, Clip Viewer and Lighting panels), or puts it back.", [this] { setTallPanel(!m_tallPanel); });
    add("graph.new", "Graph", "New Graph", "", tb::FilePlus, "An empty node graph in the Node Graph tab.", [this] { openGraph("new"); });
    add("graph.newMaterial", "Graph", "New Material Graph", "", tb::Palette,
        "A surface's look from nodes in the Node Graph tab; Save bakes its texture maps (docs/MATERIAL_GRAPH.md).", [this] { openGraph("new-material"); });
    for (const char* ex : { "bat", "door" }) {
        const std::string id = std::string("graph.example.") + ex;
        const std::string title = std::string("Open Example: ") + char(std::toupper(static_cast<unsigned char>(ex[0]))) + (ex + 1);
        add(id.c_str(), "Graph", title.c_str(), "", tb::Book, "One of the play-to-make palette's blocks as a graph, to look at and learn from.",
            [this, ex] { openGraph(ex); });
    }
    add("graph.save", "Graph", "Save Graph", "Ctrl+S", tb::DeviceFloppy, "Write the shown graph to its file, or a copy to the game's graphs/ folder.",
        [this] { saveGraph(); }, [this] { return graphNodeCount() > 0 || !graphName().empty(); });
    add("layout.reset", "View", "Reset Layout", "", tb::LayoutColumns, "Put every panel back where it starts: side bar left, inspector right, panel at the bottom.", [this] {
        m_prefs.showSideBar = m_prefs.showPanel = m_prefs.showProject = true;
        m_showInspector = m_showProblems = m_showOutput = true;
        m_resetLayout = true;
        keepPrefs();
    });
    // What the builder said (why nothing happened, or what Delete did) goes to the status bar.
    auto said = [this] {
        if (m_builderNote.empty()) return;
        m_status = m_builderNote;
        m_statusUntil = float(gui::time()) + 6.0f;
    };
    // Undo and redo say what they did in the status bar too: the Delete's "Deleted ..." stayed there after Ctrl+Z
    // brought the thing back (G931, f6489df32 check; the banner said Restored only in the Assets panel).
    add("edit.undo", "Edit", "Undo", "Ctrl+Z", tb::ArrowBackUp, "Undo the last edit.", [this, said] { if (undo()) said(); }, [this] { return m_undo.canUndo(); });
    add("edit.redo", "Edit", "Redo", "Ctrl+Y", tb::ArrowForwardUp, "Redo the edit just undone.", [this, said] { if (redo()) said(); }, [this] { return m_undo.canRedo(); });
    // The level builder (task 158-4, EditorBuilderUi.cpp).
    auto modelPicked = [this] { return m_hasSelection && m_selected.kind == Kind::Model; };
    add("edit.duplicate", "Edit", "Duplicate", "Ctrl+D", tb::Copy,
        "A copy of the picked model beside it, kept by Save (editor_placed.json). Models made in code can't be copied (no file to load).",
        [this, said] { duplicateSelection(); said(); }, modelPicked);
    add("edit.copy", "Edit", "Copy", "Ctrl+C", tb::Clipboard,
        "Copies the picked model (its file, place, turn, size and colour) as text, so Ctrl+V pastes it here, in another game or in another "
        "editor window. Models made in code can't be copied (no file to load).",
        [this, said] { copySelection(); said(); }, modelPicked);
    add("edit.cut", "Edit", "Cut", "Ctrl+X", tb::Cut,
        "Copies the picked model, then removes it (Ctrl+Z puts it back). One a script or the game's code makes is hidden instead, as Delete "
        "does, since the script would make it again.",
        [this, said] { cutSelection(); said(); }, modelPicked);
    // Task 236 (Kees 2026-11-25: "Ctrl+I and Ctrl+J"): the AI on the Code view's lines. The keys work in the text itself
    // (EditorAiUi.cpp); these make them findable in the Edit menu and the palette.
    auto codeOpen = [this] { return m_tab == Tab::Code && hasCodeFile(); };
    add("ai.changeLines", "Edit", "Ask the AI to Change These Lines", "Ctrl+I", tb::Wand,
        "In the Code view: say what the selected lines (or the cursor's line) should do instead. The AI answers with a suggested edit above "
        "the code, which you read, then Accept or Reject. Nothing changes before you accept.",
        [this] { m_aiKeyAsk = 1; }, codeOpen);
    add("ai.askLines", "Edit", "Ask the AI About These Lines", "Ctrl+J", tb::MessageCircle,
        "In the Code view: puts the selected lines (or the cursor's line) in the assistant's chat box, with the file and line numbers, so you "
        "can ask about them. Ctrl+L does the same.",
        [this] { m_aiKeyAsk = 2; }, codeOpen);
    add("edit.paste", "Edit", "Paste", "Ctrl+V", tb::ClipboardCheck,
        "Places the copied models: beside the original in the same game, where they stood in another one. One Ctrl+Z takes them all away; the "
        "first is picked.",
        [this, said] { pasteClipboard(); said(); });
    add("edit.delete", "Edit", "Delete", "Del", tb::Trash,
        "Removes what is picked: a model, a script's model, box or lamp for good (Save keeps it deleted; a road box takes its tiles), "
        "a picked group with everything in it; what the game's code makes (a mesh, an effect, a moving body) for this run.",
        [this, said] {
            if (!m_hasSelection && pathPointPicked()) deletePathPoint(); // a path's point picked in the scene view (G781)
            else if (!m_hasSelection && !m_inspectGroup.empty()) deleteGroup(m_inspectGroup);
            else deleteSelection();
            said();
        },
        [this] { return (m_hasSelection && (m_selected.kind == Kind::Model || m_selected.kind == Kind::Light || kindHasEye(m_selected.kind))) ||
                        (!m_hasSelection && (!m_inspectGroup.empty() || pathPointPicked())); });
    add("edit.dropToSurface", "Edit", "Drop to Surface", "End", tb::ArrowDown, "Moves the picked thing straight down until it rests on what is under it.",
        [this, said] { dropSelectionToSurface(); said(); }, [this] { return m_hasSelection; });
    add("view.assets", "View", "Show Assets", "Ctrl+Shift+A", tb::Package,
        "The side bar lists every model of the game and the installed packs: drag one into the scene view to place it.", view(Activity::Assets));
    add("scene.blueprint", "Scene", "Toggle Plans / Colliders (Blueprint Layout)", "Ctrl+Shift+4", tb::LayoutDashboard,
        "The scene view split in four: the game's view and top, front and side plans of every model's outline.",
        [this] { m_prefs.blueprint = !m_prefs.blueprint; editor::savePrefs(m_prefs); });
    add("file.save", "File", "Save", "Ctrl+S", tb::DeviceFloppy, "Write every edit to the game's files: what is placed to the open scene's file (scenes/<name>.scene.json), or to "
        "scripts/editor_placed.json when no scene is open; colliders and interactions to interactions.json; the mood; the terrain. In the Node "
        "Graph, UI or Code tab, that tab's file. The one Ctrl+S.",
        [this] { m_tab == Tab::Graph ? (void)saveGraph() : m_tab == Tab::Ui ? (void)saveUi() : m_tab == Tab::Code ? (void)saveCode() : (void)save(); });
    add("run.toggle", "Run", "Play or Pause", "", tb::PlayerPause, "Pause the game (it stays drawn) or let it run again.", [this] {
        m_app->setPaused(!m_app->isPaused());
        m_pauseAskedFrame = gui::frameCount();
        log::get(name())->info("run.toggle: the game is {} now", m_app->isPaused() ? "paused" : "running");
    });
    add("run.step", "Run", "Step One Frame", "", tb::ArrowForward, "Advance the paused game by one frame.", [this] { m_app->stepOneFrame(); },
        [this] { return m_app->isPaused(); });
    add("problems.clear", "Problems", "Clear Problems", "", tb::ClearAll, "Forget the problems listed so far; new ones still come in.", [this] {
        log::clearProblems();
        m_seenProblemSeq = 0;
    });
    add("problems.checkScripts", "Problems", "Check All Scripts", "", tb::ListCheck, "Check every Lua script of the game with the Lua checker and list the problems.", [this] {
        auto* scripts = m_app->getModule<ScriptModule>();
        const std::string root = scripts ? scripts->projectFolder() : std::string();
        const int files = root.empty() ? 0 : codeCheckFolder(code(), root);
        const DiagnosticCounts n = countDiagnostics(codeProblems(code()));
        m_status = "Checked " + std::to_string(files) + " script" + (files == 1 ? "" : "s") + ": " + std::to_string(n.errors) + " errors, " +
                   std::to_string(n.warnings) + " warnings";
        m_statusUntil = float(gui::time()) + 6.0f;
        m_showProblems = true;
    });
    add("problems.strict", "Problems", "Toggle Strict Mode", "", tb::Shield, "Strict mode treats every warning as an error: warnings show red, count in the error badge, can pause the game (with Pause on error), and the status bar turns red while any is listed. Use it before you share or export a game; leave it off while trying things out.",
        [this] { m_prefs.strict = !m_prefs.strict; keepPrefs(); });
    add("problems.pauseOnError", "Problems", "Toggle Pause on Error", "", tb::MessageDots,
        "Pause the game when a new error comes in (in strict mode, a new warning too).", [this] { m_prefs.pauseOnError = !m_prefs.pauseOnError; keepPrefs(); });
    add("output.clear", "Output", "Clear Output", "", tb::ClearAll, "Empty the Output panel (the messages stay in the log).", [this] {
        m_output.clear();
        m_outputClearedAt = log::lastSeq();
    });
    // The scene view (EditorViewport.cpp). Q W E R T F work with the mouse over it.
    auto tool = [this](Tool t) { return [this, t] { setTool(t); m_tab = Tab::Scene; }; };
    add("scene.select", "Scene", "Select Tool", "Q", tb::ListDetails, "Click in the scene view to pick what is there; no handles.", tool(Tool::Select));
    add("scene.move", "Scene", "Move Tool", "W", tb::ArrowsMove, "Drag the selection's arrows to move it along an axis, or a square to move it on a plane.",
        tool(Tool::Move));
    add("scene.rotate", "Scene", "Rotate Tool", "E", tb::RefreshDot, "Drag the selection's rings to turn it. The sun turns the way its light goes.", tool(Tool::Rotate));
    add("scene.scale", "Scene", "Scale Tool", "R", tb::Maximize, "Drag the selection's handles to make it bigger or smaller along an axis.", tool(Tool::Scale));
    add("scene.local", "Scene", "Toggle Local Axes", "T", tb::MapPin, "Handles along the selection's own axes, or the world's.", [this] { m_local = !m_local; });
    add("scene.snap", "Scene", "Toggle Snapping", "", tb::Magnet, "Handles move in steps (Settings: the steps). Holding Ctrl while dragging does the opposite.",
        [this] { m_prefs.snap = !m_prefs.snap; editor::savePrefs(m_prefs); });
    add("scene.grid", "Scene", "Toggle Grid", "", tb::LayoutColumns, "A grid on the ground (y = 0), drawn over the picture.",
        [this] { m_prefs.grid = !m_prefs.grid; editor::savePrefs(m_prefs); });
    add("scene.outlines", "Scene", "Toggle Outlines", "", tb::BoxModel2,
        "The boxes round the picked and hovered things and the picked copy's collider lines in the scene view.",
        [this] { m_prefs.showOutlines = !m_prefs.showOutlines; editor::savePrefs(m_prefs); });
    add("scene.markers", "Scene", "Toggle Effect and Sound Markers", "", tb::Sparkles,
        "Markers where effects and sounds play: green emitting, amber playing once, grey fading out; sounds with a ring as loud as they are.",
        [this] { m_prefs.showMarkers = !m_prefs.showMarkers; editor::savePrefs(m_prefs); });
    add("scene.hitboxes", "Scene", "Toggle Hitboxes", "", tb::Shield,
        "Draws every fighter's hurt boxes by body zone and the strike volumes (orange while an attack is active), over the scene.",
        [this] { m_showHitboxes = !m_showHitboxes; });
    add("scene.workLight", "Scene", "Toggle Work Light", "", tb::Bulb,
        "A lamp at the camera that goes where it goes: see the pieces of a dark level while editing (the game's lights stay as they are).",
        [this] { m_workLight = !m_workLight; });
    add("scene.freeCamera", "Scene", "Toggle Free Camera", "", tb::Camera,
        "Draw the scene from the editor's own camera (the game's camera stays where the game put it).", [this] { setFreeCamera(!m_freeCam); });
    add("scene.frame", "Scene", "Frame Selection", "F", tb::Target, "Fly the free camera to the selection so it fills the view.", [this] { frameSelection(); },
        [this] { return m_hasSelection; });
    add("scene.isolate", "Scene", "Isolate Picked", "H", tb::Focus2,
        "Only the picked things are drawn and can be clicked (the editor's view only: physics, Play and Save see everything). Again: all.",
        [this] { setIsolated(!m_isolated); });
    add("scene.overlaps", "Scene", "Find Overlapping Things", "", tb::BoxMultiple,
        "The settle check: props and breakables placed into each other, which burst apart on Play. Picks the first pair's moving "
        "one and lists every pair in the log.",
        [this] { findOverlaps(); });
    add("scene.easeApart", "Scene", "Ease Overlapping Things Apart", "", tb::ArrowsSplit2,
        "The gentle settle: props and breakables placed into each other move just out of each other the shallow way; walls, "
        "the ground and locked things hold still. One undo step.",
        [this] { easeOverlapsApart(); });
    add("scene.colliders", "Scene", "Toggle Colliders and Invisible Walls", "", tb::BoxMultiple,
        "Every physics box near the camera as lines, invisible walls and floors in magenta (clickable while shown).", [this] {
            m_prefs.showColliders = !m_prefs.showColliders;
            editor::savePrefs(m_prefs);
        });
    add("scene.top", "Scene", "Top View", "Numpad 7", tb::Target,
        "The free camera straight above everything shown, looking down, north at the top: the level's plan, to see how its pieces are turned.",
        [this] { topView(); });
    add("scene.generatedRoom", "Scene", "Show Its Room", "", tb::Wand,
        "Look down on the room (or cells) a generated piece belongs to, its cell and room outlined.", [this] { frameGenerated(); },
        [this] { return m_hasSelection; });
    add("scene.generatedWorld", "Scene", "Show Its Whole World", "", tb::Wand,
        "Look down on the whole level a generated piece belongs to, its cell outlined.", [this] { frameGenerated(true); },
        [this] { return m_hasSelection; });
    // One building model (task 158-9, EditorBlueprintUi.cpp).
    auto generatedPicked = [this] {
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        const ScriptModule::GenOrigin* o = scripts && m_hasSelection && m_selected.kind == Item::Kind::Model ? scripts->generatedBy(m_selected.id) : nullptr;
        return o && !o->blueprint.empty();
    };
    add("blueprint.remove", "Scene", "Take Out of the Blueprint", "", tb::Trash,
        "Take the picked generated wall or item out of its world's blueprint: it goes from the 3D view and the top plan, and stays out after Regenerate.",
        [this] { blueprintSelected(blueprint::Change::Remove); }, generatedPicked);
    add("blueprint.door", "Scene", "Make It a Door", "", tb::Login2, "The picked generated wall becomes a door in its world's blueprint (kept after Regenerate).",
        [this] { blueprintSelected(blueprint::Change::Door); }, generatedPicked);
    add("blueprint.wall", "Scene", "Make It a Wall", "", tb::BoxModel2, "The picked door or opening becomes a wall again in its world's blueprint.",
        [this] { blueprintSelected(blueprint::Change::Wall); }, generatedPicked);
    add("blueprint.restore", "Scene", "Put Back as Made", "", tb::ArrowBackUp, "Drop the hand edit of the picked piece's place: back to what the generator made.",
        [this] { blueprintSelected(blueprint::Change::Restore); }, generatedPicked);
    add("blueprint.restoreAll", "Scene", "Put the Whole World Back as Made", "", tb::ArrowBackUp,
        "Drop every hand edit of a generated world's blueprint (the picked piece's world, else the last one placed): it stands as the generator made it.",
        [this] {
            auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
            if (!scripts) return;
            std::string fp;
            if (m_hasSelection && m_selected.kind == Item::Kind::Model)
                if (const ScriptModule::GenOrigin* o = scripts->generatedBy(m_selected.id)) fp = o->fingerprint;
            if (fp.empty() && !scripts->blueprintWorlds().empty()) fp = scripts->blueprintWorlds().back();
            const ScriptModule::BlueprintWorld* w = scripts->blueprintWorld(fp);
            if (!w) return;
            std::vector<std::string> keys(w->edits.removed.begin(), w->edits.removed.end());
            for (const auto& [k, e] : w->edits.edges) keys.push_back(k);
            for (const auto& [k, i] : w->edits.items) keys.push_back(k);
            for (const std::string& k : keys) blueprintChange(fp, k, blueprint::Change::Restore);
        });
    add("scene.regenerate", "Scene", "Regenerate the World", "", tb::Refresh,
        "Make the picked piece's generated world again (else the last one placed): its script runs the generator anew and the blueprint's hand edits are laid over it.",
        [this] { regenerateWorld(); });
    add("scene.gameInput", "Scene", "Toggle Game Input", "Ctrl+G", tb::Keyboard,
        "Hand the mouse and keys over the scene view to the game and start it (past its title menu, unpaused), or take them back for the editor's tools.", [this] {
            setGameInput(!m_gameInput);
            if (m_gameInput) startPlaying();
        });
    add("file.export", "File", "Export Game...", "", tb::Package,
        "Make a folder and an archive of one game that a player downloads and runs: its program, its files, the libraries, a start script "
        "(tools/packaging/export_game.py). Paid art never goes out.",
        [this] { m_exportOpen = true; });
    add("project.analyze", "File", "Analyze Project", "", tb::HeartRateMonitor,
        "Check this project's health: asset ids, data files that do not parse, level leaks, scripts naming files that are not in the project, assets nothing uses. "
        "Problems go to the Problems panel; the report opens in the Code tab (khy analyze does the same from a terminal).",
        [this] {
            auto* scripts = m_app->getModule<ScriptModule>();
            if (!scripts) {
                m_status = "This game has no scripts module, so it has no project folder to analyze.";
                return;
            }
            project::HealthOptions options;
            options.fix = true; // the editor owns the folder: missing ids are made, as opening it does
            const std::filesystem::path folder = scripts->projectFolder();
            const project::HealthReport report = project::analyze(folder, options);
            auto log = log::get("ProjectHealth");
            for (const Diagnostic& d : report.findings) {
                const std::string text = d.code + " " + (d.file.empty() ? std::string() : d.file + (d.range.line ? ":" + std::to_string(d.range.line) : std::string()) + ": ") + d.message;
                if (d.severity == Severity::Error) log->error("{}", text);
                else if (d.severity == Severity::Warning) log->warn("{}", text);
                else log->info("{}", text);
            }
            m_status = report.healthy() ? "Project health: no errors, no warnings (" + std::to_string(report.assets) + " assets)."
                                        : "Project health: " + std::to_string(report.errors()) + " error(s), " + std::to_string(report.warnings()) +
                                              " warning(s); see Problems. The report is in .khy/health.md.";
            if (const std::filesystem::path md = project::khyDir(folder) / "health.md"; std::filesystem::exists(md)) openCode(md.string());
        });
    add("run.play", "Run", "Play the Game", "F5", tb::PlayerPlay, "The game on its own: the editor steps aside and the game gets the whole window, mouse and keys. F2 brings the editor back.",
        [this] { playGame(); });
    add("editor.close", "View", "Close Editor", "F2", tb::X, "Hide the editor; the game keeps running. F2 brings it back.", [this] { setOpen(false); });
    // Each icon in the colour of its meaning (docs/EDITOR.md "Colours").
    using C = ui::Colour;
    static const std::pair<const char*, C> tints[] = {
        { "palette.open", C::Lilac }, { "palette.goto", C::Lilac }, { "view.scene", C::Cyan }, { "view.files", C::Orange },
        { "view.search", C::Info }, { "view.systems", C::Magenta }, { "view.sideBar", C::Slate }, { "view.inspector", C::Slate },
        { "view.panel", C::Slate }, { "view.problems", C::Warn }, { "view.output", C::Info }, { "view.console", C::Teal },
        { "view.modulePanels", C::Slate }, { "view.welcome", C::Lilac }, { "view.settings", C::Slate }, { "view.code", C::Info },
        { "view.sceneTab", C::Cyan }, { "layout.reset", C::Slate }, { "edit.undo", C::Slate }, { "edit.redo", C::Slate },
        { "file.save", C::Info }, { "view.graph", C::Periwinkle }, { "graph.new", C::Periwinkle }, { "graph.example.bat", C::Good },
        { "graph.example.door", C::Good }, { "graph.save", C::Info }, { "run.toggle", C::Good }, { "run.step", C::Good }, { "problems.clear", C::Slate },
        { "problems.strict", C::Lilac }, { "problems.pauseOnError", C::Bad }, { "output.clear", C::Slate }, { "editor.close", C::Bad },
        { "edit.duplicate", C::Slate }, { "edit.copy", C::Slate }, { "edit.cut", C::Slate }, { "edit.paste", C::Slate }, { "edit.delete", C::Bad }, { "edit.dropToSurface", C::Slate }, { "view.assets", C::Lime }, { "scene.blueprint", C::Info },
    };
    for (const auto& [id, tint] : tints)
        if (const editor::Command* c = m_commands.find(id)) {
            editor::Command copy = *c;
            copy.tint = tint;
            m_commands.add(std::move(copy));
        }
}

// Up and Down move the pick a row through the Scene tree's rows as last drawn (m_rowOrder, the same rows Shift click uses);
// Shift+Up and Shift+Down pick every row from the anchor (the last row clicked or stepped to without Shift) to the row reached,
// so the pick grows one way and shrinks back the other, as in a file manager (proof-run fail on f6489df32: Shift+Down did nothing).
// Only while the tree has the keyboard and no text field is typed in (the filter, a rename).
void EditorModule::treeArrowKeys() {
    if (!m_treeFocused || m_renaming || gui::wantTextInput() || m_rowOrder.empty()) return;
    const int dir = gui::isKeyPressed(khy::Key::Down) ? 1 : gui::isKeyPressed(khy::Key::Up) ? -1 : 0;
    if (dir == 0) return;
    auto rowOf = [&](const Item& it) {
        for (size_t r = 0; r < m_rowOrder.size(); ++r)
            if (m_rowOrder[r].kind == it.kind && m_rowOrder[r].id == it.id) return int(r);
        return -1;
    };
    const int count = int(m_rowOrder.size());
    const int at = m_hasSelection ? rowOf(m_selected) : -1;
    const int to = khy::stepListIndex(count, at, dir);
    if (to < 0) return;
    const Item& reached = m_rowOrder[size_t(to)];
    m_inspectGroup.clear();
    m_piece = UINT32_MAX;
    if (gui::keyShift()) {
        int anchor = m_hasTreeAnchor ? rowOf(m_treeAnchor) : -1;
        if (anchor < 0) anchor = at >= 0 ? at : to; // no anchor in the rows: the pick grows from where it is now
        m_treeAnchor = m_rowOrder[size_t(anchor)];
        m_hasTreeAnchor = true;
        const khy::ListRange range = khy::listRange(count, anchor, to);
        std::vector<Item> rows;
        for (int r = range.first; r <= range.last; ++r) rows.push_back(m_rowOrder[size_t(r)]);
        pickWith(rows, reached);
    } else {
        m_selected = reached;
        m_hasSelection = true;
        m_alsoPicked.clear();
        m_treeAnchor = reached;
        m_hasTreeAnchor = true;
    }
    // Kept in view without the new-pick flash (that is for picks made elsewhere): the tree scrolls to it for a few frames.
    m_treeSeen = true;
    m_treeSeenKind = reached.kind;
    m_treeSeenId = reached.id;
    m_treeRevealLeft = 4;
    m_treeKeyStep = true;
}

void EditorModule::shortcuts() {
    auto chord = [](int mods, khy::Key key) { return gui::shortcut(key, mods); };
    // The Scene tree's filter keeps no undo (NoUndoRedo) but, as the active text field, still holds the Ctrl+Z and Ctrl+Y
    // routes: those keys typed in it are asked for here (proof-run fail on f6489df32: Ctrl+Z did nothing after typing there).
    const bool inFilter = std::exchange(m_filterTyping, false) && gui::keyCtrl() && !gui::keyAlt();
    const bool filterUndo = inFilter && !gui::keyShift() && gui::isKeyPressed(khy::Key::Z);
    const bool filterRedo = inFilter && (gui::isKeyPressed(khy::Key::Y) || (gui::keyShift() && gui::isKeyPressed(khy::Key::Z)));
    if (chord(gui::Mod::Ctrl, khy::Key::Z) || filterUndo) runCommand("edit.undo"); // as Edit > Undo: the status bar says what came back (G931)
    if (chord(gui::Mod::Ctrl, khy::Key::Y) || chord(gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::Z) || filterRedo) runCommand("edit.redo");
    if (chord(gui::Mod::Ctrl, khy::Key::S)) m_tab == Tab::Graph ? (void)saveGraph() : m_tab == Tab::Ui ? (void)saveUi() : m_tab == Tab::Code ? (void)saveCode() : (void)save();
    if (chord(gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::U)) m_tab = Tab::Ui;
    // Shift twice, quickly, outside a text field: Search Everything (IntelliJ's Search Everywhere).
    if (gui::isKeyPressed(khy::Key::LeftShift, false) || gui::isKeyPressed(khy::Key::RightShift, false)) {
        const double now = gui::time();
        if (m_lastShift >= 0.0 && now - m_lastShift < 0.4 && !gui::wantTextInput()) {
            runCommand("palette.goto");
            m_lastShift = -1.0;
        } else {
            m_lastShift = now;
        }
    }
    struct Key {
        int mods;
        khy::Key key;
        const char* command;
    };
    static constexpr Key keys[] = {
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::P, "palette.open" },
        { gui::Mod::Ctrl, khy::Key::P, "palette.goto" },
        { gui::Mod::Ctrl, khy::Key::B, "view.sideBar" },
        { gui::Mod::Ctrl | gui::Mod::Alt, khy::Key::B, "view.inspector" },
        { gui::Mod::Ctrl, khy::Key::J, "view.panel" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::E, "view.scene" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::F, "view.search" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::M, "view.problems" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::U, "view.output" },
        { gui::Mod::Ctrl, khy::Key::Grave, "view.console" },
        { gui::Mod::Ctrl, khy::Key::Comma, "view.settings" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::O, "view.projects" },
        { gui::Mod::Ctrl, khy::Key::G, "scene.gameInput" },
        { 0, khy::Key::F5, "run.play" },
        { 0, khy::Key::F1, "docs.help" }, // row 62 (Windows PC): the menu said F1, no key ran it
        { gui::Mod::Shift, khy::Key::F1, "help.manual" },
        { gui::Mod::Ctrl | gui::Mod::Alt, khy::Key::I, "view.assistant" },
        { gui::Mod::Ctrl, khy::Key::D, "edit.duplicate" },
        { gui::Mod::Ctrl, khy::Key::C, "edit.copy" },
        { gui::Mod::Ctrl, khy::Key::X, "edit.cut" },
        { gui::Mod::Ctrl, khy::Key::V, "edit.paste" },
        { 0, khy::Key::Delete, "edit.delete" },
        { 0, khy::Key::End, "edit.dropToSurface" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::A, "view.assets" },
        { gui::Mod::Ctrl | gui::Mod::Shift, khy::Key::Num4, "scene.blueprint" },
        { gui::Mod::Ctrl, khy::Key::Equals, "view.zoomIn" },
        { gui::Mod::Ctrl, khy::Key::Minus, "view.zoomOut" },
        { gui::Mod::Ctrl, khy::Key::Num0, "view.zoomReset" },
    };
    for (const Key& k : keys) {
        // Ctrl+C, X and V belong to a text field being typed in, and Ctrl+C to the Output panel's picked lines.
        const bool clip = k.mods == gui::Mod::Ctrl && (k.key == khy::Key::C || k.key == khy::Key::X || k.key == khy::Key::V);
        if (clip && (gui::wantTextInput() || (k.key == khy::Key::C && m_outputSelFrom))) continue;
        // In the Code view's text, Ctrl+J puts the lines in the chat (task 236) instead of hiding the bottom panel.
        if (k.key == khy::Key::J && m_tab == Tab::Code && gui::wantTextInput()) continue;
        if (chord(k.mods, k.key)) runCommand(k.command);
    }
}

// ---------------------------------------------------------------- problems

void EditorModule::pollProblems() {
    const log::ProblemCounts c = log::problemCounts();
    if (c.lastSeq == m_seenProblemSeq) return;
    const uint64_t seen = m_seenProblemSeq;
    m_seenProblemSeq = c.lastSeq;
    if (!m_prefs.pauseOnError || !m_app || m_app->isPaused()) return;
    for (const log::Problem& p : log::problems()) {
        const bool counts = p.level >= spdlog::level::err || (m_prefs.strict && p.level == spdlog::level::warn);
        if (counts && p.lastSeq > seen) {
            m_app->setPaused(true);
            m_status = "Paused on " + std::string(levelName(p.level)) + " from " + p.module + ": " + p.text;
            m_statusUntil = float(gui::time()) + 6.0f;
            log::get(name())->info("Paused: a new {} came in (Settings: pause on error)", levelName(p.level));
            return;
        }
    }
}

void EditorModule::problemsPanel() {
    if (!m_showProblems) return;
    const log::ProblemCounts counts = log::problemCounts();
    // The Code tab's problems (open files and "Check scripts") come first: they are what a game maker fixes.
    {
        auto* scripts = m_app->getModule<ScriptModule>();
        codeTick(code(), scripts ? scripts->projectFolder() : std::string());
    }
    const std::vector<Diagnostic> codeRows = codeProblems(code());
    const DiagnosticCounts codeCounts = countDiagnostics(codeRows);
    // The counts as a red and a yellow badge on the tab, not "(3)" (Kees 2026-11-24).
    const int tabErrors = int(counts.errors) + codeCounts.errors, tabWarnings = int(counts.warnings) + codeCounts.warnings;
    const std::string title = ui::tabTitle((std::string(ui::utf8(tb::AlertTriangle).s) + "  Problems").c_str(), "Problems", tabErrors, tabWarnings);
    const bool problemsOpen = gui::begin(title.c_str(), &m_showProblems);
    ui::tabBadges(tabErrors, tabWarnings);
    if (!problemsOpen) {
        gui::end();
        return;
    }
    // The toolbar: which levels, which module, strict, clear, check, copy, then the filter filling the rest of the row
    // (docs/editor-ui-guidelines.md rule 1); on a narrow panel the filter wraps to its own row (rule 7).
    const float fs = gui::fontSize();
    char label[48];
    std::snprintf(label, sizeof label, "%u##errors", counts.errors + unsigned(codeCounts.errors));
    ui::pushIconTint(ui::colour(ui::Colour::Bad));
    ui::toggle(tb::CircleX, label, &m_showErrors, "Show errors: something failed (a script stopped, a file is missing, a GPU call was wrong).");
    ui::popIconTint();
    gui::sameLine();
    std::snprintf(label, sizeof label, "%u##warnings", counts.warnings + unsigned(codeCounts.warnings + codeCounts.infos));
    ui::pushIconTint(ui::colour(m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn));
    ui::toggle(tb::AlertTriangle, label, &m_showWarnings, "Show warnings: something worked around a problem that should be fixed (zero warnings is the rule).");
    ui::popIconTint();
    ui::sameLineIfFits(fs * 9.0f);
    gui::setNextItemWidth(fs * 9.0f);
    if (gui::beginCombo("##module", m_problemModule.empty() ? "All modules" : m_problemModule.c_str())) {
        if (gui::selectable("All modules", m_problemModule.empty())) m_problemModule.clear();
        for (const std::string& m : log::modulesSeen())
            if (gui::selectable(m.c_str(), m == m_problemModule)) m_problemModule = m;
        gui::endCombo();
    }
    ui::explain("Module", "Show the problems of one module only (the name in the log line's [brackets]).");
    ui::sameLineIfFits(fs * 5.0f);
    ui::pushIconTint(ui::colour(ui::Colour::Lilac));
    if (ui::toggle(tb::Shield, "Strict", &m_prefs.strict, "Strict mode treats every warning as an error: warnings show red, count in the error badge, can pause the game (with Pause on error), and the status bar turns red while any is listed. Use it before you share or export a game; leave it off while trying things out."))
        keepPrefs();
    ui::popIconTint();
    ui::sameLineIfFits(fs * 6.0f);
    if (ui::iconButton(tb::ClearAll, "clear", "Clear the list. New problems still come in.")) runCommand("problems.clear");
    gui::sameLine();
    if (ui::iconButton(tb::ListCheck, "checkScripts", "Check every Lua script of the game with the Lua checker and list what it finds here."))
        runCommand("problems.checkScripts");
    gui::sameLine();
    const std::vector<log::Problem> all = log::problems();
    // Nothing listed: greyed, and says why (b58 clipboard sweep: it emptied the clipboard).
    gui::beginDisabled(all.empty());
    if (ui::iconButton(tb::Copy, "copy", all.empty() ? "Nothing to copy: no problems are listed, so the clipboard keeps what it holds."
                                                     : "Copy the problems shown as text, one per line, to paste into a bug report or a chat.") &&
        !all.empty()) {
        std::string text;
        for (const log::Problem& p : all)
            text += std::string(levelName(p.level)) + " [" + p.module + "] " + p.text + (p.count > 1 ? " (x" + std::to_string(p.count) + ")" : "") + "\n";
        gui::setClipboardText(text.c_str());
    }
    gui::endDisabled();
    ui::sameLineIfFits(fs * 12.0f);
    ui::icon(tb::Filter, ui::colour(ui::Colour::Muted));
    gui::sameLine();
    ui::fillNext();
    gui::inputTextWithHint("##filter", "Filter (text, module, file)", m_problemFilter, sizeof m_problemFilter);
    ui::explain("Filter", "Show only the problems whose message, module or file has this text in it (any case).");
    // Nothing logged and nothing found in the scripts: say so, and offer the check (rule 12).
    bool anyCode = false;
    for (const Diagnostic& d : codeRows) anyCode = anyCode || d.severity != Severity::Hint;
    const std::vector<rulebook::SoftLockProblem> softLocks = rulebook::softLockProblems();
    if (all.empty() && !anyCode && softLocks.empty()) {
        ui::emptyState(tb::CircleCheck, "No problems", "No warnings or errors were logged, and the open files and scripts check clean.");
        if (ui::button(tb::ListCheck, "Check scripts", "Check every Lua script of the game with the Lua checker and list what it finds here."))
            runCommand("problems.checkScripts");
        gui::end();
        return;
    }
    const std::string filter = lowerCase(m_problemFilter);
    int shown = 0;
    const int flags = gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::Resizable | gui::TableFlags::SizingStretchProp |
                                  gui::TableFlags::BordersInnerV;
    if (gui::beginTable("problems", 6, flags)) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("##level", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 1.4f);
        gui::tableSetupColumn("Message", gui::TableColumnFlags::WidthStretch, 6.0f);
        gui::tableSetupColumn("Source", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 5.0f);
        gui::tableSetupColumn("Module", gui::TableColumnFlags::WidthStretch, 1.2f);
        gui::tableSetupColumn("Where", gui::TableColumnFlags::WidthStretch, 1.4f);
        gui::tableSetupColumn("Times", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 4.0f);
        // The header row by hand, so each column says what it holds (readability crawl b33: the headers had no tooltip).
        static constexpr const char* kHeads[] = { "##level", "Message", "Source", "Module", "Where", "Times" };
        static constexpr const char* kHeadTips[] = {
            "Red: an error, something failed. Yellow: a warning, something was worked around. Click to sort by it.",
            "What went wrong, in words. Click a row to jump to where it happened; click here to sort by it.",
            "Where it came from: a script, a data file, the UI or the engine. Click to sort by it.",
            "The part of the engine that reported it (the name in the log line's [brackets]). Click to sort by it.",
            "The file and line, or the thing in the scene, that caused it. Click a row to go there.",
            "How many times the same problem came in since it was first listed. Click to sort by it.",
        };
        gui::tableNextRow(gui::TableRowFlags::Headers);
        for (int col = 0; col < 6; ++col) {
            if (!gui::tableSetColumnIndex(col)) continue;
            gui::tableHeader(kHeads[col]);
            ui::tip(kHeadTips[col]);
        }
        // The Code tab's rows: one per problem in a script, data or UI file; a click opens it on that line.
        for (size_t i = 0; i < codeRows.size(); ++i) {
            const Diagnostic& d = codeRows[i];
            const bool warn = d.severity != Severity::Error;
            if (d.severity == Severity::Hint) continue;
            if ((warn && !m_showWarnings) || (!warn && !m_showErrors)) continue;
            if (!m_problemModule.empty() && m_problemModule != "Code") continue;
            if (!filter.empty() && lowerCase(d.message + " " + d.source + " " + d.file).find(filter) == std::string::npos) continue;
            ++shown;
            gui::tableNextRow();
            gui::pushId(int(i) + 1000000);
            gui::tableNextColumn();
            const bool red = !warn || m_prefs.strict;
            ui::icon(warn ? tb::AlertTriangle : tb::CircleX, ui::colour(red ? ui::Colour::Bad : warn && d.severity == Severity::Info ? ui::Colour::Info : ui::Colour::Warn));
            gui::tableNextColumn();
            ui::pushFont(ui::font(ui::Font::Code));
            const std::string text = d.code.empty() ? d.message : d.message + "  [" + d.code + "]";
            const bool go = ui::wrappedRow(text.c_str()); // long messages wrap in their cell (docs/editor-ui-guidelines.md rule 7)
            gui::popFont();
            ui::explain(d.message.c_str(), d.tip.empty() ? "Click to open the file on this line." : (d.tip + " Click to open the file on this line.").c_str());
            if (go && openCode(d.file)) codeGoTo(code(), d.file, d.range.line, d.range.col);
            gui::tableNextColumn();
            gui::textColored(colourVec(ui::Colour::Lilac), "%s", d.source.c_str());
            ui::explain(("Source: " + d.source).c_str(), "Who found it: lua-check (the engine's Lua checker), json, yaml, markup or rcss (the Code tab's own checks), "
                                                         "clangd or a Lua language server.");
            gui::tableNextColumn();
            gui::textDisabled("Code");
            gui::tableNextColumn();
            ui::pushFont(ui::font(ui::Font::Code));
            gui::textColored(colourVec(ui::Colour::Lilac), "%s:%d", std::filesystem::path(d.file).filename().string().c_str(), d.range.line);
            gui::popFont();
            ui::explain("Where it is", d.file.c_str());
            gui::tableNextColumn();
            gui::popId();
        }
        // Level soft locks (task 212b): a level a player can get stuck in, with a button for the fix that is safe to apply.
        for (const rulebook::SoftLockProblem& sl : softLocks) {
            if (!m_showWarnings || (!m_problemModule.empty() && m_problemModule != "Level")) continue;
            const std::string text = (sl.fixed ? "Fixed: " : "Soft lock: ") + sl.cause;
            if (!filter.empty() && lowerCase(text + " " + sl.source + " level").find(filter) == std::string::npos) continue;
            ++shown;
            gui::tableNextRow();
            gui::pushId(sl.id + 2000000);
            gui::tableNextColumn();
            ui::icon(sl.fixed ? tb::CircleCheck : tb::AlertTriangle, ui::colour(sl.fixed ? ui::Colour::Good : (m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn)));
            gui::tableNextColumn();
            ui::pushFont(ui::font(ui::Font::Code));
            ui::wrappedRow(text.c_str());
            gui::popFont();
            ui::explain("Soft lock", (sl.trace + (sl.fixes.empty() ? std::string() : "To fix it: " + sl.fixes[0])).c_str());
            if (sl.fixed) {
                ui::hint(("Fixed in the checked grid. The game picks it up with rulebook.fixedRows(\"" + sl.source + "\").").c_str());
            } else if (!sl.safe.empty()) {
                if (ui::button(tb::Tool, sl.safe[0].title.c_str(),
                               "Apply this fix to the level's grid. It was tried first: with it the level passes every rule of its book. The fixed rows reach the game through rulebook.fixedRows."))
                    if (!rulebook::applySoftLockFix(sl.id)) m_status = "That fix could not be applied.";
            } else if (!sl.fixes.empty()) {
                ui::hint(("No fix can be applied by a click (it changes the level design): " + sl.fixes[0]).c_str());
            }
            gui::tableNextColumn();
            gui::textColored(colourVec(ui::Colour::Lilac), "rule book");
            ui::explain("Source: rule book", "The level's rule book found a way to get stuck (rulebook.check).");
            gui::tableNextColumn();
            gui::textDisabled("Level");
            gui::tableNextColumn();
            gui::textColored(colourVec(ui::Colour::Lilac), "%s", sl.source.c_str());
            gui::tableNextColumn();
            gui::popId();
        }
        // Newest first, as a list that grows while the game runs.
        for (auto it = all.rbegin(); it != all.rend(); ++it) {
            const log::Problem& p = *it;
            const bool warn = p.level == spdlog::level::warn;
            if ((warn && !m_showWarnings) || (!warn && !m_showErrors)) continue;
            if (!m_problemModule.empty() && p.module != m_problemModule) continue;
            if (!filter.empty() && lowerCase(p.text + " " + p.module + " " + p.file).find(filter) == std::string::npos) continue;
            ++shown;
            gui::tableNextRow();
            gui::pushId(int(p.lastSeq));
            gui::tableNextColumn();
            const bool red = !warn || m_prefs.strict;
            ui::icon(warn ? tb::AlertTriangle : tb::CircleX, ui::colour(red ? ui::Colour::Bad : ui::Colour::Warn));
            gui::tableNextColumn();
            ui::pushFont(ui::font(ui::Font::Code));
            ui::wrappedRow(p.text.c_str());
            gui::popFont();
            char when[160];
            std::snprintf(when, sizeof when, "%s from %s. First at %.1f s, last at %.1f s after the start, %u time%s.%s", levelName(p.level), p.module.c_str(),
                          p.first, p.last, p.count, p.count == 1 ? "" : "s", m_prefs.strict && warn ? " Strict mode counts it as an error." : "");
            ui::explain(p.text.c_str(), when);
            if (gui::beginPopupContextItem("row")) {
                if (ui::menuItem(tb::Copy, "Copy message", nullptr, false, "Copy this problem's message.")) gui::setClipboardText(p.text.c_str());
                if (!p.file.empty() && ui::menuItem(tb::FileArrowRight, "Copy location", nullptr, false, "Copy file:line, to open it in your code editor."))
                    gui::setClipboardText((p.file + ":" + std::to_string(p.line)).c_str());
                if (ui::menuItem(tb::Filter, "Only this module", nullptr, false, "Show only this module's problems.")) m_problemModule = p.module;
                gui::endPopup();
            }
            gui::tableNextColumn();
            // Every row says who found it. In phase 1 that is the log; the Lua
            // checker (lua-check, lua-runtime), the graph checker (node-graph)
            // and clangd (cpp) add their own rows here in later phases.
            gui::textColored(colourVec(ui::Colour::Slate), "log");
            ui::explain("Source: log", "Found in the engine's log: a module logged a warning or an error.");
            gui::tableNextColumn();
            gui::textDisabled("%s", p.module.c_str());
            gui::tableNextColumn();
            if (!p.file.empty()) {
                ui::pushFont(ui::font(ui::Font::Code));
                gui::textColored(colourVec(ui::Colour::Lilac), "%s:%d", p.file.c_str(), p.line);
                gui::popFont();
                ui::explain("Where it came from", "The file and line named in the message.");
            }
            gui::tableNextColumn();
            if (p.count > 1) gui::text("x%u", p.count);
            gui::popId();
        }
        if (shown == 0) { // all hidden by the filter, the module or the level toggles: one row says so, under the headers
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::tableNextColumn();
            ui::hint("No problems match the filter, the module or the levels shown.");
        }
        gui::endTable();
    }
    gui::end();
}

void EditorModule::outputPanel() {
    if (!m_showOutput) return;
    // Take in what came since the last frame, keeping the last kKeptEntries.
    const uint64_t since = std::max(m_outputSeq, m_outputClearedAt);
    std::vector<log::Entry> fresh = log::entriesSince(since);
    if (!fresh.empty()) {
        m_outputSeq = fresh.back().seq;
        m_output.insert(m_output.end(), std::make_move_iterator(fresh.begin()), std::make_move_iterator(fresh.end()));
        if (m_output.size() > log::kKeptEntries) m_output.erase(m_output.begin(), m_output.begin() + std::ptrdiff_t(m_output.size() - log::kKeptEntries));
    }
    const std::string title = std::string(ui::utf8(tb::FileText).s) + "  Output" + kOutput;
    if (!gui::begin(title.c_str(), &m_showOutput)) {
        gui::end();
        return;
    }
    gui::setNextItemWidth(gui::fontSize() * 10.0f);
    if (gui::beginCombo("##channel", m_outputModule.empty() ? "All modules" : m_outputModule.c_str())) {
        if (gui::selectable("All modules", m_outputModule.empty())) m_outputModule.clear();
        for (const std::string& m : log::modulesSeen())
            if (gui::selectable(m.c_str(), m == m_outputModule)) m_outputModule = m;
        gui::endCombo();
    }
    ui::explain("Channel", "Which module's messages to show, like VS Code's Output channels.");
    gui::sameLine();
    static constexpr const char* kLevels[] = { "trace", "debug", "info", "warning", "error" };
    gui::setNextItemWidth(gui::fontSize() * 6.0f);
    gui::combo("##level", &m_outputLevel, kLevels, 5);
    ui::explain("Lowest level", "Show messages of this level and above. The engine logs info and above unless started with more.");
    gui::sameLine();
    ui::icon(tb::Filter, ui::colour(ui::Colour::Muted));
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 12.0f);
    gui::inputTextWithHint("##filter", "Filter", m_outputFilter, sizeof m_outputFilter);
    ui::explain("Filter", "Show only the lines with this text in them (any case).");
    gui::sameLine();
    ui::toggle(tb::TextWrap, "##wrap", &m_outputWrap, "Wrap long lines instead of scrolling sideways.");
    gui::sameLine();
    ui::toggle(tb::ArrowDown, "##follow", &m_outputFollow, "Follow: keep the newest line in view while messages come in.");
    gui::sameLine();
    if (ui::iconButton(tb::ClearAll, "clear", "Empty this panel. The messages stay in the log file and the terminal.")) runCommand("output.clear");
    // A console look: a near-black well with a frame, a monospace face, a
    // level tag per line in its own colour, and a red or amber bar beside
    // warnings and errors, so the panel reads as a terminal at a glance
    // (it was plain text on the panel colour). Fixed colours, not the theme's:
    // a console stays dark in a light theme too, as terminals do.
    //
    // Darker and solid since 158-4 (Kees: "it needs a darker background,
    // scrolling text is not comfortable to look at"), and lines can be picked
    // and copied: click a line, Shift+click to pick a run, Ctrl+C or the
    // right-click menu copies them as text (time, level, module, message).
    const uint32_t kConsoleBack = ui::srgb(0.024f, 0.022f, 0.034f), kConsoleEdge = ui::srgb(0.22f, 0.2f, 0.3f), kConsoleText = ui::srgb(0.86f, 0.85f, 0.9f);
    gui::pushStyleColor(gui::StyleColor::ChildBg, kConsoleBack);
    gui::pushStyleColor(gui::StyleColor::Border, kConsoleEdge);
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(gui::fontSize() * 0.5f, gui::fontSize() * 0.35f));
    gui::pushStyleVar(gui::StyleVar::ChildRounding, gui::fontSize() * 0.25f);
    gui::pushStyleVar(gui::StyleVar::ChildBorderSize, 1.0f);
    gui::beginChild("lines", glm::vec2(0, 0), gui::ChildFlags::Borders | gui::ChildFlags::AlwaysUseWindowPadding, m_outputWrap ? 0 : gui::WindowFlags::HorizontalScrollbar);
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(gui::style().itemSpacing.x, 1.0f));
    ui::pushFont(ui::font(ui::Font::Code));
    gui::pushStyleColor(gui::StyleColor::Text, kConsoleText);
    const std::string filter = lowerCase(m_outputFilter);
    gui::DrawList dl = gui::windowDrawList();
    dl.channelsSplit(2); // 0: line backgrounds (picked, warning tint), 1: the text over them
    dl.channelsSetCurrent(1);
    const float barW = std::max(2.0f, gui::fontSize() * 0.18f);
    const float left = gui::windowPos().x + 1.0f;
    const uint64_t selLo = std::min(m_outputSelFrom, m_outputSelTo), selHi = std::max(m_outputSelFrom, m_outputSelTo);
    const bool linesHovered = gui::isWindowHovered(gui::HoveredFlags::ChildWindows);
    std::vector<const log::Entry*> shown;
    shown.reserve(m_output.size());
    auto lineText = [](const log::Entry& e) {
        const char* lv = e.level >= spdlog::level::err ? "ERR " : e.level == spdlog::level::warn ? "WARN" : e.level == spdlog::level::info ? "INFO" : e.level == spdlog::level::debug ? "DBUG" : "TRCE";
        char head[48];
        std::snprintf(head, sizeof head, "%8.2f %s ", e.seconds, lv);
        return std::string(head) + "[" + e.module + "] " + e.text;
    };
    for (const log::Entry& e : m_output) {
        if (int(e.level) < m_outputLevel) continue;
        if (!m_outputModule.empty() && e.module != m_outputModule) continue;
        if (!filter.empty() && lowerCase(e.text).find(filter) == std::string::npos) continue;
        shown.push_back(&e);
    }
    auto drawLine = [&](const log::Entry& e) {
        const bool err = e.level >= spdlog::level::err, warn = e.level == spdlog::level::warn, quiet = e.level < spdlog::level::info;
        const ui::Colour hue = err || (warn && m_prefs.strict) ? ui::Colour::Bad : warn ? ui::Colour::Warn : quiet ? ui::Colour::Slate : ui::Colour::Info;
        const char* tag = err ? "ERR " : warn ? "WARN" : e.level == spdlog::level::info ? "INFO" : e.level == spdlog::level::debug ? "DBUG" : "TRCE";
        const float y0 = gui::cursorScreenPos().y;
        gui::textColored(gui::toVec4(ui::srgb(0.45f, 0.43f, 0.52f)), "%8.2f", e.seconds);
        gui::sameLine();
        gui::textColored(colourVec(hue), "%s", tag);
        gui::sameLine();
        gui::textColored(colourVec(ui::Colour::Lilac), "[%s]", e.module.c_str());
        gui::sameLine();
        if (err || warn || quiet) gui::pushStyleColor(gui::StyleColor::Text, quiet ? ui::srgb(0.55f, 0.533f, 0.61f) : ui::colour(hue));
        if (m_outputWrap) gui::textWrapped("%s", e.text.c_str());
        else gui::textUnformatted(e.text.c_str());
        if (err || warn || quiet) gui::popStyleColor();
        const float y1 = gui::itemRectMax().y;
        const glm::vec2 lineLo(left, y0), lineHi(left + std::max(gui::windowWidth(), gui::itemRectMax().x - left), y1 + 1.0f);
        dl.channelsSetCurrent(0);
        const bool picked = selLo && e.seq >= selLo && e.seq <= selHi;
        if (picked) dl.addRectFilled(lineLo, lineHi, ui::colour(ui::Colour::Violet, 0.55f));
        else if (err || warn) dl.addRectFilled(glm::vec2(left + barW, y0), glm::vec2(left + gui::windowWidth(), y1), ui::colour(hue, 0.015f)); // blended in linear light: a little goes a long way on near black
        if (err || warn) dl.addRectFilled(glm::vec2(left, y0), glm::vec2(left + barW, y1), ui::colour(hue));
        dl.channelsSetCurrent(1);
        if (linesHovered && gui::isMouseHoveringRect(lineLo, lineHi)) {
            if (gui::isMouseClicked(khy::MouseButton::Left)) {
                if (gui::keyShift() && m_outputSelFrom) m_outputSelTo = e.seq;
                else m_outputSelFrom = m_outputSelTo = e.seq;
            } else if (gui::isMouseClicked(khy::MouseButton::Right) && !picked) {
                m_outputSelFrom = m_outputSelTo = e.seq; // the menu acts on the line under the mouse
            }
        }
    };
    // Only the lines in view are drawn (the log keeps 4000; task 113). Wrapped lines differ in height, so with
    // Wrap on every line is laid out.
    if (m_outputWrap) {
        for (const log::Entry* e : shown) drawLine(*e);
    } else {
        gui::ListClipper clip;
        clip.begin(int(shown.size()));
        while (clip.step())
            for (int i = clip.displayStart; i < clip.displayEnd; ++i) drawLine(*shown[size_t(i)]);
    }
    dl.channelsMerge();
    auto copyLines = [&](bool all) {
        std::string text;
        int n = 0;
        for (const log::Entry* e : shown)
            if (all || (e->seq >= std::min(m_outputSelFrom, m_outputSelTo) && e->seq <= std::max(m_outputSelFrom, m_outputSelTo))) {
                text += lineText(*e);
                text += '\n';
                ++n;
            }
        gui::setClipboardText(text.c_str());
        m_status = "Copied " + std::to_string(n) + (n == 1 ? " line" : " lines");
        m_statusUntil = float(gui::time()) + 3.0f;
    };
    if (linesHovered || gui::isWindowFocused()) {
        const bool ctrl = gui::keyCtrl();
        if (ctrl && gui::isKeyPressed(khy::Key::A, false) && !shown.empty()) {
            m_outputSelFrom = shown.front()->seq;
            m_outputSelTo = shown.back()->seq;
        }
        if (ctrl && gui::isKeyPressed(khy::Key::C, false) && m_outputSelFrom) copyLines(false);
        if (gui::isKeyPressed(khy::Key::Escape, false)) m_outputSelFrom = m_outputSelTo = 0;
    }
    if (gui::beginPopupContextWindow("lineMenu", gui::PopupFlags::MouseButtonRight)) {
        ui::pushFont(ui::font(ui::Font::Ui));
        // Icons like every other right-click menu (Kees 2026-11-25: an entry without one looks unfinished).
        gui::beginDisabled(m_outputSelFrom == 0);
        if (ui::menuItem(tb::Copy, m_outputSelFrom != m_outputSelTo ? "Copy picked lines" : "Copy line", "Ctrl+C", false,
                         "Copies the picked lines (click a line, Shift+click another) as text.")) copyLines(false);
        gui::endDisabled();
        if (ui::menuItem(tb::ClipboardCopy, "Copy all shown", nullptr, false, "Copies every line the filters show now, as text.")) copyLines(true);
        gui::beginDisabled(shown.empty());
        if (ui::menuItem(tb::SelectAll, "Pick all shown", "Ctrl+A", false, "Picks every line the filters show now.")) {
            m_outputSelFrom = shown.front()->seq;
            m_outputSelTo = shown.back()->seq;
        }
        gui::endDisabled();
        gui::beginDisabled(m_outputSelFrom == 0);
        if (ui::menuItem(tb::Deselect, "Unpick", "Esc", false, "Picks no line.")) m_outputSelFrom = m_outputSelTo = 0;
        gui::endDisabled();
        gui::popFont();
        gui::endPopup();
    }
    gui::popStyleColor();
    gui::popFont();
    gui::popStyleVar();
    if (m_outputFollow && !fresh.empty()) gui::setScrollHereY(1.0f);
    gui::endChild();
    gui::popStyleVar(3);
    gui::popStyleColor(2);
    gui::end();
}

// ---------------------------------------------------------------- menu bar, activity bar, status bar

void EditorModule::startPlaying() {
    if (!m_app) return;
    // The title menu freezes the game: Play it as a player would, then lift any pause that is left (the editor's own, or
    // "pause on error"). The b62 download run: "Ctrl+G play" handed over the keys, but the game stayed on its paused title.
    if (auto* shell = m_app->getModule<GameShellModule>()) shell->play();
    if (auto* shell = m_app->getModule<GameShellModule>(); !shell || !shell->menuOpen()) m_app->setPaused(false);
    m_pauseAskedFrame = gui::frameCount();
}

void EditorModule::playGame() {
    if (!m_app) return;
    // Play after an earlier run starts the game over (Kees 2026-12-09: "why does the game start in the middle of the
    // match? ... from the main menu you should see the guys in the warehouse"): the scripts load again, as at launch.
    // The first Play of a session has nothing to start over. Off with the Play menu's "Start the game over each time".
    if (m_playedBefore && m_prefs.playRestarts)
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->reloadAll();
    m_playedBefore = true;
    // Play from the title menu (the default, as a player starts the game; Unreal's "Play from: Default Player Start",
    // Godot's "Run Project" against "Run Current Scene"): the game's title shows, with its Play, Settings and Quit.
    // A game with no title menu (no GameShellModule) has nothing to show, so it simply runs.
    auto* shell = m_app->getModule<GameShellModule>();
    if (m_prefs.playFromTitle && shell) {
        if (!shell->onTitle()) shell->showTitle();
        if (!shell->menuOpen()) m_app->setPaused(false);
        m_pauseAskedFrame = gui::frameCount();
    } else {
        startPlaying();
    }
    setOpen(false);
    m_playHintUntil = platform::ticksMs() + 5000; // determinism: ok (how long the editor's on-screen hint stays; nothing in the game reads it)
}

void EditorModule::playHint() {
    const uint64_t now = platform::ticksMs(); // determinism: ok (the editor hint's timer, UI only)
    if (m_open || now >= m_playHintUntil) return;
    const float left = float(m_playHintUntil - now) / 1000.0f;
    const float a = std::clamp(left, 0.0f, 1.0f); // fades out over its last second
    const char* text = "Playing.  F2: back to the editor";
    const gui::Viewport* vp = gui::mainViewport();
    gui::Font* font = ui::font(ui::Font::Heading);
    const float size = gui::fontLoadedSize(font);
    const glm::vec2 sz = gui::fontTextSize(font, size, text);
    const float pad = size * 0.6f;
    const glm::vec2 at(vp->pos.x + (vp->size.x - sz.x) * 0.5f, vp->pos.y + size * 1.5f);
    gui::DrawList dl = gui::foregroundDrawList();
    dl.addRectFilled(glm::vec2(at.x - pad, at.y - pad * 0.6f), glm::vec2(at.x + sz.x + pad, at.y + sz.y + pad * 0.6f), ui::colour(ui::Colour::Night, 0.8f * a), pad);
    dl.addText(font, size, at, ui::colour(ui::Colour::Mist, a), text);
}

void EditorModule::playControls() {
    Application& app = *m_app;
    {
        // The big one: the game on its own, as a player sees it.
        const Tint t(ui::Colour::Good);
        const bool words = m_tab != Tab::Scene || m_barLevel < 2;
        const char* playTip = m_prefs.playFromTitle
                                  ? "Play the game on its own (F5), from its title menu as a player starts it: the editor steps aside and the game gets the whole window, the mouse and the keys. F2 brings the editor back. The arrow beside it picks where Play starts."
                                  : "Play the game on its own (F5), straight into the scene as it is now (past the title menu): the editor steps aside and the game gets the whole window, the mouse and the keys. F2 brings the editor back. The arrow beside it picks where Play starts.";
        if (ui::button(tb::PlayerPlay, words ? "Play" : "##playGame", playTip)) playGame();
    }
    gui::sameLine(0.0f, 1.0f);
    {
        // Where Play starts, as other engines offer it (Godot: Run Project / Run Current Scene; Unreal: Play from).
        const Tint t(ui::Colour::Good);
        if (ui::iconButton(tb::ChevronDown, "playFrom", m_prefs.playFromTitle ? "Play starts at the title menu. Click to choose." : "Play starts in the current scene. Click to choose."))
            gui::openPopup("##playFromMenu");
        if (gui::beginPopup("##playFromMenu")) {
            gui::textDisabled("Play starts");
            if (ui::selectable(tb::LayoutList, "From the title menu", m_prefs.playFromTitle,
                               "The game's own title menu first (Play, Settings, Quit), as a player sees it when they start the game.")) {
                m_prefs.playFromTitle = true;
                editor::savePrefs(m_prefs);
            }
            if (ui::selectable(tb::PlayerPlay, "In the current scene", !m_prefs.playFromTitle,
                               "Straight into the game as it is now, past the title menu (its Play pressed for you).")) {
                m_prefs.playFromTitle = false;
                editor::savePrefs(m_prefs);
            }
            gui::separator();
            if (ui::selectable(tb::Refresh, "Start the game over each time", m_prefs.playRestarts,
                               "Play after a run loads the game again (scripts reloaded), so you start at its beginning, not in the middle of the last match. Off: Play carries on where the game was paused.")) {
                m_prefs.playRestarts = !m_prefs.playRestarts;
                editor::savePrefs(m_prefs);
            }
            gui::endPopup();
        }
    }
    gui::sameLine();
    if (app.isPaused()) {
        const Tint t(ui::Colour::Good);
        if (ui::iconButton(tb::PlayerPlay, "play", "Play: the paused game runs again from where it stopped (F5).")) {
            app.setPaused(false);
            m_pauseAskedFrame = gui::frameCount();
        }
    } else {
        const Tint t(ui::Colour::Warn);
        if (ui::iconButton(tb::PlayerPause, "pause", "Pause: the game stops but stays drawn, so it can be looked at.")) {
            app.setPaused(true);
            m_pauseAskedFrame = gui::frameCount();
        }
    }
    gui::sameLine();
    gui::beginDisabled(!app.isPaused());
    {
        const Tint t(ui::Colour::Info);
        if (ui::iconButton(tb::ArrowForward, "step", "Runs the paused game for exactly one frame and stops again, so you can watch a fast thing (a throw, a hit) move step by step. Does nothing while the game runs: press Pause first.")) app.stepOneFrame();
    }
    gui::endDisabled();
}

void EditorModule::chrome() {
    if (!m_open || !m_app || installerActive() || startScreenActive() || assistantAlone()) return;
    menuBar();
    scenePopups();
    aboutPopup();
    statusBar();
    activityBar();
}

namespace editor {

// A picture in runtime/assets/branding/ for the theme in use: <name>-dark[-<suffix>].png on dark themes (light art),
// <name>-light[-<suffix>].png on light ones.
static std::string brandImage(const char* name, const std::string& suffix) {
    const uint32_t night = ui::themeHex(ui::theme(), ui::Colour::Night);
    const bool lightTheme = 299u * ((night >> 16) & 0xffu) + 587u * ((night >> 8) & 0xffu) + 114u * (night & 0xffu) > 128000u;
    const char* base = runtimeBasePath();
    return std::string(base ? base : "") + "assets/branding/" + name + (lightTheme ? "-light" : "-dark") + (suffix.empty() ? "" : "-" + suffix) + ".png";
}

// The engine's mark: Khymera's reduced isotipo (no particles, for small sizes), in a `size` square at the cursor, the
// light art on dark themes and the dark art on light ones. assets/branding/mark-<theme>-<px>.png, each made from the
// logo with a proper filter (tools/branding/make_icons.py). The size made just below this one is drawn pixel for pixel,
// centred, when it is close (sharp); else the next size up is shrunk a little. Never recoloured or stretched
// (docs/BRANDING.md).
void engineLogo(float size) {
    const glm::vec2 at = gui::cursorScreenPos();
    gui::dummy(glm::vec2(size, size));
    static const int made[] = { 16, 20, 24, 28, 32, 40, 48, 56, 64, 72, 80, 96, 128, 160, 192, 256, 512 };
    int pick = made[std::size(made) - 1];
    float drawn = size;
    for (int px : made)
        if (float(px) >= size) {
            pick = px;
            break;
        }
    for (int i = int(std::size(made)) - 1; i >= 0; --i)
        if (float(made[i]) <= size) {
            if (float(made[i]) >= size * 0.85f) {
                pick = made[i];
                drawn = float(made[i]);
            }
            break;
        }
    if (const gui::TextureId id = gui::imageFile(brandImage("mark", std::to_string(pick)))) {
        const glm::vec2 corner = glm::floor(at + glm::vec2((size - drawn) * 0.5f));
        gui::windowDrawList().addImage(id, corner, corner + glm::vec2(drawn));
    }
}

// The whole logo (mark, KHYMERA, GAME ENGINE), `width` wide and at least 120 (the brand manual's smallest size), at the
// cursor, for the current theme.
void engineLogoFull(float width) {
    width = std::max(width, 120.0f);
    const float height = std::round(width * 509.0f / 520.0f); // logo-<theme>.png's shape: the art and its 4 px clear border
    const glm::vec2 at = gui::cursorScreenPos();
    gui::dummy(glm::vec2(width, height));
    if (const gui::TextureId id = gui::imageFile(brandImage("logo", ""))) gui::windowDrawList().addImage(id, at, at + glm::vec2(width, height));
}

// Who makes the engine, as the company shows itself: "A product of" and its logo (kk-signature-<theme>.png,
// tools/branding/make_icons.py), `width` wide at the cursor. Falls back to the words when the picture is missing.
void kompasSignature(float width) {
    const float height = std::round(width * 158.0f / 696.0f); // the picture's own shape, with its 4 px clear border
    const glm::vec2 at = gui::cursorScreenPos();
    if (const gui::TextureId id = gui::imageFile(brandImage("kk-signature", ""))) {
        gui::dummy(glm::vec2(width, height));
        gui::windowDrawList().addImage(id, at, at + glm::vec2(width, height));
        gui::setItemTooltip("%s", branding::kProductLine);
    } else {
        gui::textDisabled("%s", branding::kProductLine);
    }
}

} // namespace editor

void EditorModule::menuBar() {
    Application& app = *m_app;
    // As high as the status bar (Kees 2026-11-27: "the top bar looks very tight"): a taller bar, its items centred in it.
    gui::pushStyleVar(gui::StyleVar::FramePadding, glm::vec2(gui::style().framePadding.x, std::round(gui::fontSize() * 0.65f)));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    const bool shown = gui::beginMainMenuBar();
    gui::popStyleVar();
    if (!shown) {
        gui::popStyleVar();
        return;
    }
    // The menus keep the bar's padding (their words sit in its middle); the logo and the buttons get the normal size,
    // moved down to the middle.
    // At least 24 wide: the brand manual's smallest size for the mark.
    const float barTop = gui::cursorPosY(), logo = std::max(24.0f, std::round(gui::windowHeight() * 0.72f));
    gui::beginGroup(); // the group starts at the bar's top, so the menus after it stay level
    gui::setCursorPosY(barTop + std::round((gui::windowHeight() - logo) * 0.5f));
    editor::engineLogo(logo); // whole pixels: a size made for it is drawn 1:1
    gui::endGroup();
    ui::explain(branding::kEngineName, "The editor runs on top of the game: F2 shows and hides it, and the game keeps running underneath.");
    auto item = [this](const char* id) {
        const editor::Command* c = m_commands.find(id);
        if (!c) return;
        const Tint t(c->tint);
        if (ui::menuItem(c->icon, c->title.c_str(), c->shortcut.empty() ? nullptr : c->shortcut.c_str(), false, c->tip.c_str()) && m_commands.isEnabled(*c)) c->run();
    };
    if (ui::beginMenu({}, "File", "Save, settings, and closing the editor.")) {
        item("file.launcher");
        item("view.projects");
        // Starter kits (kits/README.md): the 3D base or the 2D base added to this project, on purpose.
        if (ui::beginMenu(tb::Box, "Import Starter Kit", "Add a starter kit to this game: the 3D base (a character and a small world) or the 2D base (a tile level and a hero). Your own files are never overwritten.")) {
            const std::filesystem::path repo = projects::findRepo(programsRoot());
            const std::filesystem::path project = currentProjectFolder();
            const std::vector<projects::Kit> kits = projects::kits(repo);
            if (kits.empty() || project.empty()) gui::textDisabled(project.empty() ? "No project is open." : "No kits/ folder next to this program.");
            for (const projects::Kit& k : kits) {
                if (k.name == "blank") continue; // nothing to add
                if (ui::menuItem(k.own ? tb::Package : k.name == "2d_base" ? tb::LayoutGrid : tb::Cube, (k.title + "...").c_str(), nullptr, false, k.description.c_str())) {
                    importKit(k.name);
                }
            }
            gui::endMenu();
        }
        // G66: the open project saved as a starter kit of this person's own, offered by New project and Import Starter Kit
        // from then on (projects::exportKit, kits/README.md).
        if (ui::beginMenu(tb::PackageExport, "Export as Starter Kit",
                          "Save this game as a starter kit of your own. New project then offers it as a start for other games, "
                          "and File > Import Starter Kit adds it to a game you already have.")) {
            const std::filesystem::path project = currentProjectFolder();
            const std::filesystem::path into = projects::ownKitsFolder();
            if (project.empty()) gui::textDisabled("No project is open.");
            else {
                // The game's name as a start, once when the menu opens: an emptied box stays empty (b58 sweep: it refilled
                // itself, and Export then replaced a kit named after the game).
                if (gui::isWindowAppearing()) {
                    if (!m_kitTitle[0]) std::snprintf(m_kitTitle, sizeof m_kitTitle, "%s", projects::titleOf(project.filename().string()).c_str());
                    m_kitReplace.clear();
                }
                gui::text("Kit name");
                gui::setNextItemWidth(gui::fontSize() * 16.0f);
                gui::inputTextWithHint("##kitTitle", "My starter kit", m_kitTitle, sizeof m_kitTitle);
                ui::tip("The name New project shows on the kit's tile. The kit's folder is named after it.");
                gui::text("What it starts a game with");
                gui::setNextItemWidth(gui::fontSize() * 16.0f);
                gui::inputTextWithHint("##kitDescription", "A hero, a level and its rules", m_kitDescription, sizeof m_kitDescription);
                ui::tip("A sentence under the kit's name on New project, so you know later what is in it.");
                const std::string folder = projects::folderNameOf(m_kitTitle);
                if (folder.empty()) ui::hintf("Enter a name for the kit (letters or digits).");
                else gui::textDisabled("Saved in %s", (into / folder).string().c_str());
                std::error_code kitEc;
                const bool exists = !folder.empty() && !into.empty() && std::filesystem::exists(into / folder / "kit.json", kitEc);
                if (m_kitReplace != folder) m_kitReplace.clear(); // the name changed: ask again
                // An engine kit's name, said before the click (b58 sweep: "3d base" made a second "3D base").
                bool engineName = false;
                if (!folder.empty())
                    for (const projects::Kit& k : projects::kits(projects::findRepo(programsRoot())))
                        engineName = engineName || (!k.own && (k.name == folder || projects::folderNameOf(k.title) == folder));
                if (engineName)
                    ui::message(ui::Colour::Warn, ("\"" + std::string(m_kitTitle) + "\" is the name of a kit that comes with the engine. Pick another name.").c_str());
                if (exists && !engineName) ui::message(ui::Colour::Warn, ("You already have a kit named \"" + folder + "\". " +
                                                           (m_kitReplace.empty() ? "Export kit asks before it replaces it."
                                                                                 : "Click Replace kit to replace it, or change the name.")).c_str());
                gui::beginDisabled(folder.empty() || engineName);
                const bool confirming = exists && m_kitReplace == folder;
                bool go = ui::button(tb::PackageExport, confirming ? "Replace kit" : "Export kit",
                               confirming ? "Replace your kit of this name with this game's files. The old kit's files are gone after this."
                                          : "Copy this game's files (all but game.json, README.md, hidden folders and build outputs) into the kit. "
                                            "If you have a kit of this name, it asks first.");
                if (go && exists && !confirming) {
                    m_kitReplace = folder; // the next click replaces it
                    go = false;
                }
                if (go) {
                    m_kitReplace.clear();
                    std::filesystem::path made;
                    std::string why;
                    if (projects::exportKit(projects::findRepo(programsRoot()), project, into, m_kitTitle, m_kitDescription, &made, &why)) {
                        m_status = std::string("Saved the starter kit \"") + m_kitTitle + "\" in " + made.string() + ". New project offers it now.";
                        log::get("Editor")->info("export kit: {}", made.string());
                        gui::closeCurrentPopup();
                    } else {
                        m_status = why;
                        log::get("Editor")->info("export kit: not saved: {}", why);
                    }
                    m_statusUntil = float(gui::time()) + 8.0f;
                }
                gui::endDisabled();
            }
            gui::endMenu();
        }
        gui::separator();
        sceneMenuItems();
        gui::separator();
        item("file.save");
        item("file.export");
        item("project.analyze");
        gui::separator();
        item("view.settings");
        gui::separator();
        item("editor.close");
        gui::endMenu();
    }
    if (ui::beginMenu({}, "Edit", "Undo and redo, and cut, copy, paste, duplicate or delete the picked model. Each change is one undo step, so Ctrl+Z takes it back.")) {
        gui::beginDisabled(!m_undo.canUndo());
        if (ui::menuItem(tb::ArrowBackUp, ("Undo " + m_undo.undoLabel()).c_str(), "Ctrl+Z", false, "Undo the last edit.")) undo();
        gui::endDisabled();
        gui::beginDisabled(!m_undo.canRedo());
        if (ui::menuItem(tb::ArrowForwardUp, ("Redo " + m_undo.redoLabel()).c_str(), "Ctrl+Y", false, "Redo the edit just undone.")) redo();
        gui::endDisabled();
        // The undo list (editor usability log 19 Dec row 8: no way to see what Ctrl+Z undoes next): every step, newest on
        // top; a click goes back (or forward) to just after that step. One list for every panel, the Terrain's strokes too.
        gui::beginDisabled(m_undo.size() == 0);
        if (ui::beginMenu(tb::History, "Undo History", "Every edit since the editor opened, newest on top: what Ctrl+Z undoes next is the "
                                                       "first lit one. Click a step to go back to just after it (greyed ones are undone: click one to do it again).")) {
            const size_t total = m_undo.size(), done = m_undo.done();
            const size_t first = total > 40 ? total - 40 : 0; // the newest 40
            for (size_t i = total; i-- > first;) {
                const bool isDone = i < done;
                char label[200];
                std::snprintf(label, sizeof label, "%zu. %s%s##undo%zu", i + 1, m_undo.labelAt(i).c_str(), i + 1 == done ? "   (Ctrl+Z undoes this)" : "", i);
                if (!isDone) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Muted));
                const bool go = ui::menuItem(isDone ? tb::Check : tb::ArrowBackUp, label, nullptr, false,
                                             isDone ? "Goes back to just after this step: the ones above it are undone." : "Does it again, with the undone steps before it.");
                if (!isDone) gui::popStyleColor();
                if (go) {
                    while (m_undo.done() > i + 1 && undo()) {}
                    while (m_undo.done() < i + 1 && redo()) {}
                }
            }
            if (first > 0) gui::textDisabled("... %zu older steps", first);
            gui::endMenu();
        }
        gui::endDisabled();
        gui::separator();
        for (const char* id : { "edit.cut", "edit.copy", "edit.paste", "edit.duplicate", "edit.delete" }) {
            const editor::Command* c = m_commands.find(id);
            gui::beginDisabled(c && !m_commands.isEnabled(*c));
            item(id);
            gui::endDisabled();
        }
        gui::separator();
        for (const char* id : { "ai.changeLines", "ai.askLines" }) {
            const editor::Command* c = m_commands.find(id);
            gui::beginDisabled(c && !m_commands.isEnabled(*c));
            item(id);
            gui::endDisabled();
        }
        gui::separator();
        item("palette.open");
        gui::endMenu();
    }
    if (ui::beginMenu({}, "View", "Show or hide panels (side bar, inspector, bottom panel, every tool window) and save or bring back a panel layout.")) {
        item("palette.open");
        item("palette.goto");
        gui::separator();
        item("view.scene");
        item("view.files");
        item("view.search");
        item("view.systems");
        gui::separator();
        if (ui::menuItem(tb::LayoutSidebar, "Side Bar", "Ctrl+B", m_prefs.showSideBar, "Show or hide the side bar on the left.")) runCommand("view.sideBar");
        if (ui::menuItem(tb::LayoutSidebarRight, "Inspector", "Ctrl+Alt+B", m_showInspector, "Show or hide the inspector on the right.")) runCommand("view.inspector");
        if (ui::menuItem(tb::LayoutBottombar, "Bottom Panel", "Ctrl+J", m_prefs.showPanel, "Show or hide the bottom panel.")) runCommand("view.panel");
        gui::separator();
        item("view.problems");
        item("view.output");
        item("view.console");
        item("view.modulePanels");
        gui::separator();
        item("view.health");
        item("view.history");
        gamePanelsMenu(); // G497: this game's own panels
        // Every other panel (Level, Timeline, Lighting...): each View command has a row, so all are reachable by mouse
        // (Chaos Buddies gap 2: the Level panel was only in the palette).
        if (ui::beginMenu(tb::LayoutGrid, "Panels", "Every panel and tool window of the editor, A to Z.")) {
            static constexpr const char* kInMenu[] = { "view.scene", "view.files", "view.search", "view.systems", "view.sideBar", "view.inspector",
                                                       "view.panel", "view.problems", "view.output", "view.console", "view.modulePanels" };
            std::vector<const editor::Command*> rows;
            for (const editor::Command& c : m_commands.all())
                if (c.category == "View" && std::find_if(std::begin(kInMenu), std::end(kInMenu), [&](const char* id) { return c.id == id; }) == std::end(kInMenu) &&
                    !(c.id.rfind("view.weaponstyles", 0) == 0 && !optInPanelWanted("weaponStyles"))) // G497: an opt-in panel this game doesn't list
                    rows.push_back(&c);
            std::sort(rows.begin(), rows.end(), [](const editor::Command* a, const editor::Command* b) { return a->title < b->title; });
            // The panels themselves first; a panel's own commands ("Dependencies: Undo", "Motion Recorder: Record") go in a
            // submenu per panel under Panel Commands, as Unity's Window menu nests a tool's entries (the pass of
            // 2026-11-29: about 100 rows mixed together pushed State Machine off the screen).
            std::map<std::string, std::vector<const editor::Command*>> byPanel;
            for (const editor::Command* c : rows) {
                const size_t colon = c->title.find(": ");
                if (colon == std::string::npos) item(c->id.c_str());
                else byPanel[c->title.substr(0, colon)].push_back(c);
            }
            if (!byPanel.empty()) {
                gui::separator();
                if (ui::beginMenu(tb::Terminal2, "Panel Commands", "What each panel can do, by panel (the Command Palette, Ctrl+Shift+P, finds them by name too).")) {
                    for (const auto& [panel, commands] : byPanel) {
                        gui::pushId(panel.c_str());
                        if (ui::beginMenu(commands.front()->icon, panel.c_str(), ("The " + panel + " panel's commands.").c_str())) {
                            for (const editor::Command* c : commands) item(c->id.c_str());
                            gui::endMenu();
                        }
                        gui::popId();
                    }
                    gui::endMenu();
                }
            }
            gui::endMenu();
        }
        gui::separator();
        if (ui::beginMenu(tb::LayoutColumns, "Layout", "Save the panel layout on screen or bring back a saved one.")) {
            item("layout.reset");
            gui::separator();
            const std::vector<std::string> saved = layouts();
            if (saved.empty()) gui::textDisabled("No saved layouts yet");
            for (const std::string& n : saved) {
                gui::pushId(n.c_str());
                if (ui::menuItem(tb::FolderOpen, n.c_str(), nullptr, false, "Bring back this saved layout.")) loadLayout(n);
                gui::popId();
            }
            gui::separator();
            gui::setNextItemWidth(gui::fontSize() * 10.0f);
            gui::inputTextWithHint("##layoutname", "layout name", m_layoutName, sizeof m_layoutName);
            ui::tip("A name for the layout on screen: letters, digits, spaces, - and _.");
            gui::sameLine();
            const std::string name(m_layoutName);
            const bool valid = !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
                return std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_';
            });
            gui::beginDisabled(!valid);
            if (ui::button(tb::DeviceFloppy, "Save", "Keep the layout on screen under this name.") && saveLayout(m_layoutName)) {
                m_layoutName[0] = 0;
                gui::closeCurrentPopup();
            }
            gui::endDisabled();
            gui::endMenu();
        }
        gui::endMenu();
    }
    if (ui::beginMenu({}, "Run", "Play, pause and step the game.")) {
        item("run.play");
        gui::separator();
        if (ui::menuItem(app.isPaused() ? tb::PlayerPlay : tb::PlayerPause, app.isPaused() ? "Play" : "Pause", nullptr, false,
                         "Pause the game (it stays drawn so it can be looked at) or let it run again."))
            runCommand("run.toggle");
        item("run.step");
        gui::separator();
        if (ui::menuItem(tb::MessageDots, "Pause on Error", nullptr, m_prefs.pauseOnError, "Pause the game when a new error comes in."))
            runCommand("problems.pauseOnError");
        gui::endMenu();
    }
    if (ui::beginMenu({}, "Help", "Open the manual (Shift+F1), the list of every command, the welcome page, or About. Your game is not changed.")) {
        item("help.manual");
        item("docs.help");
        item("view.docs");
        gui::separator();
        item("view.welcome");
        item("palette.open");
        gui::separator();
        item("help.about");
        gui::endMenu();
    }
    // Undo, redo and save, then the command centre in the middle: a search
    // box that opens the palette, with play, pause and step beside it.
    gui::dummy(glm::vec2(gui::fontSize() * 0.5f, 0.0f)); // no divider between the menus and the buttons (Kees 2026-11-27)
    gui::popStyleVar();
    ui::pushFlatButtons(); // bare icons, as the status bar's, with an orange touch under the pointer
    ui::startLineAt(barTop + std::round((gui::windowHeight() - gui::frameHeight()) * 0.5f)); // the buttons in the bar's middle
    {
        const std::string undoWhat = "Undo " + m_undo.undoLabel(), redoWhat = "Redo " + m_undo.redoLabel();
        gui::beginDisabled(!m_undo.canUndo());
        if (ui::iconButton(tb::ArrowBackUp, "undo", undoWhat.c_str(),
                           "Takes back your last change in the scene, as if you had not made it. Grey when there is nothing to take back.", "Ctrl+Z"))
            undo();
        gui::endDisabled();
        gui::beginDisabled(!m_undo.canRedo());
        if (ui::iconButton(tb::ArrowForwardUp, "redo", redoWhat.c_str(),
                           "Puts back the change you just took back with Undo. Grey when there is nothing to put back.", "Ctrl+Y"))
            redo();
        gui::endDisabled();
    }
    if (ui::iconButton(tb::DeviceFloppy, "save", m_undo.dirty() ? "Save the edits (Ctrl+S): placed models go to editor_placed.json in the scripts folder." : "Save (Ctrl+S): nothing to save now, every change is already in the game's files.")) save();
    if (m_undo.dirty()) {
        // A badge on the button's top right corner, amber with the number of changes since the last save (Kees
        // 2026-11-29: "make it look more like a badge and give it a color"), as VS Code's count on an icon.
        const glm::vec2 lo = gui::itemRectMin(), hi = gui::itemRectMax();
        const size_t n = m_undo.unsavedSteps();
        char num[8];
        std::snprintf(num, sizeof num, n > 99 ? "99+" : "%zu", std::max<size_t>(1, n));
        const float bfs = std::round(gui::fontSize() * 0.68f);
        const glm::vec2 ts = gui::fontTextSize(ui::font(ui::Font::Ui), bfs, num);
        const float h = std::round(bfs * 1.25f), w = std::max(h, std::round(ts.x + bfs * 0.6f));
        const glm::vec2 c(std::round(hi.x - w * 0.35f), std::round(lo.y + h * 0.35f));
        const glm::vec2 a(c.x - std::round(w * 0.5f), c.y - std::round(h * 0.5f));
        gui::DrawList fg = gui::windowDrawList();
        fg.addRectFilled(a, a + glm::vec2(w, h), ui::colour(ui::Colour::Orange), h * 0.5f);
        fg.addText(ui::font(ui::Font::Ui), bfs, glm::vec2(std::round(a.x + (w - ts.x) * 0.5f), std::round(a.y + (h - ts.y) * 0.5f)),
                   ui::colour(ui::Colour::Night), num);
        if (gui::isMouseHoveringRect(a, a + glm::vec2(w, h)))
            gui::setTooltip("%zu unsaved change%s: press Save (Ctrl+S) or they are gone when you close the editor.", n, n == 1 ? "" : "s");
    }
    sceneBadge();
    const float fs = gui::fontSize();
    const float side = gui::frameHeight();
    // The right group: three layout toggles, a gap, three window buttons. Its buttons take the icon font's frame height
    // (more than this font's at large text sizes); the width as last drawn wins when it is more still (G935).
    const float spacing = gui::style().itemSpacing.x;
    const float rightW = std::max(ui::iconButtonSide(tb::X) * 6.0f + spacing * 5.0f + fs + spacing, m_titleRightW);
    const float edge = std::round(fs * 0.55f); // the same margin as the panels' from the window's edge
    const float rightStart = gui::windowWidth() - rightW - edge;
    const float playW = m_titlePlayW > 0.0f ? m_titlePlayW : side * 7.0f;
    float boxW = std::min(fs * 28.0f, gui::windowWidth() * 0.32f);
    // Centred when there is room; else as far left as the menus allow, and the box shrinks to what is left before the right group.
    const float startX = std::max(gui::cursorPosX() + fs, std::min((gui::windowWidth() - boxW) * 0.5f - side * 3.5f, rightStart - spacing - boxW - fs * 0.5f - playW));
    gui::setCursorPosX(startX);
    const float playFrom = gui::cursorPosX();
    playControls();
    m_titlePlayW = gui::itemRectMax().x - gui::windowPos().x - playFrom;
    gui::dummy(glm::vec2(fs * 0.5f, 0.0f));
    boxW = std::min(boxW, rightStart - spacing - gui::cursorPosX());
    // The command centre.
    std::string shownName = gameName(app);
    auto boxText = [&](const std::string& n) { return std::string(ui::utf8(tb::Search).s) + "  Search " + n + "   (Ctrl+P)"; };
    while (shownName.size() > 4 && gui::calcTextSize(boxText(shownName + "...").c_str()).x > boxW - fs * 1.5f) {
        do shownName.pop_back();
        while (!shownName.empty() && (static_cast<unsigned char>(shownName.back()) & 0xC0) == 0x80);
        if (!shownName.empty() && static_cast<unsigned char>(shownName.back()) >= 0xC0) shownName.pop_back();
    }
    // Too narrow for the words: the magnifier alone (the box keeps its tip and Ctrl+P).
    const std::string named = boxText(shownName == gameName(app) ? shownName : shownName + "...");
    const bool words = gui::calcTextSize(named.c_str()).x <= boxW - fs * 1.5f;
    const std::string centre = words ? named : std::string(ui::utf8(tb::Search).s);
    if (!words) boxW = std::max(boxW, side);
    gui::pushStyleColor(gui::StyleColor::Button, ui::colour(ui::Colour::Panel));
    gui::pushStyleColor(gui::StyleColor::ButtonHovered, ui::colour(ui::Colour::Orange, 0.18f));
    gui::pushStyleVar(gui::StyleVar::FrameRounding, fs * 0.4f);
    if (gui::button((centre + "###commandCentre").c_str(), glm::vec2(boxW, 0.0f))) runCommand("palette.goto");
    gui::popStyleVar();
    gui::popStyleColor(2);
    ui::explain("Search everything", "Click (or Ctrl+P, or Shift twice) and type part of anything: a command, a setting or any panel's control, "
                "a scene node, a file, a Lua function, a recipe or a manual page. When you pick one, the editor goes there and outlines it. Ctrl+Shift+P: "
                "commands only.",
                "Ctrl+P");
    // Layout toggles on the right, as in VS Code's title bar.
    gui::setCursorPosX(std::max(gui::cursorPosX(), rightStart));
    const float rightFrom = gui::cursorPosX();
    const Tint layoutTint(ui::Colour::Slate);
    ui::toggle(m_prefs.showSideBar ? tb::LayoutSidebar : tb::LayoutSidebarInactive, "##sidebar", &m_prefs.showSideBar, "Side bar", "Show or hide the side bar on the left (scene tree, files, search). Hiding it gives the scene view more room.", "Ctrl+B");
    ui::toggle(m_prefs.showPanel ? tb::LayoutBottombar : tb::LayoutBottombarInactive, "##panel", &m_prefs.showPanel, "Bottom panel", "Show or hide the bottom panel (Problems, Output, the script console). Hiding it gives the scene view more room.", "Ctrl+J");
    if (m_prefs.showPanel != (m_showProblems || m_showOutput)) {
        m_prefs.showPanel = !m_prefs.showPanel; // let the command do the module panels too
        togglePanelArea();
    }
    ui::toggle(m_showInspector ? tb::LayoutSidebarRight : tb::LayoutSidebarRightInactive, "##inspector", &m_showInspector, "Inspector", "Show or hide the inspector on the right, where the picked thing's settings are. Hiding it gives the scene view more room.", "Ctrl+Alt+B");
    // The window's own buttons (Kees 2026-11-27): the desktop may draw none.
    gui::dummy(glm::vec2(gui::fontSize(), 0.0f));
    if (ui::iconButton(tb::Minus, "winmin", "Minimise the editor's window.")) app.window().minimize();
    if (ui::iconButton(tb::Square, "winmax", "Maximise the window, or put it back.")) app.window().toggleMaximize();
    if (ui::iconButton(tb::X, "winclose", "Close the editor (as the window's close button).")) {
        if (!askBeforeClose()) app.window().requestClose();
    }
    m_titleRightW = gui::itemRectMax().x - gui::windowPos().x - rightFrom;
    ui::popFlatButtons();
    // Dragging an empty part of the bar moves the window (Kees 2026-11-27: "the top bar is not draggable").
    app.window().setTitleBarDrag(ui::pointerOnEmptyBar() ? int(gui::windowHeight()) : 0);
    gui::endMainMenuBar();
}

void EditorModule::activityBar() {
    const float side = std::round(ui::barIconSize() * 2.25f); // 36 px at scale 1, the icon 16
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Night));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0, 0));
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(0, 0));
    const int flags = gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoFocusOnAppearing;
    // One margin as between two panels at both screen edges and beside the side bar (Kees 2026-11-27: "everything is its own
    // thing"). None under the top bar or above the status bar: their own flat strips already keep them apart.
    const float gap = std::round(gui::fontSize() * 0.55f), round = gui::style().windowRounding;
    auto margin = [&](const char* id, int dir, float width) {
        gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
        gui::pushStyleVar(gui::StyleVar::WindowMinSize, glm::vec2(1.0f));
        if (gui::beginViewportSideBar(id, dir, width, flags)) {
            const glm::vec2 at = gui::windowPos();
            gui::windowDrawList().addRectFilled(at, at + glm::vec2(gui::windowWidth(), gui::windowHeight()), ui::colour(ui::Colour::Night));
        }
        gui::end();
        gui::popStyleVar(2);
    };
    // Kees 2026-12-06: the side bar is part of the background, like the top and status bars: no margin at the screen's
    // edge, no shade or outline of its own, and the panels close beside it (more room for them).
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    // The bar is exactly as wide as its buttons, its edge right beside them.
    if (gui::beginViewportSideBar("##ActivityBar", gui::Dir::Left, side, flags)) {
        gui::setCursorPosY(round); // the first button level with the panels' rounded tops
        // The Systems icon carries the problem count, red with errors, amber with only warnings.
        const log::ProblemCounts c = log::problemCounts();
        char badge[16] = {};
        const uint32_t n = c.errors ? c.errors : c.warnings;
        if (n) std::snprintf(badge, sizeof badge, n > 99 ? "99+" : "%u", n);
        const ui::Colour badgeHue = c.errors || m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn;
        // The views, one per job (EditorViews.cpp). The active one again hides or shows the side bar, as in VS Code.
        struct Entry {
            Workspace view;
            ui::Icon icon;
            ui::Colour hue;
            const char* what;
            const char* why;
        };
        static constexpr Entry entries[] = {
            { Workspace::Scene, tb::DeviceGamepad2, ui::Colour::Cyan, "Scene",
              "Switches to the Scene workspace: the running game in 3D, with the scene tree, files, search, systems and assets on the left, the inspector on the right, "
              "and Lighting, LOD and Ragdolls at the bottom. This lets you place and edit things while the game runs, so you see each change at once." },
            { Workspace::Code, tb::Code, ui::Colour::Info, "Code",
              "Switches to the Code workspace, which opens the game's text files (Lua, C++, JSON, YAML, RML, Markdown) in tabs with colours, problems as you type, completion and hover docs. Use it to edit scripts." },
            { Workspace::Graph, tb::GitFork, ui::Colour::Periwinkle, "Graph",
              "Switches to the Graph workspace, which draws diagrams: the node graph (scripts as blocks), the events graph, the puzzle dependency chart and the World Blueprint. Use it to see how things connect." },
            { Workspace::Procedural, tb::Brackets, ui::Colour::Orange, "Procedural",
              "Switches to the Procedural workspace, which makes things by rule: Wave Function Collapse, voxel worlds and the kit of pieces they build with. Use it to generate a level instead of placing every piece by hand." },
            { Workspace::Animation, tb::User, ui::Colour::Magenta, "Animation",
              "Switches to the Animation workspace: the Animation Studio, the State Machine, the Clip Viewer, Weapon Styles and Procedural animation fill the middle, "
              "the stage where the character moves beside them, the Animation layers and the Timeline below. Use it to tune how a character walks or fights." },
            { Workspace::Assets, tb::Package, ui::Colour::Lime, "Assets",
              "Switches to the Asset studio: every model the game can place on the left, the picked one big in the middle, turned with the mouse, "
              "with how it loads, what is in the file and its materials; the stage beside it, where Place puts a copy to set its axes and grips." },
            { Workspace::Ui, tb::Browser, ui::Colour::Teal, "UI",
              "The game's menus and HUD on a real screen shape: pick, move and size elements, then Save into the .rml files." },
        };
        for (const Entry& e : entries) {
            const bool active = m_view == e.view && m_tab != Tab::Welcome && m_tab != Tab::Settings;
            const char* b = e.view == Workspace::Scene ? badge : nullptr;
            if (activityButton(e.icon, e.what, active, e.hue, e.what, e.why, nullptr, side, b, badgeHue)) {
                if (active) m_prefs.showSideBar = !m_prefs.showSideBar;
                else {
                    openView(e.view);
                    m_prefs.showSideBar = true;
                }
                keepPrefs();
            }
        }
        // Source Control (G151): Git's icon as in VS Code, with the number of changed files on it.
        {
            const SourceSummary sum = sourceControlSummary();
            char changed[16] = {};
            if (sum.files + sum.kept > 0) std::snprintf(changed, sizeof changed, sum.files + sum.kept > 99 ? "99+" : "%d", sum.files + sum.kept);
            if (activityButton(tb::GitBranch, "sourcecontrol", m_showSourceControl, ui::Colour::Orange, "Source Control",
                               sum.git ? "Git: your changes, Commit, the history and branches. The number is how many files changed since the last commit."
                                       : "The project's history: what changed since the last restore point, save a new one, open History, or turn on Git. "
                                         "The number is how many files changed since the last restore point.",
                               "Ctrl+Shift+G", side, changed[0] ? changed : nullptr, ui::Colour::Info)) {
                m_showSourceControl = !m_showSourceControl;
                if (m_showSourceControl) sourceControlRefresh();
            }
        }
        // The manual, the welcome page and the settings at the bottom.
        const float bottom = gui::windowHeight() - side * 3.0f - round;
        if (gui::cursorPosY() < bottom) gui::setCursorPosY(bottom);
        if (activityButton(tb::Book, "manual", m_tab == Tab::Manual, ui::Colour::Lilac, "Manual",
                           "The engine's manual, here in the editor: every page, with a search. Help > Manual (Shift+F1) opens it in the web browser.",
                           nullptr, side)) {
            if (m_tab == Tab::Manual) openView(m_view);
            else m_tab = Tab::Manual;
        }
        if (activityButton(tb::Home, "welcome", m_tab == Tab::Welcome, ui::Colour::Lilac, "Welcome",
                           "The layout explained, the shortcuts, and what the next phases add.", nullptr, side)) {
            if (m_tab == Tab::Welcome) openView(m_view);
            else m_tab = Tab::Welcome;
        }
        if (activityButton(tb::Settings, "settings", m_tab == Tab::Settings, ui::Colour::Lilac, "Editor settings",
                           "Opens the Settings window: the font and text size, icon colours, spacing, strict mode, pause on error and the frame budget. Every change applies at once and is kept for next time.", "Ctrl+,", side)) {
            if (m_tab == Tab::Settings) openView(m_view);
            else m_tab = Tab::Settings;
        }
    }
    gui::end();
    gui::popStyleVar(2);
    gui::popStyleVar(); // the bar's own border
    margin("##ActivityMargin", gui::Dir::Left, std::max(1.0f, std::round(gap * 0.35f))); // the panels close to the bar
    margin("##RightMargin", gui::Dir::Right, gap);
    gui::popStyleColor();
}

EditorModule::Toast EditorModule::toast() const {
    Toast t;
    t.serial = m_statusToastSerial;
    t.text = m_status;
    t.showing = !m_status.empty() && float(gui::time()) < m_statusUntil;
    return t;
}

void EditorModule::statusBar() {
    Application& app = *m_app;
    // A new message (each one sets m_statusUntil anew, the same text twice too): the next toast serial.
    if (!m_status.empty() && m_statusUntil != m_toastSeenUntil) {
        m_toastSeenUntil = m_statusUntil;
        ++m_statusToastSerial;
    }
    const log::ProblemCounts c = log::problemCounts();
    const bool alarm = m_prefs.strict && (c.errors > 0 || c.warnings > 0);
    // A dark bar with a coloured top line: violet normally, red in strict mode
    // while problems are listed (then the bar itself goes dark red too).
    gui::pushStyleColor(gui::StyleColor::WindowBg, alarm ? ui::colour(ui::Colour::Bad, 0.28f) : ui::colour(ui::Colour::Night)); // part of the background (Kees 2026-11-27)
    gui::pushStyleColor(gui::StyleColor::Border, ui::rgba(0, 0, 0, 0));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(gui::fontSize() * 0.6f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(gui::fontSize() * 0.5f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::FramePadding, glm::vec2(gui::fontSize() * 0.6f, 5.0f));
    const float pad = std::round(gui::fontSize() * 0.3f);
    const float height = gui::fontSize() + 10.0f + pad; // no margin of its own above: the panels' margin is enough (Kees 2026-11-27)
    const int flags = gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoFocusOnAppearing;
    if (gui::beginViewportSideBar("##StatusBar", gui::Dir::Down, height, flags)) {
        const glm::vec2 wp = gui::windowPos();
        if (alarm) gui::windowDrawList().addRectFilled(wp, glm::vec2(wp.x + gui::windowWidth(), wp.y + 2.0f), ui::colour(ui::Colour::Bad));
        gui::setCursorPosY(alarm ? 2.0f : 0.0f);
        // Right: frame time against the budget, frame rate, renderer, game; measured first, so the items on the left can
        // give way to them in a narrow window (G601: they drew over each other at 1100 px).
        const float ms = gui::framerate() > 0.0f ? 1000.0f / gui::framerate() : 0.0f;
        char frame[64], rate[32], budget[220];
        std::snprintf(frame, sizeof frame, "%.1f / %.1f ms", double(ms), double(m_prefs.budgetMs));
        std::snprintf(rate, sizeof rate, "%.0f fps", double(gui::framerate()));
        std::snprintf(budget, sizeof budget,
                      "This frame took %.1f ms of its %.1f ms budget (%.0f fps). Green: under 80%% of it. Amber: under the budget. Red: over it. "
                      "Click to change the budget in Settings.",
                      double(ms), double(m_prefs.budgetMs), double(1000.0f / m_prefs.budgetMs));
        const std::string game = gameName(app);
        const char* renderer = app.glTier() ? "OpenGL" : "Vulkan";
        const gui::Style& st = gui::style();
        auto width = [&](ui::Icon ic, const char* t) {
            ui::pushFont(ui::fontFor(ic.set));
            const float w = gui::calcTextSize(ui::utf8(ic).s).x + st.itemInnerSpacing.x + gui::calcTextSize(t).x + st.framePadding.x * 2.0f + st.itemSpacing.x;
            gui::popFont();
            return w;
        };
        // G747 (G703): a proof run's build line goes in the bar as its last item, not drawn over the game's name.
        const bool stamp = buildStampOnScreen();
        const std::string stampLine = stamp ? buildStamp().line() : std::string();
        const float right = width(tb::ActivityHeartbeat, frame) + width(tb::Gauge, rate) + width(tb::Cpu, renderer) + width(tb::DeviceGamepad2, game.c_str()) +
                            (stamp ? width(tb::GitCommit, stampLine.c_str()) : 0.0f);
        // Left: problems as a red and a yellow badge (Kees 2026-11-24), strict, play state, the selection.
        const bool openProblems1 = ui::countButton(tb::CircleX, int(c.errors), ui::Colour::Bad, "Errors",
                                                   "Errors: something failed. Click to show them in Problems (Ctrl+Shift+M).");
        gui::sameLine();
        const bool openProblems2 = ui::countButton(tb::AlertTriangle, int(c.warnings), m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn, "Warnings",
                                                   "Warnings: something was worked around and should be fixed (zero is the rule). Click to show them in Problems.");
        if (openProblems1 || openProblems2) runCommand("view.problems");
        gui::sameLine();
        if (m_prefs.strict) {
            if (flatButton(tb::Shield, "Strict", "Strict mode is on",
                           "Every warning counts as an error: it shows red and this bar turns red while any problem is listed. Click to go back to warnings in yellow that do not stop you.", ui::colour(ui::Colour::Lilac)))
                runCommand("problems.strict");
            gui::sameLine();
        }
        if (m_prefs.pauseOnError) {
            if (flatButton(tb::MessageDots, "Pause on error", "Pause on error is on", "A new error pauses the game so what went wrong stays on screen; press Play or F5 to go on. Click to let the game keep running on errors.",
                           ui::colour(ui::Colour::Bad)))
                runCommand("problems.pauseOnError");
            gui::sameLine();
        }
        if (flatButton(app.isPaused() ? tb::PlayerPause : tb::PlayerPlay, app.isPaused() ? "Paused" : "Running",
                       app.isPaused() ? "The game is paused" : "The game is running", "Click to pause the running game or to play it again; while paused, Step runs one frame at a time. Shortcut F5.",
                       ui::colour(app.isPaused() ? ui::Colour::Warn : ui::Colour::Good), false, true))
            runCommand("run.toggle");
        // G550: the game's sound, on or off, beside whether it runs (a paused game is silent anyway).
        gui::sameLine();
        if (flatButton(m_prefs.muteGame ? tb::VolumeOff : tb::Volume, m_prefs.muteGame ? "Sound off" : app.isPaused() ? "Sound (paused)" : "Sound on",
                       m_prefs.muteGame ? "The game is silent here" : "The game's sound",
                       "Click to silence the game here in the editor, or to hear it again. A paused game is always silent; playing in the whole window "
                       "(F5) is always heard. Sound previews in the Inspector still play.",
                       ui::colour(m_prefs.muteGame ? ui::Colour::Warn : ui::Colour::Muted))) {
            m_prefs.muteGame = !m_prefs.muteGame;
            editor::savePrefs(m_prefs);
        }
        // G151: the branch and the lines changed, as VS Code's status bar; a click opens Source Control.
        if (const SourceSummary sum = sourceControlSummary(); sum.known) {
            gui::sameLine();
            char label[160];
            if (sum.git) std::snprintf(label, sizeof label, "%s", sum.branch.empty() ? "(no branch)" : sum.branch.c_str());
            else if (sum.hasPoint) std::snprintf(label, sizeof label, "History: %d changed", sum.files);
            else std::snprintf(label, sizeof label, "History");
            if (flatButton(tb::GitBranch, label, sum.git ? "Git branch, and the lines added and removed since the last commit" : "The project's own history (Git is off)",
                           sum.git ? "Click to open Source Control: your changes, Commit, history and branches."
                                   : "How many files changed since the last restore point. Click to open Source Control.",
                           ui::colour(ui::Colour::Orange))) {
                m_showSourceControl = true;
                sourceControlRefresh();
            }
            if (sum.git && (sum.added || sum.removed)) { // green added, red removed, as every editor shows them
                gui::sameLine();
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "+%d", sum.added);
                gui::sameLine();
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "-%d", sum.removed);
            }
        }
        // G142: who hears the keys, said where you look, as Unity's Game view focus and Godot's running-game window. Editing,
        // the game hears nothing (talk to the assistant, type, fly the camera); Play hands it the keys and mouse.
        // G601: in a narrow window the left items give way to the right ones: the room left after the last item.
        auto roomLeft = [&] { return gui::windowWidth() - right - st.windowPadding.x - (gui::itemRectMax().x - gui::windowPos().x + st.itemSpacing.x); };
        const char* keysLong = m_gameInput ? "Playing: the game has the keys" : "Editing: the game hears no keys";
        const char* keysLabel = width(tb::Keyboard, keysLong) <= roomLeft() ? keysLong : m_gameInput ? "Playing" : "Editing";
        gui::sameLine();
        if (flatButton(tb::Keyboard, keysLabel,
                       m_gameInput ? "Play: the game gets the keys and the mouse" : "Edit: keys and mouse stay in the editor",
                       m_gameInput ? "Click (or Ctrl+G) to edit again: the game stops hearing the keys and the mouse, and lets go of any key it held."
                                   : "The game keeps running but hears no keys, mouse or pad, so typing to the assistant or in a panel never moves it. Click (or Ctrl+G) to play it here, F5 to play it in the whole window.",
                       ui::colour(m_gameInput ? ui::Colour::Good : ui::Colour::Muted))) {
            setGameInput(!m_gameInput);
            if (m_gameInput) startPlaying();
        }
        if (m_tab == Tab::Code) codeStatus(); // the open file: its problems, the cursor, the language servers
        if (m_hasSelection && m_tab != Tab::Code && width(shownIcon(m_selected), selectedTitle().c_str()) <= roomLeft()) { // the Inspector names it too
            gui::sameLine();
            flatButton(shownIcon(m_selected), selectedTitle().c_str(), "Selected", "What the inspector shows. Pick another in the scene tree.",
                       kindColour(m_selected.kind), true);
        }
        // The last action's message, in the room left of the right-hand items (G758: a long one drew over the frame rate,
        // the renderer and the game): cut to fit with "...", the whole message in its tooltip.
        if (!m_status.empty() && float(gui::time()) < m_statusUntil) {
            gui::sameLine();
            const float room = gui::windowWidth() - right - st.windowPadding.x - gui::cursorPosX() - width(tb::InfoCircle, ""); // text room
            std::string shown = m_status;
            if (gui::calcTextSize(shown.c_str()).x > room) {
                while (!shown.empty() && gui::calcTextSize((shown + "...").c_str()).x > room) {
                    while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80) shown.pop_back(); // a whole UTF-8 letter
                    if (!shown.empty()) shown.pop_back();
                }
                shown += "...";
            }
            const std::string tip = shown == m_status ? std::string("What the editor did last (saving, pausing on an error).")
                                                      : "What the editor did last: " + m_status;
            if (room > gui::calcTextSize("....").x)
                flatButton(tb::InfoCircle, shown.c_str(), "Last action", tip.c_str(), ui::colour(ui::Colour::Info), true);
        }
        // After the last item on the left (cursorPosX is already the next line's start here), or at their own place.
        // Narrow bar (Windows 5d4b9a34d, 1100-1200 px: the build stamp ran off the right edge): the right items that don't fit
        // after the left ones give way, the renderer first, then the frame rate, then the game's name; the frame time and a
        // proof run's build stamp always stay.
        const float leftEnd = gui::itemRectMax().x - gui::windowPos().x + st.itemSpacing.x;
        float rightNow = right;
        const auto fits = [&] { return leftEnd + rightNow <= gui::windowWidth() - st.windowPadding.x; };
        bool showRenderer = true, showRate = true, showGame = true;
        if (!fits()) { showRenderer = false; rightNow -= width(tb::Cpu, renderer); }
        if (!fits()) { showRate = false; rightNow -= width(tb::Gauge, rate); }
        if (!fits()) { showGame = false; rightNow -= width(tb::DeviceGamepad2, game.c_str()); }
        gui::sameLine(std::max(leftEnd, gui::windowWidth() - rightNow - st.windowPadding.x));
        const ui::Colour load = ms <= m_prefs.budgetMs * 0.8f ? ui::Colour::Good : ms <= m_prefs.budgetMs ? ui::Colour::Warn : ui::Colour::Bad;
        if (flatButton(tb::ActivityHeartbeat, frame, "Frame time", budget, ui::colour(load))) m_tab = Tab::Settings;
        if (showRate) gui::sameLine();
        if (showRate) flatButton(tb::Gauge, rate, "Frame rate", "How many frames the game drew per second, averaged over the last second: higher is smoother. Green means it keeps the frame budget you set in Settings, red means it is over.", ui::colour(ui::Colour::Slate), true);
        if (showRenderer) {
            gui::sameLine();
            flatButton(tb::Cpu, renderer, "Renderer", "The graphics backend this run uses: Vulkan, or OpenGL on the GL tier (older GPUs, the web).",
                       ui::colour(ui::Colour::Cyan), true);
        }
        if (showGame) gui::sameLine();
        if (showGame) flatButton(tb::DeviceGamepad2, game.c_str(), "Game", "The game this editor runs: its folder holds the scripts, scenes and models.", ui::colour(ui::Colour::Orange), true);
        if (stamp) {
            gui::sameLine();
            flatButton(tb::GitCommit, stampLine.c_str(), "Build",
                       "The commit this program was built from (a filmed or test run shows it on every frame). Red: the copy's "
                       "build-stamp.txt names another commit.",
                       ui::colour(buildStamp().mismatch ? ui::Colour::Bad : ui::Colour::Muted), true);
            noteBuildStampShownInUi(gui::frameCount());
        }
    }
    gui::end();
    gui::popStyleVar(3);
    gui::popStyleColor(2);
    errorToast(c.errors);
    // The docked panels' tabs say what each panel is for (mouse crawl b33: the tabs had no tooltip at all).
    static const bool tabTipsKept = [] {
        // Every panel of the views (Lighting, 2D, Effects...) says what it is from its row in viewWindows(); the ones below
        // put their own, longer words over it (b43: the 2D tab had no tooltip and an empty tip for the mouse tests).
        viewTabTips();
        ui::tabTip(kProject, "Project: the game's folder",
                   "Every file of the game: scripts, scenes, models, sounds. Double-click a script to open it in the Code view; drag a model into the scene.");
        ui::tabTip(kInspector, "Inspector: the picked thing's settings",
                   "Shows what you picked in the scene tree or the scene view. Change a value here and the game changes at once (Ctrl+Z undoes it).");
        ui::tabTip(kAssistant, "Assistant: ask the AI helper",
                   "Type a question about your game or ask for a change; it can point at panels and open files for you. Nothing changes until you accept it.");
        ui::tabTip(kProblems, "Problems: what is wrong right now",
                   "Errors (red) and warnings (yellow) from scripts and the engine. Clicking a row opens the line or picks the thing that caused it.");
        ui::tabTip(kOutput, "Output: every message of this run",
                   "The full log, newest at the bottom: what loaded, what a script printed, what went wrong. Use it when Problems is not enough.");
        ui::tabTip(kDocs, "Docs: the manual and the functions",
                   "Read the manual inside the editor, or look up a Lua function with its parameters and an example. Nothing in your game changes.");
        ui::tabTip(kAsset, "Asset: the picked model",
                   "The model picked in the Assets view: its preview, its size, which way is forward, and where hands grip it. Changes are saved with the model.");
        ui::tabTip("###Scripts (Lua)", "Scripts (Lua): the script console",
                   "What the game's scripts printed and the errors they hit. Type a line of Lua at the bottom to run it in the running game.");
        ui::tabTip("###Performance", "Performance: where the frame time goes",
                   "How long each part of a frame took, in milliseconds. Use it when the game feels slow to see which part to make cheaper.");
        ui::tabTip(kLevel, "Level: block out a level",
                   "Draw a level from simple shapes in four views (top, front, side and 3D) on a grid. It finds leaks and missing things, "
                   "and saves to the game's levels folder.");
        ui::tabTip(kHealth, "Project Health: what is wrong with the project's files",
                   "Checks the project folder and lists each problem in plain words (an asset without an id, a missing file). Check again "
                   "looks once more and changes nothing; Fix ids gives every asset its id. Click a row to go to the file.");
        ui::tabTip(kHistory, "History: earlier versions of a file",
                   "Every version of the picked file the editor kept when you saved it. Restore puts the file back as it was (Edit > Undo "
                   "brings the newer text back). Git stays the real backup.");
        ui::tabTip("###Rigid bodies (Jolt)", "Rigid bodies: the physics",
                   "Every body the physics moves: how many there are, which are awake, and their shapes. Use it when something falls through or never stops.");
        return true;
    }();
    (void)tabTipsKept;
    ui::tabTips();
}

// A new error says so for a few seconds, bottom right above the status bar (Kees 2026-11-24: "make people aware that
// there's an error going on"). Click it to see it in Problems.
void EditorModule::errorToast(uint32_t errors) {
    const double now = gui::time();
    if (errors > m_toastSeenErrors) {
        m_toastNew += errors - m_toastSeenErrors;
        m_toastUntil = now + 6.0;
    }
    m_toastSeenErrors = errors;
    if (now >= m_toastUntil) {
        m_toastNew = 0;
        return;
    }
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos + vp->size - glm::vec2(fs * 1.0f, fs * 2.6f), 0, glm::vec2(1.0f, 1.0f));
    gui::setNextWindowBgAlpha(1.0f); // solid: a panel's text under the error note showed through at 96% (G519)
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Panel));
    gui::pushStyleColor(gui::StyleColor::Border, ui::colour(ui::Colour::Bad));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 1.0f); // red, but one pixel like every other border (Kees 19 Dec)
    const int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::AlwaysAutoResize | gui::WindowFlags::NoSavedSettings |
                      gui::WindowFlags::NoFocusOnAppearing | gui::WindowFlags::NoNav | gui::WindowFlags::NoDocking;
    if (gui::begin("##errorToast", nullptr, flags)) {
        ui::countButton(tb::CircleX, int(m_toastNew), ui::Colour::Bad, "##toastBadge", "New errors since this note appeared.");
        gui::sameLine();
        const std::string text = m_toastNew == 1 ? "A new error. Click to see it in Problems." : std::to_string(m_toastNew) + " new errors. Click to see them in Problems.";
        gui::textUnformatted(text.c_str());
        if (gui::isWindowHovered() && gui::isMouseClicked(khy::MouseButton::Left)) {
            runCommand("view.problems");
            m_toastUntil = 0.0;
        }
    }
    gui::end();
    gui::popStyleVar();
    gui::popStyleColor(2);
}

// ---------------------------------------------------------------- side bar

bool EditorModule::selectable(const Item& item) const {
    return m_hasSelection && m_selected.kind == item.kind && m_selected.id == item.id;
}

std::vector<EditorModule::Activity> EditorModule::sideLists() const {
    using A = Activity;
    switch (m_view) {
    // The game's folder is the Project panel under the side bar (Kees: the scene tree is the scene, not the files); only
    // the Code and UI views, which are about files, list it in the side bar itself.
    case Workspace::Scene: return { A::Scene, A::Search, A::Systems, A::Assets };
    case Workspace::Code: return { A::Files, A::Search };
    case Workspace::Graph:
    case Workspace::Procedural: return { A::Tools };
    case Workspace::Animation: return { A::Tools }; // its tools fill the middle; the scene tree is the Scene view's (Kees 2026-12-06)
    case Workspace::Assets: return {}; // the browser fills the middle (the Asset studio); Scene keeps its own Assets tab
    // The UI view lists its pages and their elements in its own left column; the game's files added nothing there (Kees
    // 2026-12-04), so its side bar is hidden as Ctrl+B hides it.
    case Workspace::Ui: return {};
    case Workspace::Count: break;
    }
    return {};
}

std::string EditorModule::sideWindow(Activity activity) const {
    static constexpr const char* kIds[] = { "###SideScene", "###SideFiles", "###SideSearch", "###SideSystems", "###SideAssets", "###SideTools" };
    const std::vector<Activity> lists = sideLists();
    return !lists.empty() && lists.front() == activity ? std::string(kSideBar) : std::string(kIds[int(activity)]);
}

void EditorModule::sideBar(const std::vector<Item>& items) {
    if (!m_prefs.showSideBar) return;
    // One panel tab for each thing the side bar lists in this view (Kees 2026-11-27: "just make 4 tabs", no row of
    // icons and no second title under the tab).
    static constexpr const char* kTitles[] = { "Scene", "Files", "Search", "Systems", "Assets", "Tools" };
    static constexpr ui::Icon kIcons[] = { tb::ListTree, tb::Files, tb::Search, tb::Puzzle, tb::Package, tb::Tool };
    static constexpr const char* kWhy[] = {
        "Shows the scene tree: what the game is made of right now (camera, environment, lights, models, bodies, probes). Click a row to pick it, and the inspector shows its values.",
        "Shows the game's folder: scripts, scenes, models, moods and sounds. Double-click a text file to edit it in the Code view, so you can change the game without leaving the editor.",
        "Find scene nodes, files and commands by name, all at once.",
        "Shows the engine's systems (modules), each with its own panel and its own problems, so you can find which system a warning came from.",
        "Every model of the game and the installed packs: drag one into the scene view (or pick it and press Place).",
        "The tools of this view: pick one to fill the middle.",
    };
    const std::vector<Activity> lists = sideLists();
    if (lists.empty()) return;
    if (gui::dock::Window w; gui::dock::window(gui::hash(kSideBar), w) && w.dockId != 0) m_sideDock = w.dockId;
    // A column too narrow for every name: the tabs you are not on show their icon (the tooltip names them), and where
    // even the open one's name doesn't fit beside them, every tab is its icon.
    const float fs = gui::fontSize();
    auto named = [&](Activity a) { return std::string(ui::utf8(kIcons[int(a)]).s) + "  " + kTitles[int(a)]; };
    bool narrow = false, icons = false;
    if (gui::dock::Node node; lists.size() > 1 && m_sideDock != 0 && gui::dock::node(m_sideDock, node)) {
        const float tab = fs * 1.7f; // a tab's own padding
        float all = fs * 4.5f, one = fs * 2.5f; // the panel's arrow (and, with names, its close cross)
        for (Activity a : lists) {
            const float whole = gui::calcTextSize(named(a).c_str()).x + tab;
            all += whole;
            one += a == m_sideInFront ? whole : fs + tab;
        }
        narrow = node.size.x < all;
        icons = node.size.x < one;
    }
    if (std::find(lists.begin(), lists.end(), m_sideInFront) == lists.end()) m_sideInFront = lists.front();
    bool open = true;
    m_treeFocused = false; // the scene tab sets it while it is the one shown
    for (Activity a : lists) {
        const std::string id = sideWindow(a);
        const bool first = a == lists.front();
        const std::string title = (narrow && (icons || a != m_sideInFront) ? std::string(ui::utf8(kIcons[int(a)]).s) : named(a)) + id;
        ui::tabTip(id.c_str(), kTitles[int(a)], kWhy[int(a)]);
        placeNextDebugWindowHint();
        if (!first && m_sideDock != 0) gui::setNextWindowDockId(m_sideDock, gui::Cond::FirstUseEver);
        // No close cross in a narrow column: the tabs need its room (Ctrl+B and the top bar's button hide the side bar).
        if (gui::begin(title.c_str(), first && !narrow ? &open : nullptr, first ? 0 : gui::WindowFlags::NoFocusOnAppearing)) {
            m_sideInFront = a;
            if (gui::isWindowFocused(gui::FocusedFlags::ChildWindows) && m_prefs.activity != int(a)) {
                m_prefs.activity = int(a);
                keepPrefs();
            }
            switch (a) {
            case Activity::Scene: sceneTree(items); break;
            case Activity::Files: filesView(); break;
            case Activity::Search: searchView(items); break;
            case Activity::Systems: systemsView(); break;
            case Activity::Assets: assetsView(); break;
            case Activity::Tools: viewTools(); break;
            case Activity::Count: break;
            }
        }
        gui::end();
    }
    // The remembered tab in front once the tabs exist, and the one a command asked for.
    if (!m_sideShown && m_sideFocus == Activity::Count) m_sideFocus = Activity(std::clamp(m_prefs.activity, 0, int(Activity::Count) - 1));
    if (m_sideShown && m_sideFocus != Activity::Count) {
        if (std::find(lists.begin(), lists.end(), m_sideFocus) != lists.end()) focusWindow(sideWindow(m_sideFocus).c_str());
        m_sideFocus = Activity::Count;
    }
    m_sideShown = true;
    if (!open) {
        m_prefs.showSideBar = false;
        keepPrefs();
    }
}

void EditorModule::projectPanel() {
    // The Code and UI views list the folder in the side bar: one list of files at a time.
    if (!m_prefs.showProject || m_view == Workspace::Code || m_view == Workspace::Ui) return;
    if (hiddenWithColumn(kProject, kSideBar, m_prefs.showSideBar)) return; // G88: Ctrl+B hides the whole left column
    const std::string title = std::string(ui::utf8(tb::Files).s) + "  Project" + kProject;
    placeNextDebugWindowHint();
    bool open = true;
    if (gui::begin(title.c_str(), &open)) filesView();
    gui::end();
    if (!open) {
        m_prefs.showProject = false;
        keepPrefs();
    }
}

void EditorModule::sceneTree(const std::vector<Item>& items) {
    Application& app = *m_app;
    // The toolbar: filter, collapse all, expand all.
    const float fs = gui::fontSize();
    addButton(); // + Add: a cube, sphere, light... (EditorAddUi.cpp)
    gui::sameLine();
    gui::setNextItemWidth(-(gui::frameHeight() + gui::style().itemSpacing.x) * 3.0f);
    // A filter is no document: it keeps no undo of its own, so Ctrl+Z typed in it undoes the scene (shortcuts()); without that
    // the field took every Ctrl+Z while it had the cursor (proof-run fail on f6489df32).
    gui::inputTextWithHint("##filter", "Filter nodes", m_filter, sizeof m_filter, gui::InputTextFlags::NoUndoRedo);
    m_filterTyping = gui::isItemActive();
    ui::explain("Filter nodes", "Show only the nodes whose name, or whose group's name, has this text in it (any case). Groups with a match stay open.");
    gui::sameLine();
    // The game's levels and scenes, one click to open (G549, Kees 10 Dec: "how do I open a scene? I have no idea").
    if (ui::iconButton(tb::LayoutDashboard, "levels", "Levels and scenes: the game's levels (levels/*.level.json) and scene files, to open with a click."))
        gui::openPopup("levelsAndScenes");
    if (gui::beginPopup("levelsAndScenes")) {
        auto* scripts = app.getModule<ScriptModule>();
        const std::filesystem::path game = scripts ? std::filesystem::path(scripts->projectFolder()) : std::filesystem::path();
        std::vector<std::filesystem::path> levels, scenes;
        std::error_code ec;
        if (!game.empty())
            for (std::filesystem::recursive_directory_iterator it(game, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
                const std::string n = it->path().filename().string();
                if (it->is_directory(ec)) {
                    if (it.depth() >= 2 || n.empty() || n[0] == '.' || n == "build" || n == "bin") it.disable_recursion_pending();
                    continue;
                }
                if (n.ends_with(".level.json")) levels.push_back(it->path());
                else if (n.ends_with(".scene.json") || n.ends_with(".scene.yml") || n.ends_with(".scene.yaml")) scenes.push_back(it->path());
            }
        std::sort(levels.begin(), levels.end());
        std::sort(scenes.begin(), scenes.end());
        gui::pushTextWrapPos(gui::fontSize() * 24.0f);
        gui::textDisabled("The game builds its world from these in its scripts (the scene tree shows what it built). Open one to see and change it.");
        gui::popTextWrapPos();
        gui::separator();
        gameLevelsItems(); // game.json "levels": named, with Play from here and the scripts that build each (EditorScenesUi.cpp)
        if (levels.empty() && scenes.empty()) gui::textDisabled("No levels or scenes in this game yet: the Level panel (View > Level) draws one.");
        for (const auto& f : levels) {
            const std::string n = f.filename().string();
            if (ui::menuItem(tb::LayoutDashboard, n.substr(0, n.size() - 11).c_str(), nullptr, false,
                             ("A level: opens " + f.lexically_relative(game).generic_string() + " in the Level panel.").c_str()))
                openByKind(f.string());
        }
        if (!levels.empty() && !scenes.empty()) gui::separator();
        for (const auto& f : scenes)
            if (ui::menuItem(tb::Map, f.filename().string().c_str(), nullptr, false, ("A scene file: opens " + f.lexically_relative(game).generic_string() + ".").c_str()))
                openByKind(f.string());
        gui::endPopup();
    }
    gui::sameLine();
    if (ui::iconButton(tb::ArrowsMinimize, "collapse", "Collapse every group: the tree shows only the kinds (Lights, Models...), each folded shut.")) {
        for (int k = 0; k < int(Kind::Module); ++k) m_collapsed.insert("/" + gameName(app) + "/" + kindGroup(Kind(k)));
        m_openFolders.clear();
    }
    gui::sameLine();
    if (ui::iconButton(tb::ArrowsMaximize, "expand", "Expand every group: every kind and folder opens, so every row of the scene shows.")) m_collapsed.clear();
    gui::separator();

    // Rows: the things in the scene. Not the modules (those are in Systems) and not the
    // scripts and events: they are code, not scene parts (Kees), so they live in the Files
    // and Code views; a model run by a script shows a script mark that opens it.
    // Kept from frame to frame and written over (pf6d: per-frame allocations): a row's strings keep their room, and the
    // tree below is built again only when the rows changed.
    static std::vector<const Item*> rowsItems;
    static std::vector<editor::TreeRow> rows;
    rowsItems.clear();
    size_t rowCount = 0;
    // A town has tens of thousands of models: each group and folder lists its first
    // kMaxGroupRows (that pass the filter); the rest are counted under the tree.
    // The picked one is always listed, so the tree can show where it is.
    constexpr int kMaxGroupRows = 400;
    const std::string rowFilter = lowerCase(m_filter);
    // Counted per kind and folder: a game group of 45 blocks after 700 trees
    // still lists all 45 (the cap was per kind, so it showed only the picked one).
    std::unordered_map<std::string, int> perFolder;
    int perKind[int(Kind::Module) + 1] = {}; // all that pass the filter, listed or not
    int hiddenRows = 0;
    auto models = app.getModule<ModelModule>();
    // Models of one file fold under that file's name when there are two or
    // more of it and the game gave them no group of its own (models.group).
    auto stemOf = [](const std::string& label) {
        const size_t hash = label.rfind(" #");
        return hash == std::string::npos ? std::string_view(label) : std::string_view(label).substr(0, hash);
    };
    std::unordered_map<std::string_view, int> perStem; // views into the items' labels
    for (const Item& it : items)
        if (it.kind == Kind::Model && (!models || models->group(it.id).empty())) ++perStem[stemOf(it.label)];
    int selectedRow = -1;
    auto* groupScripts = app.getModule<ScriptModule>(); // lights' groups
    std::string folderKey; // "kind/folder", written over for each row
    for (const Item& it : items) {
        if (it.kind == Kind::Module || it.kind == Kind::Script || it.kind == Kind::Event) continue;
        // A row passes the filter by its name, its kind's, or its group's (editor usability log 19 Dec row 18: the
        // group "Street test" wasn't found by its own name): a group that matches lists all it holds.
        // Each word typed, in any order, as the Assets filter (G922): "sign road" finds SM_Prop_Sign_Road_01 (f6cf67b52 check).
        const std::string kindName = kindGroup(it.kind);
        if (!rowFilter.empty() && !matchesEveryWord(it.label + " " + kindName, rowFilter)) {
            std::string groupName;
            if (it.kind == Kind::Model && models) groupName = models->group(it.id);
            else if (it.kind == Kind::Light && groupScripts) groupName = groupScripts->lightGroup(int(it.id));
            if (groupName.empty() || !matchesEveryWord(it.label + " " + kindName + " " + groupName, rowFilter)) continue;
        }
        const bool picked = selectable(it);
        std::string_view folder;
        Kind filedAs = it.kind;
        if (it.kind == Kind::Model) {
            if (models && !models->group(it.id).empty()) folder = models->group(it.id);
            else if (const std::string_view stem = stemOf(it.label); perStem[stem] >= 2) folder = stem;
        }
        // A lamp in a group (light.point group=, or Put in group) stands in that group beside its models (19 Dec: a lamp
        // and its lights are one group to move, hide, lock and delete).
        std::string lightGroupName;
        if (it.kind == Kind::Light && groupScripts) {
            lightGroupName = groupScripts->lightGroup(int(it.id));
            if (!lightGroupName.empty()) {
                folder = lightGroupName;
                filedAs = Kind::Model;
            }
        }
        ++perKind[int(it.kind)];
        folderKey.assign(std::to_string(int(filedAs))).append("/").append(folder);
        if (++perFolder[folderKey] > kMaxGroupRows && !picked) {
            ++hiddenRows;
            continue;
        }
        if (picked) selectedRow = int(rowCount);
        rowsItems.push_back(&it);
        if (rowCount == rows.size()) rows.emplace_back();
        editor::TreeRow& row = rows[rowCount++];
        row.group.assign(kindGroup(filedAs));
        row.label.assign(it.label);
        row.groupAlone = it.kind == Kind::Camera || it.kind == Kind::Look || it.kind == Kind::Probes;
        row.folder.assign(folder);
        row.parentRow = -1;
    }
    rows.resize(rowCount);
    // E10: a model hung under another (models.setParent, or dragged onto it here) shows under it, at any depth.
    auto* nestScripts = app.getModule<ScriptModule>();
    if (nestScripts && !nestScripts->placedOverrides().parents.empty()) {
        std::unordered_map<uint32_t, int> rowOfModel;
        for (size_t r = 0; r < rowsItems.size(); ++r)
            if (rowsItems[r]->kind == Kind::Model) rowOfModel[rowsItems[r]->id] = int(r);
        for (const auto& [childKey, parentKey] : nestScripts->placedOverrides().parents) {
            const auto c = rowOfModel.find(nestScripts->placedInstance(childKey));
            const auto pr = rowOfModel.find(nestScripts->placedInstance(parentKey));
            if (c != rowOfModel.end() && pr != rowOfModel.end()) rows[size_t(c->second)].parentRow = pr->second;
        }
    }
    static std::vector<editor::TreeRow> builtRows;
    static std::string builtRoot;
    static std::vector<editor::TreeNode> nodes;
    const std::string root = gameName(app);
    auto sameRow = [](const editor::TreeRow& a, const editor::TreeRow& b) {
        return a.parentRow == b.parentRow && a.groupAlone == b.groupAlone && a.label == b.label && a.group == b.group && a.folder == b.folder;
    };
    if (nodes.empty() || root != builtRoot || !std::equal(rows.begin(), rows.end(), builtRows.begin(), builtRows.end(), sameRow)) {
        nodes = editor::buildTree(root, rows);
        builtRows = rows;
        builtRoot = root;
    }
    m_rowOrder.swap(m_rowOrderNext); // last frame's rows, for Shift click
    m_rowOrderNext.clear();
    const std::string filter = lowerCase(m_filter);
    auto matches = [&](const editor::TreeNode& n) { return filter.empty() || matchesEveryWord(n.label, filter); };
    // Each node's path ("/Game/Models/Crate.fbx"): the key it is opened and closed by.
    std::vector<int> parentOf(nodes.size(), -1);
    for (size_t i = 0; i < nodes.size(); ++i)
        for (int c : nodes[i].children) parentOf[size_t(c)] = int(i);
    auto pathOf = [&](int i) {
        std::string path;
        for (int at = i; at >= 0; at = parentOf[size_t(at)]) path = "/" + nodes[size_t(at)].label + path;
        return path;
    };
    // Something new picked (in the scene view, the search, the inspector):
    // open the groups and folders it is in, scroll to it and flash it once.
    const bool newPick = m_hasSelection && (m_treeSeenKind != m_selected.kind || m_treeSeenId != m_selected.id || !m_treeSeen);
    int revealNode = -1;
    if (newPick) {
        m_treeSeen = true;
        m_treeSeenKind = m_selected.kind;
        m_treeSeenId = m_selected.id;
        // Scroll for a few frames: groups opened now make the list longer
        // only from the next frame, and ImGui clamps a scroll to the length
        // it knew (a row near the bottom stayed out of view).
        m_treeRevealLeft = 4;
        m_treeKeyStep = false;
    }
    if (m_treeRevealLeft > 0 && m_hasSelection) {
        --m_treeRevealLeft;
        for (size_t i = 0; i < nodes.size() && selectedRow >= 0; ++i)
            if (nodes[i].row == selectedRow) revealNode = int(i);
        for (int at = revealNode >= 0 ? parentOf[size_t(revealNode)] : -1; at > 0; at = parentOf[size_t(at)]) {
            const std::string p = pathOf(at);
            if (nodes[size_t(at)].folder) m_openFolders.insert(p);
            else m_collapsed.erase(p);
        }
        if (revealNode >= 0 && newPick) m_treeFlashUntil = gui::time() + 1.2;
    }
    if (!m_hasSelection) m_treeSeen = false;

    // F2 (Godot, VS Code) renames the picked model while the tree has the keyboard; elsewhere F2 still hides the editor.
    m_treeFocused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    if (m_treeFocused && !m_renaming && m_hasSelection && m_selected.kind == Kind::Model && models && std::exchange(m_f2Rename, false))
        startRename(&m_selected, {}, models->name(m_selected.id).empty() ? m_selected.label : models->name(m_selected.id));
    treeArrowKeys();
    gui::beginChild("tree");
    gui::DrawList dl = gui::windowDrawList();
    const float indent = fs * 1.0f; // per level (Kees: the tree started too far right)
    const float rowH = std::round(fs * 1.5f);
    const uint32_t lineCol = treeLineColour();
    // The slots of a row, from its left edge x: [arrow 0..1.0fs] [icon 1.1..2.4fs] [name 2.6fs..].
    // The icon is centred in its slot by its own width, so wide glyphs (the
    // cube) and narrow ones line up and none reaches into the arrow.
    constexpr float kArrowW = 1.0f, kIconL = 1.1f, kIconW = 1.3f, kTextL = 2.6f;

    // A folder row's group ("Town/Shop 3"), or "" for a fold of copies of one file and every other row.
    std::set<std::string> realGroups;
    for (const Item* r : rowsItems) {
        std::string g = r->kind == Kind::Model && models ? models->group(r->id)
                        : r->kind == Kind::Light && groupScripts ? groupScripts->lightGroup(int(r->id)) : std::string();
        for (; !g.empty(); g = g.find('/') == std::string::npos ? std::string() : g.substr(0, g.rfind('/'))) realGroups.insert(g);
    }
    const std::string groupsPrefix = "/" + nodes[0].label + "/" + kindGroup(Kind::Model) + "/";
    auto modelGroupOf = [&](const std::string& path) -> std::string {
        if (path.rfind(groupsPrefix, 0) != 0) return {};
        std::string g = path.substr(groupsPrefix.size());
        return realGroups.count(g) ? g : std::string();
    };
    std::vector<float> iconLeft(nodes.size(), 0.0f); // where each drawn row's icon starts (its guide line ends just before)
    // Draws node `i` and its children; returns the y of its row's middle.
    std::function<bool(int)> anyMatch = [&](int c) {
        if (matches(nodes[size_t(c)])) return true;
        for (int g : nodes[size_t(c)].children)
            if (anyMatch(g)) return true;
        return false;
    };
    // Each level's path is built in a string kept from frame to frame (a deque: adding a deeper level keeps the
    // references to the ones above valid), so a frame doesn't make a new string per row (pf6d: per-frame allocations).
    static std::deque<std::string> levelPaths;
    std::function<float(int, int)> draw = [&](int i, int level) -> float {
        const editor::TreeNode& n = nodes[size_t(i)];
        while (levelPaths.size() <= size_t(level)) levelPaths.emplace_back();
        std::string& path = levelPaths[size_t(level)];
        if (level == 0) path.clear();
        else path.assign(levelPaths[size_t(level - 1)]);
        path += '/';
        path += n.label;
        const Item* item = n.row >= 0 ? rowsItems[size_t(n.row)] : nullptr;
        // Children that pass the filter: all of them when this row passes (always, with no filter).
        const bool allKids = matches(n);
        std::vector<int> someKids;
        if (!allKids)
            for (int c : n.children)
                if (anyMatch(c)) someKids.push_back(c);
        const std::vector<int>& kids = allKids ? n.children : someKids;
        const bool hasKids = !n.children.empty();
        // Kind groups start open and folders closed; a filter opens both.
        const bool open = hasKids && (i == 0 || !filter.empty() || (n.folder ? m_openFolders.count(path) > 0 : !m_collapsed.count(path)));
        const glm::vec2 start = gui::cursorScreenPos();
        // The root is a title over the tree, and its children start at the left edge under it (Kees 2026-11-24:
        // "it just starts too far to the right"); each level below steps in by one indent.
        const float x = start.x + float(std::max(0, n.depth - 1)) * indent;
        const float midY = std::round(start.y + rowH * 0.5f);
        gui::pushId(path.c_str());
        const bool groupShown = !item && n.folder && !m_hasSelection && !m_inspectGroup.empty() && modelGroupOf(path) == m_inspectGroup;
        if (item) m_rowOrderNext.push_back(*item);
        const bool selected = (item && (selectable(*item) || inPicked(*item))) || groupShown;
        const bool clicked = gui::selectable("##row", selected, gui::SelectableFlags::AllowOverlap | gui::SelectableFlags::AllowDoubleClick, glm::vec2(0.0f, rowH));
        // The row's own right-click (b35 mouse test: on a model row the menu never opened, because a context menu takes the
        // last control drawn, which on such a row is its padlock or eye button, not the row).
        const bool rowMenu = gui::isItemHovered() && gui::isMouseReleased(khy::MouseButton::Right);
        const bool rowHovered = gui::isItemHovered();
        ui::hasTip(); // what the row is, below once its parts are drawn
        // The row draws its words itself: its name and tooltip go to the mouse tests here, on the row's own item
        // (they read no names and no tooltips on the scene tree's rows, mouse tests b34).
        auto rowWhy = [&]() -> std::string {
            if (item && item->kind == Kind::Model && models) {
                // The row shows the thing's name (its own, its prefab's): its file goes here (G351 EP-4).
                const std::string file = models->modelPath(models->instanceModel(item->id));
                return kindExplain(item->kind) + (file.empty() ? std::string() : " File: " + file + ".");
            }
            if (item) return kindExplain(item->kind);
            if (i == 0) return "The running game. Its parts are grouped by kind below, live: they change as the game runs. Click it to see the game's "
                               "own settings (weapons, jump, speed...) in the Inspector.";
            if (n.folder)
                return "A group: models the game filed together (models.group in code, or Put in group here), or copies of one model file, folded "
                       "under its name. Click to open or close it. The small badge after the name: how many models are in it.";
            Kind kindOfGroup = Kind::Module;
            for (int k = 0; k < int(Kind::Module); ++k)
                if (n.label == kindGroup(Kind(k))) kindOfGroup = Kind(k);
            return kindGroupExplain(kindOfGroup) + " The small badge after the name: how many there are.";
        };
        if (uiprobe::active()) {
            uiprobe::noteName(n.label.c_str());
            const std::string whole = n.label + ". " + rowWhy();
            uiprobe::noteTip(whole.c_str());
        }
        const glm::vec2 rowLo = gui::itemRectMin(), rowHi = gui::itemRectMax();
        // Drag a model onto a group to put it in, onto Models to take it out (Godot's and Unity's drag to re-parent);
        // onto another model to hang it under that one (E10), and onto Models or a group to take it off its parent.
        if (item && item->kind == Kind::Model && models && gui::beginDragDropSource()) {
            const uint32_t dragged = item->id;
            gui::setDragDropPayload("KHY_TREE_MODEL", &dragged, sizeof dragged);
            gui::text("%s", n.label.c_str());
            gui::endDragDropSource();
        }
        if (!item && models && i != 0) {
            const std::string target = n.folder ? modelGroupOf(path) : std::string();
            const bool modelsRow = !n.folder && n.label == kindGroup(Kind::Model);
            if ((!target.empty() || modelsRow) && gui::beginDragDropTarget()) {
                gui::Payload p;
                if (gui::acceptDragDropPayload("KHY_TREE_MODEL", p) && p.size == int(sizeof(uint32_t))) {
                    uint32_t dropped = 0;
                    std::memcpy(&dropped, p.data, sizeof dropped);
                    if (models->group(dropped) != target) setModelGroup(dropped, target);
                    if (nestScripts && !nestScripts->placedParent(nestScripts->placedKey(dropped)).empty()) setModelParent(dropped, 0);
                }
                gui::endDragDropTarget();
            }
        }
        if (item && item->kind == Kind::Model && models && gui::beginDragDropTarget()) {
            gui::Payload p;
            if (gui::acceptDragDropPayload("KHY_TREE_MODEL", p) && p.size == int(sizeof(uint32_t))) {
                uint32_t dropped = 0;
                std::memcpy(&dropped, p.data, sizeof dropped);
                if (dropped != item->id && setModelParent(dropped, item->id)) m_collapsed.erase(path); // open, so the child shows
            }
            gui::endDragDropTarget();
        }
        if (i == revealNode && m_treeKeyStep) {
            // An arrow key's step only keeps the row in view, as a file list does: centring it shifted the whole list
            // against the step on every press (dbd4c24c8 check, G889).
            const float top = gui::windowPos().y, bottom = top + gui::windowHeight();
            if (rowLo.y < top) gui::setScrollY(gui::scrollY() - (top - rowLo.y));
            else if (rowHi.y > bottom) gui::setScrollY(gui::scrollY() + (rowHi.y - bottom));
        } else if (i == revealNode) {
            // In the middle of the list (Kees: "show it in the center of the list").
            gui::setScrollHereY(0.5f);
        }
        if (selected && gui::time() < m_treeFlashUntil) {
            const float a = float(m_treeFlashUntil - gui::time()) / 1.2f;
            dl.addRect(rowLo, rowHi, ui::colour(ui::Colour::Neon, a), fs * 0.2f, 2.0f);
        }
        if (i == 0) dl.addRectFilled(rowLo, rowHi, ui::colour(ui::Colour::Violet, 0.22f), fs * 0.25f); // the title's band
        // The arrow, the coloured icon, the name.
        if (hasKids && i != 0) {
            // As big as the icons and centred on the row (Kees 2026-11-25: "not aligned and it looks small").
            treeArrow(dl, std::round(x + fs * kArrowW * 0.5f), midY, fs, open, ui::colour(ui::Colour::Mist, 0.85f));
        }
        ui::Icon icon = tb::DeviceGamepad2;
        uint32_t tint = ui::colour(ui::Colour::Lilac);
        Kind groupKind = Kind::Module;
        bool exactTint = false; // a colour picked for it shows as picked, also with monochrome icons
        if (item) {
            icon = shownIcon(*item, &tint, &exactTint);
        } else if (n.folder) {
            icon = open ? tb::FolderOpen : tb::Folder;
            tint = ui::colour(ui::Colour::Orange);
            if (const std::string gp = modelGroupOf(path); !gp.empty())
                if (auto* sm = m_app->getModule<ScriptModule>())
                    if (auto gi = sm->placedGroupInfo().find(gp); gi != sm->placedGroupInfo().end()) {
                        if (const auto own = groupIconByName(gi->second.icon)) icon = *own;
                        if (glm::vec3 c; parseHexColour(gi->second.colour, c)) { tint = gui::toU32(glm::vec4(c, 1.0f)); exactTint = true; }
                    }
        } else if (i != 0) {
            for (int k = 0; k < int(Kind::Module); ++k)
                if (n.label == kindGroup(Kind(k))) groupKind = Kind(k);
            icon = nodeKindIcon(groupKind);
            tint = kindColour(groupKind);
        }
        gui::Font* iconFont = ui::fontFor(icon.set);
        const auto glyphText = ui::utf8(icon); // keep the bytes alive: .s points into it
        const char* glyph = glyphText.s;
        const float glyphW = gui::fontTextSize(iconFont, fs, glyph).x;
        const float iconX = i == 0 ? x + fs * 0.3f : x + fs * kIconL + std::max(0.0f, (fs * kIconW - glyphW) * 0.5f);
        dl.addText(iconFont, fs, glm::vec2(std::round(iconX), midY - fs * 0.5f), exactTint ? tint : ui::iconColour(tint), glyph); // white in Monochrome, unless a colour was picked
        iconLeft[size_t(i)] = std::round(iconX);
        const float textX = i == 0 ? std::round(iconX + glyphW + fs * 0.35f) : x + fs * kTextL;
        // The name stops before the padlock and eye buttons or the edge: long names are cut, not drawn under them.
        const bool modelEye = item && item->kind == Kind::Model && models;
        // Every thing's row has both (Kees 2026-11-29: "I should be able to lock anything I want"); greyed where the row has
        // nothing in the scene view to hide or lock (the camera, the mood, a script).
        const bool eye = item != nullptr;
        const bool lockable = item != nullptr;
        const bool canLock = item && (!lockKey(*item).empty() || (item->kind == Kind::Model && models) || kindHasLock(item->kind));
        Item script;
        std::string scriptTip;
        // (the land a script made too: "Terrain (made by look.lua)", Kees 19 Dec)
        const bool scripted = item && ((item->kind == Kind::Model && modelScript(item->id, script, scriptTip)) || terrainScript(*item, script, scriptTip));
        const float buttonW = gui::frameHeight() + gui::style().itemSpacing.x;
        // A folder of models (a group, or copies of one file): its padlock and eye act on everything in it.
        std::vector<uint32_t> members;
        std::vector<Item> lightMembers; // the group's lamps: its padlock and eye act on them too
        if (!item && n.folder && models) {
            if (const std::string g = modelGroupOf(path); !g.empty()) {
                members = models->inGroup(g);
                if (groupScripts)
                    for (const Item* r : rowsItems)
                        if (r->kind == Kind::Light) {
                            const std::string lg = groupScripts->lightGroup(int(r->id));
                            if (lg == g || (lg.size() > g.size() && lg.compare(0, g.size(), g) == 0 && lg[g.size()] == '/')) lightMembers.push_back(*r);
                        }
            } else
                for (const int c : n.children)
                    if (const int r = nodes[size_t(c)].row; r >= 0 && rowsItems[size_t(r)]->kind == Kind::Model) members.push_back(rowsItems[size_t(r)]->id);
        }
        const bool groupButtons = !members.empty() || !lightMembers.empty();
        const float clipRight = rowHi.x - (eye || groupButtons ? buttonW : 0.0f) - (lockable || groupButtons ? buttonW : 0.0f) - (scripted ? buttonW : 0.0f);
        char count[24] = {};
        if (!item && hasKids && i != 0) {
            size_t shownCount = n.children.size();
            if (!n.folder && groupKind != Kind::Module && perKind[int(groupKind)] > int(shownCount)) shownCount = size_t(perKind[int(groupKind)]); // the whole group, listed or not
            if (n.folder) { // a folder of models: all that are in it, listed or not ("/Game/Models/" before its own path)
                const std::string prefix = "/" + nodes[0].label + "/" + kindGroup(Kind::Model) + "/";
                if (path.rfind(prefix, 0) == 0)
                    if (auto f = perFolder.find(std::to_string(int(Kind::Model)) + "/" + path.substr(prefix.size())); f != perFolder.end() && f->second > int(shownCount))
                        shownCount = size_t(f->second);
            }
            std::snprintf(count, sizeof count, "%zu", shownCount);
        }
        const std::string groupPath = !item && n.folder ? modelGroupOf(path) : std::string();
        const bool renamingThis = m_renaming && ((item && m_renameGroup.empty() && item->kind == m_renameItem.kind && item->id == m_renameItem.id) ||
                                                 (!groupPath.empty() && groupPath == m_renameGroup));
        if (renamingThis) {
            // Typed in place of the name: Enter or a click elsewhere keeps it, Esc leaves it as it was.
            const glm::vec2 back = gui::cursorScreenPos();
            gui::setCursorScreenPos(glm::vec2(textX, rowLo.y + (rowH - gui::frameHeight()) * 0.5f));
            gui::setNextItemWidth(std::max(fs * 4.0f, clipRight - textX));
            if (m_renameFocus) gui::setKeyboardFocusHere();
            const bool enter = gui::inputText("##rename", m_renameBuf, sizeof m_renameBuf, gui::InputTextFlags::EnterReturnsTrue | gui::InputTextFlags::AutoSelectAll);
            ui::explain("Rename", "Type the new name and press Enter (or click elsewhere). Esc keeps the old name. One undo step; Save keeps it.");
            const bool started = m_renameFocus;
            m_renameFocus = false;
            if (gui::isKeyPressed(Key::Escape, false)) m_renaming = false;
            else if (enter || (!started && gui::isItemDeactivated())) {
                std::string typed = m_renameBuf;
                while (!typed.empty() && typed.back() == ' ') typed.pop_back();
                if (item && models) setModelName(item->id, typed == item->label ? models->name(item->id) : typed);
                else if (!typed.empty()) {
                    // A group keeps its parent: only the last part is its name ("Town/Shop 3" -> "Town/Bakery").
                    const size_t slash = groupPath.rfind('/');
                    renameGroup(groupPath, slash == std::string::npos ? typed : groupPath.substr(0, slash + 1) + typed);
                }
                m_renaming = false;
            }
            gui::setCursorScreenPos(back);
        }
        dl.pushClipRect(glm::vec2(textX, rowLo.y), glm::vec2(std::max(textX, renamingThis ? textX : clipRight), rowHi.y), true);
        if (i == 0) dl.addText(ui::font(ui::Font::Heading), fs, glm::vec2(textX, midY - fs * 0.5f), gui::colorU32(gui::StyleColor::Text), n.label.c_str()); // bold
        else { // a hidden thing's name greyed, as Godot greys a hidden node
            const bool off = item && (item->kind == Kind::Model ? (models && !models->instanceVisible(item->id)) : kindHasEye(item->kind) && itemHidden(*item));
            dl.addText(glm::vec2(textX, midY - fs * 0.5f), gui::colorU32(off ? gui::StyleColor::TextDisabled : gui::StyleColor::Text), n.label.c_str());
        }
        if (count[0]) { // a small badge, as the launcher's "4 games" pill (158-40n), not a bare number after the name
            const glm::vec2 at(textX + gui::calcTextSize(n.label.c_str()).x + fs * 0.6f, midY - fs * 0.5f);
            const float w = gui::calcTextSize(count).x, padX = fs * 0.4f;
            dl.addRectFilled(glm::vec2(at.x - padX, midY - fs * 0.55f), glm::vec2(at.x + w + padX, midY + fs * 0.55f), ui::colour(ui::Colour::Violet, 0.35f), fs * 0.55f);
            dl.addText(at, ui::colour(ui::Colour::Lilac), count);
        }
        dl.popClipRect();
        // The Assistant can point at it by its name (U2), hovered or not.
        if (i != 0) ui::pointable(n.label.c_str(), rowLo, rowHi);
        // Tooltips: what it is, and how to use it.
        if (rowHovered) ui::explain(n.label.c_str(), rowWhy().c_str());
        // Godot's script mark: code runs this model; a click shows that script.
        if (scripted) {
            const float side = gui::frameHeight();
            gui::sameLine(ui::contentRight() - side - (eye ? buttonW : 0.0f) - (lockable ? buttonW : 0.0f));
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            const Tint scriptTint(ui::Colour::Orange);
            if (ui::iconButton(tb::FileCode, "script", scriptTip.c_str())) {
                // Kees 2026-12-04: a click on a script opens it in the Code view at once (Godot's script mark opens its script).
                m_selected = script;
                m_hasSelection = true;
                m_showInspector = true;
                if (const std::string file = scriptFile(script); !file.empty()) openCode(file);
            }
            gui::popStyleColor();
        }
        // Godot's padlock: a locked thing can't be picked in the view or moved (models and lights the game or editor placed).
        if (lockable) {
            const bool locked = itemLocked(*item);
            const float side = gui::frameHeight();
            gui::sameLine(ui::contentRight() - side - (eye ? buttonW : 0.0f));
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            const Tint lockTint(locked ? ui::Colour::Orange : ui::Colour::Muted);
            gui::beginDisabled(!canLock);
            if (ui::iconButton(locked ? tb::Lock : tb::LockOpen, "lock",
                               !canLock ? "Greyed: this row has nothing in the scene view to click or move."
                               : locked ? "Locked: it can't be clicked in the view or moved. Click to unlock it (one undo step)."
                                        : "Lock it, so a click in the view goes through it and it can't be moved by accident (one undo step; models "
                                          "and lights keep it on Save, other things for this run)."))
                setItemLocked(*item, !locked);
            gui::endDisabled();
            gui::popStyleColor();
        }
        // Godot's eye on the right for things that can be shown and hidden.
        if (eye && !modelEye) { // a light, an effect, a sound, a body...: the eye switches it off (or out of the editor's view)
            const bool canHide = kindHasEye(item->kind);
            const bool shown = !canHide || !itemHidden(*item);
            gui::sameLine(ui::contentRight() - gui::frameHeight());
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            const Tint eyeTint(shown ? ui::Colour::Mist : ui::Colour::Muted);
            const char* why = !canHide ? "Greyed: this row has nothing in the scene view to hide."
                              : item->kind == Kind::Sound ? (shown ? "Silence this sound (this run)." : "Hear this sound again.")
                              : item->kind == Kind::Light ? (shown ? "Switch this light off (the Sun off makes the scene dark; it stays listed here, "
                                                                     "greyed, to switch it on again)." : "Switch this light on again.")
                              : item->kind == Kind::Effect ? (shown ? "Hide this effect (this run)." : "Show this effect again.")
                                                           : (shown ? "Hide it in the editor: no outline and no pick in the scene view (the game still has "
                                                                      "it; this run)." : "Show it in the editor again.");
            gui::beginDisabled(!canHide);
            if (ui::iconButton(shown ? tb::Eye : tb::EyeOff, "eye", why)) hidePicked(*item, shown);
            gui::endDisabled();
            gui::popStyleColor();
        } else if (eye) {
            const bool shown = models->instanceVisible(item->id);
            const float side = gui::frameHeight();
            gui::sameLine(ui::contentRight() - side);
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            const bool scriptPlaced = m_app->getModule<ScriptModule>() && !m_app->getModule<ScriptModule>()->placedKey(item->id).empty();
            const Tint eyeTint(shown ? ui::Colour::Mist : ui::Colour::Muted);
            // G169 (PC 179adf965): Player #1's eye was greyed and did nothing while its tip spoke of hiding. A model the game's
            // code makes is hidden for this run (setItemHidden's C++ path, as Delete does); the game may show it again.
            if (ui::iconButton(shown ? tb::Eye : tb::EyeOff, "eye",
                               scriptPlaced ? "Show or hide this model (one undo step, kept by Save)."
                                            : shown ? "Hide this model for this run (one undo step). The game's code makes it, so Save doesn't keep "
                                                      "this, and the game may show it again."
                                                    : "Show this model again.")) {
                if (inPicked(*item) && !m_alsoPicked.empty()) {
                    hidePicked(*item, shown);
                } else if (scriptPlaced) {
                    PlacedOverride p = decomposePlacement(models->transform(item->id));
                    p.tint = models->instanceTint(item->id);
                    p.visible = !shown;
                    placeModel(item->id, p);
                } else {
                    setItemHidden(*item, shown);
                }
            }
            gui::popStyleColor();
        }
        if (groupButtons) {
            const float side = gui::frameHeight();
            bool locked = members.empty() || groupAllLocked(members), shown = !members.empty() && !groupAllHidden(members);
            for (const Item& l : lightMembers) {
                locked = locked && itemLocked(l);
                shown = shown || !itemHidden(l);
            }
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            {
                gui::sameLine(ui::contentRight() - side - buttonW);
                const Tint tintHere(locked ? ui::Colour::Orange : ui::Colour::Muted);
                if (ui::iconButton(locked ? tb::Lock : tb::LockOpen, "lock",
                                   locked ? "Unlock everything in it (one undo step)." : "Lock everything in it: not picked in the view or moved (one undo step).")) {
                    const size_t from = m_undo.mark();
                    if (!members.empty()) setGroupLocked(members, !locked);
                    for (const Item& l : lightMembers)
                        if (itemLocked(l) == locked) setItemLocked(l, !locked);
                    m_undo.mergeFrom(from, locked ? "Unlock group" : "Lock group");
                }
            }
            {
                gui::sameLine(ui::contentRight() - side);
                const Tint tintHere(shown ? ui::Colour::Mist : ui::Colour::Muted);
                if (ui::iconButton(shown ? tb::Eye : tb::EyeOff, "eye", shown ? "Hide everything in it (one undo step)." : "Show everything in it.")) {
                    const size_t from = m_undo.mark();
                    if (!members.empty()) setGroupHidden(members, shown);
                    for (const Item& l : lightMembers)
                        if (itemHidden(l) != shown) setItemHidden(l, shown);
                    m_undo.mergeFrom(from, shown ? "Hide group" : "Show group");
                }
            }
            gui::popStyleColor();
        }
        // Double-click opens, it never renames (Kees 2026-11-26: "double click as like something to open something");
        // a model opens in the Assets view, as a double-click in the scene does. Renaming is F2 or right-click > Rename.
        const bool openIt = clicked && item && item->kind == Kind::Model && gui::isMouseDoubleClicked(khy::MouseButton::Left);
        // A model with children folds by its arrow (E10); a click elsewhere on the row picks it.
        const bool onArrow = clicked && item && hasKids && gui::mousePos().x < x + fs * kArrowW;
        if (onArrow) {
            if (!m_collapsed.erase(path)) m_collapsed.insert(path);
        } else if (clicked) {
            m_inspectGroup.clear();
            if (item) {
                if (gui::keyShift() && m_hasSelection) { // every row from the primary pick to this one
                    int from = -1, to = -1;
                    for (size_t r = 0; r < m_rowOrder.size(); ++r) {
                        if (m_rowOrder[r].kind == m_selected.kind && m_rowOrder[r].id == m_selected.id) from = int(r);
                        if (m_rowOrder[r].kind == item->kind && m_rowOrder[r].id == item->id) to = int(r);
                    }
                    std::vector<Item> range = pickedAll();
                    if (from >= 0 && to >= 0)
                        for (int r = std::min(from, to); r <= std::max(from, to); ++r)
                            if (!inPicked(m_rowOrder[size_t(r)])) range.push_back(m_rowOrder[size_t(r)]);
                    pickWith(range, *item);
                } else if (gui::keyCtrl()) {
                    pickAlso(pickedAll(), *item);
                    m_treeAnchor = *item; // Shift+Up/Down grows from here
                    m_hasTreeAnchor = true;
                } else {
                    m_selected = *item;
                    m_hasSelection = true;
                    m_alsoPicked.clear();
                    m_piece = UINT32_MAX; // its row picks the whole of it (G943)
                    m_treeAnchor = *item;
                    m_hasTreeAnchor = true;
                }
                m_treeSeen = true; // picked here: it is in view already
                m_treeSeenKind = item->kind;
                m_treeSeenId = item->id;
            } else if (i == 0) {
                // The game's own row: nothing in it picked, so the Inspector shows the game and its settings (tune.*, G6).
                m_hasSelection = false;
                m_showInspector = true;
            } else if (hasKids && i != 0) {
                if (n.folder) {
                    if (!m_openFolders.erase(path)) m_openFolders.insert(path);
                    if (std::string gp = modelGroupOf(path); !gp.empty()) { // a group of one's own: the Inspector shows it (158-40u)
                        m_inspectGroup = std::move(gp);
                        m_hasSelection = false;
                        m_showInspector = true;
                    }
                } else if (m_collapsed.count(path)) m_collapsed.erase(path);
                else m_collapsed.insert(path);
            }
        }
        if (openIt) {
            viewAssetOf(item->id);
        }
        if (rowMenu) gui::openPopup("node");
        if (gui::beginPopupContextItem("node") || gui::beginPopup("node")) {
            // Which row it is for, as the scene view's menu says which thing (tester 19 Dec on 5f6dd2289: no header here).
            gui::textDisabled("%s", item ? item->label.c_str() : n.label.c_str());
            gui::separator();
            if (ui::beginMenu(tb::Plus, "Add", "Put something new in the scene: a cube, sphere, capsule, plane, cylinder, light, camera, empty or group (EditorAddUi.cpp).")) {
                addMenuItems();
                gui::endMenu();
            }
            // E10 (Godot's Add Child Node): a new thing hung under this model, on top of it; it follows when this one moves.
            const bool nestable = item && item->kind == Kind::Model && nestScripts && !nestScripts->placedKey(item->id).empty();
            if (nestable && ui::beginMenu(tb::Subtask, "Add Child", "Put something new under this model: it is made on top of it and moves with it, "
                                                                   "as a child in Godot. Drag any model onto another to nest it too.")) {
                addMenuItems(item->id);
                gui::endMenu();
            }
            if (nestable && !nestScripts->placedParent(nestScripts->placedKey(item->id)).empty() &&
                ui::menuItem(tb::ArrowBarUp, "Unparent", nullptr, false, "Take it off the model it hangs under: it stays where it is and no longer follows. One undo step."))
                setModelParent(item->id, 0);
            gui::separator();
            if (item && ui::menuItem(tb::PointerSearch, "Show in Inspector", nullptr, false, "Pick it, so the inspector shows its values.")) {
                m_selected = *item;
                m_hasSelection = true;
                m_showInspector = true;
            }
            if (item && item->kind == Kind::Model && ui::menuItem(tb::Movie, "Animation Studio", nullptr, false,
                                                                  "Opens the Animation editor on it: a character's clips, slots and how it holds things; "
                                                                  "a thing's parts (wheels, a kickstand, a drill's bit), its slots and impact points, who can "
                                                                  "use it, and its animations. For every copy."))
                openAnimationEditorOn(item->id);
            // E8 (Kees 2026-12-04): any model gets a script from its menu, as from + Add component; it opens in the Code view.
            if (item && item->kind == Kind::Model)
                if (auto* sm = m_app->getModule<ScriptModule>()) {
                    const std::string* pn = sm->prefabOf(item->id);
                    const prefab::Prefab* pf = pn ? sm->prefabs().get(*pn) : nullptr;
                    if (pf && !pf->script.empty()) {
                        if (ui::menuItem(tb::Code, "Open Script", nullptr, false, "Opens its Script component's Lua file in the Code view."))
                            openCode((std::filesystem::path(sm->projectFolder()) / pf->script).string());
                    } else if (!pf && !sm->isEditorKey(sm->placedKey(item->id))) {
                        // Placed by the game's code: shown, greyed, with why (G291 PC check: it only wrote the reason to the log).
                        gui::beginDisabled(true);
                        ui::menuItem(tb::FileCode, "Add Script", nullptr, false,
                                     "Can't here: the game's code places this model, so it has no prefab to hold a script. Make a prefab of "
                                     "it (Inspector > Prefab > Make prefab), place a copy from Assets > Prefabs, and add the script to that copy. "
                                     "Or give it behaviour in the script that places it.");
                        gui::endDisabled();
                    } else if (ui::menuItem(tb::FileCode, "Add Script", nullptr, false,
                                            "Gives it a Lua script of its own (its Script component: start, update, entered) and opens it in the Code view. "
                                            "It goes on its prefab, so every copy runs it. One undo step.")) {
                        std::string why;
                        if (!addComponent(*item, "Script", &why)) {
                            log::get(name())->warn("Add Script: {}", why);
                            m_status = "Add Script: " + why; // on screen too, not only in the log
                            m_statusUntil = float(gui::time()) + 10.0f;
                        }
                    }
                }
            // E8 for lights: one a script placed (light.point) opens that script, where its code lives; the sun and the lights
            // the game's C++ makes say how to get a light that takes a script (+ Add > Light is a prefab: Add component > Script).
            if (item && item->kind == Kind::Light)
                if (auto* sm = m_app->getModule<ScriptModule>()) {
                    const std::string key = sm->lightKey(int(item->id));
                    const size_t mark = key.rfind(" light#");
                    std::string pathHere;
                    if (mark != std::string::npos)
                        for (const ScriptModule::ScriptSummary& f : sm->scriptSummaries())
                            if (std::filesystem::path(f.path).filename().string() == key.substr(0, mark)) pathHere = f.path;
                    if (!pathHere.empty()) {
                        if (ui::menuItem(tb::Code, "Open Script", nullptr, false, "Opens the script that placed this light (light.point) in the Code view."))
                            openCode(pathHere);
                    } else {
                        gui::textDisabled("No script: the game's code (or the mood) makes it.");
                        ui::tip("+ Add > Light makes a light that takes a script of its own: Add component > Script in the Inspector.");
                    }
                }
            if (item && item->kind == Kind::Model && models && ui::menuItem(tb::Pencil, "Rename", "F2", false, "Give it a name of your own: the tree shows it instead of the file's name. One undo step; Save keeps it."))
                startRename(item, {}, models->name(item->id).empty() ? item->label : models->name(item->id));
            if (item && item->kind == Kind::Model)
                if (auto* sm = m_app->getModule<ScriptModule>(); sm && !sm->placedKey(item->id).empty() &&
                                                                 ui::beginMenu(tb::Photo, "Icon", "An icon and colour of its own in the Scene tree and the Inspector.")) {
                    uint32_t kindTint = 0;
                    shownIcon(*item, &kindTint);
                    iconEditor("treeModelIcon", false, sm->placedKey(item->id), kindTint);
                    gui::endMenu();
                }
            if (ui::menuItem(tb::Copy, "Copy Name", nullptr, false, "Copy the node's name.")) gui::setClipboardText(n.label.c_str());
            if (const std::string gp = !item && n.folder ? modelGroupOf(path) : std::string(); !gp.empty()) {
                if (ui::menuItem(tb::Pencil, "Rename Group", nullptr, false, "A new name for the group: everything in it moves along. One undo step."))
                    startRename(nullptr, gp, gp.substr(gp.rfind('/') == std::string::npos ? 0 : gp.rfind('/') + 1));
                if (ui::beginMenu(tb::Photo, "Icon", "The icon and colour the Scene tree shows for this group: search every icon by name.")) {
                    iconEditor("treeGroupIcon", true, gp, ui::colour(ui::Colour::Orange));
                    gui::endMenu();
                }
                if (ui::menuItem(tb::Fingerprint, "Copy Group ID", nullptr, false, "Copy the group's id: 16 hex digits made once, that stay when it is renamed."))
                    gui::setClipboardText(groupId(gp).c_str());
                if (ui::menuItem(tb::FileCode, "Group Script", nullptr, false,
                                 "Open the group's own Lua script in the Code view, made the first time: it runs for everything in the group "
                                 "(models.inGroup lists them, groups inside included).")) {
                    const std::string file = attachGroupScript(gp);
                    if (auto* sm = m_app->getModule<ScriptModule>(); sm && !file.empty()) openCode((std::filesystem::path(sm->projectFolder()) / file).string());
                }
            }
            // A group of models: save it as one prefab (a scene of its own, to place again or put in other prefabs).
            if (!item && n.folder && models)
                if (const std::string prefix = "/" + nodes[0].label + "/" + kindGroup(Kind::Model) + "/"; path.rfind(prefix, 0) == 0) {
                    const std::string group = path.substr(prefix.size());
                    bool isGroup = false;
                    for (const Item* other : rowsItems)
                        if (other->kind == Kind::Model && (models->group(other->id) == group || models->group(other->id).rfind(group + "/", 0) == 0)) isGroup = true;
                    if (isGroup && ui::menuItem(tb::Packages, "Save Group as Prefab", nullptr, false,
                                                "Makes one prefab of everything in this group (its first model is the base, the rest its parts, a prefab copy "
                                                "inside it stays a prefab: scenes in scenes). Place copies from Assets > Prefabs.")) {
                        std::string msg;
                        makePrefabFromGroup(group, &msg);
                        m_status = msg;
                        m_statusUntil = float(gui::time()) + 8.0f;
                    }
                }
            // Save as prefab (lessons gap G44): a model or a script's physics body becomes a prefab file the Inspector edits.
            if (item && (item->kind == Kind::Model || item->kind == Kind::Body || item->kind == Kind::Soft)) {
                auto* scripts = m_app->getModule<ScriptModule>();
                const bool already = item->kind == Kind::Model && scripts && scripts->prefabOf(item->id);
                if (!already && ui::menuItem(tb::Packages, "Save as Prefab", nullptr, false,
                                             "Saves it as a prefab file in prefabs/ (shape, collider, rigid body, layers), so copies can be placed and "
                                             "changed in the Inspector without code.")) {
                    std::string msg;
                    if (item->kind == Kind::Model) makePrefabFrom(item->id, &msg);
                    else prefabFromBody(item->id, &msg);
                    m_status = msg;
                    m_statusUntil = float(gui::time()) + 8.0f; // shown in the status bar (and kept in the notes)
                }
            }
            // G899: what a script made becomes the scene's own (copies you can delete, move and swap; the script's are baked away).
            if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && models) {
                std::vector<Item> moving;
                // A breakable's row too (G906, f6489df32 check: it had no Move into Scene; moveIntoScene writes it to scenes/parts/).
                if (item && (item->kind == Kind::Model || item->kind == Kind::Body || (item->kind == Kind::Soft && breakableObject(item->id) != 0) ||
                             (item->kind == Kind::Light && !scripts->lightBakeKey(int(item->id)).empty())) &&
                    !(item->kind == Kind::Model && scripts->isEditorKey(scripts->placedKey(item->id)))) {
                    const std::vector<Item> picked = pickedAll();
                    const bool inPick = std::any_of(picked.begin(), picked.end(), [&](const Item& p) { return p.kind == item->kind && p.id == item->id; });
                    moving = inPick ? picked : std::vector<Item>{ *item };
                } else if (!item && n.folder) {
                    if (const std::string prefix = "/" + nodes[0].label + "/" + kindGroup(Kind::Model) + "/"; path.rfind(prefix, 0) == 0) {
                        const std::string group = path.substr(prefix.size());
                        for (const Item* other : rowsItems)
                            if (other->kind == Kind::Model && !scripts->isEditorKey(scripts->placedKey(other->id)) &&
                                (models->group(other->id) == group || models->group(other->id).rfind(group + "/", 0) == 0))
                                moving.push_back(*other);
                    }
                }
                if (!moving.empty() &&
                    ui::menuItem(tb::FileImport, moving.size() > 1 ? "Move into Scene" : "Move into Scene (this one)", nullptr, false,
                                 "Makes what a script placed the scene's own: a copy of each model, static box, light and breakable that you can delete, move, "
                                 "swap for another asset and save like anything placed here. The script's own are kept unseen (no collider), "
                                 "so the script still works. What the script moves or animates stays with it. One undo step; Save keeps it.")) {
                    std::string msg;
                    moveIntoScene(moving, &msg);
                    m_status = msg;
                    m_statusUntil = float(gui::time()) + 12.0f;
                }
            }
            if (item && item->kind == Kind::Model)
                if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->placedKey(item->id).empty())
                    if (ui::menuItem(tb::Key, "Copy Script Key", nullptr, false, "Copy its key (script#n), the name editor_placed.json saves it under."))
                        gui::setClipboardText(scripts->placedKey(item->id).c_str());
            if (item && item->kind == Kind::Model && models) {
                gui::separator();
                const std::string& now = models->group(item->id);
                if (ui::beginMenu(tb::FolderPlus, "Put in group", "File it in a group of your own (or a new one): groups fold in the tree, can have an icon and a script.")) {
                    // The groups this game has, then a new one.
                    std::vector<std::string> known;
                    for (const Item* other : rowsItems)
                        if (other->kind == Kind::Model)
                            if (const std::string& g = models->group(other->id); !g.empty() && std::find(known.begin(), known.end(), g) == known.end()) known.push_back(g);
                    std::sort(known.begin(), known.end());
                    for (const std::string& g : known)
                        if (ui::menuItem(tb::Folder, g.c_str(), nullptr, g == now, "File it under this group (every picked model, when it is one of them).")) groupPicked(*item, g);
                    if (!known.empty()) gui::separator();
                    gui::setNextItemWidth(fs * 12.0f);
                    if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
                    const bool enter = gui::inputTextWithHint("##newgroup", "New group (Enter)", m_newGroup, sizeof m_newGroup, gui::InputTextFlags::EnterReturnsTrue);
                    ui::explain("New group", "Type a name and press Enter. Slashes nest groups: Town/Shop 3. Kept by Save for models a script placed "
                                             "(editor_placed.json); for the game's own models until the game stops (set it in code: models.group).");
                    if (enter && m_newGroup[0]) {
                        groupPicked(*item, m_newGroup); // with the rest of the pick
                        m_newGroup[0] = 0;
                        gui::closeCurrentPopup();
                    }
                    gui::endMenu();
                }
                if (!now.empty() && ui::menuItem(tb::X, "Take out of group", nullptr, false, "Back to the kind's list (or its file's fold)."))
                    groupPicked(*item, "");
            }
            // A script's lamp joins a group too, so a lamp model and its lights move, hide, lock and delete as one (19 Dec).
            if (item && item->kind == Kind::Light)
                if (auto* sm = m_app->getModule<ScriptModule>(); sm && !sm->lightKey(int(item->id)).empty()) {
                    gui::separator();
                    const std::string now = sm->lightGroup(int(item->id));
                    if (ui::beginMenu(tb::FolderPlus, "Put in group", "File this lamp in a group with models: the group moves, hides, locks and deletes it with them.")) {
                        for (const std::string& g : realGroups)
                            if (ui::menuItem(tb::Folder, g.c_str(), nullptr, g == now, "File it under this group.")) setLightGroup(item->id, g);
                        if (!realGroups.empty()) gui::separator();
                        gui::setNextItemWidth(fs * 12.0f);
                        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
                        const bool enter = gui::inputTextWithHint("##newlightgroup", "New group (Enter)", m_newGroup, sizeof m_newGroup, gui::InputTextFlags::EnterReturnsTrue);
                        ui::explain("New group", "Type a name and press Enter. Slashes nest groups: Town/Lamp 3. Kept by Save (editor_placed.json).");
                        if (enter && m_newGroup[0]) {
                            setLightGroup(item->id, m_newGroup);
                            m_newGroup[0] = 0;
                            gui::closeCurrentPopup();
                        }
                        gui::endMenu();
                    }
                    if (!now.empty() && ui::menuItem(tb::X, "Take out of group", nullptr, false, "Back to the Lights list."))
                        setLightGroup(item->id, "");
                }
            if (item) {
                const std::string why = whyNotFramed(*item);
                gui::beginDisabled(!why.empty());
                if (ui::menuItem(tb::Target, "Frame in View", "F", false,
                                 why.empty() ? "Pick it and fly the free camera to it so it fills the scene view." : ("Greyed: " + why).c_str())) {
                    m_selected = *item;
                    m_hasSelection = true;
                    m_tab = Tab::Scene;
                    frameSelection();
                }
                gui::endDisabled();
                // Its eye and lock, as the scene view's menu has them (tester 19 Dec: the two menus differed).
                if (kindHasEye(item->kind) || item->kind == Kind::Model || !editKey(*item).empty()) {
                    const bool hidden = itemHidden(*item);
                    if (ui::menuItem(hidden ? tb::Eye : tb::EyeOff, hidden ? "Show" : "Hide", "", false,
                                     "Not drawn and not picked (only the picture: its physics stays, nothing wakes or falls). Save keeps it. "
                                     "Ctrl+Z takes it back. The eye on its row does the same.") &&
                        !setItemHidden(*item, !hidden)) {
                        m_status = m_builderNote;
                        m_statusUntil = float(gui::time()) + 5.0f;
                    }
                }
                if (kindHasLock(item->kind) || item->kind == Kind::Model || !editKey(*item).empty()) {
                    const bool locked = itemLocked(*item);
                    if (ui::menuItem(locked ? tb::LockOpen : tb::Lock, locked ? "Unlock" : "Lock", "", false,
                                     "Locked: clicks in the scene view go through it to what is behind or inside it, and it can't be moved by "
                                     "accident. The padlock on its row does the same."))
                        setItemLocked(*item, !locked);
                }
                // Isolate (G923, tester row 30: a house's menu here had no Isolate): picks it and draws only it.
                if ((item->kind == Kind::Model || item->kind == Kind::Body || item->kind == Kind::Soft) &&
                    ui::menuItem(tb::Focus2, m_isolated ? "Show Everything" : "Isolate", "H", m_isolated,
                                 "Only this is drawn and can be clicked in the scene view (the editor's view only: physics, Play and Save see "
                                 "everything). Again, or H over the view: everything.")) {
                    if (m_isolated) setIsolated(false);
                    else {
                        m_selected = *item;
                        m_hasSelection = true;
                        m_alsoPicked.clear();
                        setIsolated(true);
                    }
                }
                // See inside, as the view's menu has it (G923, tester row 47: the plans were found by nothing in a house's menu).
                glm::vec3 seeLo, seeHi;
                if ((item->kind == Kind::Model || item->kind == Kind::Soft) && selectionBounds(*item, seeLo, seeHi)) {
                    if (ui::menuItem(tb::LayersSubtract, "See inside (cut away)", "", false,
                                     "Picks it; breakables over 1.5 m above its floor are not drawn, so you look into its rooms and click what is "
                                     "inside. Only the editor's view. The toolbar's Cut away button turns it off.")) {
                        m_selected = *item;
                        m_hasSelection = true;
                        m_cutAway = true;
                        m_cutHeight = seeLo.y + 1.5f;
                    }
                    if (ui::menuItem(tb::LayoutDashboard, "See inside on the plans", "Ctrl+Shift+4", m_prefs.blueprint,
                                     "Plans / colliders: the view and three flat plans (top, front, side) with every outline and physics box, also "
                                     "what is inside a house. Picks it; click a plan to pick, drag to move.")) {
                        m_selected = *item;
                        m_hasSelection = true;
                        m_tab = Tab::Scene;
                        m_prefs.blueprint = !m_prefs.blueprint;
                        editor::savePrefs(m_prefs);
                    }
                }
            }
            if (item && item->kind == Kind::Model) {
                gui::separator();
                if (ui::menuItem(tb::Cut, "Cut", "Ctrl+X", false, "Copy it, then remove it (Ctrl+Z puts it back).")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.cut");
                }
                if (ui::menuItem(tb::Clipboard, "Copy", "Ctrl+C", false, "Copy it, to paste here or in another game.")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.copy");
                }
                if (ui::menuItem(tb::ClipboardCheck, "Paste", "Ctrl+V", false, "Place the copied models.")) runCommand("edit.paste");
                if (ui::menuItem(tb::Copy, "Duplicate", "Ctrl+D", false, "A copy beside it, kept by Save.")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.duplicate"); // as the key does: what it did shows in the status bar
                }
                if (ui::menuItem(tb::ArrowDown, "Drop to Surface", "End", false, "Straight down onto what is under it.")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.dropToSurface"); // as the key does: what it did shows in the status bar
                }
                if (ui::menuItem(tb::Trash, "Delete", "Del", false,
                                 "Removes it: placed in the editor or by a script (it stays away; Save keeps it deleted); the game's C++ model is hidden for this run.")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.delete"); // as the key does: what it did shows in the status bar
                }
            }
            // Every other row deletes too (19 Dec): a script's box, breakable or lamp for good, what the game's code makes for this run.
            if (item && item->kind != Kind::Model && (item->kind == Kind::Light || kindHasEye(item->kind))) {
                gui::separator();
                if (ui::menuItem(tb::Trash, "Delete", "Del", false,
                                 "Removes it: a script's static box, breakable or lamp for good (Save keeps it deleted); a moving body, a mesh, an "
                                 "effect or a sound the game's code makes, for this run. Ctrl+Z brings it back.")) {
                    m_selected = *item;
                    m_hasSelection = true;
                    runCommand("edit.delete");
                }
            }
            // A group: everything in it goes, each as Delete does (19 Dec: "if I delete the group, do I delete all the elements in it").
            if (const std::string gp = !item && n.folder ? modelGroupOf(path) : std::string(); !gp.empty()) {
                gui::separator();
                if (ui::menuItem(tb::Trash, "Delete Group", "Del", false, "Deletes the group and everything in it, its models and lamps, each as Delete does. One undo step.")) {
                    m_hasSelection = false;
                    m_inspectGroup = gp;
                    runCommand("edit.delete");
                }
            }
            gui::endPopup();
        }
        gui::popId();
        // Children, with Godot's guide lines from under this node's arrow to
        // each child. Each dash stops the same small gap before the child's
        // arrow, or before its icon where the icon really starts (a narrow
        // bulb as much as a wide cube), so none touches or misses its icon.
        // The top level has none (as in VS Code): the root has no arrow, and
        // a line under its icon ran through its children's arrows (Kees,
        // 158-4: "icons are still unaligned with the dash").
        if (open && !kids.empty()) {
            const float lineX = std::round(x + fs * kArrowW * 0.5f);
            const float gap = std::max(2.0f, std::round(fs * 0.15f));
            const float topY = std::round(start.y + rowH);
            float lastMid = topY;
            for (int c : kids) {
                const float childMid = draw(c, level + 1);
                if (i == 0) continue;
                const editor::TreeNode& cn = nodes[size_t(c)];
                const float childX = start.x + float(std::max(0, cn.depth - 1)) * indent;
                const float arrowLeft = childX + (fs * kArrowW - fs * 0.8f) * 0.5f;
                const float endX = std::round((cn.children.empty() ? iconLeft[size_t(c)] : arrowLeft) - gap);
                if (endX > lineX + 1.0f) ui::line(dl, glm::vec2(lineX, childMid), glm::vec2(endX, childMid), lineCol);
                lastMid = childMid;
            }
            if (i != 0) ui::line(dl, glm::vec2(lineX, topY), glm::vec2(lineX, lastMid), lineCol);
        }
        return midY;
    };
    if (!nodes.empty()) draw(0, 0);
    if (hiddenRows > 0) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("%d more not listed (each group and folder shows its first %d). Type part of a name in Filter nodes to find one, or click it in the scene.",
                            hiddenRows, kMaxGroupRows);
        gui::popTextWrapPos();
    }
    // Right-click on the tree's empty space: Add, as on a row.
    if (gui::beginPopupContextWindow("treeBlank", gui::PopupFlags::MouseButtonRight | gui::PopupFlags::NoOpenOverItems)) {
        gui::textDisabled("Add to the scene");
        gui::separator();
        addMenuItems();
        gui::endPopup();
    }
    gui::endChild();
}

bool EditorModule::openByKind(const std::string& path, std::string* error) {
    // A level opens in the Level panel, where it is drawn and changed (G549, Kees 10 Dec: "how do I open a scene?"); its
    // text is still one right-click away (Open in Code Editor).
    if (const std::string name = std::filesystem::path(path).filename().string(); name.size() > 11 && name.ends_with(".level.json")) {
        openLevel(name.substr(0, name.size() - 11));
        return true;
    }
    // One of the game's scenes opens as the scene (double-click in Project, the levels list), not as text.
    if (const std::string scene = projectSceneOf(path); !scene.empty()) {
        openSceneIn(scene, false);
        return true;
    }
    const std::string ext = lowerCase(std::filesystem::path(path).extension().string());
    static const char* const kMedia[] = { ".png", ".jpg", ".jpeg", ".ktx2", ".hdr", ".exr", ".tga", ".bmp", ".wav", ".ogg", ".opus", ".mp3", ".flac",
                                          ".glb", ".gltf", ".fbx", ".obj", ".vrm" };
    if (ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac") { // a sound plays; the browser shows it too
        std::string why;
        previewSound(path, &why);
        if (error) *error = why;
    }
    for (const char* e : kMedia)
        if (ext == e) {
            const std::string stem = std::filesystem::path(path).stem().string();
            std::snprintf(m_assetFilter, sizeof m_assetFilter, "%s", stem.c_str());
            m_assetReveal = path; // picked, scrolled to and outlined once the browser draws it (E2, Kees's b68 review)
            openView(Workspace::Assets);
            return true;
        }
    if (ext == ".csv" || ext == ".tsv") return openTable(path, error);
    if (ext == ".webm" || ext == ".mp4" || ext == ".mkv" || ext == ".mov" || ext == ".avi" || ext == ".ogv" || ext == ".m4v") {
        previewVideo(path, error); // the player opens either way: it says why another kind of video can't play (and points at Encode to AV1)
        return true;
    }
    if (editor::mayHoldGraphs(path)) return openGraph(path, error);
    return openCode(path, error);
}

void EditorModule::filesView() {
    auto* scripts = m_app->getModule<ScriptModule>();
    std::string root = scripts ? scripts->projectFolder() : std::string();
    // Opened from the Projects page or ./khy open: the project's own folder, scripts or not (task 227).
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) root = project;
    if (root.empty()) {
        ui::emptyState(tb::Folder, "No game folder", "This game runs no scripts module, so it has no folder of its own to list. "
                                                         "Open a game with scripts (File > Projects) to see its files here.");
        return;
    }
    // A relative folder ("games/x") is the engine's, not the folder the program was started in
    // (an install started from its menu entry listed nothing: Kees, 2026-11-24).
    {
        std::error_code ec;
        std::filesystem::path p(root);
        if (p.is_relative() && !std::filesystem::is_directory(p, ec)) p = std::filesystem::path(runtimeBasePath()) / p;
        root = std::filesystem::weakly_canonical(std::filesystem::absolute(p, ec), ec).string();
        if (ec || !std::filesystem::is_directory(root, ec)) {
            ui::emptyState(tb::FolderX, "The game's folder is missing", (root + " is not there (moved or deleted?). Open the project again from File > Projects.").c_str());
            return;
        }
    }
    gui::textDisabled("%s", std::filesystem::path(root).filename().string().c_str());
    ui::explain("The game's folder", root.c_str());
    gui::sameLine(ui::contentRight() - gui::frameHeight());
    if (ui::iconButton(tb::Refresh, "refresh", "Read the folders again (after adding or removing files outside the editor).")) {
        ++m_projectFilesSerial; // the 2D tab reads its pictures again too
        // Said in the status bar, so the click is seen to work even when nothing changed (U3 sweep b47).
        m_status = "Read the game's folders again";
        m_statusUntil = float(gui::time()) + 4.0f;
    }
    // G68: New script, a button a beginner sees: a name, then scripts/<name>.lua with a first hook in it, opened in the Code view.
    if (ui::button(tb::FilePlus, "New script", "Make a new Lua script in the game's scripts/ folder and open it in the Code view. "
                                               "Every script in scripts/ runs when the game starts.")) {
        m_newScript[0] = 0;
        m_newScriptProblem.clear();
        gui::openPopup("newScript");
    }
    gui::sameLine();
    gui::checkbox("Show .meta##showMeta", &m_showMetaFiles);
    ui::tip("Lists the .meta files too: the editor's own notes next to each file (its ID, how it is imported). They are hidden "
            "because you never need to open them; they move and get renamed with their file.");
    // List or tiles (Kees 2026-11-25: "make the icons bigger and/or show them as thumbnails"), like Unity's Project window.
    {
        bool tree = !m_fileTilesView;
        if (ui::toggle(tb::ListTree, "##filesTree", &tree, "List", "The folders as a tree: click a folder to open it.")) m_fileTilesView = !tree;
        gui::sameLine();
        bool tiles = m_fileTilesView;
        if (ui::toggle(tb::LayoutGrid, "##filesTiles", &tiles, "Tiles", "One folder at a time as tiles: pictures and models show as "
                                                                       "themselves. Double-click a folder to go in.")) {
            m_fileTilesView = tiles;
            // The tiles start where the tree was: the picked folder, or the picked file's folder.
            std::error_code ec;
            if (tiles && !m_fileSelected.empty())
                m_fileFolder = std::filesystem::is_directory(m_fileSelected, ec) ? m_fileSelected : std::filesystem::path(m_fileSelected).parent_path().string();
        }
        if (m_fileTilesView) {
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 7.0f);
            gui::sliderFloat("##tileSize", &m_fileTileFonts, 3.0f, 12.0f, "Size %.0f");
            ui::explain("Tile size", "How big each tile's picture is (in text lines, 3 to 12). Bigger shows more of a picture; smaller fits more files.");
        }
    }
    if (!m_filePopup.empty()) { // asked for by a right-click menu: opened here, where its window is
        gui::openPopup(m_filePopup.c_str());
        m_filePopup.clear();
    }
    if (gui::beginPopup("newFolder")) {
        gui::text("Folder name");
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        gui::setNextItemWidth(gui::fontSize() * 14.0f);
        const bool enter = gui::inputTextWithHint("##newFolderName", "levels", m_newFolder, sizeof m_newFolder, gui::InputTextFlags::EnterReturnsTrue);
        ui::tip("Letters, digits, _ and -. Spaces become _.");
        const std::string slug = projects::folderNameOf(m_newFolder);
        const std::filesystem::path made = std::filesystem::path(m_newFolderIn.empty() ? root : m_newFolderIn) / slug;
        if (!m_newScriptProblem.empty()) ui::message(ui::Colour::Bad, m_newScriptProblem.c_str());
        gui::beginDisabled(slug.empty());
        if ((ui::button(tb::Check, "Make", "Make the folder.") || enter) && !slug.empty()) {
            std::error_code ec;
            if (std::filesystem::exists(made, ec)) m_newScriptProblem = slug + " is already there. Pick another name.";
            else if (!khy::isolation::makeFolders(made, ec)) m_newScriptProblem = "Couldn't make " + made.string() + ": " + ec.message();
            else {
                ++m_projectFilesSerial;
                m_openFileFolders.insert(made.parent_path().string());
                m_fileSelected = made.string();
                log::get(name())->info("new folder: {}", made.string());
                gui::closeCurrentPopup();
            }
        }
        gui::endDisabled();
        gui::endPopup();
    }
    if (gui::beginPopup("newScript")) {
        gui::text("Script name");
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        gui::setNextItemWidth(gui::fontSize() * 14.0f);
        const bool enter = gui::inputTextWithHint("##newScriptName", "enemies", m_newScript, sizeof m_newScript, gui::InputTextFlags::EnterReturnsTrue);
        ui::tip("Letters, digits and _ ; .lua is added. Spaces become _.");
        const std::string slug = projects::folderNameOf(m_newScript);
        const std::filesystem::path file = std::filesystem::path(root) / "scripts" / (slug + ".lua");
        if (!slug.empty()) gui::textDisabled("scripts/%s.lua", slug.c_str());
        if (!m_newScriptProblem.empty()) ui::message(ui::Colour::Bad, m_newScriptProblem.c_str());
        gui::beginDisabled(slug.empty());
        if ((ui::button(tb::Check, "Make", "Make the file and open it.") || enter) && !slug.empty()) {
            std::error_code ec;
            if (std::filesystem::exists(file, ec)) m_newScriptProblem = "scripts/" + slug + ".lua is already there. Pick another name.";
            else {
                khy::isolation::makeFolders(file.parent_path(), ec);
                khy::isolation::ofstream(file) << "-- " << slug << ".lua: runs when the game starts, like every script in scripts/, and again\n"
                                       "-- each time you save it. Help > Manual (Shift+F1), \"Scripting\", has every Lua function.\n\n"
                                       "print(\"" << slug << ".lua is running\")\n\n"
                                       "-- Something every frame while the game runs (dt: the seconds since the last frame):\n"
                                       "-- hook.Add(\"Tick\", \"" << slug << ".tick\", function(dt)\n"
                                       "-- end)\n";
                ++m_projectFilesSerial;
                std::string why;
                if (!std::filesystem::exists(file, ec)) m_newScriptProblem = "Couldn't write " + file.string() + ".";
                else {
                    openCode(file.string(), &why);
                    log::get(name())->info("new script: {}", file.string());
                    gui::closeCurrentPopup();
                }
            }
        }
        gui::endDisabled();
        gui::endPopup();
    }
    if (gui::beginPopup("renameFile")) { // F2 or right-click > Rename: the name typed in place of the old one
        const std::string old = std::filesystem::path(m_fileRename).filename().string();
        static int focusFrames = 0; // the box asks for the keys a few frames: the menu that opened it lets go a frame later
        if (gui::isWindowAppearing()) {
            std::snprintf(m_fileNewName, sizeof m_fileNewName, "%s", old.c_str());
            focusFrames = 3;
        }
        if (focusFrames > 0) {
            --focusFrames;
            gui::setKeyboardFocusHere();
        }
        gui::text("New name for %s", old.c_str());
        gui::setNextItemWidth(gui::fontSize() * 16.0f);
        const bool enter = gui::inputText("##fileNewName", m_fileNewName, sizeof m_fileNewName, gui::InputTextFlags::EnterReturnsTrue | gui::InputTextFlags::AutoSelectAll);
        ui::tip("Enter keeps it, Esc leaves the old name. A file's .meta note moves along.");
        if (ui::button(tb::Check, "Rename", "Give it this name. Ctrl+Z puts the old one back.") || enter) {
            if (old != m_fileNewName) renameFile(m_fileRename, m_fileNewName);
            gui::closeCurrentPopup();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Keep the old name.") || gui::isKeyPressed(khy::Key::Escape)) gui::closeCurrentPopup();
        gui::endPopup();
    }
    if (gui::beginPopup("deleteFile")) { // G100: asked first; the file goes to the game's bin, and Ctrl+Z brings it back
        std::error_code ec;
        const std::string rel = std::filesystem::relative(m_fileDelete, root, ec).generic_string();
        const bool folderGoes = std::filesystem::is_directory(m_fileDelete, ec);
        ui::heading(tb::Trash, folderGoes ? "Delete this folder and everything in it?" : "Delete this file?");
        gui::pushTextWrapPos(gui::fontSize() * 24.0f);
        gui::textWrapped("%s", rel.c_str());
        gui::textDisabled("It moves to the game's bin (.khy/trash), out of the game. Ctrl+Z (Edit > Undo) puts it back.");
        if (std::filesystem::path(m_fileDelete).extension() == ".lua")
            gui::textDisabled("A script stops running when the game starts again.");
        gui::popTextWrapPos();
        if (ui::button(tb::Trash, "Delete", folderGoes ? "Move the folder to the game's bin. Ctrl+Z puts it back." : "Move the file to the game's bin. Ctrl+Z puts it back.")) {
            deleteFileToTrash(m_fileDelete);
            gui::closeCurrentPopup();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Keep the file.") || gui::isKeyPressed(khy::Key::Escape)) gui::closeCurrentPopup();
        gui::endPopup();
    }
    // Files the editor itself wrote (an import, a dropped file, + Add, Save as prefab) show without Refresh.
    static uint32_t filesSeen = 0;
    if (filesSeen != m_projectFilesSerial) {
        filesSeen = m_projectFilesSerial;
        fileList().forget();
    }
    // Files added or removed outside the editor show by themselves: each shown folder's time, looked at once a second.
    static double foldersLooked = 0.0;
    if (gui::time() - foldersLooked > 1.0) {
        foldersLooked = gui::time();
        fileList().look();
    }
    gui::separator();
    gui::beginChild("files");
    // F2 on a picked file or folder renames it (as right-click > Rename); a double-click opens it.
    m_filesFocused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    if ((m_filesFocused || m_fileInspectorFocused) && !m_fileSelected.empty() && std::exchange(m_f2Rename, false)) {
        m_fileRename = m_fileSelected;
        m_filePopup = "renameFile";
    }
    // Del on a picked file asks to delete it (G100), as the right-click menu's Delete... does.
    if (std::error_code delEc; (m_filesFocused || m_fileInspectorFocused) && !gui::wantTextInput() && !m_fileSelected.empty() && std::filesystem::is_regular_file(m_fileSelected, delEc) &&
                               gui::isKeyPressed(khy::Key::Delete)) {
        m_fileDelete = m_fileSelected;
        m_filePopup = "deleteFile";
    }
    if (gui::beginPopupContextWindow("filesBlank", gui::PopupFlags::MouseButtonRight | gui::PopupFlags::NoOpenOverItems)) {
        folderMenuItems(root, false); // the empty space below the files: the game's folder, nothing picked
        gui::endPopup();
    }
    // The rows are drawn like the Scene tree's (Kees 2026-11-25: the arrows did not line up and the text and icons looked
    // smaller than the scene tree's): one height, the same slots for arrow, icon and name, the same font, one indent per
    // level. .meta files (the editor's own notes next to a file) are left out unless asked for.
    const float fs = gui::fontSize();
    const float rowH = std::round(fs * 1.5f), indentW = fs * 1.0f;
    constexpr float kArrowW = 1.0f, kIconL = 1.1f, kIconW = 1.3f, kTextL = 2.6f;
    if (!m_fileFoldersStarted) { // the game's scripts folder starts open: a beginner's first look shows main.lua (lesson 1)
        m_fileFoldersStarted = true;
        m_openFileFolders.insert((std::filesystem::path(root) / "scripts").string());
    }
    // The folder's rows as listed (kept until the folder changes; forget() and look() run only above, before the
    // tree), copied only when .meta files must be left out: no copy of every row every frame (pf6d).
    auto isMeta = [](const FileRow& f) { return !f.folder && f.name.size() > 5 && f.name.compare(f.name.size() - 5, 5, ".meta") == 0; };
    auto shownRows = [&](const std::string& dir, std::vector<FileRow>& kept) -> const std::vector<FileRow>& {
        const std::vector<FileRow>& all = listFolder(dir);
        if (m_showMetaFiles || std::none_of(all.begin(), all.end(), isMeta)) return all;
        kept.clear();
        for (const FileRow& f : all)
            if (!isMeta(f)) kept.push_back(f);
        return kept;
    };
    std::vector<FileRow> scratchRows; // for the reads below that use the rows at once
    auto rowsOf = [&](const std::string& dir) -> const std::vector<FileRow>& { return shownRows(dir, scratchRows); };
    // `more`: per level out from this one, whether that folder has rows after the one this sits under (its line runs on).
    std::function<void(const std::string&, int, std::vector<bool>)> folder = [&](const std::string& dir, int depth, std::vector<bool> more) {
        if (depth > 8) return;
        std::vector<FileRow> keptRows;
        const std::vector<FileRow>& rows = shownRows(dir, keptRows);        // Folders come first (listFolder sorts them so); the files after them go through a list clipper, so a
        // folder of thousands of files draws only the rows in view (task 113).
        size_t firstFile = 0;
        while (firstFile < rows.size() && rows[firstFile].folder) ++firstFile;
        // Up and Down move the selection through this folder's files, and the list follows it (task 113b).
        int selectedAt = -1;
        for (size_t i = firstFile; i < rows.size(); ++i)
            if (rows[i].path == m_fileSelected) selectedAt = int(i - firstFile);
        if (selectedAt >= 0 && gui::isWindowFocused() && !gui::wantTextInput()) {
            const int dirHere = gui::isKeyPressed(khy::Key::Down) ? 1 : gui::isKeyPressed(khy::Key::Up) ? -1 : 0;
            if (dirHere != 0) {
                const int to = khy::stepListIndex(int(rows.size() - firstFile), selectedAt, dirHere);
                if (to != selectedAt) {
                    m_fileSelected = rows[firstFile + size_t(to)].path;
                    m_fileScrollDir = dirHere;
                }
            }
        }
        auto row = [&](const FileRow& f, bool last) {
            gui::pushId(f.path.c_str());
            char tip[512];
            const bool graphs = !f.folder && editor::mayHoldGraphs(f.path);
            // The path from the game's folder: the rows are listed under it, so cutting the front off is enough (no
            // filesystem::relative for every row every frame, pf6d); anything else is worked out as before.
            std::string relPath;
            const char* shownPath = f.path.c_str();
            if (f.path.size() > root.size() + 1 && f.path.compare(0, root.size(), root) == 0 && (f.path[root.size()] == '/' || f.path[root.size()] == '\\'))
                shownPath = f.path.c_str() + root.size() + 1;
            else {
                std::error_code relEc;
                relPath = std::filesystem::relative(f.path, root, relEc).generic_string();
                if (!relEc && !relPath.empty()) shownPath = relPath.c_str();
            }
            // A scene or a level opens as itself on a double-click (openByKind), not as node graphs (shadow desktop 19 Dec).
            const std::string_view fileName = std::string_view(f.path).substr(std::min(f.path.size(), f.path.find_last_of("/\\") + 1));
            const bool sceneFile = !f.folder && (fileName.ends_with(".scene.json") || fileName.ends_with(".scene.yml") || fileName.ends_with(".scene.yaml"));
            const bool levelFile = !f.folder && fileName.ends_with(".level.json");
            if (f.folder)
                std::snprintf(tip, sizeof tip, "Folder %s: click it to show or hide the files inside it.", shownPath);
            else if (sceneFile || levelFile)
                std::snprintf(tip, sizeof tip,
                              sceneFile ? "%s, %s. A scene: click shows it in the Inspector; double-click opens it in the scene view; right-click to open "
                                          "it in a new tab, or as text."
                                        : "%s, %s. A level: click shows it in the Inspector; double-click opens it in the Level panel; right-click to open it "
                                          "as text.",
                              shownPath, sizeText(f.bytes).c_str());
            else
                std::snprintf(tip, sizeof tip,
                              graphs ? "%s, %s. Click shows it in the Inspector; double-click opens its node graphs in the Node Graph tab; right-click for more."
                                     : "%s, %s. Click shows it in the Inspector; double-click opens it (text in the Code tab; models, images and sounds in the "
                                       "Assets view); a model drags onto the scene view; right-click for more.",
                              shownPath, sizeText(f.bytes).c_str());
            const bool open = f.folder && m_openFileFolders.count(f.path) > 0;
            const glm::vec2 start = gui::cursorScreenPos();
            const float x = start.x + float(depth) * indentW;
            const float midY = std::round(start.y + rowH * 0.5f);
            const bool picked = m_fileSelected == f.path;
            // A click anywhere on the row picks it and, on a folder, opens or closes it (U3 sweep b47: a click on "assets" showed nothing).
            if (gui::selectable("##row", picked, gui::SelectableFlags::AllowDoubleClick, glm::vec2(0.0f, rowH))) {
                m_fileSelected = f.path;
                if (f.folder) {
                    if (open) m_openFileFolders.erase(f.path);
                    else m_openFileFolders.insert(f.path);
                } else {
                    inspectFile(f.path);
                }
            }
            const float rowBottom = gui::cursorScreenPos().y; // the next row starts here: the guide lines run to it
            ui::explain(f.name.c_str(), tip);
            if (uiprobe::active()) uiprobe::noteName(f.name.c_str());
            if (!f.folder) {
                fileHoverPreview(f.path);
                fileDragSource(f.path);
            }
            if (!f.folder && gui::isItemHovered() && gui::isMouseDoubleClicked(khy::MouseButton::Left)) openByKind(f.path);
            if (m_fileScrollDir != 0 && picked && !f.folder) { // drawn: bring it fully into view, then stop
                const glm::vec2 top = gui::windowPos();
                if (gui::itemRectMin().y < top.y || gui::itemRectMax().y > top.y + gui::windowHeight()) gui::setScrollHereY(m_fileScrollDir > 0 ? 1.0f : 0.0f);
                m_fileScrollDir = 0;
            }
            gui::DrawList dl = gui::windowDrawList();
            if (f.folder) {
                // As big as the icons and centred on the row, like the Scene tree's.
                treeArrow(dl, std::round(x + fs * kArrowW * 0.5f), midY, fs, open, ui::colour(ui::Colour::Mist, 0.85f));
            }
            const ui::Icon ic = fileIcon(f, open);
            gui::Font* iconFont = ui::fontFor(ic.set);
            const auto glyph = ui::utf8(ic);
            const float glyphW = gui::fontTextSize(iconFont, fs, glyph.s).x;
            dl.addText(iconFont, fs, glm::vec2(std::round(x + fs * kIconL + std::max(0.0f, (fs * kIconW - glyphW) * 0.5f)), midY - fs * 0.5f),
                       ui::iconColour(ui::colour(fileHue(f))), glyph.s);
            // Guide lines as the Scene tree's: from under the folder's arrow down to each row in it, a dash to the row's
            // arrow or icon; the lines of the folders further out run on past rows of folders inside them. The top
            // level has none (the Scene tree's root rows neither).
            if (depth > 0) { // the shared tree lines (ui::treeGuide): column d runs on while the ancestor one level in has rows after it
                gui::edges::TreeRow guide;
                guide.depth = depth;
                guide.last = last;
                for (int d = 0; d + 1 < depth; ++d) guide.through.push_back(more[size_t(d + 1)]);
                const float gap = std::max(2.0f, std::round(fs * 0.15f));
                const float arrowLeft = x + (fs * kArrowW - fs * 0.8f) * 0.5f;
                const float iconLeft = std::round(x + fs * kIconL + std::max(0.0f, (fs * kIconW - glyphW) * 0.5f));
                ui::treeGuide(dl, guide, start.x + fs * kArrowW * 0.5f, indentW, start.y, rowBottom, midY, (f.folder ? arrowLeft : iconLeft) - gap);
            }
            dl.addText(glm::vec2(x + fs * kTextL, midY - gui::textLineHeight() * 0.5f), gui::colorU32(gui::StyleColor::Text), f.name.c_str());
            if (gui::beginPopupContextItem("file")) {
                if (f.folder) folderMenuItems(f.path);
                else fileMenuItems(f.path);
                gui::endPopup();
            }
            if (open) {
                if (rowsOf(f.path).empty()) { // open but empty: say so, so the click shows something
                    gui::indent(float(depth + 1) * indentW + fs * kTextL);
                    gui::pushTextWrapPos(0.0f);
                    gui::textDisabled("Empty. Assets > Import (or a file dropped on the window) puts files here.");
                    gui::popTextWrapPos();
                    gui::unindent(float(depth + 1) * indentW + fs * kTextL);
                } else {
                    std::vector<bool> inner = more;
                    inner.push_back(!last);
                    folder(f.path, depth + 1, std::move(inner));
                }
            }
            gui::popId();
        };
        for (size_t i = 0; i < firstFile; ++i) row(rows[i], i + 1 == rows.size());
        gui::ListClipper clip;
        clip.begin(int(rows.size() - firstFile));
        while (clip.step())
            for (int i = clip.displayStart; i < clip.displayEnd; ++i) row(rows[firstFile + size_t(i)], firstFile + size_t(i) + 1 == rows.size());
    };
    // A moved selection not drawn (the clipper left its row out, it is off screen): scroll a row toward it until it is.
    if (m_fileScrollDir != 0) {
        gui::setScrollY(std::max(0.0f, gui::scrollY() + float(m_fileScrollDir) * gui::frameHeightWithSpacing()));
        if (++m_fileScrollTries > 4000) m_fileScrollDir = 0; // never loop on a row that is not in the list
    } else m_fileScrollTries = 0;
    if (m_fileTilesView) {
        std::error_code ec;
        if (m_fileFolder.empty() || !std::filesystem::is_directory(m_fileFolder, ec) ||
            std::filesystem::relative(m_fileFolder, root, ec).generic_string().rfind("..", 0) == 0)
            m_fileFolder = root;
        // Where the tiles are: the folder's path, each part a button back to it, and Up.
        const std::filesystem::path rel = std::filesystem::relative(m_fileFolder, root, ec);
        gui::beginDisabled(m_fileFolder == root);
        if (ui::iconButton(tb::ArrowUp, "folderUp", "Up", "Go to the folder this one is in.")) m_fileFolder = std::filesystem::path(m_fileFolder).parent_path().string();
        gui::endDisabled();
        gui::sameLine();
        std::filesystem::path at(root);
        if (gui::smallButton(std::filesystem::path(root).filename().string().c_str())) m_fileFolder = root;
        ui::tip("The game's own folder.");
        if (!ec && rel != ".")
            for (const auto& part : rel) {
                at /= part;
                gui::sameLine();
                gui::textDisabled("/");
                gui::sameLine();
                gui::pushId(at.string().c_str());
                if (gui::smallButton(part.string().c_str())) m_fileFolder = at.string();
                ui::tip("Go back to this folder.");
                gui::popId();
            }
        std::vector<std::pair<std::string, bool>> entries;
        for (const FileRow& f : rowsOf(m_fileFolder)) entries.emplace_back(f.path, f.folder);
        fileTiles(root, entries);
    } else {
        folder(root, 0, {});
        if (rowsOf(root).empty()) gui::textDisabled("This folder is empty.");
    }
    gui::endChild();
}

void EditorModule::searchView(const std::vector<Item>& items) {
    gui::setNextItemWidth(-1.0f);
    if (gui::isWindowAppearing()) {
        gui::setKeyboardFocusHere();
        m_searchFiles.clear(); // listed again, with the files made since
        if (const char* words = dev::env("KHY_EDITOR_SEARCH"); words && *words && !m_search[0]) std::snprintf(m_search, sizeof m_search, "%s", words);
    }
    gui::inputTextWithHint("##search", "Search everything", m_search, sizeof m_search);
    ui::explain("Search", "Type part of anything: a command, a setting or any panel's control, a scene node, a file, a Lua function, a "
                          "recipe or a manual page. Click a result to go there. The same search as the box at the top (Ctrl+P).");
    gui::separator();
    const std::string q = m_search;
    if (q.empty()) {
        gui::textDisabled("Type to search.");
        return;
    }
    gui::beginChild("results");
    const std::vector<SearchHit> hits = searchEverything(q, items, 12);
    std::function<void()> chosen;
    for (size_t k = 0; k < hits.size(); ++k) {
        const SearchHit& h = hits[k];
        if (k == 0 || hits[k - 1].group != h.group) gui::separatorText(h.group.c_str());
        gui::pushId(int(k));
        const Tint t(h.tint);
        gui::beginDisabled(!h.enabled);
        const float room = gui::contentRegionAvail().x; // the right-hand label only where it clears the name
        const bool right = !h.right.empty() && gui::calcTextSize(h.text.c_str()).x + gui::calcTextSize(h.right.c_str()).x + 3.0f * gui::fontSize() < room;
        if (ui::selectable(h.icon, h.text.c_str(), false, h.tip.c_str()) && h.enabled) chosen = h.run;
        if (right) {
            gui::sameLine(ui::contentRight() - gui::calcTextSize(h.right.c_str()).x);
            gui::textDisabled("%s", h.right.c_str());
        }
        gui::endDisabled();
        gui::popId();
    }
    if (hits.empty()) gui::textDisabled("Nothing matches.");
    gui::endChild();
    if (chosen) chosen();
}

void EditorModule::systemsView() {
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("The engine's systems. The eye shows or hides a system's own panel; the badge counts its problems.");
    gui::popTextWrapPos();
    gui::separator();
    // Problems per module, by the logger's name.
    std::map<std::string, std::pair<int, int>> perModule; // errors, warnings
    for (const log::Problem& p : log::problems()) (p.level == spdlog::level::warn ? perModule[p.module].second : perModule[p.module].first) += 1;
    gui::beginChild("systems");
    const auto& mods = m_app->modules();
    for (size_t i = 0; i < mods.size(); ++i) {
        Module* m = mods[i];
        gui::pushId(int(i));
        const Item item{ Kind::Module, uint32_t(i), m->name() };
        const bool picked = selectable(item);
        const Tint t(ui::Colour::Magenta);
        if (ui::selectable(tb::Puzzle, m->name(), picked, "Pick it, so the inspector shows it.")) {
            m_selected = item;
            m_hasSelection = true;
        }
        const auto found = perModule.find(m->name());
        const float side = gui::frameHeight();
        float right = ui::contentRight() - side;
        if (m != this) {
            gui::sameLine(right);
            bool shown = m->uiVisible();
            gui::pushStyleColor(gui::StyleColor::Button, ui::rgba(0, 0, 0, 0));
            const Tint eyeTint(shown ? ui::Colour::Mist : ui::Colour::Muted);
            if (ui::iconButton(shown ? tb::Eye : tb::EyeOff, "eye", shown ? "Hide this system's developer panel: its window closes; the system keeps running." : "Show this system's developer panel: its window opens with its settings and numbers."))
                m->setUiVisible(!shown);
            gui::popStyleColor();
        }
        if (found != perModule.end()) {
            char badge[32];
            std::snprintf(badge, sizeof badge, "%d %d", found->second.first, found->second.second);
            right -= gui::calcTextSize(badge).x + gui::fontSize() * 2.5f;
            gui::sameLine(right);
            const bool errs = found->second.first > 0;
            ui::icon(errs ? tb::CircleX : tb::AlertTriangle, ui::colour(errs ? ui::Colour::Bad : ui::Colour::Warn));
            gui::sameLine();
            gui::text("%d", errs ? found->second.first : found->second.second);
            ui::explain("Problems from this system", "Errors (or warnings when there are no errors) it logged. Show Problems and pick it as the module to read them.");
        }
        gui::popId();
    }
    gui::endChild();
}

// ---------------------------------------------------------------- the middle: tabs, toolbar, pages

// The darkest colour in the gaps between the panels, everywhere but on the game's picture (the dock space no longer
// paints it: it covered the game once the Scene view was a panel in the middle).
void EditorModule::paintGaps() {
    gui::DrawList bg = gui::backgroundDrawList();
    const glm::vec2 d = gui::displaySize();
    const uint32_t night = ui::colour(ui::Colour::Night);
    glm::vec4 g = m_sceneUi;
    // The UI view's frame (a monitor or a phone, scaled down) shows the game and its pages too. It has no m_sceneUi (no
    // scene picking there), so the night paint covered the frame: black, with only the element outlines on top (Kees 7 Dec,
    // tennis). Its game area, back in UI points.
    if (m_tab == Tab::Ui && m_sceneRect.w > 0.0f && m_sceneRect.h > 0.0f && gui::displaySize().x > 0.0f && gui::displaySize().y > 0.0f) {
        const glm::uvec2 frame = m_app->frameSize();
        const float sx = gui::displaySize().x / float(std::max(frame.x, 1u)), sy = gui::displaySize().y / float(std::max(frame.y, 1u));
        g = glm::vec4(m_sceneRect.x * sx, m_sceneRect.y * sy, m_sceneRect.w * sx, m_sceneRect.h * sy);
    }
    // The mouse over the game's picture is the scene's (picking, the gizmo, flying), not the Scene view panel's.
    if (m_tab != Tab::Ui && g.z > 0.0f && g.w > 0.0f) gui::dock::passMouseThrough(m_app->debugUi().dockSpaceId(), glm::vec2(g.x, g.y), glm::vec2(g.x + g.z, g.y + g.w));
    if (g.z <= 0.0f || g.w <= 0.0f) {
        bg.addRectFilled(glm::vec2(0.0f), d, night);
        return;
    }
    bg.addRectFilled(glm::vec2(0.0f), glm::vec2(d.x, g.y), night);                    // above
    bg.addRectFilled(glm::vec2(0.0f, g.y + g.w), d, night);                          // below
    bg.addRectFilled(glm::vec2(0.0f, g.y), glm::vec2(g.x, g.y + g.w), night);        // left
    bg.addRectFilled(glm::vec2(g.x + g.z, g.y), glm::vec2(d.x, g.y + g.w), night);   // right
}

// G284: Kees saw every panel go black with only the side bar left (4 Dec, twice), with no log and no repro since. Each frame
// this counts the panels that drew with some size (not the side bar or the Project panel under it, not the dock's hosts;
// the Scene view counts); after two seconds with none
// it logs which windows the editor knows and where the layout stands, once, and again when they come back.
void EditorModule::watchLostPanels() {
    const glm::vec2 d = gui::displaySize();
    if (d.x < 200.0f || d.y < 200.0f) { // a minimised or tiny window draws nothing on purpose
        m_lostPanelFrames = 0;
        return;
    }
    const float fs = gui::fontSize();
    const gui::Id side = gui::hash(kSideBar), project = gui::hash(kProject); // the left column, which stayed
    int drawn = 0;
    for (int i = 0, n = gui::dock::windowCount(); i < n; ++i)
        if (gui::dock::Window w; gui::dock::windowAt(i, w) &&
                                 editor::panelShown(w.active, w.hidden, w.dockHost, w.id == side || w.id == project,
                                                    !w.name || std::string_view(w.name).rfind("Debug##", 0) == 0, w.size.x, w.size.y, fs))
            ++drawn;
    constexpr int kLost = editor::kLostPanelFrames;
    if (drawn > 0) {
        if (m_lostPanelFrames >= kLost) log::get(name())->warn("editor: panels drawn again ({}) after {} frames with none (G284)", drawn, m_lostPanelFrames);
        m_lostPanelFrames = 0;
        return;
    }
    if (++m_lostPanelFrames != kLost) return;
    std::string list;
    for (int i = 0, n = gui::dock::windowCount(); i < n && i < 40; ++i)
        if (gui::dock::Window w; gui::dock::windowAt(i, w) && w.name)
            list += fmt::format("\n  {} active {} hidden {} host {} dock {:x} node {:x} at {:.0f},{:.0f} size {:.0f}x{:.0f}", w.name, w.active, w.hidden,
                                w.dockHost, w.dockId, w.dockNode, w.pos.x, w.pos.y, w.size.x, w.size.y);
    gui::dock::Node root, central;
    const unsigned dock = m_app->debugUi().dockSpaceId();
    const bool hasRoot = gui::dock::node(dock, root), hasCentral = gui::dock::centralNode(dock, central);
    log::get(name())->warn("editor: no panel but the side bar has drawn for {} frames (G284: every panel black). View > Reset Layout puts "
                           "them back. Window {:.0f}x{:.0f}, view {} tab {}, side bar {}, panel {}, inspector {}, dock {:x} root {} {:.0f}x{:.0f}, "
                           "middle {} {:.0f}x{:.0f}, scene {:.0f},{:.0f} {:.0f}x{:.0f}, windows:{}",
                           kLost, d.x, d.y, int(m_view), int(m_tab), m_prefs.showSideBar, m_prefs.showPanel, m_showInspector, dock, hasRoot,
                           root.size.x, root.size.y, hasCentral, central.size.x, central.size.y, m_sceneUi.x, m_sceneUi.y, m_sceneUi.z, m_sceneUi.w, list);
}

void EditorModule::centre() {
    const unsigned dock = m_app->debugUi().dockSpaceId();
    gui::dock::Node central;
    if (!gui::dock::centralNode(dock, central)) return;
    const float fs = gui::fontSize();
    glm::vec2 pos = central.pos, size = central.size;
    // The scene view is a panel like every other (Kees 2026-11-29: "the center one should also be in the same style as
    // all the other windows"): its own tab, in the middle at first, and any panel can be dropped beside it as a tab (the
    // Code editor, the Assistant) or it can be dragged elsewhere. The window holds no input of its own (its tab is the
    // dock's), so clicks reach the game and the scene's handles as before; the toolbar strip and the game fill it.
    if (m_tab == Tab::Scene) {
        // Into the middle the first time this run finds it loose (a layout from before it was a panel put it nowhere,
        // or a module's late-panel rule took it to the bottom).
        if (!m_sceneViewPlaced) {
            gui::dock::Window w;
            if (!gui::dock::window(gui::hash("###SceneView"), w) || w.dockId == 0) gui::setNextWindowDockId(central.id, gui::Cond::Always);
            m_sceneViewPlaced = true;
        }
        gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
        const std::string title = sceneViewTitle(); // "Scene view [town1] *": which scene is open, and unsaved changes
        const int sceneFlags = gui::WindowFlags::NoBackground | gui::WindowFlags::NoMouseInputs | gui::WindowFlags::NoScrollbar |
                               gui::WindowFlags::NoScrollWithMouse | gui::WindowFlags::NoCollapse;
        const bool shownNow = gui::begin(title.c_str(), nullptr, sceneFlags);
        gui::popStyleVar();
        if (shownNow) {
            sceneTabs(); // the open scenes as tabs over the toolbar (none while no scene file is open)
            pos = gui::cursorScreenPos();
            size = gui::contentRegionAvail();
        }
        if (!shownNow || size.x < fs * 8.0f || size.y < fs * 4.0f) { // another panel's tab is in front of it: no game picture, no toolbar
            gui::end();
            m_sceneUi = glm::vec4(0.0f);
            m_planArea = glm::vec4(0.0f);
            return;
        }
        // The panel stays open: the toolbar strip is a child of it, the one part of it that takes the mouse.
    }
    const bool inScenePanel = m_tab == Tab::Scene;
    if (size.x < fs * 8.0f || size.y < fs * 4.0f) return;
    // One strip along the top of the middle, holding what the view needs: the scene toolbar, the open files,
    // the view's tools, the UI toolbar; Welcome and Settings as a tab that closes back to the view.
    // The scene strip's scroll bar while it doesn't fit (m_barScrolls), under its buttons: the theme's, as every panel's.
    const bool barScrolls = m_tab == Tab::Scene && m_barScrolls;
    const float stripH = gui::frameHeight() + 6.0f + (barScrolls ? gui::style().scrollbarSize : 0.0f);
    if (!inScenePanel) {
        gui::setNextWindowPos(pos);
        gui::setNextWindowSize(glm::vec2(size.x, stripH));
    }
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.3f, 3.0f));
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    // The scene view is one framed screen (Kees 2026-11-27): the toolbar and the game inside one edge, rounded at the
    // top only (square at the bottom, so no corner cuts the game), and no line of its own between them.
    const bool framed = false; // the scene view's panel has its own tab and edge now
    const float frameRound = gui::style().windowRounding;
    // You are in the middle view when no panel is: its edge is the panels' orange one then.
    const bool inView = framed && !ui::panelFocused();
    const uint32_t frameLine = inView ? ui::colour(ui::Colour::Orange) : gui::colorU32(gui::StyleColor::Border);
    const float frameWidth = ui::panelEdgeWidth(inView), frameInset = ui::panelEdgeWidth(true); // the same room either way: the game doesn't resize
    if (framed) gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    // The strip wears the panels' own grey (Kees 19 Dec 16:09 NL: "instead of making it black, just give it the regular
    // panel color ... now it's black on black"). Inside the Scene view panel it is a child, which fills with ChildBg,
    // not WindowBg (a see-through ChildBg let the black gap colour under the panel show): both get the panel colour.
    // tools/ci/check_panel_style.py keeps it so.
    const uint32_t stripFill = framed ? 0u : gui::colorU32(gui::StyleColor::WindowBg);
    gui::pushStyleColor(gui::StyleColor::WindowBg, stripFill);
    gui::pushStyleColor(gui::StyleColor::ChildBg, stripFill);
    int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoDocking | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoMove |
                gui::WindowFlags::NoFocusOnAppearing | gui::WindowFlags::NoBringToFrontOnFocus;
    if (barScrolls) flags = (flags & ~gui::WindowFlags::NoScrollbar) | gui::WindowFlags::HorizontalScrollbar | gui::WindowFlags::NoScrollWithMouse;
    const bool stripShown = inScenePanel ? gui::beginChild("##EditorTabs", glm::vec2(size.x, stripH), gui::ChildFlags::AlwaysUseWindowPadding, flags & ~gui::WindowFlags::NoDocking)
                                         : gui::begin("##EditorTabs", nullptr, flags);
    if (stripShown) {
        if (framed) {
            gui::windowDrawList().addRectFilled(pos, pos + glm::vec2(size.x, stripH), ui::colour(ui::Colour::Night), frameRound, gui::DrawFlags::RoundTop);
            // The frame's part over the toolbar; the same outline under every window draws the rest round the game.
            const glm::vec2 lo = pos + glm::vec2(frameWidth * 0.5f), hi = pos + size - glm::vec2(frameWidth * 0.5f);
            gui::windowDrawList().addRect(lo, hi, frameLine, frameRound, frameWidth, gui::DrawFlags::RoundTop);
            gui::backgroundDrawList().addRect(lo, hi, frameLine, frameRound, frameWidth, gui::DrawFlags::RoundTop);
        }
        if (m_tab == Tab::Welcome || m_tab == Tab::Settings || m_tab == Tab::Projects || m_tab == Tab::Manual) {
            if (gui::beginTabBar("##pageTab")) {
                const bool welcome = m_tab == Tab::Welcome, projects = m_tab == Tab::Projects, manualTab = m_tab == Tab::Manual;
                bool keep = true;
                const char* name = welcome ? "Welcome" : projects ? "Projects" : manualTab ? "Manual" : "Settings";
                const std::string label =
                    std::string(ui::utf8(welcome ? tb::Home : projects ? tb::LayoutKanban : manualTab ? tb::Book : tb::Settings).s) + "  " + name;
                if (gui::beginTabItem(label.c_str(), &keep)) gui::endTabItem();
                ui::explain(name, "Close it (or click its icon at the bottom left again) to go back to the view.");
                if (!keep) openView(m_view);
                gui::endTabBar();
            }
        } else if (m_tab == Tab::Scene) {
            // The scene toolbar (Godot's): tools, camera, play.
            const uint64_t key = uint64_t(size.x) << 4 | uint64_t(m_freeCam) << 3 | uint64_t(m_gameInput) << 2 | uint64_t(m_app->isPaused()) << 1 | uint64_t(fs > 0.0f);
            if (key != m_barKey) { m_barKey = key; m_barLevel = 0; m_barScrolls = false; }
            // The wheel over a strip that scrolls moves it sideways (Shift+wheel too, as ImGui does): a notch, three letters.
            if (barScrolls && gui::isWindowHovered() && gui::mouseWheel() != 0.0f)
                gui::setScrollX(std::clamp(gui::scrollX() - gui::mouseWheel() * fs * 3.0f, 0.0f, gui::scrollMaxX()));
            sceneToolbar();
            gui::sameLine();
            gui::textDisabled("|");
            gui::sameLine();
            playControls();
            gui::sameLine();
            if (m_barLevel < 2) { // the pause button shows it too
                gui::textColored(colourVec(m_app->isPaused() ? ui::Colour::Warn : ui::Colour::Good), m_app->isPaused() ? "paused" : "running");
                gui::sameLine();
            }
            gui::textDisabled("|");
            gui::sameLine();
            bool shown = gameUiShown();
            if (ui::toggle(tb::Eye, "##sceneui", &shown, "Show game UI: the game's RmlUi pages (menus, HUD) over the game. Off: the game alone. The UI view edits them."))
                setGameUiShown(shown);
            // The last button ran past the edge: the next frame squeezes one step more, and past the last step the strip scrolls.
            if (!m_barScrolls && gui::itemRectMax().x > pos.x + size.x - fs * 0.3f) {
                if (m_barLevel < 5) ++m_barLevel;
                else m_barScrolls = true;
            }
        } else if (m_tab == Tab::Ui) {
            uiToolbar();
            gui::sameLine();
            gui::textDisabled("|");
            gui::sameLine();
            playControls();
        } else {
            viewStrip(); // Code: the open files; Graph and Procedural: their tools (EditorViews.cpp)
        }
    }
    if (inScenePanel) {
        gui::endChild();
        gui::popStyleColor(2);
        gui::popStyleVar(framed ? 3 : 2);
        gui::end(); // the Scene view panel
    } else {
        gui::end();
        gui::popStyleColor(2);
        gui::popStyleVar(framed ? 3 : 2);
    }
    // The game draws in the space left under the strip: its own view, at
    // that size, instead of under the panels (Settings: "Game in its own view").
    m_sceneUi = m_tab == Tab::Scene ? glm::vec4(pos.x + frameInset, pos.y + stripH, size.x - frameInset * 2.0f, size.y - stripH - frameInset) : glm::vec4(0.0f); // inside the frame
    // The blueprint layout (task 158-4): the game in the top-left quarter, the plans in the rest (EditorBuilderUi.cpp).
    m_planArea = m_prefs.blueprint ? m_sceneUi : glm::vec4(0.0f);
    if (m_prefs.blueprint && m_tab == Tab::Scene) m_sceneUi = glm::vec4(m_sceneUi.x, m_sceneUi.y, std::floor(m_sceneUi.z * 0.5f), std::floor(m_sceneUi.w * 0.5f));
    // The Animation and Assets views: the tool on the left of the middle, the stage (the game, where the Studio's copy and a
    // placed asset stand) on the right, the line between them dragged to share the width (prefs stageToolShare).
    const bool onStage = stageView();
    const glm::vec4 middlePage(pos.x, pos.y + stripH, size.x, size.y - stripH);
    const float toolW = std::floor(middlePage.z * std::clamp(m_prefs.stageToolShare, 0.25f, 0.85f));
    const glm::vec4 stage(middlePage.x + toolW, middlePage.y, middlePage.z - toolW, middlePage.w);
    if (onStage) m_sceneUi = stage; // picking, the handles and the overlays work on the stage as in the Scene view
    {
        const glm::uvec2 frame = m_app->frameSize();
        // Not when the strip's own Play button just closed the editor: the game gets the whole window.
        if (m_open && (m_prefs.sceneView || m_tab == Tab::Ui) && gui::displaySize().x > 0.0f && gui::displaySize().y > 0.0f) {
            const float sx = float(frame.x) / gui::displaySize().x, sy = float(frame.y) / gui::displaySize().y;
            const glm::vec4 page(pos.x, pos.y + stripH, size.x, size.y - stripH);
            const glm::vec4 area = m_tab == Tab::Scene ? m_sceneUi : m_tab == Tab::Ui ? uiTabViewport(page) : onStage ? stage : page;
            m_sceneRect = ScreenRect{ std::round(area.x * sx), std::round(area.y * sy), std::round(area.z * sx), std::round(area.w * sy) };
            m_app->setGameArea(m_sceneRect);
        } else {
            m_sceneRect = ScreenRect{ 0.0f, 0.0f, float(frame.x), float(frame.y) };
            m_app->setGameArea(std::nullopt);
        }
    }
    if (auto* ui = m_app->getModule<UiModule>()) {
        ui->setExactScale(m_tab == Tab::Ui);
        ui->followGameArea(); // G760: the game's UI (and the UI tab's picked outline) at the new place this frame
    }
    if (m_tab == Tab::Scene) return;
    if (m_tab == Tab::Ui) {
        uiTabPage(glm::vec4(pos.x, pos.y + stripH, size.x, size.y - stripH));
        return;
    }
    if (m_tab == Tab::Tool) {
        toolPage(onStage ? glm::vec4(middlePage.x, middlePage.y, toolW, middlePage.w) : middlePage);
        if (onStage) stageLine(middlePage, toolW);
        return;
    }
    // A page over the rest of the middle (the game keeps running under it).
    gui::setNextWindowPos(glm::vec2(pos.x, pos.y + stripH));
    gui::setNextWindowSize(glm::vec2(size.x, size.y - stripH));
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    // The node graph fills the page edge to edge (its canvas pans and zooms instead of scrolling).
    // The code fills it edge to edge too, on its own darker ground (codeBackground, EditorCodeUi.cpp).
    const bool canvasPage = m_tab == Tab::Graph || m_tab == Tab::Code;
    gui::pushStyleVar(gui::StyleVar::WindowPadding, canvasPage ? glm::vec2(0.0f, 0.0f) : glm::vec2(fs * 1.5f, fs * 1.0f));
    gui::pushStyleColor(gui::StyleColor::WindowBg, m_tab == Tab::Code ? codeBackground() : ui::colour(ui::Colour::Plum));
    const int pageFlags = (flags & ~gui::WindowFlags::NoBringToFrontOnFocus) |
                                       (canvasPage ? gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse : gui::WindowFlags::None);
    if (gui::begin("##EditorPage", nullptr, pageFlags)) {
        switch (m_tab) {
        case Tab::Welcome: welcomePage(); break;
        case Tab::Settings: settingsPage(); break;
        case Tab::Projects: projectsPage(); break;
        case Tab::Manual: manualPage(); break;
        case Tab::Code: codePage(); break;
        case Tab::Graph: graphPage(); break;
        default: break;
        }
    }
    gui::end();
    gui::popStyleColor();
    gui::popStyleVar(2);
}

// Help > About (and the launcher's logo): the logo, the engine's name and motto, who makes it and which version this is.
void EditorModule::aboutPopup() {
    const std::string title = std::string("About ") + branding::kEngineName + "###About";
    if (m_aboutAsked) {
        m_aboutAsked = false;
        gui::openPopup(title.c_str());
    }
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos + vp->size * 0.5f, gui::Cond::Appearing, glm::vec2(0.5f));
    // As wide as fits the compact launcher too (854 x 480): the whole window stays on screen.
    const float width = std::min(fs * 24.0f, vp->size.x - 2.0f * fs);
    gui::setNextWindowSize(glm::vec2(width, 0.0f), gui::Cond::Always);
    if (!gui::beginPopupModal(title.c_str(), nullptr, gui::WindowFlags::AlwaysAutoResize | gui::WindowFlags::NoSavedSettings)) return;
    const float inner = gui::contentRegionAvail().x;
    auto centre = [inner](float w) { gui::setCursorPosX(gui::cursorPosX() + std::max(0.0f, std::round((inner - w) * 0.5f))); };
    auto line = [&](const char* text, bool muted) {
        centre(gui::calcTextSize(text).x);
        if (muted) gui::textDisabled("%s", text);
        else gui::textUnformatted(text);
    };
    // Small enough that the whole window, Close included, fits the compact launcher.
    const float logo = std::clamp(std::min(fs * 12.0f, vp->size.y * 0.28f), 120.0f, inner);
    centre(logo);
    editor::engineLogoFull(logo);
    ui::gap();
    ui::pushFont(ui::Font::Heading);
    line(branding::kEngineName, false);
    gui::popFont();
    line(branding::kTagline, false);
    const float signature = std::min(fs * 15.0f, inner);
    centre(signature);
    editor::kompasSignature(signature);
    gui::separator();
    const std::string version = std::string("Version ") + KHY_VERSION_NAME + "  ·  build " + khy::buildCommit();
    line(version.c_str(), false);
    line(branding::kCodeLine, true);
    line(branding::kBrandLine, true);
    ui::gap();
    centre(ui::buttonWidth(tb::X, "Close"));
    if (ui::button(tb::X, "Close", "Closes this window (Esc).") || gui::isKeyPressed(Key::Escape, false)) gui::closeCurrentPopup();
    gui::endPopup();
}

void EditorModule::welcomePage() {
    const float fs = gui::fontSize();
    ui::pushFont(ui::font(ui::Font::Heading));
    gui::textUnformatted(branding::kEngineName);
    gui::popFont();
    gui::textUnformatted(branding::kTagline);
    ui::hintf("Opening a project is playing it; the editor sits around the running game.");
    ui::gap();
    // Two halves, each on its own panel colour with a line between them, and each part under a title band
    // (Kees 2026-11-24: "the halves are not divided").
    if (gui::beginTable("welcome", 2, gui::TableFlags::SizingStretchSame | gui::TableFlags::BordersInnerV | gui::TableFlags::PadOuterX)) {
        gui::tableNextRow();
        gui::tableNextColumn();
        gui::tableSetBgColor(gui::TableBgTarget::CellBg, ui::colour(ui::Colour::Panel));
        ui::titleBand(tb::Rocket, "Start");
        ui::beginCard("startCard"); // each part in a framed box of its own (Kees 2026-11-25: sections clearly separated)
        // Each command on its own row, its shortcut in a column of its own on the right (VS Code's welcome page).
        if (gui::beginTable("start", 2, gui::TableFlags::SizingStretchProp)) {
            gui::tableSetupColumn("command", gui::TableColumnFlags::WidthStretch);
            gui::tableSetupColumn("keys", gui::TableColumnFlags::WidthFixed, fs * 7.0f);
            for (const char* id : { "palette.open", "palette.goto", "view.problems", "view.output", "view.console", "view.settings", "layout.reset" }) {
                const editor::Command* c = m_commands.find(id);
                if (!c) continue;
                gui::tableNextRow();
                gui::tableNextColumn();
                const Tint t(c->tint);
                if (ui::selectable(c->icon, c->title.c_str(), false, c->tip.c_str())) c->run();
                gui::tableNextColumn();
                gui::textDisabled("%s", c->shortcut.c_str());
            }
            gui::endTable();
        }
        ui::endCard();
        ui::gap();
        ui::titleBand(tb::LayoutDashboard, "The layout");
        ui::beginCard("layoutCard");
        struct Part {
            ui::Icon icon;
            ui::Colour hue;
            const char* name;
            const char* text;
        };
        static constexpr Part parts[] = {
            { tb::LayoutSidebarLeftExpand, ui::Colour::Magenta, "Activity bar (far left)", "Picks what the side bar shows: Scene, Files, Search, Systems. Click the lit one to hide the side bar." },
            { tb::LayoutSidebar, ui::Colour::Cyan, "Side bar", "The scene tree in the Godot look: coloured icons per kind, guide lines, an eye to hide models. Right-click a node for more." },
            { tb::DeviceGamepad2, ui::Colour::Orange, "Scene view (middle)", "The game itself, running. Tabs above it switch to the Welcome, Settings and Code pages." },
            { tb::LayoutSidebarRight, ui::Colour::Periwinkle, "Inspector (right)", "The picked node's live values. Drag a number or double-click to type; Ctrl+Z undoes, Ctrl+S saves." },
            { tb::LayoutBottombar, ui::Colour::Warn, "Bottom panel", "Problems (every warning and error, counted), Output (every message, by module) and the modules' own panels, the Lua console among them." },
            { tb::LayoutNavbarInactive, ui::Colour::Lilac, "Status bar", "Errors and warnings, strict mode, play state, the selection, and the frame time against its budget." },
        };
        bool firstPart = true;
        for (const Part& p : parts) {
            if (!firstPart) gui::separator(); // a line between the parts, so one's text never runs into the next's name
            firstPart = false;
            ui::icon(p.icon, ui::colour(p.hue));
            gui::sameLine();
            gui::textUnformatted(p.name);
            gui::indent(fs * 1.8f);
            gui::textDisabled("%s", p.text); // wrapped at the card's edge (beginCard)
            gui::unindent(fs * 1.8f);
        }
        ui::endCard();
        gui::tableNextColumn();
        gui::tableSetBgColor(gui::TableBgTarget::CellBg, ui::colour(ui::Colour::Panel));
        ui::titleBand(tb::Key, "Shortcuts");
        ui::beginCard("keysCard");
        // The keys in a column as wide as the longest; what they do takes the rest and wraps (it was cut at the edge).
        if (gui::beginTable("keys", 2, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
            gui::tableSetupColumn("key", gui::TableColumnFlags::WidthFixed);
            gui::tableSetupColumn("does", gui::TableColumnFlags::WidthStretch);
            static constexpr const char* keys[][2] = {
                { "F2", "Show or hide the editor" }, { "Ctrl+Shift+P", "Command palette" }, { "Ctrl+P", "Go to a scene node" },
                { "Ctrl+B", "Side bar" }, { "Ctrl+Alt+B", "Inspector" }, { "Ctrl+J", "Bottom panel" },
                { "Ctrl+Shift+E", "Scene tree" }, { "Ctrl+Shift+F", "Search" }, { "Ctrl+Shift+M", "Problems" },
                { "Ctrl+Shift+U", "Output" }, { "Ctrl+`", "Lua console" }, { "Ctrl+,", "Settings" },
                { "Ctrl+Z / Ctrl+Y", "Undo / redo" }, { "Ctrl+S", "Save" },
                { "Q W E R", "Select, move, rotate, scale (mouse over the scene)" }, { "T", "Local or world axes" },
                { "F", "Frame the selection" }, { "Right mouse + W A S D Q E", "Fly the free camera" },
                { "Ctrl (dragging)", "Snap, or not" }, { "Ctrl+G", "Game input: the game gets the mouse and keys" },
            };
            for (const auto& k : keys) {
                gui::tableNextRow();
                gui::tableNextColumn();
                ui::pushFont(ui::font(ui::Font::Code));
                gui::textColored(colourVec(ui::Colour::Lilac), "%s", k[0]);
                gui::popFont();
                gui::tableNextColumn();
                gui::textWrapped("%s", k[1]);
            }
            gui::endTable();
        }
        ui::endCard();
        gui::endTable();
    }
}

void EditorModule::settingsPage() {
    const float fs = gui::fontSize();
    ui::heading(tb::Settings, "Editor settings");
    gui::textDisabled("Kept in %s, shared by every game.", editor::prefsPath().string().c_str());
    gui::dummy(glm::vec2(0, fs * 0.5f));
    bool changed = false;
    // Every setting says the same four things (Kees 2026-11-24: "don't just say on and off, explain what it does"):
    // what it does, when you would change it, its default and why, and its unit. On the name's (i) and on its control.
    std::string rowTip;
    auto row = [&](const char* name, const char* what, const char* when, const char* byDefault) {
        rowTip = std::string(what) + "\n\nWhen to change it: " + when + "\n\nDefault: " + byDefault;
        gui::tableNextRow();
        gui::tableNextColumn();
        gui::alignTextToFramePadding();
        gui::textUnformatted(name);
        gui::sameLine();
        ui::info(name, rowTip.c_str());
        gui::tableNextColumn();
    };
    if (gui::beginTable("settings", 2, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
        gui::tableSetupColumn("name", gui::TableColumnFlags::WidthFixed, fs * 14.0f);
        gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch);
        row("Text font", "The letters of the editor's panels, menus and tooltips. Code, numbers and the console always use Fira Code. "
                         "Your game's own menus are not changed. Takes effect the next time the editor starts.",
            "When the letters are hard for you to read, or you like a different shape.",
            "Inter: made for screens, easy to read at small sizes.");
        int face = int(m_prefs.textFace);
        static constexpr const char* faces[] = { "Inter", "Fira Code", "Noto Sans" };
        static constexpr const char* faceWhy[] = { "Easy to read: an interface font with tall lowercase letters and open shapes.",
                                                   "Uses a code font for the editor: every letter the same width, so values line up in columns.",
                                                   "A document font, the one the game's own menus use." };
        for (int k = 0; k < 3; ++k) {
            if (k) gui::sameLine();
            if (gui::radioButton(faces[k], &face, k)) changed = true;
            ui::explain(faces[k], faceWhy[k]);
        }
        m_prefs.textFace = editor::Prefs::TextFace(face);
        const int loaded = int(ui::textFace());
        if (face != loaded) {
            gui::sameLine();
            ui::icon(tb::InfoCircle, ui::colour(ui::Colour::Info));
            gui::sameLine();
            gui::textColored(colourVec(ui::Colour::Info), "restart the game to see it");
        }
        row("Theme", "The editor's colours and corner shapes: the panels, buttons and menus. Your game looks the same in every theme. "
                     "Kreative Kompas is the engine's own dark look; there is the same look on a light background, plain light and dark greys "
                     "like most programs, and a square grey one like a 1990s desktop. Changes at once.",
            "When you work in a bright room (a light theme), or the purple tones tire your eyes.",
            "Kreative Kompas: the dark look every picture in the manual shows, so what you see matches the lessons.");
        {
            const ui::Theme now = ui::theme(); // what is on screen (KHY_EDITOR_THEME may differ from the saved one)
            ui::fillNext();
            if (gui::beginCombo("##theme", ui::themeName(now))) {
                for (int k = 0; k < int(ui::Theme::Count); ++k) {
                    const ui::Theme t = ui::Theme(k);
                    if (gui::selectable(ui::themeName(t), t == now) && t != now) {
                        m_prefs.theme = ui::themeId(t);
                        ui::setTheme(t);
                        changed = true;
                    }
                }
                gui::endCombo();
            }
            ui::tip(rowTip.c_str());
        }
        row("Icons", "The colour of the small pictures on buttons, in the Scene tree and in menus. Monochrome draws every icon white; what a "
                     "thing is still shows in its icon's shape and its name. Colourful tints them by what they are (lights orange, cameras "
                     "magenta, errors red). Your own colours go in prefs.json as iconColours (docs/EDITOR.md). Changes at once.",
            "Colourful helps you find a kind of thing in a long list at a glance.",
            "Monochrome: calmer, and the look of every picture in the manual.");
        {
            const ui::IconTheme now = ui::iconTheme(); // KHY_EDITOR_ICONS or a picture run may differ from the saved one
            for (int k = 0; k < int(ui::IconTheme::Count); ++k) {
                const ui::IconTheme t = ui::IconTheme(k);
                if (k) gui::sameLine();
                bool on = t == now;
                const bool mono = t == ui::IconTheme::Monochrome;
                if (ui::toggle(mono ? tb::Circle : tb::Palette, ui::iconThemeName(t), &on,
                               mono ? "Draws every icon white, so nothing competes for your eye while you work (the default). Warnings and errors keep their yellow and red so they still stand out." : "Tints every icon by what it is (lights orange, cameras magenta, errors red), so you tell the kinds apart at a glance. Pick Monochrome if colours distract you.") &&
                    t != now) {
                    m_prefs.iconTheme = ui::iconThemeId(t);
                    ui::setIconTheme(t);
                    changed = true;
                }
            }
        }
        row("Density", "How much empty room the editor leaves around buttons, rows and panels. Compact makes the gaps and the padding inside "
                       "buttons smaller, so more rows fit in a panel; text keeps its size and no panel moves. Changes at once.",
            "Compact on a small screen (a laptop), or when you want long lists to show more rows.",
            "Normal: easier to click, and what the manual's pictures show.");
        {
            const ui::Density now = ui::density();
            for (int k = 0; k < int(ui::Density::Count); ++k) {
                const ui::Density d = ui::Density(k);
                if (k) gui::sameLine();
                bool on = d == now;
                if (ui::toggle(k == 0 ? tb::Minimize : tb::Maximize, ui::densityName(d), &on,
                               k == 0 ? "Normal: the usual gaps around buttons and rows, so each button is a bigger target to click. Pick it on a large screen or when you misclick." : "Compact: smaller gaps and padding, so more rows fit in a panel; text keeps its size. Pick it on a small screen or for long lists.") &&
                    d != now) {
                    m_prefs.density = ui::densityId(d);
                    ui::setDensity(d);
                    changed = true;
                }
            }
        }
        row("Text size", "Makes every letter, button and gap of the editor bigger or smaller together, in percent of the normal size "
                         "(80% to 200%, in steps of 10). Your game is not scaled. The graphs also zoom on their own with the mouse wheel. "
                         "Applies when you let go of the slider.",
            "Bigger on a high-resolution screen or when reading is tiring; smaller to fit more on a small screen.",
            "100%.");
        {
            static int percent = 0;
            if (!gui::isAnyItemActive() || percent == 0) percent = int(std::lround(ui::textZoom() * 100.0f));
            gui::setNextItemWidth(gui::fontSize() * 16.0f);
            gui::sliderInt("Text size##textZoom", &percent, 80, 200, "%d%%");
            ui::tip(rowTip.c_str());
            if (gui::isItemDeactivatedAfterEdit()) {
                percent = (percent + 5) / 10 * 10;
                m_prefs.textZoom = ui::clampTextZoom(float(percent) / 100.0f);
                ui::setTextZoom(m_prefs.textZoom);
                changed = true;
            }
            gui::sameLine();
            if (ui::iconButton(tb::ArrowBackUp, "##textZoomReset", "Sets the text size back to 100%: the editor's letters, buttons and gaps at their normal size. Your game stays as it is.") && ui::textZoom() != 1.0f) {
                m_prefs.textZoom = 1.0f;
                ui::setTextZoom(1.0f);
                percent = 100;
                changed = true;
            }
        }
        row("Colour numbers", "How every colour field of the editor shows its numbers: 0-1 (what Lua and the shaders take, 1 is full), "
                              "0-255 (what paint programs show) or a hex code like #FF8800 (what web pages use). The colour itself does not "
                              "change, only how it reads. The small chip beside each colour field switches it too, and the editor keeps it.",
            "0-255 or hex when you copy colours from a paint program or a web page; 0-1 when you write them in a script.",
            "0-1: the numbers you type in Lua.");
        {
            constexpr const char* kName[] = { "0-1", "0-255", "Hex" };
            constexpr const char* kTip[] = {
                "Colour numbers from 0 to 1, like 1, 0.5, 0 for orange: what color() takes in Lua and what the shaders use. The default.",
                "Colour numbers from 0 to 255, like 255, 128, 0 for orange: what paint programs and most colour pickers show.",
                "Colours as a hex code, like #FF8000 for orange: what web pages and many colour sites use. Paste one straight in.",
            };
            const int now = ui::colourNotation();
            for (int k = 0; k < 3; ++k) {
                if (k) gui::sameLine();
                bool on = k == now;
                if (ui::toggle(k == 2 ? tb::Hash : tb::Palette, (std::string(kName[k]) + "##notation").c_str(), &on, kTip[k]) && k != now) {
                    m_prefs.colourNotation = k;
                    ui::setColourNotation(k);
                    changed = true;
                }
            }
        }
        row("Strict mode", "Treats every warning as an error. A warning is a message that something is probably wrong but the game still runs "
                           "(a missing sound file, a texture the wrong size). With strict mode on, warnings show red in Problems, count in the "
                           "red error badge, can pause the game (with Pause on error), and the status bar turns red while any is listed.",
            "Turn it on when you want a clean game with no warnings at all, for example before you share or export it. Leave it off "
            "while you are trying things out and warnings are expected.",
            "Off: warnings show yellow and do not stop you. (The engine itself is kept at zero warnings.)");
        {
            const Tint t(ui::Colour::Lilac);
            changed |= ui::toggle(tb::Shield, m_prefs.strict ? "On##strict" : "Off##strict", &m_prefs.strict, rowTip.c_str());
        }
        row("Pause on error", "Pauses the game the moment a new error comes in (with strict mode on, a new warning too), so what went wrong is "
                              "still on screen. The status bar says which message paused it; press Play or F5 to go on.",
            "Turn it on to catch a problem that flashes by, like a script error in the middle of a fight. Off when errors are expected "
            "and pausing gets in the way.",
            "Off: the game keeps running and the error waits in Problems.");
        {
            const Tint t(ui::Colour::Bad);
            changed |= ui::toggle(tb::MessageDots, m_prefs.pauseOnError ? "On##pause" : "Off##pause", &m_prefs.pauseOnError, rowTip.c_str());
        }
        row("Game in its own view", "Where the game is drawn while the editor is open. On: only in the middle space between the panels, at that "
                                    "size, like a TV screen inside the editor; its menus and HUD stay inside it. Off: the game fills the whole "
                                    "window and the panels float over it. Changes at once.",
            "Off when you want to see the game at its full window size behind the panels, or a game's own mouse clicks need the whole window.",
            "On: nothing of the game hides behind a panel, and what you see is what the player's window would show.");
        {
            const Tint t(ui::Colour::Cyan);
            changed |= ui::toggle(tb::Minimize, m_prefs.sceneView ? "On##view" : "Off##view", &m_prefs.sceneView, rowTip.c_str());
        }
        row("Frame budget", "The frame rate you aim for, used only to colour the frame time in the status bar: green while a frame takes "
                            "less than 80% of the budget, yellow up to the budget, red over it. It does not limit or change the game's or "
                            "the editor's real frame rate. Shown as frames per second (fps) and as the time one frame may take in "
                            "milliseconds (ms): 60 fps is 16.7 ms per frame, 30 fps is 33.3 ms.",
            "Set it to the frame rate your players' screens show: 60 for most monitors, 120 or 144 for fast gaming screens, 30 for a slow phone.",
            "60 fps (16.7 ms): the engine's target, smooth on most screens.");
        float fps = 1000.0f / m_prefs.budgetMs;
        gui::setNextItemWidth(fs * 16.0f);
        if (gui::sliderFloat("Frame budget##fps", &fps, 20.0f, 240.0f, "%.0f fps")) {
            m_prefs.budgetMs = 1000.0f / std::max(fps, 1.0f);
            changed = true;
        }
        ui::explain("Frame budget", "Drag to set the frame rate you aim for (fps); Ctrl+click or double-click to type it. The status bar's "
                                    "frame time turns yellow near it and red over it. It does not limit the game.");
        gui::sameLine();
        gui::textDisabled("%.1f ms", double(m_prefs.budgetMs));
        for (float f : { 30.0f, 60.0f, 120.0f, 144.0f }) {
            gui::sameLine();
            char b[16];
            std::snprintf(b, sizeof b, "%.0f", double(f));
            if (gui::smallButton(b)) {
                m_prefs.budgetMs = 1000.0f / f;
                changed = true;
            }
            ui::tip(f == 30.0f ? "Sets the budget to 30 frames a second (33.3 ms each): use it when you make a game for slow phones and handhelds."
                    : f == 60.0f ? "Sets the budget to 60 frames a second (16.7 ms each), right for most screens. The default."
                    : f == 120.0f ? "Sets the budget to 120 frames a second (8.3 ms each): use it when your game is for fast screens."
                                  : "Sets the budget to 144 frames a second (6.9 ms each): use it when your game is for gaming monitors.");
        }
        row("Layout", "Where every panel sits and how big it is. The editor remembers it for you (layout.ini in your settings folder, "
                      "the same for every game). You can save named layouts in View > Layout.",
            "Reset it when a panel got lost, closed or dragged somewhere you can't find.",
            "The layout the editor starts with, the one the manual's pictures show.");
        if (ui::button(tb::LayoutColumns, "Reset layout", "Puts every panel back where it was when the editor first started. Your games and "
                                                          "settings are not touched; only the panels move. Ctrl+Z does not undo this.")) runCommand("layout.reset");
        gui::endTable();
    }
    if (changed) keepPrefs();
}

// ---------------------------------------------------------------- the command palette

void EditorModule::palette(const std::vector<Item>& items) {
    if (!m_paletteOpen) return;
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    const float w = std::min(fs * 40.0f, vp->workSize.x * 0.9f);
    gui::setNextWindowPos(glm::vec2(vp->workPos.x + (vp->workSize.x - w) * 0.5f, vp->workPos.y + fs * 0.5f));
    gui::setNextWindowSize(glm::vec2(w, 0.0f));
    if (m_paletteJustOpened) gui::setNextWindowFocus();
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Panel));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.4f, fs * 0.4f));
    const int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoDocking | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoMove |
                                   gui::WindowFlags::AlwaysAutoResize;
    if (gui::begin("##CommandPalette", nullptr, flags)) {
        // KHY_EDITOR_SEARCH=<words> (pictures, tests): the first time the search opens, those words are typed in;
        // KHY_EDITOR_SEARCH_PICK=<frames> then presses Enter that many frames later (the top hit is chosen).
        static int pickIn = -1;
        if (m_paletteJustOpened) {
            gui::setKeyboardFocusHere();
            m_paletteJustOpened = false;
            static bool typed = false;
            if (const char* words = dev::env("KHY_EDITOR_SEARCH"); words && *words && !typed && m_quickOpen) {
                typed = true;
                std::snprintf(m_paletteText, sizeof m_paletteText, "%s", words);
                if (const char* pick = dev::env("KHY_EDITOR_SEARCH_PICK"); pick && *pick) pickIn = std::max(1, khy::toInt(pick));
            }
        }
        const bool autoPick = pickIn > 0 && --pickIn == 0;
        gui::setNextItemWidth(-1.0f);
        const bool enter = gui::inputTextWithHint("##q", m_quickOpen ? "Search everything: commands, settings, panels, scene, files, Lua API, manual (> commands only)"
                                                                 : "> Type a command",
                                                    m_paletteText, sizeof m_paletteText, gui::InputTextFlags::EnterReturnsTrue);
        ui::tip("Type part of anything: a command, a setting or a panel's control, a scene node, a file, a Lua function, a recipe or a manual "
                "page. > first: commands only. Up/Down pick, Enter goes there, Esc closes.");
        if (gui::isItemEdited()) m_paletteRow = 0;
        const bool commandsMode = m_paletteText[0] == '>';
        std::string q = commandsMode ? std::string(m_paletteText + 1) : std::string(m_paletteText);
        while (!q.empty() && q.front() == ' ') q.erase(q.begin());
        struct Row {
            ui::Icon icon;
            std::string text, right, tip;
            bool enabled = true;
            std::function<void()> run;
            ui::Colour tint = ui::Colour::Orange;
            std::string group; // a heading above the first row of each group (Search Everything)
        };
        std::vector<Row> rows;
        if (commandsMode) {
            for (const editor::Command* c : m_commands.search(q))
                rows.push_back({ c->icon, c->category + ": " + c->title, c->shortcut, c->tip, m_commands.isEnabled(*c), c->run, c->tint, {} });
        } else {
            for (SearchHit& h : searchEverything(q, items, 5))
                rows.push_back({ h.icon, std::move(h.text), std::move(h.right), std::move(h.tip), h.enabled, std::move(h.run), h.tint, std::move(h.group) });
        }
        const int count = int(std::min<size_t>(rows.size(), commandsMode ? 14 : 40));
        if (gui::isKeyPressed(khy::Key::Down)) m_paletteRow = count ? (m_paletteRow + 1) % count : 0;
        if (gui::isKeyPressed(khy::Key::Up)) m_paletteRow = count ? (m_paletteRow + count - 1) % count : 0;
        m_paletteRow = std::clamp(m_paletteRow, 0, std::max(count - 1, 0));
        bool close = gui::isKeyPressed(khy::Key::Escape);
        std::function<void()> chosen;
        if (!commandsMode && count > 0) gui::beginChild("hits", glm::vec2(0.0f, std::min(vp->workSize.y * 0.6f, fs * 30.0f)));
        for (int k = 0; k < count; ++k) {
            const Row& r = rows[size_t(k)];
            if (!r.group.empty() && (k == 0 || rows[size_t(k - 1)].group != r.group)) gui::separatorText(r.group.c_str());
            gui::pushId(k);
            gui::beginDisabled(!r.enabled);
            const Tint t(r.tint);
            if (ui::selectable(r.icon, r.text.c_str(), k == m_paletteRow, r.tip.c_str()) && r.enabled) chosen = r.run;
            if (!r.right.empty()) {
                gui::sameLine(ui::contentRight() - gui::calcTextSize(r.right.c_str()).x);
                gui::textDisabled("%s", r.right.c_str());
            }
            if (k == m_paletteRow && (gui::isKeyPressed(khy::Key::Down) || gui::isKeyPressed(khy::Key::Up))) gui::setScrollHereY(0.5f);
            gui::endDisabled();
            gui::popId();
        }
        if (!commandsMode && count > 0) gui::endChild();
        if (count == 0) gui::textDisabled(commandsMode ? "No command matches." : q.empty() ? "Type to search everything." : "Nothing matches.");
        if ((enter || autoPick) && count > 0 && rows[size_t(m_paletteRow)].enabled) chosen = rows[size_t(m_paletteRow)].run;
        if (chosen) {
            close = true;
            chosen();
        }
        // A click outside closes it, like VS Code's.
        if (!gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows) && !gui::isWindowAppearing() && !m_paletteJustOpened) close = true;
        if (close) m_paletteOpen = false;
    }
    gui::end();
    gui::popStyleVar();
    gui::popStyleColor();
}

// A group picked in the Scene tree (158-40u, Kees 2026-11-24 23:40: "groups with a name, an icon and an ID; a script on a
// group applies to everything inside"): what the right-click menu does, in sight.
void EditorModule::groupInspector() {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const std::string gp = m_inspectGroup;
    if (!scripts || !models) {
        gui::textDisabled("No scripts module: groups need one.");
        return;
    }
    // Every kind it holds (BUILD 19 Dec: a model and two lamps read "1 model"), groups inside it included.
    size_t modelCount = 0, lightCount = 0;
    for (const Item& it : groupMembers(gp)) {
        if (it.kind == Item::Kind::Model) ++modelCount;
        else if (it.kind == Item::Kind::Light) ++lightCount;
    }
    const std::string id = groupId(gp);
    const EditorOverrides::GroupInfo info = scripts->placedGroupInfo()[gp];
    const auto own = groupIconByName(info.icon);
    uint32_t groupTint = ui::colour(ui::Colour::Orange);
    bool groupExact = false;
    if (glm::vec3 c; parseHexColour(info.colour, c)) { groupTint = gui::toU32(glm::vec4(c, 1.0f)); groupExact = true; }
    const size_t slash = gp.rfind('/');
    const std::string shortName = slash == std::string::npos ? gp : gp.substr(slash + 1);
    // The top: its icon, its name (double-click or Rename), the id small with a copy button, as a model's.
    inspectorIcon(own ? *own : tb::Folder, groupTint, groupExact, true, gp);
    gui::sameLine();
    const float rowTop = gui::cursorPosY();
    ui::pushFont(ui::font(ui::Font::Heading));
    gui::setCursorPosY(rowTop + std::max(0.0f, std::round((inspectorIconSize() - gui::frameHeight()) * 0.5f))); // centred on the icon
    gui::alignTextToFramePadding();
    gui::textUnformatted(shortName.c_str());
    gui::popFont();
    // Double-clicking the name itself edits it (the words, not the item: Kees 2026-11-26).
    if (gui::isItemHovered() && gui::isMouseDoubleClicked(khy::MouseButton::Left)) startRename(nullptr, gp, shortName);
    ui::explain(shortName.c_str(), "The group's name. Double-click these words (or Rename below) for a new one: everything in it moves along.");
    idAtRight(id.substr(0, 8) + "...", "The group's id: " + id + ". Made once, it stays when the group is renamed.", "Copy the group's id (16 hex digits).", id);
    ui::hint("A group of your own: models filed together. Drag a model onto it in the Scene tree to put it in.");
    const std::string summary = groupContentsText(modelCount, lightCount);
    if (ui::section(tb::Folder, "Group", true, "This group's name, icon and script.", summary.c_str())) {
        ui::fieldLabel("Name");
        if (ui::button(tb::Pencil, "Rename", "A new name for the group, typed in the Scene tree: everything in it moves along. One undo step."))
            startRename(nullptr, gp, shortName);
        ui::fieldLabel("Icon");
        gui::beginGroup();
        iconEditor("groupInspectorIcon", true, gp, ui::colour(ui::Colour::Orange));
        gui::endGroup();
        ui::fieldLabel("Script");
        if (info.script.empty()) {
            if (ui::button(tb::FilePlus, "Add a script", "Make the group's own Lua script and open it in the Code view: it runs for everything in the "
                                                         "group (models.inGroup lists them, groups inside included).")) {
                if (const std::string file = attachGroupScript(gp); !file.empty()) openCode((std::filesystem::path(scripts->projectFolder()) / file).string());
            }
        } else if (ui::button(tb::FileCode, info.script.c_str(), "Open the group's script in the Code view. It runs for everything in the group.")) {
            openCode((std::filesystem::path(scripts->projectFolder()) / info.script).string());
        }
        ui::fieldLabel("Prefab");
        if (ui::button(tb::Packages, "Save as prefab", "One prefab of everything in this group, to place again from Assets > Prefabs.")) {
            std::string msg;
            makePrefabFromGroup(gp, &msg);
            m_status = msg;
            m_statusUntil = float(gui::time()) + 8.0f;
        }
        ui::endSection();
    }
}

} // namespace khy
