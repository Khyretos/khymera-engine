// Credit: see khy/EditorShell.h.
#include "khy/Isolation.h"
#include "khy/EditorShell.h"
#include "khy/UserData.h"

#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <type_traits>
#include <sstream>
#include <system_error>
#include <utility>

namespace khy::editor {

namespace {

char lowerChar(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

bool wordStart(std::string_view text, size_t i) {
    if (i == 0) return true;
    const char before = text[i - 1];
    const bool upperHere = std::isupper(static_cast<unsigned char>(text[i])) && std::islower(static_cast<unsigned char>(before));
    return upperHere || before == ' ' || before == ':' || before == '.' || before == '_' || before == '-' || before == '/';
}

} // namespace

int fuzzyScore(std::string_view query, std::string_view text) {
    if (query.empty()) return 0;
    int score = 0;
    size_t at = 0;
    size_t last = std::string_view::npos;
    for (char q : query) {
        if (q == ' ') continue; // spaces in the query only separate words
        const char want = lowerChar(q);
        size_t found = std::string_view::npos;
        // Prefer the next word start that matches, then any match.
        for (size_t i = at; i < text.size(); ++i)
            if (lowerChar(text[i]) == want && wordStart(text, i)) {
                found = i;
                break;
            }
        size_t plain = std::string_view::npos;
        for (size_t i = at; i < text.size(); ++i)
            if (lowerChar(text[i]) == want) {
                plain = i;
                break;
            }
        // A run of consecutive letters beats jumping to a later word start.
        if (plain != std::string_view::npos && last != std::string_view::npos && plain == last + 1) found = plain;
        if (found == std::string_view::npos) found = plain;
        if (found == std::string_view::npos) return -1;
        score += 1;
        if (found == 0) score += 8;
        else if (wordStart(text, found)) score += 5;
        if (last != std::string_view::npos && found == last + 1) score += 4;
        if (text[found] == q) score += 1; // same case
        score -= static_cast<int>(std::min<size_t>(found - at, 10)); // gaps cost a little
        last = found;
        at = found + 1;
    }
    // Shorter texts win ties: "Problems" before "Problems: Clear".
    return std::max(score * 4 - static_cast<int>(std::min<size_t>(text.size(), 40)) / 8, 1);
}

std::string Prefs::toJson() const {
    nlohmann::json j;
    j["textFace"] = textFace == TextFace::Inter ? "Inter" : textFace == TextFace::FiraCode ? "FiraCode" : "NotoSans";
    j["theme"] = theme;
    j["themeSet"] = true;
    j["iconTheme"] = iconTheme;
    if (!iconColours.empty()) j["iconColours"] = iconColours;
    if (!panels.empty()) j["panels"] = panels;
    j["density"] = density;
    j["textZoom"] = textZoom;
    j["codeZoom"] = codeZoom;
    j["strict"] = strict;
    j["pauseOnError"] = pauseOnError;
    j["muteGame"] = muteGame;
    j["budgetMs"] = budgetMs;
    j["showSideBar"] = showSideBar;
    j["showProject"] = showProject;
    j["showAssistant"] = showAssistant;
    j["assistantModel"] = assistantModel;
    j["assistantSteps"] = assistantSteps;
    j["assistantPing"] = assistantPing;
    j["assistantSpendCap"] = assistantSpendCap;
    j["assistantOff"] = assistantOff;
    j["assistantMic"] = assistantMic;
    j["playFromTitle"] = playFromTitle;
    j["playRestarts"] = playRestarts;
    j["seeThroughInEditor"] = seeThroughInEditor;
    j["showInspector"] = showInspector;
    j["showPanel"] = showPanel;
    j["sceneView"] = sceneView;
    j["grid"] = grid;
    j["showMarkers"] = showMarkers;
    j["showOutlines"] = showOutlines;
    j["showColliders"] = showColliders;
    j["surfaceSnap"] = surfaceSnap;
    j["cornerSnap"] = cornerSnap;
    j["labelColumn"] = labelColumn;
    j["stageToolShare"] = stageToolShare;
    j["snap"] = snap;
    j["snapMove"] = snapMove;
    j["snapAngle"] = snapAngle;
    j["snapScale"] = snapScale;
    j["flySpeed"] = flySpeed;
    j["colourNotation"] = colourNotation;
    j["activity"] = activity;
    j["panelLeft"] = panelLeft;
    j["panelRight"] = panelRight;
    j["panelBottom"] = panelBottom;
    return j.dump(2) + "\n";
}

ui::IconOverrides iconOverridesFrom(const Prefs& prefs, std::vector<std::string>* problems) {
    ui::IconOverrides out;
    for (const auto& [name, value] : prefs.iconColours) {
        uint32_t c = 0;
        if (!ui::parseHexColour(value, &c)) {
            if (problems) problems->push_back("iconColours." + name + ": \"" + value + "\" is not a #RRGGBB colour");
            continue;
        }
        ui::Colour which{};
        if (name == "mono") out.mono = c;
        else if (ui::colourFromName(name, &which)) out.tints.emplace_back(which, c);
        else if (problems) problems->push_back("iconColours." + name + ": not \"mono\" or a theme colour (Orange, Cyan, Lime...)");
    }
    return out;
}

bool Prefs::fromJson(const std::string& text, Prefs& out, std::string* error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not a JSON object";
        return false;
    }
    Prefs p;
    auto get = [&](const char* key, auto& value) {
        auto it = j.find(key);
        if (it == j.end()) return;
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, bool>) {
            if (it->is_boolean()) value = it->template get<bool>();
        } else if constexpr (std::is_same_v<T, std::string>) {
            if (it->is_string()) value = it->template get<std::string>();
        } else {
            if (it->is_number()) value = it->template get<T>();
        }
    };
    if (auto it = j.find("textFace"); it != j.end() && it->is_string()) {
        const std::string face = it->get<std::string>();
        p.textFace = face == "NotoSans" ? TextFace::NotoSans : face == "FiraCode" ? TextFace::FiraCode : TextFace::Inter;
    }
    if (auto it = j.find("theme"); it != j.end() && it->is_string()) p.theme = it->get<std::string>();
    p.themeSet = j.value("themeSet", false);
    if (!p.themeSet && p.theme == "kk") p.theme = "khymera"; // the old default, not a choice
    if (auto it = j.find("iconTheme"); it != j.end() && it->is_string()) p.iconTheme = it->get<std::string>();
    if (auto it = j.find("iconColours"); it != j.end() && it->is_object())
        for (const auto& [name, value] : it->items())
            if (value.is_string()) p.iconColours[name] = value.get<std::string>();
    if (auto it = j.find("panels"); it != j.end() && it->is_object())
        for (const auto& [name, value] : it->items())
            if (value.is_boolean()) p.panels[name] = value.get<bool>();
    if (auto it = j.find("density"); it != j.end() && it->is_string()) p.density = it->get<std::string>();
    get("textZoom", p.textZoom);
    get("codeZoom", p.codeZoom);
    p.codeZoom = std::clamp(p.codeZoom, 0.5f, 3.0f);
    get("strict", p.strict);
    get("pauseOnError", p.pauseOnError);
    get("muteGame", p.muteGame);
    get("budgetMs", p.budgetMs);
    get("showSideBar", p.showSideBar);
    get("showProject", p.showProject);
    get("showAssistant", p.showAssistant);
    get("assistantModel", p.assistantModel);
    get("assistantSteps", p.assistantSteps);
    get("assistantPing", p.assistantPing);
    get("assistantSpendCap", p.assistantSpendCap);
    get("assistantOff", p.assistantOff);
    get("assistantMic", p.assistantMic);
    get("playFromTitle", p.playFromTitle);
    get("playRestarts", p.playRestarts);
    get("seeThroughInEditor", p.seeThroughInEditor);
    p.assistantSteps = std::max(p.assistantSteps, 0);
    p.assistantSpendCap = std::max(p.assistantSpendCap, 0);
    get("showInspector", p.showInspector);
    get("showPanel", p.showPanel);
    get("sceneView", p.sceneView);
    get("activity", p.activity);
    get("grid", p.grid);
    get("showMarkers", p.showMarkers);
    get("showOutlines", p.showOutlines);
    get("showColliders", p.showColliders);
    get("surfaceSnap", p.surfaceSnap);
    get("cornerSnap", p.cornerSnap);
    get("labelColumn", p.labelColumn);
    p.labelColumn = std::clamp(p.labelColumn, 3.0f, 30.0f);
    get("stageToolShare", p.stageToolShare);
    p.stageToolShare = std::clamp(p.stageToolShare, 0.25f, 0.85f);
    get("snap", p.snap);
    get("snapMove", p.snapMove);
    get("snapAngle", p.snapAngle);
    get("snapScale", p.snapScale);
    get("flySpeed", p.flySpeed);
    get("colourNotation", p.colourNotation);
    p.colourNotation = std::clamp(p.colourNotation, 0, 2);
    get("panelLeft", p.panelLeft);
    get("panelRight", p.panelRight);
    get("panelBottom", p.panelBottom);
    p.panelLeft = std::clamp(p.panelLeft, 0.05f, 0.6f);
    p.panelRight = std::clamp(p.panelRight, 0.05f, 0.6f);
    p.panelBottom = std::clamp(p.panelBottom, 0.05f, 0.6f);
    p.snapMove = std::clamp(p.snapMove, 0.001f, 100.0f);
    p.snapAngle = std::clamp(p.snapAngle, 0.1f, 90.0f);
    p.snapScale = std::clamp(p.snapScale, 0.001f, 10.0f);
    p.flySpeed = std::clamp(p.flySpeed, 0.25f, 400.0f);
    p.budgetMs = std::clamp(p.budgetMs, 1.0f, 1000.0f);
    p.activity = std::clamp(p.activity, 0, 15);
    out = std::move(p);
    return true;
}

