// Marker themes and the dungeon dressed from its graph (khy/DungeonTheme.h, task 173).
#include "khy/DungeonTheme.h"

#include "khy/Isolation.h"
#include "khy/JsonRead.h"
#include "khy/Kit.h"
#include "khy/RuntimeFolder.h"
#include "khy/Wfc.h"
#include "khy/Index.h"

#include <nlohmann/json.hpp>
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>

namespace khy::gen::theme {

namespace {

constexpr float kPi = 3.14159265358979f;

bool isOpen(const Layout& l, int x, int y) { return l.at(x, y) != '#'; }

// Which sides of a cell are open, as bits: 1 east (+x), 2 south (+z, the next row), 4 west, 8 north.
int openSides(const Layout& l, int x, int y) {
    return (isOpen(l, x + 1, y) ? 1 : 0) | (isOpen(l, x, y + 1) ? 2 : 0) | (isOpen(l, x - 1, y) ? 4 : 0) | (isOpen(l, x, y - 1) ? 8 : 0);
}

int bitCount(int v) {
    int n = 0;
    for (; v; v &= v - 1) ++n;
    return n;
}

// A marker's own turn: (x, z) offset turned by yaw degrees.
glm::vec3 turned(glm::vec3 offset, float yawDeg) {
    const float a = yawDeg * kPi / 180.0f;
    const float c = std::cos(a), s = std::sin(a);
    return { offset.x * c + offset.z * s, offset.y, -offset.x * s + offset.z * c };
}

std::filesystem::path themeFile(const std::string& name, const std::filesystem::path& folder) { return folder / (name + ".theme.json"); }

std::vector<std::filesystem::path>& folderOverride() {
    static std::vector<std::filesystem::path> f;
    return f;
}

std::vector<std::filesystem::path> themeFolders() {
    if (!folderOverride().empty()) return folderOverride();
    std::vector<std::filesystem::path> f;
    if (const char* d = std::getenv("KHY_THEMES_DIR"); d && *d) f.emplace_back(d);
    if (const char* base = runtimeBasePath()) f.push_back(std::filesystem::path(base) / "assets" / "themes");
    f.push_back(std::filesystem::path("assets") / "themes");
    return f;
}

std::string lowerCase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

const char* corridorMarker(Corridor kind) {
    switch (kind) {
    case Corridor::DeadEnd: return "corridor-dead-end";
    case Corridor::Straight: return "corridor-straight";
    case Corridor::Corner: return "corridor-corner";
    case Corridor::Tee: return "corridor-tee";
    case Corridor::Cross: return "corridor-cross";
    }
    return "corridor-straight";
}

IsRoom roomTest(const Layout& layout) {
    return [&layout](int x, int y) {
        if (layout.nodeAt(x, y) >= 0) return true;
        const std::string src = layout.sourceAt(x, y);
        return src.rfind("WFC tile 'room'", 0) == 0 || src.rfind("WFC tile 'door'", 0) == 0;
    };
}

std::vector<CorridorCell> classify(const Layout& layout, const IsRoom& isRoom) {
    std::vector<CorridorCell> out;
    for (int y = 0; y < layout.height; ++y)
        for (int x = 0; x < layout.width; ++x) {
            if (!isOpen(layout, x, y) || isRoom(x, y)) continue;
            const int sides = openSides(layout, x, y);
            CorridorCell c;
            c.cell = { x, y };
            switch (bitCount(sides)) {
            case 0: continue;
            case 1:
                c.kind = Corridor::DeadEnd;
                c.yaw = sides == 1 ? 0.0f : sides == 2 ? 90.0f : sides == 4 ? 180.0f : 270.0f;
                break;
            case 2:
                if (sides == 5) { c.kind = Corridor::Straight; c.yaw = 0.0f; }
                else if (sides == 10) { c.kind = Corridor::Straight; c.yaw = 90.0f; }
                else {
                    c.kind = Corridor::Corner;
                    c.yaw = sides == 3 ? 0.0f : sides == 6 ? 90.0f : sides == 12 ? 180.0f : 270.0f;
                }
                break;
            case 3:
                c.kind = Corridor::Tee;
                // the closed side: north 0, east 90, south 180, west 270
                c.yaw = (sides & 8) == 0 ? 0.0f : (sides & 1) == 0 ? 90.0f : (sides & 2) == 0 ? 180.0f : 270.0f;
                break;
            default: c.kind = Corridor::Cross; break;
            }
            out.push_back(c);
        }
    return out;
}

// ---------------------------------------------------------------- theme files

bool parse(const std::string& json, Theme& out, std::string* why) try {
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    nlohmann::json j = nlohmann::json::parse(json, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not a JSON object");
    Theme t;
    t.name = j.value("name", std::string());
    if (t.name.empty()) return fail("the theme has no \"name\"");
    t.title = j.value("title", t.name);
    t.kit = j.value("kit", t.kit);
    if (j.contains("clutter") && j["clutter"].is_object()) {
        t.emptyWeight = j["clutter"].value("empty", t.emptyWeight);
        t.smallWeight = j["clutter"].value("small", t.smallWeight);
        t.tallWeight = j["clutter"].value("tall", t.tallWeight);
    }
    if (!j.contains("entries") || !j["entries"].is_array()) return fail("the theme has no \"entries\" list");
    static const std::set<std::string> known = { "room-centre", "decor-away-from-wall", "decor-along-wall", "ground-clutter", "corridor-light",
                                                 "corridor-dead-end", "corridor-straight", "corridor-corner", "corridor-tee", "corridor-cross" };
    int n = 0;
    for (const auto& e : j["entries"]) {
        ++n;
        Entry en;
        en.marker = e.value("marker", std::string());
        if (!known.count(en.marker)) return fail("entry " + std::to_string(n) + ": unknown marker \"" + en.marker + "\"");
        if (!e.contains("pick")) return fail("entry " + std::to_string(n) + " (" + en.marker + "): no \"pick\"");
        const auto& picks = e["pick"].is_array() ? e["pick"] : nlohmann::json::array({ e["pick"] });
        for (const auto& p : picks) {
            PieceWant w;
            w.role = p.value("role", std::string());
            kit::Role role;
            if (!kit::roleFromName(w.role, role)) return fail("entry " + std::to_string(n) + " (" + en.marker + "): unknown role \"" + w.role + "\"");
            if (p.contains("tags")) w.all = p["tags"].get<std::vector<std::string>>();
            if (p.contains("not")) w.none = p["not"].get<std::vector<std::string>>();
            for (auto& s : w.all) s = lowerCase(s);
            for (auto& s : w.none) s = lowerCase(s);
            en.picks.push_back(std::move(w));
        }
        if (en.picks.empty()) return fail("entry " + std::to_string(n) + " (" + en.marker + "): \"pick\" is empty");
        en.chance = e.value("chance", 1.0f);
        en.every = e.value("every", 0);
        if (e.contains("count")) {
            if (e["count"].is_array() && e["count"].size() == 2) {
                en.minCount = e["count"][0].get<int>();
                en.maxCount = e["count"][1].get<int>();
            } else if (e["count"].is_number_integer()) {
                en.minCount = en.maxCount = e["count"].get<int>();
            } else return fail("entry " + std::to_string(n) + " (" + en.marker + "): \"count\" is a number or [min, max]");
        }
        if (en.maxCount < en.minCount) std::swap(en.minCount, en.maxCount);
        en.rooms = e.value("rooms", std::string());
        if (!en.rooms.empty() && en.rooms != "entrance" && en.rooms != "boss" && en.rooms != "dead-end")
            return fail("entry " + std::to_string(n) + " (" + en.marker + "): \"rooms\" is entrance, boss or dead-end");
        if (e.contains("offset") && e["offset"].is_array() && e["offset"].size() == 3) en.offset = { e["offset"][0].get<float>(), e["offset"][1].get<float>(), e["offset"][2].get<float>() };
        en.yaw = e.value("yaw", 0.0f);
        en.randomYaw = e.value("randomYaw", false);
        en.collide = e.value("collide", false);
        en.height = e.value("height", 0.0f);
        en.tall = e.value("tall", false);
        t.entries.push_back(std::move(en));
    }
    out = std::move(t);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

bool load(const std::string& name, Theme& out, std::string* why) {
    if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos || name.find("..") != std::string::npos) {
        if (why) *why = "\"" + name + "\" is not a theme name";
        return false;
    }
    for (const auto& dir : themeFolders()) {
        const auto file = themeFile(name, dir);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec)) continue;
        isolation::ifstream f(file);
        std::stringstream text;
        text << f.rdbuf();
        std::string reason;
        if (!parse(text.str(), out, &reason)) {
            if (why) *why = file.filename().string() + ": " + reason;
            return false;
        }
        return true;
    }
    if (why) *why = "no theme file " + name + ".theme.json in assets/themes";
    return false;
}

void setFolders(std::vector<std::filesystem::path> folders) { folderOverride() = std::move(folders); }

std::vector<std::string> available() {
    std::set<std::string> names;
    for (const auto& dir : themeFolders()) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string n = e.path().filename().string();
            const std::string tail = ".theme.json";
            if (n.size() > tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0) names.insert(n.substr(0, n.size() - tail.size()));
        }
    }
    return { names.begin(), names.end() };
}

