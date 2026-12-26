# khy/Magazine.h

A gun's magazine and its reload, the same in every game and demo (Kees 2026-11-15: "I don't know how to reload or shoot"). Pure logic, no engine: the game says when the trigger is pulled and when the reload button is pressed, and plays the sounds the result asks for.

- `struct Magazine`: A gun's magazine: its size, reload time and rounds left.
- `[[nodiscard]] bool reloading() const`: True while reloading.
- `bool empty() const`: True when there are no rounds.
- `bool full() const`: True when it is full.
- `float reloadProgress() const`: 0..1 through the reload (for a ring or a bar on the HUD).
- `void fill(int rounds)`: sets the rounds loaded (0..capacity)
- `[[nodiscard]] bool startReload(int reserve)`: Starts a reload: false when it's already reloading, full, or there is nothing in `reserve` to load.
- `enum class Shot`: What a shot did: fired, empty or reloading.
- `Shot fire()`: The trigger: one round out, or why not.
- `int update(float dt, int reserve)`: Time passes. Returns the rounds a reload that finished now took (take them out of the bag), else 0. `reserve` is what the bag holds. With autoReload, an empty magazine with rounds to spare starts one; update() then reports reloadStarted() for one call.
- `[[nodiscard]] bool reloadStarted() const`: update() began a reload by itself this call (play the reload sound).