PanelFit fitPanels(float shareLeft, float shareRight, float shareBottom, float width, float height, float fontSize, bool hasLeft, bool hasRight,
                   bool wasTabbed) {
    PanelFit f;
    if (width <= 0.0f || height <= 0.0f) return f;
    const float minW = std::max(fontSize, 1.0f) * kPanelMinFonts;
    const float budget = width * (1.0f - kGameMinShare); // what the side panels may take together
    const float maxW = std::max(minW, width * kPanelMaxShare);
    const auto side = [&](bool shown, float share) { return shown ? std::clamp(share * width, minW, maxW) : 0.0f; };
    float left = side(hasLeft, shareLeft), right = side(hasRight, shareRight);
    // Both at their narrowest still don't fit next to the game's share: one
    // place for both. Back to two once both fit with 15% to spare.
    const bool both = hasLeft && hasRight;
    f.tabbed = both && (wasTabbed ? 2.0f * minW * 1.15f > budget : 2.0f * minW > budget);
    if (f.tabbed) {
        left = std::clamp(std::max(shareLeft, shareRight) * width, std::min(minW, budget), std::max(budget, 1.0f));
        right = 0.0f;
    } else if (left + right > budget) {
        // Shrink in proportion, but neither below its narrowest.
        const float scale = budget / (left + right);
        left *= scale;
        right *= scale;
        // Not tabbed, so two narrowest panels fit in the budget.
        if (left > 0.0f && left < minW) right = std::max(0.0f, budget - (left = minW));
        if (right > 0.0f && right < minW) left = std::max(0.0f, budget - (right = minW));
        // One panel alone only gets here when its narrowest is wider than the budget: the budget wins.
        if (!both) (hasLeft ? left : right) = budget;
    }
    f.left = std::round(left);
    f.right = std::round(right);
    const float minH = std::max(fontSize, 1.0f) * kBottomMinFonts;
    f.bottom = std::round(std::clamp(shareBottom * height, std::min(minH, height * kBottomMaxShare), height * kBottomMaxShare));
    return f;
}

