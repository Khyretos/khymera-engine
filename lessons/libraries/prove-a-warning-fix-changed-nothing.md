---
id: libraries/prove-a-warning-fix-changed-nothing
title: Prove a warning fix changed nothing by comparing machine code
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [5b]
tags: [warnings, sign conversion, assembly]
what: Hundreds of static_casts for -Wsign-conversion should not change behaviour.
why: A cast in the wrong place changes it silently.
how: Compare the object code before and after; see the body.
source: thread lesson file quality/task5b/lesson.md
---

## The lesson as written by its thread

`v[i]` with an `int i` works because C++ turns `i` into a `size_t` on the way in. clang's -Wsign-conversion points
that out, because a negative `i` would become a huge index. Writing `v[static_cast<size_t>(i)]` is the same
conversion, now on the page, so the compiler must produce the same program. You don't have to trust that: compile
both and compare.

Try it (tested in the cloud with clang 18):

    printf '#include <vector>\nfloat pick(const std::vector<float>& v, int i) { return v[i]; }\n' > before.cpp
    printf '#include <vector>\n#include <cstddef>\nfloat pick(const std::vector<float>& v, int i) { return v[static_cast<size_t>(i)]; }\n' > after.cpp
    clang++ -O2 -Wsign-conversion -c before.cpp -o before.o     # 1 warning
    clang++ -O2 -Wsign-conversion -c after.cpp -o after.o       # none
    diff <(objdump -d --no-show-raw-insn before.o | tail -n +3) <(objdump -d --no-show-raw-insn after.o | tail -n +3) && echo same code

It prints `same code`. In the engine, `tools/quality/same_code.py build <files>` does this for real files with the
build's own flags.

What it caught in this task: changing a loop from `int k` to `size_t k` also silences the warning and gives the same
results, but GCC then picked other registers in PhysicsModule.cpp. Harmless, yet no longer provably the same, so the
loops kept `int k` and the cast went on the index. And `x *= atof(s)` rewritten as `x = float(double(x) * atof(s))`
reads `x` before the call where the first form read it after: same value, other code, so the fix stores `atof(s)`
first.

From the thread lesson file quality/task5b/lesson.md.