namespace {
const kit::Piece* choose(const kit::Kit& k, const PieceWant& want, float roll) {
    kit::Want w;
    if (!kit::roleFromName(want.role, w.role)) return nullptr;
    w.all = want.all;
    w.none = want.none;
    return kit::pickVaried(k, w, roll);
}
} // namespace

std::vector<std::string> unresolved(const Theme& theme) {
    std::vector<std::string> out;
    const kit::Kit* k = kit::find(theme.kit);
    for (const Entry& e : theme.entries)
        for (const PieceWant& w : e.picks)
            if (!k || !choose(*k, w, 0.0f)) out.push_back(e.marker + " wants " + w.role + (w.all.empty() ? "" : " " + w.all.front()) + ", " + theme.kit + " has none");
    return out;
}

// ---------------------------------------------------------------- dressing

std::vector<int> assign(const Layout& layout, size_t themeCount) {
    std::vector<int> out(layout.nodes.size(), 0);
    if (themeCount <= 1) return out;
    const int last = static_cast<int>(themeCount) - 1;
    for (size_t i = 0; i < layout.nodes.size(); ++i) {
        const Node& n = layout.nodes[i];
        if (n.kind == "entrance") out[i] = 0;
        else if (n.kind == "boss") out[i] = last;
        else out[i] = std::clamp(static_cast<int>(n.intensity * static_cast<float>(themeCount)), 0, last);
    }
    return out;
}

