# khy/ScriptWeather.h

ScriptWeather: the weather.* Lua API over khy::Weather (docs/MOODS.md "Weather").

- `class ScriptWeather`: The lighting is changed without fighting whoever else sets it (a mood, the day/night clock): it remembers the values it wrote, and when it finds something else there it takes that as the new base and applies the weather over it.
- `std::function<void(const std::string& family, const std::string& effect, int count, const glm::vec3& position, float floor, float density)> precipitation`: The particles are the game's to start: `family` is "rain" or "snow", `effect` the effect that should be playing for it ("rain", "downpour", "snow"; "" for none), `count` how many emitters of it, at `position` with the ground at `floor`, `density` times the effect's own rate (the game's weather.particles(x) times the player's setting). Called every update (it moves them).
- `std::function<void(const glm::vec3& wind)> wind`: for the particles that drift
- `std::function<void()> wantsCloudVolume`: The game asked for volumetric clouds (sky.cloudVolume > 0): get their noise ready while it loads.
- `void attach(Lighting* lighting)`: The scene lighting the weather darkens, fogs and flashes (null: none).
- `void setQuality(const WeatherQuality* quality)`: The player's weather settings (Application::weatherQuality), on top of the game's own scales.
- `void setSkyQuality(const SkyQuality* quality)`: The player's sky settings: cloud detail 0 stops the clouds changing shape (khy/Sky.h).
- `float particleScale() const`: The game's own scales (weather.particles(x), weather.surfaces(x), weather.clouds(x)): 0 = off.
- `float surfaceScale() const`: wet and snowy surfaces
- `float cloudScale() const`: cloud cover
- `void bind(ScriptVM& vm)`: Adds the weather.* functions to a script.
- `void update(float dt, ScriptVM& vm, const glm::vec3& camera, float hour)`: `hour`: the clock's, when one runs (-1: none).
- `void release(const std::string& source)`: The script that started it is gone: the weather stops and the lighting goes back.
- `Weather& weather()`: The weather.
- `const Weather& weather() const`: The weather (read only).
- `bool active() const`: True when scripts are using it.
- `void start(const std::string& owner)`: Starts it as a script's weather.start() does, for `owner` (the editor: "editor"); no change when it runs.
- `const std::string& owner() const`: Who started it ("" when it is off).
- `void stop()`: Stops it whoever started it: the particles go and the lighting goes back.
- `bool hourFromClock() const`: Whether the temperature's hour follows the clock (weather.time(nil)) or was set by hand.
