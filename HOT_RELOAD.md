# C++ hot reload

Lua already reloads when you save it. Game code in C++ can do the same: build it as a **hot module**, a small shared
library, and the running game (or the editor) swaps in each new build within about a second. The module keeps its state
across the swap. Code: `khy/HotModule.h`, `engine/src/HotModule.cpp`. Task 74b.

## Make one
```cpp
// games/my_game/src/hot/spinner.cpp
#include "khy/HotModule.h"
#include <nlohmann/json.hpp>

class Spinner : public khy::Module, public khy::HotReloadable {
public:
    const char* name() const override { return "Spinner"; }
    void update(const khy::UpdateContext& c) override { m_angle += 90.0f * c.dt; } // change 90, rebuild, watch
    nlohmann::json hotSave() const override { return { { "angle", m_angle } }; }
    void hotLoad(const nlohmann::json& s) override { m_angle = s.value("angle", 0.0f); }
private:
    float m_angle = 0.0f;
};
KHY_HOT_MODULE(Spinner)
```
In the game's `CMakeLists.txt`:
```cmake
khy_add_hot_module(my_game_spinner src/hot/spinner.cpp)   # -> build/bin/hot/libmy_game_spinner.so
```
Load it in one of two ways:
- With no change to `main.cpp`: `KHY_HOT_MODULES=../hot/libmy_game_spinner.so ./khy game my_game`. The path is
  relative to the folder the game runs in. Separate several libraries with `;`.
- In `main.cpp`: `app.addModule<khy::HotModuleHost>("../hot/libmy_game_spinner.so");`.

Then edit, run `cmake --build build --target my_game_spinner`, and the log says `reloaded ... in 3.2 ms`.

## What happens on a reload
1. The host notices the library file is newer and has stopped changing for 0.3 s. It checks twice a second, at the start of a frame.
2. It opens a **fresh copy** of the file, so the linker can overwrite the original and the old code stays loaded
   until its module is gone. It checks that the copy is a hot module built for this engine (`kHotModuleApi`).
3. Only once the new build checks out does the swap happen:
   - The GPU finishes its work.
   - The old module's `hotSave()` is called, then `shutdown()`, and the old module is destroyed.
   - The new module is made and gets `init()` and `afterInit()`, then `hotLoad()` with the saved state.
4. If the new build doesn't load, the log says why and **the old build keeps running**.

Every call the engine makes (update, fixedUpdate, render passes, input, UI, shutdown) goes to the module inside the host.

## Lua functions from a hot module
A hot module that gives Lua a table of its own (`carry.*`, `cart.*`) registers it in `init()`, as any module does. Its
`shutdown()` must hand them back with `vm.releaseFunctions("carry")` while its code is still loaded: the function objects
it made are destroyed there, before the host unloads the old build. Until the new build's `init()` registers them again,
a call answers a Lua error that says the function is not there now. The new functions take the old ones' slots, so a
script that kept one (`local aim = carry.aim`) calls the new build.

```cpp
void shutdown() override {
    if (m_scripts && m_scripts->hasVm()) m_scripts->vm().releaseFunctions("carry");
}
```

## Kreative Destruction's own C++
KD's carry and cart modules (games/kreative_destruction/src) are built as the hot library `kd_gameplay` too. Run the
game with `KHY_KD_HOT=1` in a hot-reload build and `cmake --build build --target kd_gameplay` swaps a change in while it
runs. The game carries on from the same frame (G898): the piece in your hands stays there, and so do the barrow you
push, its tip and the pieces riding in it. The old build writes all of that (and the tunables a script set with
`carry.tune` / `cart.tune`) to JSON in `hotSave()` and only takes its own code out of Lua and the player in `shutdown()`
(`detachForReload`): the bodies, their guards and the player's arms stay in the world as they are, and the new build
reads the state back (`loadState`) and puts the hands back on the handles. A tunable still at the old build's default
is not written, so a default you changed in the code shows at once. With `KHY_OPTION_KD_HOT_RESTART=1` the level starts
again after a reload instead, as the menu's Play does (progress is kept; the first version). When the game ends, the
piece is let go and the carts are taken away as before. Without `KHY_KD_HOT`, or when the library does not load, the
game's own copy runs. The library's classes are `starter::hot::...` (src/KdCode.h): if they had the
game's names, the library would call the game's old copy of them instead of its own new code.

