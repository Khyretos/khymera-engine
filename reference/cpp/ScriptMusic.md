# khy/ScriptMusic.h

ScriptMusic: the music.* Lua API over khy::MusicDirector (docs/AUDIO.md "Adaptive music").

- `class ScriptMusic`: One adaptive score for the game: segments of layered stems that change with parameters, transitions on the beat, stingers. The script that starts it owns it: when that script is unloaded the music stops and the definitions go.
- `void attach(AudioMixer* mixer, std::function<SoundHandle(const std::string&)> loader, std::string folder)`: `loader` turns a file name from a script (a relative path in the game's folder) into a sound, or null; `folder` is where music.load reads.
- `[[nodiscard]] bool attached() const`: a mixer was attached
- `void bind(ScriptVM& vm)`: Adds the music.* functions to a script.
- `void update(float dt, ScriptVM& vm)`: Advances the director and runs the hooks (MusicBeat, MusicBar, MusicSegment, MusicEnded, MusicStinger).
- `void release(const std::string& source)`: The script that set up the music is gone: the director clears.
- `MusicDirector& director()`: The music director.
