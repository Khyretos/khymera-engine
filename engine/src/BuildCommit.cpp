// The build's commit and the play-games stamp: see khy/BuildCommit.h.

#include "khy/BuildCommit.h"

#include "khy/DevTools.h"
#include "khy/RuntimeFolder.h"

#include "BuildCommitValue.h" // written at build time (engine/cmake/BuildCommit.cmake)

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <system_error>

namespace khy {

const char* buildCommit() { return KHY_BUILD_COMMIT_VALUE; }

std::string BuildStamp::line() const {
    std::string s = "build " + commit;
    if (mismatch) s += " (stamp says " + stamp + ": not the build that was copied)";
    return s;
}

namespace {

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) ++a;
    return s.substr(a);
}

} // namespace

BuildStamp readBuildStamp(const std::filesystem::path& start, const std::string& commit) {
    BuildStamp b;
    b.commit = commit;
    std::error_code ec;
    std::filesystem::path dir = start.lexically_normal();
    if (dir.has_parent_path() && dir.filename().empty()) dir = dir.parent_path(); // "game/runtime/" -> "game/runtime"
    for (int up = 0; up < 3 && !dir.empty(); ++up) {
        const std::filesystem::path f = dir / "build-stamp.txt";
        if (std::filesystem::is_regular_file(f, ec)) {
            std::ifstream in(f);
            std::string first;
            std::getline(in, first); // "<hash> <date>" (build-setup/docker/build.sh), or "commit <hash>"
            first = trim(first);
            if (first.rfind("commit ", 0) == 0) first = trim(first.substr(7));
            first = first.substr(0, first.find_first_of(" \t"));
            b.stamp = first;
            b.file = f.string();
            // A short hash names the same commit as a longer one that starts with it (7 characters at least).
            const std::string mine = b.commit.substr(0, b.commit.find('+'));
            const size_t n = std::min(mine.size(), b.stamp.size());
            b.mismatch = !b.stamp.empty() && (n < 7 || mine.compare(0, n, b.stamp, 0, n) != 0);
            break;
        }
        const std::filesystem::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return b;
}

const BuildStamp& buildStamp() {
    static const BuildStamp stamp = readBuildStamp(runtimeBasePath(), buildCommit());
    return stamp;
}

namespace {
std::string& stampNote() {
    static std::string note;
    return note;
}
} // namespace

void setBuildStampNote(const std::string& note) { stampNote() = note; }
const std::string& buildStampNote() { return stampNote(); }

bool buildStampOnScreen() {
    static const bool on = [] {
        if (const char* v = dev::env("KHY_BUILD_STAMP"); v && *v) return v[0] != '0';
        return dev::proofRun() || buildStamp().mismatch;
    }();
    return on;
}

namespace {
std::atomic<float> g_bottomCovered{ 0.0f };
std::atomic<int> g_shownInUiAt{ -1000 };
std::mutex g_avoidLock;
std::vector<BuildStampBox> g_avoid; // setBuildStampAvoid (G798)
} // namespace

void setBuildStampAvoid(std::vector<BuildStampBox> boxes) {
    std::lock_guard<std::mutex> lock(g_avoidLock);
    g_avoid = std::move(boxes);
}

std::vector<BuildStampBox> buildStampAvoid() {
    std::lock_guard<std::mutex> lock(g_avoidLock);
    return g_avoid;
}

void setBuildStampBottomCovered(float share) { g_bottomCovered.store(std::clamp(share, 0.0f, 1.0f)); }

float buildStampBottomCovered() { return g_bottomCovered.load(); }

void noteBuildStampShownInUi(int frame) { g_shownInUiAt.store(frame); }

bool buildStampShownInUi(int frame) {
    const int at = g_shownInUiAt.load();
    return frame >= at && frame - at <= 1;
}

} // namespace khy
