# khy/ScriptTimeline.h

ScriptTimeline: the timeline.* Lua API over khy::Timeline (docs/TIMELINE.md).

- `class ScriptTimeline`: Timelines scripts make and play. They advance with the game each frame (update); what they report (events, markers, values for bound targets, spans, clips) waits in a queue and reaches the scripts at the start of the next update, so a script calling seek() or play() is never called back from inside its own call.
- `void bind(ScriptVM& vm)`: Adds the timeline.* functions to a script.
- `void update(float dt, ScriptVM& vm)`: Advances every playing timeline by dt and delivers what happened.
- `void release(const std::string& source)`: Frees the timelines `source` made.
- `void setFolder(std::string f)`: The game's folder: timeline.load and save() stay inside it.
- `std::vector<int> ids() const`: The ids of the timelines there are, oldest first (the editor's list).
- `std::string sourceOf(int id) const`: The script that made timeline `id` ("" when there is none).
- `std::string fileOf(int id) const`: The file timeline.load read it from, relative to the game's folder ("" when it was made with timeline.create).
- `bool seek(int id, float seconds)`: What a script's timeline.seek / play / pause / stop do, for the editor's buttons: false when there is no such timeline.
- `bool play(int id)`: from where it is (from the start once it played to its end)
- `bool pause(int id)`: the playhead stays where it is
- `bool stop(int id)`: back to 0, with what is on at 0 applied now
- `[[nodiscard]] bool save(int id, std::string* where = nullptr, std::string* error = nullptr)`: Writes timeline `id` as JSON: to the file it was loaded from, else to timelines/timeline<id>.json in the game's folder. `where` names the file.
- `size_t count() const`: How many timelines there are.
- `Timeline* timeline(int id)`: A timeline by id, or null.
