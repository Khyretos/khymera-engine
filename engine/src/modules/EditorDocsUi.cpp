// The editor's Docs panel (task 62, docs/EDITOR.md "The Docs panel"): the engine's Lua API with its sources and the
// cookbook recipes next to it. F1 on a word in the Code view, or on the picked node in the Node Graph view, opens it
// on that function; the sources and the recipes that use it open in the Code view at the line. Everything comes from
// the index built into the engine (kke/ApiDocs.h), so it works in any install.
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "EditorCode.h"
#include "EditorWindows.h"
#include "kke/ApiDocs.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"

#include <cstdio>
#include <imgui.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
namespace fs = std::filesystem;
using namespace editor_windows;

struct DocsViewState {
    bool recipes = false;          // the Recipes list instead of the Functions
    char filter[96] = {};
    std::string picked;            // the picked entry's qualified name
    std::string pickedRecipe;      // the picked recipe's file
    std::vector<std::string> back; // entries before this one (the Back button)
    int focusFrames = 0;
    std::string want;              // KKE_EDITOR_DOCS: pick this once the panel is up
    std::vector<std::string> steps; // KKE_EDITOR_DOCS_STEP: recipes, functions, search:<words>, recipe, source, back, code:, graph:, graphpick:, f1
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

namespace {

// The repository file for a path the index names ("engine/src/ScriptVM.cpp", "docs/cookbook/recipes/astar.lua"):
// where this install keeps its sources. Empty when it has none.
std::string repoFile(const std::string& rel) {
    std::vector<fs::path> roots;
    if (const char* r = dev::env("KKE_REPO")) roots.emplace_back(r);
#ifdef KKE_UI_SOURCE_DIR
    roots.push_back(fs::path(KKE_UI_SOURCE_DIR).parent_path().parent_path()); // <repo>/engine/ui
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
    focusWindow(kDocs);
}

void EditorModule::docsStep(DocsViewState& d) {
    if (!d.stepsRead) {
        d.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_DOCS_STEP")) {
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
    if (s == "recipes") d.recipes = true;
    else if (s == "functions") d.recipes = false;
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
            if (openCode(f)) codeGoTo(code(), f, kke::toInt(s.c_str() + c1 + 1), kke::toInt(s.c_str() + c2 + 1));
        }
    } else if (s.rfind("graph:", 0) == 0) { // graph:<example>: the Node Graph view on an example graph
        runCommand("graph.example." + s.substr(6));
    } else if (s.rfind("graphpick:", 0) == 0) { // graphpick:<text>: the first node whose type holds the text, picked
        if (!graphPick(s.substr(10))) log::get(name())->warn("KKE_EDITOR_DOCS_STEP: no node of type '{}' in the graph", s.substr(10));
    } else if (s == "f1") { // what F1 does: Docs on the word at the cursor or the picked node
        docsHelp();
    } else {
        log::get(name())->warn("KKE_EDITOR_DOCS_STEP: unknown step '{}' (recipes, functions, search:<words>, recipe, source, back, "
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
    const std::string title = std::string(ui::utf8(nf::CodBook).s) + "  Docs" + kDocs;
    if (!ImGui::Begin(title.c_str(), &m_showDocs)) {
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    if (apidocs::entries().empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("This build has no API index (built without Lua), so there are no docs to show.");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    const float listW = std::max(fs * 18.0f, ImGui::GetContentRegionAvail().x * 0.34f);
    ImGui::BeginChild("##docslist", ImVec2(listW, 0.0f));
    bool onFunctions = !d.recipes, onRecipes = d.recipes;
    if (ui::toggle(nf::CodSymbolMethod, "Functions", &onFunctions, "Functions", "Every engine Lua table, function and hook, with its docs.")) d.recipes = false;
    ImGui::SameLine();
    if (ui::toggle(nf::CodBook, "Recipes", &onRecipes, "Recipes", "The cookbook's tested scripts, by chapter: pick one to read what it does and open it.")) d.recipes = true;
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##docsfilter", d.recipes ? "Filter recipes" : "Search the API (words)", d.filter, sizeof d.filter);
    ImGui::BeginChild("##docsrows", ImVec2(0.0f, 0.0f));
    if (!d.recipes) {
        const std::vector<const apidocs::Entry*> rows = d.filter[0] ? apidocs::search(d.filter, 400) : [] {
            std::vector<const apidocs::Entry*> all;
            for (const apidocs::Entry& e : apidocs::entries()) all.push_back(&e);
            return all;
        }();
        ImGuiListClipper clip;
        clip.Begin(int(rows.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const apidocs::Entry& e = *rows[size_t(i)];
                ImGui::PushID(int(i));
                const ui::Icon icon = e.kind == apidocs::Entry::Kind::Table ? nf::CodSymbolNamespace
                                      : e.kind == apidocs::Entry::Kind::Hook ? nf::CodSymbolEvent : nf::CodSymbolMethod;
                if (ui::selectable(icon, (e.qualified + "##row").c_str(), e.qualified == d.picked, e.tip.c_str()) && e.qualified != d.picked) {
                    if (!d.picked.empty()) d.back.push_back(d.picked);
                    d.picked = e.qualified;
                }
                ImGui::PopID();
            }
        if (rows.empty()) ImGui::TextDisabled("Nothing matches. Try fewer words.");
    } else {
        std::string chapter;
        bool open = true;
        const std::string filter = d.filter;
        for (const apidocs::Recipe& r : apidocs::recipes()) {
            if (!filter.empty() && r.title.find(filter) == std::string::npos && r.summary.find(filter) == std::string::npos && r.file.find(filter) == std::string::npos)
                continue;
            if (r.chapter != chapter) {
                chapter = r.chapter;
                open = ImGui::CollapsingHeader((chapter + "##chapter").c_str(), filter.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen);
            }
            if (!open) continue;
            ImGui::PushID(r.id.c_str());
            if (ui::selectable(nf::CodFileCode, r.title.c_str(), r.file == d.pickedRecipe, r.summary.c_str())) d.pickedRecipe = r.file;
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##docspage", ImVec2(0.0f, 0.0f));
    auto openAt = [&](const std::string& rel, int line, const char* what) {
        const std::string f = repoFile(rel);
        if (f.empty()) {
            ImGui::BeginDisabled();
            ui::selectable(nf::CodFile, (what + std::string(" (not in this install)##") + rel).c_str(), false, "This install has no copy of the file.");
            ImGui::EndDisabled();
        } else if (ui::selectable(nf::CodGoToFile, what, false, "Opens it in the Code view at the line.")) {
            if (openCode(f)) codeGoTo(code(), f, line, 1);
        }
    };
    if (d.recipes) {
        const apidocs::Recipe* r = nullptr;
        for (const apidocs::Recipe& x : apidocs::recipes())
            if (x.file == d.pickedRecipe) r = &x;
        if (!r) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Pick a recipe: a tested script with what it teaches. Open it to read and run it.");
            ImGui::PopTextWrapPos();
        } else {
            ui::heading(nf::CodFileCode, r->title.c_str());
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", r->chapter.c_str());
            ImGui::TextUnformatted(r->summary.c_str());
            ImGui::PopTextWrapPos();
            if (ui::button(nf::CodGoToFile, "Open the script", "Opens the recipe in the Code view.")) {
                const std::string f = repoFile(r->file);
                if (!f.empty()) openCode(f);
            }
            if (!r->page.empty()) {
                ImGui::SameLine();
                if (ui::button(nf::CodBook, "Cookbook page", "Opens the chapter's page, with the pictures, in the Code view's Markdown preview.")) {
                    const std::string f = repoFile(r->page);
                    if (!f.empty()) openCode(f);
                }
            }
            if (!r->functions.empty()) {
                ImGui::SeparatorText("Uses");
                for (const std::string& fn : r->functions) {
                    ImGui::PushID(fn.c_str());
                    if (apidocs::find(fn) && ui::selectable(nf::CodSymbolMethod, fn.c_str(), false, "Its docs.")) {
                        if (!d.picked.empty()) d.back.push_back(d.picked);
                        d.picked = fn;
                        d.recipes = false;
                    }
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    const apidocs::Entry* e = d.picked.empty() ? nullptr : apidocs::find(d.picked);
    if (!e) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Pick a function in the list, or put the cursor on a name in the Code view and press F1. In the Node Graph view, F1 on a picked "
                            "block opens the function it calls.");
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    if (!d.back.empty()) {
        if (ui::button(nf::CodArrowLeft, "Back", "The entry before this one.")) {
            d.picked = d.back.back();
            d.back.pop_back();
        }
        ImGui::SameLine();
    }
    ui::heading(nf::CodSymbolMethod, e->qualified.c_str());
    ImGui::TextDisabled("%s%s%s", kindName(e->kind), e->side.empty() ? "" : ", ", e->side.c_str());
    ImGui::PushTextWrapPos(0.0f);
    if (!e->signature.empty() && e->kind != apidocs::Entry::Kind::Table) ImGui::TextUnformatted(e->signature.c_str());
    if (!e->doc.empty()) ImGui::TextUnformatted(e->doc.c_str());
    else if (!e->tip.empty()) ImGui::TextUnformatted(e->tip.c_str());
    ImGui::PopTextWrapPos();
    auto paramTable = [&](const char* label, const std::vector<apidocs::Param>& ps) {
        if (ps.empty()) return;
        ImGui::SeparatorText(label);
        if (ImGui::BeginTable(label, 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const apidocs::Param& p : ps) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted((p.name + (p.optional ? "?" : "")).c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", p.type.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(p.doc.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::EndTable();
        }
    };
    paramTable(e->kind == apidocs::Entry::Kind::Hook ? "Arguments" : "Parameters", e->params);
    paramTable("Returns", e->returns);
    if (!e->errors.empty()) {
        ImGui::SeparatorText("Errors");
        for (const std::string& er : e->errors) ImGui::BulletText("%s", er.c_str());
    }
    if (!e->example.empty()) {
        ImGui::SeparatorText("Example");
        if (ui::button(nf::CodCopy, "Copy", "Copies the example to the clipboard.")) ImGui::SetClipboardText(e->example.c_str());
        ImGui::TextUnformatted(e->example.c_str());
    }
    if (!e->sources.empty()) {
        ImGui::SeparatorText("Where it lives");
        for (size_t i = 0; i < e->sources.size(); ++i) {
            ImGui::PushID(int(i));
            openAt(e->sources[i].path, e->sources[i].line, (e->sources[i].path + ":" + std::to_string(e->sources[i].line)).c_str());
            ImGui::PopID();
        }
    }
    if (!e->examples.empty()) {
        ImGui::SeparatorText("Recipes that use it");
        for (size_t i = 0; i < e->examples.size() && i < 24; ++i) {
            const apidocs::Where& w = e->examples[i];
            const apidocs::Recipe* r = apidocs::recipeFor(w.path);
            ImGui::PushID(int(i) + 1000);
            openAt(w.path, w.line, ((r ? r->title : w.path) + "  " + fs::path(w.path).filename().string() + ":" + std::to_string(w.line)).c_str());
            ImGui::PopID();
        }
        if (e->examples.size() > 24) ImGui::TextDisabled("and %zu more (the Recipes list has them all)", e->examples.size() - 24);
    }
    ImGui::EndChild();
    ImGui::End();
}

// F1: the Code view's word at the cursor, the Node Graph view's picked node, or just the panel.
void EditorModule::docsHelp() {
    std::string word;
    if (m_tab == Tab::Code) word = codeWordAtCursor(code());
    else if (m_tab == Tab::Graph) word = graphSelectedName();
    showDocs(word);
}

} // namespace kke
