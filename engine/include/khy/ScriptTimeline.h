#pragma once
// ScriptTimeline: the timeline.* Lua API over khy::Timeline (docs/TIMELINE.md).
#include "khy/Timeline.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// Timelines scripts make and play. They advance with the game each frame
// (update); what they report (events, markers, values for bound targets,
// spans, clips) waits in a queue and reaches the scripts at the start of the
// next update, so a script calling seek() or play() is never called back
// from inside its own call.
class ScriptTimeline {
public:
    explicit ScriptTimeline(std::string folder = {}) : m_folder(std::move(folder)) {}
    // Adds the timeline.* functions to a script.
    void bind(ScriptVM& vm);
    // Advances every playing timeline by dt and delivers what happened.
    void update(float dt, ScriptVM& vm);
    // Frees the timelines `source` made.
    void release(const std::string& source);
    // The game's folder: timeline.load and save() stay inside it.
    void setFolder(std::string f) { m_folder = std::move(f); }

    // The ids of the timelines there are, oldest first (the editor's list).
    std::vector<int> ids() const;
    // The script that made timeline `id` ("" when there is none).
    std::string sourceOf(int id) const;
    // The file timeline.load read it from, relative to the game's folder ("" when it was made with timeline.create).
    std::string fileOf(int id) const;
    // What a script's timeline.seek / play / pause / stop do, for the editor's buttons: false when there is no such timeline.
    bool seek(int id, float seconds);
    bool play(int id);  // from where it is (from the start once it played to its end)
    bool pause(int id); // the playhead stays where it is
    bool stop(int id);  // back to 0, with what is on at 0 applied now
    // Writes timeline `id` as JSON: to the file it was loaded from, else to timelines/timeline<id>.json in the game's
    // folder. `where` names the file.
    [[nodiscard]] bool save(int id, std::string* where = nullptr, std::string* error = nullptr);

    // How many timelines there are.
    size_t count() const { return m_timelines.size(); }
    // A timeline by id, or null.
    Timeline* timeline(int id);
    static constexpr size_t kMaxTimelines = 256, kMaxPending = 100000;

private:
    struct Item;
    // One timeline, the script that made it, its file and its timeline.bind functions.
    struct Entry {
        Timeline tl;
        std::string source, file;
        std::map<std::string, int> binders; // "target\nproperty" ("" = any property) -> Lua function ref
        bool ticking = false;
    };
    struct Sink;
    // Runs what the last ticks queued: bound functions for values, the TimelineEvent / TimelineMarker / TimelineActive hooks for the rest.
    void deliver(ScriptVM& vm);

    std::string m_folder;
    std::map<int, std::unique_ptr<Entry>> m_timelines;
    std::vector<std::shared_ptr<Item>> m_pending;
    int m_nextId = 1;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
