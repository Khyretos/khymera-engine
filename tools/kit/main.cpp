// kke_kit: tag a pack's pieces once, so every generator can use them (task 171, docs/KITS.md).
// `./kke kit ...` runs it.
//
//   ./kke kit guess --pack POLYGON_Dungeon --folder assets/synty/POLYGON_Dungeon --measure
//   ./kke kit guess --pack POLYGON_City_SourceFiles --listing synty-fbx-list.txt --bounds run.log
//   ./kke kit report POLYGON_Dungeon --needs dungeon [--truth answers.tsv]
//   ./kke kit pick POLYGON_Dungeon light torch --not handheld
//   ./kke kit list
//
// guess reads the names (a pack folder's model files, or a listing with one path a line), the
// bounds (measured with --measure from the files themselves, or read from a listing of
// "path<TAB>minx miny minz maxx maxy maxz" lines or an engine log's "loaded '...': ... bounds
// (..)..(..)" lines), and writes assets/kits/<pack>.kit.json, keeping every piece a person fixed
// ("by": "hand"). Only names and numbers go in the file: never a mesh.
#include "kke/Kit.h"
#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <system_error>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace kke;

namespace {

int usage() {
    std::printf(
        "kke_kit: tag a pack's pieces once, so every generator can use them (docs/KITS.md)\n"
        "  guess --pack NAME (--folder DIR | --listing FILE [--prefix TEXT]) [--bounds FILE]... [--measure] [--out FILE] [--alias NAME]...\n"
        "  report PACK|FILE [--needs dungeon|city|weapons] [--truth FILE]\n"
        "  pick PACK|FILE ROLE [TAG...] [--not TAG]...\n"
        "  list\n"
        "Kits are read from KKE_KITS_DIR, <runtime>/assets/kits and ./assets/kits.\n");
    return 2;
}

bool modelFile(const fs::path& p) {
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e == ".fbx" || e == ".obj" || e == ".glb" || e == ".gltf";
}

std::string stemOf(const std::string& path) {
    const fs::path p(path);
    return p.stem().string();
}

// "path<TAB>minx miny minz maxx maxy maxz" or an engine log's "loaded '...name.fbx': ... bounds (a,b,c)..(d,e,f)".
void readBounds(const std::string& file, std::map<std::string, kit::Bounds>& out) {
    std::ifstream in(file);
    if (!in) {
        std::fprintf(stderr, "kke_kit: can't read %s\n", file.c_str());
        return;
    }
    static const std::regex logLine(R"(loaded '([^']+)'.*bounds \(([-0-9.e]+),([-0-9.e]+),([-0-9.e]+)\)\.\.\(([-0-9.e]+),([-0-9.e]+),([-0-9.e]+)\))");
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        std::smatch m;
        kit::Bounds b;
        std::string path;
        if (std::regex_search(line, m, logLine)) {
            path = m[1].str();
            b.min = { std::stof(m[2].str()), std::stof(m[3].str()), std::stof(m[4].str()) };
            b.max = { std::stof(m[5].str()), std::stof(m[6].str()), std::stof(m[7].str()) };
        } else {
            const size_t tab = line.find('\t');
            if (tab == std::string::npos) continue;
            path = line.substr(0, tab);
            std::istringstream nums(line.substr(tab + 1));
            if (!(nums >> b.min.x >> b.min.y >> b.min.z >> b.max.x >> b.max.y >> b.max.z)) continue;
        }
        if (!modelFile(path)) continue;
        b.known = true;
        out[stemOf(path)] = b;
        ++n;
    }
    std::printf("bounds: %d from %s\n", n, file.c_str());
}

std::vector<glm::vec3> pointsOf(const ModelData& d) {
    std::vector<glm::vec3> pts;
    for (const ModelMesh& m : d.meshes)
        for (const ModelVertex& v : m.vertices) pts.push_back(v.position);
    return pts;
}

const kit::Kit* kitOf(const std::string& packOrFile, kit::Kit& storage) {
    if (packOrFile.size() > 9 && packOrFile.compare(packOrFile.size() - 9, 9, ".kit.json") == 0) {
        std::string why;
        if (!kit::load(packOrFile, storage, &why)) {
            std::fprintf(stderr, "kke_kit: %s\n", why.c_str());
            return nullptr;
        }
        return &storage;
    }
    const kit::Kit* k = kit::find(packOrFile);
    if (!k) {
        std::string where;
        for (const auto& f : kit::folders()) where += " " + f.string();
        std::fprintf(stderr, "kke_kit: no kit for '%s' (looked in%s)%s%s\n", packOrFile.c_str(), where.c_str(),
                     kit::lastProblem().empty() ? "" : "; a file failed: ", kit::lastProblem().c_str());
    }
    return k;
}

