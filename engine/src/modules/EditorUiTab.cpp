// The editor's UI tab (task 158-12, docs/EDITOR.md "The UI tab").
//
// Kees: "a tab that is specifically UI, where you see the outline of the
// viewport and you can just add elements to it ... and in the 3D scene turn
// it on or off to see it actually work inside of the game ... right now there
// is nothing I can see about RmlUi and how the CSS and HTML work together."
//
// The game keeps running and drawing its RmlUi pages, inside a frame the size
// and shape of a real screen (a phone, a 1080p monitor). Around it: every page
// and its elements as a tree (left), the picked element's text, styles and the
// file and line it comes from (right). Pick in the frame or the tree; drag the
// picked element to move it, its corner to size it; add elements from the
// palette. Changes show at once and Save writes them into the .rml files as
// small edits (khy/RmlPatch.h), so the files stay as their author wrote them.
#include "khy/Isolation.h"
#include "EditorCode.h"
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorUi.h"
#include "khy/UiProbe.h"
#include "khy/Log.h"
#include "khy/RmlPatch.h"
#include "khy/UiProfile.h"
#include "khy/ui/Page.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>
#include <cctype>

namespace khy {

namespace tb = ui::icons::tb;
std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""
namespace nf = ui::icons::nf;

struct UiTabState {
    ui::Element picked = nullptr;
    bool reveal = false;  // open the tree down to the pick (picked in the frame)
    int preset = 1;       // kPresets
    bool boxes = true;    // outline every visible element
    bool boxModel = true; // the pick's margin, border, padding and content as coloured bands (task 75, like a browser's dev tools)
    int profile = 0;      // kProfiles: 0 as the game runs, else a kind of screen to preview
    UiProfile gameProfile = UiProfile::Desktop; // the game's own, put back when the preview ends
    bool layersOpen = true;
    bool gameUi = true;   // UiModule::setHidden(!gameUi)
    std::string dragBefore; // a style number's own value when its drag began: one undo step from there (G545)
    // Changes not saved yet, in order, by file: replayed into the files by Save.
    struct Edit {
        enum class Kind { Style, Text, Child } kind = Kind::Style;
        std::string file, id, prop, value; // Child: id = parent ("" body), value = the child's RML
        std::string childId;               // Child: the new element's id (an undo takes it back out)
    };
    std::vector<Edit> pending;
    // Dragging the pick in the frame: 1 move, 2 size.
    int drag = 0;
    glm::vec2 dragFrom{};
    glm::vec4 dragStart{0.0f}; // left, top, width, height in dp
    std::string dragOld[4];    // the local values before (undo)
    // The right column's fields, for the element they were filled from.
    ui::Element fieldsFor = nullptr;
    std::map<std::string, std::string> fields;
    std::string text;
    // The source view.
    std::string sourceFile;
    bool sourceEngine = false; // sourceFile is the engine's C++ (a page made in code): opened read only
    std::vector<std::string> sourceLines;
    int sourceLine = 0;
    ui::Element sourceFor = nullptr;
    bool sourceScroll = false;
    int nextId = 1;
    std::string note;
    bool autoPicked = false; // KHY_EDITOR_UI_PICK done
    bool screenRead = false; // KHY_EDITOR_UI_SCREEN read
};

namespace {

struct Preset {
    const char* name;
    float w, h; // 0: fill the space
    const char* why;
};
constexpr Preset kPresets[] = {
    { "Fill the space", 0.0f, 0.0f, "The game uses all the room between the columns." },
    { "1920 x 1080 (monitor)", 1920.0f, 1080.0f, "A 16:9 monitor, the most common PC screen." },
    { "1280 x 720 (small window)", 1280.0f, 720.0f, "A small 16:9 window or a handheld." },
    { "2400 x 1080 (phone, landscape)", 2400.0f, 1080.0f, "A modern phone held sideways (20:9)." },
    { "1080 x 2400 (phone, portrait)", 1080.0f, 2400.0f, "A modern phone held upright." },
    { "2048 x 1536 (tablet)", 2048.0f, 1536.0f, "A 4:3 tablet." },
    { "3440 x 1440 (ultrawide)", 3440.0f, 1440.0f, "A 21:9 ultrawide monitor." },
};

// The kinds of screen the UI can be previewed for (Application::setUiProfile): the body classes khy-phone, khy-desktop,
// khy-console and the safe margin follow.
struct ProfileChoice {
    const char* name;
    UiProfile profile;
    const char* why;
};
constexpr ProfileChoice kProfiles[] = {
    { "As the game runs", UiProfile::Desktop, "The kind of screen this computer is (KHY_UI_PROFILE overrides it)." },
    { "Desktop", UiProfile::Desktop, "A PC monitor with mouse and keys: body class khy-desktop, no margin." },
    { "Phone", UiProfile::Phone, "A phone: body class khy-phone, 2.5% kept free on each side for the notch and rounded corners." },
    { "Console / TV", UiProfile::Console, "A TV or a handheld played with a pad: body class khy-console, 5% kept free (the TV's title-safe area)." },
};

// The page's data model: the data-model attribute on the element or one it is inside ("" when none).
std::string modelOf(ui::Element e) {
    for (; e; e = e.parent())
        if (e.hasAttribute("data-model")) return e.attribute("data-model");
    return {};
}

// A value as one short line.
std::string valueText(const ui::Value& v) {
    char buf[64];
    switch (v.kind()) {
    case ui::Value::Kind::Bool: return v.asBool() ? "true" : "false";
    case ui::Value::Kind::Number: std::snprintf(buf, sizeof buf, "%g", v.asNumber()); return buf;
    case ui::Value::Kind::Text: return "\"" + (v.asText().size() > 24 ? v.asText().substr(0, 24) + "..." : v.asText()) + "\"";
    case ui::Value::Kind::List: std::snprintf(buf, sizeof buf, "list of %zu", v.size()); return buf;
    case ui::Value::Kind::Object: std::snprintf(buf, sizeof buf, "%zu fields", v.fields().size()); return buf;
    case ui::Value::Kind::None: break;
    }
    return "none";
}

// G545 (Kees 10 Dec): a value from a fixed set is picked from a list, a number is dragged (double-click types it).
struct StyleChoices {
    const char* prop;
    std::vector<const char*> values;
};
const std::vector<StyleChoices>& styleChoices() {
    static const std::vector<StyleChoices> list = {
        { "position", { "static", "relative", "absolute", "fixed" } },
        { "display", { "block", "inline", "inline-block", "flex", "none" } },
        { "visibility", { "visible", "hidden" } },
        { "font-weight", { "normal", "bold", "100", "200", "300", "400", "500", "600", "700", "800", "900" } },
        { "text-align", { "left", "center", "right", "justify" } },
    };
    return list;
}
const StyleChoices* choicesOf(const char* prop) {
    for (const StyleChoices& c : styleChoices())
        if (std::string_view(c.prop) == prop) return &c;
    return nullptr;
}
bool numericStyle(const char* prop) {
    static const char* const kNumbers[] = { "left", "top", "width", "height", "opacity", "font-size", "padding-left", "padding-top",
                                            "margin-left", "margin-top", "border-top-left-radius", "z-index" };
    for (const char* n : kNumbers)
        if (std::string_view(n) == prop) return true;
    return false;
}

// The properties the right column shows and edits (no shorthands: RmlUi
// reads those as their parts).
constexpr const char* kStyleProps[] = { "position", "left", "top", "width", "height", "display", "visibility", "opacity", "color",
                                        "background-color", "font-size", "font-weight", "text-align", "padding-left", "padding-top",
                                        "margin-left", "margin-top", "border-top-left-radius", "z-index" };
constexpr const char* kStyleTips[] = {
    "static: in the flow of its parent; absolute: placed by left and top inside the nearest placed parent.",
    "From the parent's left edge (absolute) or from where it would be (relative). Use dp: it scales with the screen.",
    "From the parent's top edge.",
    "How wide. dp scale with the screen, % follow the parent.",
    "How tall.",
    "block, inline, flex, none (hidden and takes no room).",
    "visible or hidden (hidden still takes its room).",
    "0 see-through .. 1 solid, for it and everything inside.",
    "The text colour, #rrggbb or #rrggbbaa.",
    "The fill behind it, #rrggbbaa (aa: how solid).",
    "Text size, in dp.",
    "normal or bold (or 100..900).",
    "left, center, right.",
    "Room inside, left.",
    "Room inside, top.",
    "Room outside, left.",
    "Room outside, top.",
    "Rounded corners (top left; the others follow when they are the same).",
    "Which is drawn on top when they overlap: higher is in front.",
};
static_assert(std::size(kStyleProps) == std::size(kStyleTips));

struct NewElement {
    const char* label;
    ui::Icon icon;
    const char* tag;
    const char* style;
    const char* inner;
    const char* why;
};
const NewElement kPalette[] = {
    { "Panel", tb::LayoutDashboard, "div", "position: absolute; left: 24dp; top: 24dp; width: 240dp; height: 140dp; background-color: #1e1830cc; border-top-left-radius: 8dp;", "",
      "A box to hold other elements: a HUD corner, a dialog, a card." },
    { "Label", tb::Quote, "div", "position: absolute; left: 24dp; top: 24dp; color: #ffffff; font-size: 20dp;", "Label",
      "A line of text. Scripts change it with ui.text(doc, id, text)." },
    { "Button", tb::PlayerPlay, "button", "position: absolute; left: 24dp; top: 24dp; width: 160dp; height: 44dp; color: #ffffff; background-color: #6b4fd8; text-align: center;",
      "Button", "Something to press. Scripts hear it with hook.Add(\"UiClick\", ...) and its id." },
    { "Bar", tb::ChartLine, "progress", "position: absolute; left: 24dp; top: 24dp; width: 220dp; height: 16dp; background-color: #00000088;", "",
      "A health, stamina or loading bar; its value (0..1) is set with ui.set(doc, id, \"value\", 0.5)." },
    { "Image", tb::Photo, "img", "position: absolute; left: 24dp; top: 24dp; width: 64dp; height: 64dp;", "",
      "A picture (src= a file next to the page). Set its src in the source view or the file." },
    { "List", tb::List, "div", "position: absolute; left: 24dp; top: 24dp; width: 220dp; color: #ffffff; font-size: 18dp;",
      "<div>First</div><div>Second</div><div>Third</div>", "A column of rows: an inventory, a score table, a menu." },
};

bool containerTag(const std::string& tag) {
    return tag != "img" && tag != "progress" && tag != "input" && tag != "textarea" && tag != "select" && tag != "br" && tag != "#text";
}

bool alive(ui::Element root, const ui::Element e) {
    if (root == e) return true;
    for (size_t i = 0; i < root.childCount(); ++i)
        if (alive(root.child(i), e)) return true;
    return false;
}

bool alive(const UiModule* ui, const ui::Element e) {
    if (!ui || !e) return false;
    for (const ui::Document& d : ui->documents())
        if (alive(d.root(), e)) return true;
    return false;
}

bool textOnly(ui::Element e) {
    for (size_t i = 0; i < e.childCount(); ++i)
        if (e.child(i).tag() != "#text") return false;
    return true;
}

std::string ownText(ui::Element e) {
    std::string out;
    for (size_t i = 0; i < e.childCount(); ++i)
        out += e.child(i).text();
    return out;
}

std::string label(ui::Element e) {
    std::string s = e.tag();
    if (!e.id().empty()) s += "#" + e.id();
    const std::string classes = e.classes();
    if (!classes.empty()) {
        const size_t space = classes.find(' ');
        s += "." + classes.substr(0, space);
        if (space != std::string::npos) s += '+';
    }
    std::string text = ownText(e);
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    if (!text.empty()) {
        if (text.size() > 24) text = text.substr(0, 22) + "..";
        for (char& c : text)
            if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        s += "  \"" + text + "\"";
    }
    return s;
}

std::string fileOf(ui::Document doc) {
    std::string url = doc.source();
    std::error_code ec;
    if (!url.empty() && std::filesystem::is_regular_file(url, ec)) return url;
    return {};
}

std::string scriptOf(ui::Document doc) { return doc.attribute("data-khy-script", ""); }

// A page the engine's C++ makes (ui::Page::loadText: the lobby, the loading screen): the C++ file that holds its markup,
// where it was built or, moved, this install's copy of the engine source. Empty without the source (G600).
std::string engineSourceOf(ui::Document doc) {
    const std::string cpp = doc.attribute("data-khy-cpp", "");
    if (cpp.empty()) return {};
    std::error_code ec;
    if (std::filesystem::is_regular_file(cpp, ec)) return cpp;
    const std::string g = std::filesystem::path(cpp).generic_string();
    const size_t at = g.rfind("engine/");
    return at == std::string::npos ? std::string() : docsRepoFile(g.substr(at));
}

std::string docLabel(ui::Document doc) {
    const std::string url = doc.source();
    const std::string script = scriptOf(doc);
    std::string name = url.empty() ? std::string("page") : std::filesystem::path(url).filename().string();
    if (!script.empty() && fileOf(doc).empty()) {
        // A page a script made from text (ui.open): named by what it is, its id or its first element's (EP-2, the panel
        // pass of 2026-12-06: twelve rows all read "ui.open in <script>"), with the script after it.
        const ui::Element root = doc.root();
        std::string what = root.id();
        for (size_t i = 0; what.empty() && i < root.childCount() && i < 4; ++i) what = root.child(i).id();
        const std::string from = std::filesystem::path(script).filename().string();
        name = what.empty() ? "page from " + from : what + "  (" + from + ")";
    }
    if (!doc.visible()) name += "  (hidden)";
    return name;
}

std::string dp(float pixels, float ratio) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.0fdp", double(pixels / std::max(ratio, 0.01f)));
    return buf;
}

std::string localValue(ui::Element e, const char* prop) {
    return e.localProperty(prop);
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

// ---------------------------------------------------------------- show game UI

void EditorModule::setGameUiShown(bool shown) {
    if (!m_uiTab) m_uiTab = std::make_shared<UiTabState>();
    m_uiTab->gameUi = shown;
    if (auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr) ui->setHidden(!shown);
}

bool EditorModule::gameUiShown() const {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    return ui && !ui->hidden();
}

// ---------------------------------------------------------------- layout

glm::vec4 EditorModule::uiTabViewport(const glm::vec4& area) const {
    const float fs = gui::fontSize();
    // The side columns grow with the panel (rule 1) between a readable minimum and a cap; the frame keeps the rest.
    const float left = std::floor(std::clamp(area.z * 0.22f, fs * 13.0f, fs * 22.0f)), right = std::floor(std::clamp(area.z * 0.26f, fs * 16.0f, fs * 26.0f));
    const float pad = fs * 0.6f;
    glm::vec4 room(area.x + left + pad, area.y + pad * 2.5f, area.z - left - right - pad * 2.0f, area.w - pad * 3.5f); // room above for the size line
    room.z = std::max(room.z, 32.0f);
    room.w = std::max(room.w, 32.0f);
    const int preset = m_uiTab ? m_uiTab->preset : 1;
    const Preset& p = kPresets[std::clamp(preset, 0, int(std::size(kPresets)) - 1)];
    if (p.w <= 0.0f) return room;
    const float scale = std::min(room.z / p.w, room.w / p.h);
    const float w = std::floor(p.w * scale), h = std::floor(p.h * scale);
    return { std::floor(room.x + (room.z - w) * 0.5f), std::floor(room.y + (room.w - h) * 0.5f), w, h };
}

bool EditorModule::uiProfileStep(const std::string& name) {
    if (!m_uiTab) m_uiTab = std::make_shared<UiTabState>();
    UiTabState& s = *m_uiTab;
    for (int i = 0; i < int(std::size(kProfiles)); ++i) {
        std::string n = kProfiles[i].name;
        for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (n.rfind(name, 0) != 0 && !(i == 0 && name == "game")) continue;
        if (s.profile == 0) s.gameProfile = m_app->uiProfile();
        s.profile = i;
        m_app->setUiProfile(i == 0 ? s.gameProfile : kProfiles[i].profile);
        return true;
    }
    return false;
}

void EditorModule::uiToolbar() {
    if (!m_uiTab) m_uiTab = std::make_shared<UiTabState>();
    UiTabState& s = *m_uiTab;
    const float fs = gui::fontSize();
    // Pictures and tests: KHY_EDITOR_UI_SCREEN=<n> starts on the n-th screen of the list (0 fill, 4 phone upright).
    if (!s.screenRead) {
        s.screenRead = true;
        if (const char* v = dev::env("KHY_EDITOR_UI_SCREEN"); v && *v) s.preset = std::clamp(khy::toInt(v), 0, int(std::size(kPresets)) - 1);
    }
    gui::setNextItemWidth(fs * 15.0f);
    if (gui::beginCombo("##uipreset", kPresets[s.preset].name)) {
        for (int i = 0; i < int(std::size(kPresets)); ++i) {
            if (gui::selectable(kPresets[i].name, i == s.preset)) s.preset = i;
            ui::tip(kPresets[i].why);
        }
        gui::endCombo();
    }
    ui::explain("Screen", "The shape of the screen the game's UI is laid out for: the frame takes that shape (the UI is laid out again at once, as on that screen).");
    gui::sameLine();
    gui::setNextItemWidth(fs * 11.5f);
    if (gui::beginCombo("##uiprofile", s.profile == 0 ? (std::string("As the game runs (") + uiProfileName(m_app->uiProfile()) + ")").c_str()
                                                        : kProfiles[s.profile].name)) {
        for (int i = 0; i < int(std::size(kProfiles)); ++i) {
            if (gui::selectable(kProfiles[i].name, i == s.profile) && i != s.profile) {
                if (s.profile == 0) s.gameProfile = m_app->uiProfile(); // keep the game's own to put back
                s.profile = i;
                m_app->setUiProfile(i == 0 ? s.gameProfile : kProfiles[i].profile);
            }
            ui::tip(kProfiles[i].why);
        }
        gui::endCombo();
    }
    ui::explain("Kind of screen", "Lay the pages out as on a phone, a desktop or a TV: every page's body gets the class khy-phone, khy-desktop or "
                                  "khy-console (RCSS styles each), and the safe margin of that kind of screen. Lua reads it with ui.profile().");
    gui::sameLine();
    ui::toggle(tb::BoxModel2, "##uiboxmodel", &s.boxModel,
               "Box model: show the picked element's margin (orange), border (yellow), padding (green) and content (blue), as a browser's dev tools do.");
    gui::sameLine();
    ui::toggle(tb::RulerMeasure, "##uiboxes", &s.boxes, "Outline every visible element: see how the page is built from boxes.");
    gui::sameLine();
    bool shown = gameUiShown();
    if (ui::toggle(tb::Eye, "##uishown", &shown, "Show game UI: draw the game's pages over the game (here and in the Scene tab). Off: the game alone, to see what the UI covers."))
        setGameUiShown(shown);
    gui::sameLine();
    if (ui::iconButton(tb::Refresh, "uireload", "Reload styles: read every page's .rcss and <style> again (F5 in the game). Changes to the structure need Reload scripts or a restart."))
        if (auto* ui = m_app->getModule<UiModule>()) ui->reloadStyleSheets();
    gui::sameLine();
    if (ui::iconButton(tb::RotateClockwise, "uiscripts", "Reload scripts: run the game's scripts again, which opens their pages again (ui.load, ui.open) from the files."))
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->reloadAll();
    gui::sameLine();
    const bool dirty = !s.pending.empty();
    gui::beginDisabled(!dirty);
    ui::pushIconTint(ui::colour(dirty ? ui::Colour::Warn : ui::Colour::Muted));
    if (ui::iconButton(tb::DeviceFloppy, "uisave", "Save (Ctrl+S): write the changes into the pages' .rml files, as small edits; the rest of each file stays as it was.")) {
        std::string message;
        saveUi(&message);
        m_status = message;
        m_statusUntil = float(gui::time()) + 6.0f;
    }
    ui::popIconTint();
    gui::endDisabled();
    if (dirty) {
        gui::sameLine();
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "%d not saved", int(s.pending.size()));
    }
}

// ---------------------------------------------------------------- save

bool EditorModule::uiPagesUnsaved() const { return m_uiTab && !m_uiTab->pending.empty(); }

bool EditorModule::saveUi(std::string* message) {
    if (askOwnCopyFirst(message)) return false;
    if (!m_uiTab || m_uiTab->pending.empty()) {
        if (message) *message = "No UI changes to save.";
        return true;
    }
    UiTabState& s = *m_uiTab;
    std::map<std::string, std::string> files;
    int done = 0, failed = 0;
    std::string why;
    for (const UiTabState::Edit& e : s.pending) {
        if (e.file.empty()) {
            ++failed;
            why = "a page that has no file (made in code)";
            continue;
        }
        auto it = files.find(e.file);
        if (it == files.end()) it = files.emplace(e.file, readFile(e.file)).first;
        bool ok = false;
        switch (e.kind) {
        case UiTabState::Edit::Kind::Style: ok = rmlpatch::setStyle(it->second, e.id, e.prop, e.value); break;
        case UiTabState::Edit::Kind::Text: ok = rmlpatch::setInner(it->second, e.id, rmlpatch::escapeText(e.value)); break;
        case UiTabState::Edit::Kind::Child: ok = rmlpatch::appendChild(it->second, e.id, e.value); break;
        }
        if (ok) {
            ++done;
        } else {
            ++failed;
            why = "an element the file has no id=\"" + e.id + "\" for";
        }
    }
    for (const auto& [path, text] : files) {
        khy::isolation::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out) {
            if (message) *message = "Could not write " + path;
            return false;
        }
    }
    s.pending.clear();
    s.sourceFor = nullptr; // read the file again
    std::string msg = "Saved " + std::to_string(done) + " UI change" + (done == 1 ? "" : "s") + " to " + std::to_string(files.size()) + " file" +
                      (files.size() == 1 ? "" : "s");
    if (failed) msg += "; " + std::to_string(failed) + " not saved (" + why + ")";
    log::get(name())->info("{}", msg);
    m_status = msg; // the menu bar shows it for a few seconds, as Save does
    m_statusUntil = float(gui::time()) + 6.0f;
    if (message) *message = msg;
    return failed == 0;
}

