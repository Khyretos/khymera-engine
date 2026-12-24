// The editor's Docs panel (task 62, docs/EDITOR.md "The Docs panel"): the engine's Lua API with its sources and the
// cookbook recipes next to it. F1 on a word in the Code view, or on the picked node in the Node Graph view, opens it
// on that function; the sources and the recipes that use it open in the Code view at the line. Everything comes from
// the index built into the engine (khy/ApiDocs.h), so it works in any install.
// Its Game tab (G454) shows the open game's own design pages (khy/DesignDocs.h) with their pictures.
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "EditorCode.h"
#include "EditorWindows.h"
#include "khy/ApiDocs.h"
#include "khy/DesignDocs.h"
#include "khy/Isolation.h"
#include "khy/modules/ScriptModule.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"

#include <cstdio>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <functional>
#include <iterator>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;
using namespace editor_windows;

struct DocsViewState {
    bool recipes = false;          // the Recipes list instead of the Functions
    bool game = false;             // G454: the open game's own design pages instead of either
    std::string page;              // the picked design page's file
    std::string pageText;          // its text, read again when the file changes
    fs::file_time_type pageTime{};
    std::string missing;           // G617: a link on the page that names no file, said under the page until another is picked
    bool revealPage = false;       // G619: a link picked the page: scroll the list to its row once
    std::string pagesOf;           // the project the list below is of
    std::vector<fs::path> pages;   // its design pages, listed again every two seconds (a new page shows by itself)
    std::vector<std::string> titles; // each page's title, read with the list
    double pagesAt = -100.0;
    char filter[96] = {};
    std::string picked;            // the picked entry's qualified name
    std::string pickedRecipe;      // the picked recipe's file
    std::vector<std::string> back; // entries before this one (the Back button)
    int focusFrames = 0;
    std::string want;              // KHY_EDITOR_DOCS: pick this once the panel is up
    std::vector<std::string> steps; // KHY_EDITOR_DOCS_STEP: recipes, functions, search:<words>, recipe, source, back, code:, graph:, graphpick:, f1
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

namespace {

// The repository file for a path the index names ("engine/src/ScriptVM.cpp", "docs/cookbook/recipes/astar.lua"):
// where this install keeps its sources. Empty when it has none.
std::string repoFile(const std::string& rel) {
    std::vector<fs::path> roots;
    if (const char* r = dev::env("KHY_REPO")) roots.emplace_back(r);
#ifdef KHY_UI_SOURCE_DIR
    if (sourceFolderUsable(KHY_UI_SOURCE_DIR)) roots.push_back(fs::path(KHY_UI_SOURCE_DIR).parent_path().parent_path()); // <repo>/engine/ui
#endif
    std::error_code ec;
    roots.push_back(fs::current_path(ec));
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    for (fs::path p = exe.parent_path(); !p.empty() && p != p.root_path(); p = p.parent_path()) roots.push_back(p);
    for (const fs::path& root : roots) {
        const fs::path f = root / rel;
        if (fs::is_regular_file(f, ec)) return f.string();
    }
    return {};
}

const char* kindName(apidocs::Entry::Kind k) {
    switch (k) {
    case apidocs::Entry::Kind::Table: return "table";
    case apidocs::Entry::Kind::Hook: return "hook";
    default: return "function";
    }
}


// Functions, Recipes and (G454) Game: what the Docs panel's list shows.
void docsModes(DocsViewState& d) {
    bool onFunctions = !d.recipes && !d.game, onRecipes = d.recipes && !d.game, onGame = d.game;
    if (ui::toggle(tb::MathFunction, "Functions", &onFunctions, "Functions", "Every engine Lua table, function and hook, with its docs.")) {
        d.recipes = false;
        d.game = false;
    }
    gui::sameLine();
    if (ui::toggle(tb::Book, "Recipes", &onRecipes, "Recipes", "The cookbook's tested scripts, by chapter: pick one to read what it does and open it.")) {
        d.recipes = true;
        d.game = false;
    }
    gui::sameLine();
    if (ui::toggle(tb::DeviceGamepad2, "Game", &onGame, "Game",
                   "This game's own design pages: its notes (README, IDEA, TASKS) and every page in its docs/ folder, with their pictures. "
                   "The assistant reads them too (its design tool)."))
        d.game = true;
}

// The open game's design pages (G454): the list on the left, the picked page with its pictures on the right.
void gameDocs(DocsViewState& d, const std::string& project, const std::function<bool(const std::string&)>& open,
              const std::function<void(const std::string&)>& ask) {
    const fs::path root = project.empty() ? fs::path() : fs::path(project);
    if (d.pagesOf != project || gui::time() - d.pagesAt > 2.0) {
        d.pages = root.empty() ? std::vector<fs::path>{} : designdocs::pages(root);
        d.titles.clear();
        for (const fs::path& p : d.pages) d.titles.push_back(designdocs::title(p));
        d.pagesOf = project;
        d.pagesAt = gui::time();
    }
    const std::vector<fs::path>& pages = d.pages;
    ui::beginSplit("##docsSplit", 20.0f, 0.34f);
    gui::beginChild("##docslist", glm::vec2(0.0f, 0.0f));
    docsModes(d);
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##docsfilter", "Filter pages", d.filter, sizeof d.filter);
    ui::explain("Filter pages", "Shows only the design pages whose title or file name holds these letters (any case).");
    gui::beginChild("##docsrows", glm::vec2(0.0f, 0.0f));
    auto lower = [](std::string t) {
        std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return t;
    };
    const std::string filter = lower(d.filter);
    std::error_code ec;
    bool inDocs = false;
    for (size_t i = 0; i < pages.size(); ++i) {
        const fs::path& p = pages[i];
        const std::string relPath = fs::relative(p, root, ec).generic_string();
        const std::string& title = d.titles[i];
        if (!filter.empty() && lower(title).find(filter) == std::string::npos && lower(relPath).find(filter) == std::string::npos) continue;
        const bool docsPage = relPath.rfind("docs/", 0) == 0;
        if (docsPage && !inDocs) {
            inDocs = true;
            gui::separatorText("docs/");
        }
        gui::pushId(int(i));
        if (ui::selectable(docsPage ? tb::FileText : tb::Notes, title.c_str(), p.string() == d.page, relPath.c_str()) && p.string() != d.page) {
            d.page = p.string();
            d.pageText.clear();
            d.missing.clear();
        }
        if (d.revealPage && p.string() == d.page) { // G619: the page a link opened is lit in the list, scrolled into view
            if (!gui::isItemVisible()) gui::setScrollHereY(0.5f);
            d.revealPage = false;
        }
        gui::popId();
    }
    gui::endChild();
    gui::endChild();
    ui::splitNext();

    gui::beginChild("##docspage", glm::vec2(0.0f, 0.0f));
    if (root.empty()) {
        ui::emptyState(tb::DeviceGamepad2, "No game open", "Open a game: its design pages show here.");
    } else if (pages.empty() || !std::any_of(pages.begin(), pages.end(), [&](const fs::path& p) { return p.string() == d.page; })) {
        d.page.clear();
        ui::emptyState(tb::FileText, pages.empty() ? "No design pages yet" : "No page picked",
                       pages.empty() ? "Write the game's plan as Markdown pages in its docs/ folder, with the pictures beside them "
                                       "(a line ![the shop](shop.png) shows shop.png). They show here, and the assistant reads them "
                                       "when you ask it about the plan or to build what is missing."
                                     : "Pick a page in the list to read it here, with its pictures.");
        if (pages.empty() && ui::button(tb::FilePlus, "Start docs/design.md", "Makes docs/design.md in this game with headings to fill in, and opens it in the Code view.")) {
            const fs::path f = root / "docs" / "design.md";
            isolation::makeFolders(f.parent_path(), ec); // the editor writes only into the open project
            if (!fs::exists(f, ec)) {
                isolation::ofstream out(f);
                out << "# " << root.filename().string() << ": design\n\n## The idea\n\nWhat the player does, in a few lines.\n\n"
                       "## The core loop\n\n## Systems\n\nOne section a system: what it does, the numbers, what is still missing.\n\n"
                       "## Pictures\n\nPut sketches beside this page and show them with a line like ![the first level](level1.png).\n";
            }
            open(f.string());
        }
    } else {
        std::error_code tec;
        const fs::file_time_type t = fs::last_write_time(d.page, tec);
        if (d.pageText.empty() || t != d.pageTime) {
            std::ifstream in(d.page, std::ios::binary);
            d.pageText.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            d.pageTime = t;
        }
        if (ui::button(tb::Pencil, "Edit", "Opens the page in the Code view; this view follows every save.")) open(d.page);
        gui::sameLine();
        const std::string relPath = fs::relative(d.page, root, ec).generic_string();
        if (ui::button(tb::Sparkles, "Ask the assistant", "Puts a question about this page in the assistant's box (not sent): change it and press Enter."))
            ask("Read the design page " + relPath + " and compare it with the game's scripts: which systems it describes are still missing? Then build the first one.");
        gui::sameLine();
        gui::textDisabled("%s", relPath.c_str());
        gui::separator();
        gui::beginChild("##docspagetext", glm::vec2(0.0f, 0.0f));
        if (const std::string target = drawMarkdownPage(d.pageText, d.page); !target.empty()) {
            // A link to another page (G617): a design page opens here, any other file in the Code view.
            const fs::path file = designdocs::linkFile(fs::path(d.page), target);
            const auto linked = std::find_if(pages.begin(), pages.end(), [&](const fs::path& p) { return p.lexically_normal() == file; });
            if (!file.empty() && linked != pages.end()) {
                d.page = linked->string(); // as the list names it, so it stays picked there
                d.pageText.clear();
                d.missing.clear();
                d.revealPage = true; // its row may be scrolled out of sight in the list (G619)
            } else if (!file.empty() && fs::is_regular_file(file, ec)) {
                open(file.string());
            } else if (!file.empty()) {
                const std::string rel = fs::relative(file, root, ec).generic_string();
                d.missing = fs::is_directory(file, ec) ? "The link " + target + " names the folder " + rel + ": its pages are in the list on the left."
                                                       : "The link " + target + " goes nowhere: no file " + rel + ".";
            }
        }
        if (!d.missing.empty()) ui::message(ui::Colour::Warn, d.missing.c_str());
        gui::endChild();
    }
    gui::endChild();
    ui::endSplit();
}
} // namespace

DocsViewState& EditorModule::docsView() const {
    if (!m_docsView) m_docsView = std::make_shared<DocsViewState>();
    return *m_docsView;
}

// Opens the panel on `name` (a function, table or hook; a word the index doesn't know goes into the search box).
void EditorModule::showDocs(const std::string& name) {
    DocsViewState& d = docsView();
    m_showDocs = true;
    d.focusFrames = 30;
    d.want = name;
    if (name.empty()) return;
    if (const apidocs::Entry* e = apidocs::find(name)) {
        if (!d.picked.empty() && d.picked != e->qualified) d.back.push_back(d.picked);
        d.picked = e->qualified;
        d.recipes = false;
        d.filter[0] = '\0';
        d.want.clear();
    } else {
        std::snprintf(d.filter, sizeof d.filter, "%s", name.c_str());
        d.recipes = false;
        d.picked.clear();
        d.want.clear();
    }
    // G169 / row 62: asked for where the middle is a page or a tool (Code, Animation, Graph), a Docs panel docked beside the
    // Scene view would stay hidden: it comes down to the bottom panel.
    if (!(m_view == Workspace::Scene || m_view == Workspace::Assets) && docsInTheMiddle()) docsToTheBottom();
    focusWindow(kDocs);
}

void EditorModule::showMeHow(const char* function) {
    const std::string label = std::string("Show me how##howto_") + function;
    const float w = gui::calcTextSize("Show me how").x + gui::fontSize() * 3.0f;
    gui::setCursorPosX(std::max(gui::cursorPosX(), (gui::contentRegionAvail().x - w) * 0.5f));
    const std::string tip = std::string("Opens the Docs panel on ") + function + ": what it does, and the recipes (tested scripts) that use it, to copy into your game.";
    if (ui::button(tb::Book, label.c_str(), tip.c_str())) showDocs(function);
}

void EditorModule::demoNote(const char* demo) {
    // The editor download has no demos or games in it (Kees 2026-11-25: they are downloads of their own from the website),
    // so this names the demo and says where it comes from instead of a button to something that is not there.
    const std::string text = std::string("The ") + demo + " demo shows this panel filled. The demos are a separate download from the Kreative Kompas website.";
    const float width = std::min(gui::contentRegionAvail().x, gui::fontSize() * 34.0f);
    gui::setCursorPosX(gui::cursorPosX() + std::max(0.0f, (gui::contentRegionAvail().x - width) * 0.5f));
    gui::pushTextWrapPos(gui::cursorPosX() + width);
    gui::textDisabled("%s", text.c_str());
    gui::popTextWrapPos();
}

void EditorModule::docsStep(DocsViewState& d) {
    if (!d.stepsRead) {
        d.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_DOCS_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) d.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (d.stepNext >= d.steps.size() || m_openFrames < 3 || ++d.stepWait < 60) return;
    d.stepWait = 0;
    const std::string s = d.steps[d.stepNext++];
    if (s == "recipes") {
        d.recipes = true;
        d.game = false;
    } else if (s == "functions") {
        d.recipes = false;
        d.game = false;
    } else if (s == "game") {
        d.game = true;
    } else if (s.rfind("page:", 0) == 0) { // page:<file name or path end>: the first design page whose path ends so
        d.game = true;
        auto* scripts = m_app->getModule<ScriptModule>();
        for (const fs::path& p : designdocs::pages(scripts ? scripts->projectFolder() : std::string()))
            if (p.generic_string().ends_with(s.substr(5))) {
                d.page = p.string();
                d.pageText.clear();
                break;
            }
    }
    else if (s.rfind("search:", 0) == 0) {
        std::snprintf(d.filter, sizeof d.filter, "%s", s.c_str() + 7);
        d.recipes = false;
    } else if (s == "recipe") { // the first recipe that uses the picked function
        if (const apidocs::Entry* e = apidocs::find(d.picked); e && !e->examples.empty()) {
            if (const apidocs::Recipe* r = apidocs::recipeFor(e->examples[0].path)) {
                d.pickedRecipe = r->file;
                d.recipes = true;
            }
        }
    } else if (s == "source") { // the picked function's first source, open in the Code view
        if (const apidocs::Entry* e = apidocs::find(d.picked); e && !e->sources.empty()) {
            const std::string f = repoFile(e->sources[0].path);
            if (!f.empty() && openCode(f)) codeGoTo(code(), f, e->sources[0].line, 1);
        }
    } else if (s == "back") {
        if (!d.back.empty()) {
            d.picked = d.back.back();
            d.back.pop_back();
        }
    } else if (s.rfind("code:", 0) == 0) { // code:<file>:<line>:<column>: the Code view on that file, the cursor there
        const size_t c2 = s.rfind(':'), c1 = c2 == std::string::npos || c2 < 6 ? std::string::npos : s.rfind(':', c2 - 1);
        if (c1 != std::string::npos && c1 > 5) {
            const std::string f = s.substr(5, c1 - 5);
            if (openCode(f)) codeGoTo(code(), f, khy::toInt(s.c_str() + c1 + 1), khy::toInt(s.c_str() + c2 + 1));
        }
    } else if (s.rfind("graph:", 0) == 0) { // graph:<example>: the Node Graph view on an example graph
        runCommand("graph.example." + s.substr(6));
    } else if (s.rfind("graphpick:", 0) == 0) { // graphpick:<text>: the first node whose type holds the text, picked
        if (!graphPick(s.substr(10))) log::get(name())->warn("KHY_EDITOR_DOCS_STEP: no node of type '{}' in the graph", s.substr(10));
    } else if (s == "f1") { // what F1 does: Docs on the word at the cursor or the picked node
        docsHelp();
    } else {
        log::get(name())->warn("KHY_EDITOR_DOCS_STEP: unknown step '{}' (recipes, functions, game, page:<file>, search:<words>, recipe, source, back, "
                               "code:<file>:<line>:<column>, graph:<example>, graphpick:<text>, f1)", s);
    }
}

void EditorModule::docsPanel() {
    DocsViewState& d = docsView();
    if (d.focusFrames > 0 && m_showDocs) {
        --d.focusFrames;
        focusWindow(kDocs);
    }
    if (!m_showDocs) return;
    docsStep(d);
    const std::string title = std::string(ui::utf8(tb::Book).s) + "  Docs" + kDocs;
    if (!gui::begin(title.c_str(), &m_showDocs)) {
        gui::end();
        return;
    }
    if (d.game) {
        auto* scripts = m_app->getModule<ScriptModule>();
        gameDocs(d, scripts ? scripts->projectFolder() : std::string(), [this](const std::string& f) { return openCode(f); },
                 [this](const std::string& ask) { assistantDraft(ask); });
        gui::end();
        return;
    }
    if (apidocs::entries().empty()) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("This build has no API index (built without Lua), so there are no docs to show.");
        gui::popTextWrapPos();
        gui::end();
        return;
    }
    ui::beginSplit("##docsSplit", 20.0f, 0.34f);
    gui::beginChild("##docslist", glm::vec2(0.0f, 0.0f));
    docsModes(d);
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##docsfilter", d.recipes ? "Filter recipes" : "Search", d.filter, sizeof d.filter);
    ui::explain(d.recipes ? "Filter recipes" : "Search functions",
                d.recipes ? "Shows only the cookbook recipes whose name or chapter holds these letters (any case)."
                          : "Finds Lua functions, tables and hooks by name or by words in their docs, best match first (any case).");
    gui::beginChild("##docsrows", glm::vec2(0.0f, 0.0f));
    if (!d.recipes) {
        const std::vector<const apidocs::Entry*> rows = d.filter[0] ? apidocs::search(d.filter, 400) : [] {
            std::vector<const apidocs::Entry*> all;
            for (const apidocs::Entry& e : apidocs::entries()) all.push_back(&e);
            return all;
        }();
        gui::ListClipper clip;
        clip.begin(int(rows.size()));
        while (clip.step())
            for (int i = clip.displayStart; i < clip.displayEnd; ++i) {
                const apidocs::Entry& e = *rows[size_t(i)];
                gui::pushId(int(i));
                const ui::Icon icon = e.kind == apidocs::Entry::Kind::Table ? tb::Braces
                                      : e.kind == apidocs::Entry::Kind::Hook ? tb::Bolt : tb::MathFunction;
                if (ui::selectable(icon, (e.qualified + "##row").c_str(), e.qualified == d.picked, e.tip.c_str()) && e.qualified != d.picked) {
                    if (!d.picked.empty()) d.back.push_back(d.picked);
                    d.picked = e.qualified;
                }
                gui::popId();
            }
        if (rows.empty()) gui::textDisabled("Nothing matches. Try fewer words, or part of a name.");
    } else {
        std::string chapter;
        bool open = true;
        const std::string filter = d.filter;
        for (const apidocs::Recipe& r : apidocs::recipes()) {
            if (!filter.empty() && r.title.find(filter) == std::string::npos && r.summary.find(filter) == std::string::npos && r.file.find(filter) == std::string::npos)
                continue;
            if (r.chapter != chapter) {
                chapter = r.chapter;
                open = gui::collapsingHeader((chapter + "##chapter").c_str(), filter.empty() ? 0 : gui::TreeNodeFlags::DefaultOpen);
            }
            if (!open) continue;
            gui::pushId(r.id.c_str());
            if (ui::selectable(tb::FileCode, r.title.c_str(), r.file == d.pickedRecipe, r.summary.c_str())) d.pickedRecipe = r.file;
            gui::popId();
        }
    }
    gui::endChild();
    gui::endChild();
    ui::splitNext();