namespace {

// Whether the cells of `room` that are open and not in `taken` form one piece (4-neighbour).
bool connected(const Layout& l, const std::vector<glm::ivec2>& cells, const std::set<std::pair<int, int>>& taken) {
    std::set<std::pair<int, int>> free;
    for (const glm::ivec2& c : cells)
        if (!taken.count({ c.x, c.y })) free.insert({ c.x, c.y });
    if (free.empty()) return true;
    std::set<std::pair<int, int>> seen;
    std::deque<std::pair<int, int>> q{ *free.begin() };
    seen.insert(*free.begin());
    while (!q.empty()) {
        const auto [x, y] = q.front();
        q.pop_front();
        for (const auto& d : std::array<std::pair<int, int>, 4>{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } }) {
            const std::pair<int, int> n{ x + d.first, y + d.second };
            if (free.count(n) && seen.insert(n).second) q.push_back(n);
        }
    }
    (void)l;
    return seen.size() == free.size();
}

struct Dresser {
    Context& ctx;
    Layout& l;
    std::vector<Theme> themes;
    std::vector<const kit::Kit*> kits;
    std::vector<int> nodeTheme;
    std::set<std::string> missed;
    int markers = 0, pieces = 0, clutter = 0;

    Dresser(Context& c) : ctx(c), l(c.layout()) {}

