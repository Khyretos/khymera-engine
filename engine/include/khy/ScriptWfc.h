#pragma once
// Credit: see khy/Wfc.h.
// ScriptWfc: Wave Function Collapse for Lua scripts, wfc.* (docs/WFC.md, task 162).
//
//   local r = wfc.solve{ tiles = {...}, size = {20, 12}, seed = 7 }   -- here and now (small grids)
//   local job = wfc.start({ ... }, function(r) build(r) end)       -- on a worker thread
//
// Every problem a script solves is kept (recipes()), so the editor's Wave
// Function Collapse view can show it, run it again step by step with
// another seed and edit its tiles.
#include "khy/BackgroundJobs.h"
#include "khy/WfcRecipe.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// Wave Function Collapse for Lua scripts (wfc.*).
class ScriptWfc {
public:
    ScriptWfc();
    ~ScriptWfc();
    ScriptWfc(const ScriptWfc&) = delete;
    ScriptWfc& operator=(const ScriptWfc&) = delete;

    // Adds the wfc.* functions to a script.
    void bind(ScriptVM& vm);
    // Hands finished jobs to their callbacks (on the main thread).
    void update(ScriptVM& vm);
    // `source` was unloaded: its jobs are cancelled, its recipes forgotten.
    void release(const std::string& source);

    // A recipe kept by a script and the result of its last run.
    struct Kept {
        wfc::Recipe recipe;
        wfc::Outcome last; // the script's own run
    };
    // The recipes kept.
    const std::vector<Kept>& recipes() const { return m_kept; }
    // How many runs are going.
    size_t running() const;

    // Reads a wfc.solve{} table at `index` into a recipe (raises a Lua error on a mistake).
    static wfc::Recipe readRecipe(lua_State* L, int index, const char* what);
    // Pushes the result table scripts get.
    static void pushResult(lua_State* L, const wfc::Built& built, const wfc::Outcome& out);

    static constexpr size_t kMaxKept = 16;

private:
    // Keeps the recipe and its last outcome for the editor (same name and script: replaced; at most kMaxKept).
    void keep(const wfc::Recipe& recipe, const wfc::Outcome& out);
    // One solve running on the worker, with its callback or its outcome waiting for wfc.poll.
    struct Job {
        std::string source;
        std::shared_ptr<wfc::Built> built;
        std::shared_ptr<BackgroundJobs::TypedTicket<wfc::Outcome>> ticket;
        wfc::Recipe recipe;
        int callback = 0; // a Lua ref, 0 = none (wfc.poll)
        bool delivered = false;
        wfc::Outcome outcome;
        bool taken = false;
    };
    BackgroundJobs& jobs(); // one worker, made on first use
    std::unique_ptr<BackgroundJobs> m_jobs;
    std::map<int, Job> m_running;
    std::vector<Kept> m_kept;
    int m_nextId = 1;
    uint64_t m_counter = 0;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