float panelShare(float pixels, float total) {
    if (total <= 0.0f) return 0.0f;
    return std::clamp(pixels / total, 0.05f, 0.6f);
}

std::filesystem::path prefsPath() {
    const std::filesystem::path dir = userDataFolder("editor");
    return dir.empty() ? dir : dir / "prefs.json";
}

bool f2Renames(bool editorOpen, bool panelHasKeyboard, bool somethingPicked) { return editorOpen && panelHasKeyboard && somethingPicked; }

std::string modelRowName(const std::string& modelPath) {
    if (modelPath.rfind("khy:", 0) == 0) { // a generated asset: "khy:<kind>:<numbers...>"
        const size_t end = modelPath.find(':', 4);
        std::string kind = modelPath.substr(4, end == std::string::npos ? std::string::npos : end - 4);
        if (!kind.empty()) {
            kind[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(kind[0])));
            return kind + " (generated)";
        }
    }
    const size_t slash = modelPath.find_last_of("/\\");
    std::string name = modelPath.substr(slash == std::string::npos ? 0 : slash + 1);
    const size_t hash = name.find('#');
    const bool variant = hash != std::string::npos;
    if (variant) name.resize(hash);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty() || std::all_of(name.begin(), name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
        return "Model (made in code)";
    return variant ? name + " (variant)" : name;
}

