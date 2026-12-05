#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>

namespace khy {

/// How a hit feels on screen and in the ears: shake, hit-stop, speed lines, a light flash, particles and a sound, all
/// scaled by the hit's force (Kees 2026-11-29: "the hits don't sound or feel impactful ... speed lines to convey speed,
/// screen shakes to indicate force, impact frames"). Lua: impact.hit / impact.define / impact.settings (docs/IMPACT.md).
///
/// The ideas are the common game-feel ones: a short freeze on contact ("hit-stop", "hit pause": fighting games hold
/// both fighters still a few frames so the blow reads, Sakurai, "Hitstop", Masahiro Sakurai on Creating Games, 2022),
/// screen shake that grows with the blow and dies off fast (trauma squared, Squirrel Eiserloh, "Juicing Your Cameras
/// With Math", GDC 2016), and radial speed lines (manga's motion lines) for a moment. Here they are only numbers per
/// kind of hit, so each game tunes its own (Chaos Buddies goofy and loud, Kreative Destruction weighty).
struct ImpactFeedback {
    /// One kind of hit ("blunt", "slap", "bullet", "blast", "break" or a game's own). Every amount is at force 1.
    struct Kind {
        float shake = 0.25f;          ///< camera shake 0..1 at force 1 (camera.shake's strength)
        float shakeSeconds = 0.25f;   ///< how long the shake lasts
        float hitStop = 0.05f;        ///< real seconds the game nearly stops at force 1 (0: none)
        float hitStopScale = 0.05f;   ///< the game's speed during the hit-stop
        float hitStopFrom = 0.3f;     ///< no hit-stop below this force (a tap stays snappy)
        float lines = 0.0f;           ///< speed lines' strength 0..1 at force 1 (0: none)
        float linesSeconds = 0.22f;   ///< how long they show
        float flash = 0.0f;           ///< a light flash's intensity at the hit at force 1 (0: none)
        float flashRange = 4.0f;      ///< m
        float kick = 0.0f;            ///< degrees the view jolts away from the hit at force 1, then springs back (0: none)
        float kickSeconds = 0.18f;    ///< how long the jolt takes, out and back
        float fovPunch = 0.0f;        ///< degrees the field of view widens for the jolt at force 1 (0: none)
        std::string fx;               ///< particle effect at the hit ("" none); scaled by 0.5 + force
        std::string sound;            ///< sound event at the hit ("" none); intensity = force
    };
    /// What the player (or the game) turned down: each 0..2 times the kinds' amounts.
    struct Scales {
        float shake = 1.0f, hitStop = 1.0f, lines = 1.0f, flash = 1.0f, fx = 1.0f;
    };
    /// What one hit does, worked out from its kind and force.
    struct Result {
        float shake = 0.0f, shakeSeconds = 0.0f;
        float hitStop = 0.0f, hitStopScale = 1.0f;
        float lines = 0.0f, linesSeconds = 0.0f;
        float flash = 0.0f, flashRange = 0.0f;
        float kick = 0.0f, kickSeconds = 0.0f, fovPunch = 0.0f;
        float fxScale = 0.0f;
        std::string fx, sound;
    };

    std::map<std::string, Kind> kinds = defaults();
    Scales scales;

    /// The built-in kinds; a game changes them with impact.define.
    static std::map<std::string, Kind> defaults() {
        std::map<std::string, Kind> k;
        Kind blunt; // a hammer on wood: a solid thud
        blunt.shake = 0.35f; blunt.hitStop = 0.06f; blunt.lines = 0.35f; blunt.fx = "wall_crack"; blunt.sound = "weapon.hit";
        k["blunt"] = blunt;
        Kind slap = blunt; // a hand on a body: quick, light
        slap.shake = 0.25f; slap.hitStop = 0.08f; slap.lines = 0.5f; slap.fx = "dust"; slap.sound = "weapon.hit";
        k["slap"] = slap;
        Kind bullet; // many small ones: no stop, a tick of shake
        bullet.shake = 0.08f; bullet.shakeSeconds = 0.1f; bullet.hitStop = 0.0f; bullet.fx = "sparks"; bullet.sound = "impact.metal";
        k["bullet"] = bullet;
        Kind blast; // an explosion: big shake, a flash, long lines
        blast.shake = 0.9f; blast.shakeSeconds = 0.6f; blast.hitStop = 0.09f; blast.hitStopFrom = 0.2f; blast.lines = 0.8f;
        blast.linesSeconds = 0.35f; blast.flash = 30.0f; blast.flashRange = 12.0f; blast.fx = "explosion"; blast.sound = "explosion";
        k["blast"] = blast;
        Kind brk; // a wall giving way: a heavy crack
        brk.shake = 0.5f; brk.shakeSeconds = 0.4f; brk.hitStop = 0.07f; brk.lines = 0.45f; brk.fx = "wood_chips"; brk.sound = "break.wood";
        k["break"] = brk;
        return k;
    }

