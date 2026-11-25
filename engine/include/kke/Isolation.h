#pragma once

// Isolation: the runtime guard behind "a game reads only its own folder" (R7, docs/ISOLATION.md).
//
// Every art, sound and animation file goes through cooked::readAssetFile; that function asks this guard first.
// A file is allowed when it lies inside the project's own folder or the engine's runtime folder (the shared
// basics the build copied in: that is the only exception). Anything else is an offender.
//
//   Off     the default in the development tree: nothing is checked.
//   Audit   KKE_ISOLATE_AUDIT=<report file> : the read still happens, each offender is logged once and written
//           to the report (one path per line). tools/project/isolation_audit.py runs every game this way.
//   Strict  an isolated program (an exported game, or KKE_ISOLATE=1): the read is refused, so the game
//           fails loudly instead of loading a file only this PC has.

#include <filesystem>
#include <string>
#include <vector>

namespace kke::isolation {

// How strictly reads are checked (see above).
enum class Mode { Off, Audit, Strict };

// True when `path` lies inside one of `allowed` (compared lexically after making both absolute: no symlink games).
bool inside(const std::filesystem::path& path, const std::vector<std::filesystem::path>& allowed);

// Sets mode, allowed folders and report file by hand (tests). reset() goes back to what the environment says.
void configure(Mode mode, std::vector<std::filesystem::path> allowed, const std::string& reportFile = {});
void reset();

// The mode in force now.
Mode mode();

// Asked by cooked::readAssetFile before it opens a file. False (and `why`) only in Strict mode for an offender.
bool check(const std::string& path, std::string* why = nullptr);

// Every offender seen so far (each path once), in the order they were read.
std::vector<std::string> offenders();

} // namespace kke::isolation
