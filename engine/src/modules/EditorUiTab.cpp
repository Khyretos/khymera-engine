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
// small edits (kke/RmlPatch.h), so the files stay as their author wrote them.
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/RmlPatch.h"
#include "kke/UiProfile.h"
#include "kke/ui/Page.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/UiModule.h"

#include <RmlUi/Core/Box.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Property.h>
#include "kke/Gui.h"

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

namespace kke {

namespace nf = ui::icons::nf;

struct UiTabState {
    Rml::Element* picked = nullptr;
    bool reveal = false;  // open the tree down to the pick (picked in the frame)
    int preset = 1;       // kPresets
    bool boxes = true;    // outline every visible element
    bool boxModel = true; // the pick's margin, border, padding and content as coloured bands (task 75, like a browser's dev tools)
    int profile = 0;      // kProfiles: 0 as the game runs, else a kind of screen to preview
    UiProfile gameProfile = UiProfile::Desktop; // the game's own, put back when the preview ends
    bool layersOpen = true;
    bool gameUi = true;   // UiModule::setHidden(!gameUi)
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
    Rml::Element* fieldsFor = nullptr;
    std::map<std::string, std::string> fields;
    std::string text;
    // The source view.
    std::string sourceFile;
    std::vector<std::string> sourceLines;
    int sourceLine = 0;
    Rml::Element* sourceFor = nullptr;
    bool sourceScroll = false;
    int nextId = 1;
    std::string note;
    bool autoPicked = false; // KKE_EDITOR_UI_PICK done
    bool screenRead = false; // KKE_EDITOR_UI_SCREEN read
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

// The kinds of screen the UI can be previewed for (Application::setUiProfile): the body classes kke-phone, kke-desktop,
// kke-console and the safe margin follow.
struct ProfileChoice {
    const char* name;
    UiProfile profile;
    const char* why;
};
constexpr ProfileChoice kProfiles[] = {
    { "As the game runs", UiProfile::Desktop, "The kind of screen this computer is (KKE_UI_PROFILE overrides it)." },
    { "Desktop", UiProfile::Desktop, "A PC monitor with mouse and keys: body class kke-desktop, no margin." },
    { "Phone", UiProfile::Phone, "A phone: body class kke-phone, 2.5% kept free on each side for the notch and rounded corners." },
    { "Console / TV", UiProfile::Console, "A TV or a handheld played with a pad: body class kke-console, 5% kept free (the TV's title-safe area)." },
};

// The page's data model: the data-model attribute on the element or one it is inside ("" when none).
std::string modelOf(Rml::Element* e) {
    for (; e; e = e->GetParentNode())
        if (const Rml::Variant* v = e->GetAttribute("data-model")) return v->Get<Rml::String>();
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
    { "Panel", nf::CodLayout, "div", "position: absolute; left: 24dp; top: 24dp; width: 240dp; height: 140dp; background-color: #1e1830cc; border-top-left-radius: 8dp;", "",
      "A box to hold other elements: a HUD corner, a dialog, a card." },
    { "Label", nf::CodSymbolString, "div", "position: absolute; left: 24dp; top: 24dp; color: #ffffff; font-size: 20dp;", "Label",
      "A line of text. Scripts change it with ui.text(doc, id, text)." },
    { "Button", nf::CodDebugStart, "button", "position: absolute; left: 24dp; top: 24dp; width: 160dp; height: 44dp; color: #ffffff; background-color: #6b4fd8; text-align: center;",
      "Button", "Something to press. Scripts hear it with hook.Add(\"UiClick\", ...) and its id." },
    { "Bar", nf::CodGraphLine, "progress", "position: absolute; left: 24dp; top: 24dp; width: 220dp; height: 16dp; background-color: #00000088;", "",
      "A health, stamina or loading bar; its value (0..1) is set with ui.set(doc, id, \"value\", 0.5)." },
    { "Image", nf::CodFileMedia, "img", "position: absolute; left: 24dp; top: 24dp; width: 64dp; height: 64dp;", "",
      "A picture (src= a file next to the page). Set its src in the source view or the file." },
    { "List", nf::CodListUnordered, "div", "position: absolute; left: 24dp; top: 24dp; width: 220dp; color: #ffffff; font-size: 18dp;",
      "<div>First</div><div>Second</div><div>Third</div>", "A column of rows: an inventory, a score table, a menu." },
};

bool containerTag(const std::string& tag) {
    return tag != "img" && tag != "progress" && tag != "input" && tag != "textarea" && tag != "select" && tag != "br" && tag != "#text";
}

bool alive(Rml::Element* root, const Rml::Element* e) {
    if (root == e) return true;
    for (int i = 0; i < root->GetNumChildren(); ++i)
        if (alive(root->GetChild(i), e)) return true;
    return false;
}

bool alive(Rml::Context* ctx, const Rml::Element* e) {
    if (!ctx || !e) return false;
    for (int d = 0; d < ctx->GetNumDocuments(); ++d)
        if (alive(ctx->GetDocument(d), e)) return true;
    return false;
}

bool textOnly(Rml::Element* e) {
    for (int i = 0; i < e->GetNumChildren(); ++i)
        if (e->GetChild(i)->GetTagName() != "#text") return false;
    return true;
}

std::string ownText(Rml::Element* e) {
    std::string out;
    for (int i = 0; i < e->GetNumChildren(); ++i)
        if (auto* t = dynamic_cast<Rml::ElementText*>(e->GetChild(i))) out += t->GetText();
    return out;
}

std::string label(Rml::Element* e) {
    std::string s = e->GetTagName();
    if (!e->GetId().empty()) s += "#" + e->GetId();
    const std::string classes = e->GetClassNames();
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

std::string fileOf(Rml::ElementDocument* doc) {
    std::string url = doc->GetSourceURL();
    std::error_code ec;
    if (!url.empty() && std::filesystem::is_regular_file(url, ec)) return url;
    return {};
}

std::string scriptOf(Rml::ElementDocument* doc) { return doc->GetAttribute<Rml::String>("data-kke-script", ""); }

std::string docLabel(Rml::ElementDocument* doc) {
    const std::string url = doc->GetSourceURL();
    const std::string script = scriptOf(doc);
    std::string name = url.empty() ? std::string("page") : std::filesystem::path(url).filename().string();
    if (!script.empty() && fileOf(doc).empty()) name = "ui.open in " + std::filesystem::path(script).filename().string();
    if (!doc->IsVisible()) name += "  (hidden)";
    return name;
}

std::string dp(float pixels, float ratio) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.0fdp", double(pixels / std::max(ratio, 0.01f)));
    return buf;
}

std::string localValue(Rml::Element* e, const char* prop) {
    const Rml::Property* p = e->GetLocalProperty(prop);
    return p ? p->ToString() : std::string();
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
    const float left = std::floor(std::min(fs * 13.0f, area.z * 0.2f)), right = std::floor(std::min(fs * 18.0f, area.z * 0.26f));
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
    // Pictures and tests: KKE_EDITOR_UI_SCREEN=<n> starts on the n-th screen of the list (0 fill, 4 phone upright).
    if (!s.screenRead) {
        s.screenRead = true;
        if (const char* v = dev::env("KKE_EDITOR_UI_SCREEN"); v && *v) s.preset = std::clamp(kke::toInt(v), 0, int(std::size(kPresets)) - 1);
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
    ui::explain("Kind of screen", "Lay the pages out as on a phone, a desktop or a TV: every page's body gets the class kke-phone, kke-desktop or "
                                  "kke-console (RCSS styles each), and the safe margin of that kind of screen. Lua reads it with ui.profile().");
    gui::sameLine();
    ui::toggle(nf::CodSymbolStructure, "##uiboxmodel", &s.boxModel,
               "Box model: show the picked element's margin (orange), border (yellow), padding (green) and content (blue), as a browser's dev tools do.");
    gui::sameLine();
    ui::toggle(nf::CodSymbolRuler, "##uiboxes", &s.boxes, "Outline every visible element: see how the page is built from boxes.");
    gui::sameLine();
    bool shown = gameUiShown();
    if (ui::toggle(nf::CodEye, "##uishown", &shown, "Show game UI: draw the game's pages over the game (here and in the Scene tab). Off: the game alone, to see what the UI covers."))
        setGameUiShown(shown);
    gui::sameLine();
    if (ui::iconButton(nf::CodRefresh, "uireload", "Reload styles: read every page's .rcss and <style> again (F5 in the game). Changes to the structure need Reload scripts or a restart."))
        if (auto* ui = m_app->getModule<UiModule>()) ui->reloadStyleSheets();
    gui::sameLine();
    if (ui::iconButton(nf::CodDebugRestart, "uiscripts", "Reload scripts: run the game's scripts again, which opens their pages again (ui.load, ui.open) from the files."))
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->reloadAll();
    gui::sameLine();
    const bool dirty = !s.pending.empty();
    gui::beginDisabled(!dirty);
    ui::pushIconTint(ui::colour(dirty ? ui::Colour::Warn : ui::Colour::Muted));
    if (ui::iconButton(nf::CodSave, "uisave", "Save (Ctrl+S): write the changes into the pages' .rml files, as small edits; the rest of each file stays as it was.")) {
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

bool EditorModule::saveUi(std::string* message) {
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
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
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
    Rml::Context* ctx = uiModule ? uiModule->context() : nullptr;
    if (s.picked && !alive(ctx, s.picked)) s.picked = nullptr;
    // Pictures and tests: KKE_EDITOR_UI_PICK=<element id> picks it once it is open (<page>#@padded: one with padding).
    if (!s.picked && ctx && !s.autoPicked) {
        if (const char* want = dev::env("KKE_EDITOR_UI_PICK"); want && *want) {
            // "<id>", or "<page>#<id>" for the id on one page only (climb_hud#hint: several pages have a #hint).
            const std::string w = want;
            const size_t hash = w.find('#');
            const std::string page = hash == std::string::npos ? std::string() : w.substr(0, hash);
            const std::string id = hash == std::string::npos ? w : w.substr(hash + 1);
            // "<page>#@padded": the first shown element on that page with padding or a margin, so the box model's bands show.
            auto padded = [](Rml::Element* root) -> Rml::Element* {
                std::vector<Rml::Element*> todo{ root };
                while (!todo.empty()) {
                    Rml::Element* e = todo.front();
                    todo.erase(todo.begin());
                    const Rml::Box& b = e->GetBox();
                    const bool shown = e->IsVisible() && b.GetSize(Rml::BoxArea::Border).x > 1.0f;
                    if (shown && e != root &&
                        (b.GetSize(Rml::BoxArea::Padding).x > b.GetSize(Rml::BoxArea::Content).x + 0.5f ||
                         b.GetSize(Rml::BoxArea::Margin).x > b.GetSize(Rml::BoxArea::Border).x + 0.5f))
                        return e;
                    for (int c = 0; shown && c < e->GetNumChildren(); ++c) todo.push_back(e->GetChild(c));
                }
                return nullptr;
            };
            for (int d = 0; d < ctx->GetNumDocuments() && !s.picked; ++d)
                if (Rml::Element* found = (page.empty() || docLabel(ctx->GetDocument(d)).find(page) != std::string::npos)
                                              ? (id == "@padded" ? padded(ctx->GetDocument(d)) : ctx->GetDocument(d)->GetElementById(id)) : nullptr) {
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
    const float left = std::floor(std::min(fs * 13.0f, area.z * 0.2f)), right = std::floor(std::min(fs * 18.0f, area.z * 0.26f));
    const glm::uvec2 frame = m_app->frameSize();
    // Context pixels -> ImGui points.
    const glm::vec2 toPts = frame.x > 0 && frame.y > 0 ? glm::vec2(gui::displaySize().x / float(frame.x), gui::displaySize().y / float(frame.y)) : glm::vec2(1.0f);
    const glm::vec2 origin = uiModule ? uiModule->frameOrigin() : glm::vec2(0.0f);
    const float dpRatio = uiModule ? uiModule->dpRatio() : 1.0f;
    auto boxOf = [&](Rml::Element* e, glm::vec2& lo, glm::vec2& hi) {
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
        lo = glm::vec2((at.x + origin.x) * toPts.x, (at.y + origin.y) * toPts.y);
        hi = glm::vec2((at.x + size.x + origin.x) * toPts.x, (at.y + size.y + origin.y) * toPts.y);
    };
    const int colFlags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking |
                                      gui::WindowFlags::NoMove | gui::WindowFlags::NoBringToFrontOnFocus;
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Plum));

    // Changes: live now, saved later, one undo step each.
    auto docFile = [](Rml::Element* e) {
        Rml::ElementDocument* d = e->GetOwnerDocument();
        return d ? fileOf(d) : std::string();
    };
    auto setStyle = [this, &s, docFile](Rml::Element* e, const std::string& prop, const std::string& value, bool record) {
        const std::string before = localValue(e, prop.c_str());
        if (value.empty()) e->RemoveProperty(prop);
        else if (!e->SetProperty(prop, value)) {
            s.note = "RmlUi did not take " + prop + ": " + value;
            return;
        }
        s.note.clear();
        if (!record) return;
        const std::string file = docFile(e), id = e->GetId();
        s.pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, value, {} });
        if (id.empty() && e != e->GetOwnerDocument()) s.note = "Shown now; Save needs the element to have an id in its file.";
        m_undo.push({ label(e) + ": " + prop,
                      [this, e, prop, before, file, id] {
                          if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                          if (before.empty()) e->RemoveProperty(prop);
                          else e->SetProperty(prop, before);
                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, before, {} });
                      },
                      [this, e, prop, value, file, id] {
                          if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                          if (value.empty()) e->RemoveProperty(prop);
                          else e->SetProperty(prop, value);
                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Style, file, id, prop, value, {} });
                      } });
    };

