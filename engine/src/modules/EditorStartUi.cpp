// The launcher (Kees, 2026-11-24: "on start show a project launcher", and 20:58: "a sleek, nice launcher where things
// are clear... you set the folder where your projects will live, and then it should read every game, with a small icon
// of the game"): what the editor shows when it is started on its own (./khy editor, the menu entry, the desktop icon)
// instead of a game. One screen: on the left the project folders (add your own, any number), in the middle every game
// in them as a card with its icon, name, kind and when it was opened last, on the right the picked one with Open and its
// properties (name, description, icon). New project asks only for a name. No accounts, no graphics choices: the
// platform and the renderer are found by themselves. Double-click a card and it opens in its own editor window; this
// one closes. Started with a folder (KHY_OPEN: ./khy editor <folder>, right-click a folder > Open with Khymera Engine)
// it opens that one straight away. Each project runs in its own program, so two projects can be open side by side.
//
// Learned from, written anew (nothing copied): the layout of the start pages of Visual Studio Code (Microsoft, "Welcome
// page", https://code.visualstudio.com/docs/getstarted/userinterface) and Godot's Project Manager (Godot Engine
// contributors, https://docs.godotengine.org/en/stable/tutorials/editor/project_manager.html): recent first, a scan
// folder of projects, open a folder, make a new one with a name, an icon per project.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/modules/ScriptModule.h"

#include "../ProjectList.h"
#include "EditorWindows.h"
#include "LiveLinkModule.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorShell.h"
#include "khy/Branding.h"
#include "khy/EditorUi.h"
#include "khy/GitRepo.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/UiProbe.h"
#include "khy/Window.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace khy {

