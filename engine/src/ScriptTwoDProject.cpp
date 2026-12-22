// Project tilemaps: the atlases and tilemaps a person makes in the editor's 2D panel (no script needed), kept in twod_project.json
// beside the scripts and made again by every run of the game. docs/TWO_D.md "Project tilemaps".
// Credit: original (the data shape follows the editor's own tilemap_edits.json, ScriptTwoD.cpp).
#include "AssetImage.h"
#include "khy/Isolation.h"
#include "khy/ScriptTwoD.h"

#include "khy/DevTools.h"
#include "khy/Gen.h"
#include "khy/Log.h"

#include <stb_image.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <functional>
#include <map>
#include <numeric>
#include <system_error>

namespace khy {

namespace {

constexpr int kMostCells = 512; // a project tilemap is at most 512 x 512 cells

bool plainRelative(const std::string& p) {
    return !(p.empty() || p.size() > 255 || p.find("..") != std::string::npos || p[0] == '/' || p[0] == '\\' || p.find(':') != std::string::npos);
}

// A name a person can read back and a file can hold: letters, digits, space, - and _; 1 to 40 characters.
bool goodName(const std::string& n) {
    if (n.empty() || n.size() > 40) return false;
    return std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isalnum(c) || c == ' ' || c == '-' || c == '_'; });
}

} // namespace

std::filesystem::path ScriptTwoD::projectFolder() const {
    // The editor sets KHY_PROJECT_DIR for the project it opened (the Projects page, ./khy open); else the scripts' folder's parent.
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) return std::filesystem::path(project);
    if (searchDirs.empty()) return std::filesystem::path(".");
    const std::filesystem::path scripts = searchDirs.front();
    return scripts.filename() == "scripts" && scripts.has_parent_path() ? scripts.parent_path() : scripts;
}

std::filesystem::path ScriptTwoD::projectFile() const {
    return projectFolder() / "twod_project.json"; // beside game.json: it is the project's own data
}

bool ScriptTwoD::addProjectAtlas(const std::string& name, const std::string& image, int tile, std::string* error, bool smooth) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!goodName(name)) return fail("give the tile picture a name of 1 to 40 letters, digits, spaces, - or _");
    if (!plainRelative(image)) return fail("the picture must be a file inside the project's folder");
    if (tile < 1 || tile > 1024) return fail("the tile size must be between 1 and 1024 pixels");
    const std::filesystem::path path = projectFolder() / image;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return fail("there is no picture '" + image + "' in the project");
    int w = 0, h = 0, n = 0;
    if (!assetImageInfo(path.string(), &w, &h, &n)) return fail("'" + image + "' is not a picture the engine can read (PNG, JPG, BMP, TGA)");
    if (w < tile || h < tile) return fail("the picture is " + std::to_string(w) + " x " + std::to_string(h) + " pixels: smaller than one " + std::to_string(tile) + " pixel tile");
    Atlas a;
    a.name = name;
    a.path = path.string();
    a.source = projectFile().string();
    a.columns = w / tile;
    a.rows = h / tile;
    a.width = w;
    a.height = h;
    a.tileW = a.tileH = tile;
    a.pixel = !smooth;
    addAtlas(std::move(a));
    const auto it = std::find_if(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == name; });
    if (it != m_projectAtlases.end()) *it = { name, image, tile, smooth };
    else m_projectAtlases.push_back({ name, image, tile, smooth });
    return true;
}

bool ScriptTwoD::removeProjectAtlas(const std::string& name) {
    const auto it = std::find_if(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == name; });
    if (it == m_projectAtlases.end()) return false;
    for (const ProjectMap& m : m_projectMaps)
        if (m.atlas == name) return false;
    m_projectAtlases.erase(it);
    return true; // the atlas stays in the draw list unused: nothing draws it, and the same name replaces it later
}