    gui::beginChild("##docspage", glm::vec2(0.0f, 0.0f));
    auto openAt = [&](const std::string& rel, int line, const char* what) {
        const std::string f = repoFile(rel);
        if (f.empty()) {
            gui::beginDisabled();
            ui::selectable(tb::File, (what + std::string(" (not in this install)##") + rel).c_str(), false, "This install has no copy of the file.");
            gui::endDisabled();
        } else if (ui::selectable(tb::FileArrowRight, what, false, "Opens it in the Code view at the line.")) {
            if (openCode(f)) codeGoTo(code(), f, line, 1);
        }
    };
    if (d.recipes) {
        const apidocs::Recipe* r = nullptr;
        for (const apidocs::Recipe& x : apidocs::recipes())
            if (x.file == d.pickedRecipe) r = &x;
        if (!r) {
            ui::emptyState(tb::Book, "No recipe picked", "A recipe is a tested script with what it teaches. Pick one in the list to read it, open it and run it.");
        } else {
            ui::heading(tb::FileCode, r->title.c_str());
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("%s", r->chapter.c_str());
            gui::textUnformatted(r->summary.c_str());
            gui::popTextWrapPos();
            if (ui::button(tb::FileArrowRight, "Open the script", "Opens the recipe in the Code view.")) {
                const std::string f = repoFile(r->file);
                if (!f.empty()) openCode(f);
            }
            if (!r->page.empty()) {
                gui::sameLine();
                if (ui::button(tb::Book, "Cookbook page", "Opens the chapter's page, with the pictures, in the Code view's Markdown preview.")) {
                    const std::string f = repoFile(r->page);
                    if (!f.empty()) openCode(f);
                }
            }
            if (!r->functions.empty()) {
                gui::separatorText("Uses");
                for (const std::string& fn : r->functions) {
                    gui::pushId(fn.c_str());
                    if (apidocs::find(fn) && ui::selectable(tb::MathFunction, fn.c_str(), false, "Its docs.")) {
                        if (!d.picked.empty()) d.back.push_back(d.picked);
                        d.picked = fn;
                        d.recipes = false;
                    }
                    gui::popId();
                }
            }
        }
        gui::endChild();
        ui::endSplit();
        gui::end();
        return;
    }
    const apidocs::Entry* e = d.picked.empty() ? nullptr : apidocs::find(d.picked);
    if (!e) {
        ui::emptyState(tb::MathFunction, "No function picked", "Pick one in the list, or put the cursor on a name in the Code view and press F1. In the Node Graph view, F1 on a picked block opens the function it calls.");
        gui::endChild();
        ui::endSplit();
        gui::end();
        return;
    }
    if (!d.back.empty()) {
        if (ui::button(tb::ArrowLeft, "Back", "The entry before this one.")) {
            d.picked = d.back.back();
            d.back.pop_back();
        }
        gui::sameLine();
    }
    ui::heading(tb::MathFunction, e->qualified.c_str());
    gui::textDisabled("%s%s%s", kindName(e->kind), e->side.empty() ? "" : ", ", e->side.c_str());
    gui::pushTextWrapPos(0.0f);
    if (!e->signature.empty() && e->kind != apidocs::Entry::Kind::Table) gui::textUnformatted(e->signature.c_str());
    if (!e->doc.empty()) gui::textUnformatted(e->doc.c_str());
    else if (!e->tip.empty()) gui::textUnformatted(e->tip.c_str());
    gui::popTextWrapPos();
    auto paramTable = [&](const char* label, const std::vector<apidocs::Param>& ps) {
        if (ps.empty()) return;
        const std::string count = std::to_string(ps.size()) + (ps.size() == 1 ? " item" : " items");
        if (!ui::section(tb::Parentheses, label, true, "", count.c_str())) return;
        if (gui::beginTable(label, 3, gui::TableFlags::RowBg | gui::TableFlags::SizingStretchProp)) {
            for (const apidocs::Param& p : ps) {
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::textUnformatted((p.name + (p.optional ? "?" : "")).c_str());
                gui::tableSetColumnIndex(1);
                gui::textDisabled("%s", p.type.c_str());
                gui::tableSetColumnIndex(2);
                gui::pushTextWrapPos(0.0f);
                gui::textUnformatted(p.doc.c_str());
                gui::popTextWrapPos();
            }
            gui::endTable();
        }
        ui::endSection();
    };
    paramTable(e->kind == apidocs::Entry::Kind::Hook ? "Arguments" : "Parameters", e->params);
    paramTable("Returns", e->returns);
    if (!e->errors.empty()) {
        const std::string n = std::to_string(e->errors.size()) + (e->errors.size() == 1 ? " error" : " errors");
        if (ui::section(tb::AlertTriangle, "Errors", true, "What it complains about.", n.c_str())) {
            for (const std::string& er : e->errors) gui::bulletText("%s", er.c_str());
            ui::endSection();
        }
    }
    if (!e->example.empty()) {
        if (ui::section(tb::Code, "Example", true, "A short use of it.")) {
            if (ui::button(tb::Copy, "Copy", "Copies the example to the clipboard.")) gui::setClipboardText(e->example.c_str());
            gui::textUnformatted(e->example.c_str());
            ui::endSection();
        }
    }
    if (!e->sources.empty()) {
        const std::string n = std::to_string(e->sources.size()) + (e->sources.size() == 1 ? " file" : " files");
        if (ui::section(tb::FileArrowRight, "Where it lives", true, "The source files; click one to open it in the Code view.", n.c_str())) {
            for (size_t i = 0; i < e->sources.size(); ++i) {
                gui::pushId(int(i));
                openAt(e->sources[i].path, e->sources[i].line, (e->sources[i].path + ":" + std::to_string(e->sources[i].line)).c_str());
                gui::popId();
            }
            ui::endSection();
        }
    }
    if (!e->examples.empty()) {
        const std::string n = std::to_string(e->examples.size()) + (e->examples.size() == 1 ? " recipe" : " recipes");
        if (ui::section(tb::Book, "Recipes that use it", false, "Cookbook scripts that call it; click one to open it.", n.c_str())) {
        for (size_t i = 0; i < e->examples.size() && i < 24; ++i) {
            const apidocs::Where& w = e->examples[i];
            const apidocs::Recipe* r = apidocs::recipeFor(w.path);
            gui::pushId(int(i) + 1000);
            openAt(w.path, w.line, ((r ? r->title : w.path) + "  " + fs::path(w.path).filename().string() + ":" + std::to_string(w.line)).c_str());
            gui::popId();
        }
        if (e->examples.size() > 24) gui::textDisabled("and %zu more (the Recipes list has them all)", e->examples.size() - 24);
        ui::endSection();
        }
    }
    gui::endChild();
    ui::endSplit();
    gui::end();
}