std::filesystem::path layoutPath(const std::filesystem::path& userFolder, const std::filesystem::path& programLayout) {
    if (userFolder.empty()) return {};
    const std::filesystem::path mine = userFolder / "layout.ini";
    std::error_code ec;
    if (!std::filesystem::exists(mine, ec) && !programLayout.empty() && std::filesystem::is_regular_file(programLayout, ec)) {
        khy::isolation::makeFolders(userFolder, ec);
        std::filesystem::copy_file(programLayout, mine, ec); // R7 allowed: into the user's own settings folder
        if (ec) log::get("Editor")->info("layout: started without {} ({})", programLayout.string(), ec.message());
    }
    return mine;
}

Prefs loadPrefs() {
    Prefs p;
    const std::filesystem::path path = prefsPath();
    std::error_code ec;
    if (path.empty() || !std::filesystem::is_regular_file(path, ec)) return p;
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    std::string error;
    if (!Prefs::fromJson(text.str(), p, &error))
        log::get("Editor")->warn("{}: {}; the editor uses its default settings", path.string(), error);
    return p;
}

bool savePrefs(const Prefs& prefs) {
    const std::filesystem::path path = prefsPath();
    if (path.empty()) return false;
    khy::isolation::ofstream out(path, std::ios::trunc);
    out << prefs.toJson();
    if (out) return true;
    log::get("Editor")->warn("could not save the editor settings to {}", path.string()); // the callers only toggle a switch: the log is where it shows
    return false;
}

void Commands::add(Command c) {
    for (Command& have : m_commands)
        if (have.id == c.id) {
            have = std::move(c);
            return;
        }
    m_commands.push_back(std::move(c));
}

const Command* Commands::find(std::string_view id) const {
    for (const Command& c : m_commands)
        if (c.id == id) return &c;
    return nullptr;
}

bool Commands::run(std::string_view id) const {
    const Command* c = find(id);
    if (!c || !isEnabled(*c) || !c->run) return false;
    c->run();
    return true;
}

std::vector<const Command*> Commands::search(std::string_view query) const {
    std::vector<std::pair<int, const Command*>> hits;
    for (const Command& c : m_commands) {
        const int s = fuzzyScore(query, c.category + ": " + c.title);
        const int t = fuzzyScore(query, c.title);
        const int best = std::max(s, t);
        if (best >= 0) hits.emplace_back(best, &c);
    }
    // No query: the order they were added in (the most used first).
    if (query.empty()) {
        std::vector<const Command*> out;
        out.reserve(m_commands.size());
        for (const Command& c : m_commands) out.push_back(&c);
        return out;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second->category + a.second->title < b.second->category + b.second->title;
    });
    std::vector<const Command*> out;
    out.reserve(hits.size());
    for (const auto& h : hits) out.push_back(h.second);
    return out;
}