    // ---- left: the pages and their elements
    gui::setNextWindowPos(glm::vec2(area.x, area.y));
    gui::setNextWindowSize(glm::vec2(left, area.w));
    if (gui::begin("##UiTree", nullptr, colFlags)) {
        // Layers: the pages from the front one down, each with its eye and to front / to back (task 75).
        if (ctx && ctx->GetNumDocuments() > 0) {
            gui::setNextItemOpen(s.layersOpen, gui::Cond::Always);
            s.layersOpen = gui::collapsingHeader("Layers");
            ui::explain("Layers", "Which page is drawn over which: the top row is in front. The eye shows or hides a page; the arrows bring it to the "
                                  "front or send it to the back (ui::Page::toFront in code). Inside a page, z-index orders its elements (Box, on the right).");
            if (s.layersOpen) {
                Rml::ElementDocument* toFront = nullptr;
                Rml::ElementDocument* toBack = nullptr;
                for (int d = ctx->GetNumDocuments() - 1; d >= 0; --d) {
                    Rml::ElementDocument* doc = ctx->GetDocument(d);
                    gui::pushId(doc);
                    // The name, then three small buttons at the right edge: eye, to front, to back.
                    const float btn = gui::frameHeight() * 0.8f, gap = gui::style().itemSpacing.x * 0.5f;
                    const float nameW = std::max(fs * 3.0f, gui::contentRegionAvail().x - 3.0f * (btn + gap));
                    if (!doc->IsVisible()) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Muted));
                    if (gui::selectable(docLabel(doc).c_str(), s.picked == doc, 0, glm::vec2(nameW, 0.0f))) s.picked = doc;
                    if (!doc->IsVisible()) gui::popStyleColor();
                    ui::tip(docLabel(doc).c_str());
                    gui::DrawList ldl = gui::windowDrawList();
                    auto small = [&](const char* id, ui::Icon icon, bool lit, const char* tip) {
                        gui::sameLine(0.0f, gap);
                        const glm::vec2 at = gui::cursorScreenPos();
                        const bool hit = gui::invisibleButton(id, glm::vec2(btn, btn));
                        const bool hov = gui::isItemHovered();
                        if (hov) ldl.addRectFilled(at, glm::vec2(at.x + btn, at.y + btn), ui::colour(ui::Colour::Violet), fs * 0.2f);
                        const glm::vec2 ts = gui::calcTextSize(ui::utf8(icon).s);
                        ldl.addText(glm::vec2(at.x + (btn - ts.x) * 0.5f, at.y + (btn - ts.y) * 0.5f), ui::colour(lit ? ui::Colour::Lilac : ui::Colour::Muted),
                                     ui::utf8(icon).s);
                        ui::tip(tip);
                        return hit;
                    };
                    if (small("eye", doc->IsVisible() ? nf::CodEye : nf::CodEyeClosed, doc->IsVisible(), "Show or hide this page (as ui.show / ui.hide do).")) {
                        if (doc->IsVisible()) doc->Hide();
                        else doc->Show();
                    }
                    if (small("front", nf::CodArrowUp, true, "Bring this page to the front.")) toFront = doc;
                    if (small("back", nf::CodArrowDown, true, "Send this page to the back.")) toBack = doc;
                    gui::popId();
                }
                if (toFront) toFront->PullToFront();
                if (toBack) toBack->PushToBack();
                gui::separator();
            }
        }
        ui::heading(nf::CodTypeHierarchy, "Pages");
        ui::explain("Pages", "Every RmlUi page the game has open (a menu, the HUD, a script's card) and the elements it is built from. Click one to pick it.");
        if (!ctx) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("This game has no UI module (kke::UiModule), so it has no RmlUi pages.");
            gui::popTextWrapPos();
        } else {
            std::set<const Rml::Element*> openTo;
            if (s.reveal && s.picked)
                for (Rml::Element* p = s.picked->GetParentNode(); p; p = p->GetParentNode()) openTo.insert(p);
            int rows = 0;
            std::function<void(Rml::Element*)> node = [&](Rml::Element* e) {
                if (e->GetTagName() == "#text" || ++rows > 3000) return;
                bool kids = false;
                for (int i = 0; i < e->GetNumChildren() && !kids; ++i) kids = e->GetChild(i)->GetTagName() != "#text";
                int f = gui::TreeNodeFlags::OpenOnArrow | gui::TreeNodeFlags::SpanAvailWidth | (kids ? 0 : gui::TreeNodeFlags::Leaf);
                if (e == s.picked) f |= gui::TreeNodeFlags::Selected;
                if (openTo.count(e)) gui::setNextItemOpen(true);
                const bool visible = e->IsVisible(true);
                if (!visible) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Muted));
                const bool open = gui::treeNodeEx(static_cast<const void*>(e), f, "%s", label(e).c_str());
                if (!visible) gui::popStyleColor();
                if (gui::isItemClicked() && !gui::isItemToggledOpen()) s.picked = e;
                if (e == s.picked && s.reveal) {
                    gui::setScrollHereY(0.5f);
                    s.reveal = false;
                }
                if (open) {
                    for (int i = 0; i < e->GetNumChildren(); ++i) node(e->GetChild(i));
                    gui::treePop();
                }
            };
            for (int d = 0; d < ctx->GetNumDocuments(); ++d) {
                Rml::ElementDocument* doc = ctx->GetDocument(d);
                gui::pushId(d);
                int f = gui::TreeNodeFlags::OpenOnArrow | gui::TreeNodeFlags::SpanAvailWidth | (doc == s.picked ? gui::TreeNodeFlags::Selected : 0);
                ui::icon(nf::SetiHtml, ui::colour(doc->IsVisible() ? ui::Colour::Cyan : ui::Colour::Muted));
                gui::sameLine();
                if (openTo.count(doc)) gui::setNextItemOpen(true); // after the icon: any item takes the "next item" setting
                const bool open = gui::treeNodeEx("##doc", f, "%s", docLabel(doc).c_str());
                if (gui::isItemClicked() && !gui::isItemToggledOpen()) s.picked = doc;
                ui::tip(fileOf(doc).empty() ? (scriptOf(doc).empty() ? "A page made in code (no file)." : "Opened by a script with ui.open: its RML is in the script.")
                                            : fileOf(doc).c_str());
                if (open) {
                    for (int i = 0; i < doc->GetNumChildren(); ++i) node(doc->GetChild(i));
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
        ui::hasTip(); // the element under the mouse and its page (below)
        const bool hovered = gui::isItemHovered();
        // Every visible element's box, smallest under the mouse found on the way.
        Rml::Element* under = nullptr;
        float underArea = 1e30f;
        if (ctx) {
            dl.pushClipRect(lo, hi, true);
            std::function<void(Rml::Element*, int)> walk = [&](Rml::Element* e, int depth) {
                if (e->GetTagName() == "#text" || !e->IsVisible()) return;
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
                for (int i = 0; i < e->GetNumChildren(); ++i) walk(e->GetChild(i), depth + 1);
            };
            for (int d = 0; d < ctx->GetNumDocuments(); ++d)
                if (ctx->GetDocument(d)->IsVisible()) walk(ctx->GetDocument(d), 0);
            if (under && s.drag == 0) {
                glm::vec2 a, b;
                boxOf(under, a, b);
                dl.addRect(a, b, ui::colour(ui::Colour::Neon, 0.8f), 0.0f, 1.5f);
                gui::setTooltip("%s\n%s", label(under).c_str(), docLabel(under->GetOwnerDocument()).c_str());
            }
            // The pick: its box, a move grip (the box) and a size grip (bottom right).
            if (s.picked && s.picked->IsVisible(true)) {
                glm::vec2 a, b;
                boxOf(s.picked, a, b);
                if (s.boxModel) {
                    // Margin, border, padding, content: each area as a band between it and the next one in, coloured as the
                    // browsers' dev tools colour them, so where the space around an element comes from is seen, not guessed.
                    auto areaOf = [&](Rml::BoxArea area, glm::vec2& lo, glm::vec2& hi) {
                        const Rml::Vector2f at = s.picked->GetAbsoluteOffset(area);
                        const Rml::Vector2f size = s.picked->GetBox().GetSize(area);
                        lo = glm::vec2((at.x + origin.x) * toPts.x, (at.y + origin.y) * toPts.y);
                        hi = glm::vec2((at.x + size.x + origin.x) * toPts.x, (at.y + size.y + origin.y) * toPts.y);
                    };
                    auto band = [&](const glm::vec2& olo, const glm::vec2& ohi, const glm::vec2& ilo, const glm::vec2& ihi, uint32_t col) {
                        dl.addRectFilled(olo, glm::vec2(ohi.x, ilo.y), col);
                        dl.addRectFilled(glm::vec2(olo.x, ihi.y), ohi, col);
                        dl.addRectFilled(glm::vec2(olo.x, ilo.y), glm::vec2(ilo.x, ihi.y), col);
                        dl.addRectFilled(glm::vec2(ihi.x, ilo.y), glm::vec2(ohi.x, ihi.y), col);
                    };
                    glm::vec2 m0, m1, b0, b1, p0, p1, c0, c1;
                    areaOf(Rml::BoxArea::Margin, m0, m1);
                    areaOf(Rml::BoxArea::Border, b0, b1);
                    areaOf(Rml::BoxArea::Padding, p0, p1);
                    areaOf(Rml::BoxArea::Content, c0, c1);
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
                if (s.drag == 0 && hovered && gui::isMouseClicked(kke::MouseButton::Left) && (onGrip || (onBox && under == s.picked))) {
                    s.drag = onGrip ? 2 : 1;
                    s.dragFrom = gui::mousePos();
                    const Rml::Vector2f size = s.picked->GetBox().GetSize(Rml::BoxArea::Content);
                    Rml::Element* parent = s.picked->GetOffsetParent();
                    const Rml::Vector2f at = s.picked->GetAbsoluteOffset(Rml::BoxArea::Border) -
                                             (parent ? parent->GetAbsoluteOffset(Rml::BoxArea::Padding) : Rml::Vector2f(0.0f, 0.0f));
                    s.dragStart = glm::vec4(at.x, at.y, size.x, size.y) / std::max(dpRatio, 0.01f);
                    const char* props[4] = { "left", "top", "width", "height" };
                    for (int k = 0; k < 4; ++k) s.dragOld[k] = localValue(s.picked, props[k]);
                    if (s.drag == 1 && localValue(s.picked, "position").empty() && s.picked->GetProperty("position")->ToString() == "static")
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
                s.picked->SetProperty("left", buf);
                std::snprintf(buf, sizeof buf, "%.0fdp", double(snap(s.dragStart.y + moved.y)));
                s.picked->SetProperty("top", buf);
            } else {
                std::snprintf(buf, sizeof buf, "%.0fdp", double(std::max(4.0f, snap(s.dragStart.z + moved.x))));
                s.picked->SetProperty("width", buf);
                std::snprintf(buf, sizeof buf, "%.0fdp", double(std::max(4.0f, snap(s.dragStart.w + moved.y))));
                s.picked->SetProperty("height", buf);
            }
            if (!gui::isMouseDown(kke::MouseButton::Left)) {
                // One undo step for the drag, saved as plain style changes.
                Rml::Element* e = s.picked;
                const int first = s.drag == 1 ? 0 : 2;
                const char* props[4] = { "left", "top", "width", "height" };
                std::string after[4];
                for (int k = 0; k < 4; ++k) after[k] = localValue(e, props[k]);
                const std::string file = docFile(e), id = e->GetId();
                for (int k = first; k < first + 2; ++k) s.pending.push_back({ UiTabState::Edit::Kind::Style, file, id, props[k], after[k], {} });
                if (id.empty()) s.note = "Moved now; Save needs the element to have an id in its file.";
                std::string before[4];
                for (int k = 0; k < 4; ++k) before[k] = s.dragOld[k];
                auto apply = [this, e, first, file, id](const std::string* values) {
                    if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                    const char* names[4] = { "left", "top", "width", "height" };
                    for (int k = first; k < first + 2; ++k) {
                        if (values[k].empty()) e->RemoveProperty(names[k]);
                        else e->SetProperty(names[k], values[k]);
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
        } else if (hovered && gui::isMouseClicked(kke::MouseButton::Left)) {
            s.picked = under;
            s.reveal = under != nullptr;
        }
        if (ctx && ctx->GetNumDocuments() == 0)
            dl.addText(glm::vec2(lo.x + fs, lo.y + fs), ui::colour(ui::Colour::Muted), "No pages open: add one from the palette, or a script opens one with ui.load.");
    }
    gui::end();
    gui::popStyleColor();
    gui::popStyleVar();

    // ---- right: the pick's text, styles, palette and source
    gui::setNextWindowPos(glm::vec2(area.x + area.z - right, area.y));
    gui::setNextWindowSize(glm::vec2(right, area.w));
    if (gui::begin("##UiProps", nullptr, colFlags)) {
        Rml::Element* e = s.picked;
        if (!e) {
            ui::heading(nf::CodInfo, "UI");
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("Click an element in the frame or in Pages. A page is RML (like HTML: the elements), styled by RCSS (like CSS: sizes, "
                                "colours, places) and filled by the game's Lua (ui.text, ui.set, hook UiClick) or C++.");
            gui::popTextWrapPos();
        } else {
            Rml::ElementDocument* doc = e->GetOwnerDocument();
            ui::pushFont(ui::font(ui::Font::Heading));
            gui::textUnformatted(label(e).c_str());
            gui::popFont();
            if (doc) gui::textDisabled("in %s", docLabel(doc).c_str());
            // Text, style and Add scroll in the upper part; Source keeps the lower part, always
            // in view (it fell below the fold on a 1080p window, 158-12 PC picture).
            gui::beginChild("##uiedit", glm::vec2(0.0f, std::floor(gui::contentRegionAvail().y * 0.58f)), gui::ChildFlags::None);
            if (!e->GetClassNames().empty()) {
                gui::textDisabled("Classes");
                gui::sameLine(fs * 5.5f);
                gui::textWrapped("%s", e->GetClassNames().c_str());
                ui::explain("Classes", "The style groups it is in (class=\"...\"): the page's RCSS styles each class once for every element in it.");
            }
            // The box model as numbers (dp), nested as the dev tools draw it: margin, border, padding round the content.
            if (e != doc) {
                gui::spacing();
                ui::heading(nf::CodSymbolStructure, "Box");
                ui::explain("Box", "Where its space comes from, in dp: the margin (orange) keeps others away, the border (yellow) is drawn, the padding "
                                   "(green) keeps its content in, the content (blue) is its text or children. The frame shows the same colours.");
                const Rml::Box& box = e->GetBox();
                auto edge = [&](Rml::BoxArea area, Rml::BoxEdge side) {
                    char buf[16];
                    std::snprintf(buf, sizeof buf, "%.0f", double(box.GetEdge(area, side) / std::max(dpRatio, 0.01f)));
                    return std::string(buf);
                };
                const float w = gui::contentRegionAvail().x, rowH = gui::textLineHeight(), h = rowH * 9.5f;
                const glm::vec2 at = gui::cursorScreenPos();
                gui::DrawList dl = gui::windowDrawList();
                const uint32_t cols[4] = { ui::srgb(0.98f, 0.65f, 0.30f, 0.55f), ui::srgb(0.99f, 0.86f, 0.40f, 0.65f), ui::srgb(0.55f, 0.80f, 0.45f, 0.55f),
                                           ui::srgb(0.45f, 0.65f, 0.90f, 0.55f) };
                const char* names[3] = { "margin", "border", "padding" };
                const Rml::BoxArea areas[3] = { Rml::BoxArea::Margin, Rml::BoxArea::Border, Rml::BoxArea::Padding };
                const float stepX = w * 0.1f, stepY = rowH * 1.55f;
                const uint32_t ink = ui::srgb(0.08f, 0.06f, 0.1f);
                for (int k = 0; k < 4; ++k) {
                    const glm::vec2 lo(at.x + stepX * float(k), at.y + stepY * float(k)), hi(at.x + w - stepX * float(k), at.y + h - stepY * float(k));
                    dl.addRectFilled(lo, hi, cols[k]);
                    if (k == 3) {
                        const Rml::Vector2f c = box.GetSize(Rml::BoxArea::Content);
                        char t[48];
                        std::snprintf(t, sizeof t, "%.0f x %.0f", double(c.x / std::max(dpRatio, 0.01f)), double(c.y / std::max(dpRatio, 0.01f)));
                        const glm::vec2 ts = gui::calcTextSize(t);
                        dl.addText(glm::vec2((lo.x + hi.x - ts.x) * 0.5f, (lo.y + hi.y - ts.y) * 0.5f), ink, t);
                        break;
                    }
                    dl.addText(glm::vec2(lo.x + 3.0f, lo.y + 1.0f), ink, names[k]);
                    const std::string top = edge(areas[k], Rml::BoxEdge::Top), bottom = edge(areas[k], Rml::BoxEdge::Bottom);
                    const std::string lft = edge(areas[k], Rml::BoxEdge::Left), rgt = edge(areas[k], Rml::BoxEdge::Right);
                    const float midX = (lo.x + hi.x) * 0.5f, midY = (lo.y + hi.y) * 0.5f;
                    dl.addText(glm::vec2(midX - gui::calcTextSize(top.c_str()).x * 0.5f, lo.y + 1.0f), ink, top.c_str());
                    dl.addText(glm::vec2(midX - gui::calcTextSize(bottom.c_str()).x * 0.5f, hi.y - rowH - 1.0f), ink, bottom.c_str());
                    dl.addText(glm::vec2(lo.x + 2.0f, midY - rowH * 0.5f), ink, lft.c_str());
                    dl.addText(glm::vec2(hi.x - gui::calcTextSize(rgt.c_str()).x - 2.0f, midY - rowH * 0.5f), ink, rgt.c_str());
                }
                gui::dummy(glm::vec2(w, h));
                if (const Rml::Property* z = e->GetProperty("z-index"))
                    gui::textDisabled("Layer (z-index): %s", z->ToString().c_str());
            }
            // Fill the fields from the element when the pick changes.
            if (s.fieldsFor != e) {
                s.fieldsFor = e;
                s.fields.clear();
                for (const char* p : kStyleProps) {
                    const std::string local = localValue(e, p);
                    const Rml::Property* computed = local.empty() ? e->GetProperty(p) : nullptr;
                    s.fields[p] = !local.empty() ? local : computed ? computed->ToString() : std::string();
                }
                s.text = ownText(e);
            }
            const std::string file = doc ? fileOf(doc) : std::string();
            // Text.
            if (textOnly(e) && e != doc) {
                gui::spacing();
                ui::heading(nf::CodSymbolString, "Text");
                char buf[1024];
                std::snprintf(buf, sizeof buf, "%s", s.text.c_str());
                gui::setNextItemWidth(-1.0f);
                if (gui::inputTextMultiline("##uitext", buf, sizeof buf, glm::vec2(-1.0f, fs * 3.0f))) s.text = buf;
                if (gui::isItemDeactivatedAfterEdit()) {
                    const std::string before = ownText(e), after = s.text, id = e->GetId();
                    e->SetInnerRML(rmlpatch::escapeText(after));
                    s.pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                    if (id.empty()) s.note = "Shown now; Save needs the element to have an id in its file.";
                    m_undo.push({ label(e) + ": text",
                                  [this, e, before, file, id] {
                                      if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                                      e->SetInnerRML(rmlpatch::escapeText(before));
                                      m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, before, {} });
                                      m_uiTab->fieldsFor = nullptr;
                                  },
                                  [this, e, after, file, id] {
                                      if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                                      e->SetInnerRML(rmlpatch::escapeText(after));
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
                ui::heading(nf::CodSymbolVariable, "Show a value");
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
                        const std::string before = ownText(e), after = before + "{{" + v.name + "}}", id = e->GetId();
                        e->SetInnerRML(rmlpatch::escapeText(after));
                        s.pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, after, {} });
                        if (id.empty()) s.note = "Shown now; Save needs the element to have an id in its file.";
                        s.fieldsFor = nullptr;
                        m_undo.push({ label(e) + ": show " + v.name,
                                      [this, e, before, file, id] {
                                          if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                                          e->SetInnerRML(rmlpatch::escapeText(before));
                                          m_uiTab->pending.push_back({ UiTabState::Edit::Kind::Text, file, id, {}, before, {} });
                                          m_uiTab->fieldsFor = nullptr;
                                      },
                                      [this, e, after, file, id] {
                                          if (!m_uiTab || !alive(m_app->getModule<UiModule>()->context(), e)) return;
                                          e->SetInnerRML(rmlpatch::escapeText(after));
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
            ui::heading(nf::CodSymbolColor, "Style");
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
                    if (gui::inputText("##v", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue)) {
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
                const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
                gui::textDisabled("Box now: %s x %s", dp(size.x, dpRatio).c_str(), dp(size.y, dpRatio).c_str());
                ui::explain("Box now", "Its size on this screen, in dp (1 dp is a pixel on a 1080-high screen; the UI scales with the screen).");
            }
            // Palette.
            gui::spacing();
            ui::heading(nf::CodAdd, "Add");
            ui::explain("Add", "Put a new element inside the picked one (or beside it, when it can't hold others). It gets an id, so Save can write it and "
                               "scripts can reach it.");
            Rml::Element* parent = containerTag(e->GetTagName()) ? e : e->GetParentNode();
            for (size_t i = 0; i < std::size(kPalette); ++i) {
                const NewElement& n = kPalette[i];
                if (i % 3 != 0) gui::sameLine();
                if (ui::button(n.icon, n.label, n.why) && parent && doc) {
                    char id[48];
                    std::string base = n.label;
                    for (char& c : base) c = char(std::tolower(static_cast<unsigned char>(c)));
                    do {
                        std::snprintf(id, sizeof id, "new-%s-%d", base.c_str(), s.nextId++);
                    } while (doc->GetElementById(id));
                    Rml::ElementPtr made = doc->CreateElement(n.tag);
                    made->SetId(id);
                    made->SetAttribute("style", std::string(n.style));
                    if (n.tag == std::string("img")) made->SetAttribute("src", std::string(""));
                    if (*n.inner) made->SetInnerRML(n.inner);
                    Rml::Element* added = parent->AppendChild(std::move(made));
                    std::string rml = std::string("<") + n.tag + " id=\"" + id + "\" style=\"" + n.style + "\"";
                    rml += *n.inner ? std::string(">") + n.inner + "</" + n.tag + ">" : std::string("/>");
                    const std::string parentId = parent == doc ? std::string() : parent->GetId();
                    if (parent != doc && parentId.empty()) s.note = "Added now; Save needs its parent to have an id in the file (or add it to the page itself).";
                    s.pending.push_back({ UiTabState::Edit::Kind::Child, file, parentId, {}, rml, id });
                    const std::string childId = id;
                    m_undo.push({ std::string("add ") + n.label,
                                  [this, added, childId] {
                                      if (!m_uiTab) return;
                                      auto& p = m_uiTab->pending;
                                      p.erase(std::remove_if(p.begin(), p.end(), [&](const UiTabState::Edit& x) { return x.childId == childId; }), p.end());
                                      if (alive(m_app->getModule<UiModule>()->context(), added) && added->GetParentNode()) {
                                          if (m_uiTab->picked == added) m_uiTab->picked = added->GetParentNode();
                                          added->GetParentNode()->RemoveChild(added);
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
            ui::heading(nf::CodFileCode, "Source");
            std::string src = file;
            if (src.empty() && doc) src = scriptOf(doc);
            if (s.sourceFor != e) {
                s.sourceFor = e;
                s.sourceFile = src;
                s.sourceLines.clear();
                s.sourceLine = 0;
                if (!src.empty()) {
                    const std::string text = readFile(src);
                    std::stringstream ss(text);
                    for (std::string line; std::getline(ss, line);) s.sourceLines.push_back(line);
                    rmlpatch::Found f;
                    if (rmlpatch::find(text, e->GetId(), f) && (!e->GetId().empty() || e == doc)) s.sourceLine = f.line;
                }
                s.sourceScroll = true;
            }
            if (s.sourceFile.empty()) {
                gui::pushTextWrapPos(0.0f);
                gui::textDisabled("Made in code with no file: a module builds this page (engine/ui/ holds the engine's own pages).");
                gui::popTextWrapPos();
            } else {
                gui::textDisabled("%s%s", s.sourceFile.c_str(), s.sourceLine ? (":" + std::to_string(s.sourceLine)).c_str() : "");
                ui::explain("Source", "The file the page comes from, the element's line lit (found by its id). Edit it in any editor and press Reload "
                                      "scripts, or change things here and Save.");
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
                    gui::textUnformatted(s.sourceLines[i].c_str());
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

} // namespace kke
