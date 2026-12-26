# khy/Weather.h

Weather (ENG-F81, docs/MOODS.md "Weather"): what Unreal's Ultra Dynamic Weather and Unity's weather packs do, as a small system any game can run.

- `struct WeatherType`: A kind of weather: its clouds, rain, snow, fog, wind, temperature and so on.
- `struct WeatherState`: The weather now: the numbers of the type, blended while it changes.
- `struct WeatherEvent`: Something the weather did: changing, rain starting, lightning and so on.
- `enum class Kind : uint8_t`: What happened.
- `class Weather`: The weather: types, changes between them, and events such as lightning.
- `bool defineType(const WeatherType& type, std::string* error = nullptr)`: ---- the types The defaults are defined already: clear, partly_cloudy, overcast, drizzle, rain, storm, fog, snow, blizzard, heat.
- `bool hasType(const std::string& name) const`: a type of that name is defined
- `const WeatherType* type(const std::string& name) const`: the type of that name, nullptr when there is none
- `std::vector<std::string> typeNames() const`: every defined type's name
- `bool retuneType(const WeatherType& type, std::string* error = nullptr)`: Defines it as defineType does, and when it is the weather now (reached, not on its way) puts its numbers in at once, without the events of a change: the editor's live tuning.
- `[[nodiscard]] bool fromJson(const nlohmann::json& j, std::string* error = nullptr)`: { "types": [ {name, clouds, ...} ], "transitions": { "clear": { "partly_cloudy": 3 } } }
- `bool setWeather(const std::string& name, float seconds = 30.0f)`: ---- changing Blends to a type over `seconds` (0: at once). False for an unknown name.
- `const std::string& current() const`: The weather it is on, or on its way to.
- `bool changing() const`: on its way from one type to another
- `const std::string& previous() const`: The weather it left (while changing), and how far the change is, 0..1 (1 when not changing).
- `float blend() const`: 0..1 of the way through the change (1 when not changing)
- `void randomWeather(bool on, float minSeconds = 120.0f, float maxSeconds = 300.0f, float transition = 40.0f)`: Weather that changes by itself: after a random time between the two, it picks a next type by the transition weights (the defaults: clear clouds over, rain eases to drizzle...) and blends to it over `transition` seconds. Off with randomWeather(false).
- `bool random() const`: randomWeather is on
- `void setTransitions(const std::string& from, const std::map<std::string, float>& next)`: Which types may follow `from` and how likely (relative weights).
- `void setWindDirection(float degrees)`: ---- the world around it
- `float windDirectionSet() const`: The direction set (WeatherState::windDirection drifts round it).
- `void setTimeOfDay(float hour)`: Hour of the day (0-24): the temperature is warmest at 15:00 and coldest before dawn.
- `void update(float dt)`: Moves the weather forward by dt seconds.
- `const WeatherState& state() const`: The weather now.
- `std::vector<WeatherEvent> takeEvents()`: Takes the events and clears them.
- `float time() const`: The weather clock.
- `void setGround(float wetness, float snowCover)`: Wetness and snow cover set by hand (a game starting in a snowy place).
- `void strike(float distance, float bearing)`: ---- lightning A strike now, `distance` metres away towards `bearing` (degrees, as the wind direction): its flash, its event and its thunder later, as a random one has.
- `struct Strike`: The last strikes (at most kKeptStrikes), oldest first; `time` as time().
- `const std::vector<Strike>& strikes() const`: The lightning strikes.
