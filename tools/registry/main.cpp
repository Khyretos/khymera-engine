// khy_registry: a project's hidden .khy/ folder on the command line (task 233/234, docs/PROJECT_REGISTRY.md).
//
//   khy_registry analyze <project> [--fix] [--no-unused] [--json]   the Project Analyzer
//   khy_registry ids <project> [kind]                                every asset and its id
//   khy_registry find <project> <id>                                 which asset has this id
//   khy_registry history <project> [--last N]                        what happened, newest last
//   khy_registry versions <project> <file>                           kept versions of one file
//   khy_registry restore-file <project> <file> <time>                put a file back (time from `versions`)
//   khy_registry lost <project> <file>                               things (a placed model, a light) the file had and has no more
//   khy_registry restore-part <project> <file> <pointer>             bring one of them back, e.g. /added/Crate_3
//   khy_registry point <project> [label]                             keep every text file now
//   khy_registry points <project>                                    the kept points
//   khy_registry diff <project> <point>                              what restoring a point would change
//   khy_registry restore <project> <point>                           put the changed and missing files back
//
// Prints plain text, or one JSON object with --json (for ./khy and the MCP server). Exit code 0 is fine
// (for analyze: no errors, no warnings), 1 is a finding or a failure, 2 is a bad command line.

#include "khy/AssetIds.h"
#include "khy/ProjectHealth.h"
#include "khy/ProjectHistory.h"
#include "khy/ProjectRegistry.h"

#include <nlohmann/json.hpp>

#include <system_error>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;
using namespace khy;

namespace {

int usage() {
    std::fputs("usage: khy_registry <analyze|ids|find|history|versions|keep|restore-file|lost|restore-part|point|points|diff|restore> <project> [...] [--json]\n", stderr);
    return 2;
}

int fail(bool asJson, const std::string& why) {
    if (asJson) std::cout << json{ { "ok", false }, { "error", why } }.dump(2) << "\n";
    else std::fprintf(stderr, "khy_registry: %s\n", why.c_str());
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    bool asJson = false, fix = false, unused = true;
    size_t last = 40;
    std::vector<std::string> pos;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--json") asJson = true;
        else if (args[i] == "--fix") fix = true;
        else if (args[i] == "--no-unused") unused = false;
        else if (args[i] == "--last" && i + 1 < args.size()) last = size_t(std::strtoul(args[++i].c_str(), nullptr, 10));
        else pos.push_back(args[i]);
    }
    if (pos.size() < 2) return usage();
    const std::string cmd = pos[0];
    const fs::path dir = pos[1];
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return fail(asJson, pos[1] + " is not a folder");