namespace {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

// What the left side shows.
enum class Place { Recent, All, Folder };

struct StartState {
    bool checked = false, active = false;
    fs::path repo, programs;
    projects::LauncherPrefs prefs;
    std::vector<projects::Project> all;      // every game in every folder, and the ones opened from elsewhere
    std::vector<std::vector<size_t>> inFolder; // all[] by prefs.folders[]
    std::vector<projects::Opened> opened;    // recent.json, newest first
    Place place = Place::All;
    bool firstRun = false; // nothing opened yet: Recent shows the first-run card (G8) instead of every game at once
    bool askNew = false;   // the first-run card's button: open New project (its popup lives at the window's level)
    int folder = 0;     // prefs.folders[] when place is Folder
    fs::path selected;  // the picked card's folder
    char filter[96] = {};
    int sort = 0;       // 0 last opened, 1 name
    std::string status;
    bool statusBad = false;
    // New project
    char newName[64] = {};
    int newWhere = 0;   // prefs.folders[]
    std::vector<projects::Kit> kits;
    std::string newKit = "blank";
    bool newGit = false; // G151: the "Use Git" switch (off: the engine keeps the history itself)
    std::string newProblem;
    // Properties of the picked one
    fs::path editing;
    char title[128] = {}, about[512] = {};
    // Answers of the system's dialogs (they may answer on another thread)
    std::mutex picked;
    std::string pickedFolder, addedFolder, pickedIcon;
    bool hasPick = false, hasAdd = false, hasIcon = false;
    int frames = 0;
    // A game's program being built (Build, or Open on a game that is not built yet), and whether to open it after.
    std::unique_ptr<projects::BuildJob> build;
    fs::path buildDir;
    bool openWhenBuilt = false;
    // The live link's port: let go of before a project's program starts (it takes the same port), taken back if it fails.
    std::function<void()> releaseLive, takeLiveBack;
};

StartState& state() {
    static StartState s;
    return s;
}

fs::path recentFile() { return editor::prefsPath().parent_path() / "recent.json"; }
fs::path launcherFile() { return editor::prefsPath().parent_path() / "launcher.json"; }

fs::path canon(const fs::path& p) {
    std::error_code ec;
    const fs::path c = fs::weakly_canonical(fs::absolute(p, ec), ec);
    return c.empty() ? p : c;
}

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

long long openedAt(const StartState& s, const fs::path& dir) {
    for (const projects::Opened& o : s.opened)
        if (canon(o.folder) == dir) return o.when ? o.when : 1; // 1: opened, before times were kept
    return 0;
}

void load(StartState& s) {
    s.programs = programsRoot();
    s.repo = projects::findRepo(s.programs);
    s.prefs = projects::readLauncher(launcherFile(), s.repo);
    s.opened = projects::readOpened(recentFile());
    s.kits = projects::kits(s.repo);
    std::set<fs::path> hidden, seen;
    for (const fs::path& h : s.prefs.hidden) hidden.insert(canon(h));
    s.all.clear();
    s.inFolder.assign(s.prefs.folders.size(), {});
    for (size_t f = 0; f < s.prefs.folders.size(); ++f)
        for (projects::Project& p : projects::scan(s.prefs.folders[f], s.programs)) {
            p.dir = canon(p.dir);
            if (hidden.count(p.dir)) continue;
            if (seen.insert(p.dir).second) s.all.push_back(p);
            for (size_t i = 0; i < s.all.size(); ++i)
                if (s.all[i].dir == p.dir) s.inFolder[f].push_back(i);
        }
    // Games opened from elsewhere (Open folder..., a right-click in the file manager) stay on the list too.
    for (const projects::Opened& o : s.opened) {
        const fs::path d = canon(o.folder);
        if (seen.count(d) || hidden.count(d)) continue;
        if (std::optional<projects::Project> p = projects::projectAt(d, s.programs)) {
            p->dir = d;
            seen.insert(d);
            s.all.push_back(*p);
        }
    }
}

std::string lower(std::string t) {
    std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return t;
}

bool matches(const projects::Project& p, const std::string& filter) {
    if (filter.empty()) return true;
    std::string all = p.name + " " + p.title + " " + p.description;
    for (const std::string& t : p.tags) all += " " + t;
    return lower(all).find(lower(filter)) != std::string::npos;
}

// Opens a project in its own editor window; true when it started (this window then closes).
bool openProject(StartState& s, const projects::Project& shipped) {
    std::string error;
    // A game that came with the download opens as the person's own copy, in their projects folder (b60 download test).
    projects::Project p = shipped;
    bool made = false;
    if (std::optional<fs::path> mine = projects::userCopyToOpen(shipped, s.programs, projects::myProjectsFolder(), &made, &error)) {
        std::optional<projects::Project> own = mine->empty() ? std::nullopt : projects::projectAt(*mine, s.programs);
        if (!own) {
            s.status = "Couldn't make your own copy of " + shipped.title + ": " + (error.empty() ? std::string("its folder could not be read") : error);
            s.statusBad = true;
            return false;
        }
        p = *own;
        log::get("Editor")->info("{} came with the engine: {} your copy {}", shipped.title, made ? "made" : "opening", mine->string());
    }
    if (s.releaseLive) s.releaseLive();
    if (!projects::open(p, &error)) {
        if (s.takeLiveBack) s.takeLiveBack();
        s.status = error;
        s.statusBad = true;
        log::get("Editor")->warn("can't open {}: {}", p.dir.string(), error);
        return false;
    }
    projects::addRecent(recentFile(), p.dir);
    // Where the new window's log goes (G927: this log ends here, and the shadow desktop looked for the rest in it).
    log::get("Editor")->info("opened {} ({}); its log: {}", p.dir.string(), p.program.string(), (p.dir / "logs" / "editor-run.log").string());
    return true;
}

// Starts building a game's program (Build, or Open on one that is not built); `thenOpen` opens it once it is built.
void startBuild(StartState& s, const projects::Project& p, bool thenOpen) {
    std::string why;
    s.build = projects::BuildJob::start(p, s.programs, &why);
    if (!s.build) {
        s.status = why;
        s.statusBad = true;
        return;
    }
    s.buildDir = p.dir;
    s.openWhenBuilt = thenOpen;
    s.status = "Building " + p.title + "...";
    s.statusBad = false;
    log::get("Editor")->info("building {} ({})", p.name, p.target);
}

// Opens a game, building its program first when it is not built yet. True when it opened (this window then closes).
bool openOrBuild(StartState& s, const projects::Project& p) {
    if (!p.program.empty()) return openProject(s, p);
    if (!p.library && !p.target.empty() && !s.build) startBuild(s, p, true);
    else if (p.library) {
        s.status = p.title + " is a library: other games build it in, there is nothing to open.";
        s.statusBad = true;
    }
    return false;
}

// Follows a build: the list again once it is done (its program is there now), and the game opened when asked.
// True when it opened the game (this window then closes).
bool followBuild(StartState& s) {
    if (!s.build || !s.build->poll()) return false;
    const bool ok = s.build->ok();
    s.status = ok ? "Built " + s.build->target() + "." : "Not built: " + s.build->status();
    s.statusBad = !ok;
    if (!ok) log::get("Editor")->warn("build of {} failed:\n{}", s.build->target(), s.build->output().substr(s.build->output().size() > 4000 ? s.build->output().size() - 4000 : 0));
    s.build.reset();
    load(s);
    if (!ok || !s.openWhenBuilt) return false;
    for (const projects::Project& p : s.all)
        if (p.dir == s.buildDir && !p.program.empty()) return openProject(s, p);
    return false;
}

// The first-run card (G8): what this is in one sentence, one big button that makes a game, and where the finished
// games are. Shown on Recent until a game has been opened once.
bool firstRunCard(StartState& s) {
    bool opened = false;
    const float fs = gui::fontSize();
    gui::dummy(glm::vec2(0.0f, fs * 0.6f));
    ui::beginCard("##firstRun");
    ui::pushFont(ui::Font::Heading);
    gui::textUnformatted("Welcome! Let's make your first game.");
    gui::popFont();
    gui::textWrapped("Give it a name and pick what it starts with: an empty scene, a 3D character in a small world, or a 2D level. "
                     "It opens in the editor, where you see it running and change it as it runs.");
    gui::dummy(glm::vec2(0.0f, fs * 0.4f));
    ui::pushIconTint(ui::colour(ui::Colour::Orange));
    ui::pushFont(ui::Font::Heading);
    if (ui::button(tb::Plus, "Make my first game", "Opens New project: a name, a folder and a starter kit. Nothing is made until you press Make.")) s.askNew = true;
    gui::popFont();
    ui::popIconTint();
    gui::dummy(glm::vec2(0.0f, fs * 0.4f));
    // The editor's own download has no finished games, only the starter template: say where they are instead.
    const bool examples = std::any_of(s.all.begin(), s.all.end(),
                                      [](const projects::Project& p) { return p.kind == "demo" || p.dir.filename() == "showcase"; });
    if (!examples) {
        gui::textWrapped("The finished games and demos are separate downloads: unpack one, then Open folder shows you how it is made.");
        ui::endCard();
        return opened;
    }
    gui::textWrapped("Or open a finished game to see how it is made:");
    // The Showcase first (b37 crawl: it was not visible on a first start): one tour of what the engine does.
    auto showcase = std::find_if(s.all.begin(), s.all.end(), [](const projects::Project& p) { return p.dir.filename() == "showcase"; });
    if (showcase != s.all.end()) {
        if (ui::button(tb::PlayerPlay, "Open the Showcase", "Opens the Showcase game: a short tour of what the engine can do, made with the editor so you can see how.")) {
            s.selected = showcase->dir;
            opened = openOrBuild(s, *showcase);
        }
        gui::sameLine();
    }
    if (ui::button(tb::LayoutGrid, "Show every game", "Shows every demo and game the engine came with, on All projects. Double-click one to open it.")) {
        s.firstRun = false;
        s.place = Place::All;
    }
    ui::endCard();
    return opened;
}

bool openFolder(StartState& s, const fs::path& folder) {
    std::string why;
    std::optional<projects::Project> p = projects::projectAt(folder, s.programs, &why);
    if (!p) {
        s.status = why;
        s.statusBad = true;
        return false;
    }
    p->dir = canon(p->dir);
    s.selected = p->dir;
    return openOrBuild(s, *p);
}

const projects::Project* find(const StartState& s, const fs::path& dir) {
    for (const projects::Project& p : s.all)
        if (p.dir == dir) return &p;
    return nullptr;
}

// What a project is, as a word and a colour (the word carries it: colour-blind readers read it).
struct Kind {
    ui::Icon icon;
    const char* word;
    ui::Colour colour;
    const char* tip;
};
Kind kindOf(const projects::Project& p) {
    if (p.library) return { tb::Books, "Library", ui::Colour::Slate, "A library: other games build it in. There is nothing to open." };
    if (p.kind == "demo") return { tb::Flask, "Demo", ui::Colour::Info, "A feature demo of the engine: open it to see how a feature works, and copy from it." };
    const bool twoD = std::find(p.tags.begin(), p.tags.end(), "2d") != p.tags.end();
    if (twoD && p.kind != "demo") return { tb::LayoutGrid, "2D game", ui::Colour::Good, "A 2D game made in Lua: no compiler needed, nothing 3D runs." };
    if (!p.scripts.empty()) return { tb::FileCode, "Lua game", ui::Colour::Good, "A game made in Lua: no compiler needed, it runs in the starter game's program." };
    return { tb::DeviceGamepad2, "Game", ui::Colour::Good, "A game with its own program (C++ and Lua)." };
}

// The game's icon (game.json "icon"), else the engine's mark, `size` wide, at the cursor.
void projectIcon(const projects::Project& p, float size) {
    const glm::vec2 at = gui::cursorScreenPos();
    const gui::TextureId tex = p.icon.empty() ? 0 : gui::imageFile(p.icon.string());
    if (tex) {
        gui::dummy(glm::vec2(size));
        gui::windowDrawList().addImage(tex, at, at + glm::vec2(size));
    } else {
        editor::engineLogo(size);
    }
}

// One card: icon, name (bold), kind and state as words on pills, when it was opened last. True when clicked.
bool card(StartState& s, const projects::Project& p, float width, float headingSize, bool picked, bool* doubleClicked) {
    const float fs = gui::fontSize();
    const float height = std::round(fs * 3.4f); // two lines: the name, then its kind and when it was opened (Kees: compact)
    const glm::vec2 at = gui::cursorScreenPos();
    gui::pushId(p.dir.string().c_str());
    const bool clicked = gui::invisibleButton("##card", glm::vec2(width, height));
    // The card draws its words itself, so the mouse tests get its name here (its tooltip is below).
    uiprobe::noteName(p.title.c_str());
    const bool hovered = gui::isItemHovered();
    *doubleClicked = hovered && gui::isMouseDoubleClicked(khy::MouseButton::Left);
    if (hovered) gui::setMouseCursor(gui::Cursor::Hand);
    const Kind k = kindOf(p);
    const bool runs = !p.program.empty();
    const long long when = openedAt(s, p.dir);
    {
        std::string tip = p.title + "\n" + (p.description.empty() ? std::string(k.tip) : p.description) + "\n\nFolder: " + p.dir.string() +
                          (runs ? "\nDouble-click to open it." : p.library ? "" : "\nNot built yet: double-click to build it, then it opens.");
        ui::tip(tip.c_str());
    }
    gui::DrawList dl = gui::windowDrawList();
    const float r = fs * 0.4f;
    dl.addRectFilled(at, at + glm::vec2(width, height), ui::colour(picked ? ui::Colour::Plum : ui::Colour::Panel, hovered && !picked ? 0.95f : 1.0f), r);
    if (hovered && !picked) dl.addRectFilled(at, at + glm::vec2(width, height), ui::colour(ui::Colour::Violet, 0.25f), r);
    dl.addRect(at, at + glm::vec2(width, height), picked ? ui::colour(ui::Colour::Orange) : ui::colour(ui::Colour::Violet, hovered ? 0.9f : 0.45f), r,
               picked ? 2.0f : 1.0f);
    // The icon, a square on the left.
    const float pad = fs * 0.4f, iconSize = height - 2.0f * pad;
    gui::setCursorScreenPos(at + glm::vec2(pad));
    projectIcon(p, iconSize);
    // The name, in the heading font, cut with "..." when long.
    const float x = at.x + pad * 2.0f + iconSize, right = at.x + width - pad;
    {
        // Cut a long name at a whole letter and end it in "...", so it never stops mid-letter at the card's edge.
        ui::pushFont(ui::Font::Heading);
        std::string name = p.title;
        if (gui::calcTextSize(name.c_str()).x > right - x) {
            while (!name.empty() && gui::calcTextSize((name + "...").c_str()).x > right - x) {
                name.pop_back();
                while (!name.empty() && (static_cast<unsigned char>(name.back()) & 0xC0) == 0x80) name.pop_back(); // whole UTF-8 letters
            }
            while (!name.empty() && name.back() == ' ') name.pop_back();
            name += "...";
        }
        gui::popFont();
        dl.addText(ui::font(ui::Font::Heading), headingSize, glm::vec2(x, at.y + pad * 0.6f), ui::colour(ui::Colour::Mist), name.c_str());
    }
    // Its kind and state as pills, then when it was opened, on the second line.
    gui::setCursorScreenPos(glm::vec2(x, at.y + height - pad * 0.6f - gui::frameHeight() * 0.85f));
    ui::badge(k.icon, k.word, k.colour);
    if (!runs && !p.library) {
        gui::sameLine(0.0f, fs * 0.3f);
        ui::badge(tb::Hammer, "Not built", ui::Colour::Warn);
    }
    // Placed after the last pill by its rectangle (not sameLine, which would leave the card's line open and push the next
    // column's card down).
    const std::string caption = when > 1 ? projects::ago(when, nowSeconds()) : when == 1 ? "opened before" : "never opened";
    const float cx = gui::itemRectMax().x + fs * 0.5f;
    dl.pushClipRect(glm::vec2(x, at.y), glm::vec2(right, at.y + height), true);
    dl.addText(nullptr, 0.0f, glm::vec2(cx, gui::itemRectMin().y + (gui::itemRectMax().y - gui::itemRectMin().y - fs) * 0.5f), ui::colour(ui::Colour::Muted), caption.c_str());
    dl.popClipRect();
    gui::setCursorScreenPos(at);
    gui::dummy(glm::vec2(width, height));
    gui::popId();
    return clicked;
}

// The folders on the left: Recent, All projects, then each project folder with how many games are in it.
void folderList(EditorModule& editorModule, Application* app, StartState& s) {
    (void)editorModule;
    const float fs = gui::fontSize();
    auto row = [&](ui::Icon icon, const std::string& full, size_t count, bool on, const char* tip) {
        // A long folder name goes on to a second line at a space, before the count, never under it: the whole name shows
        // (b46 mouse test: "Kreative Kompas Proj..." hid which folder it was). A word longer than the room is cut with "...".
        const float room = gui::contentRegionAvail().x - gui::calcTextSize(std::to_string(count).c_str()).x - fs * 2.6f;
        auto cut = [&](std::string line) {
            if (gui::calcTextSize(line.c_str()).x <= room) return line;
            while (!line.empty() && gui::calcTextSize((line + "...").c_str()).x > room) {
                line.pop_back();
                while (!line.empty() && (static_cast<unsigned char>(line.back()) & 0xC0) == 0x80) line.pop_back();
            }
            return line + "...";
        };
        std::string name = full;
        if (gui::calcTextSize(name.c_str()).x > room) {
            size_t at = std::string::npos; // the last space where the first line still fits
            for (size_t sp = name.find(' '); sp != std::string::npos; sp = name.find(' ', sp + 1))
                if (gui::calcTextSize(name.substr(0, sp).c_str()).x <= room) at = sp;
            name = at == std::string::npos ? cut(name) : name.substr(0, at) + "\n" + cut(name.substr(at + 1));
        }
        const bool hit = ui::selectable(icon, name.c_str(), on, tip);
        // How many games, right-aligned and dimmed, so the names line up.
        const std::string n = std::to_string(count);
        const glm::vec2 mx = gui::itemRectMax(), mn = gui::itemRectMin();
        const float w = gui::calcTextSize(n.c_str()).x;
        gui::windowDrawList().addText(glm::vec2(mx.x - w - fs * 0.5f, mn.y + (mx.y - mn.y - fs) * 0.5f), ui::colour(ui::Colour::Muted), n.c_str());
        return hit;
    };
    ui::titleBand(tb::Stack2, "Your projects");
    size_t recentCount = 0;
    for (const projects::Project& p : s.all) recentCount += openedAt(s, p.dir) ? 1 : 0;
    if (row(tb::History, "Recent", recentCount, s.place == Place::Recent, "The games you opened, the last one first.")) s.place = Place::Recent;
    if (row(tb::LayoutGrid, "All projects", s.all.size(), s.place == Place::All, "Every game in every folder below.")) s.place = Place::All;
    gui::dummy(glm::vec2(0.0f, 0.3f * fs));
    ui::titleBand(tb::Folders, "Project folders");
    ui::explain("Project folders", "Folders that hold your games, one game per folder inside. Right-click one to show it or take it off the list.");
    int remove = -1;
    for (size_t f = 0; f < s.prefs.folders.size(); ++f) {
        gui::pushId(int(f));
        const fs::path& folder = s.prefs.folders[f];
        std::error_code ec;
        const bool there = fs::is_directory(folder, ec);
        const bool engines = !s.repo.empty() && (folder == s.repo / "games" || folder == s.repo / "demos");
        if (engines && (!there || s.inFolder[f].empty())) { // the editor's own download comes without demos or games: no empty folder for them
            gui::popId();
            continue;
        }
        std::string name = folder.filename().string();
        if (engines) name = "Engine " + name;
        const std::string tip = folder.string() + (there ? "" : "\nNot made yet: New project makes it.");
        if (row(there ? tb::Folder : tb::FolderQuestion, name, s.inFolder[f].size(), s.place == Place::Folder && s.folder == int(f), tip.c_str())) {
            s.place = Place::Folder;
            s.folder = int(f);
        }
        if (gui::beginPopupContextItem("##folderMenu")) {
            if (ui::menuItem(tb::FolderOpen, "Show in the file manager", nullptr, false, "Open this folder in your file manager."))
                platform::openUrl("file://" + fs::absolute(folder).generic_string());
            if (ui::menuItem(tb::X, "Take off the list", nullptr, false, "The launcher stops reading this folder. Nothing is deleted.")) remove = int(f);
            gui::endPopup();
        }
        gui::popId();
    }
    if (remove >= 0) {
        s.prefs.folders.erase(s.prefs.folders.begin() + remove);
        projects::writeLauncher(launcherFile(), s.prefs);
        s.place = Place::All;
        load(s);
    }
    gui::dummy(glm::vec2(0.0f, 0.2f * fs));
    if (ui::button(tb::FolderPlus, "Add a folder...", "Pick a folder where your games live. Every game inside it shows here, now and every time.") && app)
        app->window().openFolderDialog(projects::myProjectsFolder().parent_path().string(), [&s](const std::string& f) {
            std::lock_guard<std::mutex> hold(s.picked);
            s.addedFolder = f;
            s.hasAdd = true;
        });
}

// The picked project: big icon, name, what it is, where it is, Open, and its properties.
bool details(Application* app, StartState& s, const projects::Project& p) {
    const float fs = gui::fontSize();
    const Kind k = kindOf(p);
    const bool runs = !p.program.empty();
    projectIcon(p, fs * 3.6f);
    gui::sameLine(0.0f, fs * 0.6f);
    gui::beginGroup();
    ui::pushFont(ui::Font::Heading);
    gui::textWrapped("%s", p.title.c_str());
    gui::popFont();
    ui::badge(k.icon, k.word, k.colour, k.tip);
    if (!runs && !p.library) {
        gui::sameLine(0.0f, fs * 0.3f);
        ui::badge(tb::Hammer, "Not built", ui::Colour::Warn, "Its program is not built yet. Open builds it first (a few minutes the first time).");
    }
    gui::endGroup();
    if (!p.description.empty()) gui::textWrapped("%s", p.description.c_str());

    // Open first and biggest: it is what people came for.
    bool opened = false;
    const bool building = s.build != nullptr;
    gui::beginDisabled(building || p.library);
    ui::pushIconTint(ui::colour(ui::Colour::Orange));
    const bool go = ui::button(tb::PlayerPlay, runs ? "Open" : "Build and open",
                               runs ? "Open this game in the editor, in its own window. (Enter, or double-click its card.)"
                                    : "Build this game's program (a few minutes the first time), then open it in the editor.");
    ui::popIconTint();
    gui::endDisabled();
    if ((go || (!building && gui::isKeyPressed(khy::Key::Return, false) && !gui::wantTextInput())) && openOrBuild(s, p)) opened = true;
    gui::sameLine();
    const bool buildable = !p.library && !p.target.empty() && p.scripts.empty();
    if (buildable) {
        gui::beginDisabled(building);
        if (ui::button(tb::Hammer, "Build", "Compile this game's C++ program again (after changing its C++ code). Lua changes need no build."))
            startBuild(s, p, false);
        gui::endDisabled();
        gui::sameLine();
    }
    if (ui::iconButton(tb::FolderOpen, "##showFolder", "Show the folder", "Open the game's folder in your file manager."))
        platform::openUrl("file://" + fs::absolute(p.dir).generic_string());
    gui::sameLine();
    if (ui::iconButton(tb::EyeOff, "##hide", "Remove from the list", "Takes the game off this list. Its folder and files stay; Open folder... brings it back.")) {
        projects::removeRecent(recentFile(), p.dir);
        s.prefs.hidden.push_back(p.dir);
        projects::writeLauncher(launcherFile(), s.prefs);
        s.selected.clear();
        load(s);
        return false;
    }
    if (building) {
        gui::progressBar(std::max(0.0f, s.build->progress()), glm::vec2(-1.0f, 0.0f), s.build->progress() < 0.0f ? "Starting..." : nullptr);
        ui::textEllipsis(s.build->status().c_str(), gui::contentRegionAvail().x);
    }
    gui::dummy(glm::vec2(0.0f, 0.2f * fs));

    // Where it is and when it was opened, as labelled rows.
    if (ui::beginProps("##where")) {
        ui::prop("Folder", "Where the game's files are. Everything the game uses lives in this folder.");
        ui::pushFont(ui::Font::Code);
        gui::textWrapped("%s", p.dir.string().c_str());
        gui::popFont();
        ui::prop("Last opened", "When this game was last opened in the editor.");
        const long long when = openedAt(s, p.dir);
        gui::textUnformatted(when > 1 ? projects::ago(when, nowSeconds()).c_str() : when ? "before" : "never");
        ui::prop("Runs in", "The program that runs it: its own (a game with C++ code), or the engine's player for games made only in Lua.");
        const std::string runsHere = p.target.empty() ? std::string("Nothing: other games build it in")
                                 : !p.scripts.empty() ? std::string("The engine's Lua player (no compiler needed)")
                                                      : "Its own program (" + p.target + ")";
        gui::textWrapped("%s", runsHere.c_str());
        ui::endProps();
    }
    gui::dummy(glm::vec2(0.0f, 0.2f * fs));

    // Its properties, written to its game.json.
    if (s.editing != p.dir) {
        s.editing = p.dir;
        std::snprintf(s.title, sizeof s.title, "%s", p.title.c_str());
        std::snprintf(s.about, sizeof s.about, "%s", p.description.c_str());
    }
    if (ui::section(tb::Settings, "Properties", false, "The game's name, description and icon, kept in its game.json.")) {
        if (ui::beginProps("##props")) {
            ui::prop("Name", "The name people see: on its card, in its window's title bar and on the exported game.");
            gui::setNextItemWidth(-1.0f);
            gui::inputText("##title", s.title, sizeof s.title);
            ui::prop("Description", "One or two sentences: what the game is about.");
            gui::setNextItemWidth(-1.0f);
            gui::inputTextMultiline("##about", s.about, sizeof s.about, glm::vec2(-1.0f, fs * 3.5f));
            ui::prop("Icon", "A square picture (.png or .jpg, 256 x 256 looks best). It shows on the card, the window and the exported game.");
            if (ui::button(tb::Photo, "Pick a picture...", "Copies the picture into the game's folder as its icon.") && app) {
                const fs::path dir = p.dir;
                app->window().openFileDialog({ { "Pictures", "png;jpg;jpeg" } }, false, [&s](const std::vector<std::string>& files) {
                    std::lock_guard<std::mutex> hold(s.picked);
                    s.pickedIcon = files.empty() ? std::string() : files.front();
                    s.hasIcon = true;
                });
            }
            if (!p.icon.empty()) {
                gui::sameLine();
                ui::hintf("%s", p.icon.filename().string().c_str());
            }
            ui::endProps();
        }
        const bool changed = p.title != s.title || p.description != s.about;
        gui::beginDisabled(!changed);
        if (ui::button(tb::DeviceFloppy, "Save properties", "Writes the name and description to the game's game.json.")) {
            std::string why;
            if (projects::setManifestText(p.dir, "title", s.title, &why) && projects::setManifestText(p.dir, "description", s.about, &why)) {
                s.status = "Saved the properties of " + std::string(s.title) + ".";
                s.statusBad = false;
            } else {
                s.status = why;
                s.statusBad = true;
            }
            s.editing.clear();
            load(s);
        }
        gui::endDisabled();
        ui::endSection();
    }
    return opened;
}

} // namespace