    // Puts the marker in the layout and its piece (picked by `rng`) in the placements.
    bool put(const Theme& theme, const kit::Kit* k, const Entry& e, Rng& rng, glm::vec3 pos, float yaw, glm::ivec2 cell, int node, const char* what) {
        Marker m;
        m.kind = e.marker;
        m.pos = pos;
        m.yaw = yaw;
        m.node = node;
        l.markers.push_back(m);
        ++markers;
        const PieceWant& want = e.picks[e.picks.size() == 1 ? 0 : static_cast<size_t>(rng.range(0, static_cast<int>(e.picks.size()) - 1))];
        const float roll = rng.unit();
        const kit::Piece* piece = k ? choose(*k, want, roll) : nullptr;
        if (!piece) {
            if (missed.insert(theme.name + "/" + e.marker + "/" + want.role).second)
                ctx.note("theme " + theme.name + ": " + e.marker + " found no " + want.role + " piece in the kit");
            return false;
        }
        Placement p;
        p.asset = piece->name;
        p.pack = k->pack;
        float turn = yaw + e.yaw;
        if (e.randomYaw) turn += static_cast<float>(rng.range(0, 3)) * 90.0f;
        p.pos = pos + turned(e.offset, yaw) + glm::vec3(0.0f, e.height, 0.0f);
        p.yaw = turn;
        p.collide = e.collide;
        p.stage = ctx.stage();
        p.rule = "theme " + theme.name + ": a " + e.marker + " marker (" + what + ") becomes " + piece->name;
        p.cell = cell;
        p.node = node;
        p.source = l.sourceAt(cell.x, cell.y);
        l.placements.push_back(p);
        if (std::find(l.packs.begin(), l.packs.end(), k->pack) == l.packs.end()) l.packs.push_back(k->pack);
        ++pieces;
        return true;
    }

    bool nodeMatches(const Entry& e, size_t node, const std::vector<int>& degree) const {
        if (e.rooms.empty()) return true;
        const std::string& kind = l.nodes[node].kind;
        if (e.rooms == "entrance") return kind == "entrance";
        if (e.rooms == "boss") return kind == "boss";
        return degree[node] == 1 && kind != "entrance" && kind != "boss";
    }

