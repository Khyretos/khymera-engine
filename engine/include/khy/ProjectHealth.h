#pragma once

// ProjectHealth: the Project Analyzer (task 233, docs/PROJECT_REGISTRY.md).
//
// Looks over a project folder and says whether it is in good shape, in plain words:
// asset ids (copies, orphans, files with no id), data files that do not parse, levels
// with leaks, scripts that name files that are not there or reach outside the project
// (a project is its own world, docs/ISOLATION.md), assets nothing uses. The same report
// comes from the editor (Project > Analyze Project, problems in the Problems panel),
// from `./khy analyze <project>` and from the MCP tool of the same name.
//
// It only reads, unless `fix` is set: then it gives assets their ids and the project its id.
// The report is written to `.khy/health.json` and `.khy/health.md`.

#include "khy/Diagnostic.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy::project {

// What the analyzer may do and how much it lists.
struct HealthOptions {
    bool fix = false;          // make missing ids and the project's .khy/project.json
    bool writeReport = true;   // write .khy/health.json and health.md
    bool unreferenced = true;  // list assets nothing seems to use (informational)
    size_t maxPerCode = 25;    // how many findings of one code the report lists (the count is always exact)
};

// What the analyzer found: the findings (as Problems-panel rows), exact counts and the asset totals.
struct HealthReport {
    std::string project;       // the folder's name
    std::string projectId;     // "" until the project has one
    std::string time;          // ISO 8601
    // What was found. source "project-health", file = path inside the project, codes below.
    std::vector<Diagnostic> findings;
    std::map<std::string, int> countByCode;           // exact, even when the list is cut
    std::map<std::string, int> assetsByKind;          // "model": 12 ...
    int assets = 0;
    uintmax_t assetBytes = 0;
    bool isProject = false;    // has a game.json

    int errorCount = 0, warningCount = 0;             // exact totals
    // How many errors were found (exact, even when the list is cut).
    int errors() const { return errorCount; }
    // How many warnings were found (exact).
    int warnings() const { return warningCount; }
    // True when there are no errors and no warnings.
    bool healthy() const { return errors() == 0 && warnings() == 0; }
    std::string toJson() const;
    // A short report a person can read: verdict first, then each kind of finding with what to do.
    std::string toMarkdown() const;
};

// H-codes:
//   H001 no game.json (not a project)                 H002 game.json does not parse
//   H010 asset id shared by copies (reissued)         H011 assets without an id yet          H012 .meta of a file that is gone
//   H013 asset id file damaged (replaced)             H014 a .meta that cannot be written
//   H020 data file does not parse                     H021 level problem (leak, no start...)
//   H030 a script or data file names a file that is not there   H031 it reaches outside the project (R7)
//   H032 a link in the project leads outside it (R7)            H033 game.json names a place outside the project (R7)
//   H040 asset nothing seems to use
//   H050 project has no id yet
HealthReport analyze(const std::filesystem::path& projectDir, const HealthOptions& options = {});

// What each code means and what to do, for the manual and the report.
const char* codeTip(const std::string& code);

} // namespace khy::project