    if (cmd == "analyze") {
        project::HealthOptions opt;
        opt.fix = fix;
        opt.unreferenced = unused;
        const project::HealthReport r = project::analyze(dir, opt);
        if (asJson) std::cout << r.toJson();
        else std::cout << r.toMarkdown();
        return r.healthy() ? 0 : 1;
    }
    if (cmd == "ids") {
        AssetRegistry reg;
        reg.scan(dir, fix);
        const std::string kind = pos.size() > 2 ? pos[2] : "";
        json list = json::array();
        for (const AssetRecord& a : reg.records()) {
            if (!kind.empty() && a.kind != kind) continue;
            list.push_back({ { "id", a.id.str() }, { "kind", a.kind }, { "path", a.path } });
            if (!asJson) std::printf("%s  %-6s  %s\n", a.id.str().c_str(), a.kind.c_str(), a.path.c_str());
        }
        if (asJson) std::cout << json{ { "ok", true }, { "assets", list } }.dump(2) << "\n";
        return 0;
    }
    if (cmd == "find") {
        if (pos.size() < 3) return usage();
        AssetRegistry reg;
        reg.scan(dir, false);
        const AssetRecord* a = reg.find(pos[2]);
        if (!a) return fail(asJson, "no asset with id " + pos[2] + " in " + pos[1]);
        if (asJson) std::cout << json{ { "ok", true }, { "id", a->id.str() }, { "kind", a->kind }, { "path", a->path } }.dump(2) << "\n";
        else std::printf("%s  %s\n", a->kind.c_str(), a->path.c_str());
        return 0;
    }
    if (cmd == "history") {
        const auto events = project::readHistory(dir, last);
        if (asJson) std::cout << json{ { "ok", true }, { "events", events } }.dump(2) << "\n";
        else
            for (const json& e : events) std::printf("%s\n", e.dump().c_str());
        return 0;
    }
    if (cmd == "versions") {
        if (pos.size() < 3) return usage();
        const auto vs = project::snapshots::versions(dir, pos[2]);
        json list = json::array();
        for (const auto& v : vs) {
            list.push_back({ { "time", v.time }, { "hash", v.hash }, { "size", v.size }, { "why", v.why } });
            if (!asJson) std::printf("%s  %8llu bytes  %s\n", v.time.c_str(), static_cast<unsigned long long>(v.size), v.why.c_str());
        }
        if (asJson) std::cout << json{ { "ok", true }, { "path", pos[2] }, { "versions", list } }.dump(2) << "\n";
        return 0;
    }
    if (cmd == "keep") {
        if (pos.size() < 3) return usage();
        const bool kept = project::snapshots::keep(dir, pos[2], pos.size() > 3 ? pos[3] : "kept by hand");
        if (asJson) std::cout << json{ { "ok", true }, { "path", pos[2] }, { "kept", kept } }.dump(2) << "\n";
        else std::printf("%s\n", kept ? "kept a version" : "nothing new to keep (same as the last kept version, or not a text file)");
        return 0;
    }
    if (cmd == "restore-file") {
        if (pos.size() < 4) return usage();
        for (const auto& v : project::snapshots::versions(dir, pos[2])) {
            if (v.time != pos[3]) continue;
            std::string why;
            if (!project::snapshots::restore(dir, v, &why)) return fail(asJson, why);
            if (asJson) std::cout << json{ { "ok", true }, { "restored", pos[2] }, { "from", v.time } }.dump(2) << "\n";
            else std::printf("restored %s as of %s (the version it had before is kept too)\n", pos[2].c_str(), v.time.c_str());
            return 0;
        }
        return fail(asJson, "no kept version of " + pos[2] + " at " + pos[3] + " (khy_registry versions lists them)");
    }
    if (cmd == "lost") {
        if (pos.size() < 3) return usage();
        json list = json::array();
        for (const auto& l : project::snapshots::lostParts(dir, pos[2])) {
            list.push_back({ { "pointer", l.pointer }, { "lastSeen", l.time } });
            if (!asJson) std::printf("%s  last seen %s\n", l.pointer.c_str(), l.time.c_str());
        }
        if (asJson) std::cout << json{ { "ok", true }, { "path", pos[2] }, { "lost", list } }.dump(2) << "\n";
        return 0;
    }
    if (cmd == "restore-part") {
        if (pos.size() < 4) return usage();
        std::string why;
        if (!project::snapshots::restorePart(dir, pos[2], pos[3], &why)) return fail(asJson, why);
        if (asJson) std::cout << json{ { "ok", true }, { "restored", pos[3] }, { "in", pos[2] } }.dump(2) << "\n";
        else std::printf("put %s back into %s (the file as it was is kept too)\n", pos[3].c_str(), pos[2].c_str());
        return 0;
    }
    if (cmd == "point") {
        const std::string id = project::snapshots::takePoint(dir, pos.size() > 2 ? pos[2] : "");
        if (id.empty()) return fail(asJson, "could not keep a point (is the folder writable?)");
        if (asJson) std::cout << json{ { "ok", true }, { "id", id } }.dump(2) << "\n";
        else std::printf("point %s kept\n", id.c_str());
        return 0;
    }
    if (cmd == "points") {
        json list = json::array();
        for (const auto& p : project::snapshots::points(dir)) {
            list.push_back({ { "id", p.id }, { "time", p.time }, { "label", p.label }, { "files", p.files } });
            if (!asJson) std::printf("%s  %5zu files  %s\n", p.id.c_str(), p.files, p.label.c_str());
        }
        if (asJson) std::cout << json{ { "ok", true }, { "points", list } }.dump(2) << "\n";
        return 0;
    }
    if (cmd == "diff" || cmd == "restore") {
        if (pos.size() < 3) return usage();
        std::string why;
        if (cmd == "diff") {
            project::snapshots::PointDiff d;
            if (!project::snapshots::diffPoint(dir, pos[2], d, &why)) return fail(asJson, why);
            if (asJson) std::cout << json{ { "ok", true }, { "changed", d.changed }, { "missing", d.missing }, { "added", d.added } }.dump(2) << "\n";
            else {
                for (const auto& f : d.changed) std::printf("changed  %s\n", f.c_str());
                for (const auto& f : d.missing) std::printf("missing  %s\n", f.c_str());
                for (const auto& f : d.added) std::printf("new      %s (restore leaves it)\n", f.c_str());
            }
            return 0;
        }
        const int n = project::snapshots::restorePoint(dir, pos[2], &why);
        if (n < 0) return fail(asJson, why);
        if (asJson) std::cout << json{ { "ok", why.empty() }, { "restored", n }, { "problem", why } }.dump(2) << "\n";
        else std::printf("put back %d file(s)%s%s\n", n, why.empty() ? "" : "; problem: ", why.c_str());
        return why.empty() ? 0 : 1;
    }
    return usage();
}
