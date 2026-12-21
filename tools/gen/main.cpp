// khy_gen: one command makes a world (task 170, khy/Gen.h, docs/WORLD_GENERATORS.md).
//
//   ./khy gen                               what there is
//   ./khy gen list                          every generator, one a line
//   ./khy gen help dungeon                  its parameters (type, default, range) and stages
//   ./khy gen dungeon --seed 42             makes it, prints the map and the counts
//   ./khy gen dungeon --seed 42 --rooms 14 --scene play/levels/dungeon_42.scene.json
//   ./khy gen city --seed 7 --blocks 6 --out city_7.layout.json
//   ./khy gen wfc --seed 9 --stage map      stops after a stage
//   ./khy gen dungeon --seed 42 --check     makes it three times (one on another thread) and
//                                           fails unless all three are the same bytes
//   ./khy gen dungeon --tier hard --dep     the dungeon's dependency graph check in full (task 210)
//   ./khy gen dungeon --tier hard --dot g.dot   the graph as Graphviz text
//   ./khy gen dungeon --tier hard --seeds 200   seeds 1-200: one line each, a count at the end
//
// Exit code 0 when it worked, 1 when the generator failed or a check found a difference,
// 2 for a mistake on the command line (the message says which and what is allowed).
#include "CityGen.h"
#include "khy/Parse.h"

#include "khy/DepGraph.h"
#include "khy/DungeonRules.h"
#include "khy/DungeonTheme.h"
#include "khy/Gen.h"
#include "khy/SceneFile.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace khy;

int usage() {
    std::printf("khy gen: one command makes a world (docs/WORLD_GENERATORS.md)\n\n"
                "  ./khy gen list                      every generator\n"
                "  ./khy gen help NAME                 its parameters and stages\n"
                "  ./khy gen NAME [--PARAM VALUE]...   make one, print its map and counts\n\n"
                "  options:\n"
                "    --out FILE      write the layout as JSON (khy.layout)\n"
                "    --scene FILE    write a level the editor and games open (khy.scene)\n"
                "    --still FILE    write a top-down picture (PNG): rooms tinted by theme, corridor types coloured (task 173)\n"
                "    --json          print the layout JSON instead of the summary\n"
                "    --stage NAME    stop after this stage\n"
                "    --check         make it 3 times (one on another thread): fail unless identical\n"
                "    --repeat N      make it N times and print the median time\n"
                "    --no-map        leave the map out of the summary\n"
                "    --dep           print the dependency graph check in full (khy::dep, task 210)\n"
                "    --dot FILE      write the dependency graph as Graphviz text\n"
                "    --seeds N       make seeds SEED..SEED+N-1 (SEED from --seed, else 1): a line each\n"
                "  a true/false parameter can be given as --NAME (true) or --no-NAME (false)\n\n"
                "generators:\n");
    for (const gen::Generator* g : gen::registry().all()) std::printf("  %-10s %s\n", g->name.c_str(), g->title.c_str());
    return 0;
}

bool writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

