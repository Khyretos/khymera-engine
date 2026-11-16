// kke_dep: checks a game's dependency graph (task 211, kke/DepGraph.h, docs/DEPENDENCY_GRAPHS.md).
//
//   ./kke dep check FILE.json            prints the problems and the shape, writes FILE.dot
//   ./kke dep check FILE.json --players 4 --dot out.dot
//   ./kke dep check FILE.json --json     the report as JSON (for tools)
//   ./kke dep dot FILE.json              only the Graphviz text, on stdout
//
// FILE may be JSON or YAML. A relative FILE that isn't found is also looked for next to the
// program's folder (the play folder's samples/dungeon-good.json works from anywhere).
// Exit code 0 when it can be finished (warnings are fine), 1 when the check found an error,
// 2 for a mistake on the command line or a file that can't be read.
#include "kke/DepGraph.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

int usage(int code) {
    std::printf("kke dep: checks a game's dependency graph (docs/DEPENDENCY_GRAPHS.md)\n\n"
                "  ./kke dep check FILE [options]   can it be finished? problems, critical path, acts\n"
                "  ./kke dep dot FILE [options]     the Graphviz picture text on stdout\n\n"
                "  options:\n"
                "    --players N    how many people play (1-8; co-op steps need enough)\n"
                "    --dot FILE     where to write the picture (default: FILE with .dot)\n"
                "    --no-dot       don't write the picture\n"
                "    --json         print the report as JSON\n\n"
                "  samples: samples/dungeon-good.json (passes), samples/dungeon-broken.json (a soft lock)\n"
                "  picture: dot -Tsvg FILE.dot -o FILE.svg (Graphviz)\n");
    return code;
}

fs::path findFile(const std::string& arg, const char* argv0) {
    fs::path p(arg);
    std::error_code ec;
    if (fs::exists(p, ec) || p.is_absolute()) return p;
    // bin/tools/kke_dep -> bin/samples/...; also the folder of the program itself.
    const fs::path exe = fs::weakly_canonical(fs::path(argv0), ec);
    for (const fs::path& base : {exe.parent_path().parent_path(), exe.parent_path()}) {
        const fs::path c = base / p;
        if (fs::exists(c, ec)) return c;
    }
    return p;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage(0);
    const std::string cmd = argv[1];
    if (cmd == "help" || cmd == "-h" || cmd == "--help") return usage(0);
    if (cmd != "check" && cmd != "dot") {
        std::fprintf(stderr, "kke dep: unknown command '%s' (check or dot)\n", cmd.c_str());
        return usage(2);
    }
    std::string file, dotOut;
    bool json = false, noDot = false;
    int players = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--json") json = true;
        else if (a == "--no-dot") noDot = true;
        else if (a == "--dot" && i + 1 < argc) dotOut = argv[++i];
        else if (a == "--players" && i + 1 < argc) {
            char* end = nullptr;
            const long v = std::strtol(argv[++i], &end, 10);
            if (!end || *end || v < 1 || v > 8) {
                std::fprintf(stderr, "kke dep: --players takes a number from 1 to 8\n");
                return 2;
            }
            players = static_cast<int>(v);
        } else if (!a.empty() && a[0] == '-') {
            std::fprintf(stderr, "kke dep: unknown option '%s'\n", a.c_str());
            return usage(2);
        } else if (file.empty()) file = a;
        else {
            std::fprintf(stderr, "kke dep: one file at a time ('%s' and '%s')\n", file.c_str(), a.c_str());
            return 2;
        }
    }
    if (file.empty()) {
        std::fprintf(stderr, "kke dep: which file? (./kke dep %s samples/dungeon-good.json)\n", cmd.c_str());
        return 2;
    }
    const fs::path path = findFile(file, argv[0]);
    kke::dep::Graph graph;
    std::string error;
    if (!kke::dep::loadFile(path, graph, &error)) {
        std::fprintf(stderr, "kke dep: %s\n", error.c_str());
        return 2;
    }
    if (players > 0) graph.players = players;
    const kke::dep::Report report = kke::dep::check(graph);
    const std::string dot = kke::dep::toDot(graph, &report);
    if (cmd == "dot") {
        std::fwrite(dot.data(), 1, dot.size(), stdout);
        return report.ok ? 0 : 1;
    }
    if (json) std::printf("%s\n", report.toJson(graph).dump(2).c_str());
    else std::fputs(report.text(graph).c_str(), stdout);
    if (!noDot) {
        fs::path out = dotOut.empty() ? fs::path(path).replace_extension(".dot") : fs::path(dotOut);
        std::ofstream f(out, std::ios::binary);
        if (!f || !(f << dot)) {
            // A read-only samples folder: write into the current folder instead.
            out = out.filename();
            std::ofstream here(out, std::ios::binary);
            if (!here || !(here << dot)) {
                std::fprintf(stderr, "kke dep: can't write the picture %s\n", out.string().c_str());
                return 2;
            }
        }
        if (!json) std::printf("Picture: %s (dot -Tsvg %s -o %s)\n", out.string().c_str(), out.string().c_str(),
                               fs::path(out).replace_extension(".svg").string().c_str());
    }
    return report.ok ? 0 : 1;
}