int guessCommand(int argc, char** argv) {
    std::string pack, folder, listing, prefix, outFile;
    std::vector<std::string> boundsFiles, aliases;
    bool measureFiles = false;
    for (int a = 2; a < argc; ++a) {
        const std::string arg = argv[a];
        auto next = [&]() -> std::string { return a + 1 < argc ? argv[++a] : std::string(); };
        if (arg == "--pack") pack = next();
        else if (arg == "--folder") folder = next();
        else if (arg == "--listing") listing = next();
        else if (arg == "--prefix") prefix = next();
        else if (arg == "--bounds") boundsFiles.push_back(next());
        else if (arg == "--measure") measureFiles = true;
        else if (arg == "--out") outFile = next();
        else if (arg == "--alias") aliases.push_back(next());
        else {
            std::fprintf(stderr, "kke_kit guess: unknown '%s'\n", arg.c_str());
            return usage();
        }
    }
    if (pack.empty() || (folder.empty() == listing.empty())) return usage();
    if (outFile.empty()) outFile = (fs::path("assets") / "kits" / (pack + ".kit.json")).string();
    // The names, and each one's path inside the pack.
    std::vector<std::string> names;
    std::map<std::string, std::string> files;
    std::map<std::string, fs::path> onDisk;
    if (!folder.empty()) {
        std::error_code ec;
        std::vector<fs::path> found;
        for (auto it = fs::recursive_directory_iterator(folder, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec) && modelFile(it->path())) found.push_back(it->path());
        std::sort(found.begin(), found.end());
        for (const fs::path& p : found) {
            const std::string stem = p.stem().string();
            if (files.count(stem)) continue; // the first (sorted) wins: FBX/ before FBX/Unreal/
            names.push_back(stem);
            files[stem] = fs::relative(p, folder, ec).generic_string();
            onDisk[stem] = p;
        }
    } else {
        std::ifstream in(listing);
        if (!in) {
            std::fprintf(stderr, "kke_kit: can't read %s\n", listing.c_str());
            return 1;
        }
        std::string line;
        while (std::getline(in, line)) {
            const std::string path = line.substr(0, line.find('\t'));
            if (!prefix.empty() && path.rfind(prefix, 0) != 0) continue;
            if (!modelFile(path)) continue;
            const std::string stem = stemOf(path);
            if (files.count(stem)) continue;
            names.push_back(stem);
            files[stem] = prefix.empty() ? path : path.substr(prefix.size());
        }
    }
    std::map<std::string, kit::Bounds> bounds;
    for (const std::string& f : boundsFiles) readBounds(f, bounds);
    kit::Kit previous;
    const bool hadPrevious = fs::exists(outFile) && kit::load(outFile, previous);
    // Measured from the files: bounds, and a weapon's grip from its shape.
    std::map<std::string, std::vector<glm::vec3>> shapes;
    if (measureFiles) {
        int ok = 0, bad = 0;
        for (const auto& [stem, path] : onDisk) {
            try {
                ModelLoadOptions o;
                o.allowNoMeshes = true;
                const ModelData d = loadModel(path.string(), o);
                if (d.meshes.empty()) continue;
                kit::Bounds b;
                b.min = d.boundsMin;
                b.max = d.boundsMax;
                b.known = true;
                bounds[stem] = b;
                if (kit::guess(stem).role == kit::Role::Weapon) shapes[stem] = pointsOf(d);
                ++ok;
            } catch (const std::exception& e) {
                std::fprintf(stderr, "kke_kit: %s: %s\n", path.string().c_str(), e.what());
                ++bad;
            }
        }
        std::printf("measured: %d models (%d could not be read)\n", ok, bad);
    }
    kit::Kit k = kit::guessKit(pack, names, bounds, hadPrevious ? &previous : nullptr);
    for (const std::string& a : aliases)
        if (std::find(k.aliases.begin(), k.aliases.end(), a) == k.aliases.end()) k.aliases.push_back(a);
    for (kit::Piece& p : k.pieces) {
        if (p.file.empty()) {
            const auto f = files.find(p.name);
            if (f != files.end()) p.file = f->second;
        }
        const auto s = shapes.find(p.name);
        if (s != shapes.end() && p.hasGrip && p.by != "hand") p.grip = kit::gripFromShape(s->second, p.grip);
    }
    k.source = !folder.empty() ? (measureFiles ? "pack folder, measured" : "pack folder") : "listing " + fs::path(listing).filename().string();
    if (!boundsFiles.empty()) k.source += " + bounds from " + std::to_string(boundsFiles.size()) + " file(s)";
    std::string why;
    if (!kit::save(k, outFile, &why)) {
        std::fprintf(stderr, "kke_kit: %s\n", why.c_str());
        return 1;
    }
    std::printf("%s: %s", outFile.c_str(), kit::report(k).text().c_str());
    if (k.module > 0.0f) std::printf("module %.2f m, storey %.2f m\n", static_cast<double>(k.module), static_cast<double>(k.height));
    else std::printf("module unknown: no wall or floor tile measured yet (--measure on the PC)\n");
    return 0;
}

