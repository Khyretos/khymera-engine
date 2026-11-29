// khy_check: the problems in files, with nothing to install (khy/CodeCheck.h checkFile).
//
//   khy_check scripts/main.lua             one file
//   khy_check games/my_game                every file in a folder that has a checker (.lua .json .jsonc .yaml .yml .rml
//                                          .rcss .xml .jsonl game.json .db .sqlite), skipping hidden folders
//   khy_check a.json b.yaml --strict       warnings count as errors
//   khy_check scripts --json               {"ok":..,"files":N,"diagnostics":[...]} for tools
//
// Prints "file:line:col: severity: message [code]" per problem, then a count. A database or a file that cannot be
// read has no line: "file: severity: ...". Exit code 0: no errors; 1: errors; 2: bad command line.
// C++ is not checked here: clangd does it in the editor (docs/CODE_CHECK.md).

#include "khy/CodeCheck.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool checked(const fs::path& p) {
    std::string e = p.extension().string();
    for (char& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    static const char* const kinds[] = { ".lua", ".json", ".jsonc", ".jsonl", ".yaml", ".yml", ".rml", ".rcss", ".xml", ".tmj", ".tsj", ".db", ".sqlite", ".sqlite3" };
    return std::any_of(std::begin(kinds), std::end(kinds), [&](const char* k) { return e == k; });
}

} // namespace

int main(int argc, char** argv) {
    bool json = false, strict = false;
    std::vector<fs::path> targets;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--json") json = true;
        else if (a == "--strict") strict = true;
        else if (a == "--help" || a == "-h" || a.rfind("--", 0) == 0) {
            std::fprintf(stderr, "usage: khy_check FILE_OR_FOLDER... [--strict] [--json]\n");
            return a == "--help" || a == "-h" ? 0 : 2;
        } else targets.emplace_back(a);
    }
    if (targets.empty()) {
        std::fprintf(stderr, "usage: khy_check FILE_OR_FOLDER... [--strict] [--json]\n");
        return 2;
    }
    std::vector<fs::path> files;
    for (const fs::path& t : targets) {
        std::error_code ec;
        if (fs::is_directory(t, ec)) {
            for (fs::recursive_directory_iterator it(t, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
                if (it->path().filename().string().rfind('.', 0) == 0) { // .git, .khy: not the project's own files
                    if (it->is_directory(ec)) it.disable_recursion_pending();
                    continue;
                }
                if (it->is_regular_file(ec) && checked(it->path())) files.push_back(it->path());
            }
        } else {
            files.push_back(t); // a file named on the command line is checked whatever it is called
        }
    }
    std::sort(files.begin(), files.end());
    int errors = 0, warnings = 0;
    nlohmann::json list = nlohmann::json::array();
    for (const fs::path& f : files) {
        for (const khy::Diagnostic& d : khy::code::checkFile(f)) {
            const bool isError = d.severity == khy::Severity::Error || (strict && d.severity == khy::Severity::Warning);
            errors += isError;
            warnings += d.severity == khy::Severity::Warning && !isError;
            const std::string where = d.range.line > 0 ? f.generic_string() + ":" + std::to_string(d.range.line) + ":" + std::to_string(d.range.col) : f.generic_string();
            if (json) list.push_back({ { "file", f.generic_string() }, { "line", d.range.line }, { "col", d.range.col }, { "severity", std::string(khy::severityName(d.severity)) },
                                       { "code", d.code }, { "message", d.message } });
            else std::printf("%s: %s: %s [%s]\n", where.c_str(), std::string(khy::severityName(d.severity)).c_str(), d.message.c_str(), d.code.c_str());
        }
    }
    if (json) std::printf("%s\n", nlohmann::json{ { "ok", errors == 0 }, { "files", files.size() }, { "errors", errors }, { "warnings", warnings }, { "diagnostics", list } }.dump().c_str());
    else std::printf("%zu file(s) checked: %d error(s), %d warning(s)\n", files.size(), errors, warnings);
    return errors ? 1 : 0;
}