    int themeOfCell(int x, int y) const {
        int best = -1, bestD = 1 << 30;
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const Node& n = l.nodes[i];
            const int dx = std::max({ n.cell.x - x, 0, x - (n.cell.x + n.size.x - 1) });
            const int dy = std::max({ n.cell.y - y, 0, y - (n.cell.y + n.size.y - 1) });
            const int d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; best = static_cast<int>(i); }
        }
        return best < 0 ? 0 : nodeTheme[static_cast<size_t>(best)];
    }

    // A room cell a prop may stand on: plain floor, with only rock or plain floor on its four sides (so a doorway,
    // a key, a gate or a torch next to it keeps its space).
    bool plainFloor(int x, int y) const {
        if (l.at(x, y) != '.') return false;
        for (const auto& d : std::array<std::pair<int, int>, 4>{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } }) {
            const char c = l.at(x + d.first, y + d.second);
            if (c != '#' && c != '.') return false;
        }
        return true;
    }

    // Whether the room's free floor stays in one piece when `c` is taken as well.
    bool keepsWayOpen(const std::vector<glm::ivec2>& cells, const std::set<std::pair<int, int>>& taken, glm::ivec2 c) const {
        std::set<std::pair<int, int>> next = taken;
        next.insert({ c.x, c.y });
        return connected(l, cells, next);
    }

    bool awayFromWall(int x, int y) const {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (l.at(x + dx, y + dy) == '#') return false;
        return true;
    }

    void dressRoom(size_t ni, const std::vector<int>& degree, std::set<std::pair<int, int>>& taken) {
        const Node& n = l.nodes[ni];
        const Theme& theme = themes[static_cast<size_t>(nodeTheme[ni])];
        const kit::Kit* k = kits[static_cast<size_t>(nodeTheme[ni])];
        std::vector<glm::ivec2> cells;
        for (int y = n.cell.y; y < n.cell.y + n.size.y; ++y)
            for (int x = n.cell.x; x < n.cell.x + n.size.x; ++x)
                if (isOpen(l, x, y)) cells.push_back({ x, y });
        const glm::ivec2 mid = n.cell + n.size / 2;
        for (size_t ei = 0; ei < theme.entries.size(); ++ei) {
            const Entry& e = theme.entries[ei];
            if (!nodeMatches(e, ni, degree)) continue;
            Rng rng = ctx.rng("theme", ni * 64 + ei);
            if (e.marker == "room-centre") {
                if (!plainFloor(mid.x, mid.y) || taken.count({ mid.x, mid.y }) || !rng.chance(e.chance)) continue;
                if (!keepsWayOpen(cells, taken, mid)) continue;
                taken.insert({ mid.x, mid.y });
                put(theme, k, e, rng, l.cellPos(mid.x, mid.y), 0.0f, mid, static_cast<int>(ni), "the middle of the room");
            } else if (e.marker == "decor-away-from-wall" || e.marker == "decor-along-wall") {
                const bool away = e.marker == "decor-away-from-wall";
                std::vector<glm::ivec2> pool;
                for (const glm::ivec2& c : cells) {
                    if (taken.count({ c.x, c.y }) || !plainFloor(c.x, c.y)) continue;
                    if (away ? !awayFromWall(c.x, c.y) : awayFromWall(c.x, c.y)) continue;
                    pool.push_back(c);
                }
                for (size_t i = pool.size(); i > 1; --i) std::swap(pool[i - 1], pool[static_cast<size_t>(rng.range(0, static_cast<int>(i) - 1))]);
                const int want = e.minCount + (e.maxCount > e.minCount ? rng.range(0, e.maxCount - e.minCount) : 0);
                int placed = 0;
                for (size_t i = 0; i < pool.size() && placed < want; ++i) {
                    const glm::ivec2 c = pool[i];
                    if (!keepsWayOpen(cells, taken, c)) continue; // a piece in a corner would shut that corner in
                    float yaw = 0.0f; // along a wall: facing away from it
                    if (!away) {
                        if (l.at(c.x, c.y - 1) == '#') yaw = 180.0f;
                        else if (l.at(c.x, c.y + 1) == '#') yaw = 0.0f;
                        else if (l.at(c.x - 1, c.y) == '#') yaw = 270.0f;
                        else yaw = 90.0f;
                    }
                    taken.insert({ c.x, c.y });
                    ++placed;
                    put(theme, k, e, rng, l.cellPos(c.x, c.y), yaw, c, static_cast<int>(ni), away ? "away from the walls" : "along a wall");
                }
            }
        }
        clutterRoom(ni, cells, taken, theme, k);
    }

    // The room's clutter by WFC: every free cell is empty, a small piece or a tall piece; a tall piece stands only
    // beside empty cells. The free floor must stay in one piece (else clutter is taken away until it does).
    void clutterRoom(size_t ni, const std::vector<glm::ivec2>& cells, std::set<std::pair<int, int>>& taken, const Theme& theme, const kit::Kit* k) {
        bool any = false;
        for (const Entry& e : theme.entries) any = any || e.marker == "ground-clutter";
        if (!any) return;
        const Node& n = l.nodes[ni];
        const int w = n.size.x, h = n.size.y;
        std::vector<uint8_t> mask(static_cast<size_t>(w * h), 0);
        int free = 0;
        for (const glm::ivec2& c : cells) {
            if (taken.count({ c.x, c.y }) || !plainFloor(c.x, c.y)) continue;
            mask[khy::toIndex((c.x - n.cell.x) + (c.y - n.cell.y) * w)] = 1;
            ++free;
        }
        if (free == 0) return;
        wfc::Topology topo = wfc::Topology::square(w, h);
        topo.setMask(mask);
        wfc::Rules rules(3, topo.dirCount());
        rules.setName(0, "empty");
        rules.setName(1, "small");
        rules.setName(2, "tall");
        rules.setWeight(0, theme.emptyWeight);
        rules.setWeight(1, theme.smallWeight);
        rules.setWeight(2, theme.tallWeight);
        for (int d = 0; d < topo.dirCount(); ++d) {
            rules.allow(0, d, 0);
            rules.allow(0, d, 1);
            rules.allow(1, d, 1);
            rules.allow(0, d, 2);
        }
        Rng rng = ctx.rng("clutter", ni);
        wfc::Options opt;
        opt.seed = static_cast<uint64_t>(rng.range(1, 2147483647));
        wfc::Solver solver(topo, rules, opt);
        if (solver.run() != wfc::Status::Done) {
            ctx.note("theme " + theme.name + ": the clutter of room " + std::to_string(ni) + " found no fill (" + solver.failure() + ")");
            return;
        }
        const std::vector<int> result = solver.result();
        // Which prop of the theme each WFC cell becomes (its chance rolled now, so what is left is what stands).
        struct Prop {
            glm::ivec2 cell;
            int kind; // 1 small, 2 tall
            size_t entry;
        };
        std::vector<Prop> props; // raster order
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int t = result[khy::toIndex(x + y * w)];
                if (t != 1 && t != 2) continue;
                const glm::ivec2 cell{ n.cell.x + x, n.cell.y + y };
                for (size_t ei = 0; ei < theme.entries.size(); ++ei) {
                    const Entry& e = theme.entries[ei];
                    if (e.marker != "ground-clutter" || e.tall != (t == 2)) continue;
                    Rng pr = ctx.rng("clutter-piece", (ni * 4096 + static_cast<uint64_t>(cell.x * 64 + cell.y)) * 8 + ei);
                    if (pr.chance(e.chance)) props.push_back({ cell, t, ei });
                    break;
                }
            }
        // Keep the way open: while the free floor is split, take the last prop away (tall ones first).
        std::set<std::pair<int, int>> occupied = taken;
        for (const Prop& p : props) occupied.insert({ p.cell.x, p.cell.y });
        for (int pass = 2; pass >= 1 && !connected(l, cells, occupied); --pass)
            for (size_t i = props.size(); i-- > 0 && !connected(l, cells, occupied);)
                if (props[i].kind == pass) {
                    occupied.erase({ props[i].cell.x, props[i].cell.y });
                    props[i].kind = 0;
                }
        for (const Prop& p : props) {
            if (p.kind == 0) continue;
            const Entry& e = theme.entries[p.entry];
            Rng pr = ctx.rng("clutter-pick", (ni * 4096 + static_cast<uint64_t>(p.cell.x * 64 + p.cell.y)) * 8 + p.entry);
            taken.insert({ p.cell.x, p.cell.y });
            if (put(theme, k, e, pr, l.cellPos(p.cell.x, p.cell.y), 0.0f, p.cell, static_cast<int>(ni), p.kind == 2 ? "a tall piece, WFC" : "a small piece, WFC")) ++clutter;
        }
    }

    void dressCorridors(const std::vector<CorridorCell>& corr) {
        std::map<std::pair<size_t, int>, int> counter; // (theme, entry) -> cells of that type seen
        for (const CorridorCell& c : corr) {
            const int ti = themeOfCell(c.cell.x, c.cell.y);
            const Theme& theme = themes[static_cast<size_t>(ti)];
            const kit::Kit* k = kits[static_cast<size_t>(ti)];
            const char* own = corridorMarker(c.kind);
            for (size_t ei = 0; ei < theme.entries.size(); ++ei) {
                const Entry& e = theme.entries[ei];
                const bool light = e.marker == "corridor-light" && c.kind == Corridor::Straight;
                if (e.marker != own && !light) continue;
                if (l.at(c.cell.x, c.cell.y) != ',' && l.at(c.cell.x, c.cell.y) != '+') continue; // a gate, a key or a torch is there
                int& seen = counter[{ static_cast<size_t>(ti), static_cast<int>(ei) }];
                const int index = seen++;
                if (e.every > 0 && index % e.every != 0) continue;
                Rng rng = ctx.rng("theme-corridor", (static_cast<uint64_t>(c.cell.x) * 4096 + static_cast<uint64_t>(c.cell.y)) * 16 + ei);
                if (!rng.chance(e.chance)) continue;
                float yaw = c.yaw;
                Entry used = e;
                if (light && (index / std::max(1, e.every)) % 2 == 1) { // lights alternate sides of the hallway
                    yaw += 180.0f;
                }
                put(theme, k, used, rng, l.cellPos(c.cell.x, c.cell.y), yaw, c.cell, -1, e.marker.c_str());
            }
        }
    }
};

} // namespace

