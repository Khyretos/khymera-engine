// Search Everything (task 158-40i, docs/EDITOR.md "Search everything"): one fuzzy search over everything the editor
// knows, used by the big search box (the command centre, Ctrl+P, Shift twice) and the Search side bar. The idea is
// IntelliJ's Search Everywhere (one box for actions, settings, files and symbols, https://www.jetbrains.com/help/idea/
// searching-everywhere.html) and VS Code's settings search, which takes you to the setting it found.
#include "khy/modules/EditorModule.h"

#include "khy/ApiDocs.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""

namespace {

namespace tb = ui::icons::tb;
namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

// One named part of a panel, from tools/editor/gen_search_index.py.
struct Control {
    const char* name;
    const char* tip;
    const char* panel;
    const char* command;
};
constexpr Control kControls[] = {
#include "EditorSearchIndex.inc"
};

// The manual's pages as runtime/manual/search.js lists them (tools/docs_site/offline_manual.py).
struct ManualPage {
    std::string url, title;
    std::vector<std::pair<std::string, std::string>> heads; // (anchor, heading)
};
struct Manual {
    bool read = false;
    fs::path dir;
    std::vector<ManualPage> pages;
};

Manual& manual() {
    static Manual m;
    if (m.read) return m;
    m.read = true;
    const char* base = runtimeBasePath();
    if (!base) return m;
    m.dir = fs::path(base) / "manual";
    std::ifstream in(m.dir / "search.js", std::ios::binary);
    if (!in) return m;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    const size_t open = text.find('['), close = text.rfind(']');
    if (open == std::string::npos || close == std::string::npos || close < open) return m;
    const nlohmann::json j = nlohmann::json::parse(text.substr(open, close - open + 1), nullptr, false);
    if (!j.is_array()) return m;
    for (const auto& p : j) {
        if (!p.is_object()) continue;
        ManualPage page{ p.value("u", std::string()), p.value("t", std::string()), {} };
        if (const auto h = p.find("h"); h != p.end() && h->is_array())
            for (const auto& x : *h)
                if (x.is_array() && x.size() == 2 && x[0].is_string() && x[1].is_string()) page.heads.emplace_back(x[0].get<std::string>(), x[1].get<std::string>());
        m.pages.push_back(std::move(page));
    }
    return m;
}

std::string fileUrl(const fs::path& p, const std::string& anchor) {
    std::error_code ec;
    const std::string where = fs::absolute(p, ec).generic_string();
    return (where.rfind('/', 0) == 0 ? "file://" : "file:///") + where + (anchor.empty() ? "" : "#" + anchor);
}

ui::Icon iconForFile(const std::string& name) {
    std::string ext = fs::path(name).extension().string();
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".lua") return nf::SetiLua;
    if (ext == ".json" || ext == ".kkb") return tb::Json;
    if (ext == ".md") return nf::SetiMarkdown;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".ktx2" || ext == ".hdr" || ext == ".tga") return nf::SetiImage;
    if (ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac") return nf::SetiAudio;
    if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj" || ext == ".vrm") return tb::Package;
    if (ext == ".rml" || ext == ".rcss" || ext == ".html" || ext == ".css") return nf::SetiHtml;
    return tb::File;
}

std::string lower(std::string_view t) {
    std::string out(t);
    for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// For long names (a control's, a recipe's, a manual heading): every word of the query must be in the name (a letter
// scattered over a long title is no match), the fuzzy score ranking them. A word only in the tooltip counts for little.
int scoreOf(std::string_view q, std::string_view name, std::string_view tip = {}) {
    const std::string low = lower(name), lowTip = lower(tip);
    bool inName = true, inTip = !tip.empty();
    std::istringstream words{ lower(q) };
    for (std::string w; words >> w;) {
        inName = inName && low.find(w) != std::string::npos;
        inTip = inTip && lowTip.find(w) != std::string::npos;
    }
    if (inName) return std::max(editor::fuzzyScore(q, name), 2) + 10;
    return inTip ? 1 : -1;
}

} // namespace