bool EditorModule::startScreenActive() {
    StartState& s = state();
    if (!s.checked) {
        s.checked = true;
        s.releaseLive = [this] {
            if (auto* live = m_app ? m_app->getModule<LiveLinkModule>() : nullptr) live->releasePort();
        };
        s.takeLiveBack = [this] {
            if (auto* live = m_app ? m_app->getModule<LiveLinkModule>() : nullptr) live->takePortBack();
        };
        const char* project = std::getenv("KHY_PROJECT_DIR");
        bool ownProject = project && *project;
        // G351 EP-7 (the n89 scare): khy_editor started on a game (KHY_PROJECT_DIR) runs none of its scripts, so the scene
        // stood empty with no word why. A game with scripts runs in its own program: the launcher shows instead, with
        // the game picked and why, and Open opens it there.
        std::error_code scriptsEc;
        const bool wrongProgram = ownProject && m_app && !m_app->getModule<ScriptModule>() && fs::is_directory(fs::path(project) / "scripts", scriptsEc);
        if (wrongProgram) ownProject = false;
        // Every editor that opens a project remembers it for the Recent list, however it was opened.
        if (ownProject) projects::addRecent(recentFile(), project);
        const char* page = std::getenv("KHY_EDITOR_PAGE");
        // A folder to open: KHY_OPEN (./khy editor <folder>), or the program's first argument (Open with Khymera
        // Engine on a folder, a folder dropped on the program).
        std::string open;
        if (const char* asked = std::getenv("KHY_OPEN"); asked && *asked) open = asked;
        else if (!ownProject && !wrongProgram) open = projects::folderArgument();
        const bool assistantAlone = page && std::string(page) == "assistant"; // the popped-out chat (EditorAssistantUi.cpp)
        s.active = !assistantAlone && !ownProject && ((page && std::string(page) == "projects") || !open.empty() || wrongProgram || projects::startedAsEditor());
        if (s.active) {
            load(s);
            if (std::any_of(s.all.begin(), s.all.end(), [&](const projects::Project& p) { return openedAt(s, p.dir) != 0; })) {
                s.place = Place::Recent;
            } else {
                // The first time (EDITOR-GAPS G8, Kees: "think that I am an average person"): one sentence and one big
                // button, not fifty games at once. All projects is a click away on the left.
                s.firstRun = true;
                s.place = Place::Recent;
            }
            if (!open.empty() && openFolder(s, open) && m_app) m_app->window().postQuit();
            if (wrongProgram) {
                projects::addRecent(recentFile(), project); // listed under Recent, picked
                load(s);
                s.selected = canon(fs::path(project));
                s.place = Place::Recent;
                s.firstRun = false;
                s.status = "This program is the editor on its own: it runs no game's scripts, so " + fs::path(project).filename().string() +
                           " would open empty. Its game runs in its own program: press Open to edit it there.";
                s.statusBad = true;
                log::get("Editor")->warn("KHY_PROJECT_DIR={} given to the editor on its own: it runs no game scripts; the launcher shows it to open in its own program", project);
            }
        }
    }
    return s.active;
}

