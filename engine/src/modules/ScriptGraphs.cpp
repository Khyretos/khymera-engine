// A game's own node graphs run in the game (G23 of the lessons' gap list, docs/NODES.md).
//
// Every `graphs/*.graph.json` of the game's folder (what the Node Graph tab's Save writes) is compiled to Lua and run as a
// script named `graph:<file name>`, when the game starts and again each time the file is saved (a development build polls
// twice a second, like scripts). A graph with an `owner` belongs to one model: inside it `me` is that model. A graph that does
// not compile does not run; its problems go to the log (and the Problems panel), one line each, with the node's title.
#include "kke/modules/ScriptModule.h"

#include "kke/DevTools.h"
#include "kke/EditorGraph.h"
#include "kke/Log.h"
#include "kke/NodeGraph.h"
#include "kke/ScriptVM.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

namespace kke {

namespace fs = std::filesystem;

void ScriptModule::scanGraphs(bool reloadChanged) {
    if (!m_vm) return;
    std::error_code ec;
    const fs::path dir = fs::path(gameFolder()) / "graphs";
    std::set<std::string> found;
    if (!gameFolder().empty() && fs::is_directory(dir, ec)) {
        std::vector<fs::path> files;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().filename().string().size() > 11 && e.path().filename().string().ends_with(".graph.json")) files.push_back(e.path());
        std::sort(files.begin(), files.end());
        for (const fs::path& file : files) {
            const std::string path = file.generic_string();
            found.insert(path);
            const auto mtime = fs::last_write_time(file, ec);
            auto it = std::find_if(m_graphFiles.begin(), m_graphFiles.end(), [&](const ScriptFile& f) { return f.path == path; });
            const bool isNew = it == m_graphFiles.end();
            if (!isNew && !(dev::kEnabled && reloadChanged && mtime != it->mtime)) continue;
            if (!isNew) it->mtime = mtime;
            else m_graphFiles.push_back({ path, mtime, false });
            ScriptFile& entry = isNew ? m_graphFiles.back() : *it;
            const std::string source = "graph:" + file.filename().string().substr(0, file.filename().string().size() - 11);
            auto log = log::get(name());
            std::string text;
            {
                std::ifstream in(file, std::ios::binary);
                text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            try {
                const NodeGraph graph = NodeGraph::fromJson(text, file.filename().string());
                if (!m_graphLibrary) m_graphLibrary = std::make_shared<NodeLibrary>(editor::graphLibrary(m_vm->apiFunctions(), m_vm->apiEvents()));
                CompileOptions options;
                options.source = source;
                const CompiledGraph compiled = compileGraph(graph, *m_graphLibrary, options);
                bool errors = false;
                for (const GraphIssue& issue : compiled.issues) {
                    if (!issue.error) continue;
                    errors = true;
                    const GraphNode* n = graph.find(issue.node);
                    log->error("{}: {}{}", file.filename().string(), n ? "\"" + n->type + "\" (node " + std::to_string(n->id) + "): " : std::string(), issue.message);
                }
                if (errors) {
                    m_vm->unload(source);
                    entry.ok = false;
                    continue;
                }
                entry.ok = m_vm->reloadString(compiled.lua, source);
                log->info("{} {}", file.filename().string(), isNew ? "loaded as a script" : "reloaded");
            } catch (const std::exception& e) {
                log->error("{}", e.what());
                entry.ok = false;
            }
        }
    }
    // A graph file that went away stops running.
    for (auto it = m_graphFiles.begin(); it != m_graphFiles.end();) {
        if (!found.count(it->path)) {
            const std::string stem = fs::path(it->path).filename().string();
            m_vm->unload("graph:" + stem.substr(0, stem.size() - 11));
            it = m_graphFiles.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace kke