## Limits
- **Windows works with MinGW builds and is off by default** until it has been checked on a Windows PC (see
  [Windows](#windows)). MSVC builds turn it off.
- Games export the engine's functions (`ENABLE_EXPORTS`) when `KHY_HOT_RELOAD` is on. That is the default except in
  Release builds. The library calls the game's own copy of the engine, so the engine has one state, not two.
- A library can only call engine functions that the game itself already uses. If it calls one that nothing in the
  game uses, it fails to load and the log names the missing function.
- Only what `hotSave()` returns survives a reload. Static variables inside the library start fresh, and so do GPU
  objects (make them again in `init()`).
- Change a class's layout freely; the state goes through JSON. Don't hand pointers to objects inside the library to
  other modules that outlive a reload.

## Windows
Windows needs three extra steps, all done by the build and the host (task 74c):
1. **The game exports the engine's own names.** A Windows program can export at most 65535 names, and the engine
   with its libraries has more. So `tools/hot/host_exports.py` lists only what a module calls: the names in namespace
   `khy` that the engine library defines (about 9,000) and Lua's API (`lua_*`, `luaL_*`, `luaopen_*`; the engine
   compiles Lua as C++), in `bin/hot/khy_host.def`, and every game links with that list. A game that links the
   shared player module (`khy_player`) links `bin/hot/khy_host_player.def` instead: the same names plus the player
   module's (`starter::PlayerModule` and the rest). A module that calls the player module says so:
   `khy_add_hot_module(<target> PLAYER <sources>)`.
   spdlog is a DLL of its own in this build (`BUILD_SHARED_LIBS`), so a module links its import library; a static
   spdlog's names would go on the list instead. Either way the game has one logger and one Lua.
   G876 (Windows PC, 19 Dec): with the engine's names only, KD's `libkd_gameplay.dll` had 186 undefined names: Lua's,
   spdlog's and fmt's `__imp_` ones, and `starter::PlayerModule`'s. A PE library must resolve every name when it is
   linked, where a Linux one finds them in the game when it loads.
   Unlike on Linux, a module can then call any engine function, even one the game itself never uses.
2. **Hot modules import those names under a stand-in program name.** `khy_add_hot_module` links each module with
   `bin/hot/libkhy_host.a` (with `PLAYER`: `libkhy_host_player.a`), an import library made by `dlltool` from the same list, under the long name
   `khy::kHotHostStandIn`. So one hot module works with any game.
3. **The host fixes each copy before it loads it** (`khy/HotPe.h`):
   - It writes the running game's file name in place of the stand-in. Windows then binds the imports to the game
     that is already running.
   - If a `.pdb` sits next to the library (clang with `-gcodeview`), it copies it too and points the copy's debug
     record at the copied `.pdb`. The debugger then reads the right symbols, and the linker can write the original
     `.pdb` again while the old build is loaded. GCC keeps its debug info inside the `.dll`, so there is no `.pdb`.

Build time (G876, Windows PC, Debug, 19 Dec: an engine-header change took 10.5 min, of which the export list 239 s and
the engine archive 130 s): the list is read from the engine's object files, only the ones that changed (a cache beside
the `.def`), while the archive is written; the `.def` and import library are rewritten only when a name came or went,
so nothing relinks otherwise; with Ninja the game's own objects no longer wait for the list. Hot-reload MinGW builds
write thin archives (`KHY_THIN_ARCHIVES`: the archive names its objects instead of copying them). MinGW builds that are not
Release link with LLVM's lld when the compiler can use it (`KHY_LINKER=auto`, the default; install it with
`pacman -S mingw-w64-x86_64-lld`): the KD Debug link took 5-7 s instead of 181-260 s with GNU ld, and a change to the
player module rebuilt in 30-45 s instead of 4-5 min. `-DKHY_LINKER=` (empty) goes back to the compiler's own linker; a
build folder configured before keeps the empty value it had until you pass `-DKHY_LINKER=auto`.

Turn it on with `cmake -DKHY_HOT_RELOAD=ON` in an MSYS2 build. The rest works as on Linux: `KHY_HOT_MODULES` (split by
`;` only, since `C:` has a colon), `bin/hot/lib<target>.dll`, and the same log lines.

Checked so far: the copy fix-up is tested on every platform (`tests/test_hot_pe.cpp`), and was tried on real
MinGW (GCC) and clang (`.pdb`) libraries. The engine's hot module code cross-compiles with MinGW without warnings.
Still to check on a Windows PC: a game loading and reloading a module (`khy_tests --gtest_filter=Hot*` and the banner
proof).

## Tests and pictures
- `tests/test_hot_pe.cpp` checks the Windows copy fix-up on a small PE file: both names change, a name that does not fit
  changes nothing, and other files are left alone.
- `tests/test_hot_module.cpp` covers three cases:
  - A build that counts by 1 is replaced by one that counts by 10, and the count carries over.
  - A broken file is refused, and the old module keeps counting.
  - The `KHY_HOT_MODULES` list is read correctly.
- `tests/hot/hot_banner.cpp` is a module you can see, built twice (`libkhy_hot_banner.so` and `libkhy_hot_banner_2.so`).
  Run a game with the first, copy the second over it, and the window's words and colour change while its clock keeps
  running. It draws with the tool UI (`khy/Gui.h`), which shows in the editor (`KHY_EDITOR=1`) or with the F1 panels.
  `/mnt/project-files/task74b/proof.sh <build> <out>` does this and takes a picture before and after the swap.

The approach (copy, load, check, swap, hand the state over) is the usual one for live-coding hosts, such as cr.h
(Danny Angelo Carminati Grein, MIT licence, github.com/fungos/cr) and Live++ (Molecular Matters). Pointing the copy's
debug record at a copied `.pdb` is cr.h's trick for Visual Studio. The PE fields come from Microsoft's PE/COFF
specification. The code here is our own.

## Pages and style sheets (task 74)

In a developer build, saving a `.rml` page runs again the scripts that show it, and saving an `.rcss` file makes every page read its styles again. No restart is needed, and it does not matter which tool saved the file.

A wrong id or a binding to nothing becomes a row in the editor's Problems panel with the file and line:

- `ui.text(doc, "scor", ...)` (also `rml`, `class`, `property`, `onClick`, `draggable`, `onDrop`, `animate`) on a page that has no element with that id is reported on the script's line.
- A `data-*` binding or `{{ expression }}` in a page that a script loads is reported on the page's line, because a script-loaded page has no data model the game fills. Names a `data-for` makes are not reported.
- RmlUi's own "Could not find variable" and "Could not locate data model" warnings are also written to the log.
