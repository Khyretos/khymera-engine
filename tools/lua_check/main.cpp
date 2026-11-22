// kke_lua_check: checks game scripts without running them (docs/LUA_CHECK.md).
//
//   kke_lua_check games/my_game/scripts          every .lua under a folder
//   kke_lua_check a.lua b.lua --strict           warnings count as errors (CI)
//   kke_lua_check scripts --json                 {"diagnostics": [...]} for tools
//   kke_lua_check scripts --hints --style        also unused names, long lines
//   kke_lua_check scripts --game games/cookbook  also knows the tables that game's C++ adds
//   kke_lua_check scripts --globals view,player  or name them
//   kke_lua_check scripts --ignore L212,K107     leave codes (or groups: L2) out
//   kke_lua_check --tokens a.lua                 the highlighting the editor gets
//   kke_lua_check --codes                        every code with its tip
//
// Prints "file:line:col: severity: message [code]" per problem, then a
// count. Exit code 0: no errors; 1: errors; 2: bad command line.

#include "kke/LuaCheck.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream in(s);
    std::string item;
    while (std::getline(in, item, ','))
        if (!item.empty()) out.push_back(item);
    return out;
}

// Tables a game's own C++ binds (vm.registerFunction("view", "mode", ...)).
std::vector<std::string> gameTables(const fs::path& game) {
    std::set<std::string> names;
    const std::regex re(R"re(registerFunction\(\s*"([A-Za-z_][A-Za-z0-9_]*)")re");
    std::error_code ec;
    for (fs::recursive_directory_iterator it(game, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const auto ext = it->path().extension();
        if (ext != ".cpp" && ext != ".h") continue;
        std::ifstream in(it->path(), std::ios::binary);
        std::ostringstream s;
        s << in.rdbuf();
        const std::string text = s.str();
        for (std::sregex_iterator m(text.begin(), text.end(), re), e; m != e; ++m) names.insert((*m)[1]);
    }
    return {names.begin(), names.end()};
}

// The project folder a script belongs to: the nearest folder above it that holds game.json (games/x, demos/x), or empty.
fs::path projectOf(const fs::path& file) {
    std::error_code ec;
    fs::path dir = fs::absolute(file, ec).parent_path();
    while (!dir.empty() && dir != dir.root_path()) {
        if (fs::exists(dir / "game.json", ec)) return dir;
        dir = dir.parent_path();
    }
    return {};
}

// What a project's scripts may use besides the engine: the tables its own C++ binds, plus the starter game's
// (games/template: player ...) when the project runs on it. A Lua-only project (no CMakeLists.txt) runs on the
// starter game; a project with C++ that builds the starter's sources names games/template/ in its CMakeLists.txt.
std::vector<std::string> projectGlobals(const fs::path& project) {
    std::vector<std::string> out = gameTables(project);
    std::error_code ec;
    fs::path root = project.parent_path();
    while (!root.empty() && root != root.root_path() && !fs::is_directory(root / "games" / "template", ec)) root = root.parent_path();
    const fs::path starter = root / "games" / "template";
    if (root.empty() || !fs::is_directory(starter, ec) || fs::equivalent(project, starter, ec)) return out;
    bool onStarter = !fs::exists(project / "CMakeLists.txt", ec);
    if (!onStarter) {
        std::ifstream in(project / "CMakeLists.txt", std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        onStarter = text.str().find("games/template/") != std::string::npos;
    }
    if (onStarter) {
        const std::vector<std::string> more = gameTables(starter);
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

int usage() {
    std::fprintf(stderr,
                 "usage: kke_lua_check [--strict] [--json] [--hints] [--style] [--game DIR] [--globals a,b]\n"
                 "                     [--ignore CODES] [--api FILE.json] [--tokens] [--codes] FILE_OR_DIR...\n");
    return 2;
}

int run(int argc, char** argv) {
    kke::LuaCheckOptions opts;
    opts.hints = false;
    bool json = false, tokens = false, codes = false;
    fs::path api;
    std::vector<fs::path> inputs;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) return {};
            return argv[++i];
        };
        if (a == "--strict") opts.strict = true;
        else if (a == "--json") json = true;
        else if (a == "--hints") opts.hints = true;
        else if (a == "--style") opts.style = true;
        else if (a == "--tokens") tokens = true;
        else if (a == "--codes") codes = true;
        else if (a == "--api") api = value();
        else if (a == "--globals") for (auto& g : splitComma(value())) opts.globals.push_back(g);
        else if (a == "--ignore") for (auto& c : splitComma(value())) opts.ignore.push_back(c);
        else if (a == "--game") for (auto& g : gameTables(value())) opts.globals.push_back(g);
        else if (a == "-h" || a == "--help") {
            usage();
            return 0;
        }
        else if (!a.empty() && a[0] == '-') return usage();
        else inputs.emplace_back(a);
    }
    kke::LuaChecker checker(api);
    if (!checker.loadError().empty()) std::fprintf(stderr, "note: %s\n", checker.loadError().c_str());
    if (codes) {
        for (const auto& c : checker.codes())
            std::printf("%s  %-7s  %s\n", c.code.c_str(), std::string(kke::severityName(c.severity)).c_str(), c.tip.c_str());
        std::printf("docs/LUA_CHECK.md explains each one with an example.\n");
        return 0;
    }
    if (inputs.empty()) return usage();

    std::vector<fs::path> files;
    for (const fs::path& p : inputs) {
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            for (fs::recursive_directory_iterator it(p, ec), end; it != end; it.increment(ec)) {
                if (ec) break;
                if (it->is_regular_file() && it->path().extension() == ".lua") files.push_back(it->path());
            }
        } else {
            files.push_back(p);
        }
    }
    std::sort(files.begin(), files.end());

    if (tokens) {
        for (const fs::path& f : files) {
            std::ifstream in(f, std::ios::binary);
            std::ostringstream s;
            s << in.rdbuf();
            for (const kke::LuaToken& t : checker.tokens(s.str()))
                std::printf("%s:%d:%d +%d %s%s%s\n", f.generic_string().c_str(), t.line, t.col, t.len,
                            std::string(kke::tokenKindName(t.kind)).c_str(), t.id.empty() ? "" : " ", t.id.c_str());
        }
        return 0;
    }

    // A script also knows the tables its own project's C++ binds (online, coop, city ...): found by the project's
    // game.json, so `kke_lua_check games demos` needs no --game for each.
    std::map<fs::path, std::vector<std::string>> projectTables;
    std::vector<kke::Diagnostic> all;
    for (const fs::path& f : files) {
        kke::LuaCheckOptions here = opts;
        if (const fs::path project = projectOf(f); !project.empty()) {
            auto found = projectTables.find(project);
            if (found == projectTables.end()) found = projectTables.emplace(project, projectGlobals(project)).first;
            here.globals.insert(here.globals.end(), found->second.begin(), found->second.end());
        }
        auto d = checker.checkFile(f, here);
        all.insert(all.end(), d.begin(), d.end());
    }
    const kke::DiagnosticCounts c = kke::countDiagnostics(all);
    if (json) {
        std::cout << kke::toJson(all) << "\n";
    } else {
        for (const kke::Diagnostic& d : all) std::cout << kke::toText(d) << "\n";
        std::cout << files.size() << (files.size() == 1 ? " file" : " files") << ": " << c.errors << " errors, "
                  << c.warnings << " warnings, " << c.infos << " notes" << (opts.hints ? ", " + std::to_string(c.hints) + " hints" : "")
                  << "\n";
    }
    return c.errors > 0 ? 1 : 0;
}

} // namespace

// A filesystem error or running out of memory throws; say so and
// fail instead of letting the exception end the program without a word.
int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kke_lua_check: %s\n", e.what());
    } catch (...) {
        std::fprintf(stderr, "kke_lua_check: unknown error\n");
    }
    return 2;
}