int ScriptTwoD::addProjectMap(const std::string& name, const std::string& atlas, int width, int height, float tileSize, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return -1;
    };
    if (!goodName(name)) return fail("give the tilemap a name of 1 to 40 letters, digits, spaces, - or _");
    for (const ProjectMap& m : m_projectMaps)
        if (m.name == name) return fail("a tilemap called '" + name + "' is already there");
    if (width < 1 || height < 1 || width > kMostCells || height > kMostCells) return fail("the size must be between 1 and " + std::to_string(kMostCells) + " cells each way");
    if (!(tileSize >= 0.05f && tileSize <= 100.0f)) return fail("a cell must be between 0.05 and 100 world units");
    int atlasIndex = -1;
    for (size_t i = 0; i < m_atlases.size(); ++i)
        if (m_atlases[i].name == atlas) atlasIndex = int(i);
    if (atlasIndex < 0 || std::none_of(m_projectAtlases.begin(), m_projectAtlases.end(), [&](const ProjectAtlas& p) { return p.name == atlas; }))
        return fail("pick a tile picture first (Tile picture, Add)");
    MapLayer m;
    m.id = m_next++;
    m.source = projectFile().string();
    m.atlas = atlasIndex;
    m.map = Tilemap(width, height, tileSize, glm::vec2(0.0f));
    m.collides = true;
    m_maps.push_back(std::move(m)); // not addMap: a stale tilemap_edits.json entry must not fill a new, empty tilemap
    m_projectMaps.push_back({ m_maps.back().id, name, atlas });
    m_active = true;
    return m_maps.back().id;
}

bool ScriptTwoD::removeProjectMap(int id) {
    const auto pm = std::find_if(m_projectMaps.begin(), m_projectMaps.end(), [&](const ProjectMap& p) { return p.id == id; });
    if (pm == m_projectMaps.end()) return false;
    m_projectMaps.erase(pm);
    dropIsoView(id);
    m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [&](const MapLayer& l) { return l.id == id; }), m_maps.end());
    return true;
}

std::string ScriptTwoD::projectMapName(int id) const {
    for (const ProjectMap& p : m_projectMaps)
        if (p.id == id) return p.name;
    return {};
}

bool ScriptTwoD::saveProject(std::string* where, std::string* error) const {
    nlohmann::json atlases = nlohmann::json::array();
    for (const ProjectAtlas& a : m_projectAtlases) atlases.push_back({ { "name", a.name }, { "image", a.image }, { "tile", a.tile }, { "smooth", a.smooth } });
    nlohmann::json maps = nlohmann::json::array();
    for (const ProjectMap& pm : m_projectMaps) {
        const MapLayer* layer = nullptr;
        for (const MapLayer& l : m_maps)
            if (l.id == pm.id) layer = &l;
        if (!layer) continue;
        const Tilemap& t = layer->map;
        nlohmann::json tiles = nlohmann::json::array();
        int most = 0;
        for (int y = 0; y < t.height(); ++y)
            for (int x = 0; x < t.width(); ++x) {
                tiles.push_back(int(t.at(x, y)));
                most = std::max(most, int(t.at(x, y)));
            }
        if (layer->atlas >= 0 && size_t(layer->atlas) < m_atlases.size()) most = std::max(most, m_atlases[size_t(layer->atlas)].columns * m_atlases[size_t(layer->atlas)].rows);
        std::string solid;
        for (int tile = 1; tile <= most; ++tile) solid += t.solid(uint16_t(tile)) ? '1' : '0';
        maps.push_back({ { "name", pm.name }, { "atlas", pm.atlas }, { "width", t.width() }, { "height", t.height() }, { "tile", t.tileSize() }, { "tiles", tiles }, { "solid", solid } });
    }
    nlohmann::json dungeons = nlohmann::json::array();
    auto cells = [](const std::vector<glm::ivec2>& v) {
        nlohmann::json a = nlohmann::json::array();
        for (const glm::ivec2& c : v) a.push_back({ c.x, c.y });
        return a;
    };
    for (const ProjectDungeon& d : m_projectDungeons) {
        nlohmann::json rooms = nlohmann::json::array();
        for (const ProjectDungeon::Room& r : d.roomList) rooms.push_back({ r.x, r.y, r.w, r.h });
        dungeons.push_back({ { "name", d.name }, { "view", d.view }, { "seed", d.seed }, { "rooms", d.rooms }, { "width", d.width }, { "height", d.height },
                             { "enemiesPerRoom", d.enemiesPerRoom }, { "coins", d.coins }, { "floorTile", d.floorTile }, { "wallTile", d.wallTile }, { "floorColour", { d.floorColour.r, d.floorColour.g, d.floorColour.b } }, { "wallColour", { d.wallColour.r, d.wallColour.g, d.wallColour.b } },
                             { "roomList", rooms }, { "start", { d.start.x, d.start.y } }, { "exit", { d.exit.x, d.exit.y } },
                             { "enemyCells", cells(d.enemies) }, { "coinCells", cells(d.coinCells) } });
    }
    const std::filesystem::path file = projectFile();
    khy::isolation::ofstream out(file);
    if (!out) {
        if (error) *error = "cannot write " + file.string();
        return false;
    }
    out << nlohmann::json{ { "format", "khy-twod-project-1" }, { "atlases", atlases }, { "maps", maps }, { "dungeons", dungeons }, { "pixelsPerUnit", m_pixelsPerUnit } }.dump(1);
    if (where) *where = file.string();
    return true;
}