bool EditorModule::startScreen() {
    if (followBuild(state()) && m_app) { // a game built for Open: it opens, this window closes
        m_app->window().postQuit();
        return true;
    }
    if (!startScreenActive()) return false;
    StartState& s = state();
    {
        std::lock_guard<std::mutex> hold(s.picked);
        if (s.hasPick) {
            s.hasPick = false;
            if (!s.pickedFolder.empty() && openFolder(s, s.pickedFolder) && m_app) m_app->window().postQuit();
        }
        if (s.hasAdd) {
            s.hasAdd = false;
            if (!s.addedFolder.empty()) {
                const fs::path f = canon(s.addedFolder);
                if (std::find(s.prefs.folders.begin(), s.prefs.folders.end(), f) == s.prefs.folders.end()) s.prefs.folders.push_back(f);
                projects::writeLauncher(launcherFile(), s.prefs);
                load(s);
                s.place = Place::Folder;
                for (size_t i = 0; i < s.prefs.folders.size(); ++i)
                    if (s.prefs.folders[i] == f) s.folder = int(i);
            }
        }
        if (s.hasIcon) {
            s.hasIcon = false;
            std::string why;
            if (!s.pickedIcon.empty() && !s.selected.empty()) {
                if (projects::setIcon(s.selected, s.pickedIcon, &why)) {
                    s.status = "The icon is set.";
                    s.statusBad = false;
                } else {
                    s.status = why;
                    s.statusBad = true;
                }
                load(s);
            }
        }
    }
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos);
    gui::setNextWindowSize(vp->size);
    if (s.frames < 10) {
        ++s.frames;
        gui::setNextWindowFocus(); // in front of the game's own panels (the program behind is a game)
    }
    // No border round the window and no margins (Kees 2026-11-24: "a launcher should be compact", about 480p): the top bar
    // runs edge to edge, the three panes fill the rest.
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Night));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    gui::begin("Launcher###Start", nullptr,
               gui::WindowFlags::NoDecoration | gui::WindowFlags::NoMove | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking);
    gui::popStyleVar(2);
    gui::popStyleColor();
    // Text boxes and lists stand out from the dark page: a field you can type in must look like one.
    gui::pushStyleColor(gui::StyleColor::FrameBg, ui::colour(ui::Colour::Plum));
    gui::pushStyleColor(gui::StyleColor::FrameBgHovered, ui::colour(ui::Colour::Violet, 0.55f));
    const float width = vp->size.x;

    // The top bar, one line on its own colour: the logo and the engine's name on the left, New project and Open folder on
    // the right.
    const float barH = std::round(gui::frameHeight() + 0.6f * fs);
    {
        const glm::vec2 at = gui::cursorScreenPos();
        gui::DrawList dl = gui::windowDrawList();
        dl.addRectFilled(at, at + glm::vec2(width, barH), ui::colour(ui::Colour::Plum));
        dl.addLine(at + glm::vec2(0.0f, barH - 1.0f), at + glm::vec2(width, barH - 1.0f), ui::colour(ui::Colour::Violet, 0.8f), 1.0f);
        const float logo = std::max(24.0f, std::round(barH - 0.4f * fs));
        gui::setCursorScreenPos(at + glm::vec2(0.5f * fs, (barH - logo) * 0.5f));
        editor::engineLogo(logo);
        gui::sameLine(0.0f, 0.5f * fs);
        ui::pushFont(ui::Font::Heading);
        gui::setCursorScreenPos(glm::vec2(gui::cursorScreenPos().x, at.y + (barH - gui::fontSize()) * 0.5f));
        gui::textUnformatted(branding::kEngineName);
        gui::popFont();
        ui::explain(branding::kEngineName, "The launcher: pick a game to work on, or make a new one. Each game opens in its own window, with the editor around it.");
        gui::sameLine();
        gui::setCursorScreenPos(glm::vec2(gui::cursorScreenPos().x, at.y + (barH - gui::frameHeight()) * 0.5f));
        ui::pushFlatButtons(); // a bare icon beside the name (icon-only buttons have no fill at rest)
        if (ui::iconButton(tb::InfoCircle, "about", "About Khymera Engine", "The engine's logo, name and version: Khymera Engine, a product of Kreative Kompas."))
            m_aboutAsked = true;
        ui::popFlatButtons();
        gui::setCursorScreenPos(at + glm::vec2(0.0f, (barH - gui::frameHeight()) * 0.5f));
        // Right-aligned: measured, then placed from the right edge.
        const float newW = ui::buttonWidth(tb::Plus, "New project"), openW = ui::buttonWidth(tb::FolderOpen, "Open folder...");
        const float spacing = gui::style().itemSpacing.x;
        gui::setCursorScreenPos(glm::vec2(at.x + width - 0.5f * fs - newW - spacing - openW, at.y + (barH - gui::frameHeight()) * 0.5f));
        ui::pushIconTint(ui::colour(ui::Colour::Orange));
        if (ui::button(tb::Plus, "New project", "Make a new game: give it a name, and it opens, ready to play and change.") || s.askNew) {
            s.askNew = false;
            s.newProblem.clear();
            s.newWhere = 0;
            gui::openPopup("New project");
        }
        ui::popIconTint();
        gui::sameLine();
        if (ui::button(tb::FolderOpen, "Open folder...", "Open a game's folder from anywhere on this computer (the folder with its game.json)."))
            if (m_app)
                m_app->window().openFolderDialog(s.prefs.folders.empty() ? std::string() : s.prefs.folders.front().string(), [&s](const std::string& f) {
                    std::lock_guard<std::mutex> hold(s.picked);
                    s.pickedFolder = f;
                    s.hasPick = true;
                });
        gui::setCursorScreenPos(at + glm::vec2(0.0f, barH));
        gui::dummy(glm::vec2(0.0f, 0.0f));
    }
    aboutPopup();
    // New project: a name, and where (the first project folder unless you pick another).
    gui::setNextWindowPos(vp->pos + vp->size * 0.5f, gui::Cond::Appearing, glm::vec2(0.5f));
    if (gui::beginPopupModal("New project", nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        ui::heading(tb::Plus, "A new game");
        ui::hintf("A name, where it goes, and what it starts with. It opens in the editor, ready to change.");
        gui::dummy(glm::vec2(0.0f, 0.3f * fs));
        if (ui::beginProps("##newProps")) {
            ui::prop("Name", "What the game is called. Letters, digits and spaces: My Space Game.");
            gui::setNextItemWidth(fs * 22.0f);
            if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
            gui::inputTextWithHint("##newName", "My Game", s.newName, sizeof s.newName);
            ui::prop("Folder", "The project folder the new game's own folder goes in.");
            if (s.newWhere >= int(s.prefs.folders.size())) s.newWhere = 0;
            const std::string where = s.prefs.folders.empty() ? projects::myProjectsFolder().string() : s.prefs.folders[size_t(s.newWhere)].string();
            gui::setNextItemWidth(fs * 22.0f);
            if (gui::beginCombo("##newWhere", where.c_str())) {
                for (size_t i = 0; i < s.prefs.folders.size(); ++i)
                    if (gui::selectable(s.prefs.folders[i].string().c_str(), int(i) == s.newWhere)) s.newWhere = int(i);
                gui::endCombo();
            }
            ui::endProps();
        }
        // What it starts with: Blank unless you pick a starter kit (Kees 2026-11-24: "start completely empty").
        if (!s.kits.empty()) {
            gui::dummy(glm::vec2(0.0f, 0.3f * fs));
            gui::dummy(glm::vec2(fs * 30.0f, 0.0f)); // the box is as wide as the tiles need
            ui::titleBand(tb::Box, "Start with");
            // Two to a row: four kits one under another made the window taller than the compact launcher (480 high), and
            // the Name field went out of sight at the top (first-run click test, 2026-11-25).
            if (gui::beginTable("##kits", 2, gui::TableFlags::SizingStretchSame)) {
                for (const projects::Kit& k : s.kits) {
                    gui::tableNextColumn();
                    const ui::Icon icon = k.own ? tb::Package : k.name == "blank" ? tb::File : k.name.rfind("2d", 0) == 0 ? tb::LayoutGrid : tb::Cube;
                    if (ui::tile(icon, k.title.c_str(), k.description.c_str(), s.newKit == k.name, k.description.c_str())) s.newKit = k.name;
                }
                gui::endTable();
            }
            ui::hintf("File > Import Starter Kit... adds another kit later.");
        }
        const fs::path where = s.prefs.folders.empty() ? projects::myProjectsFolder() : s.prefs.folders[size_t(s.newWhere)];
        const std::string slug = projects::folderNameOf(s.newName);
        const std::string problem = projects::nameProblemIn(where, slug);
        if (!slug.empty()) {
            gui::textDisabled("Its folder:");
            gui::sameLine();
            ui::pushFont(ui::Font::Code);
            gui::textUnformatted((where / slug).string().c_str());
            gui::popFont();
        }
        if (!problem.empty() && s.newName[0]) ui::message(ui::Colour::Warn, problem.c_str());
        if (!s.newProblem.empty()) ui::message(ui::Colour::Bad, s.newProblem.c_str());
        // G151: Git or the engine's own history. Off is fine for everyone: every save keeps versions anyway, and Source
        // Control turns Git on later with one button.
        gui::beginDisabled(!git::available());
        ui::toggle(tb::GitBranch, "Use Git", &s.newGit,
                   git::available() ? "Make the game a Git repository (a .git folder, a first commit): commits and branches in Source Control. Off: the "
                                      "editor still keeps every saved version and restore points for you, and Git can be turned on later."
                                    : "Git is not installed on this computer (git-scm.com). The editor keeps the history itself; Git can be turned on later.");
        gui::endDisabled();
        gui::dummy(glm::vec2(0.0f, 0.3f * fs));
        gui::beginDisabled(!problem.empty());
        ui::pushIconTint(ui::colour(ui::Colour::Orange));
        const bool make = ui::button(tb::Check, "Make and open", "Makes the game's folder and opens it in the editor.") ||
                          (problem.empty() && gui::isKeyPressed(khy::Key::Return, false));
        ui::popIconTint();
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Close this without making anything. (Escape)") || gui::isKeyPressed(khy::Key::Escape, false)) gui::closeCurrentPopup();
        if (make && problem.empty()) {
            std::string error;
            std::error_code ec;
            khy::isolation::allowWritesIn(fs::path(where) / slug); // a new project, made where the person chose
            fs::create_directories(where, ec); // R7 allowed: the folder the person picked for new projects
            if (projects::makeIn(s.repo, where, slug, s.newName, s.newKit, &error)) {
                gui::closeCurrentPopup();
                if (s.newGit) {
                    std::string why;
                    if (!git::init(where / slug, &why)) log::get("Editor")->warn("New project: Git was not turned on: {} (Source Control can turn it on later)", why);
                }
                if (std::find(s.prefs.folders.begin(), s.prefs.folders.end(), where) == s.prefs.folders.end()) {
                    s.prefs.folders.insert(s.prefs.folders.begin(), where);
                    projects::writeLauncher(launcherFile(), s.prefs);
                }
                s.newName[0] = 0;
                load(s);
                if (openFolder(s, where / slug) && m_app) m_app->window().postQuit();
            } else {
                s.newProblem = error;
            }
        }
        gui::endPopup();
    }
    // The panes, a small gap from the edges: three columns, folders, cards, the picked one.
    const float gapEdge = 0.4f * fs;
    gui::setCursorPos(glm::vec2(gapEdge, gui::cursorPosY() + gapEdge));
    gui::beginChild("##startBody", glm::vec2(width - 2.0f * gapEdge, -gapEdge));
    if (!s.status.empty()) ui::message(s.statusBad ? ui::Colour::Bad : ui::Colour::Good, s.status.c_str());
    const float bodyW = gui::contentRegionAvail().x;
    const float leftW = std::clamp(bodyW * 0.22f, fs * 10.0f, fs * 14.0f), rightW = std::clamp(bodyW * 0.3f, fs * 15.0f, fs * 26.0f);
    gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Panel));
    gui::beginChild("##startFolders", glm::vec2(leftW, 0.0f), gui::ChildFlags::AlwaysUseWindowPadding);
    gui::popStyleColor();
    folderList(*this, m_app, s);
    gui::endChild();
    gui::sameLine();

    // The cards of the place picked on the left, found and sorted.
    std::vector<const projects::Project*> shown;
    const std::string filter = s.filter;
    if (s.place == Place::Folder && s.folder < int(s.inFolder.size())) {
        for (size_t i : s.inFolder[size_t(s.folder)])
            if (matches(s.all[i], filter)) shown.push_back(&s.all[i]);
    } else {
        for (const projects::Project& p : s.all)
            if (matches(p, filter) && (s.place != Place::Recent || openedAt(s, p.dir))) shown.push_back(&p);
    }
    if (s.sort == 0 || s.place == Place::Recent)
        std::stable_sort(shown.begin(), shown.end(), [&](const projects::Project* a, const projects::Project* b) { return openedAt(s, a->dir) > openedAt(s, b->dir); });
    else
        std::stable_sort(shown.begin(), shown.end(), [](const projects::Project* a, const projects::Project* b) { return lower(a->title) < lower(b->title); });

    gui::beginChild("##startCards", glm::vec2(-rightW - 0.4f * fs, 0.0f));
    {
        const char* placeName = s.place == Place::Recent ? "Recent" : s.place == Place::All ? "All projects" : nullptr;
        std::string folderTitle = s.place == Place::Folder && s.folder < int(s.prefs.folders.size()) ? s.prefs.folders[size_t(s.folder)].filename().string() : "";
        ui::heading(s.place == Place::Recent ? tb::History : s.place == Place::All ? tb::LayoutGrid : tb::Folder, placeName ? placeName : folderTitle.c_str());
        gui::sameLine();
        ui::badge(ui::Icon{}, (std::to_string(shown.size()) + (shown.size() == 1 ? " game" : " games")).c_str(), ui::Colour::Lilac);
        if (s.place == Place::Folder && s.folder < int(s.prefs.folders.size())) {
            ui::pushFont(ui::Font::Code);
            gui::textDisabled("%s", s.prefs.folders[size_t(s.folder)].string().c_str());
            gui::popFont();
        }
    }
    const bool welcomeOnly = s.firstRun && s.place == Place::Recent; // the first-run card alone: nothing to find or sort yet
    if (!welcomeOnly) {
    gui::setNextItemWidth(std::max(fs * 8.0f, gui::contentRegionAvail().x - fs * 9.0f - gui::frameHeight() - 2.0f * gui::style().itemSpacing.x));
    gui::inputTextWithHint("##startFilter", "Find a game (name, tag, idea)", s.filter, sizeof s.filter);
    uiprobe::noteName("Find a game");
    ui::explain("Find a game", "Type part of a name, tag or idea: the list below shows only the games whose name, title, tags or description hold these letters.");
    gui::sameLine();
    gui::setNextItemWidth(fs * 9.0f);
    {
        static const char* sorts[] = { "Last opened", "Name" };
        gui::combo("##sort", &s.sort, sorts, 2);
        ui::explain("Sort", "Last opened puts the game you worked on last first; Name sorts A to Z.");
    }
    gui::sameLine();
    if (ui::iconButton(tb::Refresh, "##startReload", "Read again", "Read every project folder again (after you copied a game into one).")) load(s);
    }

    gui::beginChild("##cardGrid", glm::vec2(0.0f, 0.0f));
    ui::pushFont(ui::Font::Heading);
    const float headingSize = gui::fontSize();
    gui::popFont();
    const float avail = gui::contentRegionAvail().x;
    const float gap = fs * 0.4f;
    const int columns = std::max(1, int((avail + gap) / (fs * 15.0f + gap)));
    const float cardW = std::floor((avail - gap * float(columns - 1)) / float(columns));
    bool quit = false;
    for (size_t i = 0; i < shown.size(); ++i) {
        if (i % size_t(columns)) gui::sameLine(0.0f, gap);
        bool twice = false;
        if (card(s, *shown[i], cardW, headingSize, shown[i]->dir == s.selected, &twice)) s.selected = shown[i]->dir;
        if (twice && openOrBuild(s, *shown[i])) quit = true;
        if (gui::beginPopupContextItem("##cardMenu")) {
            s.selected = shown[i]->dir;
            if (ui::menuItem(tb::PlayerPlay, "Open", "Enter", false, "Open this game in the editor.") && openOrBuild(s, *shown[i])) quit = true;
            if (ui::menuItem(tb::FolderOpen, "Show the folder", nullptr, false, "Open the game's folder in your file manager."))
                platform::openUrl("file://" + fs::absolute(shown[i]->dir).generic_string());
            gui::endPopup();
        }
        if ((i + 1) % size_t(columns) == 0 || i + 1 == shown.size()) gui::dummy(glm::vec2(0.0f, gap * 0.4f));
    }
    if (shown.empty()) {
        if (!filter.empty()) ui::emptyState(tb::Search, "Nothing matches", "Clear the search box to see every game.");
        else if (s.place == Place::Recent && s.firstRun) { if (firstRunCard(s)) quit = true; }
        else if (s.place == Place::Recent) ui::emptyState(tb::History, "Nothing opened yet", "Open a game from All projects, or make one with New project.");
        else if (s.place == Place::Folder) ui::emptyState(tb::Folder, "No games in this folder yet", "New project makes one here, or copy a game's folder in and press Read again.");
        else ui::emptyState(tb::Folder, "No games yet", "Press New project to make your first game, or Add a folder... where your games are.");
    }
    gui::endChild();
    gui::endChild();
    gui::sameLine();

    // The picked one.
    gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Panel));
    gui::beginChild("##startInfo", glm::vec2(0.0f, 0.0f), gui::ChildFlags::AlwaysUseWindowPadding);
    gui::popStyleColor();
    const projects::Project* picked = find(s, s.selected);
    if (!picked || std::find(shown.begin(), shown.end(), picked) == shown.end()) {
        picked = shown.empty() ? nullptr : shown.front();
        if (picked) s.selected = picked->dir;
    }
    if (picked) {
        if (details(m_app, s, *picked)) quit = true;
    } else {
        ui::emptyState(tb::HandFinger, "Pick a game", "Click a card to see it here. Double-click to open it.");
    }
    gui::endChild();
    gui::endChild();
    gui::popStyleColor(2);
    gui::end();
    if (quit && m_app) m_app->window().postQuit();
    return true;
}

} // namespace khy
