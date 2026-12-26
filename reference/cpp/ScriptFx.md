# khy/ScriptFx.h

ScriptFx remembers which Lua script started which particle emitter (fx.start, ENG-G18), so a script moves and stops only its own and its emitters stop when the script is reloaded or removed. The emitters themselves live in the ScriptModule's khy::ParticleLibrary.

- `class ScriptFx`: Remembers which script started which particle emitter.
- `void track(EmitterId id, const std::string& owner)`: Records that `owner` (the script's source name) started emitter `id`.
- `bool owns(EmitterId id, const std::string& owner) const`: Returns true if `owner` started emitter `id` and it has not been stopped.
- `std::string ownerOf(EmitterId id) const`: The script that started emitter `id` ("" when no script did).
- `void forget(EmitterId id)`: Drops emitter `id` (fx.stop).
- `std::vector<EmitterId> releaseAll(const std::string& owner)`: Drops and returns every emitter `owner` started, for the caller to stop.
- `std::vector<EmitterId> clear()`: Drops and returns every emitter of every script.
- `size_t count(const std::string& owner) const`: Returns how many emitters `owner` has running.
