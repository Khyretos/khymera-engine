## What changes

<!-- What a player, game maker or engine developer will notice. Link the issue: "Closes #123". -->

## How I verified it

<!-- Commands you ran and what you saw. Unit tests for pure logic; a headless or real run for GPU/window code (docs/CONTRIBUTING.md, rule 1). -->

- [ ] `cmake --build build` with `-DKHY_WARNINGS_AS_ERRORS=ON`: no warnings
- [ ] `./build/bin/tests/khy_tests` passes
- [ ] Ran the affected demo(s), no new warnings or errors in the log

## Performance

<!-- Touched a hot path? Paste khy_bench (Release build) before and after, or "not affected". -->

## Docs

- [ ] Updated docs/, docs/ROADMAP.md or docs/BUGS.md where behaviour changed (or nothing to update)
