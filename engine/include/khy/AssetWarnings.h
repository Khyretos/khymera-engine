#pragma once
// Missing assets that change what a game looks like (task 46c): a stand-in pose for a missing animation file, a block for a
// missing model. Report one with khy::assetwarn::report(); it logs a warning ("ASSET WARNING: ...") that
// tools/ci/check_capture_log.py reads, so a capture made with stand-ins fails, and AssetWarningModule shows the same text
// on screen so nobody judges the look of a run that is not showing the real assets.
//
//   khy::assetwarn::report("ual2", "UAL2.fbx not found: climbs and vaults use stand-in poses");
#include <string>
#include <vector>

namespace khy::assetwarn {

// Where a player gets the free (CC0) pack a "UAL2.fbx not found" banner asks for (G998: name the free pack to get).
inline constexpr const char* kGetUal2 =
    "get Quaternius's free Universal Animation Library 2 (CC0, quaternius.itch.io/universal-animation-library-2) and put UAL2.fbx in assets/animations";

// Logs the warning once per `id` and keeps `message` for the on-screen banner; later calls with the same id do nothing.
// An id the download leaves out on purpose (leftOut) is only a log line: nothing is wrong, so no banner over the game.
void report(const std::string& id, const std::string& message);
// The messages so far, in the order they were reported.
std::vector<std::string> messages();
// The ids of the packs this download comes without on purpose: the lines of runtime/assets/animations/LEFT_OUT.txt, which
// tools/packaging/package.sh writes into a public package. A build from source has no such file, so there every missing
// pack still shows the banner. setLeftOut replaces the list (tests).
std::vector<std::string> leftOut();
void setLeftOut(std::vector<std::string> ids);
// Forgets them all (tests).
void clear();
// The banner's text: the messages on lines, "" when there are none. A pure function of the list, so a test can read it.
std::string bannerText();

} // namespace khy::assetwarn
