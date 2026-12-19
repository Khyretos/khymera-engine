#pragma once
// A gun's magazine and its reload, the same in every game and demo (Kees
// 2026-11-15: "I don't know how to reload or shoot"). Pure logic, no
// engine: the game says when the trigger is pulled and when the reload
// button is pressed, and plays the sounds the result asks for.
//
//   khy::Magazine mag{ 30, 1.6f };            // 30 rounds, 1.6 s to reload
//   mag.fill(30);                             // start loaded
//   // each frame:
//   int taken = mag.update(dt, roundsInBag);  // rounds the finished reload took from the bag
//   if (pullTrigger) switch (mag.fire()) { case khy::Magazine::Shot::Fired: ... }
//   if (reloadPressed && mag.startReload(roundsInBag)) playSound("gun.reload");
//
// Running dry with rounds to spare starts the reload by itself
// (autoReload); a reload button tops a part-empty magazine up. Tests:
// tests/test_bullet_damage.cpp.

#include <algorithm>
#include <limits>

namespace khy {

// A gun's magazine: its size, reload time and rounds left.
struct Magazine {
    int capacity = 30;          // rounds it holds
    float reloadSeconds = 1.6f; // s from the button to the rounds being in
    bool autoReload = true;     // empty with rounds to spare: reload by itself
    int loaded = 0;             // rounds in it now
    float reloadLeft = 0.0f;    // s until the reload is done (0: not reloading)

    // A magazine with no reserve to draw from (the destruction demo's
    // endless rounds): pass this as `reserve`.
    static constexpr int kEndless = std::numeric_limits<int>::max() / 2;

    Magazine() = default;
    Magazine(int cap, float reload) : capacity(cap), reloadSeconds(reload) {}

    // True while reloading.
    [[nodiscard]] bool reloading() const { return reloadLeft > 0.0f; }
    // True when there are no rounds.
    bool empty() const { return loaded <= 0; }
    // True when it is full.
    bool full() const { return loaded >= capacity; }
    // 0..1 through the reload (for a ring or a bar on the HUD).
    float reloadProgress() const { return reloading() && reloadSeconds > 0.0f ? 1.0f - reloadLeft / reloadSeconds : 0.0f; }
    void fill(int rounds) { loaded = std::clamp(rounds, 0, capacity); } // sets the rounds loaded (0..capacity)

    // Starts a reload: false when it's already reloading, full, or there is
    // nothing in `reserve` to load.
    [[nodiscard]] bool startReload(int reserve) {
        if (reloading() || full() || reserve <= 0) return false;
        reloadLeft = std::max(reloadSeconds, 1e-4f);
        return true;
    }

    // What a shot did: fired, empty or reloading.
    enum class Shot { Fired, Empty, Reloading };
    // The trigger: one round out, or why not.
    Shot fire() {
        if (reloading()) return Shot::Reloading;
        if (loaded <= 0) return Shot::Empty;
        --loaded;
        return Shot::Fired;
    }

    // Time passes. Returns the rounds a reload that finished now took
    // (take them out of the bag), else 0. `reserve` is what the bag holds.
    // With autoReload, an empty magazine with rounds to spare starts one;
    // update() then reports reloadStarted() for one call.
    int update(float dt, int reserve) {
        started = false;
        if (reloading()) {
            reloadLeft -= dt;
            if (reloadLeft > 0.0f) return 0;
            reloadLeft = 0.0f;
            const int taken = std::min(capacity - loaded, std::max(reserve, 0));
            loaded += taken;
            return taken;
        }
        if (autoReload && loaded <= 0 && startReload(reserve)) started = true;
        return 0;
    }
    // update() began a reload by itself this call (play the reload sound).
    [[nodiscard]] bool reloadStarted() const { return started; }

private:
    bool started = false;
};

} // namespace khy