void dress(Context& ctx, const std::vector<std::string>& names) {
    Dresser d(ctx);
    Layout& l = d.l;
    for (const std::string& name : names) {
        Theme t;
        std::string why;
        if (!load(name, t, &why)) {
            ctx.fail("theme: " + why);
            return;
        }
        d.kits.push_back(kit::find(t.kit));
        if (!d.kits.back()) ctx.note("theme " + t.name + ": no kit file for " + t.kit + ", it places no pieces");
        d.themes.push_back(std::move(t));
    }
    if (d.themes.empty()) return;
    d.nodeTheme = assign(l, d.themes.size());
    std::vector<int> degree(l.nodes.size(), 0);
    for (const Link& k : l.links) {
        if (k.a >= 0 && k.a < static_cast<int>(degree.size())) ++degree[static_cast<size_t>(k.a)];
        if (k.b >= 0 && k.b < static_cast<int>(degree.size())) ++degree[static_cast<size_t>(k.b)];
    }
    const std::vector<CorridorCell> corr = classify(l, roomTest(l));
    std::array<int, 5> kinds{};
    for (const CorridorCell& c : corr) ++kinds[static_cast<size_t>(c.kind)];
    std::set<std::pair<int, int>> taken;
    for (size_t i = 0; i < l.nodes.size(); ++i) d.dressRoom(i, degree, taken);
    d.dressCorridors(corr);
    l.stats["corridor-dead-ends"] = kinds[0];
    l.stats["corridor-straights"] = kinds[1];
    l.stats["corridor-corners"] = kinds[2];
    l.stats["corridor-tees"] = kinds[3];
    l.stats["corridor-crosses"] = kinds[4];
    l.stats["themes"] = static_cast<double>(d.themes.size());
    l.stats["theme-rooms"] = static_cast<double>(l.nodes.size());
    l.stats["theme-markers"] = d.markers;
    l.stats["theme-pieces"] = d.pieces;
    l.stats["theme-clutter"] = d.clutter;
    l.stats["placements"] = static_cast<double>(l.placements.size());
    std::string list;
    for (const Theme& t : d.themes) list += (list.empty() ? "" : " > ") + t.name;
    ctx.note("themes " + list + ": " + std::to_string(d.pieces) + " pieces from " + std::to_string(d.markers) + " markers");
}

