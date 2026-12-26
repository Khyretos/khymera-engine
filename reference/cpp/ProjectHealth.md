# khy/ProjectHealth.h

ProjectHealth: the Project Analyzer (task 233, docs/PROJECT_REGISTRY.md).

- `struct HealthOptions`: What the analyzer may do and how much it lists.
- `struct HealthReport`: What the analyzer found: the findings (as Problems-panel rows), exact counts and the asset totals.
- `int errors() const`: How many errors were found (exact, even when the list is cut).
- `int warnings() const`: How many warnings were found (exact).
- `bool healthy() const`: True when there are no errors and no warnings.
- `std::string toJson() const`: 
- `std::string toMarkdown() const`: A short report a person can read: verdict first, then each kind of finding with what to do.
- `HealthReport analyze(const std::filesystem::path& projectDir, const HealthOptions& options = {})`: H-codes: H001 no game.json (not a project)                 H002 game.json does not parse H010 asset id shared by copies (reissued)         H011 assets without an id yet          H012 .meta of a file that is gone H013 asset id file damaged (replaced)             H014 a .meta that cannot be written H020 data file does not parse                     H021 level problem (leak, no start...) H030 a script or data file names a file that is not there   H031 it reaches outside the project (R7) H032 a link in the project leads outside it (R7)            H033 game.json names a place outside the project (R7) H040 asset nothing seems to use H050 project has no id yet
- `const char* codeTip(const std::string& code)`: What each code means and what to do, for the manual and the report.
