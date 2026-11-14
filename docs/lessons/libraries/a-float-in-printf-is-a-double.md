---
id: libraries/a-float-in-printf-is-a-double
title: A float in printf is already a double
area: libraries
kind: technique
status: merged
date: 2026-11-09
tasks: [5]
tags: [warnings, clang, double promotion]
what: clang's -Wdouble-promotion flags printf of floats.
why: The same promotion elsewhere can be a mistake.
how: Cast explicitly where intended; see the body.
source: thread lesson file quality/task5/lesson.md
---

## The lesson as written by its thread

`printf("%.1f", x)` with a `float x` works because C++ promotes every float passed to a `...` function to double.
clang's -Wdouble-promotion points that out, since the same silent promotion in `sum += f * 60.0` can be a mistake
(precision changes where you didn't mean it). Writing `double(x)` changes nothing in the program: it is the same
conversion, now on the page.

Try it (tested in the cloud with clang 18):

    printf '#include <cstdio>\nint main(){ float x = 0.1f; std::printf("%%.9f\\n", x); std::printf("%%.9f\\n", double(x)); }\n' > p.cpp
    clang++ -Wdouble-promotion p.cpp -o p && ./p

clang warns on the first printf only, and both lines print `0.100000001`: same value, the second just says so.

From the thread lesson file quality/task5/lesson.md.