bool ScriptTwoD::loadProject(std::string* error) {
    m_projectLoaded = true;
    std::error_code ec;
    const std::filesystem::path file = projectFile();
    if (!std::filesystem::is_regular_file(file, ec)) return true; // no project tilemaps: nothing to do
    try {
        std::ifstream in(file);
        const nlohmann::json j = nlohmann::json::parse(in);
        if (j.value("format", std::string()) != "khy-twod-project-1") {
            if (error) *error = file.string() + ": not a twod_project.json this engine knows (format khy-twod-project-1)";
            return false;
        }
        if (const float ppu = j.value("pixelsPerUnit", 0.0f); ppu > 0.0f) m_pixelsPerUnit = ppu;
        for (const auto& a : j.value("atlases", nlohmann::json::array())) {
            std::string why;
            if (!addProjectAtlas(a.value("name", ""), a.value("image", ""), a.value("tile", 0), &why, a.value("smooth", true))) {
                log::get("ScriptTwoD")->warn("{}: atlas '{}': {}", file.string(), a.value("name", ""), why);
                if (error) *error = why;
            }
        }
        for (const auto& m : j.value("maps", nlohmann::json::array())) {
            std::string why;
            const int w = m.value("width", 0), h = m.value("height", 0);
            const int id = addProjectMap(m.value("name", ""), m.value("atlas", ""), w, h, m.value("tile", 1.0f), &why);
            if (id < 0) {
                log::get("ScriptTwoD")->warn("{}: tilemap '{}': {}", file.string(), m.value("name", ""), why);
                if (error) *error = why;
                continue;
            }
            Tilemap* t = editableMap(id);
            const auto& tiles = m.at("tiles");
            if (t && tiles.is_array() && tiles.size() == size_t(w) * size_t(h))
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) t->set(x, y, uint16_t(std::clamp(tiles[size_t(y) * size_t(w) + size_t(x)].get<int>(), 0, 65535)));
            const std::string solid = m.value("solid", std::string());
            if (t)
                for (size_t i = 0; i < solid.size(); ++i) t->setSolid(uint16_t(i + 1), solid[i] == '1');
        }
        for (const auto& d : j.value("dungeons", nlohmann::json::array())) {
            ProjectDungeon pd;
            pd.name = d.value("name", "dungeon");
            pd.view = d.value("view", std::string("top-down"));
            pd.gravity = pd.view == "side-scroller";
            pd.seed = d.value("seed", 1);
            pd.rooms = d.value("rooms", 10);
            pd.width = d.value("width", 48);
            pd.height = d.value("height", 36);
            pd.enemiesPerRoom = d.value("enemiesPerRoom", 2);
            pd.coins = d.value("coins", 5);
            pd.floorTile = d.value("floorTile", 1);
            pd.wallTile = d.value("wallTile", 7);
            auto rgb = [](const nlohmann::json& a, glm::vec3 fallback) { return a.is_array() && a.size() == 3 ? glm::vec3(a[0].get<float>(), a[1].get<float>(), a[2].get<float>()) : fallback; };
            pd.floorColour = rgb(d.value("floorColour", nlohmann::json()), pd.floorColour);
            pd.wallColour = rgb(d.value("wallColour", nlohmann::json()), pd.wallColour);
            for (const auto& r : d.value("roomList", nlohmann::json::array()))
                if (r.is_array() && r.size() == 4) pd.roomList.push_back({ r[0].get<int>(), r[1].get<int>(), r[2].get<int>(), r[3].get<int>() });
            auto cell = [](const nlohmann::json& a, glm::ivec2 fallback) { return a.is_array() && a.size() == 2 ? glm::ivec2(a[0].get<int>(), a[1].get<int>()) : fallback; };
            pd.start = cell(d.value("start", nlohmann::json()), glm::ivec2(0));
            pd.exit = cell(d.value("exit", nlohmann::json()), glm::ivec2(0));
            for (const auto& c : d.value("enemyCells", nlohmann::json::array())) pd.enemies.push_back(cell(c, glm::ivec2(0)));
            for (const auto& c : d.value("coinCells", nlohmann::json::array())) pd.coinCells.push_back(cell(c, glm::ivec2(0)));
            m_projectDungeons.push_back(std::move(pd));
        }
        for (const ProjectDungeon& pd : m_projectDungeons) applyDungeonColours(pd);
        for (const ProjectDungeon& pd : m_projectDungeons)
            if (pd.view == "isometric")
                for (const ProjectMap& pm : m_projectMaps)
                    if (pm.name == pd.name) makeIsoView(pm.id);
        if (!m_projectDungeons.empty()) fitProjectView(m_projectDungeons.back());
    } catch (const std::exception& e) {
        if (error) *error = file.string() + ": " + e.what();
        log::get("ScriptTwoD")->warn("{}: {}", file.string(), e.what());
        return false;
    }
    return !error || error->empty();
}