void summary(const gen::Generator& g, const gen::Params& params, const gen::Result& r, bool map) {
    const gen::Layout& l = r.layout;
    std::printf("%s seed %llu (version %d): made in %.2f ms, layout %s\n", g.name.c_str(), static_cast<unsigned long long>(l.seed), g.version, r.ms,
                gen::fingerprintHex(l).c_str());
    std::printf("  stages:");
    for (size_t i = 0; i < l.timings.size(); ++i) std::printf("%s %s %.2f ms", i ? "," : "", l.timings[i].stage.c_str(), l.timings[i].ms);
    std::printf("\n");
    if (l.width > 0) std::printf("  grid: %d x %d cells of %.2f m\n", l.width, l.height, static_cast<double>(l.cell));
    std::printf("  graph: %zu nodes, %zu links\n", l.nodes.size(), l.links.size());
    std::map<std::string, int> kinds;
    for (const gen::Marker& m : l.markers) ++kinds[m.kind];
    std::string line;
    for (const auto& [k, n] : kinds) line += (line.empty() ? "" : ", ") + std::to_string(n) + " " + k;
    if (kinds.size() > 12) line = std::to_string(l.markers.size()) + " of " + std::to_string(kinds.size()) + " kinds";
    std::printf("  markers: %s\n", line.empty() ? "none" : line.c_str());
    std::printf("  placements: %zu, colliders: %zu\n", l.placements.size(), l.colliders.size());
    line.clear();
    char buf[96];
    for (const auto& [k, v] : l.stats) {
        std::snprintf(buf, sizeof buf, "%s%s %g", line.empty() ? "" : ", ", k.c_str(), v);
        line += buf;
    }
    std::printf("  stats: %s\n", line.c_str());
    for (const std::string& n : l.notes) std::printf("  note: %s\n", n.c_str());
    if (!l.rulesReport.empty()) {
        // The rule book (task 195): every rule it checked, and the traced way's length.
        std::printf("  %s", l.rulesReport.c_str());
        std::printf("  traced way: %zu cells from the entrance (%d,%d) to the end (%d,%d), '*' on the map\n", l.route.size(), l.startCell.x, l.startCell.y, l.endCell.x,
                    l.endCell.y);
    } else if (l.rules == "none") {
        std::printf("  rule book: none (nothing checked)\n");
    }
    std::printf("  again: %s\n", gen::toCommand(g, params).c_str());
    std::printf("  Lua:   %s\n", gen::toLua(g, params).c_str());
    if (map && !l.rows.empty()) {
        if (l.width > 200) {
            std::printf("  (map %d cells wide: --out writes it)\n", l.width);
        } else {
            std::printf("\n");
            std::vector<std::string> rows = l.rows;
            for (const glm::ivec2& c : l.route) {
                char& ch = rows[static_cast<size_t>(c.y)][static_cast<size_t>(c.x)];
                if (ch == '.' || ch == ',' || ch == '+') ch = '*';
            }
            for (const std::string& row : rows) std::printf("  %s\n", row.c_str());
            if (!l.legend.empty()) std::printf("\n  %s%s\n", l.legend.c_str(), l.route.empty() ? "" : "  * the traced way");
        }
    }
}

