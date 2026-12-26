# khy/DevTools.h

Developer tools and shipping builds (docs/ANTI_CHEAT.md "Shipping builds").

- `const char* env(const char* name)`: std::getenv for developer switches (KHY_SKIP_INTRO, KHY_VIRTUAL_INPUT, ...): the variable's value in developer builds, always nullptr in shipping builds. Settings a player may legitimately change (VRAM budget, thread counts) keep using std::getenv.
- `bool flag(const char* name)`: True when env(name) is set to something other than "" or "0".
- `bool proofRun()`: True in a test or filming run: a scenario (KHY_SCENARIO), an input tape, shots, a quit frame, KHY_SKIP_INTRO or KHY_OPTION_PROOF. One list for everything that acts on it: khy.proofRun() (G654), the spawn guard (G649) and the build line on screen (G650). Always false in shipping builds.
