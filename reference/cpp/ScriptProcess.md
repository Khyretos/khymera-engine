# khy/ScriptProcess.h

ScriptProcess: the process.* Lua API over khy::ProcessRun (docs/PROCESS.md, docs/plans/gpmn.md section 9).

- `class ScriptProcess`: The game process diagrams scripts load and play. They advance with the game each frame (update); a zone a player walks into reaches every running diagram as an Area event, and a script tells it the rest (process.signal: collected, defeated, destroyed, a message). What happened reaches the scripts as the `ProcessEnter` and `ProcessEnd` hooks, after the call that caused it has returned.
- `void bind(ScriptVM& vm, ScriptZones& zones)`: Adds the process.* functions to a script, and listens to the zones for Area events.
- `void update(float dt, ScriptVM& vm)`: Advances every running diagram by dt and delivers what happened.
- `void release(const std::string& source)`: Frees the diagrams `source` loaded.
- `void setFolder(std::string f)`: The game's folder: process.load reads diagrams inside it.
- `std::vector<int> ids() const`: The ids of the diagrams there are, oldest first (the editor's live view).
- `const Process* process(int id) const`: The diagram and how it is running, or null.
- `const ProcessRun* run(int id) const`: how diagram `id` is running, or null
- `std::string sourceOf(int id) const`: The script that loaded diagram `id`, and the file it came from, relative to the game's folder.
- `std::string fileOf(int id) const`: "" when there is no such diagram
- `void signalAll(const std::string& kind, const std::string& key, double amount = 1.0, double total = 0.0)`: Something happened in the game that every running diagram may be waiting for (what process.signal does for one).