namespace {

// A small deterministic random stream (splitmix64): the same seed gives the same places on every platform.
struct Stream {
    uint64_t state;
    explicit Stream(uint64_t seed) : state(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint64_t next() {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    size_t below(size_t n) { return n ? size_t(next() % n) : 0; }
};

} // namespace

bool ScriptTwoD::makeProjectDungeon(ProjectDungeon& d, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!goodName(d.name)) return fail("give the dungeon a name of 1 to 40 letters, digits, spaces, - or _");
    if (m_projectAtlases.empty()) return fail("add a tile picture first (Tile picture, Add tile picture)");
    d.seed = std::clamp(d.seed, 0, 2147483647);
    d.rooms = std::clamp(d.rooms, 2, 80);
    d.width = std::clamp(d.width, 16, 256);
    d.height = std::clamp(d.height, 16, 256);
    d.enemiesPerRoom = std::clamp(d.enemiesPerRoom, 0, 20);
    d.coins = std::clamp(d.coins, 0, 100);
    if (d.floorTile < 1 || d.wallTile < 1 || d.floorTile == d.wallTile) return fail("floor and wall need two different tiles (pick a tile in the palette, then Floor = picked tile and Wall = picked tile)");
    const gen::Generator* generator = gen::registry().find("dungeon");
    if (!generator) return fail("the dungeon maker is not in this build");
    const gen::Result made = gen::run(*generator, std::map<std::string, std::string>{ { "seed", std::to_string(d.seed) }, { "rooms", std::to_string(d.rooms) },
                                                                                        { "width", std::to_string(d.width) }, { "height", std::to_string(d.height) },
                                                                                        { "theme", "none" }, { "rules", "none" } });
    if (!made.ok) return fail(made.error.empty() ? "the dungeon maker found no dungeon for these settings" : made.error);
    const gen::Layout& L = made.layout;
    const int w = L.width, h = L.height;
    if (w < 1 || h < 1 || int(L.rows.size()) < h) return fail("the dungeon maker gave an empty map");
    auto floorAt = [&](int x, int row) { return x >= 0 && row >= 0 && x < w && row < h && x < int(L.rows[size_t(row)].size()) && L.rows[size_t(row)][size_t(x)] != '#'; };
    if (d.view != "top-down" && d.view != "isometric" && d.view != "side-scroller") return fail("the view is top-down, isometric or side-scroller");
    if (d.view == "side-scroller") {
        // A side-scroller takes the generator's room graph as the order of its chambers (entrance first, deepest last): each room's width sets its chamber's.
        std::vector<size_t> byDepth(L.nodes.size());
        std::iota(byDepth.begin(), byDepth.end(), size_t(0));
        std::stable_sort(byDepth.begin(), byDepth.end(), [&](size_t a, size_t b) { return L.nodes[a].depth < L.nodes[b].depth; });
        std::vector<int> widths;
        widths.reserve(byDepth.size());
        for (const size_t i : byDepth) widths.push_back(L.nodes[i].size.x);
        return buildSideDungeon(d, widths, error);
    }
    // Rooms: the graph's rectangles, turned so y goes up. The entrance is the first room, the exit the one furthest from it.
    d.roomList.clear();
    int entrance = 0, furthest = 0, deepest = -1;
    for (size_t i = 0; i < L.nodes.size(); ++i) {
        const gen::Node& n = L.nodes[i];
        d.roomList.push_back({ n.cell.x, h - n.cell.y - n.size.y, n.size.x, n.size.y });
        if (n.kind == "entrance") entrance = int(i);
        if (n.depth > deepest) {
            deepest = n.depth;
            furthest = int(i);
        }
    }
    if (d.roomList.empty()) return fail("the dungeon maker made no rooms");
    auto middle = [&](size_t i) {
        const ProjectDungeon::Room& r = d.roomList[i];
        return glm::ivec2(r.x + r.w / 2, r.y + r.h / 2);
    };
    d.start = middle(size_t(entrance));
    d.exit = middle(size_t(furthest));
    // Floor cells of a room (in y-up cells), for placing things.
    auto roomCells = [&](size_t i) {
        std::vector<glm::ivec2> out;
        const ProjectDungeon::Room& r = d.roomList[i];
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x)
                if (floorAt(x, h - 1 - y)) out.push_back({ x, y });
        return out;
    };
    Stream rng(uint64_t(d.seed));
    d.enemies.clear();
    d.coinCells.clear();
    auto taken = [&](const glm::ivec2& c) {
        return c == d.start || c == d.exit || std::find(d.enemies.begin(), d.enemies.end(), c) != d.enemies.end() || std::find(d.coinCells.begin(), d.coinCells.end(), c) != d.coinCells.end();
    };
    for (size_t i = 0; i < d.roomList.size(); ++i) {
        if (int(i) == entrance) continue; // the player starts here: no enemies
        std::vector<glm::ivec2> cells = roomCells(i);
        for (int k = 0; k < d.enemiesPerRoom && !cells.empty(); ++k) {
            for (int tries = 0; tries < 24; ++tries) {
                const size_t pick = rng.below(cells.size());
                if (taken(cells[pick])) continue;
                d.enemies.push_back(cells[pick]);
                break;
            }
        }
    }
    // Coins: one in each of different rooms (every room but the entrance, in a shuffled order), round again when there are fewer rooms than coins.
    std::vector<size_t> order;
    for (size_t i = 0; i < d.roomList.size(); ++i)
        if (int(i) != entrance) order.push_back(i);
    for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[rng.below(i)]);
    for (int k = 0; k < d.coins && !order.empty(); ++k) {
        const std::vector<glm::ivec2> cells = roomCells(order[size_t(k) % order.size()]);
        for (int tries = 0; tries < 24 && !cells.empty(); ++tries) {
            const glm::ivec2 c = cells[rng.below(cells.size())];
            if (taken(c)) continue;
            d.coinCells.push_back(c);
            break;
        }
    }
    return applyDungeon(d, w, h, [&](int x, int y) { return floorAt(x, h - 1 - y); }, error);
}

