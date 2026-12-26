# khy/ImpactFeedback.h

How a hit feels on screen and in the ears: shake, hit-stop, speed lines, a light flash, particles and a sound, all scaled by the hit's force (Kees 2026-11-29: "the hits don't sound or feel impactful ... speed lines to convey speed, screen shakes to indicate force, impact frames"). Lua: impact.hit / impact.define / impact.settings (docs/IMPACT.md). The ideas are the common game-feel ones: a short freeze on contact ("hit-stop", "hit pause": fighting games hold both fighters still a few frames so the blow reads, Sakurai, "Hitstop", Masahiro Sakurai on Creating Games, 2022), screen shake that grows with the blow and dies off fast (trauma squared, Squirrel Eiserloh, "Juicing Your Cameras With Math", GDC 2016), and radial speed lines (manga's motion lines) for a moment. Here they are only numbers per kind of hit, so each game tunes its own (Chaos Buddies goofy and loud, Kreative Destruction weighty).

- `struct ImpactFeedback`: / How a hit feels on screen and in the ears: shake, hit-stop, speed lines, a light flash, particles and a sound, all / scaled by the hit's force (Kees 2026-11-29: "the hits don't sound or feel impactful ... speed lines to convey speed, / screen shakes to indicate force, impact frames"). Lua: impact.hit / impact.define / impact.settings (docs/IMPACT.md). / / The ideas are the common game-feel ones: a short freeze on contact ("hit-stop", "hit pause": fighting games hold / both fighters still a few frames so the blow reads, Sakurai, "Hitstop", Masahiro Sakurai on Creating Games, 2022), / screen shake that grows with the blow and dies off fast (trauma squared, Squirrel Eiserloh, "Juicing Your Cameras / With Math", GDC 2016), and radial speed lines (manga's motion lines) for a moment. Here they are only numbers per / kind of hit, so each game tunes its own (Chaos Buddies goofy and loud, Kreative Destruction weighty).
- `struct Kind`: / One kind of hit ("blunt", "slap", "bullet", "blast", "break" or a game's own). Every amount is at force 1.
- `struct Scales`: / What the player (or the game) turned down: each 0..2 times the kinds' amounts.
- `struct Result`: / What one hit does, worked out from its kind and force.
- `static std::map<std::string, Kind> defaults()`: / The built-in kinds; a game changes them with impact.define.
- `const Kind& kind(const std::string& name) const`: / The kind called name, or "blunt" when there is none.
- `Result hit(const std::string& name, float force) const`: / What a hit of this kind and force (0..1, clamped) does.
- `struct ImpactViews`: / Split screen: each player's own hit-stop and speed lines (player 1 is view 0 of Application::views(), player 2 view / 1 ...). A hit only reaches the views of the players it names (the hitter and the one hit), so the others play on: / fighting games freeze the two fighters, not the world. With one view, view 0 is the whole screen.
- `struct One`: / One player's view.
- `void stop(int i, float seconds, float speed)`: / A hit-stop on view i: a longer one wins, and the slowest speed.
- `void lines(int i, float strength, float seconds)`: / Speed lines on view i; a weaker hit does not cut short the lines of a stronger one still showing.
- `float speed(int i) const`: / View i's player's speed now: 1, or the hit-stop's speed while it runs.
- `float linesAlpha(int i) const`: / The speed lines' opacity on view i now: in at once, out fast (squared).
- `void tick(float realSeconds)`: / Real time passes (not game time: a hit-stop must not slow its own end).
- `static unsigned mask(const int* players, int count)`: / The views a hit reaches: bit i = view i; `players` holds player numbers 1..kMax (0 or empty: every view).