std::vector<EditorModule::SearchHit> EditorModule::searchEverything(const std::string& query, const std::vector<Item>& items, size_t perGroup) {
    std::string q = query;
    while (!q.empty() && q.front() == ' ') q.erase(q.begin());
    while (!q.empty() && q.back() == ' ') q.pop_back();
    std::vector<SearchHit> all;
    if (q.empty()) return all;
    std::vector<SearchHit> group;
    auto flush = [&](const char* name) {
        std::stable_sort(group.begin(), group.end(), [](const SearchHit& a, const SearchHit& b) { return a.score > b.score; });
        if (group.size() > perGroup) group.resize(perGroup);
        for (SearchHit& h : group) {
            h.group = name;
            all.push_back(std::move(h));
        }
        group.clear();
    };
    // Commands: every view, panel, tool and menu action.
    for (const editor::Command* c : m_commands.search(q)) {
        const int s = std::max(scoreOf(q, c->title), 1);
        group.push_back({ {}, c->icon, c->category + ": " + c->title, c->shortcut, c->tip, c->tint, s + 5, m_commands.isEnabled(*c), c->run });
    }
    flush("Commands");
    // Every named control and section of every panel, and the editor's settings.
    for (const Control& c : kControls) {
        const int s = scoreOf(q, c.name, c.tip);
        if (s < 0) continue;
        const std::string name = c.name, command = c.command;
        group.push_back({ {}, command == "view.settings" ? tb::Settings : tb::AdjustmentsHorizontal, name, c.panel,
                          *c.tip ? c.tip : (std::string("In the ") + c.panel + " panel."), ui::Colour::Lilac, s, true, [this, name, command] {
                              if (!command.empty()) runCommand(command);
                              ui::reveal(name.c_str());
                          } });
    }
    flush("Settings and controls");
    // The scene: what the game is made of right now.
    for (const Item& it : items) {
        const int s = editor::fuzzyScore(q, it.label);
        if (s < 0) continue;
        group.push_back({ {}, shownIcon(it), it.label, "Scene", "Pick it; the inspector shows it.", ui::Colour::Cyan, s, true, [this, it] {
                              m_selected = it;
                              m_hasSelection = true;
                              runCommand("view.scene");
                          } });
    }
    const bool moreInScene = group.size() > perGroup;
    flush("Scene");
    // Row 44 (tester: "Invisible wall" showed 5 of ~15 with no way to see the rest): the whole list in the Scene tree,
    // filtered by these letters.
    if (moreInScene) {
        std::string lowQ = q;
        std::transform(lowQ.begin(), lowQ.end(), lowQ.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        size_t n = 0;
        for (const Item& it : items) {
            std::string l = it.label;
            std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            n += l.find(lowQ) != std::string::npos;
        }
        if (n > 0) {
            SearchHit more{ "Scene", tb::ListSearch, "Show all " + std::to_string(n) + " in the Scene tree", "Scene",
                            "Opens the Scene tree with its filter set to these letters.", ui::Colour::Cyan, 0, true, [this, q] {
                                std::snprintf(m_filter, sizeof m_filter, "%s", q.c_str());
                                runCommand("view.scene");
                            } };
            all.push_back(std::move(more));
        }
    }
    // Every file of the game's folder: scripts, scenes, models, sounds, UI.
    if (m_searchFiles.empty()) {
        if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr; scripts && !scripts->projectFolder().empty()) {
            std::error_code ec;
            for (fs::recursive_directory_iterator d(scripts->projectFolder(), fs::directory_options::skip_permission_denied, ec), end;
                 !ec && d != end && m_searchFiles.size() < 20000; d.increment(ec)) {
                const std::string name = d->path().filename().string();
                if (!name.empty() && name[0] == '.') {
                    if (d->is_directory(ec)) d.disable_recursion_pending();
                    continue;
                }
                if (d->is_regular_file(ec)) m_searchFiles.push_back(d->path().string());
            }
        }
    }
    for (const std::string& path : m_searchFiles) {
        const std::string name = fs::path(path).filename().string();
        const int s = editor::fuzzyScore(q, name);
        if (s < 0) continue;
        group.push_back({ {}, iconForFile(name), name, fs::path(path).parent_path().filename().string(), path, ui::Colour::Orange, s, true, [this, path] {
                              m_fileSelected = path;
                              openByKind(path);
                          } });
    }
    flush("Files");
    // The Lua API, as the Docs panel shows it.
    for (const apidocs::Entry* e : apidocs::search(q, perGroup * 2)) {
        const std::string name = e->qualified;
        group.push_back({ {}, tb::MathFunction, e->signature.empty() ? name : e->signature, "Lua", e->tip, ui::Colour::Info,
                          std::max(editor::fuzzyScore(q, name), 1), true, [this, name] { showDocs(name); } });
    }
    flush("Lua API");
    // The cookbook's recipes.
    for (const apidocs::Recipe& r : apidocs::recipes()) {
        const int s = scoreOf(q, r.title, r.summary);
        if (s < 0) continue;
        const std::string file = r.file;
        group.push_back({ {}, tb::Book, r.title, r.chapter, r.summary, ui::Colour::Lime, s, true, [this, file] {
                              if (const std::string f = docsRepoFile(file); !f.empty()) openCode(f);
                          } });
    }
    flush("Cookbook");
    // The manual: its pages and their headings, opened in the web browser at that heading.
    const Manual& m = manual();
    for (const ManualPage& p : m.pages) {
        const fs::path page = m.dir / p.url;
        if (const int s = scoreOf(q, p.title); s >= 0)
            group.push_back({ {}, tb::Book, p.title, "Manual", p.url, ui::Colour::Teal, s + 2, true, [page] { platform::openUrl(fileUrl(page, "")); } });
        for (const auto& [anchor, head] : p.heads) {
            const int s = scoreOf(q, head);
            if (s < 0) continue;
            const std::string a = anchor;
            group.push_back({ {}, tb::Bookmark, head, p.title, p.url + "#" + anchor, ui::Colour::Teal, s, true,
                              [page, a] { platform::openUrl(fileUrl(page, a)); } });
        }
    }
    flush("Manual");
    // The groups with the best hit first, so the likeliest answer is at the top.
    std::vector<std::string> order;
    std::vector<int> best;
    for (const SearchHit& h : all) {
        const auto it = std::find(order.begin(), order.end(), h.group);
        if (it == order.end()) {
            order.push_back(h.group);
            best.push_back(h.score);
        } else {
            best[size_t(it - order.begin())] = std::max(best[size_t(it - order.begin())], h.score);
        }
    }
    std::vector<size_t> rank(order.size());
    for (size_t i = 0; i < rank.size(); ++i) rank[i] = i;
    std::stable_sort(rank.begin(), rank.end(), [&](size_t a, size_t b) { return best[a] > best[b]; });
    std::vector<SearchHit> out;
    out.reserve(all.size());
    for (size_t r : rank)
        for (SearchHit& h : all)
            if (h.group == order[r]) out.push_back(std::move(h));
    return out;
}

} // namespace khy
