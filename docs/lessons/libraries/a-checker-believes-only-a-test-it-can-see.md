---
id: libraries/a-checker-believes-only-a-test-it-can-see
title: A checker only believes a test it can see
area: libraries
kind: technique
status: merged
date: 2026-11-12
tasks: [6]
tags: [clang-tidy, optional, static analysis]
what: clang-tidy's optional check follows paths only through code it can see.
why: A test in another function does not count.
how: Test right before the read; see the body.
source: thread lesson file quality/task6/lesson.md
---

## The lesson as written by its thread

A `std::optional` is a box that may be empty. Reading an empty one (`*name`, `name->size()`) is a bug, so clang-tidy
(`bugprone-unchecked-optional-access`) wants to see a test before every read. It follows the code path by path, but
only through plain tests: `if (name)`, `if (!name) return`, `name.has_value()`. Hand the answer to another function
first and it loses track, even when the code is right.

Try it (tested in the cloud with clang-tidy 18):

    printf '#include <optional>\n#include <string>\nstd::optional<std::string> load();\nbool ok(bool);\nunsigned long size() {\n    std::optional<std::string> name = load();\n    if (!ok(name.has_value())) return 0;\n    return name->size();\n}\n' > before.cpp
    printf '#include <optional>\n#include <string>\nstd::optional<std::string> load();\nunsigned long size() {\n    std::optional<std::string> name = load();\n    if (!name.has_value()) return 0;\n    return name->size();\n}\n' > after.cpp
    clang-tidy-18 -checks='-*,bugprone-unchecked-optional-access' before.cpp -- -std=c++20   # 1 finding
    clang-tidy-18 -checks='-*,bugprone-unchecked-optional-access' after.cpp -- -std=c++20    # none

`ok(...)` stands for gtest's `ASSERT_TRUE(name)`: the test happens inside gtest, out of the checker's sight. That was
58 of the 64 findings in task 6. `KKE_ASSERT_HAS_VALUE(name)` (tests/TestOptional.h) is the same assertion written as
a plain `if`, so the checker sees it and the test still stops with a message when the box is empty.

The other 6 were in `saveMoodChanges` (Mood.cpp). There the test was a plain `if (!original) return fail(err);` at the
top, but the function is long and has two loops, and after them the checker had forgotten the test. (Taking either
loop out made all 6 findings go away, which is how you can tell it is the checker's memory and not the code.) The fix
does not repeat the test. It takes the value out of the box once, right after the test:

    const std::optional<Mood> loaded = loadMood(...);
    if (!loaded) return fail(err);
    const Mood& original = *loaded;   // from here on there is no box, so nothing to forget

A reference cannot be empty, so every later read is safe by its type, for the checker and for the next person who
reads the function. That is better than a suppression comment: the comment says "trust me", the reference makes the
mistake impossible to write.

Did it change the program? `tools/quality/same_code.py` says GCC builds the very same machine code. clang 18 builds
the same instructions in a slightly different order (one more instruction out of about 26,700 in the file), in code
that runs once when the editor saves a mood. The saved file is checked by the tests that were just fixed.

From the thread lesson file quality/task6/lesson.md.