bool ScriptTwoD::applyDungeon(ProjectDungeon& d, int w, int h, const std::function<bool(int, int)>& open, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    // The tilemap: the same name as the dungeon. Same size: fill it; otherwise make it anew.
    int mapId = -1;
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == d.name) mapId = pm.id;
    const std::string atlas = mapId >= 0 ? std::find_if(m_projectMaps.begin(), m_projectMaps.end(), [&](const ProjectMap& pm) { return pm.id == mapId; })->atlas : m_projectAtlases.front().name;
    if (mapId >= 0) {
        const Tilemap* old = editableMap(mapId);
        if (!old || old->width() != w || old->height() != h) {
            removeProjectMap(mapId);
            mapId = -1;
        }
    }
    if (mapId < 0) {
        std::string why;
        mapId = addProjectMap(d.name, atlas, w, h, 1.0f, &why);
        if (mapId < 0) return fail(why);
    }
    Tilemap* map = editableMap(mapId);
    for (int row = 0; row < h; ++row)
        for (int x = 0; x < w; ++x) map->set(x, h - 1 - row, uint16_t(open(x, h - 1 - row) ? (d.view == "side-scroller" ? 0 : d.floorTile) : d.wallTile));
    map->setSolid(uint16_t(d.wallTile), true);
    map->setSolid(uint16_t(d.floorTile), false);
    d.width = w;
    d.height = h;
    d.gravity = d.view == "side-scroller";
    if (MapLayer* pl = layer(mapId)) { // colours first: the isometric picture copies them
        pl->tileTints.assign(size_t(std::max(d.floorTile, d.wallTile)) + 1, glm::vec4(1.0f));
        pl->tileTints[size_t(d.floorTile)] = glm::vec4(d.floorColour, 1.0f);
        pl->tileTints[size_t(d.wallTile)] = glm::vec4(d.wallColour, 1.0f);
    }
    dropIsoView(mapId);
    if (d.view == "isometric") makeIsoView(mapId);
    else if (MapLayer* l = layer(mapId)) l->visible = true;
    fitProjectView(d);
    const auto it = std::find_if(m_projectDungeons.begin(), m_projectDungeons.end(), [&](const ProjectDungeon& p) { return p.name == d.name; });
    if (it != m_projectDungeons.end()) *it = d;
    else m_projectDungeons.push_back(d);
    return true;
}


