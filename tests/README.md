# tests

The engine's unit tests: one `test_<topic>.cpp` per system, all built into
one program, `khy_tests` (GoogleTest), which the build puts in
`bin/tests/`.

```bash
cd build/bin
./khy tests                                   # every test
./khy tests --gtest_filter='RuntimeFolder.*'  # one group
```

The tests find the compiled shaders and assets in `bin/runtime/` by
themselves, from any folder. Graphics tests need a Vulkan driver (lavapipe
is enough). CI runs them headless on lavapipe; on a desktop PC the job
sheets run them in Xvfb with `KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1`.

| Also here | What it is |
|---|---|
| `*.h` | Helpers several tests share (test worlds, rigs, bit-exact compares). |
| `*.h.in` | Data the build writes in at configure time (the cookbook recipes, the moods). |
| `sandbox_replays/` | Recorded input that the replay tests play back. |

How the tests run games and record input: [docs/TEST_HARNESS.md](../docs/TEST_HARNESS.md).
The whole map: [docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
