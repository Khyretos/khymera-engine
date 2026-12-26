# Contributing to Khymera Engine

Thanks for wanting to help. Khymera is MIT-licensed and built in small,
verified slices; this page is everything you need to send a change that
gets merged quickly.

- **Questions and ideas:** GitHub Discussions (Q&A, Ideas, Show and tell).
- **Bugs:** an issue from the *Bug report* template, with the stress-test
  report attached (see below).
- **Your first change:** issues labelled
  [`good first issue`](https://github.com/Khyretos/khymera-engine/labels/good%20first%20issue)
  are small and self-contained.

Everyone taking part follows the [Code of Conduct](CODE_OF_CONDUCT.md).
Security problems go through [docs/SECURITY.md](SECURITY.md), never a public issue.

## 1. Build it

The full guide, per OS, is [docs/BUILDING.md](BUILDING.md). On
Debian/Ubuntu the short version is:

```bash
sudo apt-get install -y build-essential cmake ninja-build git pkg-config \
    libvulkan-dev vulkan-tools mesa-vulkan-drivers glslang-tools \
    libfreetype-dev libudev-dev libdbus-1-dev libxkbcommon-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
    libxinerama-dev libwayland-dev
cmake -B build -G Ninja -DKHY_WARNINGS_AS_ERRORS=ON
cmake --build build -j
./build/bin/tests/khy_tests
```

No GPU? Mesa's lavapipe (`mesa-vulkan-drivers`) runs every demo in
software, which is exactly how CI runs them.

## 2. The rules

These come from [docs/AI_GUIDE.md](AI_GUIDE.md), which applies to people as
much as to AI agents. Read it once before your first change.

1. **Build and run it before you say it works.** Pure logic (no GPU,
   no window) gets a GoogleTest in `tests/`. GPU and window code is
   verified by running the demo, headless if you like:
   `xvfb-run -a ./build/bin/games/khy_demo`. Say in the PR what you ran.
2. **Zero warnings.** Engine, games, tools, tests and benchmarks build
   with `-Wall -Wextra -Werror` in CI (`KHY_WARNINGS_AS_ERRORS=ON`). A
   warning is fixed at its cause, never silenced with a pragma, a cast
   that hides a real problem, or a flag. The same goes for the runtime
   log: a new warning or error line in a demo's output is a bug.
3. **A result that means "it worked" is not ignored (`[[nodiscard]]`).**
   A function returning `bool` (true = it worked) or `std::optional` for a
   load, save, open, start, listen, connect, send, parse or restore is
   declared `[[nodiscard]]`, so a failed save can't pass silently; the
   compiler (GCC 13, clang 18) fails the build on a call that drops the
   answer. Do not silence it with a cast. Look at the answer: report it,
   return it, or log it. Two kinds of function are *not* marked, and say
   so in a comment: those that report their own failure (they log or set
   the status line, so a button that calls them has nothing more to do) and
   those whose `bool` is only information ("did anything change", "was it
   handled"). A test calls such a function inside `ASSERT_TRUE`/`EXPECT_TRUE`.
   In the rare case the answer is deliberately thrown away, write
   `static_cast<void>(call())` with a comment saying why, as
   `tests/test_mocap.cpp` does for chopped files that must fail to parse.
   Graphics-style `begin*` calls whose `end*` must run either way are not
   marked.
4. **Small, verified slices.** One PR does one thing and leaves the
   engine working. A 200-line PR with a test gets reviewed today; a
   3000-line one waits.
5. **Keep the docs true.** If your change alters what a system does,
   update its file in [docs/](index.md) and its row in
   [docs/ROADMAP.md](ROADMAP.md). A defect you found but didn't fix goes in
   [docs/BUGS.md](BUGS.md). A fix to how something looks, feels or performs
   also gets a lesson in [docs/lessons/](lessons/index.md) (what, why, how,
   the settings that worked), so the next game starts from it.
6. **Performance is a feature.** Khymera's promise is that it runs on a
   1-core, 2 GB machine with no GPU. If your change touches a hot path,
   run the benchmark suite before and after (below) and put both
   numbers in the PR.
7. **No third-party assets you can't redistribute.** Synty and other
   paid packs are never committed; demos that use them fall back to a
   "not found" screen. New dependencies must be MIT/BSD/Apache/zlib-style
   licensed (no GPL): Khymera powers games people sell.

## 3. Benchmarks

```bash
./build/bin/tools/khy_bench             # headless CPU suite, ~1 minute
./build/bin/tools/khy_bench --quick     # a quarter of the repeats
KHY_STRESS_TEST=1 ./build/bin/games/khy_demo   # the 36 s end-user stress test
```

Both write a `.txt` and a `.json` report to `benchmark/`. Use a
`Release` build (`-DCMAKE_BUILD_TYPE=Release`) for numbers you compare.
What each case measures, the hardware profiles and the published
numbers are in [docs/BENCHMARKS.md](BENCHMARKS.md).

## 4. Sending the change

1. Fork, branch from `main`, and keep the branch up to date by merging
   `main` into it.
2. Write commit messages like the history does: a short summary of what
   a player or developer would notice ("Audio v2: footsteps, room
   reverb"), then details in the body if needed.
3. Open a pull request; the template asks what changed, how you verified
   it, and the benchmark numbers if relevant.
4. CI builds everything with warnings as errors, runs the unit tests,
   runs every demo headless under lavapipe, and runs the benchmark
   suite. All of it has to be green.
   To catch the optimised-build warnings before CI does, run
   `tools/ci/strict_release.sh` (docs/RELEASES.md, "Warnings in release
   builds").
5. A change sent as a patch file (`git format-patch -k`) is checked at
   intake, from the head tree, before `git am -k`:
   `python3 tools/ci/check_patch_new_files.py <file>.patch`. It refuses a
   patch that makes a file the head already has as a new file (the author
   skipped `git ls-files` and would replace it), and one that deletes over
   half of a head file of 10 lines or more (moved or re-indented lines do
   not count). A rewrite that is meant says so with a trailer line
   `Rewrites: <path>` in the commit message, or the intake passes
   `--allow <path>` (G699).

## 5. Reporting bugs well

Run the stress test (`KHY_STRESS_TEST=1 ./games/khy_demo`, or *Performance →
Run stress test* in the showcase) and attach the `runtime/benchmark/stress_*.txt`
file it writes. It lists your OS, CPU, GPU, driver and settings, which
answers the first five questions anyone would ask.

## 6. Licence

By contributing you agree that your contribution is licensed under the
project's [MIT licence](../LICENSE).

## Proof tags: say what you know

Every done claim (task lists, TEST sheets, manual pages, hand-off notes) carries a tag: **[theory]** (written or
coded, nobody followed the steps and saw the result), **[proven]** (reproduced by following the steps, with a link to
the picture, video or log) or **[refactor]** (was proven, then it or something it depends on changed: run the steps
again, until then it is [theory]). A step that fails or needs a hidden command is a failed test: fix the product or
the steps, not the wording. Details: [docs/lessons/feel/proof-tags.md](lessons/feel/proof-tags.md).