bool ScriptTwoD::buildSideDungeon(ProjectDungeon& d, const std::vector<int>& roomWidths, std::string* error) {
    // Chambers in a row: rock below and above, a tunnel between each pair, platforms inside. All from the seed.
    const int chambers = std::clamp(int(roomWidths.size()), 2, 24);
    const int h = std::clamp(d.height, 16, 28);
    const int floorY = 2, inner = std::min(h - 5, 12); // the air starts above 2 rows of rock; chambers are 'inner' high
    const int wall = 3;                                  // rock between two chambers
    std::vector<int> x0, cw;
    int x = 2;
    for (int i = 0; i < chambers; ++i) {
        const int width = std::clamp(roomWidths[size_t(i)] * 2, 8, 14);
        x0.push_back(x);
        cw.push_back(width);
        x += width + wall;
    }
    const int w = x - wall + 2;
    std::vector<char> air(size_t(w) * size_t(h), 0);
    auto at = [&](int cx, int cy) -> char& { return air[size_t(cy) * size_t(w) + size_t(cx)]; };
    d.roomList.clear();
    for (int i = 0; i < chambers; ++i) {
        for (int cy = floorY; cy < floorY + inner; ++cy)
            for (int cx = x0[size_t(i)]; cx < x0[size_t(i)] + cw[size_t(i)]; ++cx) at(cx, cy) = 1;
        d.roomList.push_back({ x0[size_t(i)], floorY, cw[size_t(i)], inner });
        if (i + 1 < chambers)
            for (int cy = floorY; cy < floorY + 3; ++cy)
                for (int cx = x0[size_t(i)] + cw[size_t(i)]; cx < x0[size_t(i) + 1]; ++cx) at(cx, cy) = 1; // the tunnel
    }
    Stream rng(uint64_t(d.seed) + 99);
    std::vector<std::vector<glm::ivec2>> stands{ size_t(chambers) };
    std::vector<std::vector<glm::ivec2>> platformTops{ size_t(chambers) };
    for (int i = 0; i < chambers; ++i) {
        // Platforms 3 wide at heights 5, 7 and 9 above the floor, away from the chamber's edges and from each other.
        const int count = 2 + int(rng.below(2));
        int lastX = -100;
        for (int k = 0; k < count; ++k) {
            const int px = x0[size_t(i)] + 2 + int(rng.below(size_t(std::max(1, cw[size_t(i)] - 7))));
            if (std::abs(px - lastX) < 4) continue;
            lastX = px;
            const int py = floorY + 3 + 2 * int(rng.below(3));
            if (py + 2 >= floorY + inner) continue;
            for (int cx = px; cx < px + 3; ++cx) at(cx, py) = 0; // rock: solid platform
            for (int cx = px; cx < px + 3; ++cx) platformTops[size_t(i)].push_back({ cx, py + 1 });
        }
        for (int cx = x0[size_t(i)] + 1; cx < x0[size_t(i)] + cw[size_t(i)] - 1; ++cx) stands[size_t(i)].push_back({ cx, floorY });
    }
    d.start = { x0[0] + 1, floorY };
    d.exit = { x0[size_t(chambers) - 1] + cw[size_t(chambers) - 1] - 2, floorY };
    d.enemies.clear();
    d.coinCells.clear();
    auto taken = [&](const glm::ivec2& c) {
        return c == d.start || c == d.exit || std::find(d.enemies.begin(), d.enemies.end(), c) != d.enemies.end() || std::find(d.coinCells.begin(), d.coinCells.end(), c) != d.coinCells.end();
    };
    for (int i = 1; i < chambers; ++i) // the first chamber is where you start: no enemies
        for (int k = 0; k < d.enemiesPerRoom; ++k)
            for (int tries = 0; tries < 24; ++tries) {
                const auto& pool = stands[size_t(i)];
                const glm::ivec2 c = pool[rng.below(pool.size())];
                if (taken(c) || std::abs(c.x - (x0[size_t(i)] + 1)) < 2) continue; // not right at the door
                d.enemies.push_back(c);
                break;
            }
    for (int k = 0; k < d.coins; ++k) {
        const int i = int((size_t(k) * 7 + rng.below(3)) % size_t(chambers));
        const auto& tops = platformTops[size_t(i)];
        for (int tries = 0; tries < 24; ++tries) {
            const glm::ivec2 c = !tops.empty() && rng.below(3) != 0 ? tops[rng.below(tops.size())] : stands[size_t(i)][rng.below(stands[size_t(i)].size())];
            if (taken(c)) continue;
            d.coinCells.push_back(c);
            break;
        }
    }
    return applyDungeon(d, w, h, [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < w && cy < h && at(cx, cy) != 0; }, error);
}

