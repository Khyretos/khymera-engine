# khy/BenchmarkReport.h

One benchmark run, written to disk as both .json (for tools and for an AI to analyze precisely) and .txt (for a person to read), so results from different machines and builds can be compared directly instead of scraped from log lines. Pure data + formatting; unit-tested.

- `struct BenchmarkReport`: Conventions: every value a person might compare carries its unit in the key name ("step_avg_ms", "peak_rss_mb"); sample rows are one per reporting window (usually one second).
- `std::string toJson() const`: The report as JSON.
- `std::string toText() const`: The report as text.
- `std::string writeFiles(const std::string& dir, const std::string& stamp, const std::string& host) const`: Writes <dir>/<name>_<stamp>_<host>.json and .txt (creating <dir>). Returns the path without extension, or "" on failure.
- `double percentile(std::vector<double> values, double p)`: p in [0,100]; nearest-rank percentile of `values` (0 if empty).
- `std::vector<BenchmarkReport::KeyValue> collectSystemInfo(void* gpu = nullptr)`: Machine description for reports: OS, CPU model and cores, RAM, and — when given a Vulkan physical device — GPU name, type, driver and API version. Also build type and compiler. Never throws; unknown fields say "unknown".
- `double peakResidentMemoryMb()`: Peak resident memory of this process so far, in MB (0 if unknown).
- `std::string timestampForFileName()`: "20260925_231108" in local time, for file names.
- `std::string hostNameForFileName()`: this machine's name, for file names
