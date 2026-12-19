#pragma once
// ScriptProcess: the process.* Lua API over khy::ProcessRun (docs/PROCESS.md, docs/plans/gpmn.md section 9).
#include "khy/KidsMenu.h"
#include "khy/Process.h"
#include "khy/ProcessRun.h"
#include "khy/ScriptZones.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// The game process diagrams scripts load and play. They advance with the game each frame (update); a zone a
// player walks into reaches every running diagram as an Area event, and a script tells it the rest
// (process.signal: collected, defeated, destroyed, a message). What happened reaches the scripts as the
// `ProcessEnter` and `ProcessEnd` hooks, after the call that caused it has returned.
class ScriptProcess {
public:
    explicit ScriptProcess(std::string folder = {});
    ~ScriptProcess();
    // Adds the process.* functions to a script, and listens to the zones for Area events.
    void bind(ScriptVM& vm, ScriptZones& zones);
    // Advances every running diagram by dt and delivers what happened.
    void update(float dt, ScriptVM& vm);
    // Frees the diagrams `source` loaded.
    void release(const std::string& source);
    // The game's folder: process.load reads diagrams inside it.
    void setFolder(std::string f) { m_folder = std::move(f); }

    // The ids of the diagrams there are, oldest first (the editor's live view).
    std::vector<int> ids() const;
    // The diagram and how it is running, or null.
    const Process* process(int id) const;
    const ProcessRun* run(int id) const; // how diagram `id` is running, or null
    // The script that loaded diagram `id`, and the file it came from, relative to the game's folder.
    std::string sourceOf(int id) const;
    std::string fileOf(int id) const; // "" when there is no such diagram

    // Something happened in the game that every running diagram may be waiting for (what process.signal does for one).
    void signalAll(const std::string& kind, const std::string& key, double amount = 1.0, double total = 0.0);

    static constexpr size_t kMaxProcesses = 64, kMaxPending = 10000;

private:
    struct Entry;
    struct Host;
    // A step to tell the scripts: diagram `process` entered `node`, or ended with `outcome`.
    struct Item {
        int process = 0;
        bool ended = false;
        std::string node, outcome;
    };
    // Queues what diagram `id`'s run did since the last look (up to kMaxPending).
    void collect(int id, Entry& e);
    // Runs the ProcessEnter / ProcessEnd hooks for what was queued.
    void deliver(ScriptVM& vm);

    std::string m_folder;
    std::map<int, std::unique_ptr<Entry>> m_processes;
    std::vector<Item> m_pending;
    KidsMenu m_menu;      // kidsmenu.* (khy/KidsMenu.h)
    int m_nextId = 1;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
