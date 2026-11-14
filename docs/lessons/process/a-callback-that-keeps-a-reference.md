---
id: process/a-callback-that-keeps-a-reference
title: A callback that keeps a reference outlives what it points at
area: process
kind: technique
status: merged
date: 2026-11-09
tasks: [PF6b, 15f]
tags: [lambdas, dangling, c++, crash]
what: Load options held lambdas that looked up a local catalog that was gone when used.
why: A crash later, far from the cause.
how: Capture by value or keep the owner alive; see the body.
source: thread lesson file perf/pf6b/lesson.md
---

## The lesson as written by its thread

**What went wrong.** `People` made a catalog as a local variable, asked
`packLoadOptions(catalog, asset)` for load options, and kept those options
to load a person later. The options hold small functions (lambdas) that
look up textures in `catalog` by reference (`[&catalog]`). When the
constructor returned, the catalog was destroyed, but the lambdas still
pointed at it. The first person loaded a few frames later read freed
memory, and the game crashed at address 0.

**Why it looked like a pad bug.** The last log line before the crash was
"pads connected". The last log line only tells you when the crash
happened, not why. The crash report's backtrace, read with `addr2line` on
the same binary, named `People::rig`.

**The fix.** For options that live longer than the call, the catalog
lives in a `std::shared_ptr`, and the lambdas copy that pointer. The
catalog then lasts as long as the last copy of the options.

**Try it (tested in the cloud, 2026-11-09).**

```cpp
#include <functional>
#include <memory>
#include <string>
#include <iostream>

std::function<size_t()> byRef() {
    std::string name = "POLYGON_City";
    return [&name] { return name.size(); }; // name dies when byRef returns
}
std::function<size_t()> shared() {
    auto name = std::make_shared<const std::string>("POLYGON_City");
    return [name] { return name->size(); }; // the lambda keeps it alive
}
int main() { std::cout << shared()() << "\n"; /* byRef()() is undefined behaviour */ }
```

Build it with `g++ -std=c++20 -fsanitize=address -g lesson.cpp` and it
prints 12. Change main to call `byRef()()` and run with
`ASAN_OPTIONS=detect_stack_use_after_return=1`: AddressSanitizer stops with
"stack-use-after-return". On the engine test,
`valgrind ./kke_tests --gtest_filter=AssetCatalog.KeptPackOptionsOutliveTheirCatalog`
showed "Invalid read of size 8" with the old reference version and no errors with the new one.

**Rule of thumb.** A lambda that captures `&` must not outlive the scope
it was made in. If you store it, capture by value or with a shared owner.

Sources: the cppreference page on lambda captures (dangling references
under "Lambda capture"); the SDL3 docs for `SDL_HINT_AUTO_UPDATE_JOYSTICKS`
and `SDL_UpdateJoysticks`, used for the events split.

---

### Lesson PF6b part 2: don't read under someone else's slow lock

**What went wrong.** SDL holds one lock while it updates the controllers,
and every "what is button 3?" call takes that same lock. After a USB
replug the update took ~15 ms, so the frame waited ~15 ms just to read a
button.

**The fix.** A thread of our own does the slow update *and* the reads,
then copies the result under a second, tiny lock. The frame only takes
the tiny lock. Slow work and fast reads never share a lock.

**Try it (tested in the cloud, 2026-11-09).**

```cpp
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>
std::mutex slowLock;   // like SDL's joystick lock
std::mutex copyLock;   // ours: only held to copy
int device = 0, copy = 0;
int main() {
    std::thread reader([] {
        std::lock_guard<std::mutex> g(slowLock);           // a slow update holds it 50 ms
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        device = 7;
        std::lock_guard<std::mutex> c(copyLock);
        copy = device;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto t0 = std::chrono::steady_clock::now();
    { std::lock_guard<std::mutex> c(copyLock); (void)copy; } // the frame reads the copy
    auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("frame waited %.2f ms\n", ms);
    reader.join();
}
```

`g++ -std=c++20 -pthread lesson2.cpp && ./a.out` prints "frame waited
0.00 ms". Change the read line to lock `slowLock` and read `device`, and it
prints ~45 ms. On soucouyant after a replug: sandbox 0 stalls with the
thread, 7 stalls (worst 14.8 ms) with `KKE_PAD_THREAD=0`.

Sources: SDL3 source `SDL_joystick.c` (`SDL_UpdateJoysticks` and the
getters take `SDL_LockJoysticks`), the SDL3 wiki pages for
`SDL_HINT_AUTO_UPDATE_JOYSTICKS` and `SDL_LockJoysticks`.

From the thread lesson file perf/pf6b/lesson.md.
