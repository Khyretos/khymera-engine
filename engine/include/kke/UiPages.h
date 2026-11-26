#pragma once
// The engine's own UI pages (task 158-12): the menus every game gets
// (GameShellModule, "game_shell") and the demo panel (DemoPanelModule,
// "demo_panel") live as files in engine/ui/<name>.rml, so they can be read
// and changed like a game's own .rml (the editor's UI tab shows them).
// They are also built into the engine, so a game that ships without the
// source folder still has them. Developer builds read the file when it is
// there, so a change shows at the next start. The file is the build's copy in runtime/ui/ (made from engine/ui/
// whenever that changes), never the source checkout: a program reads only its own folders (R7, docs/ISOLATION.md).
#include <string>
#include <string_view>

namespace kke::uipages {

// The page's RML: runtime/ui/<name>.rml when this is a developer build and it exists,
// else the copy built in. Empty for an unknown name.
std::string text(std::string_view name);
// The file it came from ("" when the built-in copy is used): pass it as the
// document's URL so the editor can say where a page is.
std::string sourcePath(std::string_view name);
// What to give RmlUi as the document's URL: sourcePath(), or the name.
inline std::string url(std::string_view name) {
    std::string path = sourcePath(name);
    return path.empty() ? std::string(name) : path;
}
// The copy built in (null for an unknown name). Generated from engine/ui/*.rml.
const char* embedded(std::string_view name);

} // namespace kke::uipages
