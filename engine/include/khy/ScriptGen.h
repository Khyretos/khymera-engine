#pragma once
// ScriptGen: the world generators for Lua scripts, gen.* (khy/Gen.h, docs/WORLD_GENERATORS.md, task 170).
//
//   local r = gen.run("dungeon", { seed = 42, rooms = 12 })          -- here and now
//   local job = gen.start("wfc", { seed = 7 }, function(r) build(r) end) -- on a worker thread
//   for _, g in ipairs(gen.list()) do print(g.name, g.title) end
//
// Every run a script makes is kept (recent()), so the editor's World Blueprint view (task 174)
// can show it, run it again with another seed or stop it after a stage.
#include "khy/BackgroundJobs.h"
#include "khy/Gen.h"

#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// The world generators for Lua scripts (gen.*).
class ScriptGen {
public:
    ScriptGen();
    ~ScriptGen();
    ScriptGen(const ScriptGen&) = delete;
    ScriptGen& operator=(const ScriptGen&) = delete;

    // Adds the gen.* functions to a script.
    void bind(ScriptVM& vm);
    // Hands finished jobs to their callbacks (on the main thread).
    void update(ScriptVM& vm);
    // `source` was unloaded: its jobs are cancelled, its runs forgotten.
    void release(const std::string& source);

    // A generator a script made with the settings it used.
    struct Kept {
        std::string source;
        std::shared_ptr<const gen::Generator> generator;
        gen::Params params;
        std::shared_ptr<const gen::Result> result;
    };
    // The generators made lately.
    const std::vector<Kept>& recent() const { return m_kept; }
    // How many runs are going.
    size_t running() const { return m_running.size(); }
    static constexpr size_t kMaxKept = 8;

    // The result table scripts get (see docs/api/lua/gen.yaml).
    static void pushResult(lua_State* L, const gen::Generator& g, const gen::Params& params, const gen::Result& r);

private:
    // One generator run on the worker: its params, cancel flag and callback.
    struct Job {
        std::string source;
        std::shared_ptr<const gen::Generator> generator;
        gen::Params params;
        std::shared_ptr<std::atomic<bool>> cancel;
        std::shared_ptr<BackgroundJobs::TypedTicket<gen::Result>> ticket;
        int callback = 0;
    };
    void keep(const Job& job, gen::Result result); // the run's result for recent() (at most kMaxKept)
    BackgroundJobs& jobs();                        // one worker, made on first use
    std::unique_ptr<BackgroundJobs> m_jobs;
    std::map<int, Job> m_running;
    std::vector<Kept> m_kept;
    int m_nextId = 1;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
