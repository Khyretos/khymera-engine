# khy/AssetWarnings.h

Missing assets that change what a game looks like (task 46c): a stand-in pose for a missing animation file, a block for a missing model. Report one with khy::assetwarn::report(); it logs a warning ("ASSET WARNING: ...") that tools/ci/check_capture_log.py reads, so a capture made with stand-ins fails, and AssetWarningModule shows the same text on screen so nobody judges the look of a run that is not showing the real assets.

- `void report(const std::string& id, const std::string& message)`: Logs the warning once per `id` and keeps `message` for the on-screen banner; later calls with the same id do nothing. An id the download leaves out on purpose (leftOut) is only a log line: nothing is wrong, so no banner over the game.
- `std::vector<std::string> messages()`: The messages so far, in the order they were reported.
- `std::vector<std::string> leftOut()`: The ids of the packs this download comes without on purpose: the lines of runtime/assets/animations/LEFT_OUT.txt, which tools/packaging/package.sh writes into a public package. A build from source has no such file, so there every missing pack still shows the banner. setLeftOut replaces the list (tests).
- `void setLeftOut(std::vector<std::string> ids)`: 
- `void clear()`: Forgets them all (tests).
- `std::string bannerText()`: The banner's text: the messages on lines, "" when there are none. A pure function of the list, so a test can read it.