// ---------------------------------------------------------------- stills

Still renderStill(const Layout& layout, int scale, size_t themes) {
    Still s;
    scale = std::max(1, scale);
    s.width = layout.width * scale;
    s.height = layout.height * scale;
    s.rgba.assign(static_cast<size_t>(s.width) * static_cast<size_t>(s.height) * 4, 255);
    // Okabe and Ito's colour-blind safe palette.
    static const std::array<std::array<uint8_t, 3>, 6> tint = { { { 230, 159, 0 }, { 86, 180, 233 }, { 0, 158, 115 }, { 204, 121, 167 }, { 0, 114, 178 }, { 213, 94, 0 } } };
    const std::vector<int> nodeTheme = assign(layout, std::max<size_t>(1, themes));
    auto px = [&](int x, int y, std::array<uint8_t, 3> c) {
        if (x < 0 || y < 0 || x >= s.width || y >= s.height) return;
        uint8_t* p = &s.rgba[(static_cast<size_t>(y) * static_cast<size_t>(s.width) + static_cast<size_t>(x)) * 4];
        p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; p[3] = 255;
    };
    auto cellFill = [&](int cx, int cy, std::array<uint8_t, 3> c, int inset = 0) {
        for (int y = inset; y < scale - inset; ++y)
            for (int x = inset; x < scale - inset; ++x) px(cx * scale + x, cy * scale + y, c);
    };
    const IsRoom isRoom = roomTest(layout);
    std::map<std::pair<int, int>, Corridor> kinds;
    for (const CorridorCell& c : classify(layout, isRoom)) kinds[{ c.cell.x, c.cell.y }] = c.kind;
    static const std::array<std::array<uint8_t, 3>, 5> corridorColour = { { { 213, 94, 0 }, { 150, 150, 150 }, { 240, 228, 66 }, { 0, 158, 115 }, { 204, 121, 167 } } };
    for (int y = 0; y < layout.height; ++y)
        for (int x = 0; x < layout.width; ++x) {
            const char g = layout.at(x, y);
            if (g == '#') { cellFill(x, y, { 28, 28, 34 }); continue; }
            const int node = layout.nodeAt(x, y);
            if (node >= 0 && !kinds.count({ x, y })) {
                const auto& t = tint[static_cast<size_t>(nodeTheme[static_cast<size_t>(node)]) % tint.size()];
                cellFill(x, y, { static_cast<uint8_t>(90 + t[0] / 3), static_cast<uint8_t>(90 + t[1] / 3), static_cast<uint8_t>(90 + t[2] / 3) });
            } else if (kinds.count({ x, y })) {
                cellFill(x, y, corridorColour[static_cast<size_t>(kinds[{ x, y }])]);
            } else {
                cellFill(x, y, { 120, 120, 120 });
            }
            if (g == 'S') cellFill(x, y, { 0, 200, 0 }, scale / 4);
            else if (g == 'B') cellFill(x, y, { 220, 0, 0 }, scale / 4);
            else if (g == 'C') cellFill(x, y, { 255, 215, 0 }, scale / 4);
            else if ((g >= '1' && g <= '9') || g == '=' || g == '%') cellFill(x, y, { 255, 0, 255 }, scale / 4);
            else if (g == '+') cellFill(x, y, { 255, 255, 255 }, scale / 4);
        }
    for (const Placement& p : layout.placements) {
        if (p.rule.rfind("theme ", 0) != 0) continue;
        cellFill(p.cell.x, p.cell.y, { 20, 20, 20 }, std::max(1, scale * 3 / 8));
    }
    return s;
}

bool writeStill(const Still& still, const std::string& path) {
    if (still.width <= 0 || still.height <= 0) return false;
    if (!isolation::checkWrite(path)) return false;
    return stbi_write_png(path.c_str(), still.width, still.height, 4, still.rgba.data(), still.width * 4) != 0;
}

} // namespace khy::gen::theme