void ScriptTwoD::dropIsoView(int planId) {
    m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [&](const MapLayer& l) { return l.isoOf == planId && planId != 0; }), m_maps.end());
}

void ScriptTwoD::makeIsoView(int planId) {
    MapLayer* plan = layer(planId);
    if (!plan || plan->atlas < 0 || size_t(plan->atlas) >= m_atlases.size()) return;
    dropIsoView(planId);
    plan = layer(planId); // the list may have moved
    const Atlas& a = m_atlases[size_t(plan->atlas)];
    const float tw = float(a.tileW > 0 ? a.tileW : 64), th = tw * 0.5f;
    MapLayer v;
    v.id = m_next++;
    v.source = plan->source;
    v.atlas = plan->atlas;
    v.map = Tilemap(plan->map.width(), plan->map.height(), plan->map.tileSize(), plan->map.origin());
    v.collides = false; // it only draws: the plan layer is the collision grid
    v.isoCell = { tw, th };
    v.isoPx = 2.0f * plan->map.tileSize() / tw; // one step along a grid axis moves the picture by one tile in x and half a tile in y
    v.isoBase = glm::vec2(0.0f);
    v.isoOf = planId;
    v.isoWarp = true;
    v.tileTints = plan->tileTints;
    plan->visible = false; // hidden layers still collide
    m_maps.push_back(std::move(v));
    syncIsoViews();
}

void ScriptTwoD::syncIsoViews() {
    for (MapLayer& v : m_maps) {
        if (!v.isoOf) continue;
        const MapLayer* plan = nullptr;
        for (const MapLayer& l : m_maps)
            if (l.id == v.isoOf) plan = &l;
        if (!plan || plan->map.width() != v.map.width() || plan->map.height() != v.map.height()) continue;
        if (plan->map.version() == v.isoSeen) continue;
        // The picture shows the floor and the rim of walls next to it, so rooms read as floors with walls round them; rock deep inside stays empty.
        const Tilemap& g = plan->map;
        auto openAt = [&](int x, int y) { return x >= 0 && y >= 0 && x < g.width() && y < g.height() && g.at(x, y) != 0 && !g.solid(g.at(x, y)); };
        for (int y = 0; y < v.map.height(); ++y)
            for (int x = 0; x < v.map.width(); ++x) {
                const uint16_t t = g.at(x, y);
                const bool rim = t != 0 && g.solid(t) && (openAt(x + 1, y) || openAt(x - 1, y) || openAt(x, y + 1) || openAt(x, y - 1) || openAt(x + 1, y + 1) || openAt(x - 1, y - 1) || openAt(x + 1, y - 1) || openAt(x - 1, y + 1));
                v.map.set(x, y, uint16_t(t != 0 && (!g.solid(t) || rim) ? t : 0));
            }
        v.isoSeen = plan->map.version();
    }
}

bool ScriptTwoD::isoScreen(const std::string& dungeon, const glm::vec2& plan, glm::vec2& screen) const {
    int planId = 0;
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == dungeon) planId = pm.id;
    for (const MapLayer& v : m_maps) {
        if (!planId || v.isoOf != planId) continue;
        const float u = (plan.x - v.map.origin().x) / v.map.tileSize(), w = (plan.y - v.map.origin().y) / v.map.tileSize();
        const float xPic = (u + w) * v.isoCell.x * 0.5f, yPic = (u - w + float(v.map.height())) * v.isoCell.y * 0.5f;
        screen = v.isoBase + glm::vec2(xPic, -yPic) * v.isoPx;
        return true;
    }
    return false;
}

bool ScriptTwoD::isoPlan(const std::string& dungeon, const glm::vec2& screen, glm::vec2& plan) const {
    int planId = 0;
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == dungeon) planId = pm.id;
    for (const MapLayer& v : m_maps) {
        if (!planId || v.isoOf != planId) continue;
        const glm::vec2 pic = (screen - v.isoBase) / v.isoPx;
        const float a = 2.0f * pic.x / v.isoCell.x, b = 2.0f * (-pic.y) / v.isoCell.y - float(v.map.height());
        plan = v.map.origin() + glm::vec2((a + b) * 0.5f, (a - b) * 0.5f) * v.map.tileSize();
        return true;
    }
    return false;
}