// ---------------------------------------------------------------- the page

void EditorModule::uiTabPage(const glm::vec4& area) {
    if (!m_uiTab) m_uiTab = std::make_shared<UiTabState>();
    UiTabState& s = *m_uiTab;
    const float fs = gui::fontSize();
    auto* uiModule = m_app->getModule<UiModule>();
    const bool hasUi = uiModule && uiModule->running();
    const std::vector<ui::Document> docs = hasUi ? uiModule->documents() : std::vector<ui::Document>();
    if (s.picked && !alive(uiModule, s.picked)) s.picked = nullptr;
    // Pictures and tests: KHY_EDITOR_UI_PICK=<element id> picks it once it is open (<page>#@padded: one with padding).
    if (!s.picked && hasUi && !s.autoPicked) {
        if (const char* want = dev::env("KHY_EDITOR_UI_PICK"); want && *want) {
            // "<id>", or "<page>#<id>" for the id on one page only (climb_hud#hint: several pages have a #hint).
            const std::string w = want;
            const size_t hash = w.find('#');
            const std::string page = hash == std::string::npos ? std::string() : w.substr(0, hash);
            const std::string id = hash == std::string::npos ? w : w.substr(hash + 1);
            // "<page>#@padded": the first shown element on that page with padding or a margin, so the box model's bands show.
            auto padded = [](ui::Element root) -> ui::Element {
                std::vector<ui::Element> todo{ root };
                while (!todo.empty()) {
                    ui::Element e = todo.front();
                    todo.erase(todo.begin());
                    const float border = e.box(ui::Area::Border).width;
                    const bool shown = e.visible() && border > 1.0f;
                    if (shown && e != root &&
                        (e.box(ui::Area::Padding).width > e.box(ui::Area::Content).width + 0.5f || e.box(ui::Area::Margin).width > border + 0.5f))
                        return e;
                    for (size_t c = 0; shown && c < e.childCount(); ++c) todo.push_back(e.child(c));
                }
                return nullptr;
            };
            for (size_t d = 0; d < docs.size() && !s.picked; ++d)
                if (ui::Element found = (page.empty() || docLabel(docs[d]).find(page) != std::string::npos)
                                              ? (id == "@padded" ? padded(docs[d]) : docs[d].find(id)) : nullptr) {
                    s.picked = found;
                    s.reveal = true;
                    s.autoPicked = true;
                }
        } else {
            s.autoPicked = true;
        }
    }
    if (s.fieldsFor && s.fieldsFor != s.picked) s.fieldsFor = nullptr;
    const glm::vec4 view = uiTabViewport(area);
    // G760 (PC b302d76a4: after Ctrl+J closed the bottom panel the frame sat at y 370 while the UI's origin stayed at 214):
    // the game's area is the frame this page draws, set from it here, and the UI placed there at once (UiModule::followGameArea).
    if (uiModule && gui::displaySize().x > 0.0f && gui::displaySize().y > 0.0f) {
        const glm::uvec2 px = m_app->frameSize();
        const float sx = float(px.x) / gui::displaySize().x, sy = float(px.y) / gui::displaySize().y;
        const ScreenRect r{ std::round(view.x * sx), std::round(view.y * sy), std::round(view.z * sx), std::round(view.w * sy) };
        const std::optional<ScreenRect>& now = m_app->gameArea();
        if (!now || now->x != r.x || now->y != r.y || now->w != r.w || now->h != r.h) {
            m_sceneRect = r;
            m_app->setGameArea(r);
        }
        uiModule->followGameArea();
    }
    // The side columns grow with the panel (rule 1) between a readable minimum and a cap; the frame keeps the rest.
    const float left = std::floor(std::clamp(area.z * 0.22f, fs * 13.0f, fs * 22.0f)), right = std::floor(std::clamp(area.z * 0.26f, fs * 16.0f, fs * 26.0f));
    const glm::uvec2 frame = m_app->frameSize();
    // Context pixels -> ImGui points.
    const glm::vec2 toPts = frame.x > 0 && frame.y > 0 ? glm::vec2(gui::displaySize().x / float(frame.x), gui::displaySize().y / float(frame.y)) : glm::vec2(1.0f);
    const glm::vec2 origin = uiModule ? uiModule->frameOrigin() : glm::vec2(0.0f);
    const float dpRatio = uiModule ? uiModule->dpRatio() : 1.0f;
    auto boxOf = [&](ui::Element e, glm::vec2& lo, glm::vec2& hi) {
        const ui::Box box = e.box(ui::Area::Border);
        const glm::vec2 at = box.at(), size = box.size();
        lo = glm::vec2((at.x + origin.x) * toPts.x, (at.y + origin.y) * toPts.y);
        hi = glm::vec2((at.x + size.x + origin.x) * toPts.x, (at.y + size.y + origin.y) * toPts.y);
    };
    // What a picked element shows on the screen: its own box, or for a page (its body fills the screen) and an element with
    // no size of its own (the engine's crosshair is a 0 x 0 anchor with its bars inside) the box round everything drawn in
    // it. Picking the crosshair outlined the whole screen (Kees 2026-12-04); a browser's dev tools outline the drawn parts.
    auto shownBox = [&](ui::Element e, glm::vec2& lo, glm::vec2& hi) {
        boxOf(e, lo, hi);
        const bool empty = hi.x - lo.x < 1.0f || hi.y - lo.y < 1.0f;
        if (!empty && e.tag() != "body") return false;
        glm::vec2 ulo(1e30f), uhi(-1e30f);
        std::function<void(ui::Element)> grow = [&](ui::Element c) {
            for (size_t i = 0; i < c.childCount(); ++i) {
                ui::Element k = c.child(i);
                if (k.tag() == "#text" || !k.visible()) continue;
                glm::vec2 a, b;
                boxOf(k, a, b);
                if (b.x - a.x >= 1.0f && b.y - a.y >= 1.0f && k.tag() != "body" && (b.x - a.x) * (b.y - a.y) < (hi.x - lo.x) * (hi.y - lo.y) * 0.9f) {
                    ulo = glm::min(ulo, a);
                    uhi = glm::max(uhi, b);
                } else {
                    grow(k); // a wrapper as big as the page, or a 0 x 0 anchor: what it holds
                }
            }
        };
        grow(e);
        if (uhi.x < ulo.x) return false; // nothing drawn in it: its own box
        lo = ulo;
        hi = uhi;
        return true;
    };
    // G760 (PC 1bad4bd02: the guide card and its picked outline left the frame after Ctrl+J closed the bottom panel):
    // KHY_UI_TAB_TRACE=1 logs, each time it changes, where the frame is and where the page's layout puts the picked part.
    if (dev::env("KHY_UI_TAB_TRACE")) {
        static std::string last;
        glm::vec2 plo(0.0f), phi(0.0f);
        if (s.picked) boxOf(s.picked, plo, phi);
        char line[360];
        const std::optional<ScreenRect>& ga = m_app->gameArea();
        std::snprintf(line, sizeof line, "ui tab: frame %.0f,%.0f %.0fx%.0f pts, game %ux%u px, area %.0f,%.0f, ui origin %.0f,%.0f dp %.3f, picked %s %.0f,%.0f-%.0f,%.0f%s",
                      double(view.x), double(view.y), double(view.z), double(view.w), frame.x, frame.y, ga ? double(ga->x) : -1.0, ga ? double(ga->y) : -1.0,
                      double(origin.x), double(origin.y),
                      double(dpRatio), s.picked ? label(s.picked).c_str() : "-", double(plo.x), double(plo.y), double(phi.x), double(phi.y),
                      s.picked && !s.picked.visible() ? " (hidden)" : "");
        if (line != last) log::get(name())->info("{}", line);
        last = line;
    }
    // In front of the panels docked in the middle (as the Code and Graph pages are): with NoBringToFrontOnFocus a docked
    // tab there (Problems, which comes forward on a warning) drew over the UI page, see-through (cloud picture 6 Dec).
    const int colFlags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking |
                                      gui::WindowFlags::NoMove;
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Plum));

    // Changes: live now, saved later, one undo step each.
    auto docFile = [](ui::Element e) {
        ui::Document d = e.document();
        return d ? fileOf(d) : std::string();
    };
    auto setStyle = [this, &s, docFile](ui::Element e, const std::string& prop, const std::string& value, bool record) {
        const std::string before = localValue(e, prop.c_str());
        if (value.empty()) e.removeProperty(prop);
        else if (!e.setProperty(prop, value)) {
            s.note = "RmlUi did not take " + prop + ": " + value;
            return;
        }
        s.note.clear();
        if (!record) return;
        const std::string file = docFile(e), id = e.id();
        s.pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, value, {} });
        if (id.empty() && e != e.document()) s.note = "Shown now; Save needs the element to have an id in its file.";
        m_undo.push({ label(e) + ": " + prop,
                      [this, e, prop, before, file, id] {
                          if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                          if (before.empty()) e.removeProperty(prop);
                          else e.setProperty(prop, before);
                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, before, {} });
                      },
                      [this, e, prop, value, file, id] {
                          if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                          if (value.empty()) e.removeProperty(prop);
                          else e.setProperty(prop, value);
                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, value, {} });
                      } });
    };

    // ---- left: the pages and their elements
    gui::setNextWindowPos(glm::vec2(area.x, area.y));
    gui::setNextWindowSize(glm::vec2(left, area.w));
    if (gui::begin("##UiTree", nullptr, colFlags)) {
        // Layers: the pages from the front one down, each with its eye and to front / to back (task 75).
        if (!docs.empty()) {
            gui::setNextItemOpen(s.layersOpen, gui::Cond::Always);
            s.layersOpen = gui::collapsingHeader("Layers");
            ui::explain("Layers", "Which page is drawn over which: the top row is in front. The eye shows or hides a page; the arrows bring it to the "
                                  "front or send it to the back (ui::Page::toFront in code). Inside a page, z-index orders its elements (Box, on the right).");
            if (s.layersOpen) {
                ui::Document toFront = nullptr;
                ui::Document toBack = nullptr;
                for (size_t d = docs.size(); d-- > 0;) {
                    ui::Document doc = docs[d];
                    gui::pushId(doc.native());
                    // The name, then three small buttons at the right edge: eye, to front, to back.
                    const float btn = gui::frameHeight() * 0.8f, gap = gui::style().itemSpacing.x * 0.5f;
                    const float nameW = std::max(fs * 3.0f, gui::contentRegionAvail().x - 3.0f * (btn + gap));
                    // The name is cut with "..." before the buttons (it ran under the eye: 2026-11-23 picture).
                    const std::string name = docLabel(doc);
                    const glm::vec2 rowAt = gui::cursorScreenPos();
                    if (gui::selectable("##page", s.picked == doc, 0, glm::vec2(nameW, 0.0f))) s.picked = doc;
                    {
                        const std::string pageTip = name + ": a page of the game's UI. Click to pick it and change it in the Inspector; the "
                                                           "small buttons show or hide it and move it in front of or behind the others.";
                        ui::tip(pageTip.c_str());
                    }
                    {
                        gui::DrawList ndl = gui::windowDrawList();
                        ndl.pushClipRect(rowAt, glm::vec2(rowAt.x + nameW - fs * 0.2f, rowAt.y + gui::frameHeight()), true);
                        ndl.addText(rowAt,
                                    doc.visible() ? gui::colorU32(gui::StyleColor::Text) : ui::colour(ui::Colour::Muted), name.c_str());
                        ndl.popClipRect();
                    }
                    gui::DrawList ldl = gui::windowDrawList();
                    auto small = [&](const char* id, ui::Icon icon, bool lit, const char* tip) {
                        gui::sameLine(0.0f, gap);
                        const glm::vec2 at = gui::cursorScreenPos();
                        const bool hit = gui::invisibleButton(id, glm::vec2(btn, btn));
                        const bool hov = gui::isItemHovered();
                        if (hov) ldl.addRectFilled(at, glm::vec2(at.x + btn, at.y + btn), ui::colour(ui::Colour::Violet), fs * 0.2f);
                        const glm::vec2 ts = gui::calcTextSize(ui::utf8(icon).s);
                        ldl.addText(glm::vec2(at.x + (btn - ts.x) * 0.5f, at.y + (btn - ts.y) * 0.5f), ui::iconColour(ui::colour(lit ? ui::Colour::Lilac : ui::Colour::Muted)),
                                     ui::utf8(icon).s);
                        ui::tip(tip);
                        return hit;
                    };
                    if (small("eye", doc.visible() ? tb::Eye : tb::EyeOff, doc.visible(), "Show or hide this page in the game, as ui.show and ui.hide do from a script.")) {
                        if (doc.visible()) doc.hide();
                        else doc.show(true);
                    }
                    if (small("front", tb::ArrowUp, true, "Bring this page to the front: it draws over the other pages.")) toFront = doc;
                    if (small("back", tb::ArrowDown, true, "Send this page to the back: the other pages draw over it.")) toBack = doc;
                    gui::popId();
                }
                if (toFront) toFront.toFront();
                if (toBack) toBack.toBack();
                gui::separator();
            }
        }
        ui::heading(tb::Hierarchy2, "Pages");
        ui::explain("Pages", "Every RmlUi page the game has open (a menu, the HUD, a script's card) and the elements it is built from. Click one to pick it.");
        if (!hasUi) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("This game has no UI module (khy::UiModule), so it has no RmlUi pages.");
            gui::popTextWrapPos();
        } else {
            std::set<ui::Element> openTo;
            if (s.reveal && s.picked)
                for (ui::Element p = s.picked.parent(); p; p = p.parent()) openTo.insert(p);
            int rows = 0;
            std::function<void(ui::Element)> node = [&](ui::Element e) {
                if (e.tag() == "#text" || ++rows > 3000) return;
                bool kids = false;
                for (size_t i = 0; i < e.childCount() && !kids; ++i) kids = e.child(i).tag() != "#text";
                int f = gui::TreeNodeFlags::OpenOnArrow | gui::TreeNodeFlags::SpanAvailWidth | (kids ? 0 : gui::TreeNodeFlags::Leaf);
                if (e == s.picked) f |= gui::TreeNodeFlags::Selected;
                if (openTo.count(e)) gui::setNextItemOpen(true);
                const bool visible = e.visible();
                if (!visible) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Muted));
                const bool open = gui::treeNodeEx(e.native(), f, "%s", label(e).c_str()); // rows draw their lines in node (child tree nodes)
                if (!visible) gui::popStyleColor();
                if (gui::isItemClicked() && !gui::isItemToggledOpen()) s.picked = e;
                if (e == s.picked && s.reveal) {
                    gui::setScrollHereY(0.5f);
                    s.reveal = false;
                }
                if (open) {
                    for (size_t i = 0; i < e.childCount(); ++i) node(e.child(i));
                    gui::treePop();
                }
            };
            for (size_t d = 0; d < docs.size(); ++d) {
                ui::Document doc = docs[d];
                gui::pushId(static_cast<int>(d));
                int f = gui::TreeNodeFlags::OpenOnArrow | gui::TreeNodeFlags::SpanAvailWidth | (doc == s.picked ? gui::TreeNodeFlags::Selected : 0);
                ui::icon(nf::SetiHtml, ui::colour(doc.visible() ? ui::Colour::Cyan : ui::Colour::Muted));
                gui::sameLine();
                if (openTo.count(doc)) gui::setNextItemOpen(true); // after the icon: any item takes the "next item" setting
                const bool open = gui::treeNodeEx("##doc", f, "%s", docLabel(doc).c_str()); // rows draw their lines in node (child tree nodes)
                if (gui::isItemClicked() && !gui::isItemToggledOpen()) s.picked = doc;
                {
                    const std::string where = fileOf(doc).empty()
                                                  ? (scriptOf(doc).empty() ? std::string("A page the game's code builds (it has no .rml file).")
                                                                           : std::string("A page a script opens with ui.open: its RML is in that script."))
                                                  : "The page from " + fileOf(doc) + ".";
                    const std::string tipText = where + " Click it to list its parts and pick one to change; the arrow opens it here.";
                    ui::tip(tipText.c_str());
                }
                if (open) {
                    for (size_t i = 0; i < doc.root().childCount(); ++i) node(doc.root().child(i));
                    gui::treePop();
                }
                gui::popId();
            }
            if (rows > 3000) gui::textDisabled("(more than 3000 elements: the rest are not listed)");
        }
    }
    gui::end();

    // ---- middle: the frame over the game, boxes, picking, handles
    gui::setNextWindowPos(glm::vec2(area.x + left, area.y));
    gui::setNextWindowSize(glm::vec2(area.z - left - right, area.w));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::srgb(0.07f, 0.06f, 0.1f));
    if (gui::begin("##UiFrame", nullptr, colFlags | gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse | gui::WindowFlags::NoBackground)) {
        gui::DrawList dl = gui::windowDrawList();
        const glm::vec2 lo(view.x, view.y), hi(view.x + view.z, view.y + view.w);
        // The space around the frame is the page's colour; inside, the game shows through.
        const glm::vec2 wlo(area.x + left, area.y), whi(area.x + area.z - right, area.y + area.w);
        const uint32_t around = ui::srgb(0.07f, 0.06f, 0.1f);
        dl.addRectFilled(wlo, glm::vec2(whi.x, lo.y), around);
        dl.addRectFilled(glm::vec2(wlo.x, hi.y), whi, around);
        dl.addRectFilled(glm::vec2(wlo.x, lo.y), glm::vec2(lo.x, hi.y), around);
        dl.addRectFilled(glm::vec2(hi.x, lo.y), glm::vec2(whi.x, hi.y), around);
        dl.addRect(glm::vec2(lo.x - 2.0f, lo.y - 2.0f), glm::vec2(hi.x + 2.0f, hi.y + 2.0f), ui::colour(ui::Colour::Lilac), fs * 0.3f, 2.0f);
        {
            const Preset& p = kPresets[s.preset];
            char size[96];
            if (p.w > 0.0f) std::snprintf(size, sizeof size, "%s, shown at %.0f%%", p.name, double(view.z / std::max(p.w, 1.0f) * 100.0f * gui::displayFramebufferScale().x));
            else std::snprintf(size, sizeof size, "%.0f x %.0f", double(view.z * gui::displayFramebufferScale().x), double(view.w * gui::displayFramebufferScale().y));
            dl.addText(glm::vec2(lo.x, lo.y - fs * 1.15f), ui::colour(ui::Colour::Muted), size);
        }
        gui::setCursorScreenPos(lo);
        gui::invisibleButton("##uiframe", glm::vec2(view.z, view.w), gui::ButtonFlags::MouseButtonLeft);
        // The frame itself: no tooltip under the mouse (the picked part's box and handles are there), but it is named and
        // explained for the mouse tests and Search Everything (readability crawl: a button with no words and no tooltip).
        uiprobe::noteName("The game's screen");
        uiprobe::noteTip("The game's screen with its pages on top: click a part of a page to pick it, then drag its box or "
                         "handles to move or size it. The Inspector shows the picked part's settings.");
        ui::hasTip(); // the element under the mouse and its page (below)
        const bool hovered = gui::isItemHovered();
        // Every visible element's box, smallest under the mouse found on the way.
        ui::Element under = nullptr;
        float underArea = 1e30f;
        if (hasUi) {
            dl.pushClipRect(lo, hi, true);
            std::function<void(ui::Element, int)> walk = [&](ui::Element e, int depth) {
                if (e.tag() == "#text" || !e.visible()) return;
                glm::vec2 a, b;
                boxOf(e, a, b);
                const bool hasArea = b.x - a.x >= 1.0f && b.y - a.y >= 1.0f;
                if (hasArea && depth > 0) {
                    if (s.boxes) dl.addRect(a, b, ui::colour(ui::Colour::Cyan, 0.28f));
                    if (hovered && gui::mousePos().x >= a.x && gui::mousePos().x < b.x && gui::mousePos().y >= a.y && gui::mousePos().y < b.y) {
                        const float sz = (b.x - a.x) * (b.y - a.y);
                        if (sz <= underArea) {
                            underArea = sz;
                            under = e;
                        }
                    }
                }
                for (size_t i = 0; i < e.childCount(); ++i) walk(e.child(i), depth + 1);
            };
            for (const ui::Document& d : docs)
                if (d.visible()) walk(d, 0);
            if (under && s.drag == 0) {
                glm::vec2 a, b;
                boxOf(under, a, b);
                dl.addRect(a, b, ui::colour(ui::Colour::Neon, 0.8f), 0.0f, 1.5f);
                gui::setTooltip("%s\n%s", label(under).c_str(), docLabel(under.document()).c_str());
            }
            // The pick: its box, a move grip (the box) and a size grip (bottom right).
            if (s.picked && s.picked.visible()) {
                glm::vec2 a, b;
                const bool drawnParts = shownBox(s.picked, a, b);
                if (s.boxModel && !drawnParts) {
                    // Margin, border, padding, content: each area as a band between it and the next one in, coloured as the
                    // browsers' dev tools colour them, so where the space around an element comes from is seen, not guessed.
                    auto areaOf = [&](ui::Area areaHere, glm::vec2& loHere, glm::vec2& hiHere) {
                        const ui::Box box = s.picked.box(areaHere);
                        const glm::vec2 at = box.at(), size = box.size();
                        loHere = glm::vec2((at.x + origin.x) * toPts.x, (at.y + origin.y) * toPts.y);
                        hiHere = glm::vec2((at.x + size.x + origin.x) * toPts.x, (at.y + size.y + origin.y) * toPts.y);
                    };
                    auto band = [&](const glm::vec2& olo, const glm::vec2& ohi, const glm::vec2& ilo, const glm::vec2& ihi, uint32_t col) {
                        dl.addRectFilled(olo, glm::vec2(ohi.x, ilo.y), col);
                        dl.addRectFilled(glm::vec2(olo.x, ihi.y), ohi, col);
                        dl.addRectFilled(glm::vec2(olo.x, ilo.y), glm::vec2(ilo.x, ihi.y), col);
                        dl.addRectFilled(glm::vec2(ihi.x, ilo.y), glm::vec2(ohi.x, ihi.y), col);
                    };
                    glm::vec2 m0, m1, b0, b1, p0, p1, c0, c1;
                    areaOf(ui::Area::Margin, m0, m1);
                    areaOf(ui::Area::Border, b0, b1);
                    areaOf(ui::Area::Padding, p0, p1);
                    areaOf(ui::Area::Content, c0, c1);
                    band(m0, m1, b0, b1, ui::srgb(0.98f, 0.65f, 0.30f, 0.45f)); // margin
                    band(b0, b1, p0, p1, ui::srgb(0.99f, 0.86f, 0.40f, 0.55f)); // border
                    band(p0, p1, c0, c1, ui::srgb(0.55f, 0.80f, 0.45f, 0.45f)); // padding
                    dl.addRectFilled(c0, c1, ui::srgb(0.45f, 0.65f, 0.90f, 0.35f)); // content
                }
                dl.addRect(a, b, ui::colour(ui::Colour::Orange), 0.0f, 2.0f);
                const float g = std::round(fs * 0.45f);
                const glm::vec2 grip(b.x - g, b.y - g);
                dl.addRectFilled(grip, glm::vec2(b.x + g * 0.3f, b.y + g * 0.3f), ui::colour(ui::Colour::Orange));
                const bool onGrip = gui::mousePos().x >= grip.x - 2.0f && gui::mousePos().y >= grip.y - 2.0f && gui::mousePos().x <= b.x + g && gui::mousePos().y <= b.y + g;
                const bool onBox = gui::mousePos().x >= a.x && gui::mousePos().x < b.x && gui::mousePos().y >= a.y && gui::mousePos().y < b.y;
                if (s.drag == 0 && hovered && gui::isMouseClicked(khy::MouseButton::Left) && (onGrip || (onBox && under == s.picked))) {
                    s.drag = onGrip ? 2 : 1;
                    s.dragFrom = gui::mousePos();
                    const glm::vec2 size = s.picked.box(ui::Area::Content).size();
                    ui::Element parent = s.picked.offsetParent();
                    const glm::vec2 at = s.picked.box(ui::Area::Border).at() -
                                             (parent ? parent.box(ui::Area::Padding).at() : glm::vec2(0.0f, 0.0f));
                    s.dragStart = glm::vec4(at.x, at.y, size.x, size.y) / std::max(dpRatio, 0.01f);
                    const char* props[4] = { "left", "top", "width", "height" };
                    for (int k = 0; k < 4; ++k) s.dragOld[k] = localValue(s.picked, props[k]);
                    if (s.drag == 1 && localValue(s.picked, "position").empty() && s.picked.property("position") == "static")
                        setStyle(s.picked, "position", "absolute", true);
                }
                if (onGrip && s.drag == 0) gui::setMouseCursor(gui::Cursor::ResizeNWSE);
            }
            dl.popClipRect();
        }
        // Drag: px of the screen -> dp of the page.
        if (s.drag != 0 && s.picked) {
            const glm::vec2 moved((gui::mousePos().x - s.dragFrom.x) / toPts.x / std::max(dpRatio, 0.01f), (gui::mousePos().y - s.dragFrom.y) / toPts.y / std::max(dpRatio, 0.01f));
            auto snap = [&](float v) { return m_prefs.snap != gui::keyCtrl() ? std::round(v / 4.0f) * 4.0f : std::round(v); };
            char buf[32];
            if (s.drag == 1) {
                std::snprintf(buf, sizeof buf, "%.0fdp", double(snap(s.dragStart.x + moved.x)));
                s.picked.setProperty("left", buf);
                std::snprintf(buf, sizeof buf, "%.0fdp", double(snap(s.dragStart.y + moved.y)));
                s.picked.setProperty("top", buf);
            } else {
                std::snprintf(buf, sizeof buf, "%.0fdp", double(std::max(4.0f, snap(s.dragStart.z + moved.x))));
                s.picked.setProperty("width", buf);
                std::snprintf(buf, sizeof buf, "%.0fdp", double(std::max(4.0f, snap(s.dragStart.w + moved.y))));
                s.picked.setProperty("height", buf);
            }
            if (!gui::isMouseDown(khy::MouseButton::Left)) {
                // One undo step for the drag, saved as plain style changes.
                ui::Element e = s.picked;
                const int first = s.drag == 1 ? 0 : 2;
                const char* props[4] = { "left", "top", "width", "height" };
                std::string after[4];
                for (int k = 0; k < 4; ++k) after[k] = localValue(e, props[k]);
                const std::string file = docFile(e), id = e.id();
                for (int k = first; k < first + 2; ++k) s.pending.push_back({ UiTabState::Edit::Kind::Style, file, id, props[k], after[k], {} });
                if (id.empty()) s.note = "Moved now; Save needs the element to have an id in its file.";
                std::string before[4];
                for (int k = 0; k < 4; ++k) before[k] = s.dragOld[k];
                auto apply = [this, e, first, file, id](const std::string* values) {
                    if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                    const char* names[4] = { "left", "top", "width", "height" };
                    for (int k = first; k < first + 2; ++k) {
                        if (values[k].empty()) e.removeProperty(names[k]);
                        else e.setProperty(names[k], values[k]);
                        m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Style, file, id, names[k], values[k], {} });
                    }
                };
                m_undo.push({ label(e) + (s.drag == 1 ? ": move" : ": size"),
                              [apply, b0 = before[0], b1 = before[1], b2 = before[2], b3 = before[3]] {
                                  const std::string v[4] = { b0, b1, b2, b3 };
                                  apply(v);
                              },
                              [apply, a0 = after[0], a1 = after[1], a2 = after[2], a3 = after[3]] {
                                  const std::string v[4] = { a0, a1, a2, a3 };
                                  apply(v);
                              } });
                s.drag = 0;
                s.fieldsFor = nullptr; // refill the fields
            }
        } else if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
            s.picked = under;
            s.reveal = under != nullptr;
        }
        if (hasUi && docs.empty())
            dl.addText(glm::vec2(lo.x + fs, lo.y + fs), ui::colour(ui::Colour::Muted), "No pages open: add one from the palette, or a script opens one with ui.load.");
    }
    gui::end();
    gui::popStyleColor();
    gui::popStyleVar();

    // ---- right: the pick's text, styles, palette and source
    gui::setNextWindowPos(glm::vec2(area.x + area.z - right, area.y));
    gui::setNextWindowSize(glm::vec2(right, area.w));
    if (gui::begin("##UiProps", nullptr, colFlags)) {
        ui::Element e = s.picked;
        if (!e) {
            ui::heading(tb::InfoCircle, "UI");
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("Click an element in the frame or in Pages. A page is RML (like HTML: the elements), styled by RCSS (like CSS: sizes, "
                                "colours, places) and filled by the game's Lua (ui.text, ui.set, hook UiClick) or C++.");
            gui::popTextWrapPos();
        } else {
            ui::Document doc = e.document();
            ui::pushFont(ui::font(ui::Font::Heading));
            gui::textUnformatted(label(e).c_str());
            gui::popFont();
            if (doc) gui::textDisabled("in %s", docLabel(doc).c_str());
            // Text, style and Add scroll in the upper part; Source keeps the lower part, always
            // in view (it fell below the fold on a 1080p window, 158-12 PC picture).
            // G760: a short column (the bottom panel open) left the Style list one row high under the box model; Source
            // keeps its heading, Edit and a few lines, the rest goes to the upper part.
            const float tall = gui::contentRegionAvail().y;
            gui::beginChild("##uiedit", glm::vec2(0.0f, std::floor(std::max(tall * 0.58f, tall - fs * 7.5f))), gui::ChildFlags::None);
            if (!e.classes().empty()) {
                gui::textDisabled("Classes");
                gui::sameLine(fs * 5.5f);
                gui::textWrapped("%s", e.classes().c_str());
                ui::explain("Classes", "The style groups it is in (class=\"...\"): the page's RCSS styles each class once for every element in it.");
            }
            // The box model as numbers (dp), nested as the dev tools draw it: margin, border, padding round the content.
            if (e != doc) {
                gui::spacing();
                ui::heading(tb::BoxModel2, "Box");
                ui::explain("Box", "Where its space comes from, in dp: the margin (orange) keeps others away, the border (yellow) is drawn, the padding "
                                   "(green) keeps its content in, the content (blue) is its text or children. The frame shows the same colours.");
                auto edge = [&](float width) {
                    char buf[16];
                    std::snprintf(buf, sizeof buf, "%.0f", double(width / std::max(dpRatio, 0.01f)));
                    return std::string(buf);
                };
                const float w = gui::contentRegionAvail().x, rowH = gui::textLineHeight(), h = rowH * 9.5f;
                const glm::vec2 at = gui::cursorScreenPos();
                gui::DrawList dl = gui::windowDrawList();
                const uint32_t cols[4] = { ui::srgb(0.98f, 0.65f, 0.30f, 0.55f), ui::srgb(0.99f, 0.86f, 0.40f, 0.65f), ui::srgb(0.55f, 0.80f, 0.45f, 0.55f),
                                           ui::srgb(0.45f, 0.65f, 0.90f, 0.55f) };
                const char* names[3] = { "margin", "border", "padding" };
                const ui::Area areas[3] = { ui::Area::Margin, ui::Area::Border, ui::Area::Padding };
                const float stepX = w * 0.1f, stepY = rowH * 1.55f;
                const uint32_t ink = ui::srgb(0.08f, 0.06f, 0.1f);
                for (int k = 0; k < 4; ++k) {
                    const glm::vec2 lo(at.x + stepX * float(k), at.y + stepY * float(k)), hi(at.x + w - stepX * float(k), at.y + h - stepY * float(k));
                    dl.addRectFilled(lo, hi, cols[k]);
                    if (k == 3) {
                        const glm::vec2 c = e.box(ui::Area::Content).size();
                        char t[48];
                        std::snprintf(t, sizeof t, "%.0f x %.0f", double(c.x / std::max(dpRatio, 0.01f)), double(c.y / std::max(dpRatio, 0.01f)));
                        const glm::vec2 ts = gui::calcTextSize(t);
                        dl.addText(glm::vec2((lo.x + hi.x - ts.x) * 0.5f, (lo.y + hi.y - ts.y) * 0.5f), ink, t);
                        break;
                    }
                    dl.addText(glm::vec2(lo.x + 3.0f, lo.y + 1.0f), ink, names[k]);
                    const ui::Edges edges = e.edges(areas[k]);
                    const std::string top = edge(edges.top), bottom = edge(edges.bottom);
                    const std::string lft = edge(edges.left), rgt = edge(edges.right);
                    const float midX = (lo.x + hi.x) * 0.5f, midY = (lo.y + hi.y) * 0.5f;
                    dl.addText(glm::vec2(midX - gui::calcTextSize(top.c_str()).x * 0.5f, lo.y + 1.0f), ink, top.c_str());
                    dl.addText(glm::vec2(midX - gui::calcTextSize(bottom.c_str()).x * 0.5f, hi.y - rowH - 1.0f), ink, bottom.c_str());
                    dl.addText(glm::vec2(lo.x + 2.0f, midY - rowH * 0.5f), ink, lft.c_str());
                    dl.addText(glm::vec2(hi.x - gui::calcTextSize(rgt.c_str()).x - 2.0f, midY - rowH * 0.5f), ink, rgt.c_str());
                }
                gui::dummy(glm::vec2(w, h));
                if (const std::string z = e.property("z-index"); !z.empty())
                    gui::textDisabled("Layer (z-index): %s", z.c_str());
            }
            // Fill the fields from the element when the pick changes.
            if (s.fieldsFor != e) {
                s.fieldsFor = e;
                s.fields.clear();
                for (const char* p : kStyleProps) {
                    const std::string local = localValue(e, p);
                    s.fields[p] = !local.empty() ? local : e.property(p);
                }
                s.text = ownText(e);
            }
            const std::string file = doc ? fileOf(doc) : std::string();
            // Text.
            if (textOnly(e) && e != doc) {
                gui::spacing();
                ui::heading(tb::Quote, "Text");
                char buf[1024];
                std::snprintf(buf, sizeof buf, "%s", s.text.c_str());
                gui::setNextItemWidth(-1.0f);
                if (gui::inputTextMultiline("##uitext", buf, sizeof buf, glm::vec2(-1.0f, fs * 3.0f))) s.text = buf;
                if (gui::isItemDeactivatedAfterEdit()) {
                    const std::string before = ownText(e), after = s.text, id = e.id();
                    e.setMarkup(rmlpatch::escapeText(after));
                    s.pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                    if (id.empty()) s.note = "Shown now; Save needs the element to have an id in its file.";
                    m_undo.push({ label(e) + ": text",
                                  [this, e, before, file, id] {
                                      if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                                      e.setMarkup(rmlpatch::escapeText(before));
                                      m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, before, {} });
                                      m_uiTab->fieldsFor = nullptr;
                                  },
                                  [this, e, after, file, id] {
                                      if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                                      e.setMarkup(rmlpatch::escapeText(after));
                                      m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                                      m_uiTab->fieldsFor = nullptr;
                                  } });
                }
                ui::explain("Text", "What it says. Scripts change it with ui.text(doc, id, \"...\"); a script's value wins while the game runs.");
                // Values to show: the ones the page's code declared (ui::Page::declare), picked, never typed (task 75).
                const std::string model = modelOf(e);
                std::vector<ui::PageValue> values;
                for (ui::PageValue& v : ui::pageValues())
                    if (!model.empty() && v.model == model) values.push_back(std::move(v));
                gui::spacing();
                ui::heading(tb::Variable, "Show a value");
                ui::explain("Show a value", "The values this page's code gives it (ui::Page::declare). Click one to show it here: {{name}} goes into the text, and "
                                            "the page keeps it up to date while the game runs. Save writes it into the .rml.");
                if (model.empty()) gui::textDisabled("This page has no data-model: its values come from scripts (ui.text).");
                else if (values.empty()) gui::textDisabled("The page \"%s\" declares no values yet.", model.c_str());
                for (const ui::PageValue& v : values) {
                    gui::pushId(v.name.c_str());
                    const bool list = v.value.kind() == ui::Value::Kind::List || v.value.kind() == ui::Value::Kind::Object;
                    gui::beginDisabled(list);
                    const std::string row = v.name + "   " + valueText(v.value);
                    if (gui::selectable(row.c_str())) {
                        const std::string before = ownText(e), after = before + "{{" + v.name + "}}", id = e.id();
                        e.setMarkup(rmlpatch::escapeText(after));
                        s.pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                        if (id.empty()) s.note = "Shown now; Save needs the element to have an id in its file.";
                        s.fieldsFor = nullptr;
                        m_undo.push({ label(e) + ": show " + v.name,
                                      [this, e, before, file, id] {
                                          if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                                          e.setMarkup(rmlpatch::escapeText(before));
                                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, before, {} });
                                          m_uiTab->fieldsFor = nullptr;
                                      },
                                      [this, e, after, file, id] {
                                          if (!m_uiTab || !alive(m_app->getModule<UiModule>(), e)) return;
                                          e.setMarkup(rmlpatch::escapeText(after));
                                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                                          m_uiTab->fieldsFor = nullptr;
                                      } });
                    }
                    gui::endDisabled();
                    if (list) ui::tip("A list or a group of fields: show it with data-for on an element in the .rml (one row per item).");
                    gui::popId();
                }
            }
            // Styles.
            gui::spacing();
            ui::heading(tb::Palette, "Style");
            ui::explain("Style", "How it looks and where it sits (RCSS). Bold names are set on this element itself; the others come from the page's "
                                 "style sheet. Type a value and press Enter; empty takes this element's own value out.");
            if (gui::beginTable("##uistyle", 2, gui::TableFlags::SizingStretchProp)) {
                gui::tableSetupColumn("name", gui::TableColumnFlags::WidthFixed, fs * 8.5f);
                gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch);
                for (size_t i = 0; i < std::size(kStyleProps); ++i) {
                    const char* p = kStyleProps[i];
                    gui::tableNextRow();
                    gui::tableNextColumn();
                    const bool own = !localValue(e, p).empty();
                    if (own) gui::textUnformatted(p);
                    else gui::textDisabled("%s", p);
                    ui::tip(kStyleTips[i]);
                    gui::tableNextColumn();
                    char buf[128];
                    std::snprintf(buf, sizeof buf, "%s", s.fields[p].c_str());
                    gui::setNextItemWidth(-1.0f);
                    gui::pushId(p);
                    float number = 0.0f;
                    std::string unit;
                    const bool isNumber = numericStyle(p) && (s.fields[p].empty() || rmlpatch::styleNumber(s.fields[p], &number, &unit));
                    if (const StyleChoices* choices = choicesOf(p)) {
                        // A fixed set: a list to pick from, "(not set)" first (takes this element's own value out).
                        const std::string& now = s.fields[p];
                        const char* shown = now.empty() ? "(not set)" : now.c_str();
                        if (gui::beginCombo("##v", shown)) {
                            if (gui::selectable("(not set)", now.empty())) {
                                setStyle(e, p, "", true);
                                s.fieldsFor = nullptr;
                            }
                            for (const char* v : choices->values)
                                if (gui::selectable(v, now == v)) {
                                    setStyle(e, p, v, true);
                                    s.fieldsFor = nullptr;
                                }
                            gui::endCombo();
                        }
                    } else if (isNumber) {
                        // A number: drag it (live), double-click to type it; the unit stays (dp when there was none yet).
                        const bool plain = std::string_view(p) == "opacity" || std::string_view(p) == "z-index";
                        if (s.fields[p].empty()) unit = plain ? "" : "dp";
                        const float speed = std::string_view(p) == "opacity" ? 0.01f : std::string_view(p) == "z-index" ? 0.2f : 0.5f;
                        const std::string fmt = s.fields[p].empty() ? std::string("(not set)")
                                                                    : std::string(std::string_view(p) == "opacity" ? "%.2f" : std::string_view(p) == "z-index" ? "%.0f" : "%.1f") +
                                                                          (unit.empty() ? "" : " " + (unit == "%" ? std::string("%%") : unit));
                        auto text = [&](float v) {
                            char t[64];
                            if (std::string_view(p) == "z-index") std::snprintf(t, sizeof t, "%d", int(std::lround(v)));
                            else std::snprintf(t, sizeof t, "%g%s", double(std::round(v * 100.0f) / 100.0f), unit.c_str());
                            return std::string(t);
                        };
                        if (gui::dragFloat("##v", &number, speed, std::string_view(p) == "opacity" ? 0.0f : 0.0f, std::string_view(p) == "opacity" ? 1.0f : 0.0f, fmt.c_str())) {
                            s.fields[p] = text(number);
                            setStyle(e, p, s.fields[p], false); // live; one undo step when it is let go
                        }
                        if (gui::isItemActivated()) s.dragBefore = localValue(e, p);
                        if (gui::isItemDeactivatedAfterEdit()) {
                            const std::string after = s.fields[p];
                            setStyle(e, p, s.dragBefore, false); // back to where the drag began, so the undo step holds both ends
                            setStyle(e, p, after, true);
                            s.fieldsFor = nullptr;
                        }
                        ui::tip("Drag to change it, double-click to type it. Right-click takes this element's own value out.");
                        if (gui::isItemClicked(MouseButton::Right)) {
                            setStyle(e, p, "", true);
                            s.fieldsFor = nullptr;
                        }
                    } else if (gui::inputText("##v", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue)) {
                        s.fields[p] = buf;
                        setStyle(e, p, buf, true);
                        s.fieldsFor = nullptr;
                    } else if (gui::isItemEdited()) {
                        s.fields[p] = buf;
                    }
                    gui::popId();
                }
                gui::endTable();
            }
            {
                const glm::vec2 size = e.box(ui::Area::Border).size();
                if (!e.visible()) // hidden (it or a parent): no box to measure, not a 0 x 0 one (G600)
                    gui::textDisabled("Box now: hidden (not shown)");
                else
                    gui::textDisabled("Box now: %s x %s", dp(size.x, dpRatio).c_str(), dp(size.y, dpRatio).c_str());
                ui::explain("Box now", "Its size on this screen, in dp (1 dp is a pixel on a 1080-high screen; the UI scales with the screen).");
            }
            // Palette.
            gui::spacing();
            ui::heading(tb::Plus, "Add");
            ui::explain("Add", "Put a new element inside the picked one (or beside it, when it can't hold others). It gets an id, so Save can write it and "
                               "scripts can reach it.");
            ui::Element parent = containerTag(e.tag()) ? e : e.parent();
            for (size_t i = 0; i < std::size(kPalette); ++i) {
                const NewElement& n = kPalette[i];
                if (i % 3 != 0) gui::sameLine();
                if (ui::button(n.icon, n.label, n.why) && parent && doc) {
                    char id[48];
                    std::string base = n.label;
                    for (char& c : base) c = char(std::tolower(static_cast<unsigned char>(c)));
                    do {
                        std::snprintf(id, sizeof id, "new-%s-%d", base.c_str(), s.nextId++);
                    } while (doc.find(id));
                    ui::Element added = parent.add(n.tag);
                    ui::Element made = added;
                    made.setId(id);
                    made.setAttribute("style", std::string(n.style));
                    if (n.tag == std::string("img")) made.setAttribute("src", std::string(""));
                    if (*n.inner) made.setMarkup(n.inner);
                    std::string rml = std::string("<") + n.tag + " id=\"" + id + "\" style=\"" + n.style + "\"";
                    rml += *n.inner ? std::string(">") + n.inner + "</" + n.tag + ">" : std::string("/>");
                    const std::string parentId = parent == doc ? std::string() : parent.id();
                    if (parent != doc && parentId.empty()) s.note = "Added now; Save needs its parent to have an id in the file (or add it to the page itself).";
                    s.pending.push_back({ UiTabState::Edit::Kind::Child, file, parentId, {}, rml, id });
                    const std::string childId = id;
                    m_undo.push({ std::string("add ") + n.label,
                                  [this, added, childId] {
                                      if (!m_uiTab) return;
                                      auto& p = m_uiTab->pending;
                                      p.erase(std::remove_if(p.begin(), p.end(), [&](const UiTabState::Edit& x) { return x.childId == childId; }), p.end());
                                      if (alive(m_app->getModule<UiModule>(), added) && added.parent()) {
                                          if (m_uiTab->picked == added) m_uiTab->picked = added.parent();
                                          added.parent().remove(added);
                                      }
                                  },
                                  {} });
                    s.picked = added;
                    s.reveal = true;
                }
            }
            if (!s.note.empty()) {
                gui::pushTextWrapPos(0.0f);
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "%s", s.note.c_str());
                gui::popTextWrapPos();
            }
            gui::endChild();
            // Source: the file (or the script that opened the page) with the element's line lit.
            gui::separator();
            ui::heading(tb::FileCode, "Source");
            std::string src = file;
            if (src.empty() && doc) src = scriptOf(doc);
            const bool engineMade = src.empty() && doc;
            if (engineMade) src = engineSourceOf(doc);
            if (s.sourceFor != e) {
                s.sourceFor = e;
                s.sourceFile = src;
                s.sourceEngine = engineMade && !src.empty();
                s.sourceLines.clear();
                s.sourceLine = 0;
                if (!src.empty()) {
                    const std::string text = readFile(src);
                    std::stringstream ss(text);
                    for (std::string line; std::getline(ss, line);) s.sourceLines.push_back(line);
                    rmlpatch::Found f;
                    if (rmlpatch::find(text, e.id(), f) && (!e.id().empty() || e == doc)) s.sourceLine = f.line;
                }
                s.sourceScroll = true;
            }
            if (s.sourceFile.empty()) {
                gui::pushTextWrapPos(0.0f);
                gui::textDisabled("Made in the engine's C++ (ui::Page::loadText), and this install has no engine source to show it from.");
                gui::popTextWrapPos();
            } else {
                // G545 (Kees 10 Dec: "I cannot edit it"): the Code view edits it, with colours, problems and undo.
                if (s.sourceEngine) {
                    // The engine's own page: its markup is a string in C++, read here, changed in the engine (G600).
                    if (ui::button(tb::Code, "Open##uisrc", "Opens the engine's C++ that holds this page's markup in the Code view at the element's line, "
                                                         "read only: the page is the engine's, built with it."))
                        showCodeReadOnlyAt(s.sourceFile, std::max(1, s.sourceLine));
                } else if (ui::button(tb::FilePencil, "Edit##uisrc", "Opens the file in the Code view at the element's line: type there and Save (Ctrl+S); "
                                                                 "the page here reloads with it."))
                    showCodeAt(s.sourceFile, std::max(1, s.sourceLine), 0);
                gui::sameLine();
                gui::alignTextToFramePadding();
                gui::textDisabled("%s%s", std::filesystem::path(s.sourceFile).filename().string().c_str(), s.sourceLine ? (":" + std::to_string(s.sourceLine)).c_str() : "");
                ui::explain("Source", (s.sourceFile + ": the file the page comes from, the element's line lit (found by its id), in the Code view's "
                                       "colours. Edit opens it in the Code view at that line, to type in; or change things here and Save.").c_str());
                gui::pushStyleColor(gui::StyleColor::ChildBg, ui::srgb(0.024f, 0.022f, 0.034f));
                gui::beginChild("##uisrc", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders, gui::WindowFlags::HorizontalScrollbar);
                ui::pushFont(ui::font(ui::Font::Code));
                for (size_t i = 0; i < s.sourceLines.size(); ++i) {
                    const bool lit = int(i) + 1 == s.sourceLine;
                    if (lit) {
                        const glm::vec2 p = gui::cursorScreenPos();
                        gui::windowDrawList().addRectFilled(p, glm::vec2(p.x + gui::contentRegionAvail().x + 4000.0f, p.y + gui::textLineHeight()),
                                                                  ui::colour(ui::Colour::Violet, 0.55f));
                        if (s.sourceScroll) gui::setScrollHereY(0.3f);
                    }
                    gui::textColored(gui::toVec4(ui::srgb(0.45f, 0.43f, 0.52f)), "%4d", int(i) + 1);
                    gui::sameLine();
                    static std::vector<std::string> one(1);
                    one[0] = s.sourceLines[i];
                    codeLines(s.sourceFile, one); // in the Code view's colours (G545): tags, names, strings each their own
                }
                if (s.sourceLine == 0 && s.sourceScroll) gui::setScrollY(0.0f);
                s.sourceScroll = false;
                gui::popFont();
                gui::endChild();
                gui::popStyleColor();
            }
        }
    }
    gui::end();
    gui::popStyleColor();
    gui::popStyleVar();
}

} // namespace khy