std::map<std::string, kit::Role> readTruth(const std::string& file) {
    std::map<std::string, kit::Role> t;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line);
        std::string name, role;
        kit::Role r{};
        if (s >> name >> role && kit::roleFromName(role, r)) t[name] = r;
    }
    return t;
}

int reportCommand(int argc, char** argv) {
    if (argc < 3) return usage();
    kit::Kit storage;
    const kit::Kit* k = kitOf(argv[2], storage);
    if (!k) return 1;
    std::printf("%s (%s)\n%s", k->pack.c_str(), k->source.c_str(), kit::report(*k).text().c_str());
    if (k->module > 0.0f) std::printf("module %.2f m, storey %.2f m\n", static_cast<double>(k->module), static_cast<double>(k->height));
    for (const std::string& n : k->notes) std::printf("note: %s\n", n.c_str());
    for (int a = 3; a < argc; ++a) {
        const std::string arg = argv[a];
        if (arg == "--needs" && a + 1 < argc) {
            const std::string s = argv[++a];
            const auto miss = kit::missing(*k, s);
            if (miss.empty()) std::printf("needs for %s: all there\n", s.c_str());
            for (const std::string& m : miss) std::printf("needs for %s: missing %s\n", s.c_str(), m.c_str());
        } else if (arg == "--truth" && a + 1 < argc) {
            const auto truth = readTruth(argv[++a]);
            std::vector<std::string> misses;
            const float acc = kit::accuracy(*k, truth, &misses);
            std::printf("checked by a person: %zu pieces, the guess got %.1f%% right\n", truth.size(), static_cast<double>(acc) * 100.0);
            for (const std::string& m : misses) std::printf("  miss: %s\n", m.c_str());
        }
    }
    return 0;
}

int pickCommand(int argc, char** argv) {
    if (argc < 4) return usage();
    kit::Kit storage;
    const kit::Kit* k = kitOf(argv[2], storage);
    if (!k) return 1;
    kit::Want w;
    if (!kit::roleFromName(argv[3], w.role)) {
        std::fprintf(stderr, "kke_kit: unknown role '%s'\n", argv[3]);
        return 1;
    }
    for (int a = 4; a < argc; ++a) {
        if (std::strcmp(argv[a], "--not") == 0 && a + 1 < argc) w.none.emplace_back(argv[++a]);
        else if (std::strcmp(argv[a], "--fits") == 0) w.fits = true;
        else w.all.emplace_back(argv[a]);
    }
    const auto m = kit::matches(*k, w);
    std::printf("%zu match(es), plainest first\n", m.size());
    for (const kit::Piece* p : m) {
        std::string tags;
        for (const std::string& t : p->tags) tags += " " + t;
        std::printf("  %s  [%s]%s\n", p->name.c_str(), tags.c_str() + (tags.empty() ? 0 : 1), p->bounds.known ? "" : "  (not measured)");
    }
    return m.empty() ? 1 : 0;
}

int listCommand() {
    const auto kits = kit::all();
    if (kits.empty()) std::printf("no kit files found\n");
    for (const kit::Kit* k : kits) {
        const kit::Report r = kit::report(*k);
        std::printf("%-28s %4d pieces, hit rate %.1f%%, %d measured\n", k->pack.c_str(), r.pieces, static_cast<double>(r.hitRate()) * 100.0, r.measured);
    }
    if (!kit::lastProblem().empty()) std::printf("a file failed: %s\n", kit::lastProblem().c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    const std::string cmd = argv[1];
    if (cmd == "guess") return guessCommand(argc, argv);
    if (cmd == "report") return reportCommand(argc, argv);
    if (cmd == "pick") return pickCommand(argc, argv);
    if (cmd == "list") return listCommand();
    return usage();
}
