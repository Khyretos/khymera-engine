#pragma once
// Missing assets that change what a game looks like (task 46c): a stand-in pose for a missing animation file, a block for a
// missing model. Report one with kke::assetwarn::report(); it logs a warning ("ASSET WARNING: ...") that
// tools/ci/check_capture_log.py reads, so a capture made with stand-ins fails, and AssetWarningModule shows the same text
// on screen so nobody judges the look of a run that is not showing the real assets.
//
//   kke::assetwarn::report("ual2", "UAL2.fbx not found: climbs and vaults use stand-in poses");
#include <string>
#include <vector>

namespace kke::assetwarn {

// Logs the warning once per `id` and keeps `message` for the on-screen banner; later calls with the same id do nothing.
void report(const std::string& id, const std::string& message);
// The messages so far, in the order they were reported.
std::vector<std::string> messages();
// Forgets them all (tests).
void clear();
// The banner's text: the messages on lines, "" when there are none. A pure function of the list, so a test can read it.
std::string bannerText();

} // namespace kke::assetwarn
