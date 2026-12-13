#pragma once

// Which build this is (G650, Kees 13 Dec: old binaries were filmed and played as if new). The commit is written at
// every build (engine/cmake/BuildCommit.cmake), not at configure time, so it is the code really built; "+changes"
// when the tree had uncommitted edits.
//
// The stamp: build-setup/docker/build.sh writes bin/build-stamp.txt ("<commit> <date>") after each build, and
// ops/scripts/refresh-playable.sh copies it next to the game in play-games. A game that finds one logs both, and when
// the two differ it says so on screen in red: the binary there is not the build the stamp names.
//
// On screen: "build <commit>" at the bottom right of the game shell's menus, and over every frame of a filmed or test
// run (dev::proofRun: KHY_SHOTS, KHY_QUIT_AT_FRAME, KHY_SCENARIO, an input tape, ...; KHY_BUILD_STAMP=1 always, =0 never).

#include <filesystem>
#include <string>

namespace khy {

// The commit this engine was built from, e.g. "3800c0f5b1" or "3800c0f5b1+changes"; "unknown" outside a git tree.
const char* buildCommit();

// What the build says about itself next to the stamp a copy carries: the commit, the stamp and whether they agree.
struct BuildStamp {
    std::string commit;   // buildCommit()
    std::string stamp;    // build-stamp.txt's commit, empty when there is none
    std::string file;     // where it was read
    bool mismatch = false; // a stamp that names another commit
    // "build 3800c0f5b1", or "build 3800c0f5b1 (stamp says 1e9120d5f0: not the build that was copied)".
    std::string line() const;
};

// Read once: the program's runtime folder and up to two folders over it are looked in for build-stamp.txt.
const BuildStamp& buildStamp();
// The same from `start` for `commit` (what buildStamp does with runtimeBasePath and buildCommit; for tests).
BuildStamp readBuildStamp(const std::filesystem::path& start, const std::string& commit);
// Whether this run draws the build on every frame (see the top of this file).
bool buildStampOnScreen();

// G683: the share of the window's height (0..1) along its bottom that other UI covers now (the on-screen keyboard while
// it is open): the line is drawn just over it, never over a key. VirtualInputModule sets it; 0 = the bottom is free.
void setBuildStampBottomCovered(float share);
float buildStampBottomCovered();

} // namespace khy