std::vector<TreeNode> buildTree(const std::string& rootName, const std::vector<TreeRow>& rows) {
    std::vector<TreeNode> nodes;
    nodes.push_back({ rootName, -1, 0, {} });
    // Rows nested under another row of their group wait until that row has its node (below).
    auto nested = [&](size_t i) {
        const int p = rows[i].parentRow;
        return p >= 0 && size_t(p) < rows.size() && size_t(p) != i && rows[size_t(p)].group == rows[i].group;
    };
    std::vector<int> nodeOfRow(rows.size(), -1);
    std::vector<int> groupNodeOfRow(rows.size(), -1);
    // Groups in the order they first appear.
    std::vector<std::string> groups;
    for (const TreeRow& r : rows)
        if (std::find(groups.begin(), groups.end(), r.group) == groups.end()) groups.push_back(r.group);
    for (const std::string& g : groups) {
        std::vector<int> members;
        bool alone = false;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].group == g) {
                members.push_back(int(i));
                alone = alone || rows[i].groupAlone;
            }
        if (alone && members.size() == 1) {
            nodeOfRow[size_t(members[0])] = int(nodes.size());
            nodes[0].children.push_back(int(nodes.size()));
            nodes.push_back({ rows[size_t(members[0])].label, members[0], 1, {} });
            continue;
        }
        const int groupIndex = int(nodes.size());
        nodes[0].children.push_back(groupIndex);
        nodes.push_back({ g, -1, 1, {} });
        // Folders by their whole path in this group ("Town", "Town/Shop 3").
        std::vector<std::pair<std::string, int>> folders;
        auto folderNode = [&](const std::string& path) {
            int parent = groupIndex;
            size_t from = 0;
            while (from <= path.size()) {
                size_t slash = path.find('/', from);
                if (slash == std::string::npos) slash = path.size();
                if (slash > from) {
                    const std::string upTo = path.substr(0, slash);
                    auto found = std::find_if(folders.begin(), folders.end(), [&](const auto& f) { return f.first == upTo; });
                    if (found == folders.end()) {
                        const int at = int(nodes.size());
                        nodes[size_t(parent)].children.push_back(at);
                        const int depth = nodes[size_t(parent)].depth + 1;
                        nodes.push_back({ path.substr(from, slash - from), -1, depth, {}, true });
                        folders.emplace_back(upTo, at);
                        parent = at;
                    } else {
                        parent = found->second;
                    }
                }
                from = slash + 1;
            }
            return parent;
        };
        for (int m : members) {
            groupNodeOfRow[size_t(m)] = groupIndex;
            if (nested(size_t(m))) continue;
            const int parent = rows[size_t(m)].folder.empty() ? groupIndex : folderNode(rows[size_t(m)].folder);
            nodeOfRow[size_t(m)] = int(nodes.size());
            nodes[size_t(parent)].children.push_back(int(nodes.size()));
            nodes.push_back({ rows[size_t(m)].label, m, nodes[size_t(parent)].depth + 1, {} });
        }
    }
    // Nested rows under their parent's node, a level deeper each time; then any left (a loop) in their group.
    auto attach = [&](size_t i, int parent) {
        nodeOfRow[i] = int(nodes.size());
        nodes[size_t(parent)].children.push_back(int(nodes.size()));
        nodes.push_back({ rows[i].label, int(i), nodes[size_t(parent)].depth + 1, {} });
    };
    for (bool more = true; more;) {
        more = false;
        for (size_t i = 0; i < rows.size(); ++i)
            if (nested(i) && nodeOfRow[i] < 0 && nodeOfRow[size_t(rows[i].parentRow)] >= 0) {
                attach(i, nodeOfRow[size_t(rows[i].parentRow)]);
                more = true;
            }
    }
    for (size_t i = 0; i < rows.size(); ++i)
        if (nodeOfRow[i] < 0 && groupNodeOfRow[i] >= 0) attach(i, groupNodeOfRow[i]);
    return nodes;
}