// For Search Everything (EditorSearchUi.cpp): the cookbook's files.
std::string docsRepoFile(const std::string& rel);
std::string docsRepoFile(const std::string& rel) { return repoFile(rel); }

std::string EditorModule::openManual() {
    std::error_code ec;
    if (const char* base = runtimeBasePath()) {
        const fs::path page = fs::path(base) / "manual" / "index.html";
        if (fs::is_regular_file(page, ec)) {
            const std::string where = fs::absolute(page, ec).generic_string();
            const std::string url = (where.rfind('/', 0) == 0 ? "file://" : "file:///") + where; // file:///C:/... on Windows
            std::string error;
            if (platform::openUrl(url, &error)) {
                log::get(name())->info("Manual: {}", url);
                return url;
            }
            log::get(name())->warn("Manual: can't open {} ({}): the Markdown pages instead", url, error);
        }
    }
    if (const std::string md = repoFile("docs/manual/index.md"); !md.empty() && openCode(md)) {
        log::get(name())->info("Manual: {} (no runtime/manual/ next to the program: build khy_manual)", md);
        return md;
    }
    const std::string site = "https://khyretos.github.io/khymera-engine/";
    platform::openUrl(site);
    log::get(name())->info("Manual: {} (no manual next to the program)", site);
    return site;
}

// F1: the Code view's word at the cursor, the Node Graph view's picked node, or just the panel.
void EditorModule::docsHelp() {
    std::string word;
    if (m_tab == Tab::Code) word = codeWordAtCursor(code());
    else if (m_tab == Tab::Graph) word = graphSelectedName();
    showDocs(word);
}

} // namespace khy
