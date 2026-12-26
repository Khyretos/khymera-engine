# khy/BuildCommit.h

Which build this is (G650, Kees 13 Dec: old binaries were filmed and played as if new). The commit is written at every build (engine/cmake/BuildCommit.cmake), not at configure time, so it is the code really built; "+changes" when the tree had uncommitted edits.

- `const char* buildCommit()`: The commit this engine was built from, e.g. "3800c0f5b1" or "3800c0f5b1+changes"; "unknown" outside a git tree.
- `struct BuildStamp`: What the build says about itself next to the stamp a copy carries: the commit, the stamp and whether they agree.
- `std::string line() const`: "build 3800c0f5b1", or "build 3800c0f5b1 (stamp says 1e9120d5f0: not the build that was copied)".
- `const BuildStamp& buildStamp()`: Read once: the program's runtime folder and up to two folders over it are looked in for build-stamp.txt.
- `BuildStamp readBuildStamp(const std::filesystem::path& start, const std::string& commit)`: The same from `start` for `commit` (what buildStamp does with runtimeBasePath and buildCommit; for tests).
- `void setBuildStampNote(const std::string& note)`: A note drawn after the build on the stamp line ("target desktop-low"): which hardware target the run chose, so two films of one demo with different shadows or grass can be told apart (G593 follow-up: 64bfb2a0a's films had none, 3edd1a10e's had).
- `const std::string& buildStampNote()`: The note set so far (empty when none).
- `bool buildStampOnScreen()`: Whether this run draws the build on every frame (see the top of this file).
- `void setBuildStampBottomCovered(float share)`: G683: the share of the window's height (0..1) along its bottom that other UI covers now (the on-screen keyboard while it is open): the line is drawn just over it, never over a key. VirtualInputModule sets it; 0 = the bottom is free.
- `float buildStampBottomCovered()`: what setBuildStampBottomCovered set
- `struct BuildStampBox`: G798 (CB phone 45d549a92: the line lay over the lower half of the Drop and Slap buttons): boxes the line must not cover, as shares of the window (0..1), the touch controls drawn now (TouchOverlay sets them every update; empty: none). The line goes up until it is just over every box it would cross, and on a narrow screen its note takes a second line.
- `void setBuildStampAvoid(std::vector<BuildStampBox> boxes)`: the boxes the build line keeps clear of (replaces the last set)
- `std::vector<BuildStampBox> buildStampAvoid()`: what setBuildStampAvoid set
- `void noteBuildStampShownInUi(int frame)`: G747 (G703): a UI that shows the build line itself (the editor's status bar) says so each frame it draws it, with its frame number; the overlay then stays off, so the two never draw over each other. A note counts for that frame and the next (the overlay may be drawn before the bar in a frame), so a closed editor (F5 play in the whole window) gets the overlay back one frame later, however slow the frames are.
- `bool buildStampShownInUi(int frame)`: Whether a UI showed the build line in `frame` or the frame before it (same frame count as the note).