int runOne(const gen::Generator& g, int argc, char** argv) {
    std::map<std::string, std::string> given;
    std::string out, scene, stage, dot, still;
    bool json = false, check = false, map = true, depFull = false;
    int repeat = 1, seeds = 0;
    auto value = [&](int& i, const std::string& flag) -> std::string {
        if (i + 1 >= argc) {
            std::fprintf(stderr, "khy gen: %s needs a value\n", flag.c_str());
            std::exit(2);
        }
        return argv[++i];
    };
    for (int i = 0; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--", 0) != 0) {
            std::fprintf(stderr, "khy gen: '%s' is not an option (parameters go as --name value; ./khy gen help %s)\n", a.c_str(), g.name.c_str());
            return 2;
        }
        a = a.substr(2);
        std::string v;
        bool hasValue = false;
        if (const size_t eq = a.find('='); eq != std::string::npos) {
            v = a.substr(eq + 1);
            a = a.substr(0, eq);
            hasValue = true;
        }
        if (a == "out") out = hasValue ? v : value(i, "--out");
        else if (a == "scene") scene = hasValue ? v : value(i, "--scene");
        else if (a == "still") still = hasValue ? v : value(i, "--still");
        else if (a == "stage") stage = hasValue ? v : value(i, "--stage");
        else if (a == "repeat") repeat = std::max(1, khy::toInt((hasValue ? v : value(i, "--repeat")).c_str()));
        else if (a == "json") json = true;
        else if (a == "check") check = true;
        else if (a == "no-map") map = false;
        else if (a == "dep") depFull = true;
        else if (a == "dot") dot = hasValue ? v : value(i, "--dot");
        else if (a == "seeds") seeds = std::max(1, khy::toInt((hasValue ? v : value(i, "--seeds")).c_str()));
        else {
            const gen::Param* p = g.param(a);
            if (!p && a.rfind("no-", 0) == 0 && g.param(a.substr(3)) && g.param(a.substr(3))->type == gen::ParamType::Bool) {
                given[a.substr(3)] = "false";
                continue;
            }
            if (p && p->type == gen::ParamType::Bool && !hasValue && (i + 1 >= argc || std::string(argv[i + 1]).rfind("--", 0) == 0)) {
                given[a] = "true";
                continue;
            }
            given[a] = hasValue ? v : value(i, "--" + a);
        }
    }
    gen::Params params;
    std::string error;
    if (!gen::resolve(g, given, params, error)) {
        std::fprintf(stderr, "khy gen: %s\n", error.c_str());
        return 2;
    }
    gen::RunOptions options;
    options.stopAfter = stage;
    if (seeds > 0) {
        // Task 210: every seed of a range through every layer; a line each, then the count.
        const long first = given.count("seed") ? khy::toInt64(given["seed"].c_str()) : 1;
        int ok = 0, failed = 0;
        for (long s = first; s < first + seeds; ++s) {
            std::map<std::string, std::string> one = given;
            one["seed"] = std::to_string(s);
            gen::Params ps;
            if (!gen::resolve(g, one, ps, error)) {
                std::fprintf(stderr, "khy gen: %s\n", error.c_str());
                return 2;
            }
            const gen::Result rs = gen::run(g, ps, options);
            if (!rs.ok) {
                std::printf("seed %ld: FAILED (%s)\n", s, rs.error.c_str());
                ++failed;
                continue;
            }
            const gen::Layout& l = rs.layout;
            auto stat = [&](const char* k) { auto it = l.stats.find(k); return it == l.stats.end() ? 0.0 : it->second; };
            const khy::dep::Report dr = khy::dep::check(khy::gen::rules::depGraph(l));
            const auto own = khy::gen::rules::checkRules(l, khy::gen::rules::depGraph(l), dr);
            bool allOwn = true;
            for (const auto& f : own) allOwn = allOwn && f.ok;
            const bool pass = dr.ok && allOwn;
            (pass ? ok : failed)++;
            std::printf("seed %ld: %s  rooms %d, sections %d+%d bonus, keys %d, forks %d, floors %d, dead-end rewards %d (%d hidden), doors %d (%d rusty), enemies %d, dep %zu nodes, %d acts, ~%.0f min, tries %d, %s\n",
                        s, pass ? "ok  " : "FAIL", static_cast<int>(l.nodes.size()), static_cast<int>(stat("sections-required")), static_cast<int>(stat("sections-bonus")),
                        static_cast<int>(stat("keys")), static_cast<int>(stat("forks")), std::max(1, static_cast<int>(stat("floors"))), static_cast<int>(stat("rewards") + stat("hidden-walls")),
                        static_cast<int>(stat("hidden-walls")), static_cast<int>(stat("doors-swing") + stat("doors-rusty")), static_cast<int>(stat("doors-rusty")), static_cast<int>(stat("enemies")),
                        khy::gen::rules::depGraph(l).size(), static_cast<int>(dr.acts.size()), static_cast<double>(dr.criticalMinutes), static_cast<int>(stat("attempts")),
                        gen::fingerprintHex(l).c_str());
        }
        std::printf("%d of %d seeds passed every layer (dep check and the rule book), %d failed\n", ok, seeds, failed);
        return failed == 0 ? 0 : 1;
    }
    gen::Result r = gen::run(g, params, options);
    if (!r.ok) {
        std::fprintf(stderr, "khy gen: %s\n", r.error.c_str());
        return 1;
    }
    if (repeat > 1) {
        std::vector<double> ms{ r.ms };
        for (int k = 1; k < repeat; ++k) ms.push_back(gen::run(g, params, options).ms);
        std::sort(ms.begin(), ms.end());
        std::printf("%s: %d runs, median %.3f ms, fastest %.3f, slowest %.3f\n", g.name.c_str(), repeat, ms[ms.size() / 2], ms.front(), ms.back());
    }
    if (check) {
        const std::string first = gen::toJson(r.layout);
        const std::string again = gen::toJson(gen::run(g, params, options).layout);
        std::string other;
        std::thread t([&] { other = gen::toJson(gen::run(g, params, options).layout); });
        t.join();
        if (first != again || first != other) {
            std::fprintf(stderr, "khy gen: %s seed %llu is NOT deterministic: %s\n", g.name.c_str(), static_cast<unsigned long long>(params.seed()),
                         first != again ? "a second run differs" : "a run on another thread differs");
            return 1;
        }
        std::printf("check: 3 runs (one on another thread) gave the same %zu bytes, layout %s\n", first.size(), gen::fingerprintHex(r.layout).c_str());
    }
    if (json) {
        std::fputs(gen::toJson(r.layout, true).c_str(), stdout);
    } else if (!check || repeat == 1) {
        summary(g, params, r, map);
    }
    if (depFull || !dot.empty()) {
        const khy::dep::Graph dg = khy::gen::rules::depGraph(r.layout);
        const khy::dep::Report dr = khy::dep::check(dg);
        if (depFull) std::printf("\ndependency graph (khy::dep):\n%s", dr.text(dg).c_str());
        if (!dot.empty()) {
            if (!writeFile(dot, khy::dep::toDot(dg, &dr))) {
                std::fprintf(stderr, "khy gen: could not write %s\n", dot.c_str());
                return 1;
            }
            std::printf("wrote %s\n", dot.c_str());
        }
    }
    if (!still.empty()) {
        size_t themes = 1;
        if (given.count("dressing")) themes = static_cast<size_t>(std::count(given["dressing"].begin(), given["dressing"].end(), ',') + 1);
        if (!gen::theme::writeStill(gen::theme::renderStill(r.layout, 10, themes), still)) {
            std::fprintf(stderr, "khy gen: could not write %s\n", still.c_str());
            return 1;
        }
        std::printf("wrote %s\n", still.c_str());
    }
    if (!out.empty()) {
        if (!writeFile(out, gen::toJson(r.layout, true))) {
            std::fprintf(stderr, "khy gen: could not write %s\n", out.c_str());
            return 1;
        }
        std::printf("wrote %s\n", out.c_str());
    }
    if (!scene.empty()) {
        try {
            gen::toScene(r.layout).save(scene);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "khy gen: %s\n", e.what());
            return 1;
        }
        // The showcase (and the editor over it) lists the scenes in KHY_SCENES_DIR; KHY_SCENE starts in one.
        const std::filesystem::path path = std::filesystem::absolute(scene);
        std::string stem = path.filename().string();
        if (const size_t dotHere = stem.find(".scene"); dotHere != std::string::npos) stem = stem.substr(0, dotHere);
        std::printf("wrote %s\n  walk it: KHY_SCENES_DIR=%s KHY_SCENE=%s ./khy editor\n", scene.c_str(), path.parent_path().string().c_str(), stem.c_str());
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    khy_crowd::registerCityGenerator(gen::registry());
    if (argc < 2) return usage();
    const std::string cmd = argv[1];
    if (cmd == "-h" || cmd == "--help") return usage();
    if (cmd == "list") {
        for (const gen::Generator* g : gen::registry().all()) std::printf("%-10s %s: %s\n", g->name.c_str(), g->title.c_str(), g->tip.c_str());
        return 0;
    }
    if (cmd == "help") {
        if (argc < 3) return usage();
        const gen::Generator* g = gen::registry().find(argv[2]);
        if (!g) {
            std::fprintf(stderr, "khy gen: no generator '%s' (./khy gen list)\n", argv[2]);
            return 2;
        }
        std::fputs(gen::describe(*g).c_str(), stdout);
        return 0;
    }
    const gen::Generator* g = gen::registry().find(cmd);
    if (!g) {
        const std::string near = gen::registry().closest(cmd);
        std::fprintf(stderr, "khy gen: no generator '%s'%s (./khy gen list)\n", cmd.c_str(), near.empty() ? "" : (" - did you mean '" + near + "'?").c_str());
        return 2;
    }
    return runOne(*g, argc - 2, argv + 2);
}