    /// The kind called name, or "blunt" when there is none.
    const Kind& kind(const std::string& name) const {
        auto it = kinds.find(name);
        if (it != kinds.end()) return it->second;
        auto b = kinds.find("blunt");
        static const Kind fallback;
        return b != kinds.end() ? b->second : fallback;
    }

    /// What a hit of this kind and force (0..1, clamped) does.
    Result hit(const std::string& name, float force) const {
        const Kind& k = kind(name);
        const float f = std::clamp(std::isfinite(force) ? force : 0.0f, 0.0f, 1.0f);
        Result r;
        r.shake = std::clamp(k.shake * f * scales.shake, 0.0f, 1.0f);
        r.shakeSeconds = k.shakeSeconds * (0.6f + 0.4f * f);
        if (f >= k.hitStopFrom && k.hitStop > 0.0f) {
            r.hitStop = k.hitStop * f * scales.hitStop;
            r.hitStopScale = std::clamp(k.hitStopScale, 0.05f, 1.0f);
        }
        r.lines = std::clamp(k.lines * f * scales.lines, 0.0f, 1.0f);
        r.linesSeconds = k.linesSeconds;
        r.flash = k.flash * f * scales.flash;
        r.flashRange = k.flashRange;
        // the jolt is camera motion like the shake: the shake's scale (and Reduce motion) turns it down too
        r.kick = std::max(0.0f, k.kick) * f * scales.shake;
        r.kickSeconds = std::max(0.02f, k.kickSeconds);
        r.fovPunch = std::max(0.0f, k.fovPunch) * f * scales.shake;
        r.fxScale = (0.5f + f) * scales.fx;
        r.fx = scales.fx > 0.0f ? k.fx : std::string();
        r.sound = k.sound;
        return r;
    }
};

/// Split screen: each player's own hit-stop and speed lines (player 1 is view 0 of Application::views(), player 2 view
/// 1 ...). A hit only reaches the views of the players it names (the hitter and the one hit), so the others play on:
/// fighting games freeze the two fighters, not the world. With one view, view 0 is the whole screen.
struct ImpactViews {
    static constexpr int kMax = 4; ///< views it keeps (Application draws at most four players' views)
    /// One player's view.
    struct One {
        float stopLeft = 0.0f;      ///< real seconds of hit-stop left
        float stopSpeed = 1.0f;     ///< the player's speed while it lasts
        float linesLeft = 0.0f;     ///< real seconds of speed lines left
        float linesSeconds = 0.0f;  ///< how long they were set to last
        float linesStrength = 0.0f; ///< 0..1 at the start
    };
    std::array<One, kMax> views{};

    /// A hit-stop on view i: a longer one wins, and the slowest speed.
    void stop(int i, float seconds, float speed) {
        if (i < 0 || i >= kMax || seconds <= 0.0f) return;
        One& v = views[static_cast<size_t>(i)];
        v.stopSpeed = v.stopLeft > 0.0f ? std::min(v.stopSpeed, speed) : speed;
        v.stopSpeed = std::clamp(v.stopSpeed, 0.0f, 1.0f);
        v.stopLeft = std::max(v.stopLeft, seconds);
    }
    /// Speed lines on view i; a weaker hit does not cut short the lines of a stronger one still showing.
    void lines(int i, float strength, float seconds) {
        if (i < 0 || i >= kMax || strength <= 0.0f || seconds <= 0.0f) return;
        One& v = views[static_cast<size_t>(i)];
        if (strength >= linesAlpha(i) / 0.85f) {
            v.linesStrength = std::min(1.0f, strength);
            v.linesSeconds = v.linesLeft = seconds;
        }
    }
    /// View i's player's speed now: 1, or the hit-stop's speed while it runs.
    float speed(int i) const {
        if (i < 0 || i >= kMax) return 1.0f;
        const One& v = views[static_cast<size_t>(i)];
        return v.stopLeft > 0.0f ? v.stopSpeed : 1.0f;
    }
    /// The speed lines' opacity on view i now: in at once, out fast (squared).
    float linesAlpha(int i) const {
        if (i < 0 || i >= kMax) return 0.0f;
        const One& v = views[static_cast<size_t>(i)];
        if (v.linesSeconds <= 0.0f || v.linesLeft <= 0.0f) return 0.0f;
        const float k = v.linesLeft / v.linesSeconds;
        return v.linesStrength * k * k * 0.85f;
    }
    /// Real time passes (not game time: a hit-stop must not slow its own end).
    void tick(float realSeconds) {
        for (One& v : views) {
            v.stopLeft = std::max(0.0f, v.stopLeft - realSeconds);
            v.linesLeft = std::max(0.0f, v.linesLeft - realSeconds);
        }
    }
    /// The views a hit reaches: bit i = view i; `players` holds player numbers 1..kMax (0 or empty: every view).
    static unsigned mask(const int* players, int count) {
        unsigned m = 0;
        for (int i = 0; i < count; ++i)
            if (players[i] >= 1 && players[i] <= kMax) m |= 1u << (players[i] - 1);
        return m ? m : (1u << kMax) - 1u;
    }
};

} // namespace khy