const std::vector<FolderList::Row>& FolderList::rows(const std::string& dir) {
    if (auto it = m_rows.find(dir); it != m_rows.end()) return it->second;
    std::vector<Row> rows;
    std::error_code ec;
    if (const auto t = std::filesystem::last_write_time(dir, ec); !ec) m_times[dir] = t;
    ec.clear();
    for (std::filesystem::directory_iterator d(dir, ec), end; !ec && d != end && rows.size() < 50000; d.increment(ec)) {
        Row r;
        r.name = d->path().filename().string();
        if (r.name.empty() || r.name[0] == '.') continue;
        r.path = d->path().string();
        std::error_code e2;
        r.folder = d->is_directory(e2);
        if (!r.folder) r.bytes = d->file_size(e2);
        rows.push_back(std::move(r));
    }
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
        if (a.folder != b.folder) return a.folder;
        return lower(a.name) < lower(b.name);
    });
    return m_rows.emplace(dir, std::move(rows)).first->second;
}

void FolderList::forget() {
    m_rows.clear();
    m_times.clear();
}

// The folder's time alone misses a file made in the same instant it was last read, and on Windows a folder's time can
// lag behind a file made in it (n77: Ghost.lua never showed): the names it holds are compared too.
bool FolderList::sameNames(const std::string& dir) const {
    const auto kept = m_rows.find(dir);
    if (kept == m_rows.end()) return true;
    std::vector<std::string> now;
    std::error_code ec;
    for (std::filesystem::directory_iterator d(dir, ec), end; !ec && d != end && now.size() < 50000; d.increment(ec)) {
        std::string name = d->path().filename().string();
        if (!name.empty() && name[0] != '.') now.push_back(std::move(name));
    }
    if (ec || now.size() != kept->second.size()) return false;
    std::vector<std::string> was;
    was.reserve(kept->second.size());
    for (const Row& r : kept->second) was.push_back(r.name);
    std::sort(now.begin(), now.end());
    std::sort(was.begin(), was.end());
    return now == was;
}

bool FolderList::look() {
    bool any = false;
    for (auto it = m_times.begin(); it != m_times.end();) {
        std::error_code ec;
        const auto now = std::filesystem::last_write_time(it->first, ec);
        if (ec || now != it->second || !sameNames(it->first)) {
            m_rows.erase(it->first);
            it = m_times.erase(it);
            any = true;
        } else {
            ++it;
        }
    }
    return any;
}

std::filesystem::path moveToTrash(const std::filesystem::path& project, const std::filesystem::path& file, const std::string& stamp, std::string* why) {
    namespace fs = std::filesystem;
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return fs::path();
    };
    std::error_code ec;
    if (!fs::is_regular_file(file, ec) && !fs::is_directory(file, ec)) return fail(file.filename().string() + " is not a file there (deleted already?)");
    const fs::path rel = fs::relative(fs::weakly_canonical(file, ec), fs::weakly_canonical(project, ec), ec);
    if (ec || rel.empty() || *rel.begin() == ".." || rel.is_absolute()) return fail(file.string() + " is not inside the game's folder");
    if (rel == ".") return fail("the game's own folder is not deleted from here");
    if (*rel.begin() == ".khy") return fail("the editor's own files (.khy) are not deleted from here");
    const fs::path to = project / ".khy" / "trash" / stamp / rel;
    if (!khy::isolation::makeFolders(to.parent_path(), ec) && ec) return fail("can't make " + to.parent_path().string() + ": " + ec.message());
    if (!khy::isolation::rename(file, to, ec)) return fail("can't move " + rel.generic_string() + " to the bin: " + ec.message());
    return to;
}

bool restoreFromTrash(const std::filesystem::path& trashed, const std::filesystem::path& file, std::string* why) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(file, ec)) {
        if (why) *why = file.filename().string() + " is there again (a new file with that name): it was left in " + trashed.string();
        return false;
    }
    if (!fs::is_regular_file(trashed, ec) && !fs::is_directory(trashed, ec)) {
        if (why) *why = "its copy in the bin is gone (" + trashed.string() + ")";
        return false;
    }
    khy::isolation::makeFolders(file.parent_path(), ec);
    if (!khy::isolation::rename(trashed, file, ec)) {
        if (why) *why = "can't move it back: " + ec.message();
        return false;
    }
    return true;
}

} // namespace khy::editor