void ScriptTwoD::fitProjectView(const ProjectDungeon& d) {
    m_active = true;
    const MapLayer* plan = nullptr;
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == d.name) plan = layer(pm.id);
    if (!plan) return;
    const float ts = plan->map.tileSize();
    const glm::vec2 centre = plan->map.origin() + glm::vec2(float(plan->map.width()), float(plan->map.height())) * ts * 0.5f;
    glm::vec2 look = centre;
    float height = float(plan->map.height()) * ts * 1.05f;
    if (d.view == "side-scroller" && !d.roomList.empty()) {
        // A side-scroller is long: look at the first chamber, big enough to read (a game's camera follows the player).
        const ProjectDungeon::Room& r = d.roomList.front();
        look = plan->map.origin() + glm::vec2(float(r.x) + float(r.w) * 0.5f, float(r.y) + float(r.h) * 0.5f) * ts;
        height = float(r.h + 4) * ts;
    }
    if (d.view == "isometric") {
        glm::vec2 screen;
        if (isoScreen(d.name, centre, screen)) look = screen;
        height = float(plan->map.width() + plan->map.height()) * ts * 0.5f * 1.05f; // the diamond picture's height
    }
    if (!m_cameraSet) {
        m_camera = look;
        m_viewHeight = std::clamp(height, 0.5f, 10000.0f);
    }
    if (!m_backgroundSet) m_clear = glm::vec4(0.94f, 0.93f, 0.9f, 1.0f); // paper: the Kenney scribbles are drawn on white
}

void ScriptTwoD::applyDungeonColours(const ProjectDungeon& d) {
    int mapId = 0;
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == d.name) mapId = pm.id;
    MapLayer* pl = mapId ? layer(mapId) : nullptr;
    if (!pl) return;
    pl->tileTints.assign(size_t(std::max(d.floorTile, d.wallTile)) + 1, glm::vec4(1.0f));
    pl->tileTints[size_t(d.floorTile)] = glm::vec4(d.floorColour, 1.0f);
    pl->tileTints[size_t(d.wallTile)] = glm::vec4(d.wallColour, 1.0f);
    for (MapLayer& v : m_maps)
        if (v.isoOf == mapId) v.tileTints = pl->tileTints;
}

ScriptTwoD::DungeonSnapshot ScriptTwoD::snapshotProjectDungeon(const std::string& name) const {
    DungeonSnapshot s;
    for (const ProjectDungeon& d : m_projectDungeons)
        if (d.name == name) {
            s.hadDungeon = true;
            s.dungeon = d;
        }
    for (const ProjectMap& pm : m_projectMaps) {
        if (pm.name != name) continue;
        for (const MapLayer& l : m_maps) {
            if (l.id != pm.id) continue;
            s.hadMap = true;
            s.width = l.map.width();
            s.height = l.map.height();
            s.tileSize = l.map.tileSize();
            s.atlas = pm.atlas;
            for (int y = 0; y < s.height; ++y)
                for (int x = 0; x < s.width; ++x) s.tiles.push_back(l.map.at(x, y));
            const int most = s.dungeon.wallTile > 0 ? std::max(s.dungeon.wallTile, s.dungeon.floorTile) : 64;
            for (int tile = 1; tile <= std::max(most, 64); ++tile) s.solid += l.map.solid(uint16_t(tile)) ? '1' : '0';
        }
    }
    return s;
}

void ScriptTwoD::restoreProjectDungeon(const std::string& name, const DungeonSnapshot& before) {
    for (const ProjectMap& pm : m_projectMaps)
        if (pm.name == name) {
            removeProjectMap(pm.id);
            break;
        }
    m_projectDungeons.erase(std::remove_if(m_projectDungeons.begin(), m_projectDungeons.end(), [&](const ProjectDungeon& d) { return d.name == name; }), m_projectDungeons.end());
    if (before.hadMap) {
        const int id = addProjectMap(name, before.atlas, before.width, before.height, before.tileSize);
        if (Tilemap* t = id >= 0 ? editableMap(id) : nullptr) {
            for (int y = 0; y < before.height; ++y)
                for (int x = 0; x < before.width; ++x) t->set(x, y, before.tiles[size_t(y) * size_t(before.width) + size_t(x)]);
            for (size_t i = 0; i < before.solid.size(); ++i) t->setSolid(uint16_t(i + 1), before.solid[i] == '1');
        }
    }
    if (before.hadDungeon) {
        m_projectDungeons.push_back(before.dungeon);
        applyDungeonColours(before.dungeon);
    }
    if (before.hadMap && before.hadDungeon && before.dungeon.view == "isometric")
        for (const ProjectMap& pm : m_projectMaps)
            if (pm.name == name) makeIsoView(pm.id);
}

} // namespace khy
